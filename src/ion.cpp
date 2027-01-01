// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "saverefs.h"
#include "ftimer.h"
#include "fastmath.h"
#include "wwmath.h"
#include "geometry.h"
#include "ion.h"
#include "_convert.h"
#include "_map.h"
#include "_mixfile.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "aircraft.h"
#include "anim.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "convert.h"
#include "data.h"
#include "draw.h"
#include "foot.h"
#include "globals.h"
#include "gscreen.h"
#include "house.h"
#include "msglist.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "stringtable.h"
#include "voc.h"
#include "vox.h"
#include "swizzle.h"
#include "vector.h"
#include "hashtable.h"
#include "scheme.h"
#include "capmgr.h"
#include "lightcon.h"
#include "light.h"
#include <objidl.h>
#include "msanim.h"
#include "cast.h"
#include "lightstorm.h"
#include "chronoscreen.h"

enum TimeWarpPhaseType {
	TIME_WARP_NONE,
	TIME_WARP_OUT,
	TIME_WARP_WHITE,
	TIME_WARP_IN
};

// SYNTHETIC: GAMEMD 0x00539350 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00539380 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x005393A0 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x005393C0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x005393E0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x00539400 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00539420 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00539460 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00539490 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x005394C0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x005394F0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x00539500 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00539520 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00539540 SYMBOL
// _$E47
void __fastcall RecalcLighting(int r, int g, int b, bool tint);
void __fastcall UpdateLighting(void);

#include "revent.h"
DynamicVectorClass<ColorScheme *> * __fastcall GetPaletteSchemesFromIterator(HashIterator * it);
int __fastcall SchemeLibrary_Count(void);
namespace Unsorted { extern Cell CellSpreadTable[]; }

#include "ionblast.h"

Cell LightningStorm::Coords = CELL_NONE;
Cell PsyDom::Coords = CELL_NONE;
DynamicVectorClass<AnimClass const *> LightningStorm::CloudsManifesting;

DynamicVectorClass<AnimClass const *> LightningStorm::CloudsPresent;
DynamicVectorClass<AnimClass const *> LightningStorm::BoltsPresent;

// SYNTHETIC: GAMEMD 0x00539560 SYMBOL
// _$E150
// SYNTHETIC: GAMEMD 0x00539570 SYMBOL
// _$E153
// SYNTHETIC: GAMEMD 0x00539580 SYMBOL
// _$E159
// SYNTHETIC: GAMEMD 0x005395C0 SYMBOL
// _$E156
// SYNTHETIC: GAMEMD 0x00539620 SYMBOL
// _$E165
// SYNTHETIC: GAMEMD 0x00539660 SYMBOL
// _$E162
// SYNTHETIC: GAMEMD 0x005396C0 SYMBOL
// _$E170
// SYNTHETIC: GAMEMD 0x00539700 SYMBOL
// _$E168
#include "building.h"
#include "dsurface.h"
#include "audattr.h"

int TimeWarpTicksLeft;
bool SuppressVisibleSurfaceUpdate = false;
DSurface * TimeWarpSnapshot = NULL;
float TimeWarpTwist = 0.0f;
float TimeWarpTwistSpeed = 0.0f;
int TimeWarpDuration = 0;
DSurface * TimeWarpSavedSurface = NULL;
int TimeWarpPhase = TIME_WARP_NONE;

// FUNCTION: GAMEMD 0x00539760
void IonStormClass::Init(void)
{
	PsyDom::Coords = CELL_NONE;
	LightningStorm::Coords = CELL_NONE;
	LightningStorm::Active = false;
	NukeFlash::Status = NUKEFLASH_INACTIVE;
	LightningStorm::StartTime = -1;
	LightningStorm::Duration = -1;
	NukeFlash::StartTime = -1;
	NukeFlash::Duration = -1;
	PsyDom::Status = PSYDOM_INACTIVE;
	PsyDom::Anim = NULL;
	PsyDom::Owner = NULL;
	LightningStorm::Deferment = 0;
	LightningStorm::Owner = NULL;
	LightningStorm::CloudsManifesting.Clear();
	LightningStorm::CloudsPresent.Clear();
	LightningStorm::BoltsPresent.Clear();
	Scen->DesiredAmbientLight = Scen->AmbientLight;
	if (TimeWarpSnapshot != NULL) {
		delete TimeWarpSnapshot;
	}
	TimeWarpTicksLeft = 0;
	TimeWarpSnapshot = NULL;
	TimeWarpPhase = TIME_WARP_NONE;
	RecalcLighting(-1, -1, -1, false);
}

