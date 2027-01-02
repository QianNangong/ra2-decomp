// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#ifdef RA2_GAME_TESTS
#include "../tests/frame_profile.h"
#endif
#include "blit.h"
#include "shp_validation.h"
#include "_alpha.h"
#include "_zbuffer.h"
#include "bsurface.h"
#include "rect.h"
#include <cstring>
#include <vector>

// SYNTHETIC: GAMEMD 0x00437190 SYMBOL
// _$E2
// FUNCTION: GAMEMD 0x004371B0
int Buffer_Size(Surface & surface, int width, int height)
{
	return(width * height * surface.Bytes_Per_Pixel());
}

// FUNCTION: GAMEMD 0x004371D0
bool To_Buffer(Surface const & surface, Rect const & rect, Buffer & buffer)
{
	if (!rect.Is_Valid()) return(false);

	BSurface from(rect.Width, rect.Height, surface.Bytes_Per_Pixel(), buffer);
	return(from.Blit_From(Rect(0, 0, rect.Width, rect.Height), surface, rect));
}

// FUNCTION: GAMEMD 0x00437290
bool From_Buffer(Surface & surface, Rect const & rect, Buffer const & buffer)
{
	if (!rect.Is_Valid()) return(false);

	BSurface from(rect.Width, rect.Height, surface.Bytes_Per_Pixel(), buffer);
	return(surface.Blit_From(rect, from, Rect(0, 0, rect.Width, rect.Height)));
}

// FUNCTION: GAMEMD 0x00437350
bool Bit_Blit(Surface & dest, Rect const & destrect, Surface const & source, Rect const & sourcerect, Blitter const & blitter, int zdepth, ZGradientType zgrad, int alpha, int unknown)
{
	return(Bit_Blit(dest, dest.Get_Rect(), destrect, source, source.Get_Rect(), sourcerect, blitter, zdepth, zgrad, alpha, unknown));
}

