// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "_surface.h"
#include "d2d_display.h"
#include "frame_damage.h"
#ifdef RA2_GAME_TESTS
#include "../tests/frame_profile.h"
#endif
#include <new>
#include "rect.h"
#include "geometry.h"
#include "dsurface.h"
#include "blit.h"
#include "dbgprint.h"
#include "fastmath.h"
#include "misc.h"
#include "swap.h"
#include <math.h>

// Damage relative to the other CPU page and damage awaiting output have
// different lifetimes. In particular, restoring the old sprite must get to
// the display once, but must not dirty the terrain again on the next frame.
struct DSurface::Changes {
	Display::Damage relative;
	Display::Damage outgoing;
	Display::Scroll scroll;
	int shiftX = 0, shiftY = 0;
	// The panel is copied independently of the battlefield. Remember
	// overlays written to its destination, including the software cursor.
	Display::Damage panel;
	bool isPanel = false;
	PanelArt retained[2] = {};
	const DSurface *panelSource = nullptr;
	int panelX = 0, panelWidth = 0;

	const DSurface *source = nullptr;
	int width = 0, height = 0;

	Changes()
	{
		relative.All();
		outgoing.All();
	}

	void Overlay(const Rect &r)
	{
		if (!panelSource || r.X >= panelX + panelWidth || r.X + r.Width <= panelX) return;
		const int left = r.X > panelX ? r.X : panelX;
		const int end = r.X + r.Width < panelX + panelWidth ? r.X + r.Width : panelX + panelWidth;
		panel.Add(left - panelX, r.Y, end - left, r.Height);
	}

	void Bind(const DSurface &page, const Rect &area)
	{
		if (source != &page || width != area.Width || height != area.Height) {
			relative.All();
			source = &page;
			width = area.Width;
			height = area.Height;
		}
	}
};

void DSurface::Track_Changes()
{
	if (!Damage && Width <= Display::Damage::Limit && Height <= Display::Damage::Limit)
		Damage = new (std::nothrow) Changes;
}

namespace {
	void CopyRegions(const Display::Damage &changes, const Rect &area, Pixel32 *dst, int width,
		const Pixel32 *src, int sourceWidth, Display::Damage *upload = nullptr, int dx = 0, int dy = 0)
	{
		const bool compare = upload && !changes.Full();
		if (upload && !compare) upload->Merge(changes);
		changes.Visit(area.X + area.Width, area.Y + area.Height, [=](Display::Region r) {
			if (r.left < area.X) r.left = area.X;
			if (r.top < area.Y) r.top = area.Y;
			if (r.left >= r.right || r.top >= r.bottom) return;
			const int span = r.right - r.left;
			const int bytes = span * sizeof(Pixel32);
			if (compare) {
				// Many sprites are submitted every tick without changing a
				// pixel. Compare only the candidates, never scan the screen.
				for (int y = r.top; y < r.bottom; ++y) {
					auto *out = dst + y * width + r.left;
					const auto *in = src + (y - dy) * sourceWidth + (r.left - dx);
					if (memcmp(out, in, bytes) == 0) continue;
					memcpy(out, in, bytes);
					upload->Add(r.left, y, span, 1);
				}
			} else if (span == width && width == sourceWidth) {
				memcpy(dst + r.top * width, src + (r.top - dy) * width, size_t(bytes) * (r.bottom - r.top));
			} else {
				for (int y = r.top; y < r.bottom; ++y) {
					memcpy(dst + y * width + r.left, src + (y - dy) * sourceWidth + (r.left - dx), bytes);
				}
			}
		});
#ifdef RA2_GAME_TESTS
		FrameProfile::CheckBlit(dst + area.Y * width + area.X, width,
			src + (area.Y - dy) * sourceWidth + (area.X - dx), sourceWidth, area.Width, area.Height);
#endif
	}
}

// A scrolling DIB has extra scanlines at both ends. Changing the pixel
// origin translates every retained pixel (including horizontal pans) without
// changing pitch. Recenter only when the viewport reaches a storage edge.
void DSurface::Make_Room(int delta)
{
	const int next = int(Pixels - Storage) + delta;
	if (next < 0 || next > 2 * MarginRows * Width) {
		Pixel32 *center = Storage + MarginRows * Width;
		memmove(center, Pixels, size_t(Stride()) * Height);
		Pixels = center;
	}
}

bool DSurface::Pan_Battlefield(DSurface &tiles, const Rect &area, int dx, int dy)
{
	if (!MarginRows || !tiles.MarginRows || !Damage || !tiles.Damage || &tiles == this ||
		IsPrimary || tiles.IsPrimary || LockCount || tiles.LockCount || Width != tiles.Width || Height != tiles.Height ||
		!area.Is_Valid() || area.X || area.Y || area.Width != Width || area.Height > Height ||
		dx <= -Width || dx >= Width || dy <= -area.Height || dy >= area.Height) return false;
	const int delta = -dy * Width - dx;
	if (abs(delta) > MarginRows * Width || abs(delta) > tiles.MarginRows * Width) return false;

	const int bottom = area.Height * Width;
	const int footer = (Height - area.Height) * Stride();

	Make_Room(delta);
	tiles.Make_Room(delta);
	Pixel32 *next = tiles.Pixels + delta;
	// The fast path keeps the page identities. TabClass remembers which
	// page has valid command buttons, so the footer must stay with its
	// page too. Exchanging it with the tile page would present a blank bar
	// the next time a tooltip or explosion uncrops the bottom of the frame.
	if (footer) memmove(next + bottom, tiles.Pixels + bottom, footer);
	const int top = dy > 0 ? dy : 0;
	const int end = area.Height + (dy < 0 ? dy : 0);
	if (top) memcpy(next, Pixels, top * Stride());
	if (dx) {
		const int x = dx > 0 ? 0 : Width + dx;
		for (int y = top; y < end; ++y) {
			memcpy(next + y * Width + x, Pixels + y * Width + x, abs(dx) * sizeof(Pixel32));
		}
	}
	if (end < area.Height) memcpy(next + end * Width, Pixels + end * Width, (area.Height - end) * Stride());
	if (footer) memmove(Pixels + delta + bottom, Pixels + bottom, footer);
	Pixels += delta;
	tiles.Pixels = next;

	// Both views moved by the same offset. Restore the previous foreground
	// at its new coordinates, plus newly uncovered strips, after the normal
	// depth, shroud and terrain passes have drawn into the tile page.
	const Display::Scroll scroll{dx, dy, Width, area.Height};
	Damage->Bind(tiles, area);
	Damage->relative.Merge(tiles.Damage->relative);
	auto moved = Damage->relative.Shifted(scroll);
	moved.AddEdges(scroll);
	Damage->relative = moved;
	tiles.Damage->relative.Clear();
	if (Damage->scroll.Active() || Damage->outgoing.Full()) {
		Damage->outgoing.All();
		Damage->scroll = {};
	} else {
		if (!Damage->outgoing.Empty()) Damage->outgoing = Damage->outgoing.Shifted(scroll);
		Damage->scroll = scroll;
	}
	return true;
}

