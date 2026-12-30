// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "pixel32.h"
#include "voxdrsys.h"
#include "_voxel.h"
#include "bsurface.h"
#include "stbuffer.h"
#include "voxlib.h"
#include "wwfile.h"
#include <climits>

// SYNTHETIC: GAMEMD 0x007539B0 SYMBOL
// _$E2

BOOL VoxelDrawSystem::EnableLighting;

BOOL VoxelDrawSystem::EnableZBuffer;

unsigned char VoxelDrawBuffer[VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT * VOXEL_BITMAP_BPP];

// SYNTHETIC: GAMEMD 0x007539D0 SYMBOL
// _$E7
// SYNTHETIC: GAMEMD 0x00753A30 SYMBOL
// _$E5
BSurface VoxelSurface(VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT, VOXEL_BITMAP_BPP, VoxelDrawBuffer);

unsigned char VoxelDrawZBuffer[VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT * VOXEL_BITMAP_BPP];

// SYNTHETIC: GAMEMD 0x00753A50 SYMBOL
// _$E12
// SYNTHETIC: GAMEMD 0x00753AB0 SYMBOL
// _$E10
BSurface VoxelZSurface(VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT, VOXEL_BITMAP_BPP, VoxelDrawZBuffer);

// SYNTHETIC: GAMEMD 0x00753AD0 SYMBOL
// _$E15
Vector3 MinVoxelBounds;

// SYNTHETIC: GAMEMD 0x00753AE0 SYMBOL
// _$E18
Vector3 MaxVoxelBounds;

// SYNTHETIC: GAMEMD 0x00753AF0 SYMBOL
// _$E21
Rect LastRenderRect(0, 0, VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT);

// SYNTHETIC: GAMEMD 0x00753B10 SYMBOL
// _$E24
static constexpr int MaxVoxelSections = 64;
VoxelRenderStruct VoxelRenderData[MaxVoxelSections];

// SYNTHETIC: GAMEMD 0x00753B40 SYMBOL
// _$E27
VoxelShadowRenderStruct VoxelShadowRenderData[MaxVoxelSections];

int VoxelRenderDataCount = 0;

int VoxelShadowRenderDataCount = 0;

RGBStruct VoxelRGBColors[VOXEL_PALETTE_SIZE];
unsigned char VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];

Pixel32 VoxelColors[VOXEL_PALETTE_SIZE];

int VPLRemapStart;

int VPLRemapEnd;

int VPLLUTCount;

int VPLUnused;

unsigned char Voxel256Array[VOXEL_PALETTE_SIZE];

// FUNCTION: GAMEMD 0x00753B70
int VoxelDrawSystem::Load_VPL_File(FileClass & file)
{
	VoxelPaletteLibrary vpl(VoxelRGBColors, VoxelPaletteTranslateTable);
	int result = vpl.Read_File(file);
	if (result != 0) {
		for (auto &level : VoxelPaletteTranslateTable) {
			for (int i = 0; i < VOXEL_PALETTE_SIZE; ++i) level[i] = static_cast<unsigned char>(i);
		}
	}
	VPLRemapStart = vpl.Header.RemapStart;
	VPLRemapEnd = vpl.Header.RemapEnd;
	VPLLUTCount = vpl.Header.LUTCount;
	VPLUnused = vpl.Header.Unused;
	return(result);
}

// FUNCTION: GAMEMD 0x00753BD0
void VoxelDrawSystem::Init_256_Array(void)
{
	for (int i = 0; i < (int)sizeof(Voxel256Array); i++) {
		Voxel256Array[i] = i;
	}
}

// FUNCTION: GAMEMD 0x00753BF0
void VoxelDrawSystem::Convert_Voxel_Colors(int red_left, int red_right, int green_left, int green_right, int blue_left, int blue_right)
{
	for (unsigned i = 0; i < VOXEL_PALETTE_SIZE; i++) {
		unsigned char red = VoxelRGBColors[i].Red;
		unsigned char green = VoxelRGBColors[i].Green;
		unsigned char blue = VoxelRGBColors[i].Blue;
		VoxelColors[i] = Pack_RGB32(red, green, blue);
	}
}

// FUNCTION: GAMEMD 0x00753C60
unsigned char * VoxelDrawSystem::Get_Surface_Buffer(void)
{
	return(VoxelDrawBuffer);
}