// FUNCTION: GAMEMD 0x004373B0
bool Bit_Blit(Surface & dest, Rect const & dcliprect, Rect const & ddrect, Surface const & source, Rect const & scliprect, Rect const & ssrect, Blitter const & blitter, int zdepth, ZGradientType zgrad, int alpha, Pixel32 tint, int)
{
#ifdef RA2_GAME_TESTS
	FrameTiming::Scope measure(FrameTiming::BitmapDraw, FrameProfile::Detail);
#endif
	Rect srect = ssrect;
	Rect drect = ddrect;
	bool overlapped = false;
	void * dbuffer = NULL;
	void * sbuffer = NULL;
	int zbuffer_offset = 0;
	int abuffer_offset = 0;
	int current_z = 0;
	int zbuffer_pitch = 0;
	int abuffer_pitch = 0;
	int z_fraction = 0;
	int z_step_denominator = 0;
	int z_step_numerator = 0;
	int z_step_ratio = 0;
	int warp_offset = 0;
	const auto *gradient = &ZGradients[unsigned(zgrad) < ZGRAD_COUNT ? zgrad : ZGRAD_GROUND];

	if (!XSurface::Prep_For_Blit(dest, dcliprect, drect, source, scliprect, srect, overlapped, dbuffer, sbuffer)) {
		return(false);
	}

	if (AlphaBuffer != NULL) {
		Point2D pt = dcliprect.Top_Left() + drect.Top_Left();
		pt.Y -= AlphaBuffer->Bounds.Y;
		abuffer_offset = AlphaBuffer->Get_Buffer_Offset(pt);
		warp_offset = ((pt.Y ^ pt.X) & 1) | ((pt.Y & 1) << 1);
	}

	if (DepthBuffer != NULL) {
		Point2D pt = dcliprect.Top_Left() + drect.Top_Left();
		pt.Y -= DepthBuffer->Bounds.Y;
		zbuffer_offset = DepthBuffer->Get_Buffer_Offset(pt);

		z_fraction = 0;
		z_step_denominator = gradient->StepDenominator;
		z_step_numerator = gradient->StepNumerator;
		z_step_ratio = z_step_numerator / z_step_denominator;

		if (gradient->IsTopDown) {
			current_z = (unsigned short)DepthBuffer->Get_Scroll_Delta(dcliprect.Y + drect.Y - DepthBuffer->Bounds.Y);
			current_z += zdepth;
			current_z = (current_z / gradient->LineIncrement) * gradient->LineIncrement;
		}

		else {
			current_z = (unsigned short)DepthBuffer->Get_Scroll_Delta(dcliprect.Y + drect.Y + drect.Height - 1 - DepthBuffer->Bounds.Y);
			current_z += zdepth;

			current_z = (current_z / z_step_ratio) * z_step_ratio;
			current_z -= drect.Height / z_step_ratio;
			z_fraction = z_step_numerator - drect.Height % z_step_ratio;

			if (z_fraction == z_step_numerator) {
				z_fraction = 0;
				current_z += gradient->WrapIncrement;
			}
		}
	}

	if (!DepthBuffer && !AlphaBuffer && !tint && drect.Width * dest.Bytes_Per_Pixel() == dest.Stride() &&
		srect.Width * source.Bytes_Per_Pixel() == source.Stride() && dest.Stride() == source.Stride()) {
		int length = MIN(srect.Height*srect.Width, drect.Height*drect.Width);
		if (overlapped) {
			blitter.BlitBackward(dbuffer, sbuffer, length);
		} else {
			blitter.BlitForward(dbuffer, sbuffer, length);
		}
	} else {
		int sstride = source.Stride();
		int dstride = dest.Stride();
		if (DepthBuffer != NULL) {
			zbuffer_pitch = DepthBuffer->Get_Buffer_Width();
		}
		if (AlphaBuffer != NULL) {
			abuffer_pitch = AlphaBuffer->Get_Buffer_Width();
		}
		if (overlapped) {
			sstride = -sstride;
			dstride = -dstride;
			zbuffer_pitch = -zbuffer_pitch;
			abuffer_pitch = -abuffer_pitch;
			sbuffer = ((char*)sbuffer) + (srect.Height-1) * source.Stride();
			dbuffer = ((char*)dbuffer) + (drect.Height-1) * dest.Stride();
			if (DepthBuffer != NULL) {
				zbuffer_offset += 2 * (srect.Height - 1) * DepthBuffer->Get_Buffer_Width();
				zbuffer_offset = DepthBuffer->Wrap_Overflow(zbuffer_offset);
				current_z -= srect.Height - 1;
			}
			if (AlphaBuffer != NULL) {
				abuffer_offset += 2 * (srect.Height - 1) * AlphaBuffer->Get_Buffer_Width();
				abuffer_offset = AlphaBuffer->Wrap_Overflow(abuffer_offset);
			}
		}

		int height = MIN(srect.Height, drect.Height);
		if (overlapped) {
			for (int y = 0; y < height; y++) {
				if (tint) {
					blitter.Blit_Move_Tinted(dbuffer, sbuffer, srect.Width, current_z, (void *)zbuffer_offset, (void *)abuffer_offset, alpha, tint);
				} else {
					blitter.BlitBackward(dbuffer, sbuffer, srect.Width, current_z, (void *)zbuffer_offset, (void *)abuffer_offset, alpha);
				}
				dbuffer = (void*)(((char*)dbuffer) + dstride);
				sbuffer = (void*)(((char*)sbuffer) + sstride);
				if (DepthBuffer != NULL) {
					zbuffer_offset += 2 * zbuffer_pitch;
					zbuffer_offset = DepthBuffer->Wrap_Underflow(zbuffer_offset);
					z_fraction += z_step_denominator;
					if (z_fraction >= z_step_numerator) {
						current_z += gradient->WrapIncrement;
						z_fraction -= z_step_numerator;
					}
				}
				if (AlphaBuffer != NULL) {
					abuffer_offset += 2 * abuffer_pitch;
					abuffer_offset = AlphaBuffer->Wrap_Underflow(abuffer_offset);
				}
			}
		} else {
			for (int y = 0; y < height; y++) {
				if (tint) {
					blitter.Blit_Copy_Tinted(dbuffer, sbuffer, srect.Width, current_z, (void *)zbuffer_offset, (void *)abuffer_offset, alpha, warp_offset, tint);
				} else {
					blitter.BlitForward(dbuffer, sbuffer, srect.Width, current_z, (void *)zbuffer_offset, (void *)abuffer_offset, alpha, warp_offset);
				}
				warp_offset ^= 3;
				dbuffer = (void*)(((char*)dbuffer) + dstride);
				sbuffer = (void*)(((char*)sbuffer) + sstride);
				if (DepthBuffer != NULL) {
					zbuffer_offset += 2 * zbuffer_pitch;
					zbuffer_offset = DepthBuffer->Wrap_Overflow(zbuffer_offset);
					z_fraction += z_step_denominator;
					if (z_fraction >= z_step_numerator) {
						current_z += gradient->WrapIncrement;
						z_fraction -= z_step_numerator;
					}
				}
				if (AlphaBuffer != NULL) {
					abuffer_offset += 2 * abuffer_pitch;
					abuffer_offset = AlphaBuffer->Wrap_Overflow(abuffer_offset);
				}
			}
		}
	}

	dest.Unlock();
	source.Unlock();

	return(true);
}

