// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "buff.h"
#include "swap.h"
#include "assert.h"
#include "xsurface.h"
#include "pixel32.h"
#include <cstring>
#include <memory>

namespace {
	// The map's Z/brightness planes use words, and source images use palette
	// indices. Color surfaces always store full RGB pixels.
	unsigned ReadSample(const void *data, int bytes, int x = 0)
	{
		switch (bytes) {
			case 1: return static_cast<const unsigned char *>(data)[x];
			case 2: return static_cast<const unsigned short *>(data)[x];
			case 4: return static_cast<const Pixel32 *>(data)[x];
			default: return 0;
		}
	}

	void WriteSample(void *data, int bytes, int x, unsigned value)
	{
		switch (bytes) {
			case 1: static_cast<unsigned char *>(data)[x] = static_cast<unsigned char>(value); break;
			case 2: static_cast<unsigned short *>(data)[x] = static_cast<unsigned short>(value); break;
			case 4: static_cast<Pixel32 *>(data)[x] = value; break;
		}
	}

	bool CopyRegion(Surface &dest, Rect dwindow, Rect dr, const Surface &source, Rect swindow, Rect sr, bool transparent)
	{
		if (!dr.Is_Valid() || !sr.Is_Valid() || !dwindow.Is_Valid() || !swindow.Is_Valid()) return false;
		const int bytes = dest.Bytes_Per_Pixel();
		if (source.Bytes_Per_Pixel() != bytes || (bytes != 1 && bytes != 2 && bytes != 4)) return false;
		dr = dr.Bias_To(dwindow);
		sr = sr.Bias_To(swindow);
		const Rect draw = Intersect(Intersect(dest.Get_Rect(), dwindow), dr);
		const Rect src = Intersect(Intersect(source.Get_Rect(), swindow), sr);
		if (!draw.Is_Valid() || !src.Is_Valid()) return false;

		const bool scaled = dr.Width != sr.Width || dr.Height != sr.Height;
		const bool overlap = &source == &dest && src.Is_Overlapping(draw);
		std::unique_ptr<unsigned char[]> snapshot;
		const int rowbytes = src.Width * bytes;
		if (overlap && (scaled || transparent)) {
			snapshot.reset(new unsigned char[size_t(rowbytes) * src.Height]);
			if (!snapshot) return false;
		}
		auto *output = static_cast<unsigned char *>(dest.Lock_Write(draw));
		if (!output) return false;
		auto *input = static_cast<const unsigned char *>(source.Lock_Read(src.Top_Left()));
		if (!input) {
			dest.Unlock();
			return false;
		}

		const int dstride = dest.Stride();
		int sstride = source.Stride();
		if (snapshot) {
			for (int i = 0; i < src.Height; ++i) {
				memcpy(snapshot.get() + i * rowbytes, input + i * sstride, rowbytes);
			}
			input = snapshot.get();
			sstride = rowbytes;
		}
		if (!scaled && !transparent) {
			const int dx = sr.X - dr.X;
			const int dy = sr.Y - dr.Y;
			const Rect area = Intersect(draw, Rect(src.X - dx, src.Y - dy, src.Width, src.Height));
			if (area.Is_Valid()) {
				const bool reverse = overlap && dy < 0;
				for (int row = 0; row < area.Height; ++row) {
					const int y = area.Y + (reverse ? area.Height - row - 1 : row);
					auto *d = output + (y - draw.Y) * dstride + (area.X - draw.X) * bytes;
					auto *s = input + (y + dy - src.Y) * sstride + (area.X + dx - src.X) * bytes;
					memmove(d, s, area.Width * bytes);
				}
			}
		} else {
			for (int y = 0; y < draw.Height; ++y) {
				const int sy = sr.Y + int(1LL * (draw.Y + y - dr.Y) * sr.Height / dr.Height) - src.Y;
				if (unsigned(sy) >= unsigned(src.Height)) continue;
				auto *d = output + y * dstride;
				auto *s = input + sy * sstride;
				for (int x = 0; x < draw.Width; ++x) {
					const int sx = sr.X + int(1LL * (draw.X + x - dr.X) * sr.Width / dr.Width) - src.X;
					if (unsigned(sx) >= unsigned(src.Width)) continue;
					const unsigned value = ReadSample(s, bytes, sx);
					if (!transparent || value != 0) WriteSample(d, bytes, x, value);
				}
			}
		}
		source.Unlock();
		dest.Unlock();
		return true;
	}
}

