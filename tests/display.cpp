// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Build this console test separately from gamemd.exe.
#include "always.h"
#include "abuffer.h"
#include "blitter.h"
#include "blit.h"
#include "convert.h"
#include "palette.h"
#include "terrain_light.h"
#include "shp_validation.h"
#include "polygon.h"
#include "stbuffer.h"
#include "rle.h"
#include "bsurface.h"
#include "d2d_display.h"
#ifdef RA2_DISPLAY_TESTS
#include "d2d_probe.h"
#endif
#include "dsurface.h"
#include "radbeam.h"
#include "movie_pixels.h"
#include "file_chunk.h"
#include "preview_codec.h"
#include "lzo.h"
#include <fcntl.h>
#include <io.h>
#include <memory>
#include "zbuffer.h"
#include "savefields.h"
#include <cstdio>
#include <cstdlib>
#include <climits>

// RGBClass also implements persistence. It must remain unused by these tests.
HRESULT save::TransferFields(IStream *, const std::type_info &, void *, bool) { std::abort(); }

Surface *VisibleSurface = nullptr;
extern ABuffer *AlphaBuffer;
extern ZBuffer *DepthBuffer;
int VideoModeWidth = 640;
int VideoModeHeight = 480;

#define CHECK(expression) do { if (!(expression)) { \
	std::fprintf(stderr, "%s(%d) failed %s\n", __FILE__, __LINE__, #expression); \
	std::exit(1); \
} } while (0)

static void CheckShapeFile()
{
	constexpr int offset = sizeof(SHPStruct) + sizeof(SHPFrame);
	alignas(SHPFrame) unsigned char raw[offset + 8] = {};
	auto *file = reinterpret_cast<SHPFile *>(raw);
	file->Count = 1;
	auto &frame = file->Frames[0];
	frame.Width = frame.Height = 2;
	frame.Offset = offset;
	CHECK(!ShapeValidation::Header(file, offset - 1));
	CHECK(ShapeValidation::Header(file, offset));
	CHECK(!ShapeValidation::File(file, offset + 3));
	CHECK(ShapeValidation::File(file, offset + 4));
	frame.Offset = -1;
	CHECK(!ShapeValidation::File(file, sizeof(raw)));
	frame.Offset = offset - 1;
	CHECK(!ShapeValidation::File(file, sizeof(raw)));
	frame.Offset = offset;
	frame.Flags = 3;
	raw[offset] = 3;
	raw[offset + 3] = 5;
	CHECK(ShapeValidation::File(file, sizeof(raw)));
	CHECK(!ShapeValidation::File(file, sizeof(raw) - 1));
	CHECK(!ShapeValidation::File(file, offset + 4));
	raw[offset + 3] = 1;
	CHECK(!ShapeValidation::File(file, sizeof(raw)));
	frame.Offset = 0;
	CHECK(ShapeValidation::File(file, offset));
	file->Flags = -1;
	CHECK(!ShapeValidation::Header(file, sizeof(raw)));
}

static void CheckTerrainLighting()
{
	int red = 500, green = 250, blue = 125;
	CHECK(TerrainLight::Normalize(red, green, blue) == 32768);
	CHECK(red == 1000 && green == 500 && blue == 250);
	red = green = blue = 0;
	CHECK(TerrainLight::Normalize(red, green, blue) == 0);
	CHECK(red == 1000 && green == 1000 && blue == 1000);
	red = 1500; green = 0; blue = 750;
	CHECK(TerrainLight::Normalize(red, green, blue) == 98304);
	CHECK(red == 1000 && green == 0 && blue == 500);
	CHECK(TerrainLight::Falloff(3, 4, 10) == 500);
	CHECK(TerrainLight::Falloff(0, 0, 0) == 0);
	CHECK(TerrainLight::Falloff(0, 0, 300) == 1000);
	CHECK(TerrainLight::Falloff(300, 0, 300) == 0);
	CHECK(TerrainLight::Falloff(48000, 64000, 160000) == 500);
	struct Light { int RedTint, GreenTint, BlueTint, Intensity; };
	TerrainLight::Contribution mix;
	mix.Add(Light{900, 600, 400, -150}, 500);
	mix.Add(Light{-500, 500, 250, 100}, 200);
	CHECK(mix.Red == 350 && mix.Green == 400 && mix.Blue == 250 && mix.Ambient == -55);
}

