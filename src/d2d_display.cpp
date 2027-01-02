// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#include "d2d_display.h"
#include "frame_timing.h"
#include "frame_damage.h"
#ifdef RA2_GAME_TESTS
#include "../tests/game_driver.h"
#include "../tests/d2d_adapter.h"
extern void __cdecl DebugString(const char *, ...);
#endif
#include <d2d1.h>
#include <cstring>
#include <optional>
#ifdef RA2_DISPLAY_TESTS
#include "../tests/d2d_probe.h"
#endif
#include "_surface.h"
#include "dsurface.h"

#pragma comment(lib, "d2d1.lib")

namespace Display {
namespace {
	HWND output = nullptr;
	DWORD owner = 0;
	int logical_width = 0;
	int logical_height = 0;
	ID2D1Factory *factory = nullptr;
	ID2D1HwndRenderTarget *target = nullptr;
	ID2D1Bitmap *frame = nullptr;
	ID2D1Bitmap *scratch = nullptr;
	// The two bitmaps agree to the right and below these bounds.
	// Include writes even on frames that do not scroll.
	int changed_width = 0, changed_height = 0;
	bool can_scroll = true;
	bool software_target = false;
	bool uploaded = false;
	// At 1:1 the field can scroll by changing the texture origin. The
	// right and bottom panels always keep their original coordinates.
	// Split reads and writes at the same seams, never through UI pixels.
	struct FieldOrigin {
		int width = 0, height = 0, x = 0, y = 0;

		bool Shifted() const { return x || y; }

		bool Move(const Scroll &s)
		{
			if (Shifted() && (width != s.width || height != s.height)) return false;
			width = s.width;
			height = s.height;
			x = (x + width - s.dx) % width;
			y = (y + height - s.dy) % height;
			return true;
		}

		// Each callback receives a logical rectangle and the translation
		// to apply when addressing the bitmap. A field splits at most once
		// on each axis, even for a diagonal pan through both seams.
		template<class F>
		void Visit(Region r, F part) const
		{
			if (!Shifted() || r.left >= width || r.top >= height) {
				part(r, 0, 0);
				return;
			}
			if (r.right > width) {
				part({width, r.top, r.right, r.bottom}, 0, 0);
				r.right = width;
			}
			if (r.bottom > height) {
				part({r.left, height, r.right, r.bottom}, 0, 0);
				r.bottom = height;
			}
			const int seamX = width - x, seamY = height - y;
			for (int left = r.left; left < r.right;) {
				const int dx = left < seamX ? x : x - width;
				const int right = left < seamX && seamX < r.right ? seamX : r.right;
				for (int top = r.top; top < r.bottom;) {
					const int dy = top < seamY ? y : y - height;
					const int bottom = top < seamY && seamY < r.bottom ? seamY : r.bottom;
					part({left, top, right, bottom}, dx, dy);
					top = bottom;
				}
				left = right;
			}
		}
	};
	FieldOrigin field;

	// The bitmap and the window's back buffer have separate lifetimes.
	// A resize discards the latter, even when the bitmap is still current.
	bool preserves_contents = false;
	bool presented = false;
	const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE);
	volatile LONG pending = 0;
	volatile LONG queued = 0;
	DWORD last_frame = 0;
	bool drawing = false;
	unsigned batch_depth = 0;

	template<class T>
	void Release(T *&object)
	{
		if (object) object->Release();
		object = nullptr;
	}

	ID2D1RenderTarget *Canvas()
	{
#ifdef RA2_GAME_TESTS
		if (TestAdapter::index >= 0) return TestAdapter::Target();
#endif
		return target;
	}

	void LoseTarget()
	{
		Release(scratch);
		Release(frame);
		Release(target);
#ifdef RA2_GAME_TESTS
		TestAdapter::Reset();
#endif
		software_target = false;
		field = {};
		preserves_contents = presented = false;
	}

