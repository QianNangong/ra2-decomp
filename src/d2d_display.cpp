// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#include "d2d_display.h"
#ifdef RA2_GAME_TESTS
#include "../tests/game_driver.h"
#endif
#include <d2d1.h>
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
	bool software_target = false;
	const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE);
	volatile LONG pending = 0;
	volatile LONG queued = 0;
	DWORD last_frame = 0;
	bool drawing = false;

	template<class T>
	void Release(T *&object)
	{
		if (object) object->Release();
		object = nullptr;
	}

	void LoseTarget()
	{
		Release(frame);
		Release(target);
		software_target = false;
	}

	HRESULT PrepareResources(D2D1_SIZE_U bitmap, D2D1_SIZE_U client, bool software)
	{
		if (!target) {
			const auto type = software ? D2D1_RENDER_TARGET_TYPE_SOFTWARE : D2D1_RENDER_TARGET_TYPE_DEFAULT;
			const auto hwnd = D2D1::HwndRenderTargetProperties(output, client, D2D1_PRESENT_OPTIONS_IMMEDIATELY);
			const auto props = D2D1::RenderTargetProperties(type, format, 96, 96);
#ifdef RA2_DISPLAY_TESTS
			++(software ? D2DProbe::software_targets : D2DProbe::default_targets);
#endif
			const HRESULT hr = factory->CreateHwndRenderTarget(props, hwnd, &target);
			if (FAILED(hr)) return hr;
			software_target = software;
		} else {
			const auto size = target->GetPixelSize();
			if (size.width != client.width || size.height != client.height) {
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
		UINT limit = target->GetMaximumBitmapSize();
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
		const HRESULT hr = target->CreateBitmap(bitmap, D2D1::BitmapProperties(format, 96, 96), &next);
		if (FAILED(hr)) return hr;
		Release(frame);
		frame = next;
#ifdef RA2_DISPLAY_TESTS
		++D2DProbe::bitmaps;
#endif
		return S_OK;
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

void FrameChanged()
{
	if (!output) return;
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
	FlushPending();
}

bool Present(const Pixel32 *pixels, int width, int height, int stride)
{
	if (GetCurrentThreadId() != owner || drawing) return false;
	if (!pixels || width != logical_width || height != logical_height || IsIconic(output)) return false;
	RECT client = {};
	if (!GetClientRect(output, &client) || client.right <= 0 || client.bottom <= 0) return false;

	bool shown = false;
	drawing = true;
	const auto box = Viewport::Fit(client.right, client.bottom, width, height);
	const auto dest = D2D1::RectF(float(box.left), float(box.top),
		float(box.left + box.width), float(box.top + box.height));
	for (int attempt = 0; attempt < 2; ++attempt) {
		HRESULT hr = PrepareTarget(width, height, client.right, client.bottom);
		if (SUCCEEDED(hr)) hr = frame->CopyFromMemory(nullptr, pixels, stride);
		if (SUCCEEDED(hr)) {
			target->BeginDraw();
			target->Clear(D2D1::ColorF(D2D1::ColorF::Black));
			target->DrawBitmap(frame, dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
			hr = target->EndDraw();
		}
		if (SUCCEEDED(hr)) {
			shown = true;
			break;
		}
		LoseTarget();
		if (hr != D2DERR_RECREATE_TARGET) {
			OutputDebugStringA("Direct2D frame upload or presentation failed.\n");
			break;
		}
	}
	if (shown) last_frame = GetTickCount();
#ifdef RA2_GAME_TESTS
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