// FUNCTION: GAMEMD 0x00539890
HRESULT IonStormClass::Save(IStream * stream)
{
	int count;
	AnimClass const * item;
	HRESULT hr = save::Write(stream, LightningStorm::Active);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, LightningStorm::StartTime);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, LightningStorm::Duration);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, LightningStorm::Deferment);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, LightningStorm::TimeToEnd);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, NukeFlash::StartTime);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, NukeFlash::Duration);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, NukeFlash::Status);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, PsyDom::Status);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, PsyDom::Anim);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, LightningStorm::Coords);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, PsyDom::Coords);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, LightningStorm::Owner);
	if (FAILED(hr)) return(hr);

	hr = save::Write(stream, PsyDom::Owner);
	if (FAILED(hr)) return(hr);

	count = LightningStorm::CloudsManifesting.Count();
	hr = save::WriteCount(stream, count);
	if (FAILED(hr)) return(hr);
	for (int i1 = 0; i1 < count; i1++) {
		item = LightningStorm::CloudsManifesting[i1];
		hr = save::Write(stream, item);
		if (FAILED(hr)) return(hr);
	}

	count = LightningStorm::CloudsPresent.Count();
	hr = save::WriteCount(stream, count);
	if (FAILED(hr)) return(hr);
	for (int i2 = 0; i2 < count; i2++) {
		item = LightningStorm::CloudsPresent[i2];
		hr = save::Write(stream, item);
		if (FAILED(hr)) return(hr);
	}

	count = LightningStorm::BoltsPresent.Count();
	hr = save::WriteCount(stream, count);
	if (FAILED(hr)) return(hr);
	for (int i3 = 0; i3 < count; i3++) {
		item = LightningStorm::BoltsPresent[i3];
		hr = save::Write(stream, item);
		if (FAILED(hr)) return(hr);
	}
	return(hr);
}

// FUNCTION: GAMEMD 0x00539AE0
HRESULT IonStormClass::Load(IStream * stream)
{
	HRESULT hr = save::Read(stream, LightningStorm::Active);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, LightningStorm::StartTime);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, LightningStorm::Duration);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, LightningStorm::Deferment);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, LightningStorm::TimeToEnd);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, NukeFlash::StartTime);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, NukeFlash::Duration);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, NukeFlash::Status);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, PsyDom::Status);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, PsyDom::Anim);
	if (FAILED(hr)) return(hr);

	Swizzle_Pointer(&PsyDom::Anim);

	hr = save::Read(stream, LightningStorm::Coords);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, PsyDom::Coords);
	if (FAILED(hr)) return(hr);

	hr = save::Read(stream, LightningStorm::Owner);
	if (FAILED(hr)) return(hr);

	Swizzle_Pointer(&LightningStorm::Owner);

	hr = save::Read(stream, PsyDom::Owner);
	if (FAILED(hr)) return(hr);

	Swizzle_Pointer(&PsyDom::Owner);

	if (FAILED(save::ReadReferences(stream, LightningStorm::CloudsManifesting)) ||
		FAILED(save::ReadReferences(stream, LightningStorm::CloudsPresent)) ||
		FAILED(save::ReadReferences(stream, LightningStorm::BoltsPresent))) return save::Error(stream);

	TimeWarpSnapshot = NULL;
	return(hr);
}

// FUNCTION: GAMEMD 0x00539EA0
void IonStormClass::Set_Ion_Storm_Active(bool active)
{
	LightningStorm::Active = active;
}

// FUNCTION: GAMEMD 0x00539EB0
void IonStormClass::Ion_Storm_Begin(int duration, int deferment, Cell cell, HouseClass * owner)
{
	if (cell == CELL_NONE) {
		while (!Map.In_Radar(cell)) {
			short y = Random_Pick(0, Map.MapRect.Height);
			short x = Random_Pick(0, Map.MapRect.Width);
			cell = Cell(x, y);
		}
	}
	LightningStorm::Coords = cell;
	LightningStorm::Owner = owner;
	if (LightningStorm::Active) {
		return;
	}
	if (deferment != 0) {
		if (LightningStorm::Deferment == 0 || LightningStorm::Deferment >= deferment) {
			LightningStorm::Deferment = deferment;
		}
		LightningStorm::Duration = duration;
		return;
	}
	RadarEventClass::Create(RADAREVENT_SUPERWEAPON_ACTIVATED, cell);
	LightningStorm::Duration = duration;
	LightningStorm::StartTime = ::Frame;
	LightningStorm::Active = true;
	for (int i = 0; i < Houses.Count(); i++) {
		if (LightningStorm::Owner == NULL || !LightningStorm::Owner->Is_Ally(Houses[i])) {
			if (!Houses[i]->IsDefeated && !Session.MultiplayerObserver) {
				Houses[i]->Create_Radar_Outage(duration);
			}
		}
	}
	if (PlayerPtr) {
		PlayerPtr->RecalcRadar = true;
	}
	UpdateLighting();
	if (Rule->LightningPrintText) {
		int scheme = 3;
		if (PlayerPtr) {
			scheme = PlayerPtr->Scheme;
		}
		VocClass::PlayGlobal(Rule->StormSound, 1.0f, AUDIO_PAN_CENTER);
		Session.Messages.Add_Message(NULL, 0, StringTable::LoadString("TXT_LIGHTNING_STORM", NULL, "D:\\ra2mdpost\\Ion.cpp", 0x213), scheme, TextPrintType(TPF_USE_GRAD_PAL|TPF_6PT_GRAD|TPF_FULLSHADOW), 150, false);
	}
	Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
}

// FUNCTION: GAMEMD 0x0053A090
void IonStormClass::Ion_Storm_End(void)
{
	if (LightningStorm::Active) {
		LightningStorm::TimeToEnd = true;
	}
}

// FUNCTION: GAMEMD 0x0053A0B0
void LightningStorm::Stop(void)
{
	if (LightningStorm::Active) {
		LightningStorm::Active = false;
		LightningStorm::Owner = NULL;
		LightningStorm::Coords = CELL_NONE;
		UpdateLighting();
	}
}