static void CheckWaveRaster()
{
	Point2D square[] = {{1, 1}, {7, 1}, {7, 5}, {1, 5}};
	Point2D crossed[] = {{0, 0}, {5, 8}, {0, 6}, {5, 10}};
	Point2D spans[6] = {};
	spans[4] = Point2D(21, 42);
	PolygonRasterStruct output;
	output.Count = 4;
	output.Points = spans;
	PolygonShapeStruct input;
	input.Count = 4;
	input.Vertices = square;
	Rasterize_Polygon(input, output);
	CHECK(output.Count == 4 && output.BaseY == 1 && spans[4] == Point2D(21, 42));
	output.Count = 2;
	Rasterize_Polygon(input, output);
	CHECK(!output.Count);
	output.Count = 4;
	input.Vertices = crossed;
	Rasterize_Polygon(input, output);
	CHECK(!output.Count && spans[4] == Point2D(21, 42));

	// The six-point wave has two center vertices. The four side points
	// used to collapse to the map origin when the two XY positions met.
	Point2D folded[] = {{0, 0}, {20, 4}, {0, 0}, {0, 0}, {20, 2}, {0, 0}};
	input.Count = 6;
	input.Vertices = folded;
	PolygonRasterStruct wave;
	Rasterize_Polygon(input, wave);
	CHECK(!wave.Count && !wave.Points);

	// A valid six-point wave crossing the top edge still contributes all
	// four interior rows without touching the end of the supplied array.
	Point2D edge[] = {{1, -1}, {4, -2}, {7, -1}, {7, 2}, {4, 3}, {1, 2}};
	input.Vertices = edge;
	output.Count = 4;
	Rasterize_Polygon(input, output);
	CHECK(output.Count == 4 && output.BaseY == -1 && spans[4] == Point2D(21, 42));
	for (int i = 0; i < output.Count; ++i) {
		CHECK(spans[i].X >= 1 && spans[i].Y < 7 && spans[i].X <= spans[i].Y);
	}
	// Keep adjacent X deltas representable so this exercises the exclusive
	// right-edge subtraction itself rather than the delta overflow guard.
	for (auto &vertex : edge) vertex.X -= 10;
	edge[1].X = INT_MIN;
	Rasterize_Polygon(input, output);
	CHECK(!output.Count && spans[4] == Point2D(21, 42));
}

static void CheckVehiclePalette()
{
	// A cached turret and an uncached hull must share single-byte indices
	// until the last blit. Neighbouring bytes stand in for other scanlines.
	BSurface indices(5, 3, 1);
	CHECK(indices.Fill(77));
	PaletteClass palette;
	palette[17] = RGBClass(12, 34, 56);
	palette[200] = RGBClass(250, 17, 133);
	palette[77] = RGBClass(45, 224, 45);
	ConvertClass compose(palette, palette, indices);
	CHECK(compose.Is_Index_Buffer() && compose.Bytes_Per_Pixel() == 1);
	auto *data = static_cast<unsigned char *>(indices.Lock());
	CHECK(data);
	const unsigned char hull[5] = {17, 17, 0, 17, 17};
	const unsigned char turret[] = {0, 1, 200, 0, 2, 200};
	compose.Blitter_From_Flags(SHAPE_NORMAL)->BlitForward(data + 5, hull, 5);
	compose.RLEBlitter_From_Flags(SHAPE_NORMAL)->Blit(data + 5, turret, 5);
	for (int i = 0; i < 5; ++i) CHECK(data[i] == 77 && data[i + 10] == 77);
	const unsigned char expected[] = {17, 200, 77, 17, 200};
	CHECK(!memcmp(data + 5, expected, 5));
	DSurface target(5, 1);
	ConvertClass screen(palette, palette, target);
	CHECK(!screen.Is_Index_Buffer() && screen.Bytes_Per_Pixel() == 4);
	auto *rgb = static_cast<Pixel32 *>(target.Lock());
	CHECK(rgb);
	screen.Blitter_From_Flags(SHAPE_NORMAL)->BlitForward(rgb, data + 5, 5);
	CHECK(rgb[0] == 0x0c2238 && rgb[1] == 0xfa1185 && rgb[2] == 0x2de02d && rgb[3] == rgb[0] && rgb[4] == rgb[1]);
	CHECK(target.Unlock() && indices.Unlock());

	BSurface sprite(256, 2, 1);
	auto *frame = static_cast<unsigned char *>(sprite.Lock());
	CHECK(frame);
	for (int i = 0; i < 256; ++i) frame[i] = static_cast<unsigned char>(i & 1);
	memset(frame + 256, 0, 256);
	CHECK(sprite.Unlock());
	StaticBufferClass cache(512);
	CHECK(!cache.Add(sprite, Rect(0, 0, 257, 2), 0, 0));
	auto *entry = cache.Add(sprite, sprite.Get_Rect(), -43, 15);
	CHECK(entry && entry->Width == 256 && entry->Height == 2 && entry->X == -43 && !sprite.Is_Locked());
	RLEEngine rle;
	unsigned char row[257] = {};
	row[256] = 65;
	CHECK(rle.Line_Decompress(entry->Data, row) == 256);
	for (int i = 0; i < 256; ++i) CHECK(row[i] == (i & 1));
	CHECK(rle.Line_Decompress(entry->Data + 386, row) == 256 && row[256] == 65);
	for (int i = 0; i < 256; ++i) CHECK(!row[i]);
	CHECK(!cache.Add(sprite, sprite.Get_Rect(), 0, 0) && !sprite.Is_Locked());
	CHECK(cache.Add(sprite, Rect(0, 1, 256, 1), 0, 0) && !sprite.Is_Locked());
}