// FUNCTION: GAMEMD 0x00753C70
Surface * VoxelDrawSystem::Get_Surface(void)
{
	return(&VoxelSurface);
}

// FUNCTION: GAMEMD 0x00753C80
void VoxelDrawSystem::Precalculate_Light(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & light_transform, Vector3 const & light)
{
	Matrix3D light_transform_inv = Matrix3D::Orthogonal_Inverse(light_transform);
	Vector3 light_tr = light_transform_inv.Rotate_Vector(light);
	int normal_type = voxlib->Get_Layer_Info(layer, info).NormalType;
	Precalculate_Normal_Lookup(light_tr, normal_type);
}

// FUNCTION: GAMEMD 0x00753D00
void VoxelDrawSystem::Precalculate_Light(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & light_transform, Matrix3D const & view_transform, Vector3 const & light, float specular_strength)
{
	Matrix3D light_transform_inv = Matrix3D::Orthogonal_Inverse(light_transform);
	Matrix3D view_transform_inv = Matrix3D::Orthogonal_Inverse(view_transform);
	Vector3 light_tr = light_transform_inv.Rotate_Vector(light);
	Vector3 viewer_tr = view_transform_inv.Rotate_Vector(Vector3(0, 0, 1));
	int normal_type = voxlib->Get_Layer_Info(layer, info).NormalType;
	Precalculate_Normal_Lookup(light_tr, viewer_tr, specular_strength, normal_type);
}

// FUNCTION: GAMEMD 0x00753E00
void VoxelDrawSystem::Reset(void)
{
	static bool previous_depth = true;
	VoxelRenderDataCount = VoxelShadowRenderDataCount = 0;
	Clear_Buffer(LastRenderRect.X, LastRenderRect.Y, LastRenderRect.Width, LastRenderRect.Height);
	if (previous_depth) Clear_Z_Buffer(LastRenderRect.X, LastRenderRect.Y, LastRenderRect.Width, LastRenderRect.Height);
	previous_depth = EnableZBuffer != FALSE;

	MinVoxelBounds = Vector3(10000, 10000, 10000);
	MaxVoxelBounds = Vector3(-10000, -10000, -10000);
}

// Differences between projected corners are multiplied by 256 before
// conversion to an integer. Reject non-finite transforms and overflow.
static bool Valid_Projection(const Vector3 &point)
{
	constexpr float limit = INT_MAX / 1024;
	return point.X >= -limit && point.X <= limit && point.Y >= -limit &&
		point.Y <= limit && point.Z >= -limit && point.Z <= limit;
}

// FUNCTION: GAMEMD 0x00753F90
void VoxelDrawSystem::Prep_For_Shadow(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & camera, Matrix3D const & motion, Vector3 const & light, Surface * surface, int shadow_x, int shadow_y)
{
	if (!voxlib || VoxelShadowRenderDataCount >= MaxVoxelSections) return;
	VoxelLibrary::LayerInfoStruct const & layer_info = voxlib->Get_Layer_Info(layer, info);
	if (!layer_info.XSize || !layer_info.YSize || !layer_info.ZSize) return;
	VoxelShadowRenderStruct & data = VoxelShadowRenderData[VoxelShadowRenderDataCount];

	data.VoxLib = voxlib;
	data.Layer = layer;
	data.Info = info;
	data.ShadowSurface = surface;
	data.ShadowX = shadow_x;
	data.ShadowY = shadow_y;

	for (int i = 0; i < 4; i++) {
		data.ShadowCorner[i] = motion * layer_info.BoxCorner[i];
		data.ShadowCorner[i].Z = 0;
		data.ShadowCorner[i] = camera * data.ShadowCorner[i];
		data.ShadowCorner[i] = data.ShadowCorner[i] + light;
		data.ShadowCorner[i].Y = -data.ShadowCorner[i].Y;
		if (!Valid_Projection(data.ShadowCorner[i])) return;
	}

	for (int i = 0; i < 4; i++) {
		if (data.ShadowCorner[i].X < MinVoxelBounds.X) {
			MinVoxelBounds.X = data.ShadowCorner[i].X;
		}
		if (data.ShadowCorner[i].Y < MinVoxelBounds.Y) {
			MinVoxelBounds.Y = data.ShadowCorner[i].Y;
		}
		if (data.ShadowCorner[i].X > MaxVoxelBounds.X) {
			MaxVoxelBounds.X = data.ShadowCorner[i].X;
		}
		if (data.ShadowCorner[i].Y > MaxVoxelBounds.Y) {
			MaxVoxelBounds.Y = data.ShadowCorner[i].Y;
		}
	}

	VoxelShadowRenderDataCount++;
}