// FUNCTION: GAMEMD 0x0053A0E0
bool LightningStorm::HasDeferment(void)
{
	return LightningStorm::Active || LightningStorm::Deferment > 0;
}

// FUNCTION: GAMEMD 0x0053A100
bool IonStormClass::Is_Ion_Storm_Active(void)
{
	return LightningStorm::Active;
}

#include "tactical.h"
// FUNCTION: GAMEMD 0x0053A110
bool NukeFlash::IsFadingIn(void)
{
	return NukeFlash::Status == NUKEFLASH_FADE_IN;
}

// FUNCTION: GAMEMD 0x0053A120
bool NukeFlash::IsFadingOut(void)
{
	return NukeFlash::Status == NUKEFLASH_FADE_OUT;
}

// FUNCTION: GAMEMD 0x0053A130
bool HouseClass::IonSensitivesShouldBeOffline(void) const
{
	return false;
}

// FUNCTION: GAMEMD 0x0053A140
void IonStormClass::Lightning_Bolt(Cell cell)
{
	CellClass * cellptr = &Map[cell];
	const auto *bolt = Rule->WeatherConBolts.Count() ? Rule->WeatherConBolts[0] : nullptr;
	const auto *image = bolt ? (SHPStruct const *)bolt->Get_Image_Data() : nullptr;
	int half = image ? image->Height / 2 : 0;
	int zz = Tactical::Pixel_To_Z_Lepton(half);
	int bheight = (cellptr->IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
	Coord coord(cell, zz + bheight + cellptr->Height * LEVEL_LEPTON_H);
	if (coord != COORD_NONE) {
		auto *type = Rule->WeatherConClouds.Count() ? Rule->WeatherConClouds.Pick(Scen->RandomNumber) : nullptr;
		// The cloud normally schedules damage on its middle frame. A
		// missing visual must not suppress the strike or divide by zero.
		if (!type || !type->Get_Image_Data()) {
			LightningStorm::Lightning_Strike(coord);
			return;
		}
		AnimClass * anim = new AnimClass(type, coord, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), 0, false);
		LightningStorm::CloudsManifesting.Add(anim);
		LightningStorm::CloudsPresent.Add(anim);
	}
}

// FUNCTION: GAMEMD 0x0053A300
void LightningStorm::Lightning_Strike(Coord coord)
{
	CellClass &cellptr = Map[coord];
	Coord center = Coord(cellptr.Cell_Coord());
	auto *type = Rule->WeatherConBolts.Count() ? Rule->WeatherConBolts.Pick(Scen->RandomNumber) : nullptr;
	if (type && type->Get_Image_Data()) {
		AnimClass *bolt = new AnimClass(type, center, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), 0, false);
		LightningStorm::BoltsPresent.Add(bolt);
	}

	Cell cell = cellptr.CellID;
	int level = cellptr.Height;
	Coord where(cell, (cellptr.IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0) + level * LEVEL_LEPTON_H);
	if (where == COORD_NONE) {
		return;
	}
	if (Rule->LightningSounds.Count() > 0) {
		int sound = Scen->RandomNumber();
		VocClass::PlayAt(Rule->LightningSounds[(unsigned)sound % Rule->LightningSounds.Count()], where, NULL);
	}
	LandType land = cellptr.Land_Type();
	int damage = Rule->LightningDamage;
	AnimTypeClass const *anim = Combat_Anim(damage, Rule->LightningWarhead, land, where);
	if (anim) new AnimClass(anim, where, 0, 1, ShapeFlags_Type(SHAPE_ZGRAD|SHAPE_WIN_REL|SHAPE_CENTER), Get_Explosion_Z(where), false);

	bool changed = false;
	BuildingClass *building = cellptr.Cell_Building();
	TechnoClass *object = cellptr.Cell_Techno(Point2D(0, 0), false, NULL);
	bool sheltered = object != NULL && object->Fetch_RTTI() == RTTI_INFANTRY;
	if (building == NULL && object == NULL) {
		switch (cellptr.Land_Type()) {
		case LAND_ROAD:
		case LAND_ROCK:
		case LAND_WALL:
		case LAND_WEEDS:
			changed = true;
			break;
		}
	}
	Combat_Lighting(where, damage, Rule->LightningWarhead, false, 0);
	Explosion_Damage(where, damage, NULL, Rule->LightningWarhead, true, LightningStorm::Owner);
	if (building != cellptr.Cell_Building() || object != cellptr.Cell_Techno(Point2D(0, 0), false, NULL) ||
	    cellptr.Height != level) {
		changed = true;
	}
	if (!sheltered && changed && Rule->MetallicDebris.Count()) {
		int count = Random_Pick(2, 4);
		for (int index = 0; index < count; index++) {
			new AnimClass(Rule->MetallicDebris[Random_Pick(0, Rule->MetallicDebris.Count() - 1)], where, 0, 1,
			              ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), 0, false);
		}
	}
}