static void CheckTranslucency()
{
	auto reference = [](Pixel32 fg, Pixel32 bg, int transparent) {
		Pixel32 result = 0;
		for (int shift = 0; shift < 24; shift += 8) {
			const unsigned front = (fg >> shift) & 255;
			const unsigned back = (bg >> shift) & 255;
			result |= ((front * (100 - transparent) + back * transparent + 99) / 100) << shift;
		}
		return result;
	};
	for (unsigned i = 0; i < 256; ++i) {
		for (unsigned j = 0; j < 256; ++j) {
			Pixel32 fg = Pack_RGB32(i, 255 - j, i ^ 23);
			Pixel32 bg = Pack_RGB32(j, 255 - i, j ^ 71);
			CHECK(Translucent_RGB32<25>(fg, bg) == reference(fg, bg, 25));
			CHECK(Translucent_RGB32<50>(fg, bg) == reference(fg, bg, 50));
			CHECK(Translucent_RGB32<75>(fg, bg) == reference(fg, bg, 75));
		}
	}

	DSurface page(513, 2);
	ABuffer alpha(page.Get_Rect());
	ZBuffer depth(page.Get_Rect());
	AlphaBuffer = &alpha;
	DepthBuffer = &depth;
	CHECK(depth.Get_Buffer_Offset(Point2D(-1, 0)) == depth.Get_Buffer_Offset(Point2D(512, 1)));
	CHECK(alpha.Get_Buffer_Offset(Point2D(513, 1)) == alpha.Get_Buffer_Offset(Point2D(0, 0)));
	PaletteClass pal;
	pal[17] = RGBClass(13, 201, 253);
	ConvertClass screen(pal, pal, page);
	BSurface raw(513, 2, 1);
	CHECK(raw.Fill(17));
	CHECK(raw.Put_Pixel(Point2D(0, 0), 0) && raw.Put_Pixel(Point2D(1, 0), 0));
	StaticBufferClass cache(2048);
	auto *entry = cache.Add(raw, raw.Get_Rect(), 0, 0);
	CHECK(entry);
	BSurface encoded(513, 2, 1, entry->Data);
	const Pixel32 bg = 0x5d27dd;
	const Pixel32 fg = 0x0dc9fd;
	for (auto mode : {SHAPE_TRANSLUCENT25, SHAPE_TRANSLUCENT50, SHAPE_TRANSLUCENT75}) {
		const int transparent = mode == SHAPE_TRANSLUCENT25 ? 25 : mode == SHAPE_TRANSLUCENT50 ? 50 : 75;
		const Pixel32 expected = reference(fg, bg, transparent);
		for (auto extra : {0, int(SHAPE_ALPHA), int(SHAPE_ZREAD), int(SHAPE_ZGRAD | SHAPE_ALPHA), int(SHAPE_ZWRITE | SHAPE_ALPHA)}) {
			const auto flags = ShapeFlags_Type(mode | extra);
			for (bool compressed : {false, true}) {
				CHECK(page.Fill(bg) && depth.Fill(0xffff) && alpha.Fill(127));
				const Rect dst(-1, 0, 513, 2);
				if (compressed) {
					CHECK(RLE_Blit(page, dst, encoded, encoded.Get_Rect(), *screen.RLEBlitter_From_Flags(flags), 0, ZGRAD_GROUND));
				} else {
					CHECK(Bit_Blit(page, dst, raw, raw.Get_Rect(), *screen.Blitter_From_Flags(flags), 0, ZGRAD_GROUND));
				}
				CHECK(page.Get_Pixel(Point2D(0, 0)) == bg);
				CHECK(page.Get_Pixel(Point2D(0, 1)) == expected);
				CHECK(page.Get_Pixel(Point2D(1, 0)) == expected);
				CHECK(page.Get_Pixel(Point2D(511, 1)) == expected);
				CHECK(page.Get_Pixel(Point2D(512, 1)) == bg);
			}
		}
	}
	CHECK(page.Fill(bg) && depth.Fill(0xffff));
	BSurface zshape(513, 2, 1);
	CHECK(zshape.Fill(0));
	const auto *zread = screen.RLEBlitter_From_Flags(SHAPE_ZREAD);
	CHECK(RLE_Blit(page, page.Get_Rect(), page.Get_Rect(), encoded, encoded.Get_Rect(), encoded.Get_Rect(), *zread, 0, ZGRAD_NONE, 1000, 0, &zshape));
	CHECK(!RLE_Blit(page, page.Get_Rect(), page.Get_Rect(), encoded, encoded.Get_Rect(), encoded.Get_Rect(), *zread, 0, ZGRAD_GROUND, 1000, 0, &zshape, Point2D(1, 0)));
	CHECK(!page.Is_Locked() && !encoded.Is_Locked() && !zshape.Is_Locked());
	unsigned char invalid[] = {4, 0, 0, 0};
	BSurface invalidRow(1, 1, 1, invalid);
	CHECK(!RLE_Blit(page, invalidRow.Get_Rect(), invalidRow, invalidRow.Get_Rect(), *zread));
	CHECK(!page.Is_Locked() && !invalidRow.Is_Locked());
	AlphaBuffer = nullptr;
	DepthBuffer = nullptr;
}

static void CheckViewport()
{
	int w = -1, h = -1;
	Display::ReadMode(w, h, "1920", "1080");
	CHECK(w == 1920 && h == 1080);
	CHECK(Display::ParseMode("1366X768", w, h));
	Display::ReadMode(w, h, "999", "999");
	CHECK(w == 1366 && h == 768);
	for (const char *bad : {"0x0", "800", "800X", "800x600x32", "640x479", "4097x720", "1280x99999999999"}) {
		CHECK(!Display::ParseMode(bad, w, h) && w == 1366 && h == 768);
	}
	for (const char *bad : {"", "640bad", "-640", "639", "4097", "9999999999999999999"}) {
		w = h = -1;
		Display::ReadMode(w, h, bad, "480");
		CHECK(w == 800 && h == 600);
	}
	CHECK(Display::ParseMode("4096x4096", w, h) && w == 4096 && h == 4096);
	auto fit = Display::Viewport::Fit(1920, 1080, 640, 480);
	CHECK(fit.left == 240 && fit.top == 0 && fit.width == 1440 && fit.height == 1080);
	int x = 0, y = 0;
	CHECK(!fit.ToGame(x, y) && x == 0 && y == 0);
	x = 1680;
	y = 1079;
	CHECK(!fit.ToGame(x, y) && x == 639 && y == 479);
	x = 960;
	y = 540;
	CHECK(fit.ToGame(x, y) && x == 320 && y == 240);
	for (int width : {640, 641, 799, 853, 1366, 1920}) {
		auto box = Display::Viewport::Fit(width, 1080, 640, 480);
		for (int i = 0; i < 640; ++i) {
			x = i; y = i % 480;
			box.ToClient(x, y);
			CHECK(box.ToGame(x, y) && x == i && y == i % 480);
		}
	}
	CHECK(!Display::Viewport::Fit(0, 0, 640, 480).ToGame(x, y));
}