bool DSurface::Restore_Terrain(DSurface &tiles, const Rect &area)
{
	if (!Damage || !tiles.Damage || IsPrimary || tiles.IsPrimary || this == &tiles ||
		area.X || area.Y || !area.Is_Valid() || area.Width != Width || Width != tiles.Width ||
		area.Height > Height || area.Height > tiles.Height) return false;

	Damage->Bind(tiles, area);
	Damage->relative.Merge(tiles.Damage->relative);
	CopyRegions(Damage->relative, area, Pixels, Width, tiles.Pixels, tiles.Width);
	Damage->outgoing.Merge(Damage->relative);
	Damage->relative.Clear();
	tiles.Damage->relative.Clear();
	return true;
}

// Translate just the battlefield in the retained front buffer. The new
// pointer already contains the overlapping tactical pixels. The fixed
// sidebar and footer need memmove in address order as they may overlap.
void DSurface::Scroll_Primary(const Display::Scroll &scroll)
{
	const int delta = -scroll.dy * Width - scroll.dx;
	Make_Room(delta);
	Pixel32 *next = Pixels + delta;
	const int first = scroll.height * Width;
	const int bytes = (Height - scroll.height) * Stride();
	if (delta > 0 && bytes) memmove(next + first, Pixels + first, bytes);
	if (scroll.width < Width) {
		for (int row = 0; row < scroll.height; ++row) {
			const int y = delta > 0 ? scroll.height - 1 - row : row;
			const int x = y * Width + scroll.width;
			memmove(next + x, Pixels + x, (Width - scroll.width) * sizeof(Pixel32));
		}
	}
	if (delta < 0 && bytes) memmove(next + first, Pixels + first, bytes);
	Pixels = next;
}

bool DSurface::Copy_Battlefield(DSurface &source, const Rect &dest, int dx, int dy, int field)
{
	if (!Damage || !source.Damage || !IsPrimary || source.IsPrimary ||
		!dest.Is_Valid() || source.Width > Width || source.Height > Height ||
		dx <= -source.Width || dx >= source.Width || dy <= -source.Height || dy >= source.Height) return false;
	if (dest.Height > source.Height - abs(dy)) return false;
	const int drawn = dest.Height + abs(dy);
	if (dest.X != (dx > 0 ? dx : 0) || dest.Y != (dy > 0 ? dy : 0) ||
		dest.Width != source.Width - abs(dx) || field < 1 || field > drawn) return false;
	const Rect area(0, 0, source.Width, field);
	// Include writes to the front buffer (mouse, sidebar, and modal UI).
	// They may already have been uploaded, but the game still has to
	// overwrite any of them that intersect its next tactical blit.
	EnterCriticalSection(&BufferGuard);
	Damage->Bind(source, area);
	Damage->Overlay(dest);
	auto scroll = source.Damage->scroll;

	// The field follows both camera motion and the change in shake since
	// the last blit. The command bar remains outside camera scrolling.
	const bool shaken = dx || dy || Damage->shiftX || Damage->shiftY;
	if (shaken) {
		if (scroll.Active() && (scroll.width != area.Width || scroll.height != field)) Damage->relative.All();
		scroll.dx += dx - Damage->shiftX;
		scroll.dy += dy - Damage->shiftY;
		scroll.width = area.Width;
		scroll.height = field;
	}
	if (scroll.Active()) {
		if (!MarginRows || LockCount || Damage->relative.Full() || source.Damage->outgoing.Full() ||
			scroll.height > area.Height || abs(scroll.dx) >= area.Width || abs(scroll.dy) >= scroll.height ||
			abs(scroll.dy * Width + scroll.dx) > MarginRows * Width) {
			Damage->relative.All();
		} else {
			Scroll_Primary(scroll);
			if (!Damage->relative.Empty()) Damage->relative = Damage->relative.Shifted(scroll);
			if (shaken) Damage->relative.AddEdges(scroll);
			Damage->relative.Add(0, scroll.height, area.Width, area.Height - scroll.height);
			// A second pan before presentation or an interrupted present
			// falls back to the retained CPU copy for the next upload.
			if (Damage->scroll.Active()) Damage->outgoing.All();
			Damage->scroll = scroll;
			if (!Damage->outgoing.Empty() && !Damage->outgoing.Full())
				Damage->outgoing.Merge(Damage->outgoing.Shifted(scroll));
			// GPU translation leaves the old edges, whereas the new CPU
			// origin exposes unrelated storage. Always upload those strips.
			Damage->outgoing.AddEdges(scroll);
		}
	}
	source.Damage->scroll = {};
	// A vertical shake can bring rows of the fixed bar into the moving
	// viewport, or expose rows that were outside the previous crop.
	const int repair = shaken ? abs(dy) + abs(Damage->shiftY) + abs(scroll.dy) : 0;
	const int from = repair < field ? field - repair : 0;
	Damage->relative.Add(0, from, area.Width, drawn - from);
	if (dx || dy) {
		Damage->relative.Merge(source.Damage->outgoing.Shifted({dx, dy, area.Width, drawn}));
	} else {
		Damage->relative.Merge(source.Damage->outgoing);
	}
	CopyRegions(Damage->relative, dest, Pixels, Width, source.Pixels, source.Width, &Damage->outgoing, dx, dy);
#ifdef RA2_GAME_TESTS
	FrameProfile::CheckBar(Pixels + field * Width, Width, source.Pixels + field * source.Width,
		source.Width, source.Height - field, !dy && (Damage->shiftY || (Damage->shiftX && !dx)), dx);
#endif
	Damage->shiftX = dx;
	Damage->shiftY = dy;
	Damage->relative.Clear();
	source.Damage->outgoing.Clear();
	const bool ready = LockCount == 0 && !Damage->outgoing.Empty();
	LeaveCriticalSection(&BufferGuard);
	if (ready) Display::FrameChanged();
	return true;
}