// FUNCTION: GAMEMD 0x004379A0
bool RLE_Blit(Surface & dest, Rect const & destrect, Surface const & source, Rect const & sourcerect, RLEBlitter const & blitter, int zdepth, ZGradientType zgrad, int alpha, int unknown)
{
	return(RLE_Blit(dest, dest.Get_Rect(), destrect, source, source.Get_Rect(), sourcerect, blitter, zdepth, zgrad, alpha, unknown, NULL, Point2D(0, 0)));
}

// FUNCTION: GAMEMD 0x00437A10
bool RLE_Blit(Surface & dest, Rect const & dcliprect, Rect const & ddrect, Surface const & source, Rect const & scliprect, Rect const & ssrect, RLEBlitter const & blitter, int zdepth, ZGradientType zgrad, int alpha, int, Surface * zshape, Point2D zpoint, Pixel32 tint, RLERows rows)
{
#ifdef RA2_GAME_TESTS
	FrameTiming::Scope measure(FrameTiming::RLEDraw, FrameProfile::Detail);
#endif
	// Ordinary sprites use a flat zero depth mask. Large effects may span
	// more than the old fixed 256-byte scratch row.
	static const char flatDepth[4096] = {};
	std::vector<char> wideDepth;

	int zbuffer_offset = 0;
	int abuffer_offset = 0;
	const char *zshapelock = nullptr;
	int zbuffer_pitch = 0;
	int abuffer_pitch = 0;
	int current_z = 0;

	Rect srect = ssrect;
	Rect drect = ddrect;

	int z_fraction = 0;
	int z_step_denominator = 0;
	int z_step_numerator = 0;
	int z_step_ratio;

	int zshapew = 0;
	int warp_offset = 0;

	const auto *grad = &ZGradients[unsigned(zgrad) < ZGRAD_COUNT ? zgrad : ZGRAD_GROUND];

	if (!Blit_Clip(drect, dcliprect, srect, scliprect)) {
		return(false);
	}

	const int leftmargin = srect.X + scliprect.X;
	const int topmargin = srect.Y + scliprect.Y;
	const Point2D dst = dcliprect.Top_Left() + drect.Top_Left();
	if (leftmargin < 0 || topmargin < 0 || leftmargin > source.Get_Width() - srect.Width ||
		topmargin > source.Get_Height() - srect.Height || dst.X < 0 || dst.Y < 0 ||
		dst.X > dest.Get_Width() - drect.Width || dst.Y > dest.Get_Height() - drect.Height) return false;
	if (srect.Width > int(sizeof(flatDepth))) wideDepth.resize(srect.Width);
	void *dbuffer = dest.Lock_Write(Rect(dst, drect.Width, drect.Height));
	if (dbuffer == NULL) return(false);

	if (DepthBuffer != NULL) {
		Point2D pt = dcliprect.Top_Left() + drect.Top_Left();
		pt.Y -= DepthBuffer->Bounds.Y;
		zbuffer_offset = DepthBuffer->Get_Buffer_Offset(pt);
		zbuffer_pitch = DepthBuffer->Get_Buffer_Width();
		z_fraction = 0;
		z_step_denominator = grad->StepDenominator;
		z_step_numerator = grad->StepNumerator;
		z_step_ratio = z_step_numerator / z_step_denominator;

		if (grad->IsTopDown) {
			current_z = (unsigned short)DepthBuffer->Get_Scroll_Delta(pt.Y);
			current_z += zdepth;
			current_z = (current_z / grad->LineIncrement) * grad->LineIncrement;
		} else {
			current_z = (unsigned short)DepthBuffer->Get_Scroll_Delta(dcliprect.Y + ddrect.Y + ddrect.Height - 1 - DepthBuffer->Bounds.Y);
			current_z += zdepth;
			if (zshape == NULL) {
				current_z = (current_z / z_step_ratio) * z_step_ratio;
				int zy = ddrect.Y + ddrect.Height - drect.Y;
				current_z -= zy / z_step_ratio;
				z_fraction = z_step_numerator - zy % z_step_ratio;
				if (z_fraction == z_step_numerator) {
					z_fraction = 0;
					current_z += grad->WrapIncrement;
				}
			}
		}
		if (zshape != NULL) {
			const Point2D origin = zpoint + Point2D(leftmargin, topmargin);
			if (zshape->Bytes_Per_Pixel() != 1 || origin.X < 0 || origin.Y < 0 ||
				origin.X > zshape->Get_Width() - srect.Width || origin.Y > zshape->Get_Height() - srect.Height ||
				!(zshapelock = static_cast<const char *>(zshape->Lock(origin)))) {
				dest.Unlock();
				return false;
			}
			zshapew = zshape->Stride();
		} else {
			zshapelock = wideDepth.empty() ? flatDepth : wideDepth.data();
		}
	}

	if (AlphaBuffer != NULL) {
		Point2D pt = dcliprect.Top_Left() + drect.Top_Left();
		pt.Y -= AlphaBuffer->Bounds.Y;
		abuffer_offset = AlphaBuffer->Get_Buffer_Offset(pt);
		abuffer_pitch = AlphaBuffer->Get_Buffer_Width();
		warp_offset = ((pt.Y ^ pt.X) & 1) | ((pt.Y & 1) << 1);
	}

	const auto *next = static_cast<const unsigned char *>(source.Lock());
	if (!next) {
		if (zshape && zshapelock) zshape->Unlock();
		dest.Unlock();
		return false;
	}

	// Rows have an unaligned, little-endian length prefix including the prefix
	// itself. RLE zero runs contain a nonzero length byte.
	auto readRow = [&]() -> const unsigned char * {
		unsigned short bytes;
		std::memcpy(&bytes, next, sizeof(bytes));
		if (bytes < 3 || bytes > 2LL * source.Get_Width() + 2) return nullptr;
		const auto *row = next + sizeof(bytes);
		next += bytes;
		return row;
	};
	bool valid = true;
	for (int row = 0; row < topmargin; ++row) {
		if (!readRow()) { valid = false; break; }
		warp_offset ^= 3;
	}

	const int height = drect.Height;
	const int dstride = dest.Stride();
	for (int y = 0; valid && y < height; ++y) {
		const auto *row = readRow();
		if (!row) { valid = false; break; }
		if (rows == RLERows::Check && !ShapeValidation::Covers(row, next, leftmargin + srect.Width)) {
			valid = false;
			break;
		}
		if (tint) {
			blitter.Blit_Copy_Tinted(dbuffer, row, srect.Width, leftmargin, current_z, (void *)zbuffer_offset, (void *)abuffer_offset, alpha, warp_offset, (void *)zshapelock, tint);
		} else {
			blitter.Blit(dbuffer, row, srect.Width, leftmargin, current_z, (void *)zbuffer_offset, (void *)abuffer_offset, alpha, warp_offset, (void *)zshapelock);
		}
		if (y + 1 == height) break;
		warp_offset ^= 3;
		dbuffer = static_cast<char *>(dbuffer) + dstride;
		if (DepthBuffer) {
			zbuffer_offset = DepthBuffer->Wrap_Overflow(zbuffer_offset + 2 * zbuffer_pitch);
			if (zshape) zshapelock += zshapew;
			else {
				z_fraction += z_step_denominator;
				if (z_fraction >= z_step_numerator) {
					current_z += grad->WrapIncrement;
					z_fraction -= z_step_numerator;
				}
			}
		}
		if (AlphaBuffer) abuffer_offset = AlphaBuffer->Wrap_Overflow(abuffer_offset + 2 * abuffer_pitch);
	}

	if (zshape && zshapelock) zshape->Unlock();
	source.Unlock();
	dest.Unlock();
	return valid;
}

// TEMPLATE: GAMEMD 0x00437F10
// ??H?$TPoint2D@H@@QBE?BV0@ABV0@@Z

// TEMPLATE: GAMEMD 0x00437F30
// ?Top_Left@?$TRect@H@@QBE?AV?$TPoint2D@H@@XZ