// FUNCTION: GAMEMD 0x007540F0
void VoxelDrawSystem::Prep_For_Object(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & transform)
{
	if (!voxlib || VoxelRenderDataCount >= MaxVoxelSections) return;
	VoxelLibrary::LayerInfoStruct const & layer_info = voxlib->Get_Layer_Info(layer, info);
	if (!layer_info.XSize || !layer_info.YSize || !layer_info.ZSize) return;
	VoxelRenderStruct & data = VoxelRenderData[VoxelRenderDataCount];

	data.MinBounds = Vector3(10000, 10000, 10000);
	data.MaxBounds = Vector3(-10000, -10000, -10000);
	data.Info = info;
	data.Layer = layer;
	data.VoxLib = voxlib;
	data.AnchorCornerIndex = 0;

	for (int i = 0; i < FACING_COUNT; i++) {
		data.BoxCorner[i] = transform * layer_info.BoxCorner[i];
		data.BoxCorner[i].Y = -data.BoxCorner[i].Y;
		if (!Valid_Projection(data.BoxCorner[i])) return;
		if (data.BoxCorner[i].X < data.MinBounds.X) {
			data.MinBounds.X = data.BoxCorner[i].X;
		}
		if (data.BoxCorner[i].X > data.MaxBounds.X) {
			data.MaxBounds.X = data.BoxCorner[i].X;
		}
		if (data.BoxCorner[i].Y < data.MinBounds.Y) {
			data.MinBounds.Y = data.BoxCorner[i].Y;
		}
		if (data.BoxCorner[i].Y > data.MaxBounds.Y) {
			data.MaxBounds.Y = data.BoxCorner[i].Y;
		}
		if (data.BoxCorner[i].Z < data.MinBounds.Z) {
			data.MinBounds.Z = data.BoxCorner[i].Z;
			data.AnchorCornerIndex = i;
		}
		if (data.BoxCorner[i].Z > data.MaxBounds.Z) {
			data.MaxBounds.Z = data.BoxCorner[i].Z;
		}
	}

	if (data.MinBounds.X < MinVoxelBounds.X) {
		MinVoxelBounds.X = data.MinBounds.X;
	}
	if (data.MinBounds.Y < MinVoxelBounds.Y) {
		MinVoxelBounds.Y = data.MinBounds.Y;
	}
	if (data.MinBounds.Z < MinVoxelBounds.Z) {
		MinVoxelBounds.Z = data.MinBounds.Z;
	}
	if (data.MaxBounds.X > MaxVoxelBounds.X) {
		MaxVoxelBounds.X = data.MaxBounds.X;
	}
	if (data.MaxBounds.Y > MaxVoxelBounds.Y) {
		MaxVoxelBounds.Y = data.MaxBounds.Y;
	}
	if (data.MaxBounds.Z > MaxVoxelBounds.Z) {
		MaxVoxelBounds.Z = data.MaxBounds.Z;
	}

	VoxelRenderDataCount++;
}