// FUNCTION: GAMEMD 0x0053A6C0
void IonStormClass::AI(void)
{
	int i;
	if (NukeFlash::Status == NUKEFLASH_FADE_IN) {
		if (NukeFlash::Duration != -1 && NukeFlash::StartTime + NukeFlash::Duration < ::Frame) {
			NukeFlash::FadeOut();
		}
	} else if (NukeFlash::Status == NUKEFLASH_FADE_OUT) {
		if (NukeFlash::Duration != -1 && NukeFlash::StartTime + NukeFlash::Duration < ::Frame) {
			NukeFlash::Status = NUKEFLASH_INACTIVE;
		}
	}

	PsyDom::Update();
	ChronoScreenEffect::Update();

	if (LightningStorm::BoltsPresent.Count() > 0) {
		for (i = LightningStorm::BoltsPresent.Count() - 1; i >= 0; i--) {
			AnimClass const * anim = LightningStorm::BoltsPresent[i];
			const auto *image = anim ? (SHPStruct const *)anim->Class_Of()->Get_Image_Data() : nullptr;
			if (!image || anim->Fetch_Stage() >= image->Count / 2) {
				LightningStorm::BoltsPresent.Delete_Index(i);
			}
		}
	}

	for (i = LightningStorm::CloudsManifesting.Count() - 1; i >= 0; i--) {
		AnimClass const * anim = LightningStorm::CloudsManifesting[i];
		const auto *image = anim ? (SHPStruct const *)anim->Class_Of()->Get_Image_Data() : nullptr;
		if (!image || anim->Fetch_Stage() > image->Count / 2) {
			if (anim) LightningStorm::Lightning_Strike(anim->Center_Coord());
			LightningStorm::CloudsManifesting.Delete_Index(i);
		}
	}

	if (LightningStorm::CloudsPresent.Count() > 0) {
		for (i = LightningStorm::CloudsPresent.Count() - 1; i >= 0; i--) {
			AnimClass const * anim = LightningStorm::CloudsPresent[i];
			const auto *image = anim ? (SHPStruct const *)anim->Class_Of()->Get_Image_Data() : nullptr;
			if (!image || anim->Fetch_Stage() >= image->Count - 1) {
				LightningStorm::CloudsPresent.Delete_Index(i);
			}
		}
	} else if (LightningStorm::TimeToEnd) {
		LightningStorm::Stop();
		LightningStorm::TimeToEnd = false;
	}

	if (LightningStorm::Active && !LightningStorm::TimeToEnd) {
		if (LightningStorm::Duration != -1 && LightningStorm::StartTime + LightningStorm::Duration < ::Frame) {
			LightningStorm::TimeToEnd = true;
			return;
		}
		if (Rule->LightningHitDelay > 0 && ::Frame % Rule->LightningHitDelay == 0) {
			IonStormClass::Lightning_Bolt(LightningStorm::Coords);
		}
		if (Rule->LightningScatterDelay > 0 && ::Frame % Rule->LightningScatterDelay == 0) {
			int spread = Rule->LightningCellSpread >> 1;
			int lo = -spread;
			int tries;
			Cell target;
			bool blocked;
			for (tries = 3; tries > 0; tries--) {
				target = LightningStorm::Coords;
				target.X += Scen->RandomNumber(lo, spread);
				target.Y += Scen->RandomNumber(lo, spread);
				blocked = false;
				for (i = 0; i < LightningStorm::CloudsPresent.Count(); i++) {
					Cell cc = LightningStorm::CloudsPresent[i]->Center_Coord().As_Cell();
					int dx = target.X - cc.X;
					if (dx < 0) dx = -dx;
					int dy = target.Y - cc.Y;
					if (dy < 0) dy = -dy;
					if (dx + dy < Rule->LightningSeparation) {
						blocked = true;
						break;
					}
				}
				if (Map.In_Radar(target) && !blocked) {
					break;
				}
			}
			if (tries > 0) {
				IonStormClass::Lightning_Bolt(target);
			}
		}
	} else if (LightningStorm::Deferment > 0) {
		LightningStorm::Deferment--;
		if (LightningStorm::Deferment == 0) {
			IonStormClass::Ion_Storm_Begin(LightningStorm::Duration, 0, LightningStorm::Coords, LightningStorm::Owner);
		} else if (LightningStorm::Deferment % (TICKS_PER_SECOND * 15) == 0 && Rule->LightningPrintText) {
			int scheme = 3;
			if (PlayerPtr) {
				scheme = PlayerPtr->Scheme;
			}
			VoxClass::Play("EVA_LightningStormCreated", -1, -1);
			Session.Messages.Add_Message(NULL, 0, StringTable::LoadString("TXT_LIGHTNING_STORM_APPROACHING", NULL, "D:\\ra2mdpost\\Ion.cpp", 0x3ce), scheme, TextPrintType(TPF_6PT_GRAD|TPF_FULLSHADOW), 150, false);
		}
	}
}

// FUNCTION: GAMEMD 0x0053AB50
void IonStormClass::Apply_Secondary_Effect(void)
{
	UpdateLighting();
	PlayerPtr->RecalcRadar = true;
}

// FUNCTION: GAMEMD 0x0053AB70
void NukeFlash::FadeIn(void)
{
	NukeFlash::Status = NUKEFLASH_FADE_IN;
	NukeFlash::Duration = 30;
	NukeFlash::StartTime = Frame;
	Scen->AmbientChangeTimer = 1;
	Scen->DesiredAmbientLight = Scen->NukeAmbient;
	RecalcLighting(NORMAL_LIGHT * Scen->NukeLighting.RedTint / 100, NORMAL_LIGHT * Scen->NukeLighting.GreenTint / 100, NORMAL_LIGHT * Scen->NukeLighting.BlueTint / 100, true);
	Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
}