typedef int OutCode;

const int CODE_INSIDE = 0;

const int CODE_LEFT = 1;

const int CODE_RIGHT = 2;

const int CODE_BOTTOM = 4;

const int CODE_TOP = 8;

OutCode Compute_Code(double x, double y, Rect const & rect);

// FUNCTION: GAMEMD 0x007BA5E0
bool XSurface::Draw_Line(Point2D const & startpoint, Point2D const & endpoint, int color)
{
	return(XSurface::Draw_Line(Get_Rect(), startpoint, endpoint, color));
}

// FUNCTION: GAMEMD 0x007BA610
bool XSurface::Draw_Line(Rect const & xcliprect, Point2D const & startpoint, Point2D const & endpoint, int color)
{

	// Ensure that the clipping rectangle is legal.
	Rect cliprect = Intersect(xcliprect, Get_Rect());

	// High-speed working variables for the clipping rectangle and clipping operation.
	Point2D start = Bias_To(startpoint, cliprect);
	Point2D end = Bias_To(endpoint, cliprect);

	if (!Clip_Line_To_Rect(start, end, cliprect)) return(false);

	if (start.X > end.X) {
		swap(start, end);
	}

	int bpp = Bytes_Per_Pixel();
	void * buffer = Lock_Line(start, start, end);
	if (buffer != NULL) {

		if (start.Y == end.Y) {

			// Simplest of the blits, straight horizontal line.
			if (bpp == 1) {
				memset(buffer, color, end.X - start.X + 1);
			} else {
				for (int i = 0; i <= end.X - start.X; i++) {
					WriteSample(buffer, bpp, i, color);
				}
			}

		} else if (start.X == end.X) {
			int pitch = start.Y > end.Y ? -Stride() : Stride();

			// Straight vertical line.
			int dy = abs(end.Y - start.Y);
			for (int i = 0; i <= dy; i++) {
				WriteSample(buffer, bpp, 0, color);
				buffer = (unsigned char *)buffer + pitch;
			}
		} else {
			// Distances to x and y.
			int dx = end.X - start.X;
			int dy = end.Y - start.Y;
			// The line isn't straight so we need to do some maths.
			int pitch = Stride();
			if (dy < 0) {
				pitch = -pitch;
			}

			dy = abs(dy);
			int dx2 = 2 * dx;
			int dy2 = 2 * dy;

			if (dx > dy) {

				// The slope is not steep.
				int delta = dy2 - dx;

				// Plot low line.
				for (int i = 0; i < dx; i++) {
					WriteSample(buffer, bpp, i, color);

					if (delta > 0) {
						buffer = (unsigned char *)buffer + pitch;
						delta -= dx2;
					}

					delta += dy2;
				}
			} else {

				// The slope is steep.
				int delta = dx2 - dy;
				int k = 0;

				// Plot high line.
				for (int i = 0; i < dy; i++) {
					WriteSample(buffer, bpp, k, color);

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
	return(false);
}

// FUNCTION: GAMEMD 0x007BA8C0
int XSurface::Draw_Dashed_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool pattern[], int offset)
{
	Point2D start = startpoint;
	Point2D end = endpoint;

	if (!Clip_Line_To_Rect(start, end, Get_Rect())) return offset;
	int initial_offset = 1;

	if (start.X > end.X) {
		swap(start, end);
		int norm = abs(start.X - end.X);
		if (norm < abs(start.Y - end.Y) + 1) {
			norm = abs(start.Y - end.Y) + 1;
		}
		offset = (offset + norm) % 16;
		initial_offset *= -1;
	}

	int bpp = Bytes_Per_Pixel();
	void *ptr = Lock_Line(start, start, end);

	if (ptr != NULL) {
		if (start.Y == end.Y) {
			// Simplest of the blits, straight horizontal line.
			for (int i = 0; i <= end.X - start.X; i++, offset += initial_offset) {
				if (offset < 0) {
					offset += 16;
				}
				if (offset >= 16) {
					offset -= 16;
				}
				if (pattern[offset]) {
						WriteSample(ptr, bpp, i, color);
				}
			}

		} else if (start.X == end.X) {
			int pitch = start.Y > end.Y ? -Stride() : Stride();
			// Straight vertical line.
			int dy = abs(end.Y - start.Y);
			for (int i = 0; i <= dy; i++, offset += initial_offset) {
				if (offset < 0) {
					offset += 16;
				}
				if (offset >= 16) {
					offset -= 16;
				}
				if (pattern[offset]) {
					WriteSample(ptr, bpp, 0, color);
				}
				ptr = (unsigned char *)ptr + pitch;
			}

		} else {
			// Distances to x and y.
			int dx = end.X - start.X;
			int dy = end.Y - start.Y;
			// The line isn't straight so we need to do some maths.
			int pitch = Stride();
			if (dy < 0) {
				pitch = -pitch;
			}

			dy = abs(dy);
			int dx2 = 2 * dx;
			int dy2 = 2 * dy;

			if (dx > dy) {

				// The slope is not steep.
				int delta = dy2 - dx;

				// Plot low line.
				for (int i = 0; i < dx; i++, offset += initial_offset) {

					if (offset < 0) {
						offset += 16;
					}
					if (offset >= 16) {
						offset -= 16;
					}
					if (pattern[offset]) {
						WriteSample(ptr, bpp, i, color);
					}

					if (delta > 0) {
						ptr = (unsigned char *)ptr + pitch;
						delta -= dx2;
					}

					delta += dy2;

				}
			} else {

				// The slope is steep.
				int delta = dx2 - dy;
				int k = 0;

				// Plot high line.
				for (int i = 0; i < dy; i++, offset += initial_offset) {

					if (offset < 0) {
						offset += 16;
					}
					if (offset >= 16) {
						offset -= 16;
					}
					if (pattern[offset]) {
						WriteSample(ptr, bpp, k, color);
					}

					if (delta > 0) {
						k++;
						delta -= dy2;
					}

					delta += dx2;
					ptr = (unsigned char *)ptr + pitch;
				}
			}
		}

		Unlock();
	}

	return(offset);
}

// FUNCTION: GAMEMD 0x007BAB30
int XSurface::Draw_Masked_Dashed_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool pattern[], int offset, bool draw_on_zero_alpha)
{
	return(false);
}

// FUNCTION: GAMEMD 0x007BAB40
bool XSurface::Draw_Masked_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool draw_on_zero_alpha)
{
	return(false);
}

// FUNCTION: GAMEMD 0x007BAB50
bool XSurface::Draw_Depth_Shaded_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, unsigned color, int start_depth, int end_depth, bool write_depth)
{
	return(false);
}