// The sidebar can request a complete redraw just to animate a single
// button. Its retained copy includes the old mouse and must stay exact.
void DSurface::Copy_Panel(DSurface &panel, int x)
{
	if (!IsPrimary || !Damage || panel.IsPrimary || x < 0 || panel.Width > Width - x || panel.Height > Height) {
		Blit_From(Rect(x, 0, panel.Width, panel.Height), panel, panel.Get_Rect());
		return;
	}
	EnterCriticalSection(&BufferGuard);
	// The credit tab requests a full panel blit even on idle frames.
	// Combine actual sidebar writes with any overlays on its destination.
	if (!panel.Damage || Damage->panelSource != &panel || Damage->panelX != x) {
		Damage->panel.All();
		Damage->panelSource = &panel;
		Damage->panelWidth = panel.Width;
		Damage->panelX = x;
	}
	if (panel.Damage) {
		panel.Damage->Bind(*this, panel.Get_Rect());
		Damage->panel.Merge(panel.Damage->relative);
		panel.Damage->relative.Clear();
	}
	Damage->panel.Visit(panel.Width, panel.Height, [&](Display::Region r) {
		const int span = r.right - r.left;
		const int bytes = span * sizeof(Pixel32);
		for (int y = r.top; y < r.bottom; ++y) {
			auto *out = Pixels + y * Width + x + r.left;
			const auto *in = panel.Pixels + y * panel.Width + r.left;
			if (!memcmp(out, in, bytes)) continue;
			memcpy(out, in, bytes);
			Damage->relative.Add(x + r.left, y, span, 1);
			Damage->outgoing.Add(x + r.left, y, span, 1);
		}
	});
	Damage->panel.Clear();
#ifdef RA2_GAME_TESTS
	FrameProfile::CheckBlit(Pixels + x, Width, panel.Pixels, panel.Width, panel.Width, panel.Height);
#endif
	const bool ready = LockCount == 0 && !Damage->outgoing.Empty();
	LeaveCriticalSection(&BufferGuard);
	if (ready) Display::FrameChanged();
}

DSurface::DSurface(int width, int height, unsigned char, bool) : DSurface(width, height, Layout::Fixed)
{
}

DSurface::DSurface(int width, int height, Layout layout) : BASECLASS(width, height)
{
	InitializeCriticalSection(&BufferGuard);
	if (width <= 0 || height <= 0 || 1LL * width * height > INT_MAX / 4) return;

	// A top-down DIB keeps Win32 text and CPU drawing on the very same pixels.
	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width;
	if (layout != Layout::Fixed) Track_Changes();
	if (layout == Layout::Panel && Damage) Damage->isPanel = true;
	if (layout == Layout::Scrolling && Damage) MarginRows = 128;
	info.bmiHeader.biHeight = -(height + 2 * MarginRows);
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;
	void *bits = nullptr;
	Bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (!Bitmap && MarginRows) {
		MarginRows = 0;
		info.bmiHeader.biHeight = -height;
		Bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	}
	Storage = static_cast<Pixel32 *>(bits);
	if (Storage) Pixels = Storage + MarginRows * Width;
}

DSurface::~DSurface()
{
	if (DrawingDC) ReleaseDC(DrawingDC);
	if (Bitmap) DeleteObject(Bitmap);
	delete Damage;
	DeleteCriticalSection(&BufferGuard);
}

DSurface *DSurface::Create_Primary(DSurface **backsurface)
{
	DSurface *screen = new DSurface(VideoModeWidth, VideoModeHeight, Layout::Scrolling);
	if (!screen || screen->Is_Lost()) {
		delete screen;
		return nullptr;
	}
	if (backsurface) {
		*backsurface = new DSurface(VideoModeWidth, VideoModeHeight);
		if (!*backsurface || (*backsurface)->Is_Lost()) {
			delete *backsurface;
			*backsurface = nullptr;
			delete screen;
			return nullptr;
		}
	}
	screen->IsPrimary = true;
	return screen;
}

HDC DSurface::GetDC()
{
	if (!Lock()) return nullptr;
	if (DrawingDC != nullptr || (MarginRows && Pixels != Storage && LockCount > 1)) {
		Unlock();
		return nullptr;
	}
	// GDI addresses the physical DIB starting at byte zero.
	if (MarginRows && Pixels != Storage) {
		memmove(Storage, Pixels, size_t(Stride()) * Height);
		Pixels = Storage;
	}
	DrawingDC = CreateCompatibleDC(nullptr);
	if (DrawingDC) {
		OriginalBitmap = SelectObject(DrawingDC, Bitmap);
		if (OriginalBitmap) return DrawingDC;
		DeleteDC(DrawingDC);
		DrawingDC = nullptr;
	}
	Unlock();
	return nullptr;
}

int DSurface::ReleaseDC(HDC dc)
{
	if (!dc || dc != DrawingDC) return 0;
	GdiFlush();
	SelectObject(DrawingDC, OriginalBitmap);
	DeleteDC(DrawingDC);
	DrawingDC = nullptr;
	OriginalBitmap = nullptr;
	return Unlock();
}

bool DSurface::Can_Lock(int x, int y) const
{
	return Pixels && unsigned(x) < unsigned(Width) && unsigned(y) < unsigned(Height);
}

void *DSurface::Lock(Point2D point) const
{
	return Lock_Region(point, Get_Rect());
}

void *DSurface::Lock_Region(Point2D point, const Rect &area) const
{
	if (!Can_Lock(point.X, point.Y)) return nullptr;
	if (IsPrimary) EnterCriticalSection(&BufferGuard);
	++LockCount;
	Mark_Changed(area);
	return Pixels + point.Y * Width + point.X;
}

bool DSurface::Has_Panel_Art(const PanelArt &art) const
{
	if (!Damage || !Damage->isPanel || !art.image) return false;
	for (const auto &p : Damage->retained) {
		if (p.image == art.image && p.palette == art.palette && p.top == art.top &&
			p.height == art.height && p.value == art.value && p.color == art.color) return true;
	}
	return false;
}

void DSurface::Keep_Panel_Art(const PanelArt &art)
{
	if (!Damage || !Damage->isPanel || !art.image || !art.palette ||
		art.top < 0 || art.height <= 0 || art.height > Height - art.top) return;
	PanelArt *slot = nullptr;
	for (auto &p : Damage->retained) {
		if (!p.image || p.top == art.top) slot = &p;
		if (p.image && p.top == art.top) break;
	}
	if (slot) *slot = art;
}

void DSurface::Mark_Changed(const Rect &area) const
{
	if (Damage && area.Is_Valid()) {
		if (IsPrimary) Damage->Overlay(area);
		if (Damage->isPanel) {
			for (auto &p : Damage->retained) {
				if (p.image && (area.Y < 0 || area.Y > Height - area.Height ||
					(area.Y < p.top + p.height && area.Y + area.Height > p.top))) p.image = nullptr;
			}
		}
		if (area.Width == Width && area.Height == Height) {
			Damage->relative.All();
			Damage->outgoing.All();
		} else {
			Damage->relative.Add(area.X, area.Y, area.Width, area.Height);
			Damage->outgoing.Add(area.X, area.Y, area.Width, area.Height);
		}
	}
}

bool DSurface::Unlock() const
{
	if (LockCount <= 0) return false;
	const bool complete = --LockCount == 0;
	if (IsPrimary) {
		const bool ready = complete && (!Damage || !Damage->outgoing.Empty());
		LeaveCriticalSection(&BufferGuard);
		if (ready) Display::FrameChanged();
	}
	return true;
}