// FUNCTION: GAMEMD 0x0053AC50
void NukeFlash::FadeOut(void)
{
	NukeFlash::Status = NUKEFLASH_FADE_OUT;
	NukeFlash::Duration = 15;
	NukeFlash::StartTime = ::Frame;
	UpdateLighting();
	Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
}

// FUNCTION: GAMEMD 0x0053AC80
void __fastcall UpdateHashPalLighting(int r, int g, int b, bool tint)
{
	HashIterator it = {0, 0, false};
	DynamicVectorClass<ColorScheme *> * schemes;
	while ((schemes = GetPaletteSchemesFromIterator(&it)) != NULL) {
		int count = schemes->Count();
		for (int i = 0; i < count; i++) {
			ColorScheme *scheme = (*schemes)[i];
			if (scheme && scheme->IntensityLevels > 1 && scheme->Converter) {
				scheme->Converter->Apply_Tint(r, g, b, tint);
			}
		}
	}
}

// FUNCTION: GAMEMD 0x0053AD00
void __fastcall RecalcLighting(int r, int g, int b, bool tint)
{
	for (int i = 0; i < ColorSchemes.Count(); i++) {
		ColorScheme * scheme = ColorSchemes[i];
		if (scheme && scheme->IntensityLevels > 1 && scheme->Converter) {
			scheme->Converter->Apply_Tint(r, g, b, tint);
		}
	}
	UpdateHashPalLighting(r, g, b, tint);
	if (!tint && r >= 0) {
		LightSourceClass::Retint_Map(r, g, b);
	} else {
		for (int i = 0; i < TileDrawers.Count(); ++i) {
			if (TileDrawers[i]) TileDrawers[i]->Apply_Tint(r, g, b, tint);
		}
		Map.Update_Cell_Colors();
	}
	Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
}

// FUNCTION: GAMEMD 0x0053AE00
void LightningStorm::PrintMessage(void)
{
	wchar_t const * text = StringTable::LoadString("Msg:LightningStormActive", NULL, "D:\\ra2mdpost\\Ion.cpp", 0x463);
	int scheme = 3;
	if (PlayerPtr) {
		scheme = PlayerPtr->Scheme;
	}
	Session.Messages.Add_Message(NULL, 0, text, scheme, TextPrintType(TPF_USE_GRAD_PAL|TPF_6PT_GRAD|TPF_FULLSHADOW), 150, false);
}

// FUNCTION: GAMEMD 0x0053AE50
void PsyDom::Start(HouseClass * owner, Cell cell)
{
	if (Rule->DominatorFirstAnim == NULL || Rule->DominatorSecondAnim == NULL) {
		return;
	}
	PsyDom::Coords = cell;
	PsyDom::Owner = owner;
	AnimTypeClass const * type = Rule->DominatorFirstAnim;
	Coord coord = Map[PsyDom::Coords].Center_Coord();
	coord.Z += 750;
	PsyDom::Anim = new AnimClass(type, coord, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), 0, false);
	PsyDom::Status = PSYDOM_FIRST_ANIM;
	Scen->AmbientChangeTimer = 1;
	UpdateLighting();
}


// FUNCTION: GAMEMD 0x0053AF40
void PsyDom::Update(void)
{
	AnimClass * anim;
	AnimTypeClass * type;
	switch (PsyDom::Status) {
		case PSYDOM_INACTIVE:
			return;

		case PSYDOM_FIRST_ANIM:
			PsyDom::Status = PSYDOM_FIRE;
			break;

		case PSYDOM_FIRE:
			{
			anim = PsyDom::Anim;
			float ratio = (float)anim->Fetch_Stage() / ((SHPStruct const *)PsyDom::Anim->Type->Get_Image_Data())->Get_Count();
			if (ratio >= Rule->DominatorFireAtPercentage * 0.01) {
				PsyDom::Status = PSYDOM_SECOND_ANIM;
				PsyDom::Fire();
			}
			}
			break;

		case PSYDOM_SECOND_ANIM:
			anim = PsyDom::Anim;
			type = anim->Type;
			if (((SHPStruct const *)type->Get_Image_Data())->Count - anim->Fetch_Stage() <= 10) {
				PsyDom::Status = PSYDOM_RESET;
			}
			break;

		case PSYDOM_RESET:
			anim = PsyDom::Anim;
			type = anim->Type;
			if (((SHPStruct const *)type->Get_Image_Data())->Count - anim->Fetch_Stage() <= 1) {
				PsyDom::Status = PSYDOM_OVER;
				PsyDom::Coords = CELL_NONE;
				PsyDom::Anim = NULL;
				UpdateLighting();
			}
			break;

		case PSYDOM_OVER:
			if (Scen->DesiredAmbientLight == Scen->CurrentAmbientLight) {
				PsyDom::Status = PSYDOM_INACTIVE;
			}
			break;
	}
}