// FUNCTION: GAMEMD 0x007BAB60
bool XSurface::Draw_Depth_Glow_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, int glow_strength, int start_depth, int end_depth, bool write_depth)
{
	return(false);
}

// FUNCTION: GAMEMD 0x007BAB70
bool XSurface::Draw_Depth_Antialiased_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass & color, int start_depth, int end_depth, bool write_depth, bool blend_red, bool blend_green, bool blend_blue, float intensity)
{
	return(false);
}

// FUNCTION: GAMEMD 0x007BAB80
bool XSurface::DrawRGBMultiplyingLine(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass const & color, float intensity, int start_depth, int end_depth)
{
	return(false);
}

// FUNCTION: GAMEMD 0x007BAB90
bool XSurface::Plot_Line(Rect const & xcliprect, Point2D & startpoint, Point2D & endpoint, void(*drawer_callback)(Point2D const &))
{
	Rect cliprect = Intersect(xcliprect, Get_Rect());

	Point2D start = Bias_To(startpoint, cliprect);
	Point2D end = Bias_To(endpoint, cliprect);

	if (!Clip_Line_To_Rect(start, end, cliprect)) return(false);

	if (start.X > end.X) {
		swap(start, end);
	}

	if (start.Y == end.Y) {
		int x = end.X - start.X;
		for (int i = 0; i <= x; i++) {
			drawer_callback(Point2D(start.X + i, end.Y));
		}
	} else if (start.X == end.X) {
		int dy = abs(start.Y - end.Y);
		int y = end.Y;
		if (start.Y <= end.Y) {
			y = start.Y;
		}
		for (int i = 0; i <= dy; i++) {
			drawer_callback(Point2D(start.X, y + i));
		}
	} else {
		int dx = end.X - start.X;
		int dy = end.Y - start.Y;
		int y = start.Y;
		int x = start.X;
		int pitch = 1;
		if (dy < 0) {
			pitch = -pitch;
		}

		dy = abs(dy);
		int dx2 = 2 * dx;
		int span = dx;
		dx = 2 * dy;
		int dy2 = dx;
		int x2 = end.X;

		if (span > dy) {
			dx -= span;
			for (int i = x; i <= x2; i++) {
				drawer_callback(Point2D(i, y));
				if (dx > 0) {
					dx -= dx2;
					y += pitch;
				}
				dx += dy2;
			}
		} else {
			dx = dx2 - dy;
			for (int i = 0; i <= dy; i++) {
				drawer_callback(Point2D(x, y));
				if (dx > 0) {
					x++;
					dx -= dy2;
				}
				dx += dx2;
				y += pitch;
			}
		}
	}

	return(true);
}