static void CheckVideo()
{
	Pixel32 palette[256] = {};
	unsigned char rgb[768] = {};
	rgb[765] = 63; rgb[766] = 32; rgb[767] = 1;
	MoviePixels::UpdatePalette(palette, rgb, 768);
	CHECK(palette[255] == 0xff8204 && rgb[765] == 63);
	Pixel32 pixels[4] = {};
	unsigned char indices[] = {255, 0, 255, 255};
	MoviePixels::ExpandRow(pixels, indices, 4, palette);
	CHECK(pixels[1] == 0 && pixels[2] == 0xff8204);
	unsigned char words[] = {0, 0x7c, 0xe0, 3, 31, 0, 0, 0x80};
	MoviePixels::ExpandRow(pixels, words, 4, nullptr);
	CHECK(pixels[0] == 0xff0000 && pixels[1] == 0xff00 && pixels[2] == 0xff && pixels[3] == 0xff8204);
}

static void CheckSurface()
{
	DSurface page(33, 19);
	const Pixel32 color = 0xdb3399;
	CHECK(!page.Is_Lost() && page.Stride() == 132 && page.Bytes_Per_Pixel() == 4);
	CHECK(DSurface::Build_Hicolor_Pixel(DSurface::Deconstruct_Hicolor_Pixel(color)) == color);
	CHECK(!page.Lock(Point2D(-1, 0)) && !page.Lock(Point2D(33, 0)));
	CHECK(page.Fill(color));
	CHECK(page.Get_Pixel(Point2D(32, 18)) == color);
	CHECK(page.Fill_Rect_Trans(Rect(0, 1, 33, 18), RGBClass(0xff, 0, 0x11), 50));
	CHECK(page.Get_Pixel(Point2D(32, 18)) == 0xed1955);
	CHECK(page.Get_Pixel(Point2D(32, 0)) == color);
	HDC dc = page.GetDC();
	CHECK(dc && !page.GetDC());
	CHECK(GetPixel(dc, 32, 0) == RGB(0xdb, 0x33, 0x99));
	CHECK(SetPixelV(dc, 13, 18, RGB(11, 22, 33)));
	CHECK(page.ReleaseDC(dc) && !page.Is_Locked());
	CHECK(page.Get_Pixel(Point2D(13, 18)) == 0x0b1621);
	CHECK(page.Fill(0));
	CHECK(page.Draw_Line(Point2D(-30, 3), Point2D(60, 3), color));
	CHECK(page.Get_Pixel(Point2D(0, 3)) == color && page.Get_Pixel(Point2D(32, 3)) == color);
	CHECK(page.Draw_Ellipse(Point2D(16, 9), 13, 6, page.Get_Rect(), color));
	CHECK(page.Get_Pixel(Point2D(29, 9)) == color);
	CHECK(!page.Is_Locked());

	BSurface src(2, 2, sizeof(Pixel32));
	CHECK(src.Fill(0));
	CHECK(src.Put_Pixel(Point2D(0, 0), 0xff0000));
	CHECK(src.Put_Pixel(Point2D(1, 1), 0x0000ff));
	CHECK(page.Fill(color));
	CHECK(page.Blit_From(Rect(-1, -1, 6, 6), src, src.Get_Rect(), true));
	CHECK(page.Get_Pixel(Point2D(0, 0)) == 0xff0000);
	CHECK(page.Get_Pixel(Point2D(2, 1)) == color);
	CHECK(page.Get_Pixel(Point2D(2, 2)) == 0x0000ff);
	CHECK(page.Get_Pixel(Point2D(4, 4)) == 0x0000ff);
	CHECK(page.Get_Pixel(Point2D(4, 5)) == color);
	CHECK(page.Blit_From(Rect(1, 1, 7, 7), page, Rect(0, 0, 7, 7)));
	CHECK(page.Get_Pixel(Point2D(2, 2)) == 0xff0000);
	CHECK(page.Get_Pixel(Point2D(3, 3)) == 0x0000ff);
	CHECK(page.Blit_From(Rect(0, 0, 8, 8), page, Rect(2, 2, 2, 2), true));
	CHECK(page.Get_Pixel(Point2D(3, 3)) == 0xff0000);
	CHECK(page.Get_Pixel(Point2D(4, 4)) == 0x0000ff);
	CHECK(!src.Is_Locked() && !page.Is_Locked());

	BSurface indices(6, 4, 1);
	CHECK(indices.Fill(215) && indices.Get_Pixel(Point2D(5, 3)) == 215);
	CHECK(!page.Blit_From(indices));
	ABuffer alpha(page.Get_Rect());
	ZBuffer depth(page.Get_Rect());
	AlphaBuffer = &alpha;
	DepthBuffer = &depth;
	CHECK(depth.Get_Surface()->Get_Pixel(Point2D(18, 5)) == 0xffff);
	CHECK(alpha.Get_Surface()->Get_Pixel(Point2D(18, 5)) == 0x7f);
	CHECK(page.Draw_Masked_Line(Point2D(3, 5), Point2D(26, 7), color, false));
	CHECK(!page.Is_Locked());
	AlphaBuffer = nullptr;
	DepthBuffer = nullptr;
}