// FUNCTION: GAMEMD 0x0053B080
void PsyDom::Fire(void)
{
	IonBlastClass * blast = new IonBlastClass(Map[PsyDom::Coords].Center_Coord());
	blast->DisableIonBeam = TRUE;
	AnimTypeClass const * type = Rule->DominatorSecondAnim;
	Coord coord = Map[PsyDom::Coords].Center_Coord();
	PsyDom::Anim = new AnimClass(type, coord, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), 0, false);
	Explosion_Damage(coord, Rule->DominatorDamage, NULL, Rule->DominatorWarhead, true, LightningStorm::Owner);
	int count = MapClass::RadiusCount[Rule->DominatorCaptureRange < 10 ? Rule->DominatorCaptureRange : 10];
	DynamicVectorClass<TechnoClass *> victims;
	for (int n = 0; n < count; n++) {
		Cell const * ptr = &Unsorted::CellSpreadTable[n];
		Cell entry = *ptr;
		TechnoClass * techno = Map[entry + PsyDom::Coords].Cell_Techno(Point2D(0, 0), false, NULL);
		while (techno != NULL) {
			if (techno->Fetch_RTTI() != RTTI_BUILDING && !techno->Techno_Type_Class()->ImmuneToPsionics && !techno->IsIronCurtained() && !techno->Techno_Type_Class()->BalloonHover && !techno->In_Air()) {
				if (techno->MindControlledBy != NULL) {
					techno->MindControlledBy->CaptureManager->FreeUnit(techno);
				}
				techno->Captured(PsyDom::Owner, true);
				techno->MindControlledByAUnit = true;
				int ring = techno->Techno_Type_Class()->MindControlRingOffset;
				Coord center = techno->Center_Coord() + Coord(0, 0, ring);
				AnimClass * anim = new AnimClass(Rule->PermaControlledAnimationType, center, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), 0, false);
				techno->MindControlRingAnim = anim;
				if (anim != NULL) {
					anim->Attach_To(techno);
				}
				victims.Add(techno);
			}
			if (techno->Next == NULL) {
				break;
			}
			techno = As_Techno(techno->Next);
		}
	}
	if (!PsyDom::Owner->Is_Human_Player()) {
		for (int i = victims.Count() - 1; i >= 0; i--) {
			victims[i]->QueueMission(MISSION_HUNT, false);
		}
	}
}

// FUNCTION: GAMEMD 0x0053B3F0
void FUN_0053B3F0(void)
{
}

// FUNCTION: GAMEMD 0x0053B400
bool PsyDom::Active(void)
{
	return PsyDom::Status ? true : false;
}

// FUNCTION: GAMEMD 0x0053B410
void PsyDom::PrintMessage(void)
{
	wchar_t const * text = StringTable::LoadString("Msg:DominatorActive", NULL, "D:\\ra2mdpost\\Ion.cpp", 0x53b);
	int scheme = 3;
	if (PlayerPtr) {
		scheme = PlayerPtr->Scheme;
	}
	Session.Messages.Add_Message(NULL, 0, text, scheme, TextPrintType(TPF_USE_GRAD_PAL|TPF_6PT_GRAD|TPF_FULLSHADOW), 150, false);
}

extern bool TimeWarpWasInputLocked;
AudioController TimeWarpAudio;
void __fastcall Hold_Scenario(int seconds);
void Release_Scenario(void);
void __fastcall Set_Sounds_Enabled(bool enabled);
void __fastcall Remove_Speech_Hold(void);
void __fastcall Draw_Time_Warp(bool forward);
void Create_Time_Warp_Snapshot(void);
void Delete_Time_Warp_Snapshot(void);

void Audio_Stop_Events(void);
void __fastcall Speech_Stop(bool);
void Lock_Scenario_Input(void);
int Add_Speech_Hold(void);

// FUNCTION: GAMEMD 0x0053B460
void ChronoScreenEffect::Start(int duration)
{
	if (duration > 0) {
		Create_Time_Warp_Snapshot();
		TimeWarpTicksLeft = duration;
		TimeWarpDuration = duration;
		TimeWarpPhase = TIME_WARP_OUT;
		Audio_Stop_Events();
		Speech_Stop(true);
		TimeWarpAudio.Init();
		VocClass::PlayGlobal(Rule->LetsDoTheTimeWarpOutAgain, 1.0f, AUDIO_PAN_CENTER, &TimeWarpAudio);
		Set_Sounds_Enabled(false);
		TimeWarpWasInputLocked = Scen->IsInputLocked;
		Lock_Scenario_Input();
		Add_Speech_Hold();
	}
}