bool DSurface::Present() const
{
	if (!IsPrimary) return false;
	EnterCriticalSection(&BufferGuard);
	const bool shown = LockCount == 0 && Display::Present(Pixels, Width, Height, Stride(),
		Damage ? &Damage->outgoing : nullptr, Damage ? &Damage->scroll : nullptr);
	if (shown && Damage) {
		Damage->outgoing.Clear();
		Damage->scroll = {};
	}
	LeaveCriticalSection(&BufferGuard);
	return shown;
}

// FUNCTION: GAMEMD 0x004BBB00
void DSurface::Build_Remap_Table(Pixel32 * table, int count, PaletteClass const & palette)
{
	if (count >= 1) {
		int i = count - 1;

		if (i >= 0) {
			int dividend = 0;

			i++;
			do {
				int intensity = count > 1 ? dividend / (count - 1) : 65536;

				for (int index = 0; index < 256; index++) {
					const RGBClass *rgb = &palette[index];
					int r = (rgb->Get_Red() * intensity) >> 16;
					int g = (rgb->Get_Green() * intensity) >> 16;
					int b = (rgb->Get_Blue() * intensity) >> 16;

					r = MIN(r, 255);
					g = MIN(g, 255);
					b = MIN(b, 255);

					*table = Build_Hicolor_Pixel(r, g, b);
					table++;
				}

				dividend += 131072;
				i--;
			} while (i);
		}
	}
}

// FUNCTION: GAMEMD 0x004BBCA0
bool DSurface::Draw_Depth_Glow_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, int glow_strength, int start_depth, int end_depth, bool write_depth)
{
	if (!DepthBuffer) return false;
	Point2D start;
	Point2D end;

	Rect rect = Intersect(cliprect, Get_Rect());
	if (rect.Width != 0 || rect.Height != 0) {

	start = Bias_To(startpoint, rect);
	end = Bias_To(endpoint, rect);
	int z2 = end_depth;
	int z1 = start_depth;

	if (start.X > end.X) {
		swap(start, end);
		z1 = end_depth;
		z2 = start_depth;
	}

	int px = start.X;
	int py = start.Y;
	Point2D origend = end;

	if (Clip_Line_To_Rect(start, end, rect)) {

	int zend = z2;
	int zstart = z1;

	if (end.X != origend.X || end.Y != origend.Y) {
		unsigned int amount = abs((int)((double)Distance(Point2D(px, py), end) / (double)Distance(Point2D(px, py), origend) * (double)(z1 - z2)));
		if (z1 < z2) {
			zend = z1 + amount;
		} else {
			zend = z1 - amount;
		}
	}

	if (start.X != px || start.Y != py) {
		Point2D clipped_point(start.X - origend.X, start.Y - origend.Y);
		int clipped = clipped_point.Length();
		Point2D full_point(px - origend.X, py - origend.Y);
		unsigned int amount = abs((int)((double)clipped / (double)full_point.Length() * (double)(z1 - z2)));
		if (z2 > z1) {
			zstart = z2 - amount;
		} else {
			zstart = z2 + amount;
		}
	}

	void * buffer = Lock_Line(start, start, end);

	if (DepthBuffer != NULL) {

	Point2D point = start;
	point.Y -= DepthBuffer->Get_Bounds().Y;
	unsigned short * zbuffer = (unsigned short *)DepthBuffer->Get_Buffer_Offset(point);

	int start_y = start.Y;
	int zwrap = -1;
	ZBuffer * depth_buffer = DepthBuffer;
	unsigned short z = (unsigned short)(zstart + (short)(depth_buffer->Get_Bounds().Y + depth_buffer->Get_Scroll()) - start_y - rect.Y);
	int zwidth = depth_buffer->Get_Buffer_Width();

	if (buffer != NULL) {

	int dx = end.X - start.X;
	int xcount = dx;
	int dy = end.Y - start.Y;
	int dz = zend - zstart;

	int pitch = Stride();
	if (dy < 0) {
		pitch = -pitch;
		zwidth = -zwidth;
		zwrap = 1;
	}

	int zstep = 1;
	int abs_dy = abs(dy);
	if (dz < 0) {
		zstep = -1;
	}

	int dy2 = 2 * abs_dy;
	int abs_dz = abs(dz);
	int dx2 = 2 * dx;
	int dz2 = 2 * abs_dz;

	if (abs_dz > dx && abs_dz > abs_dy) {

		int xdelta = dy2 - abs_dz;
		int ydelta = dx2 - abs_dz;
		if (abs_dz > 0) {
			int offset = 0;
			for (int i = abs_dz; i != 0; i--) {

				if ((unsigned short)z < *zbuffer) {
					RGBClass rgb = Deconstruct_Hicolor_Pixel(*(Pixel32 *)((char *)buffer + offset));
					int red = rgb.Get_Red();
					int green = rgb.Get_Green();
					red += (glow_strength * red) >> 8;
					green += (glow_strength * green) >> 8;
					int blue = rgb.Get_Blue();
					blue += (glow_strength * blue) >> 8;
					*(Pixel32 *)((char *)buffer + offset) = Build_Hicolor_Pixel((red > 255) ? 255 : red, (green > 255) ? 255 : green, (blue > 255) ? 255 : blue);
					if (write_depth) {
						*zbuffer = (unsigned short)z;
					}
				}

				if (xdelta > 0) {
					buffer = (unsigned char *)buffer + pitch;
					xdelta -= dz2;
					zbuffer += zwidth;
					if (zwidth > 0) {
						zbuffer = Blit_Wrap_Z_Buffer(zbuffer);
					} else {
						zbuffer = (unsigned short *)DepthBuffer->Wrap_Underflow((unsigned int)zbuffer);
					}
					z += zwrap;
				}

				if (ydelta > 0) {
					zbuffer++;
					offset += sizeof(Pixel32);
					zbuffer = Blit_Wrap_Z_Buffer(zbuffer);
					ydelta -= dz2;
				}

				z += zstep;
				ydelta += dx2;
				xdelta += dy2;
			}
		}

	} else if (dx > abs_dy) {

		int offset = 0;
		int ydelta = dy2 - dx;
		int zdelta = dz2 - dx;
		if (dx > 0) {
			do {

				if ((unsigned short)z < *zbuffer) {
					RGBClass rgb = Deconstruct_Hicolor_Pixel(*((Pixel32 *)buffer + offset));
					int red = rgb.Get_Red();
					int green = rgb.Get_Green();
					red += (glow_strength * red) >> 8;
					green += (glow_strength * green) >> 8;
					int blue = rgb.Get_Blue();
					blue += (glow_strength * blue) >> 8;
					*((Pixel32 *)buffer + offset) = Build_Hicolor_Pixel((red > 255) ? 255 : red, (green > 255) ? 255 : green, (blue > 255) ? 255 : blue);
					if (write_depth) {
						*zbuffer = (unsigned short)z;
					}
				}

				if (ydelta > 0) {
					buffer = (unsigned char *)buffer + pitch;
					ydelta -= dx2;
					zbuffer += zwidth;
					if (zwidth > 0) {
						zbuffer = Blit_Wrap_Z_Buffer(zbuffer);
					} else {
						zbuffer = (unsigned short *)DepthBuffer->Wrap_Underflow((unsigned int)zbuffer);
					}
					z += zwrap;
				}

				if (zdelta > 0) {
					z += zstep;
					zdelta -= dx2;
				}

				zbuffer++;
				ydelta += dy2;
				zdelta += dz2;
				zbuffer = Blit_Wrap_Z_Buffer(zbuffer);

			} while (++offset < xcount);
		}
	} else {

		int xdelta = dx2 - abs_dy;
		int zdelta = dz2 - abs_dy;
		if (abs_dy > 0) {
			int offset = 0;
			for (int i = abs_dy; i != 0; i--) {

				if ((unsigned short)z < *zbuffer) {
					RGBClass rgb = Deconstruct_Hicolor_Pixel(*(Pixel32 *)((char *)buffer + offset));
					int red = rgb.Get_Red();
					int green = rgb.Get_Green();
					red += (glow_strength * red) >> 8;
					green += (glow_strength * green) >> 8;
					int blue = rgb.Get_Blue();
					blue += (glow_strength * blue) >> 8;
					*(Pixel32 *)((char *)buffer + offset) = Build_Hicolor_Pixel((red > 255) ? 255 : red, (green > 255) ? 255 : green, (blue > 255) ? 255 : blue);
					if (write_depth) {
						*zbuffer = (unsigned short)z;
					}
				}

				if (xdelta > 0) {
					zbuffer++;
					offset += sizeof(Pixel32);
					zbuffer = Blit_Wrap_Z_Buffer(zbuffer);
					xdelta -= dy2;
				}

				if (zdelta > 0) {
					z += zstep;
					zdelta -= dy2;
				}

				xdelta += dx2;
				zdelta += dz2;
				buffer = (unsigned char *)buffer + pitch;
				zbuffer += zwidth;
				if (zwidth > 0) {
					zbuffer = Blit_Wrap_Z_Buffer(zbuffer);
				} else {
					zbuffer = (unsigned short *)DepthBuffer->Wrap_Underflow((unsigned int)zbuffer);
				}
				z += zwrap;
			}
		}

	}

	Unlock();
	return(true);

	}
	}
	}
	}

	return(false);
}