static void CheckBeams()
{
	using DrawBeam = void (RadBeam::*)(Coord const &, Coord const &, Pixel32);
	static_assert(std::is_same_v<DrawBeam, decltype(&RadBeam::Draw_Line)>);
	constexpr Pixel32 color = 0x87e13a;
	RGBClass rgb = DSurface::Deconstruct_Hicolor_Pixel(color);
	RadBeam pulse(RADBEAM_PULSE);
	pulse.Set_Period(0);
	pulse.Set_Amplitude(0);
	pulse.Set_Color(rgb);
	pulse.Set_Source(Coord(0, 0, 0));
	pulse.Set_Target(Coord(3, 4, 0));
	pulse.Compute_Delta();
	pulse.Start_Pass();
	CHECK(pulse.SegmentCount == 1);
	pulse.Segment = 0;
	pulse.Compute_Pulse_Step();
	CHECK(pulse.PointB == pulse.TargetLocation && DSurface::Build_Hicolor_Pixel(pulse.Tint) == color);
	RadBeam swing(RADBEAM_SWING);
	swing.Set_Period(0);
	swing.Set_Segment_Length(0);
	swing.Setup_Swing();
	swing.Update_Swing();
	CHECK(swing.SegmentCount == 0);
	swing.Set_Target(Coord(60000, 31000, 110));
	swing.Setup_Swing();
	swing.Update_Swing();
	CHECK(swing.SegmentCount > 60000);
	swing.Segment = swing.SegmentCount - 1;
	swing.Compute_Swing_Step();
	CHECK(swing.PointB == swing.TargetLocation);

	constexpr Pixel32 back = 0x1c397e;
	DSurface page(30, 21);
	const Rect bounds(3, 4, 19, 11);
	ABuffer light(bounds);
	ZBuffer depth(bounds);
	AlphaBuffer = &light;
	DepthBuffer = &depth;
	CHECK(page.Fill(back));
	CHECK(page.Draw_Depth_Shaded_Line(bounds, Point2D(-5, 1), Point2D(22, 1), color, -12, 15, true));
	for (int x = 0; x < 30; ++x) {
		CHECK(page.Get_Pixel(Point2D(x, 5)) == (x >= 3 && x < 22 ? color : back));
		CHECK(page.Get_Pixel(Point2D(x, 6)) == back);
	}
	CHECK(depth.Get_Surface()->Get_Pixel(Point2D(0, 1)) == ZBUFFER_MAX - 8);
	CHECK(depth.Get_Surface()->Get_Pixel(Point2D(18, 1)) == ZBUFFER_MAX + 10);
	CHECK(light.Fill(254));
	CHECK(page.Draw_Depth_Shaded_Line(bounds, Point2D(3, 9), Point2D(3, 0), color, 80, -80, false));
	CHECK(page.Get_Pixel(Point2D(6, 7)) == 0xffff74);
	CHECK(page.Get_Pixel(Point2D(5, 7)) == back);
	CHECK(light.Fill(127));
	CHECK(depth.Fill(0xffff));
	CHECK(page.Fill(back));
	CHECK(page.Draw_Depth_Antialiased_Line(bounds, Point2D(0, 0), Point2D(18, 0), rgb, -90, 90, false, true, false, true, 1.5f));
	for (int x = 3; x < 21; ++x) {
		CHECK(page.Get_Pixel(Point2D(x, 4)) == 0x87393a);
		CHECK(page.Get_Pixel(Point2D(x, 5)) == back);
	}
	CHECK(page.Fill(back));
	CHECK(depth.Get_Surface()->Put_Pixel(Point2D(1, 3), 1));
	CHECK(light.Get_Surface()->Put_Pixel(Point2D(3, 3), 0));
	CHECK(page.Draw_Depth_Antialiased_Line(bounds, Point2D(0, 2), Point2D(8, 6), rgb, 0, 0, true, true, true, true, 1.0f));
	CHECK(page.Get_Pixel(Point2D(4, 6)) == Average_RGB32(color, back));
	CHECK(page.Get_Pixel(Point2D(4, 7)) == back);
	CHECK(page.Get_Pixel(Point2D(6, 7)) == back);
	CHECK(page.Get_Pixel(Point2D(6, 8)) == Average_RGB32(color, back));
	CHECK(depth.Fill(0xffff));
	CHECK(light.Fill(127));
	CHECK(page.Fill(back));
	Point2D start(2, 3), end(17, 3);
	CHECK(page.Draw_Trail_Line(bounds, start, end, rgb, 128, 0, 0));
	CHECK(page.Get_Pixel(Point2D(5, 7)) == 0x528d5c);
	CHECK(page.Fill(0));
	RGBClass dim(2, 3, 4);
	CHECK(page.DrawRGBMultiplyingLine(bounds, start, end, dim, 1.0f, 0, 0));
	CHECK(page.Get_Pixel(Point2D(5, 7)) == 0x020304);
	// Scroll the rings separately. Both samples must follow their own origin.
	light.Pan(-2, 1, 127);
	depth.Pan(3, -1, 0xffff);
	*reinterpret_cast<unsigned short *>(light.Get_Buffer_Offset(Point2D(4, 3))) = 0;
	*reinterpret_cast<unsigned short *>(depth.Get_Buffer_Offset(Point2D(6, 3))) = 1;
	CHECK(page.Fill(back));
	CHECK(page.Draw_Depth_Shaded_Line(bounds, end, start, color, 0, 0, false));
	for (int x = 2; x < 17; ++x) {
		CHECK(page.Get_Pixel(Point2D(3 + x, 7)) == (x == 4 || x == 6 ? back : color));
	}
	CHECK(!page.Is_Locked());
	AlphaBuffer = nullptr;
	DepthBuffer = nullptr;
}