static inline void _Render(VoxelRenderStruct ** render_data, Rect & rect, int & x, int & y)
{
	if (!VoxelRenderDataCount && !VoxelShadowRenderDataCount) {
		x = y = 0;
		rect.Set(0, 0, 1, 1);
		LastRenderRect = rect;
		VoxelDrawBuffer[0] = 0;
		return;
	}
	Vector3 center;
	center.X = (MaxVoxelBounds.X + MinVoxelBounds.X) * 0.5f;
	center.Y = (MaxVoxelBounds.Y + MinVoxelBounds.Y) * 0.5f;
	center.Z = (MaxVoxelBounds.Z + MinVoxelBounds.Z) * 0.5f;

	int index;
	for (index = 0; index < VoxelShadowRenderDataCount; index++) {
		VoxelShadowRenderData[index].VoxLib->Render_Shadow(VoxelShadowRenderData[index], center);
	}

	for (index = 0; index < VoxelRenderDataCount; index++) {
		render_data[index] = &VoxelRenderData[index];
	}

	for (int i = 0; i < VoxelRenderDataCount - 1; i++) {
		for (int index2 = i + 1; index2 < VoxelRenderDataCount; index2++) {
			VoxelRenderStruct * first = render_data[i];
			VoxelRenderStruct * second = render_data[index2];

			if (first->MaxBounds.Z > second->MaxBounds.Z) {
				render_data[i] = second;
				render_data[index2] = first;
			}
		}
	}

	if (VoxelDrawSystem::EnableZBuffer) {
		for (index = VoxelRenderDataCount - 1; index >= 0; index--) {
			render_data[index]->VoxLib->Render_Object(*render_data[index], center);
		}
	} else {
		for (index = 0; index < VoxelRenderDataCount; index++) {
			render_data[index]->VoxLib->Render_Object(*render_data[index], center);
		}
	}

	const float span_x = MaxVoxelBounds.X - MinVoxelBounds.X;
	const float span_y = MaxVoxelBounds.Y - MinVoxelBounds.Y;
	const int width = span_x >= 0 && span_x < VOXEL_BITMAP_WIDTH - 8 ? int(span_x) + 8 : VOXEL_BITMAP_WIDTH;
	const int height = span_y >= 0 && span_y < VOXEL_BITMAP_HEIGHT - 8 ? int(span_y) + 8 : VOXEL_BITMAP_HEIGHT;
	rect.Set(VOXEL_BITMAP_WIDTH / 2 - width / 2, VOXEL_BITMAP_HEIGHT / 2 - height / 2, width, height);
	LastRenderRect = rect;

	x = (int)center.X - rect.Width / 2;
	y = (int)center.Y - rect.Height / 2;
}

// FUNCTION: GAMEMD 0x007542F0
void VoxelDrawSystem::Render(Rect & rect, int & x, int & y)
{
	static VoxelRenderStruct * render_data[MaxVoxelSections];
	_Render(render_data, rect, x, y);
}

// FUNCTION: GAMEMD 0x00754510
SurfaceRegion VoxelDrawSystem::Render(void)
{
	static VoxelRenderStruct * render_data[MaxVoxelSections];
	Rect rect;
	int x;
	int y;
	_Render(render_data, rect, x, y);
	SurfaceRegion region;
	region.Point = Point2D(x, y);
	region.Bounds = rect;
	return(region);
}

// FUNCTION: GAMEMD 0x00754720
void VoxelDrawSystem::Clear_Buffer(void)
{
	memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
}

static void Clear_Voxel_Rect(unsigned char *buffer, int x, int y, int width, int height)
{
	if (width <= 0 || height <= 0) return;
	if (x < 0 || y < 0 || x > VOXEL_BITMAP_WIDTH - width || y > VOXEL_BITMAP_HEIGHT - height) {
		memset(buffer, 0, sizeof(VoxelDrawBuffer));
		return;
	}
	for (int row = y; row < y + height; ++row) {
		memset(buffer + VOXEL_BITMAP_WIDTH * row + x, 0, width);
	}
}

// FUNCTION: GAMEMD 0x00754740
void VoxelDrawSystem::Clear_Buffer(int x, int y, int width, int height)
{
	Clear_Voxel_Rect(VoxelDrawBuffer, x, y, width, height);
}

// FUNCTION: GAMEMD 0x007547C0
void VoxelDrawSystem::Clear_Buffer(SurfaceRegion & region)
{
	const Rect &rect = region.Bounds;
	Clear_Buffer(rect.X, rect.Y, rect.Width, rect.Height);
}

// FUNCTION: GAMEMD 0x00754840
void VoxelDrawSystem::Clear_Z_Buffer(void)
{
	memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));
}

// FUNCTION: GAMEMD 0x00754860
void VoxelDrawSystem::Clear_Z_Buffer(int x, int y, int width, int height)
{
	Clear_Voxel_Rect(VoxelDrawZBuffer, x, y, width, height);
}

// FUNCTION: GAMEMD 0x007548B0
void VoxelDrawSystem::Clear_Z_Buffer(SurfaceRegion & region)
{
	const Rect &rect = region.Bounds;
	Clear_Z_Buffer(rect.X, rect.Y, rect.Width, rect.Height);
}

// FUNCTION: GAMEMD 0x00754900
// Vector3::Vector3