// FUNCTION: GAMEMD 0x007BAD90
bool XSurface::Draw_Rect(Rect const & crect, int color)
{
	return(XSurface::Draw_Rect(Get_Rect(), crect, color));
}

// FUNCTION: GAMEMD 0x007BADC0
bool XSurface::Draw_Rect(Rect const & cliprect, Rect const & crect, int color)
{
	Point2D ul(crect.X, crect.Y);
	Point2D ur(crect.X+crect.Width-1, crect.Y);
	Point2D ll(crect.X, crect.Y+crect.Height-1);
	Point2D lr(crect.X+crect.Width-1, crect.Y+crect.Height-1);

	Draw_Line(cliprect, ul, ur, color);
	Draw_Line(cliprect, ul, ll, color);
	Draw_Line(cliprect, ur, lr, color);
	Draw_Line(cliprect, ll, lr, color);
	return(true);
}

// FUNCTION: GAMEMD 0x007BAE60
int XSurface::Get_Pixel(Point2D const & point) const
{
	const void *ptr = Lock_Read(point);
	if (!ptr) return 0;
	const unsigned value = ReadSample(ptr, Bytes_Per_Pixel());
	Unlock();
	return value;
}

bool XSurface::Put_Pixel(Point2D const & point, int color)
{
	void *ptr = Lock_Write(Rect(point, 1, 1));
	if (!ptr) return false;
	WriteSample(ptr, Bytes_Per_Pixel(), 0, color);
	return Unlock();
}

int XSurface::Get_Pixel_Clip(Point2D const & point, Rect const & rect) const
{
	return rect.Is_Point_Within(point) ? Get_Pixel(point) : 0;
}

bool XSurface::Put_Pixel_Clip(Point2D const & point, int color, Rect const & rect)
{
	return rect.Is_Point_Within(point) && Put_Pixel(point, color);
}

bool XSurface::Fill_Rect(Rect const & rect, int color)
{
	return Fill_Rect(Get_Rect(), rect, color);
}

bool XSurface::Fill_Rect(Rect const & cliprect, Rect const & fillrect, int color)
{
	const Rect area = Intersect(Intersect(cliprect, Get_Rect()), fillrect.Bias_To(cliprect));
	if (!area.Is_Valid()) return false;
	auto *data = static_cast<unsigned char *>(Lock_Write(area));
	if (!data) return false;
	const int bytes = Bytes_Per_Pixel();
	for (int y = 0; y < area.Height; ++y) {
		if (bytes == 1) {
			memset(data, color, area.Width);
		} else if (bytes == 2) {
			auto *words = reinterpret_cast<unsigned short *>(data);
			for (int x = 0; x < area.Width; ++x) words[x] = static_cast<unsigned short>(color);
		} else if (bytes == sizeof(Pixel32)) {
			auto *pixels = reinterpret_cast<Pixel32 *>(data);
			for (int x = 0; x < area.Width; ++x) pixels[x] = color;
		}
		data += Stride();
	}
	return Unlock();
}