static void CheckCompression()
{
	std::vector<unsigned char> dict(64 * 1024);
	for (unsigned size : {0u, 1u, 2u, 3u, 4u, 13u, 14u, 16u, 64u, 238u, 4095u, 8192u, 65536u}) {
		std::vector<unsigned char> raw(size + 1), encoded(size * 2 + 70), decoded(size + 2);
		for (unsigned pattern = 0; pattern < 3; ++pattern) {
			unsigned seed = 123;
			for (unsigned i = 0; i < size; ++i) {
				seed = seed * 1664525 + 1013904223;
				raw[i] = static_cast<unsigned char>(pattern == 0 ? 17 : pattern == 1 ? i % 83 : seed >> 24);
			}
			unsigned written = unsigned(encoded.size());
			CHECK(lzo1x_1_compress(raw.data(), size, encoded.data(), &written, dict.data()) == LZO_E_OK);
			unsigned out = size;
			decoded[size] = 91;
			CHECK(lzo1x_decompress(encoded.data(), written, decoded.data(), &out, nullptr) == LZO_E_OK);
			CHECK(out == size && !memcmp(raw.data(), decoded.data(), size) && decoded[size] == 91);
			if (size) {
				out = size - 1;
				CHECK(lzo1x_decompress(encoded.data(), written, decoded.data(), &out, nullptr) != LZO_E_OK);
			}
			out = size;
			CHECK(lzo1x_decompress(encoded.data(), written - 1, decoded.data(), &out, nullptr) != LZO_E_OK);
		}
	}
}

static void CheckPreview()
{
	std::vector<unsigned char> data;
	DSurface image(123, 82);
	CHECK(image.Fill(0x123456));
	CHECK(image.Put_Pixel(Point2D(0, 0), 0x7744fd));
	CHECK(image.Put_Pixel(Point2D(122, 81), 0x03e080));
	CHECK(PreviewCodec::EncodeMap(image, data));
	std::unique_ptr<DSurface> decoded(PreviewCodec::DecodeMap(data.data(), int(data.size()), 123, 82));
	CHECK(decoded && decoded->Get_Pixel(Point2D(0, 0)) == 0x7744fd);
	CHECK(decoded->Get_Pixel(Point2D(122, 81)) == 0x03e080);
	CHECK(!PreviewCodec::DecodeMap(data.data(), int(data.size()), 123, 0));
	CHECK(!PreviewCodec::DecodeMap(data.data(), int(data.size()) - 1, 123, 82));
	CHECK(!PreviewCodec::DecodeMap(data.data(), int(data.size()), 123, 81));
	CHECK(PreviewCodec::EncodeNetwork(image, data));
	decoded.reset(PreviewCodec::DecodeNetwork(data.data(), int(data.size())));
	CHECK(decoded && decoded->Get_Width() == 62 && decoded->Get_Height() == 41);
	CHECK(decoded->Get_Pixel(Point2D(0, 0)) == 0x7744fd);
	CHECK(decoded->Get_Pixel(Point2D(61, 40)) == 0x123456);
	CHECK(!PreviewCodec::DecodeNetwork(data.data(), int(data.size()) - 1));
	data[0] ^= 1;
	CHECK(!PreviewCodec::DecodeNetwork(data.data(), int(data.size())));
	DSurface large(2400, 1200);
	CHECK(large.Fill(0x344569) && PreviewCodec::EncodeNetwork(large, data));
	decoded.reset(PreviewCodec::DecodeNetwork(data.data(), int(data.size())));
	CHECK(decoded && decoded->Get_Width() == 512 && decoded->Get_Height() == 256);
	CHECK(FileChunk::Fits(PreviewCodec::Capacity(512, 512), 192));
	CHECK(FileChunk::Fits(192 * 65536, 192) && !FileChunk::Fits(192 * 65536 + 1, 192));
	CHECK(FileChunk::Valid(192 * 65536, 192, 65535, 192, 192));
	CHECK(FileChunk::Valid(193, 192, 1, 1, 192));
	CHECK(!FileChunk::Valid(193, 192, 1, 192, 192));
	CHECK(!FileChunk::Valid(193, 192, 2, 1, 192));
	CHECK(!FileChunk::Valid(193, 192, 0, 192, 191));
}

static void CheckMapArchive()
{
	_setmode(_fileno(stdin), _O_BINARY);
	int info[3];
	int count = 0;
	while (std::fread(info, sizeof(int), 3, stdin) == 3) {
		const int width = info[0], height = info[1], length = info[2];
		CHECK(length > 0 && length <= PreviewCodec::Capacity(width, height));
		std::vector<unsigned char> data(length);
		CHECK(std::fread(data.data(), 1, length, stdin) == unsigned(length));
		std::unique_ptr<DSurface> image(PreviewCodec::DecodeMap(data.data(), length, width, height));
		CHECK(image && image->Get_Width() == width && image->Get_Height() == height);
		CHECK(PreviewCodec::EncodeNetwork(*image, data) && FileChunk::Fits(unsigned(data.size()), 192));
		std::unique_ptr<DSurface> thumbnail(PreviewCodec::DecodeNetwork(data.data(), int(data.size())));
		CHECK(thumbnail && thumbnail->Get_Pixel(Point2D(0, 0)) == image->Get_Pixel(Point2D(0, 0)));
		++count;
	}
	CHECK(count);
	std::printf("Decoded %d map previews and verified thumbnail round trips\n", count);
}

