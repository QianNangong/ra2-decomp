// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "_surface.h"
#include "d2d_display.h"
#include "rect.h"
#include "geometry.h"
#include "dsurface.h"
#include "blit.h"
#include "dbgprint.h"
#include "fastmath.h"
#include "misc.h"
#include "swap.h"
#include <math.h>

DSurface::DSurface(int width, int height, unsigned char, bool) : BASECLASS(width, height)
{
	InitializeCriticalSection(&BufferGuard);
	if (width <= 0 || height <= 0 || 1LL * width * height > INT_MAX / 4) return;

	// A top-down DIB keeps Win32 text and CPU drawing on the very same pixels.
	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;
	void *bits = nullptr;
	Bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	Pixels = static_cast<Pixel32 *>(bits);
}

DSurface::~DSurface()
{
	if (DrawingDC) ReleaseDC(DrawingDC);
	if (Bitmap) DeleteObject(Bitmap);
	DeleteCriticalSection(&BufferGuard);
}

DSurface *DSurface::Create_Primary(DSurface **backsurface)
{
	DSurface *screen = new DSurface(VideoModeWidth, VideoModeHeight);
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
	if (DrawingDC != nullptr) {
		Unlock();
		return nullptr;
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
	if (!Can_Lock(point.X, point.Y)) return nullptr;
	if (IsPrimary) EnterCriticalSection(&BufferGuard);
	++LockCount;
	return Pixels + point.Y * Width + point.X;
}

bool DSurface::Unlock() const
{
	if (LockCount <= 0) return false;
	const bool complete = --LockCount == 0;
	if (IsPrimary) {
		LeaveCriticalSection(&BufferGuard);
		if (complete) Display::FrameChanged();
	}
	return true;
}

bool DSurface::Present() const
{
	if (!IsPrimary) return false;
	EnterCriticalSection(&BufferGuard);
	const bool shown = LockCount == 0 && Display::Present(Pixels, Width, Height, Stride());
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

	void * buffer = Lock(start);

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
	auto * pixels = static_cast<Pixel32 *>(surface.Lock());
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

		void * buffer = Lock(start);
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

	void * buffer = Lock(start);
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

		void * buffer = Lock(start);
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