bool XSurface::Fill_Rect_Trans(Rect const & rect, RGBClass const & color, unsigned int opacity)
{
	if (Bytes_Per_Pixel() != sizeof(Pixel32)) return false;
	const Rect area = Intersect(Get_Rect(), rect);
	if (!area.Is_Valid()) return false;
	auto *pixels = static_cast<Pixel32 *>(Lock_Write(area));
	if (!pixels) return false;
	const auto source = Pack_RGB32(color.Get_Red(), color.Get_Green(), color.Get_Blue());
	for (int y = 0; y < area.Height; ++y) {
		for (int x = 0; x < area.Width; ++x) pixels[x] = Blend_RGB32(source, pixels[x], opacity);
		pixels += Stride() / sizeof(Pixel32);
	}
	return Unlock();
}

// FUNCTION: GAMEMD 0x007BB350
bool XSurface::Draw_Ellipse(Point2D point, int radx, int rady, Rect cliprect, int color)
{
	cliprect = Intersect(cliprect, Get_Rect());
	if (radx < 0 || rady < 0 || !cliprect.Is_Valid()) return false;
	const Rect bounds(point.X - radx, point.Y - rady, radx * 2 + 1, rady * 2 + 1);
	auto *data = static_cast<unsigned char *>(Lock_Region(Point2D(0, 0), Intersect(cliprect, bounds)));
	if (!data) return false;
	const int bytes = Bytes_Per_Pixel();
	const int pitch = Stride();
	auto plot = [&](int x, int y) {
		if (cliprect.Is_Point_Within(Point2D(x, y))) WriteSample(data + y * pitch, bytes, x, color);
	};
	auto symmetric = [&](int x, int y) {
		plot(point.X + x, point.Y + y);
		plot(point.X - x, point.Y + y);
		plot(point.X + x, point.Y - y);
		plot(point.X - x, point.Y - y);
	};
	const long long rx = 1LL * radx * radx;
	const long long ry = 1LL * rady * rady;
	long long xterm = 0;
	long long yterm = 2 * rady * rx;
	long long decision = rx / 4 - rady * rx;
	int x = 0;
	int y = rady;
	symmetric(x, y);
	while (xterm < yterm) {
		decision += ry + xterm;
		if (decision >= 0) {
			yterm -= 2 * rx;
			decision -= yterm;
			--y;
		}
		xterm += 2 * ry;
		++x;
		if (xterm < yterm) symmetric(x, y);
	}
	xterm = 2 * radx * ry;
	yterm = 0;
	decision = ry / 4 - radx * ry;
	x = radx;
	y = 0;
	symmetric(x, y);
	while (yterm < xterm) {
		decision += rx + yterm;
		if (decision >= 0) {
			xterm -= 2 * ry;
			decision -= xterm;
			--x;
		}
		yterm += 2 * rx;
		++y;
		if (yterm <= xterm) symmetric(x, y);
	}
	return Unlock();
}

// FUNCTION: GAMEMD 0x007BB920
void XSurface::Draw_Circle(Point2D center, int radius, Rect rect, int color)
{
	Point2D pt(radius, 0);

	const int roundness_val = 2;

	int d = 3 - (roundness_val * radius);

	do {
		Draw_Line(rect, center + Point2D(-pt.X,  pt.Y), center + Point2D(pt.X,  pt.Y), color);
		Draw_Line(rect, center + Point2D(-pt.Y,  pt.X), center + Point2D(pt.Y,  pt.X), color);
		Draw_Line(rect, center + Point2D(-pt.X, -pt.Y), center + Point2D(pt.X, -pt.Y), color);
		Draw_Line(rect, center + Point2D(-pt.Y, -pt.X), center + Point2D(pt.Y, -pt.X), color);

		if (d < 0) {
			d += (4 * pt.Y) + 6;

		} else {
			d += 4 * (pt.Y - pt.X) + 10;
			pt.X--;
		}

		pt.Y++;

	} while (pt.X >= pt.Y);
}