static WNDPROC routingProcedure;
static int clicks;

static LRESULT CALLBACK ReceiveClick(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
	if (message == WM_COMMAND && LOWORD(wp) == 11 && HIWORD(wp) == BN_CLICKED) {
		++clicks;
		return 0;
	}
	return CallWindowProcW(routingProcedure, window, message, wp, lp);
}

static void CheckChildRouting(HWND window, int width, int height)
{
	CHECK(SetWindowPos(window, nullptr, width < 640 ? -753 : 45, width < 640 ? -578 : 24, width, height, SWP_NOZORDER | SWP_NOACTIVATE));
	const HINSTANCE instance = GetModuleHandleW(nullptr);
	const DWORD style = WS_CHILD | WS_VISIBLE;
	HWND dialog = CreateWindowExW(0, L"STATIC", L"", style, 20, 30, 620, 450, window, nullptr, instance, nullptr);
	CHECK(dialog);
	routingProcedure = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(dialog, GWLP_WNDPROC, LONG_PTR(ReceiveClick)));
	CHECK(routingProcedure);
	HWND button = CreateWindowExW(0, L"BUTTON", L"", style, 500, 310, 96, 36, dialog, HMENU(11), instance, nullptr);
	CHECK(button);
	HWND overlay = CreateWindowExW(WS_EX_TRANSPARENT, L"STATIC", L"", style, 500, 310, 96, 36,
		dialog, nullptr, instance, nullptr);
	CHECK(overlay && SetWindowPos(overlay, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE));

	const auto box = Display::GetViewport(window);
	int x = 531, y = 351;
	box.ToClient(x, y);
	POINT physical = {x, y};
	CHECK(ClientToScreen(window, &physical));
	POINT logical = {531, 351};
	CHECK(ClientToScreen(window, &logical));
	const auto hit = Display::LogicalScreenPoint(MAKELPARAM(physical.x, physical.y));
	CHECK(hit.x == logical.x && hit.y == logical.y && Display::LogicalControlAt(hit) == button);
	MSG wheel = {window, WM_MOUSEWHEEL, 0, MAKELPARAM(physical.x, physical.y)};
	Display::TranslateMouse(wheel);
	CHECK(wheel.hwnd == button && wheel.lParam == MAKELPARAM(logical.x, logical.y));

	// Even if Windows initially selected the wrong child (possibly at a
	// negative offset), the dispatch must reach the visual button once.
	POINT wrong = physical;
	CHECK(ScreenToClient(overlay, &wrong));
	MSG mouse = {overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(wrong.x, wrong.y)};
	Display::TranslateMouse(mouse);
	CHECK(mouse.hwnd == button && mouse.lParam == MAKELPARAM(11, 11));
	CHECK(mouse.pt.x == logical.x && mouse.pt.y == logical.y);
	clicks = 0;
	DispatchMessageW(&mouse);
	CHECK(GetCapture() == button);
	mouse = {window, WM_LBUTTONUP, 0, MAKELPARAM(x, y)};
	Display::TranslateMouse(mouse);
	CHECK(mouse.hwnd == button && mouse.lParam == MAKELPARAM(11, 11));
	DispatchMessageW(&mouse);
	CHECK(clicks == 1 && !GetCapture());

	EnableWindow(button, FALSE);
	CHECK(Display::LogicalControlAt(hit) == dialog);
	EnableWindow(button, TRUE);
	ShowWindow(button, SW_HIDE);
	CHECK(Display::LogicalControlAt(hit) == dialog);
	ShowWindow(button, SW_SHOWNA);

	if (box.left != 0 || box.top != 0) {
		mouse = {window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y)};
		Display::TranslateMouse(mouse);
		DispatchMessageW(&mouse);
		CHECK(GetCapture() == button);
		mouse = {window, WM_LBUTTONUP, 0, MAKELPARAM(0, 0)};
		Display::TranslateMouse(mouse);
		CHECK(mouse.hwnd == button && mouse.message == WM_CANCELMODE);
		DispatchMessageW(&mouse);
		CHECK(clicks == 1 && !GetCapture());
		mouse = {window, WM_XBUTTONDBLCLK, 0, MAKELPARAM(0, 0)};
		Display::TranslateMouse(mouse);
		CHECK(mouse.message == WM_NULL);
	}
	CHECK(DestroyWindow(dialog));
}

static void CheckMonitorPositions()
{
	int x = -1750, y = -800;
	const RECT upperLeft{-1920, -1080, 0, -40};
	Display::FitPosition(x, y, 800, 600, upperLeft);
	CHECK(x == -1750 && y == -800);
	x = INT_MAX;
	y = INT_MIN;
	Display::FitPosition(x, y, 800, 600, upperLeft);
	CHECK(x == -800 && y == -1080);
	const RECT lowerRight{1920, 1080, 4480, 2480};
	Display::FitPosition(x, y, 800, 600, lowerRight);
	CHECK(x == 1920 && y == 1080);
	x = 3200;
	y = 1360;
	Display::FitPosition(x, y, 800, 600, lowerRight);
	CHECK(x == 3200 && y == 1360);
	Display::FitPosition(x, y, 4096, 4096, lowerRight);
	CHECK(x == 1920 && y == 1080);
}