int __fastcall Brighten_Hicolor_Pixel(RGBClass const * rgb, int red_add, int green_add, int blue_add);

namespace {

// Endpoints are relative to the caller's clip rectangle. The color buffer uses
// absolute coordinates, while depth and illumination are independently scrolled
// 16-bit rings. Sample the rings at the exact pixel being written, including
// the second pixel of an antialiased line.
template<bool Smooth, class Paint>
bool Draw_Lit_Line(DSurface & surface, Rect const & bounds, Point2D from, Point2D to,
	int from_z, int to_z, bool write_depth, Paint paint)
{
	if (!DepthBuffer || !AlphaBuffer) return false;
	const Rect & depth_bounds = DepthBuffer->Get_Bounds();
	const Rect & light_bounds = AlphaBuffer->Get_Bounds();
	const Rect clip = Intersect(Intersect(surface.Get_Rect(), bounds), Intersect(depth_bounds, light_bounds));
	if (!clip.Is_Valid()) return false;

	from += bounds.Top_Left();
	to += bounds.Top_Left();
	if (from.X > to.X) {
		swap(from, to);
		swap(from_z, to_z);
	}
	Point2D start = from, end = to;
	if (!Clip_Line_To_Rect(start, end, clip)) return false;

	// Preserve the depth gradient when the visible segment starts off screen.
	const int width = to.X - from.X, height = to.Y - from.Y;
	const bool horizontal = width > abs(height);
	const int span = horizontal ? width : height;
	if (!span) return false;
	auto depth_at = [&](Point2D point) {
		const int offset = horizontal ? point.X - from.X : point.Y - from.Y;
		return from_z + int(1LL * (to_z - from_z) * offset / span);
	};
	const int first_z = depth_at(start), last_z = depth_at(end);
	const int dx = end.X - start.X, dy = abs(end.Y - start.Y);
	const int step_y = end.Y < start.Y ? -1 : 1;
	const bool along_x = dx > dy;
	const int steps = along_x ? dx : dy;
	const int minor = along_x ? dy : dx;
	const int pitch = surface.Stride() / int(sizeof(Pixel32));
	auto * pixels = static_cast<Pixel32 *>(surface.Lock_Line(Point2D(0, 0), start, end));
	if (!pixels) return false;

	auto sample = [&](int x, int y, int depth, int weight) {
		if (!weight || unsigned(x - clip.X) >= unsigned(clip.Width) ||
			unsigned(y - clip.Y) >= unsigned(clip.Height)) return;
		const Point2D position(x, y);
		const Point2D local = position - depth_bounds.Top_Left();
		auto * z = reinterpret_cast<unsigned short *>(DepthBuffer->Get_Buffer_Offset(local));
		const auto value = static_cast<unsigned short>(depth + DepthBuffer->Get_Scroll_Delta(local.Y));
		if (!z || value >= *z) return;
		const auto * light = reinterpret_cast<unsigned short *>(AlphaBuffer->Get_Buffer_Offset(position - light_bounds.Top_Left()));
		if (!light || !*light) return;
		auto & pixel = pixels[y * pitch + x];
		pixel = paint(pixel, *light, weight);
		if (write_depth) *z = value;
	};

	// Leave the far endpoint for the next segment, unless the line runs
	// off the canvas. Use an exact remainder to avoid drift on long lines.
	int x = start.X, y = start.Y, remainder = 0;
	const int extra_x = along_x ? 0 : 1, extra_y = along_x ? step_y : 0;
	for (int i = 0; i < steps; ++i) {
		const int depth = first_z + int(1LL * (last_z - first_z) * i / steps);
		if constexpr (Smooth) {
			const int fraction = 256 * remainder / steps;
			sample(x, y, depth, 256 - fraction);
			sample(x + extra_x, y + extra_y, depth, fraction);
		} else {
			const bool adjacent = remainder * 2 > steps;
			sample(x + (adjacent ? extra_x : 0), y + (adjacent ? extra_y : 0), depth, 256);
		}
		if (along_x) ++x;
		else y += step_y;
		remainder += minor;
		if (remainder >= steps) {
			remainder -= steps;
			x += extra_x;
			y += extra_y;
		}
	}
	if (!steps || end != to) sample(end.X, end.Y, last_z, 256);
	surface.Unlock();
	return true;
}

int Light_Channel(int value, int light)
{
	// 127 is the neutral alpha-buffer value. Highlights must saturate
	// in their own channel before packing back into a BGRX pixel.
	const int scaled = (value * light + 63) / 127;
	return scaled > 255 ? 255 : scaled;
}

template<int Scale = 256>
Pixel32 Blend_Lit_Line(RGBClass const & source, Pixel32 background, int light, int weight)
{
	auto channel = [&](int value, int shift) {
		const int previous = (background >> shift) & 255;
		return (Light_Channel(value, light) * weight + previous * (Scale - weight) + Scale / 2) / Scale;
	};
	return Pack_RGB32(channel(source.Get_Red(), 16), channel(source.Get_Green(), 8), channel(source.Get_Blue(), 0));
}

} // namespace