	HRESULT PrepareResources(D2D1_SIZE_U bitmap, D2D1_SIZE_U client, bool software)
	{
#ifdef RA2_GAME_TESTS
		if (TestAdapter::index >= 0) {
			if (software) return DXGI_ERROR_UNSUPPORTED;
			const auto size = Canvas() ? Canvas()->GetPixelSize() : D2D1::SizeU(0, 0);
			if (size.width != bitmap.width || size.height != bitmap.height) {
				LoseTarget();
				const HRESULT hr = TestAdapter::Create(factory, bitmap, format);
				preserves_contents = SUCCEEDED(hr);
				if (FAILED(hr)) {
					TestAdapter::failed = true;
					DebugString("TEST offscreen GPU %d unavailable (%08x)\n", TestAdapter::index, hr);
					return hr;
				}
			}
		} else
#endif
		if (!target) {
			const auto type = software ? D2D1_RENDER_TARGET_TYPE_SOFTWARE : D2D1_RENDER_TARGET_TYPE_DEFAULT;
			auto hwnd = D2D1::HwndRenderTargetProperties(output, client, D2D1_PRESENT_OPTIONS_IMMEDIATELY);
			const auto props = D2D1::RenderTargetProperties(type, format, 96, 96);
#ifdef RA2_DISPLAY_TESTS
			++(software ? D2DProbe::software_targets : D2DProbe::default_targets);
#endif
			HRESULT hr = E_FAIL;
			if (!software) {
				hwnd.presentOptions = D2D1_PRESENT_OPTIONS(D2D1_PRESENT_OPTIONS_IMMEDIATELY | D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS);
#ifdef RA2_DISPLAY_TESTS
				if (!D2DProbe::deny_retention)
#endif
					hr = factory->CreateHwndRenderTarget(props, hwnd, &target);
				if (hr == D2DERR_RECREATE_TARGET) return hr;
				preserves_contents = SUCCEEDED(hr);
			}
			// A device that cannot preserve its back buffer can still use
			// accelerated bitmap uploads and full-window composition.
			if (FAILED(hr)) {
				hwnd.presentOptions = D2D1_PRESENT_OPTIONS_IMMEDIATELY;
				hr = factory->CreateHwndRenderTarget(props, hwnd, &target);
				if (FAILED(hr)) return hr;
			}
			software_target = software;
		} else {
			const auto size = target->GetPixelSize();
			if (size.width != client.width || size.height != client.height) {
				presented = false;
				const HRESULT hr = target->Resize(client);
				if (FAILED(hr)) return hr;
			}
		}

		if (frame) {
			const auto size = frame->GetPixelSize();
			if (size.width == bitmap.width && size.height == bitmap.height) return S_OK;
		}
		// A small HWND may fit even when the logical game frame exceeds
		// the device's maximum texture size. Check before allocating it.
		UINT limit = Canvas()->GetMaximumBitmapSize();
#ifdef RA2_DISPLAY_TESTS
		if (!software && D2DProbe::default_limit < limit) limit = D2DProbe::default_limit;
		if (FAILED(D2DProbe::bitmap_failure)) {
			const HRESULT error = D2DProbe::bitmap_failure;
			D2DProbe::bitmap_failure = S_OK;
			return error;
		}
#endif
		if (bitmap.width > limit || bitmap.height > limit) return D2DERR_EXCEEDS_MAX_BITMAP_SIZE;
		ID2D1Bitmap *next = nullptr;
		const HRESULT hr = Canvas()->CreateBitmap(bitmap, D2D1::BitmapProperties(format, 96, 96), &next);
		if (FAILED(hr)) return hr;
		Release(scratch);
		can_scroll = true;
		Release(frame);
		frame = next;
		uploaded = presented = false;
#ifdef RA2_DISPLAY_TESTS
		++D2DProbe::bitmaps;
#endif
		return S_OK;
	}