// FUNCTION: GAMEMD 0x0053B560
void ChronoScreenEffect::Update(void)
{
	switch (TimeWarpPhase) {
	case TIME_WARP_NONE:
		return;
	case TIME_WARP_OUT:
		Draw_Time_Warp(false);
		if (--TimeWarpTicksLeft == 0) {
			TimeWarpPhase = TIME_WARP_WHITE;
			TimeWarpTicksLeft = 45;
		}
		break;
	case TIME_WARP_WHITE:
		CompositeSurface->Fill_Rect(TacticalRect, TacticalRect, DSurface::Build_Hicolor_Pixel(255, 255, 255));
		TimeWarpTicksLeft--;
		if (TimeWarpTicksLeft == 1) {
			Hold_Scenario(0);
		}
		if (TimeWarpTicksLeft == 0) {
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			TimeWarpSnapshot->Fill(0);
			TimeWarpSavedSurface = CompositeSurface;
			CompositeSurface = TimeWarpSnapshot;
			TimeWarpPhase = TIME_WARP_NONE;
			SuppressVisibleSurfaceUpdate = true;
			Map.Render();
			SuppressVisibleSurfaceUpdate = false;
			CompositeSurface = TimeWarpSavedSurface;
			TimeWarpTicksLeft = TimeWarpDuration;
			TimeWarpPhase = TIME_WARP_IN;
			Set_Sounds_Enabled(true);
			TimeWarpAudio.EndLooping();
			VocClass::PlayGlobal(Rule->LetsDoTheTimeWarpInAgain, 1.0f, AUDIO_PAN_CENTER, &TimeWarpAudio);
			Set_Sounds_Enabled(false);
		}
		break;
	case TIME_WARP_IN:
		Draw_Time_Warp(true);
		if (--TimeWarpTicksLeft == 0) {
			Release_Scenario();
			TimeWarpAudio.EndLooping();
			TimeWarpAudio.SetEvent(NULL, NULL);
			TimeWarpAudio.ReleaseSound();
			Set_Sounds_Enabled(true);
			Remove_Speech_Hold();
			if (!TimeWarpWasInputLocked) {
				Unlock_Scenario_Input();
			}
			TimeWarpPhase = TIME_WARP_NONE;
			CompositeSurface->Blit_From(*TimeWarpSnapshot, false, true);
			Delete_Time_Warp_Snapshot();
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		}
		break;
	}
}

extern const int TabBarHeight;

// FUNCTION: GAMEMD 0x0053B780
void __fastcall Time_Warp_Fade_From_White(DSurface * surface)
{
	if (TimeWarpPhase != TIME_WARP_IN) {
		return;
	}
	if (!surface || TimeWarpDuration <= 0) return;
	const int width = surface->Get_Width();
	const int height = surface->Get_Height() - TabBarHeight;
	const int pitch = surface->Stride() / int(sizeof(Pixel32));
	auto row = static_cast<Pixel32 *>(surface->Lock());
	if (!row) return;
	const unsigned percent = std::clamp(TimeWarpTicksLeft, 0, TimeWarpDuration) * 100 / TimeWarpDuration;
	for (int y = 0; y < height; ++y, row += pitch) {
		for (int x = 0; x < width; ++x) row[x] = Blend_RGB32(0xFFFFFF, row[x], percent);
	}
	surface->Unlock();
}

// FUNCTION: GAMEMD 0x0053BAD0
bool ChronoScreenEffect::Active(void)
{
	return TimeWarpPhase != TIME_WARP_NONE;
}

// FUNCTION: GAMEMD 0x0053BAE0
bool ChronoScreenEffect::Is_Running(void)
{
	return TimeWarpPhase != TIME_WARP_NONE;
}



// FUNCTION: GAMEMD 0x0053BAF0
void Create_Time_Warp_Snapshot(void)
{
	if (TimeWarpSnapshot != NULL) {
		delete TimeWarpSnapshot;
		TimeWarpSnapshot = NULL;
	}
	TimeWarpSnapshot = new DSurface(CompositeSurface->Get_Width(), CompositeSurface->Get_Height(), true, false);
	TimeWarpSnapshot->Blit_From(*CompositeSurface, false, true);
	TimeWarpTwist = 0;
	TimeWarpTwistSpeed = 0;
}

// FUNCTION: GAMEMD 0x0053BB80
void Delete_Time_Warp_Snapshot(void)
{
	if (TimeWarpSnapshot != NULL) {
		delete TimeWarpSnapshot;
	}
	TimeWarpSnapshot = NULL;
}

// FUNCTION: GAMEMD 0x0053BBA0
void __fastcall Draw_Time_Warp(bool forward)
{
	if (!TimeWarpSnapshot || !CompositeSurface || TimeWarpDuration <= 0) return;
	const int width = min(TimeWarpSnapshot->Get_Width(), CompositeSurface->Get_Width());
	const int height = min(TimeWarpSnapshot->Get_Height(), CompositeSurface->Get_Height()) - TabBarHeight;
	if (width < 2 || height < 2) return;
	const int source_stride = TimeWarpSnapshot->Stride() / int(sizeof(Pixel32));
	const int dest_pad = CompositeSurface->Stride() / int(sizeof(Pixel32)) - width;
	auto dest = static_cast<Pixel32 *>(CompositeSurface->Lock());
	if (!dest) return;
	auto source = static_cast<Pixel32 const *>(TimeWarpSnapshot->Lock());
	if (!source) {
		CompositeSurface->Unlock();
		return;
	}

	TimeWarpTwistSpeed = 0.0f;
	TimeWarpTwist = 0.0f;
	const int step = std::clamp(forward ? TimeWarpTicksLeft : TimeWarpDuration - TimeWarpTicksLeft, 0, TimeWarpDuration);
	for (int i = 0; i < step; ++i) {
		TimeWarpTwistSpeed += 0.002f;
		TimeWarpTwist += TimeWarpTwistSpeed;
	}
	const unsigned percent = step * 100 / TimeWarpDuration;
	float center_x = float(width / 2);
	float center_y = float(height / 2);
	float radius_squared = center_x * center_x + center_y * center_y;
	float y = -center_y;

	for (int row = height; row > 0; row--) {
		float x = -center_x;
		for (int col = width; col > 0; col--) {
			float falloff = (1.0f - (x * x + y * y) / radius_squared) * 5.0f;
			float angle = TimeWarpTwist * falloff * falloff;
			float cosine = fastmath::cosf(angle);
			float sine = fastmath::sinf(angle);
			int source_x = WWMath::Float_To_Long(cosine * x + sine * y + center_x);
			int source_y = WWMath::Float_To_Long(cosine * y - sine * x + center_y);

			if (source_x < 0) {
				source_x = 0;
			} else if (source_x >= width) {
				source_x = width - 1;
			}
			if (source_y < 0) {
				source_y = 0;
			} else if (source_y >= height) {
				source_y = height - 1;
			}

			*dest++ = Blend_RGB32(0xFFFFFF, source[source_y * source_stride + source_x], percent);
			x += 1.0f;
		}
		dest += dest_pad;
		y += 1.0f;
	}
	TimeWarpSnapshot->Unlock();
	CompositeSurface->Unlock();
}