// FUNCTION: GAMEMD 0x004BC750
bool DSurface::Draw_Depth_Antialiased_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass & color, int start_depth, int end_depth, bool write_depth, bool blend_red, bool blend_green, bool blend_blue, float intensity)
{
	const Pixel32 mask = Pack_RGB32(blend_red ? 255 : 0, blend_green ? 255 : 0, blend_blue ? 255 : 0);
	if (!mask || !(intensity > 0)) return false;
	if (intensity > 1) intensity = 1;
	return Draw_Lit_Line<true>(*this, cliprect, startpoint, endpoint, start_depth, end_depth, write_depth,
		[&](Pixel32 previous, int light, int coverage) {
			// Equivalent to the original cubic falloff table, without
			// indexing outside its 0..256 domain when intensity is high.
			const int delta = int(coverage * intensity) - 128;
			const int weight = 128 + ((delta * delta * delta) >> 14);
			const Pixel32 result = Blend_Lit_Line(color, previous, light, weight);
			return (result & mask) | (previous & ~mask);
		});
}

// FUNCTION: GAMEMD 0x004BDF00
bool DSurface::DrawRGBMultiplyingLine(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass const & color, float intensity, int start_depth, int end_depth)
{
	if (!(intensity > 0)) return false;
	if (intensity > 1) intensity = 1;
	const int r = int(color.Get_Red() * intensity);
	const int g = int(color.Get_Green() * intensity);
	const int b = int(color.Get_Blue() * intensity);
	if (!(r | g | b)) return false;
	return Draw_Lit_Line<false>(*this, cliprect, startpoint, endpoint, start_depth, end_depth, false,
		[&](Pixel32 previous, int light, int) {
			const RGBClass rgb = Deconstruct_Hicolor_Pixel(previous);
			return Brighten_Hicolor_Pixel(&rgb, (light * r) / 127, (light * g) / 127, (light * b) / 127);
		});
}

// FUNCTION: GAMEMD 0x004BE9D0
int __fastcall Brighten_Hicolor_Pixel(RGBClass const * rgb, int red_add, int green_add, int blue_add)
{
	int red = rgb->Get_Red() + red_add;
	int green = rgb->Get_Green() + green_add;
	int blue = rgb->Get_Blue() + blue_add;
	int excess = 0;
	int full = 0;

	if (red >= 255) {
		full = 1;
		excess = red - 255;
	}
	if (green >= 255) {
		full++;
		excess += green - 255;
	}
	if (blue >= 255) {
		full++;
		excess += blue - 255;
	}
	if (full != 0 && full < 3) {
		if (full == 1) {
			excess >>= 1;
		}
		if (red < 255) red += excess;
		if (green < 255) green += excess;
		if (blue < 255) blue += excess;
	}
	if (blue > 255) blue = 255;
	if (green > 255) green = 255;
	if (red > 255) red = 255;
	return(DSurface::Build_Hicolor_Pixel(red, green, blue));
}

// FUNCTION: GAMEMD 0x004BEAC0
bool DSurface::Draw_Trail_Line(Rect const & cliprect, Point2D & startpoint, Point2D & endpoint, RGBClass & color, int alpha, int start_height, int end_height)
{
	if (alpha <= 0) return false;
	const int weight = alpha > 255 ? 255 : alpha;
	return Draw_Lit_Line<false>(*this, cliprect, startpoint, endpoint, start_height, end_height, false,
		[&](Pixel32 previous, int light, int) {
			return Blend_Lit_Line<255>(color, previous, light, weight);
		});
}

// FUNCTION: GAMEMD 0x004BF750
bool DSurface::Draw_Ping_Pong_Gradient_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass const & start_color, RGBClass const & end_color, float & gradient_step, float & gradient_position) const
{
	Rect clipped_rect = Intersect(cliprect, Get_Rect());

	Point2D start = Bias_To(startpoint, clipped_rect);
	Point2D end = Bias_To(endpoint, clipped_rect);

	if (!Clip_Line_To_Rect(start, end, clipped_rect)) return(false);

	if (start.X > end.X) {
		swap(start, end);
	}

	{

		void * buffer = Lock_Line(start, start, end);
		if (buffer != NULL) {

			if (start.Y == end.Y) {
				for (int i = 0; i <= end.X - start.X; i++) {
					RGBClass gradient_color = RGBClass(NoInitClass()).Lerp(start_color, end_color, gradient_position);

					*((Pixel32 *)buffer + i) = DSurface::Build_Hicolor_Pixel(gradient_color);

					gradient_position += gradient_step;
					if (gradient_position < 0.0f && gradient_step < 0.0f) {
						gradient_position = 0.0f;
						gradient_step = -gradient_step;
					} else if (gradient_position > 1.0f && gradient_step > 0.0f) {
						gradient_position = 1.0f;
						gradient_step = -gradient_step;
					}
				}

			} else if (start.X == end.X) {
				int pitch = start.Y > end.Y ? -Stride() : Stride();

				int dy = abs(end.Y - start.Y);
				for (int i = 0; i <= dy; i++) {
					RGBClass gradient_color = RGBClass(NoInitClass()).Lerp(start_color, end_color, gradient_position);

					*(Pixel32 *)buffer = DSurface::Build_Hicolor_Pixel(gradient_color);

					gradient_position += gradient_step;
					if (gradient_position < 0.0f && gradient_step < 0.0f) {
						gradient_position = 0.0f;
						gradient_step = -gradient_step;
					} else if (gradient_position > 1.0f && gradient_step > 0.0f) {
						gradient_position = 1.0f;
						gradient_step = -gradient_step;
					}

					buffer = (unsigned char *)buffer + pitch;
				}
			} else {
				int dx = end.X - start.X;
				int dy = end.Y - start.Y;
				int pitch = Stride();
				if (dy < 0) {
					pitch = -pitch;
				}

				dy = abs(dy);
				int dx2 = 2 * dx;
				int dy2 = 2 * dy;

				if (dx > dy) {
					int delta = dy2 - dx;

					for (int i = 0; i <= dx; i++) {
						RGBClass gradient_color = RGBClass(NoInitClass()).Lerp(start_color, end_color, gradient_position);

						*((Pixel32 *)buffer + i) = DSurface::Build_Hicolor_Pixel(gradient_color);

						gradient_position += gradient_step;
						if (gradient_position < 0.0f && gradient_step < 0.0f) {
							gradient_position = 0.0f;
							gradient_step = -gradient_step;
						} else if (gradient_position > 1.0f && gradient_step > 0.0f) {
							gradient_position = 1.0f;
							gradient_step = -gradient_step;
						}

						if (delta > 0) {
							buffer = (unsigned char *)buffer + pitch;
							delta -= dx2;
						}

						delta += dy2;

					}
				} else {
					int delta = dx2 - dy;
					int k = 0;

					for (int i = 0; i <= dy; i++) {
						RGBClass gradient_color = RGBClass(NoInitClass()).Lerp(start_color, end_color, gradient_position);

						*((Pixel32 *)buffer + k) = DSurface::Build_Hicolor_Pixel(gradient_color);

						gradient_position += gradient_step;
						if (gradient_position < 0.0f && gradient_step < 0.0f) {
							gradient_position = 0.0f;
							gradient_step = -gradient_step;
						} else if (gradient_position > 1.0f && gradient_step > 0.0f) {
							gradient_position = 1.0f;
							gradient_step = -gradient_step;
						}

						if (delta > 0) {
							k++;
							delta -= dy2;
						}

						delta += dx2;
						buffer = (unsigned char *)buffer + pitch;
					}
				}
			}

			Unlock();
			return(true);
		}
	}
	return(false);
}