	// Keep the field contiguous for scaled output. Splitting a scaled
	// draw changes the sampling grid and can move pixels at the seams.
	// In that case copy the overlap into the alternate bitmap on the GPU.
	bool ScrollBitmap(const Scroll &scroll, bool nativeSize)
	{
		if (software_target || scroll.width <= 0 || scroll.width > logical_width ||
			scroll.height <= 0 || scroll.height > logical_height ||
			scroll.dx <= -scroll.width || scroll.dx >= scroll.width ||
			scroll.dy <= -scroll.height || scroll.dy >= scroll.height) return false;
#ifdef RA2_DISPLAY_TESTS
		if (D2DProbe::disable_scroll) return false;
#endif
		if (nativeSize) {
			if (!field.Move(scroll)) return false;
			Release(scratch);
#ifdef RA2_DISPLAY_TESTS
			++D2DProbe::origin_shifts;
#endif
			return true;
		}
		if (!can_scroll) return false;
		if (!scratch) {
			const auto size = frame->GetPixelSize();
			if (FAILED(Canvas()->CreateBitmap(size, D2D1::BitmapProperties(format, 96, 96), &scratch))) {
				can_scroll = false;
				return false;
			}
			// No fixed strip is valid on a newly allocated bitmap.
			changed_width = size.width;
			changed_height = size.height;
		}
		const auto r = scroll.Source();
		const auto src = D2D1::RectU(r.left, r.top, r.right, r.bottom);
		const auto dst = D2D1::Point2U(r.left + scroll.dx, r.top + scroll.dy);
		auto keep = [&](int left, int top, int right, int bottom) {
			if (left >= right || top >= bottom) return true;
			const auto area = D2D1::RectU(left, top, right, bottom);
			const auto at = D2D1::Point2U(left, top);
#ifdef RA2_DISPLAY_TESTS
			++D2DProbe::strip_copies;
#endif
			return SUCCEEDED(scratch->CopyFromBitmap(&at, frame, &area));
		};
		const int bottom_width = changed_width < scroll.width ? changed_width : scroll.width;
		if (FAILED(scratch->CopyFromBitmap(&dst, frame, &src)) ||
			!keep(scroll.width, 0, changed_width, changed_height) ||
			!keep(0, scroll.height, bottom_width, changed_height)) {
			Release(scratch);
			can_scroll = false;
			return false;
		}
		changed_width = scroll.width;
		changed_height = scroll.height;
		auto *old = frame;
		frame = scratch;
		scratch = old;
		return true;
	}

	HRESULT UploadRegion(const Pixel32 *pixels, int stride, const Region &r, int dx, int dy)
	{
		const auto dest = D2D1::RectU(r.left + dx, r.top + dy, r.right + dx, r.bottom + dy);
		const auto *src = reinterpret_cast<const BYTE *>(pixels) + r.top * stride + r.left * sizeof(Pixel32);
		const int bytes = (r.right - r.left) * sizeof(Pixel32);
		const int rows = r.bottom - r.top;

		// A narrow update can span thousands of rows when scrolling. Passing
		// the full screen pitch for each narrow row can stall the driver.
		// Only the display owner thread enters Present. Reuse a bounded
		// buffer and keep the original pitch for large or full-width runs.
		static Pixel32 packed[512 * 512];
		if (!software_target && bytes < stride && r.Area() <= int(_countof(packed))) {
			auto *data = reinterpret_cast<BYTE *>(packed);
			for (int y = 0; y < rows; ++y) memcpy(data + y * bytes, src + y * stride, bytes);
			src = data;
			stride = bytes;
#ifdef RA2_DISPLAY_TESTS
			++D2DProbe::packed_uploads;
#endif
		}
		return frame->CopyFromMemory(&dest, src, stride);
	}