// FUNCTION: GAMEMD 0x007BBAB0
bool XSurface::Fill(int color)
{
	return(Fill_Rect(Get_Rect(), Get_Rect(), color));
}

// FUNCTION: GAMEMD 0x007BBAF0
bool XSurface::Blit_From(Surface const & source, bool trans, bool unknown)
{
	Rect drect = Get_Rect();
	drect.X = 0;
	drect.Y = 0;

	Rect srect = source.Get_Rect();
	srect.X = 0;
	srect.Y = 0;
	bool result = Blit_From(drect, source, srect, trans, unknown);

	return(result);
}

// FUNCTION: GAMEMD 0x007BBB90
bool XSurface::Blit_From(Rect const & destrect, Surface const & source, Rect const & sourcerect, bool trans, bool unknown)
{
	return(XSurface::Blit_From(Get_Rect(), destrect, source, source.Get_Rect(), sourcerect, trans, unknown));
}

// FUNCTION: GAMEMD 0x007BBCF0
bool XSurface::Blit_From(Rect const & dcliprect, Rect const & destrect, Surface const & source, Rect const & scliprect, Rect const & sourcerect, bool trans, bool)
{
	return CopyRegion(*this, dcliprect, destrect, source, scliprect, sourcerect, trans);
}

// FUNCTION: GAMEMD 0x007BBE20
bool Blit_Clip(Rect & drect, Rect const & dwindow, Rect & srect, Rect const & swindow)
{
	// Blitters copy one sample per source pixel. Clip both rectangles by
	// the same amount so offsets remain relative to their own windows.
	auto clip = [](int &dst, int &dlen, int dw, int &src, int &slen, int sw) {
		if (dw <= 0 || sw <= 0 || dlen <= 0 || slen <= 0) return false;
		long long left = dst < 0 ? -1LL * dst : 0;
		if (left < -1LL * src) left = -1LL * src;
		long long right = dlen < slen ? dlen : slen;
		if (right > 1LL * dw - dst) right = 1LL * dw - dst;
		if (right > 1LL * sw - src) right = 1LL * sw - src;
		if (left >= right) return false;
		dst += int(left);
		src += int(left);
		dlen = slen = int(right - left);
		return true;
	};
	return clip(drect.X, drect.Width, dwindow.Width, srect.X, srect.Width, swindow.Width)
		&& clip(drect.Y, drect.Height, dwindow.Height, srect.Y, srect.Height, swindow.Height);
}

// FUNCTION: GAMEMD 0x007BBFF0
bool XSurface::Prep_For_Blit(Surface & dest, Rect & drect, Surface const & source, Rect & srect, bool & overlapped, void * & dbuffer, void * & sbuffer)
{
	return(XSurface::Prep_For_Blit(dest, dest.Get_Rect(), drect, source, source.Get_Rect(), srect, overlapped, dbuffer, sbuffer));
}

// FUNCTION: GAMEMD 0x007BC040
bool XSurface::Prep_For_Blit(Surface & dest, Rect const & dcliprect, Rect & drect, Surface const & source, Rect const & scliprect, Rect & srect, bool & overlapped, void * & dbuffer, void * & sbuffer)
{
	overlapped = false;
	dbuffer = NULL;
	sbuffer = NULL;

	if (!drect.Is_Valid() || !dcliprect.Is_Valid() || !srect.Is_Valid() || !scliprect.Is_Valid()) return(false);

	if (!Blit_Clip(drect, dcliprect, srect, scliprect)) {
		return(false);
	}

	const Rect dst(dcliprect.Top_Left() + drect.Top_Left(), drect.Width, drect.Height);
	const Rect src(scliprect.Top_Left() + srect.Top_Left(), srect.Width, srect.Height);
	if (dst.X < 0 || dst.Y < 0 || dst.X > dest.Get_Width() - dst.Width || dst.Y > dest.Get_Height() - dst.Height ||
		src.X < 0 || src.Y < 0 || src.X > source.Get_Width() - src.Width || src.Y > source.Get_Height() - src.Height) return false;
	overlapped = &source == &dest && src.Is_Overlapping(dst) &&
		(src.Y < dst.Y || (src.Y == dst.Y && src.X < dst.X));

	dbuffer = dest.Lock_Write(dst);
	if (dbuffer == NULL) return(false);
	sbuffer = const_cast<void *>(source.Lock_Read(src.Top_Left()));
	if (sbuffer == NULL) {
		dest.Unlock();
		return(false);
	}

	return(true);
}