// FUNCTION: GAMEMD 0x004BFD30
bool DSurface::Draw_Depth_Shaded_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, unsigned color, int start_depth, int end_depth, bool write_depth)
{
	const RGBClass rgb = Deconstruct_Hicolor_Pixel(color);
	return Draw_Lit_Line<false>(*this, cliprect, startpoint, endpoint, start_depth, end_depth, write_depth,
		[&](Pixel32, int light, int) {
			return light == 127 ? color : Pack_RGB32(Light_Channel(rgb.Get_Red(), light),
				Light_Channel(rgb.Get_Green(), light), Light_Channel(rgb.Get_Blue(), light));
		});
}

// FUNCTION: GAMEMD 0x004C0750
int DSurface::Draw_Masked_Dashed_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool pattern[], int offset, bool draw_on_zero_alpha)
{
	Point2D start = startpoint;
	Point2D end = endpoint;
	int pattern_step = 1;

	if (!AlphaBuffer) return offset;

	if (start.X > end.X) {
		swap(start, end);
		int dx = abs(start.X - end.X);
		int dy = abs(start.Y - end.Y) + 1;
		if (dx < dy) {
			dx = dy;
		}
		offset = (offset + dx) % 16;
		pattern_step = -1;
	}

	Point2D point = start;
	point.Y -= AlphaBuffer->Get_Bounds().Y;
	unsigned short * abuffer = (unsigned short *)AlphaBuffer->Get_Buffer_Offset(point);
	int astride = AlphaBuffer->Get_Buffer_Width();
	if (start.Y > end.Y) astride = -astride;

	void * buffer = Lock_Line(start, start, end);
	if (buffer != NULL) {
		if (draw_on_zero_alpha) {

			if (start.Y == end.Y) {

				for (int i = 0; i <= end.X - start.X; i++, offset += pattern_step) {
					if (offset < 0) {
						offset += 16;
					}
					if (offset >= 16) {
						offset -= 16;
					}

					if (pattern[offset] && *abuffer == 0) {
						*((Pixel32 *)buffer + i) = color;
					}

					if (astride > 0) {
						abuffer++;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
					} else {
						abuffer++;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
					}
				}
			} else if (start.X == end.X) {
				int pitch = start.Y > end.Y ? -Stride() : Stride();

				int dy = abs(end.Y - start.Y);
				for (int i = 0; i <= dy; i++, offset += pattern_step) {
					if (offset < 0) {
						offset += 16;
					}
					if (offset >= 16) {
						offset -= 16;
					}

					if (pattern[offset] && *abuffer == 0) {
						*(Pixel32 *)buffer = color;
					}

					buffer = (unsigned char *)buffer + pitch;

					if (astride > 0) {
						abuffer += astride;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
					} else {
						abuffer += astride;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
					}
				}
			} else {
				int dx = end.X - start.X;
				int dy = end.Y - start.Y;
				int pitch = Stride();
				if (dy < 0) {
					pitch = -pitch;
				}

				dy = abs(dy);
				int dx2 = 2 * dx;
				int dy2 = 2 * dy;

				if (dx > dy) {

					int delta = dy2 - dx;

					for (int i = 0; i < dx; i++, offset += pattern_step) {
						if (offset < 0) {
							offset += 16;
						}
						if (offset >= 16) {
							offset -= 16;
						}

						if (pattern[offset] && *abuffer == 0) {
							*((Pixel32 *)buffer + i) = color;
						}

						if (delta > 0) {
							buffer = (unsigned char *)buffer + pitch;
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							delta -= dx2;
						}

						delta += dy2;

						if (astride > 0) {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}
					}
				} else {
					int delta = dx2 - dy;
					int k = 0;

					for (int i = 0; i < dy; i++, offset += pattern_step) {
						if (offset < 0) {
							offset += 16;
						}
						if (offset >= 16) {
							offset -= 16;
						}

						if (pattern[offset] && *abuffer == 0) {
							*((Pixel32 *)buffer + k) = color;
						}

						if (delta > 0) {
							k++;
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							delta -= dy2;
						}

						delta += dx2;
						buffer = (unsigned char *)buffer + pitch;

						if (astride > 0) {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}
					}
				}
			}
		} else {

			if (start.Y == end.Y) {

				for (int i = 0; i <= end.X - start.X; i++, offset += pattern_step) {
					if (offset < 0) {
						offset += 16;
					}
					if (offset >= 16) {
						offset -= 16;
					}

					if (pattern[offset] && *abuffer != 0) {
						*((Pixel32 *)buffer + i) = color;
					}

					if (astride > 0) {
						abuffer++;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
					} else {
						abuffer++;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
					}
				}
			} else if (start.X == end.X) {
				int pitch = start.Y > end.Y ? -Stride() : Stride();

				int dy = abs(end.Y - start.Y);
				for (int i = 0; i <= dy; i++, offset += pattern_step) {
					if (offset < 0) {
						offset += 16;
					}
					if (offset >= 16) {
						offset -= 16;
					}

					if (pattern[offset] && *abuffer != 0) {
						*(Pixel32 *)buffer = color;
					}

					buffer = (unsigned char *)buffer + pitch;

					if (astride > 0) {
						abuffer += astride;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
					} else {
						abuffer += astride;
						abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
					}
				}
			} else {
				int dx = end.X - start.X;
				int dy = end.Y - start.Y;
				int pitch = Stride();
				if (dy < 0) {
					pitch = -pitch;
				}

				dy = abs(dy);
				int dx2 = 2 * dx;
				int dy2 = 2 * dy;

				if (dx > dy) {

					int delta = dy2 - dx;

					for (int i = 0; i < dx; i++, offset += pattern_step) {
						if (offset < 0) {
							offset += 16;
						}
						if (offset >= 16) {
							offset -= 16;
						}

						if (pattern[offset] && *abuffer != 0) {
							*((Pixel32 *)buffer + i) = color;
						}

						if (delta > 0) {
							buffer = (unsigned char *)buffer + pitch;
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							delta -= dx2;
						}

						delta += dy2;

						if (astride > 0) {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}
					}
				} else {
					int delta = dx2 - dy;
					int k = 0;

					for (int i = 0; i < dy; i++, offset += pattern_step) {
						if (offset < 0) {
							offset += 16;
						}
						if (offset >= 16) {
							offset -= 16;
						}

						if (pattern[offset] && *abuffer != 0) {
							*((Pixel32 *)buffer + k) = color;
						}

						if (delta > 0) {
							k++;
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							delta -= dy2;
						}

						delta += dx2;
						buffer = (unsigned char *)buffer + pitch;

						if (astride > 0) {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}
					}
				}
			}
		}

		Unlock();
		return(offset);
	}

	return(offset);
}