	HRESULT Upload(const Pixel32 *pixels, int width, int height, int stride,
		const Damage *changes, const Scroll *scroll, bool nativeSize, std::optional<UploadPlan> &updates)
	{
		// On a transition away from native size, linearize once from
		// the retained CPU image before using scaled or partial draws.
		if (uploaded && changes && !changes->Full() && (nativeSize || !field.Shifted())) {
			const auto &plan = updates.emplace(*changes, width, height);
			const bool shifted = scroll && scroll->Active();
			if (!shifted || (plan.area < width * height / 2 && ScrollBitmap(*scroll, nativeSize))) {
				for (int i = 0; i < plan.count; ++i) {
					const auto &r = plan.regions[i];
					HRESULT hr = S_OK;
					field.Visit(r, [&](Region part, int dx, int dy) {
						if (SUCCEEDED(hr)) {
							hr = UploadRegion(pixels, stride, part, dx, dy);
							if (SUCCEEDED(hr)) FrameTiming::RecordUpload(part.Area());
						}
					});
					if (FAILED(hr)) return hr;
					if (r.right > changed_width) changed_width = r.right;
					if (r.bottom > changed_height) changed_height = r.bottom;
				}
#ifdef RA2_GAME_TESTS
				if (shifted) {
					if (nativeSize) ++FrameProfile::OriginShifts;
					else ++FrameProfile::BitmapScrolls;
				}
				FrameProfile::CheckTexture(pixels, width, height, stride, changes, shifted ? scroll : nullptr);
#endif
				return S_OK;
			}
		}
		field = {};
		changed_width = width;
		changed_height = height;
		FrameTiming::RecordUpload(width * height);
#ifdef RA2_GAME_TESTS
		FrameProfile::CheckTexture(pixels, width, height, stride, nullptr, nullptr);
#endif
		return frame->CopyFromMemory(nullptr, pixels, stride);
	}

	// Keep the original texture transform when scaling. Rounding each
	// source rectangle to a new destination would move nearest-neighbour
	// samples at patch boundaries and leave seams after repeated draws.
	void DrawFrame(ID2D1RenderTarget *canvas, ID2D1Bitmap *image, const Viewport &box, const UploadPlan *updates)
	{
		constexpr auto nearest = D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
		const auto dest = D2D1::RectF(float(box.left), float(box.top),
			float(box.left + box.width), float(box.top + box.height));
		const int w = box.logical_width, h = box.logical_height;
		auto draw = [&](Region r, int dx, int dy) {
			const auto src = D2D1::RectF(float(r.left + dx), float(r.top + dy), float(r.right + dx), float(r.bottom + dy));
			const auto to = D2D1::RectF(float(box.left + r.left), float(box.top + r.top),
				float(box.left + r.right), float(box.top + r.bottom));
			canvas->DrawBitmap(image, to, 1.0f, nearest, src);
		};
		if (!updates) {
			const auto size = canvas->GetPixelSize();
			if (UINT(box.width) != size.width || UINT(box.height) != size.height)
				canvas->Clear(D2D1::ColorF(D2D1::ColorF::Black));
			if (field.Shifted()) field.Visit({0, 0, w, h}, draw);
			else canvas->DrawBitmap(image, dest, 1.0f, nearest);
			return;
		}

		for (int i = 0; i < updates->count; ++i) {
			const auto &r = updates->regions[i];
			if (box.width == w && box.height == h) {
				field.Visit(r, draw);
			} else {
				const auto clip = D2D1::RectF(float(box.left + r.left * box.width / w),
					float(box.top + r.top * box.height / h),
					float(box.left + (r.right * box.width + w - 1) / w),
					float(box.top + (r.bottom * box.height + h - 1) / h));
				canvas->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);
				canvas->DrawBitmap(image, dest, 1.0f, nearest);
				canvas->PopAxisAlignedClip();
			}
		}
	}

	HRESULT PrepareTarget(int width, int height, UINT client_w, UINT client_h)
	{
		if (!factory) {
			const HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory);
			if (FAILED(hr)) return hr;
		}
		const auto bitmap = D2D1::SizeU(width, height);
		const auto client = D2D1::SizeU(client_w, client_h);
		const HRESULT hr = PrepareResources(bitmap, client, software_target);
		// Retain a working software target across frames and mode changes.
		// Device loss is transient and follows the bounded recreation path.
		if (SUCCEEDED(hr) || software_target || hr == D2DERR_RECREATE_TARGET) return hr;
		LoseTarget();
		return PrepareResources(bitmap, client, true);
	}
}

#ifdef RA2_DISPLAY_TESTS
void TestResources(ID2D1RenderTarget *&rt, ID2D1Bitmap *&image)
{
	rt = target;
	image = frame;
}

void TestDraw(ID2D1RenderTarget *canvas, ID2D1Bitmap *image, const Viewport &box, const UploadPlan *updates)
{
	DrawFrame(canvas, image, box, updates);
}
#endif