// FUNCTION: GAMEMD 0x0053C280
void __fastcall UpdateLighting(void)
{
	if (NukeFlash::Status != NUKEFLASH_FADE_IN && TimeWarpPhase == TIME_WARP_NONE) {
		if (LightningStorm::Active) {
			Scen->DesiredAmbientLight = Scen->IonAmbientLight;
			RecalcLighting(NORMAL_LIGHT * Scen->IonLighting.RedTint / 100, NORMAL_LIGHT * Scen->IonLighting.GreenTint / 100, NORMAL_LIGHT * Scen->IonLighting.BlueTint / 100, true);
		} else if (PsyDom::Status != PSYDOM_INACTIVE && PsyDom::Status != PSYDOM_OVER) {
			Scen->DesiredAmbientLight = Scen->DominatorAmbient;
			RecalcLighting(NORMAL_LIGHT * Scen->DominatorLighting.RedTint / 100, NORMAL_LIGHT * Scen->DominatorLighting.GreenTint / 100, NORMAL_LIGHT * Scen->DominatorLighting.BlueTint / 100, true);
		} else {
			Scen->DesiredAmbientLight = Scen->AmbientLight;
			RecalcLighting(-1, -1, -1, false);
		}
	} else {
		Scen->DesiredAmbientLight = Scen->NukeAmbient;
		RecalcLighting(NORMAL_LIGHT * Scen->NukeLighting.RedTint / 100, NORMAL_LIGHT * Scen->NukeLighting.GreenTint / 100, NORMAL_LIGHT * Scen->NukeLighting.BlueTint / 100, true);
	}
}

// FUNCTION: GAMEMD 0x0053C450
bool TechnoClass::CanBePermaMindControlled(void) const
{
	if (this == NULL) {
		return false;
	}
	if (Fetch_RTTI() == RTTI_BUILDING) {
		return false;
	}
	if (Techno_Type_Class()->ImmuneToPsionics) {
		return false;
	}
	if (IsIronCurtained()) {
		return false;
	}
	if (Techno_Type_Class()->BalloonHover) {
		return false;
	}
	if (In_Air() != false) return false;
	return true;
}

// TEMPLATE: GAMEMD 0x0053C4C0
// ?Clear@?$DynamicVectorClass@PBVAnimClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x0053C4F0
// ?ID@?$DynamicVectorClass@PBVAnimClass@@@@UAEHPBQBVAnimClass@@@Z
// TEMPLATE: GAMEMD 0x0053C510
// ?GetItem@?$VectorClass@PBVAnimClass@@@@UBEPBVAnimClass@@H@Z
// TEMPLATE: GAMEMD 0x0053C520
// ??8?$VectorClass@PBVAnimClass@@@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x0053C560
// ?Resize@?$VectorClass@PBVAnimClass@@@@UAE_NHPBQBVAnimClass@@@Z
// TEMPLATE: GAMEMD 0x0053C610
// ?Clear@?$VectorClass@PBVAnimClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x0053C640
// ?ID@?$VectorClass@PBVAnimClass@@@@UAEHABQBVAnimClass@@@Z
// TEMPLATE: GAMEMD 0x0053C680
// ?ID@?$VectorClass@PBVAnimClass@@@@UAEHPBQBVAnimClass@@@Z
// TEMPLATE: GAMEMD 0x0053C6A0
// ?Resize@?$DynamicVectorClass@PBVAnimClass@@@@UAE_NHPBQBVAnimClass@@@Z
// TEMPLATE: GAMEMD 0x0053C750
// ?ID@?$DynamicVectorClass@PBVAnimClass@@@@UAEHABQBVAnimClass@@@Z
// SYNTHETIC: GAMEMD 0x0053C780
// ??_G?$VectorClass@PBVAnimClass@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x0053C7D0
// ??_G?$DynamicVectorClass@PBVAnimClass@@@@UAEPAXI@Z

#include <math.h>

int LightningStorm::StartTime = -1;
int LightningStorm::Duration = -1;
bool LightningStorm::Active = false;
int LightningStorm::Deferment = 0;

int NukeFlash::StartTime = -1;
int NukeFlash::Duration = -1;
int NukeFlash::Status = NUKEFLASH_INACTIVE;

int PsyDom::Status = PSYDOM_INACTIVE;
AnimClass * PsyDom::Anim = NULL;
HouseClass * PsyDom::Owner = NULL;
HouseClass * LightningStorm::Owner = NULL;
bool LightningStorm::TimeToEnd = false;
bool TimeWarpWasInputLocked = false;