// FUNCTION: GAMEMD 0x004C0E30
bool DSurface::Draw_Masked_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool draw_on_zero_alpha)
{
	if (AlphaBuffer) {
		Rect cliprect = Get_Rect();

		Point2D start = Bias_To(startpoint, cliprect);
		Point2D end = Bias_To(endpoint, cliprect);

		if (!Clip_Line_To_Rect(start, end, cliprect)) return(false);

		if (start.X > end.X) {
			swap(start, end);
		}

		Point2D point = start;
		point.Y -= AlphaBuffer->Get_Bounds().Y;
		unsigned short * abuffer = (unsigned short *)AlphaBuffer->Get_Buffer_Offset(point);
		int astride = AlphaBuffer->Get_Buffer_Width();
		if (start.Y > end.Y) astride = -astride;

		void * buffer = Lock_Line(start, start, end);
		if (buffer != NULL) {
			if (draw_on_zero_alpha) {

				if (start.Y == end.Y) {

					for (int i = 0; i <= end.X - start.X; i++) {
						if (*abuffer == 0) {
							*((Pixel32 *)buffer + i) = color;
						}

						if (astride > 0) {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}
					}
				} else if (start.X == end.X) {
					int pitch = start.Y > end.Y ? -Stride() : Stride();

					int dy = abs(end.Y - start.Y);
					for (int i = 0; i <= dy; i++) {
						if (*abuffer == 0) {
							*(Pixel32 *)buffer = color;
						}

						if (astride > 0) {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}

						buffer = (unsigned char *)buffer + pitch;
					}
				} else {
					int dx = end.X - start.X;
					int dy = end.Y - start.Y;
					int pitch = Stride();
					if (dy < 0) {
						pitch = -pitch;
					}

					dy = abs(dy);
					int dx2 = 2 * dx;
					int dy2 = 2 * dy;

					if (dx > dy) {

						int delta = dy2 - dx;

						for (int i = 0; i < dx; i++) {
							if (*abuffer == 0) {
								*((Pixel32 *)buffer + i) = color;
							}

							if (delta > 0) {
								buffer = (unsigned char *)buffer + pitch;
								abuffer += astride;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
								delta -= dx2;
							}

							if (astride > 0) {
								abuffer++;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							} else {
								abuffer++;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
							}

							delta += dy2;
						}
					} else {
						int delta = dx2 - dy;
						int k = 0;

						for (int i = 0; i < dy; i++) {
							if (*abuffer == 0) {
								*((Pixel32 *)buffer + k) = color;
							}

							if (delta > 0) {
								k++;
								delta -= dy2;
								abuffer++;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							}

							delta += dx2;
							buffer = (unsigned char *)buffer + pitch;

							if (astride > 0) {
								abuffer += astride;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							} else {
								abuffer += astride;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
							}
						}
					}
				}
			} else {

				if (start.Y == end.Y) {

					for (int i = 0; i <= end.X - start.X; i++) {
						if (*abuffer != 0) {
							*((Pixel32 *)buffer + i) = color;
						}

						if (astride > 0) {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer++;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}
					}
				} else if (start.X == end.X) {
					int pitch = start.Y > end.Y ? -Stride() : Stride();

					int dy = abs(end.Y - start.Y);
					for (int i = 0; i <= dy; i++) {
						if (*abuffer != 0) {
							*(Pixel32 *)buffer = color;
						}

						if (astride > 0) {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
						} else {
							abuffer += astride;
							abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
						}

						buffer = (unsigned char *)buffer + pitch;
					}
				} else {
					int dx = end.X - start.X;
					int dy = end.Y - start.Y;
					int pitch = Stride();
					if (dy < 0) {
						pitch = -pitch;
					}

					dy = abs(dy);
					int dx2 = 2 * dx;
					int dy2 = 2 * dy;

					if (dx > dy) {

						int delta = dy2 - dx;

						for (int i = 0; i < dx; i++) {
							if (*abuffer != 0) {
								*((Pixel32 *)buffer + i) = color;
							}

							if (delta > 0) {
								buffer = (unsigned char *)buffer + pitch;
								abuffer += astride;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
								delta -= dx2;
							}

							if (astride > 0) {
								abuffer++;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							} else {
								abuffer++;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
							}

							delta += dy2;
						}
					} else {
						int delta = dx2 - dy;
						int k = 0;

						for (int i = 0; i < dy; i++) {
							if (*abuffer != 0) {
								*((Pixel32 *)buffer + k) = color;
							}

							if (delta > 0) {
								k++;
								delta -= dy2;
								abuffer++;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							}

							delta += dx2;
							buffer = (unsigned char *)buffer + pitch;

							if (astride > 0) {
								abuffer += astride;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Overflow((unsigned int)abuffer);
							} else {
								abuffer += astride;
								abuffer = (unsigned short *)AlphaBuffer->Wrap_Underflow((unsigned int)abuffer);
							}
						}
					}
				}
			}

			Unlock();
			return(true);
		}
	}

	return(false);
}