// FUNCTION: GAMEMD 0x007BC1F0
bool XSurface::Blit_Plain(Surface & dest, Rect const & destrect, Surface const & source, Rect const & sourcerect)
{
	return CopyRegion(dest, dest.Get_Rect(), destrect, source, source.Get_Rect(), sourcerect, false);
}

// FUNCTION: GAMEMD 0x007BC250
bool XSurface::Blit_Trans(Surface & dest, Rect const & destrect, Surface const & source, Rect const & sourcerect)
{
	return CopyRegion(dest, dest.Get_Rect(), destrect, source, source.Get_Rect(), sourcerect, true);
}

// FUNCTION: GAMEMD 0x007BC2B0
bool Clip_Line_To_Rect(Point2D & point1, Point2D & point2, Rect const & rect)
{
	if (!rect.Is_Valid()) return false;
	int outcode0;
	int outcode1;
	int outcodeOut;

	double x = rect.X;
	double y = rect.Y;

	double x0 = point1.X;
	double y0 = point1.Y;
	double x1 = point2.X;
	double y1 = point2.Y;

	double slope_y = y1 == y0 ? 0 : (x1 - x0) / (y1 - y0);
	double slope_x = x1 == x0 ? 0 : (y1 - y0) / (x1 - x0);

	outcode0 = Compute_Code(x0, y0, rect);
	outcode1 = Compute_Code(x1, y1, rect);

AGAIN:
	if (outcode0 == CODE_INSIDE && outcode1 == CODE_INSIDE) {
		point1.X = (int)x0;
		point1.Y = (int)y0;
		point2.X = (int)x1;
		point2.Y = (int)y1;
		return(true);
	}

	if (outcode0 & outcode1) {
		return(false);
	}

	outcodeOut = (outcode0 != CODE_INSIDE) ? outcode0 : outcode1;

	if (outcodeOut & CODE_TOP) {
		x = (rect.Y - y0) * slope_y + x0;
		y = rect.Y;
	} else if (outcodeOut & CODE_BOTTOM) {
		x = ((rect.Y + rect.Height - 1) - y0) * slope_y + x0;
		y = (rect.Height + rect.Y - 1);
	} else if (outcodeOut & CODE_RIGHT) {
		y = ((rect.X + rect.Width - 1) - x0) * slope_x + y0;
		x = (rect.Width + rect.X - 1);
	} else if (outcodeOut & CODE_LEFT) {
		y = (rect.X - x0) * slope_x + y0;
		x = rect.X;
	}

	if (outcodeOut == outcode0) {
		x0 = x;
		y0 = y;
		outcode0 = Compute_Code(x0, y0, rect);
	} else {
		x1 = x;
		y1 = y;
		outcode1 = Compute_Code(x1, y1, rect);
	}
	goto AGAIN;

	return(false);
}

// FUNCTION: GAMEMD 0x007BC580
OutCode Compute_Code(double x, double y, Rect const & rect)
{
	OutCode code = CODE_INSIDE;

	int xx = rect.X + rect.Width;
	if (x >= xx) {
		code |= CODE_RIGHT;
	} else if (x < rect.X) {
		code |= CODE_LEFT;
	}

	int yy = rect.Y + rect.Height;
	if (y >= yy) {
		code |= CODE_BOTTOM;
	} else if (y < rect.Y) {
		code |= CODE_TOP;
	}

	return(code);
}