void FitPosition(int &x, int &y, int width, int height, const RECT &work)
{
	// Monitor origins can be negative. Compare against the last valid origin
	// instead of adding the window size to untrusted saved coordinates.
	if (x > work.right - width) x = work.right - width;
	if (y > work.bottom - height) y = work.bottom - height;
	if (x < work.left) x = work.left;
	if (y < work.top) y = work.top;
}

bool SizeWindow(HWND window, int width, int height)
{
	RECT rect, frame = {};
	MONITORINFO info = {sizeof(info)};
	if (!window || !ValidCanvas(width, height) || !GetWindowRect(window, &rect) ||
		!GetMonitorInfo(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info) ||
		!AdjustWindowRectEx(&frame, GetWindowLong(window, GWL_STYLE), GetMenu(window) != nullptr,
			GetWindowLong(window, GWL_EXSTYLE))) return false;

	const RECT &work = info.rcWork;
	const int borderX = frame.right - frame.left;
	const int borderY = frame.bottom - frame.top;
	const int maxW = work.right - work.left - borderX;
	const int maxH = work.bottom - work.top - borderY;
	if (maxW <= 0 || maxH <= 0) return false;
	if (width > maxW || height > maxH) {
		const auto fit = Viewport::Fit(maxW, maxH, width, height);
		width = fit.width;
		height = fit.height;
	}
	width += borderX;
	height += borderY;
	int x = rect.left, y = rect.top;
	FitPosition(x, y, width, height, work);
	return SetWindowPos(window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
}

bool SetMode(HWND window, int width, int height)
{
	if (!window || !ValidCanvas(width, height)) return false;
	if (output != window) Shutdown();
	output = window;
	owner = GetCurrentThreadId();
	RECT bounds = {};
	if (!GetClientRect(window, &bounds)) return false;
	if (bounds.right <= 0 || bounds.bottom <= 0) return false;
	HRESULT hr = PrepareTarget(width, height, bounds.right, bounds.bottom);
	if (hr == D2DERR_RECREATE_TARGET) {
		LoseTarget();
		hr = PrepareTarget(width, height, bounds.right, bounds.bottom);
	}
	if (FAILED(hr)) {
		LoseTarget();
		return false;
	}
	uploaded = presented = false;
	logical_width = width;
	logical_height = height;
	return true;
}

void Shutdown()
{
	LoseTarget();
	Release(factory);
	output = nullptr;
	owner = 0;
	logical_width = logical_height = 0;
	InterlockedExchange(&pending, 0);
	InterlockedExchange(&queued, 0);
}

Viewport GetViewport(HWND window)
{
	RECT client = {};
	GetClientRect(window, &client);
	return Viewport::Fit(client.right, client.bottom, logical_width, logical_height);
}

FrameBatch::FrameBatch(bool enable) : active(enable && GetCurrentThreadId() == owner)
{
	if (active) ++batch_depth;
}

FrameBatch::~FrameBatch()
{
	if (active && --batch_depth == 0) FlushPending();
}

void Repaint()
{
	// WM_PAINT can arrive in the middle of a batch of smaller updates.
	// Repaint the entire window without invalidating the source bitmap.
	if (GetCurrentThreadId() == owner) presented = false;
	FrameChanged();
}

void FrameChanged()
{
	if (!output) return;
	if (GetCurrentThreadId() == owner && batch_depth) {
		InterlockedExchange(&pending, 1);
		return;
	}
	// The cursor can write the primary buffer from its worker thread.
	// Only the window thread owns the Direct2D factory and device resources.
	if (GetCurrentThreadId() == owner && !drawing && GetTickCount() - last_frame >= 8) {
		Flush();
	} else {
		InterlockedExchange(&pending, 1);
		// An immediate flush can consume the changed pixels before the
		// message arrives. Reuse that message for subsequent changes.
		if (!InterlockedExchange(&queued, 1) && !PostMessage(output, PresentMessage, 0, 0)) {
			InterlockedExchange(&queued, 0);
		}
	}
}

bool Flush()
{
	if (GetCurrentThreadId() != owner || drawing) return false;
	InterlockedExchange(&pending, 0);
	return VisibleSurface && static_cast<DSurface *>(VisibleSurface)->Present();
}

void FlushPending()
{
	if (GetCurrentThreadId() == owner && !drawing && InterlockedExchange(&pending, 0) && VisibleSurface) {
		static_cast<DSurface *>(VisibleSurface)->Present();
	}
}

void OnPresentMessage()
{
	InterlockedExchange(&queued, 0);
	if (!batch_depth) FlushPending();
}

bool Present(const Pixel32 *pixels, int width, int height, int stride, const Damage *changes, const Scroll *scroll)
{
	if (GetCurrentThreadId() != owner || drawing) return false;
	if (!pixels || width != logical_width || height != logical_height || IsIconic(output)) return false;
	RECT client = {};
	if (!GetClientRect(output, &client) || client.right <= 0 || client.bottom <= 0) return false;

	bool shown = false;
	drawing = true;
#ifdef RA2_GAME_TESTS
	if (TestAdapter::index >= 0) {
		client.right = width;
		client.bottom = height;
	}
#endif
	const auto box = Viewport::Fit(client.right, client.bottom, width, height);
	for (int attempt = 0; attempt < 2; ++attempt) {
		std::optional<UploadPlan> updates;
		HRESULT hr = PrepareTarget(width, height, client.right, client.bottom);
		if (SUCCEEDED(hr)) {
			FrameTiming::Scope upload(FrameTiming::Upload);
			const bool nativeSize = box.width == width && box.height == height;
			hr = Upload(pixels, width, height, stride, changes, scroll, nativeSize, updates);
			uploaded = SUCCEEDED(hr);
		}
		if (SUCCEEDED(hr)) {
			FrameTiming::Scope draw(FrameTiming::Draw);
			auto *canvas = Canvas();
			// A camera move changes the whole output even if only its
			// newly uncovered strips had to cross the CPU/GPU boundary.
			const bool partial = preserves_contents && presented && updates && updates->count &&
				updates->area < width * height / 3 && (!scroll || !scroll->Active());
#ifdef RA2_DISPLAY_TESTS
			if (partial) ++D2DProbe::partial_draws;
#endif
			canvas->BeginDraw();
			DrawFrame(canvas, frame, box, partial ? &*updates : nullptr);
			hr = canvas->EndDraw();
			presented = SUCCEEDED(hr);
#ifdef RA2_GAME_TESTS
			if (SUCCEEDED(hr) && TestAdapter::index >= 0) hr = TestAdapter::Submit(pixels, stride);
#endif
		}
		if (SUCCEEDED(hr)) {
			shown = true;
			break;
		}
#ifdef RA2_GAME_TESTS
		if (TestAdapter::index >= 0) TestAdapter::failed = true;
#endif
		LoseTarget();
		if (hr != D2DERR_RECREATE_TARGET) {
			OutputDebugStringA("Direct2D frame upload or presentation failed.\n");
			break;
		}
	}
	if (shown) {
		last_frame = GetTickCount();
		FrameTiming::RecordPresent();
	}
#ifdef RA2_GAME_TESTS
	if (shown) FrameProfile::Present();
	if (shown) GameTest::Present(pixels, width, height, stride);
#endif
	drawing = false;
	return shown;
}

bool FromScreen(HWND window, int &x, int &y)
{
	POINT pt = {x, y};
	if (!ScreenToClient(window, &pt)) return false;
	x = pt.x;
	y = pt.y;
	return GetViewport(window).ToGame(x, y);
}

void SetCursorAt(HWND window, int x, int y)
{
	GetViewport(window).ToClient(x, y);
	POINT pt = {x, y};
	if (ClientToScreen(window, &pt)) SetCursorPos(pt.x, pt.y);
}

// Mouse messages for controls are expressed in the virtual screen space of
// the unscaled game window. Keep outside points beyond the controls' bounds
// so a captured button released in the letterbox cancels its press.
static bool MapScreen(POINT &point)
{
	if (!output || !ScreenToClient(output, &point)) return false;
	int x = point.x;
	int y = point.y;
	const bool inside = GetViewport(output).ToGame(x, y, false);
	point = POINT{x, y};
	return ClientToScreen(output, &point) && inside;
}

POINT LogicalScreenPoint(LPARAM coordinates)
{
	POINT point = {short(LOWORD(coordinates)), short(HIWORD(coordinates))};
	MapScreen(point);
	return point;
}

BOOL GetLogicalCursorPos(POINT *point)
{
	if (!point) return FALSE;
	if (!GetCursorPos(point)) {
		// Some dialog timers also query the pointer while the desktop is
		// inactive. Always leave them a point outside the logical client.
		*point = POINT{-1, -1};
		if (output) ClientToScreen(output, point);
		return FALSE;
	}
	MapScreen(*point);
	return TRUE;
}

HWND LogicalControlAt(POINT point)
{
	// ChildWindowFromPointEx first clips to the parent's physical client.
	// A downscaled dialog can have valid controls well beyond that box.
	if (!output) return nullptr;
	POINT root = point;
	if (!ScreenToClient(output, &root) || root.x < 0 || root.y < 0 ||
		root.x >= logical_width || root.y >= logical_height) return nullptr;
	HWND parent = output;
	for (;;) {
		HWND child = GetWindow(parent, GW_CHILD);
		for (; child; child = GetWindow(child, GW_HWNDNEXT)) {
			LONG style = GetWindowLong(child, GWL_STYLE);
			if (!(style & WS_VISIBLE) || (style & WS_DISABLED) ||
				(GetWindowLong(child, GWL_EXSTYLE) & WS_EX_TRANSPARENT)) continue;
			RECT bounds;
			if (GetWindowRect(child, &bounds) && PtInRect(&bounds, point)) break;
		}
		if (!child) return parent;
		parent = child;
	}
}

void TranslateMouse(MSG &msg)
{
	if (!output || msg.message < WM_MOUSEFIRST || msg.message > WM_MOUSELAST) return;
	if (msg.hwnd != output && !IsChild(output, msg.hwnd)) return;

	const bool wheel = msg.message == WM_MOUSEWHEEL || msg.message == WM_MOUSEHWHEEL;
	POINT pt = {short(LOWORD(msg.lParam)), short(HIWORD(msg.lParam))};
	if (!wheel && !ClientToScreen(msg.hwnd, &pt)) return;
	const bool inside = MapScreen(pt);
	if (!inside && (msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONDBLCLK ||
		msg.message == WM_RBUTTONDOWN || msg.message == WM_RBUTTONDBLCLK ||
		msg.message == WM_MBUTTONDOWN || msg.message == WM_MBUTTONDBLCLK ||
		msg.message == WM_XBUTTONDOWN || msg.message == WM_XBUTTONDBLCLK || wheel)) {
		msg.message = WM_NULL;
		return;
	}

	HWND target_window = GetCapture();
	if (!target_window || (target_window != output && !IsChild(output, target_window))) {
		target_window = inside ? LogicalControlAt(pt) : output;
	} else if (msg.message == WM_LBUTTONUP && target_window != output) {
		// A button uses its last WM_MOUSEMOVE to decide whether to click.
		// The mouse can leave it without an intervening move message.
		RECT bounds;
		char name[16];
		if (GetWindowRect(target_window, &bounds) && (!inside || !PtInRect(&bounds, pt)) &&
			GetClassNameA(target_window, name, sizeof(name)) && !lstrcmpiA(name, "Button")) {
			msg.hwnd = target_window;
			msg.message = WM_CANCELMODE;
			msg.wParam = msg.lParam = 0;
			msg.pt = pt;
			return;
		}
	}
	msg.hwnd = target_window ? target_window : output;
	msg.pt = pt;
	if (!wheel) {
		ScreenToClient(msg.hwnd, &pt);
		if (!inside && msg.hwnd == output) {
			pt.x = pt.x < 0 ? 0 : pt.x >= logical_width ? logical_width - 1 : pt.x;
			pt.y = pt.y < 0 ? 0 : pt.y >= logical_height ? logical_height - 1 : pt.y;
		}
	}
	msg.lParam = MAKELPARAM(pt.x, pt.y);
}
}