#ifdef RA2_DISPLAY_TESTS
static void CheckTargetFallback(HWND window)
{
	using namespace D2DProbe;
	default_targets = software_targets = bitmaps = 0;
	default_limit = 1024;
	CHECK(Display::SetMode(window, 640, 480));
	CHECK(default_targets == 1 && !software_targets && bitmaps == 1);
	CHECK(Display::SetMode(window, 1280, 720));
	CHECK(default_targets == 1 && software_targets == 1 && bitmaps == 2);
	auto pixels = std::make_unique<Pixel32[]>(1280 * 720);
	for (int i = 0; i < 3; ++i) {
		CHECK(Display::SetMode(window, 1280, 720));
		CHECK(Display::Present(pixels.get(), 1280, 720, 1280 * sizeof(Pixel32)));
	}
	CHECK(SetWindowPos(window, nullptr, 0, 0, 800, 600, SWP_NOZORDER | SWP_NOACTIVATE));
	CHECK(Display::Present(pixels.get(), 1280, 720, 1280 * sizeof(Pixel32)));
	CHECK(default_targets == 1 && software_targets == 1 && bitmaps == 2);
	CHECK(Display::SetMode(window, 640, 480));
	CHECK(default_targets == 1 && software_targets == 1 && bitmaps == 3);

	// A software failure must not create a second software target.
	bitmap_failure = E_FAIL;
	CHECK(!Display::SetMode(window, 800, 600));
	CHECK(default_targets == 1 && software_targets == 1 && bitmaps == 3);
	CHECK(Display::Present(pixels.get(), 640, 480, 640 * sizeof(Pixel32)));
	CHECK(default_targets == 2 && software_targets == 1 && bitmaps == 4);

	// A transient device loss restarts the default path, whereas a bitmap
	// allocation failure on that path switches to software exactly once.
	bitmap_failure = D2DERR_RECREATE_TARGET;
	CHECK(Display::SetMode(window, 800, 600));
	CHECK(default_targets == 3 && software_targets == 1 && bitmaps == 5);
	bitmap_failure = E_FAIL;
	CHECK(Display::SetMode(window, 640, 480));
	CHECK(default_targets == 3 && software_targets == 2 && bitmaps == 6);
	CHECK(Display::Present(pixels.get(), 640, 480, 640 * sizeof(Pixel32)));
	Display::Shutdown();
	default_limit = UINT_MAX;
}
#endif

static void CheckPresentation()
{
	// Exercise the actual HWND target without showing a window on the desktop.
	HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 1280, 720,
		nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	CHECK(window && Display::SetMode(window, VideoModeWidth, VideoModeHeight));
	CHECK(!Display::SetMode(window, 639, 480));
	VisibleSurface = DSurface::Create_Primary();
	CHECK(VisibleSurface && VisibleSurface->Fill(0x12abef));
	CHECK(Display::Flush());
	CHECK(VisibleSurface->Lock());
	CHECK(!Display::Flush());
	CHECK(VisibleSurface->Unlock() && Display::Flush());
	MSG mouse = {window, WM_MOUSEMOVE, 0, MAKELPARAM(640, 360)};
	Display::TranslateMouse(mouse);
	CHECK(LOWORD(mouse.lParam) == 320 && HIWORD(mouse.lParam) == 240);
	mouse = {window, WM_LBUTTONDOWN, 0, MAKELPARAM(0, 0)};
	Display::TranslateMouse(mouse);
	CHECK(mouse.message == WM_NULL);
	CheckChildRouting(window, 1280, 720);
	CheckChildRouting(window, 320, 240);
	CheckChildRouting(window, 640, 720);
	CHECK(SetWindowPos(window, nullptr, 0, 0, 800, 600, SWP_NOZORDER | SWP_NOACTIVATE));
	CHECK(Display::Flush());
	CHECK(Display::SizeWindow(window, 4096, 4096));
	RECT bounds;
	CHECK(GetWindowRect(window, &bounds));
	CHECK(bounds.left >= 0 && bounds.top >= 0 && bounds.right <= GetSystemMetrics(SM_CXSCREEN) && bounds.bottom <= GetSystemMetrics(SM_CYSCREEN));
	CHECK(Display::Flush());
	delete VisibleSurface;
	VisibleSurface = nullptr;
	Display::Shutdown();
#ifdef RA2_DISPLAY_TESTS
	CheckTargetFallback(window);
#endif
	DestroyWindow(window);
}

void CheckTransfer();
void CheckStockStrings();

int __cdecl main(int argc, char **argv)
{
	if (argc == 2 && !std::strcmp(argv[1], "--preview-stream")) {
		CheckMapArchive();
		return 0;
	}
	if (argc == 2 && !std::strcmp(argv[1], "--csf-stream")) {
		_setmode(_fileno(stdin), _O_BINARY);
		CheckStockStrings();
		return 0;
	}
	CheckTransfer();
	CheckCompression();
	CheckPreview();
	CheckViewport();
	CheckShapeFile();
	CheckTerrainLighting();
	CheckWaveRaster();
	CheckBeams();
	CheckVehiclePalette();
	CheckTranslucency();
	CheckVideo();
	CheckSurface();
	CheckMonitorPositions();
	CheckPresentation();
	std::puts("Display tests passed");
}
