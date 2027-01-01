// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "game_edition.h"
#include "rect.h"
#include "anim.h"
#include "_bench.h"
#include "_convert.h"
#include "_map.h"
#include "_palette.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "animtype.h"
#include "bench.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "conquer.h"
#include "crc.h"
#include "draw.h"
#include "globals.h"
#include "goptions.h"
#include "bullet.h"
#include "house.h"
#include "incdec.h"
#include "inline.h"
#include "lightcon.h"
#include "notify.h"
#include "overlay.h"
#include "overtype.h"
#include "partsys.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "setpal.h"
#include "shapeset.h"
#include "msanim.h"
#include "smudtype.h"
#include "sun.h"
#include "swizzle.h"
#include "tactical.h"
#include "techno.h"
#include "techtype.h"
#include "tiberium.h"
#include "tracker.h"
#include "bench.hh"
#include "fastmath.h"
#include "coord.h"
#include <math.h>
#include "geometry.h"
#include "bound.h"
#include "zbuffer.h"
#include "dsurface.h"
#include "building.h"
#include "unit.h"

inline int AnimClass::Fetch_Object_Size(void) const
{
	return(sizeof(*this));
}

inline HRESULT STDMETHODCALLTYPE AnimClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_AnimClass;
	return(S_OK);
}

inline RTTIType AnimClass::Fetch_RTTI(void) const
{
	return(RTTI_ANIM);
}

inline AnimClass::AnimClass(NoInitClass const & x) : BASECLASS(x), StageClass(x), Bounce(x) {}

// SYNTHETIC: GAMEMD 0x00421C90 SYMBOL
// _$E2
extern DynamicVectorClass<AnimClass *> MoveFlashes;
void __fastcall Set_Palette(PaletteClass const & palette, int rate, void (* callback)(void));

class AudioEvent;
AudioEvent * __fastcall Voc_Update_At(Coord const & coord, AudioController * controller);
bool __fastcall Psychic_Detector_Covers_Cell(HouseClass * house, CellClass * cell);
#include "side.h"

namespace FPSCounter { extern unsigned CurrentFrameRate; }
namespace Detail { unsigned GetMinFrameRate(void); }


// SYNTHETIC: GAMEMD 0x00421CB0 SYMBOL
// _$E10
// SYNTHETIC: GAMEMD 0x00421CE0 SYMBOL
// _$E13
// SYNTHETIC: GAMEMD 0x00421D00 SYMBOL
// _$E16
// SYNTHETIC: GAMEMD 0x00421D20 SYMBOL
// _$E19
// SYNTHETIC: GAMEMD 0x00421D40 SYMBOL
// _$E22
// SYNTHETIC: GAMEMD 0x00421D60 SYMBOL
// _$E25
// SYNTHETIC: GAMEMD 0x00421D80 SYMBOL
// _$E28
// SYNTHETIC: GAMEMD 0x00421DC0 SYMBOL
// _$E31
// SYNTHETIC: GAMEMD 0x00421DF0 SYMBOL
// _$E34
// SYNTHETIC: GAMEMD 0x00421E20 SYMBOL
// _$E37
// SYNTHETIC: GAMEMD 0x00421E50 SYMBOL
// _$E40
// SYNTHETIC: GAMEMD 0x00421E60 SYMBOL
// _$E43
// SYNTHETIC: GAMEMD 0x00421E80 SYMBOL
// _$E46

static void Resolve_Animation_Frames(AnimTypeClass *type)
{
	if (type->End == -1) {
		const auto *image = static_cast<ShapeSet const *>(type->Get_Image_Data());
		// A missing theater image can still have a damage or Next callback.
		// Give it one tick so that the normal completion path runs.
		const int count = image ? image->Get_Count() : 0;
		type->End = MAX(1, type->Shadow ? count / 2 : count);
	}
	if (type->LoopEnd == -1) type->LoopEnd = type->End;
}

// FUNCTION: GAMEMD 0x00421EA0
AnimClass::AnimClass(AnimTypeClass const * type, Coord const & coord, int timedelay, int loop, ShapeFlags_Type flags, int zadjust, bool reverse) :
	BASECLASS(),
	StageClass(),
	Type((AnimTypeClass *)type),
	OwnerObject(NULL),
	OwnerHouse(HOUSE_NONE),
	AlternativeDrawer(NULL),
	LightConvertIndex(-1),
	TintColor(NORMAL_LIGHT),
	ZAdjust(0),
	YSortAdjust(0),
	FlamingGuyCoords(COORD_NONE),
	FlamingGuyRetries(0),
	IsBuildingAnim(false),
	UnderTemporal(false),
	Paused(false),
	Unpaused(false),
	PausedAnimFrame(0),
	Reverse(false),
	Bounce(),
	TranslucencyLevel(0),
	TimeToDie(false),
	AttachedBullet(NULL),
	Owner(NULL),
	Delay(timedelay),
	Accum(1.0),
	ShapeFlags(flags),
	IsBouncing(false),
	Loops(1),
	IsAttachedToCell(false),
	IsToDeleteOnOverpass(false),
	IsInert(false),
	IsFogged(false),
	IsFlamingGuyEnd(false),
	IsToDelete(false),
	IsBrandNew(true),
	Invisible(false),
	IsDisabled(false)
{
	PaletteName[0] = 0;
	Create_ID();
	StartSoundAudioController.Init();
	StopSoundAudioController.Init();
	Anims.Add(this);
	IsActive = true;

	if (Type == NULL) {
		Delete_Me();
		return;
	}

	YSortAdjust = Type->YSortAdjust;

	Resolve_Animation_Frames(Type);

	if (zadjust != 0) {
		ZAdjust = zadjust;
	} else {
		ZAdjust = Type->ZAdjust;
	}

	int delay = Type->Rate;
	if (Type->RandomRate.Min != 0 || Type->RandomRate.Max != 0) {
		if (Type->RandomRate.Min <= Type->RandomRate.Max) {
			delay = Random_Pick(Type->RandomRate.Min, Type->RandomRate.Max);
		}
	}
	if (Type->Normalized) {
		Set_Rate(Options.Normalize_Delay(delay));
	} else {
		Set_Rate(delay);
	}

	Set_Stage(0);

	if (Type->Layer == LAYER_AIR || Type->Layer == LAYER_TOP) {
		Height = Rule->FlightLevel;
	} else {
		HeightAGL = 0;
	}

	if (reverse) {
		Reverse = true;
	}
	if (Type->Reverse || Reverse) {
		Set_Stage(Type->LoopEnd - 1);
		Set_Step(-Fetch_Step());
	}

	if (!Type->Bouncer && !Type->IsMeteor) {
		BASECLASS::Unlimbo(coord, DIR_N);
	} else {
		IsBouncing = true;
		const int xyRange = MAX(1, int(Type->MaxXYVel * 2));
		if (Type->IsMeteor) {
			Vector3 velocity((abs(Scen->RandomNumber) % xyRange) - Type->MaxXYVel,
							(float)((abs(Scen->RandomNumber) % xyRange) - Type->MaxXYVel), Type->MinZVel);

			float negy = -velocity.Y;
			if (velocity.X < negy) {
				velocity.X = -velocity.X;
				velocity.Y = -velocity.Y;
			}

			int time = 70 - abs(Scen->RandomNumber() % 20);
			int x = coord.X - time * velocity.X;
			int y = coord.Y - time * velocity.Y;
			int z = coord.Z - time * velocity.Z;
			Coord ucoord(x, y, z);
			BASECLASS::Unlimbo(ucoord, DIR_N);

			Bounce.Init(Center_Coord(), Type->Elasticity, 1.4f, 0.0, velocity, 0.0);
		} else {
			BASECLASS::Unlimbo(coord, DIR_N);

			Coord center = Center_Coord() + Coord(0, 0, 10);
			int r1 = Scen->RandomNumber, r2 = Scen->RandomNumber, r3 = Scen->RandomNumber;
			const int zRange = MAX(1, int(Type->MaxZVel - Type->MinZVel + 1.0));
			float x = (abs(r3) % xyRange) - Type->MaxXYVel;
			float y = (abs(r2) % xyRange) - Type->MaxXYVel;
			float z = (abs(r1) % zRange) + Type->MinZVel;

			Vector3 velocity(x, y, z);
			Bounce.Init(center, Type->Elasticity, 1.4f, 0.0, velocity, 0.0);
		}
	}

	if (Type == Rule->FlareAnim) {
		Map.Sight_From((Coord *)&coord, Rule->DropZoneRadius / CELL_LEPTON_W, PlayerPtr, false, false, false, true, false);
		Map.Sight_From((Coord *)&coord, Rule->DropZoneRadius / CELL_LEPTON_W, PlayerPtr, false, false, false, true, true);
	}

	loop = MAX(loop, 1);
	Loops = loop * Type->LoopCount;
	Loops = MAX(Loops, 1);

	if (Delay == 0) {
		Start();
	}
}

// FUNCTION: GAMEMD 0x00422720
AnimClass::AnimClass(void) :
	BASECLASS(),
	StageClass(),
	Type(NULL),
	OwnerObject(NULL),
	OwnerHouse(HOUSE_NONE),
	AlternativeDrawer(NULL),
	LightConvertIndex(-1),
	TintColor(NORMAL_LIGHT),
	ZAdjust(0),
	YSortAdjust(0),
	IsBuildingAnim(false),
	UnderTemporal(false),
	Paused(false),
	Unpaused(false),
	PausedAnimFrame(0),
	Reverse(false),
	Bounce(),
	TimeToDie(false),
	Delay(0),
	Accum(0.0),
	IsBouncing(false),
	Loops(1),
	IsAttachedToCell(false),
	IsToDeleteOnOverpass(false),
	IsToDelete(false),
	IsBrandNew(true),
	Invisible(false),
	IsDisabled(false)
{
	Anims.Add(this);
	StartSoundAudioController.Init();
	StopSoundAudioController.Init();
	IsActive = true;
}

// FUNCTION: GAMEMD 0x004228E0
AnimClass::~AnimClass(void)
{
	Detach_This_From_All(this, true);
	if (GameActive) {
		if (OwnerObject != NULL) {
			ObjectClass * to = OwnerObject;

			int index;
			for (index = 0; index < Anims.Count(); index++) {
				if (Anims[index] != this && Anims[index]->OwnerObject == OwnerObject) break;
			}

			if (index == Anims.Count()) {
				to->Fire_Out();
				to->IsAnimAttached = false;
			}
			OwnerObject = NULL;
		}
		AnimClass::Limbo();
	}

	AbstractTypePtrTracker.Delete(this);

	if (Type != NULL) {
		Type->Free_Image();
	}

	StartSoundAudioController.EndLooping();
	StopSoundAudioController.EndLooping();
	StartSoundAudioController.ReleaseSound();
	StopSoundAudioController.ReleaseSound();

	OwnerObject = NULL;
	Type = NULL;

	if (Fetch_ID() == -2) {
		MoveFlashes.Delete(this);
	} else {
		Anims.Delete(this);
	}
}

// FUNCTION: GAMEMD 0x00422B20
AnimType Anim_From_Name(char const * name)
{
	if (name == NULL) return(ANIM_NONE);

	if (strcmpi(name, "<none>") == 0) return(ANIM_NONE);

	for (AnimType anim = ANIM_FIRST; anim < AnimTypes.Count(); anim++) {
		if (stricmp(AnimTypes[anim]->IniName, name) == 0) {
			return(anim);
		}
	}
	return(ANIM_NONE);
}

// FUNCTION: GAMEMD 0x00422B80
void Shorten_Attached_Anims(ObjectClass * obj)
{
	if (obj != NULL) {
		for (int index = 0; index < Anims.Count(); index++) {
			AnimClass * anim = Anims[index];

			if (anim->OwnerObject == obj) {
				anim->Loops = 0;
			}
		}
	}
}

static bool Follows_Mobile_Parent(const ObjectClass *object)
{
	if (!object) return false;
	const auto rtti = object->Fetch_RTTI();
	return rtti == RTTI_UNIT || rtti == RTTI_AIRCRAFT || rtti == RTTI_INFANTRY;
}

// FUNCTION: GAMEMD 0x00422BC0
int AnimClass::Sort_Y(void) const
{
	const int y = BASECLASS::Sort_Y() + YSortAdjust;
	if (Follows_Mobile_Parent(OwnerObject)) return MAX(y, OwnerObject->Sort_Y() + 1);
	return y;
}

// FUNCTION: GAMEMD 0x00422BE0
Coord AnimClass::Center_Coord(void) const
{
	if (OwnerObject != NULL) {
		return(OwnerObject->Center_Coord() + BASECLASS::Center_Coord());
	}
	return(BASECLASS::Center_Coord());
}

// FUNCTION: GAMEMD 0x00422C70
bool AnimClass::Render(Rect & rect, bool forced, bool extras_only) const
{
	if (Delay != 0) {
		return(false);
	}
	return(BASECLASS::Render(rect, forced, extras_only));
}

// FUNCTION: GAMEMD 0x00422CA0
void AnimClass::Draw_It(Point2D const & point, Rect const & cliprect) const
{
	if (FPSCounter::CurrentFrameRate < Detail::GetMinFrameRate() && Type->DetailLevel > 1) {
		return;
	}
	if (!Invisible && Type->DetailLevel <= Options.DetailLevel && (!IsFogged || !Type->ShouldFogRemove)) {
		ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();
		if (shapefile != NULL) {
			int flags = ShapeFlags;
			int shapenum = Type->Start + Fetch_Stage();
			if (UnderTemporal) {
				if (Type->DoubleThick) {
					flags |= SHAPE_TRANSLUCENT75;
				}
				else {
					flags |= SHAPE_TRANSLUCENT50;
				}
			}

			if (Type->TranslucencyDetailLevel <= Options.DetailLevel) {
				if (Type->Translucent) {
					if (TranslucencyLevel >= 15) {
						return;
					}
					if (Fetch_Stage() > Type->End * 0.6) {
						flags |= SHAPE_TRANSLUCENT75;
					} else if (Fetch_Stage() > Type->End * 0.4) {
						flags |= SHAPE_TRANSLUCENT50;
					} else if (Fetch_Stage() > Type->End * 0.2) {
						flags |= SHAPE_TRANSLUCENT25;
					}
				} else if (Type->Translucency > 0) {
					if (TranslucencyLevel >= 15) {
						return;
					}
					if (Type->Translucency == 25) {
						flags |= SHAPE_TRANSLUCENT25;
					} else if (Type->Translucency == 50) {
						flags |= SHAPE_TRANSLUCENT50;
					} else if (Type->Translucency == 75) {
						flags |= SHAPE_TRANSLUCENT75;
					}
				} else if (TranslucencyLevel != 0) {
					if (TranslucencyLevel > 15) {
						return;
					}
					if (TranslucencyLevel > 10) {
						flags |= SHAPE_TRANSLUCENT50;
					} else if (TranslucencyLevel > 5) {
						flags |= SHAPE_TRANSLUCENT50;
					} else {
						flags |= SHAPE_TRANSLUCENT25;
					}
				}
			}

			if ((flags & SHAPE_DARKEN) == 0) {
				flags |= SHAPE_ALPHA;
			}

			int height = HeightAGL;
			int brightness = NORMAL_LIGHT;
			ConvertClass * convert;

			if (Type->IsVeins) {
				convert = ColorSchemes[PlayerPtr->Scheme]->Converter;
				if (!Type->UseNormalLight) {
					brightness = Map[Render_Coord()].TileBrightness;
				}
			} else if (IsAttachedToCell) {
				CellClass * cellptr = &Map[Render_Coord().As_Cell()];
				if (cellptr->Drawer == NULL) {
					cellptr->Init_Drawer(NULL, 0x10000, 0, NORMAL_LIGHT, NORMAL_LIGHT, NORMAL_LIGHT);
				}
				convert = cellptr->Drawer;
				if (!Type->UseNormalLight) {
					brightness = cellptr->TileBrightness;
				}
			} else if (AlternativeDrawer != NULL) {
				convert = AlternativeDrawer;
				if (!Type->UseNormalLight) {
					brightness = Type->MakeInfantry >= 0 ? Map[Render_Coord()].Brightness : TintColor;
				}
			} else {
				convert = AnimDrawer;
				if (Type->AltPalette) {
					convert = ColorSchemes[0]->Converter;
				}
				if (!Type->UseNormalLight) {
					brightness = Map[Render_Coord().As_Cell()].Brightness;
				}
			}

			if (IsBouncing) {
				Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum, point + Point2D(0, Type->YDrawOffset + TacticalMap->Z_Lepton_To_Pixel(height)), cliprect, ShapeFlags_Type(SHAPE_ZGRAD | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_DARKEN), NULL, Type->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, NORMAL_LIGHT, 0, NULL, 0, Point2D(0, 0));
			}

			Pixel32 tint = 0;
			TechnoClass *parent = nullptr;
			bool deploying = false;
			if (OwnerObject && OwnerObject->Fetch_RTTI() == RTTI_UNIT) {
				auto *unit = static_cast<UnitClass *>(OwnerObject);
				if (unit->DeployAnim == this) {
					parent = unit;
					deploying = true;
					if (!Type->UseNormalLight) {
						brightness = unit->GetEffectTintIntensity(unit->Apparent_Brightness(Map[unit->Center_Coord()].Brightness));
					}
				}
			}
			if (IsBuildingAnim) parent = ParentBuilding ? ParentBuilding : Map[Center_Coord()].Cell_Building();
			if (parent && !Map[parent->Center_Coord()].Is_Shrouded()) tint = parent->GetEffectTintColor(deploying);
			if (!convert) return;

			if (Type->Tiled) {
				int frameheight = ((SHPStruct const *)shapefile)->Get_Rect(0).Height;
				if (frameheight <= 0) return;
				Point2D origin = point;
				Point2D drawpoint = origin - Point2D(0, frameheight / 2);
				bool done = false;
				int height_offset = ZAdjust + Type->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 50;
				while (!done) {
					Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum, Point2D(origin.X, drawpoint.Y + Type->YDrawOffset), TacticalRect, ShapeFlags_Type(flags | SHAPE_ZGRAD), NULL, height_offset, ZGRAD_90DEG, brightness, tint, NULL, 0, Point2D(0, 0));
					if (drawpoint.Y < 0) {
						done = true;
					}
					drawpoint.Y -= frameheight;
					height_offset -= frameheight + frameheight / 2;
				}
			} else if (Type->Flat) {
				Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum, point + Point2D(0, Type->YDrawOffset), cliprect, ShapeFlags_Type(flags | SHAPE_ZGRAD), NULL, ZAdjust + Type->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 3, ZGRAD_GROUND, brightness, tint, NULL, 0, Point2D(0, 0));
			} else {
				Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum, point + Point2D(0, Type->YDrawOffset), cliprect, ShapeFlags_Type(flags | SHAPE_ZGRAD), NULL, ZAdjust + Type->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 2, ZGRAD_90DEG, brightness, tint, NULL, 0, Point2D(0, 0));
				if (Type->Shadow) {
					const int altitude = deploying ? MAX(0, parent->Get_Height_AGL()) : 0;
					const Point2D ground = point + Point2D(0, TacticalMap->Z_Lepton_To_Pixel(altitude));
					Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum + shapefile->Get_Count() / 2, ground, cliprect, ShapeFlags_Type((flags & ~SHAPE_TRANSLUCENT75) | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_DARKEN), NULL, -2 - TacticalMap->Z_Lepton_To_Pixel(Height - altitude), ZGRAD_GROUND, NORMAL_LIGHT, 0, NULL, 0, Point2D(0, 0));
				}
			}
		}
	}
}

// FUNCTION: GAMEMD 0x004238B0
bool AnimClass::Mark(MarkType mark)
{
	if (BASECLASS::Mark(mark)) {
		return(true);
	}
	return(false);
}

// FUNCTION: GAMEMD 0x004238D0
Cell const * AnimClass::Occupy_List(bool) const
{
	static Cell _simple[] = {REFRESH_EOL};

	return(_simple);
}

// SYNTHETIC: GAMEMD 0x00423920 SYMBOL
// _$E171
// FUNCTION: GAMEMD 0x00423930
BounceResultType AnimClass::Bounce_AI(void)
{
	BounceClass & bounce = Bounce;
	BounceResultType bounce_result = bounce.AI();

	if (Type->IsMeteor) {
		bounce.Velocity.Z += bounce.Gravity;
	}

	switch (bounce_result) {
		case BOUNCE_IMPACT: {
			if (Type->BounceAnim != NULL) {
				new AnimClass(Type->BounceAnim, Center_Coord());
			}
			ObjectClass * optr = Map[bounce.Get_Bounce_Coord()].Cell_Occupier();
			while (optr != NULL) {
				Coord cdiff = bounce.Get_Bounce_Coord() - optr->Center_Coord();
				int rad = abs(cdiff.X) + abs(cdiff.Y);
				if (rad <= Type->DamageRadius) {
					int damage = (int)Type->Damage;
					optr->Take_Damage(damage, TacticalMap->Z_Lepton_To_Pixel(rad), Type->Warhead);
				}
				optr = optr->Next;
			}
			break;
		}
		case BOUNCE_SETTLED:
			Delete_Me();
			break;
	}

	Set_Coord(bounce.Get_Bounce_Coord());

	return(bounce_result);
}

#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ramp.hh"

// FUNCTION: GAMEMD 0x00423AC0
void AnimClass::AI(void)
{
	if (!IsInert && Type->Report != VOC_NONE) {
		Voc_Update_At(Center_Coord(), &StartSoundAudioController);
	}

	if (Type->IsFlamingGuy) {
		Flaming_Guy_AI();
		if (!IsActive) return;
		BASECLASS::AI();
	}

	if (Type->PsiWarning) {
		Invisible = !Psychic_Detector_Covers_Cell(Owner, &Map[Center_Coord()]);
	}

	if (Type == Rule->Behind) {
		if (!Options.ShowHidden) {
			Invisible = true;
		} else {
			Invisible = false;
		}
	}

	if (Type->HideIfNoOre) {
		CellClass * cellptr = Get_Cell_Ptr();
		if (cellptr != NULL && cellptr->Tiberium_Value() != 0) {
			Invisible = false;
		} else {
			Invisible = true;
		}
	}

	if (Type->MakeInfantry != -1) {
		Set_Occupy_Bit(PositionCoord);
	}

	if (Unpaused && PausedAnimFrame == Fetch_Stage()) {
		Unpaused = false;
	}

	if (IsBouncing) {
		BounceResultType bounce_result = Bounce_AI();
		if (bounce_result == BOUNCE_SETTLED || bounce_result == BOUNCE_IMPACT) {
			bool water = Map[Get_Coord()].Land_Type() == LAND_WATER;
			bool bridge = PositionCoord.Z >= Map.Get_Height_GL(PositionCoord) + BRIDGE_LEPTON_HEIGHT;

			if (water && !bridge) {
				if (!Type->IsMeteor && Rule->Wake) new AnimClass(Rule->Wake, PositionCoord);
				if (Rule->SplashList.Count()) {
					const int index = Type->IsMeteor ? Rule->SplashList.Count() - 1 : 0;
					new AnimClass(Rule->SplashList[index], PositionCoord + Coord(0, 0, 3));
				}
			} else {
				if (Type->ExpireAnim != NULL) {
					Vector3 bouncecoord = Bounce.MyCoord;
					new AnimClass(Type->ExpireAnim, Coord(bouncecoord.X, bouncecoord.Y, bouncecoord.Z), 0, 1, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), -30);
					Explosion_Damage(Bounce.Get_Bounce_Coord(), Type->Damage, NULL, Type->Warhead, true, NULL);
					Combat_Lighting(Bounce.Get_Bounce_Coord(), Type->Damage, Type->Warhead);
				}
			}

			if (!water || bridge) {
				Coord coord = Bounce.Get_Bounce_Coord();
				if (Type->Spawns != NULL && Type->SpawnCount > 0) {
					int count = Random_Pick(0, Type->SpawnCount) + Random_Pick(0, Type->SpawnCount);
					for (int i = 0; i < count; i++) {
						new AnimClass(Type->Spawns, coord);
					}
				}

				Rect updaterect(0, 0, 0, 0);
				if (Type->IsTiberium && !bridge) {
					for (int x = -Type->TiberiumSpreadRadius; x <= Type->TiberiumSpreadRadius; x++) {
						for (int y = -Type->TiberiumSpreadRadius; y <= Type->TiberiumSpreadRadius; y++) {
							if ((int)fastmath::sqrt((double)x * (double)x + (double)y * (double)y) <= Type->TiberiumSpreadRadius) {
								CellClass * cellptr = &Map[Cell(AdjacentCell[x & 0x07] + Cell(coord))];
								if (cellptr->Can_Tiberium_Germinate(NULL) && Type->TiberiumSpawnType != NULL) {
									new OverlayClass(OverlayTypes[Type->TiberiumSpawnType->HeapID + Random_Pick(0, 3)], cellptr->Fetch_CellID());
									cellptr->OverlayData = Random_Pick(0, 2);
									Rect overlayrect = cellptr->Overlay_Render_Rect();
									overlayrect.Y -= TacticalRect.Y;
									updaterect = Union(updaterect, overlayrect);
								}
							}
						}
					}
					TacticalMap->Register_Dirty_Area(updaterect);
				}
			}

			Delete_Me();
			return;
		}
	}

	if (IsActive && !IsToDelete) {
		if (Type->TrailerAnim != NULL && Type->TrailerSeperation > 0 && Frame % Type->TrailerSeperation == 0) {
			Create_Trailer(Type->TrailerAnim, Center_Coord(), Owner);
		}
	}

	if (Type == Rule->FlareAnim && Map[Center_Coord()].Cell_Building()) {
		IsToDelete = true;
	}

	if (IsToDelete) {
		Delete_Me();
		return;
	}

	if (IsBrandNew) {
		IsBrandNew = false;
		return;
	}

	if (Delay) {
		Delay--;
		if (!Delay) {
			Start();
		}
	} else if (IsActive) {
		if (Edition::IsRA2() && Type->IsVeins) Vein_Attack_AI();
		if (Type->IsAnimatedTiberium) {
			OverlayType overlay = Map[Center_Coord() - Coord(CELL_LEPTON * 1.5, CELL_LEPTON * 1.5, 0)].Overlay;
			if (overlay == OVERLAY_NONE || OverlayTypes[overlay]->CellAnim != Type) {
				IsToDelete = true;
			}
		}

		Resolve_Animation_Frames(Type);

		Mark(MARK_CHANGE);

		if (!IsDisabled && !Paused && Graphic_Logic()) {
			int stage = Fetch_Stage();

			if (Type->Damage > 0 && !IsBouncing) {
				if (OwnerObject != NULL && OwnerObject->Fetch_RTTI() == RTTI_TERRAIN) {
					Accum += Type->Damage * 5;
				} else {
					Accum += Type->Damage;
				}

				if (Accum >= 1 && !IsInert) {
					int damage = Accum;
					Accum -= damage;
					if (strcmp(Type->IniName, "INVISO") == 0) {
						Explosion_Damage(Center_Coord(), damage, NULL, Rule->C4Warhead, true, NULL);
					} else {
						Explosion_Damage(Center_Coord(), damage, NULL, Rule->FlameDamage2, true, NULL);
					}
					if (!IsActive) {
						return;
					}
				}
			}

			if (Type->Biggest && Type->Start+stage == Type->Biggest && !IsBouncing) {
				Middle();
			}

			if (Type->PingPong) {
				if ((Loops <= 1 && (stage >= Type->End || stage == 0)) || (Loops > 1 && (stage >= Type->LoopEnd-Type->Start || stage == Type->Start))) {
					Set_Step(-Fetch_Step());
					return;
				}
			}

			if ((Loops <= 1 && stage >= Type->End) || (Loops > 1 && stage >= Type->LoopEnd-Type->Start) || (Type->Shadow && !Type->Reverse && !Reverse && stage >= Type->LoopEnd-Type->Start) || ((Type->Reverse || Reverse) && stage <= 0)) {
				if (Loops && Loops != UCHAR_MAX) Loops--;
				if (Loops) {
					if (!Type->Reverse && !Reverse) {
						Set_Stage(Type->LoopStart-Type->Start);
					} else {
						Set_Stage(Type->LoopEnd);
					}
					if (Type->RandomLoopDelay.Min != 0 || Type->RandomLoopDelay.Max != 0) {
						Delay = Random_Pick(Type->RandomLoopDelay.Min, Type->RandomLoopDelay.Max);
					}
				} else {
					if (Type->Next != NULL) {
						Type = Type->Next;

						Resolve_Animation_Frames(Type);

						IsToDelete = false;
						Loops = Type->LoopCount;
						Accum = 0;
						int delay = Type->Rate;
						if (Type->RandomRate.Min != 0 || Type->RandomRate.Max != 0) {
							delay = Random_Pick(Type->RandomRate.Min, Type->RandomRate.Max);
						}
						if (Type->Normalized) {
							Set_Rate(Options.Normalize_Delay(delay));
						} else {
							Set_Rate(delay);
						}
						Set_Stage(Type->Start);
						Start();
					} else if (Type->MakeInfantry != -1) {
						Clear_Occupy_Bit(PositionCoord);
						if (unsigned(Type->MakeInfantry) < unsigned(Rule->AnimToInfantry.Count()) && Rule->AnimToInfantry[Type->MakeInfantry]) {
							if (Owner == NULL || Owner->IsDefeated) {
								int count = Houses.Count();
								SideType side = SideClass::From_Name("Civilian");
								for (int i = 0; i < count; i++) {
									if (Houses[i]->Class->Side == side) {
										Owner = Houses[i];
										break;
									}
								}
							}
							if (Owner != NULL) {
								InfantryClass * infantry = (InfantryClass *)InfantryTypes[Rule->AnimToInfantry[Type->MakeInfantry]->HeapID]->Create_One_Of(Owner);
								if (infantry && infantry->Unlimbo(PositionCoord, DIR_SE)) {
									Cell cell = Center_Coord().As_Cell();
									CellClass * cellptr = &Map[cell];
									if (cellptr != NULL && cellptr->IsUnderBridge && PositionCoord.Z > cellptr->Center_Coord().Z) {
										infantry->Mark(MARK_UP);
										infantry->IsOnBridge = true;
										infantry->Mark(MARK_DOWN);
									}
									if (!Owner->IsHuman) {
										infantry->QueueMission(MISSION_HUNT, false);
									}
								} else if (infantry) {
									// A blocked cell cannot place this zombie. Release both
									// objects instead of creating another unit every tick.
									infantry->Delete_Me();
								}
							}
						}
						TimeToDie = true;
						Delete_Me();
					} else {
						TimeToDie = true;
						Delete_Me();
					}
				}
			}
		}
	}
}

// FUNCTION: GAMEMD 0x00424B50
void AnimClass::Attach_To(ObjectClass * owner)
{
	if (OwnerObject != NULL) {
		ObjectClass * to = OwnerObject;

		bool down = IsDown;
		if (down) {
			Map.Remove(this);
		}

		int index;
		for (index = 0; index < Anims.Count(); index++) {
			if (Anims[index] != this && Anims[index]->OwnerObject == OwnerObject) break;
		}

		if (index == Anims.Count()) {
			to->Fire_Out();
			to->IsAnimAttached = false;
		}

		Coord center = Center_Coord();
		OwnerObject = NULL;

		Set_Coord(center);

		if (down) {
			Map.Submit(this);
		}
	}

	if (owner == NULL) return;

	Coord center = Center_Coord();
	Map.Remove(this);
	owner->IsAnimAttached = true;
	OwnerObject = owner;
	Set_Coord(center - owner->Center_Coord());
	Map.Submit(this);
}

// FUNCTION: GAMEMD 0x00424C90
void AnimClass::Set_Attached_Bullet(BulletClass * bullet)
{
	AttachedBullet = bullet;
}

// The 1.006 attack animation damages susceptible ground occupants every
// other tick. The animation unlinks itself once the solid veins are gone.
void AnimClass::Vein_Attack_AI()
{
	auto &cell = Map[PositionCoord];
	auto *object = cell.Cell_Occupier();
	if (!object || object->HeightAGL > 0 || cell.Overlay != OVERLAY_VEINS ||
		cell.OverlayData < OVERLAYDATA_FIRST_SOLID_VEIN || cell.Ramp != RAMP_NONE) {
		IsToDelete = true;
	}
	if ((Frame & 1) || !Rule->VeinholeWarhead) return;
	while (object) {
		auto *next = object->Next;
		if (object->Is_Techno()) {
			auto *tech = static_cast<TechnoClass *>(object);
			if (tech->IsActive && tech->Strength > 0 && tech->HeightAGL <= 5 && !tech->TClass->IsImmuneToVeins &&
				!tech->Has_Ability(ABILITY_VEIN_PROOF)) {
				int damage = Rule->VeinDamage;
				tech->Take_Damage(damage, 0, Rule->VeinholeWarhead);
			}
		}
		object = next;
	}
}

void AnimClass::Create_Trailer(AnimTypeClass const *type, Coord const &where, HouseClass *owner)
{
	if (type) {
		auto *trailer = new AnimClass(type, where, 1, 1);
		if (trailer) trailer->Set_Owner_House(owner);
	}
}

// FUNCTION: GAMEMD 0x00424CA0
void AnimClass::Set_Owner_House(HouseClass * house)
{
	Owner = house;
}

// FUNCTION: GAMEMD 0x00424CB0
LayerType AnimClass::In_Which_Layer(void) const
{
	if (OwnerObject != NULL) {
		if (Follows_Mobile_Parent(OwnerObject)) return OwnerObject->In_Which_Layer();
		return LAYER_GROUND;
	}
	if (Type != NULL) {
		return(Type->Layer);
	}
	return(LAYER_AIR);
}

// FUNCTION: GAMEMD 0x00424CE0
void AnimClass::Start(void)
{
	Mark(MARK_CHANGE);

	if (!IsInert && Type->Report != VOC_NONE) {
		VocClass::PlayAt(Type->Report, Center_Coord(), &StartSoundAudioController);
	} else {
		StartSoundAudioController.Stop();
	}
	StopSoundAudioController.Stop();

	if (Type->Biggest == 0) {
		Middle();
	}

	if (!IsInert && Type->TiberiumChainReaction) {
		CellClass * cptr = &Map[Center_Coord()];
		TiberiumType tib = cptr->Tiberium_Type_Here();

		if (tib != TIBERIUM_NONE) {
			TiberiumClass * tiberium = Tiberiums[tib];
			cptr->Reduce_Tiberium(cptr->OverlayData + 1);

			if (tiberium->Debris.Count() > 0 && (abs(Scen->RandomNumber) % 3) == 0) {
				AnimClass * debris = new AnimClass(tiberium->Debris[Random_Pick(0, tiberium->Debris.Count()-1)], Center_Coord() + Coord(0, 0, 10));
				debris->AlternativeDrawer = ColorSchemes[tiberium->Color]->Converter;
				debris->TintColor = cptr->Brightness;
			}

			Explosion_Damage(PositionCoord, Rule->TiberiumExplosionDamage, NULL, Rule->C4Warhead, false, NULL);

			cptr->Recalc_Attributes();
			Map.Update_Cell_Zone(cptr->CellID);
			Map.Update_Cell_Subzones(cptr->CellID);
		}
	}
}

// FUNCTION: GAMEMD 0x00424F00
void AnimClass::Middle(void)
{
	Cell cell = Center_Coord().As_Cell();
	CellClass * cellptr = &Map[cell];

	int width = 30;
	int height = 30;

	SHPStruct const * shape = (SHPStruct const *)Get_Image_Data();
	if (shape != NULL) {
		if (Type->MiddleFrameWidth == -1) {
			Type->MiddleFrameWidth = shape->Get_Rect(Type->Biggest).Width;
		}
		if (Type->MiddleFrameHeight == -1) {
			Type->MiddleFrameHeight = shape->Get_Rect(Type->Biggest).Height;
		}
		width = Type->MiddleFrameWidth;
		height = Type->MiddleFrameHeight;
	}

	if (GasSystem && Type->SpawnsParticle >= 0 && Type->SpawnsParticle < ParticleTypes.Count() && ParticleTypes[Type->SpawnsParticle]) {
		for (int i = 0; i < Type->NumParticles; i++) {
			Coord pos = PositionCoord;
			GasSystem->Spawn_Particle(ParticleTypes[Type->SpawnsParticle], pos);
		}
	}

	if (HeightAGL < 30) {
		if (Type->Scorch && (!Type->Crater || Scen->RandomNumber(0, 0x7FFFFFFE) * (1.0 / 2147483646.0) < 0.5)) {
			SmudgeTypeClass::Scorch_The_Ground(Center_Coord(), width, height, false);
		} else if (Type->Crater) {
			cellptr->Reduce_Tiberium(6);
			if (Type->ForceBigCraters) {
				SmudgeTypeClass::Crater_The_Ground(Center_Coord(), 300, 300, true);
			} else {
				SmudgeTypeClass::Crater_The_Ground(Center_Coord(), width, height, false);
			}
		}
	}
}

// FUNCTION: GAMEMD 0x00425150
void AnimClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (ParentBuilding == target) ParentBuilding = nullptr;
	if (OwnerObject == target && target != NULL) {
		Map.Remove(this);
		OwnerObject->AnimPointerExpired(this);
		OwnerObject = NULL;
		IsToDelete = true;
		Mark(MARK_UP);
	}
	if (Type == target) {
		Type = NULL;
	}
	if (AttachedBullet == target) {
		AttachedBullet = NULL;
		Delete_Me();
	}
	if (Owner == target) {
		Owner = NULL;
		Delete_Me();
	}
}

// FUNCTION: GAMEMD 0x004251F0
void AnimClass::Do_Atom_Damage(HousesType ownerhouse, Cell const & cell)
{
	Coord coord(cell.X * CELL_LEPTON_W + CELL_LEPTON_W / 2, cell.Y * CELL_LEPTON_H + CELL_LEPTON_H / 2, 0);
	Explosion_Damage(coord, Rule->AtomDamage, NULL, Rule->NukeWarhead, false, NULL);
	if (Session.Type == GAME_NORMAL) {
		Set_Palette(GamePalette, FADE_PALETTE_SLOW, Call_Back);
	}
}

// FUNCTION: GAMEMD 0x00425260
void AnimClass::Disable(void)
{
	IsDisabled = true;
}

// FUNCTION: GAMEMD 0x00425270
void AnimClass::Enable(void)
{
	IsDisabled = false;
}

// FUNCTION: GAMEMD 0x00425280
HRESULT STDMETHODCALLTYPE AnimClass::Load(IStream * stream)
{
	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		StartSoundAudioController.Init();
		StopSoundAudioController.Init();

		Swizzle_Pointer(&Type);
		Swizzle_Pointer(&OwnerObject);
		Swizzle_Pointer(&AttachedBullet);
		Swizzle_Pointer(&Owner);

		if (LightConvertIndex > -1) {
			if (LightConvertIndex < ColorSchemes.Count()) {
				AlternativeDrawer = ColorSchemes[LightConvertIndex]->Converter;
				return(result);
			}
		} else {
			if (PaletteName[0] != '\0') {
				DynamicVectorClass<ColorScheme *> * palette = ColorScheme::GeneratePalette(PaletteName);
				if (palette != NULL) {
					ColorScheme * scheme = palette->GetItem(0);
					if (scheme != NULL) {
						AlternativeDrawer = scheme->Converter;
						return(result);
					}
				}
			}
			AlternativeDrawer = NULL;
		}
	}
	return(result);
}

// FUNCTION: GAMEMD 0x004253B0
HRESULT STDMETHODCALLTYPE AnimClass::Save(IStream * stream, BOOL cleardirty)
{
	bool found = false;
	if (AlternativeDrawer != NULL) {
		for (int index = ColorSchemes.Count() - 1; index >= 0; index--) {
			if (AlternativeDrawer == ColorSchemes[index]->Converter) {
				LightConvertIndex = index;
				found = true;
				break;
			}
		}
	}
	if (!found) {
		LightConvertIndex = -1;
	}
	return(BASECLASS::Save(stream, cleardirty));
}

// FUNCTION: GAMEMD 0x00425410
void AnimClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	if (OwnerObject != NULL) {
		crc(OwnerObject->Fetch_ID());
	}
	crc((int)OwnerHouse);
	crc(TintColor);
	crc(ZAdjust);
	crc(YSortAdjust);
	crc(Delay);
	crc(Accum);
	crc(ShapeFlags);
	crc(IsBouncing);
	crc((int)Loops);
	crc(IsAttachedToCell);
	crc(IsToDeleteOnOverpass);
	crc(IsToDelete);
	crc(IsBrandNew);
	crc(IsDisabled);
}

// FUNCTION: GAMEMD 0x00425510
int AnimClass::Stage_Count(void) const
{
	return(Type->End);
}

// FUNCTION: GAMEMD 0x00425520
ObjectTypeClass const * AnimClass::Class_Of(void) const
{
	return(Type);
}

// FUNCTION: GAMEMD 0x00425530
bool AnimClass::Limbo(void)
{
	if (Type != NULL && Type->IsVeins) {
		Map[(Coord const &)PositionCoord].IsAnimAttached = false;
	}

	if (BASECLASS::Limbo()) {
		Map.Remove(this);
		return(true);
	}
	return(false);
}

// FUNCTION: GAMEMD 0x004255B0
void AnimClass::Delete_Me(void)
{
	if (OwnerObject != NULL) {
		OwnerObject->AnimPointerExpired(this);
	}
	Attach_To(NULL);
	StartSoundAudioController.EndLooping();
	if (!IsInert && Type != NULL && Type->StopSound != VOC_NONE) {
		VocClass::PlayAt(Type->StopSound, Center_Coord(), &StopSoundAudioController);
	}
	BASECLASS::Delete_Me();
}

// FUNCTION: GAMEMD 0x00425630
int AnimClass::Get_Height(void) const
{
	int z = Get_Coord().Z;
	if (OwnerObject != NULL) {
		z += OwnerObject->Get_Coord().Z;
	}
	return(z);
}

static inline Coord _Move_Coord(Coord const & start, DirType const & dir, int distance)
{
	double radians = dir.As_Radian();
	int y = start.Y - fastmath::sin(radians) * distance;
	int x = start.X + fastmath::cos(radians) * distance;
	Coord c;
	c.X = x;
	c.Y = y;
	c.Z = start.Z;
	return(c);
}

// FUNCTION: GAMEMD 0x00425670
void AnimClass::Flaming_Guy_AI(void)
{
	static const int _max_distance = 18;
	static const int _max_tries = 7;
	static const int _frame_divisor = 3;
	const int _min_stage = 0;

	if (Type->RunningFrames <= 0) {
		Delete_Me();
		return;
	}

	if (!IsFlamingGuyEnd) {
		Set_Rate(0);
	}

	if (FlamingGuyCoords != COORD_NONE && !IsFlamingGuyEnd) {
		Coord coord = PositionCoord;
		coord.Z = 0;
		Coord target = FlamingGuyCoords;
		target.Z = 0;
		if (coord.Distance_To(target) <= _max_distance) {
			if (!IsFalling) {
				Coord nextcoord = Next_Flaming_Guy_Coord();
				bool sink = (Map[FlamingGuyCoords].Land_Type() == LAND_WATER || Map[FlamingGuyCoords].Land_Type() == LAND_BEACH) && HeightAGL <= LEVEL_LEPTON_H;
				if (nextcoord != COORD_NONE && FlamingGuyRetries < _max_tries && !sink) {
					FlamingGuyRetries++;
					int z = PositionCoord.Z;
					Coord oldcoord = FlamingGuyCoords;
					if (z <= Map.Get_Height_GL(oldcoord) + 2 * LEVEL_LEPTON_H) {
						oldcoord.Z = Map.Get_Height_GL(oldcoord);
					} else {
						oldcoord.Z = Map.Get_Height_GL(oldcoord) + BRIDGE_LEPTON_HEIGHT;
					}
					PositionCoord = oldcoord;
					FlamingGuyCoords = nextcoord;
				} else {
					FlamingGuyCoords = COORD_NONE;
					IsFlamingGuyEnd = true;
					Set_Rate(1);
					Set_Stage(Type->RunningFrames * FACING_COUNT + 1);
					return;
				}
			}
		} else {
			int z = PositionCoord.Z;
			DirType direction = Direction(FlamingGuyCoords);
			Coord newcoord = _Move_Coord(PositionCoord, direction, _max_distance);
			if (z <= Map.Get_Height_GL(newcoord) + 2 * LEVEL_LEPTON_H) {
				newcoord.Z = Map.Get_Height_GL(newcoord);
			} else {
				newcoord.Z = Map.Get_Height_GL(newcoord) + BRIDGE_LEPTON_HEIGHT;
			}
			PositionCoord = newcoord;
		}

		if (!IsFalling) {
			Cell position = PositionCoord.As_Cell();
			if (PositionCoord.Z >= Map.Get_Height_GL(PositionCoord) + BRIDGE_LEPTON_HEIGHT) {
				if (!Map[Get_Coord()].IsUnderBridge && !Map[Adjacent_Cell(position, FACING_W)].IsUnderBridge && !Map[Adjacent_Cell(position, FACING_N)].IsUnderBridge) {
					IsFalling = true;
				}
			}
		}
	} else {
		if (!IsFalling) {
			if (!IsFlamingGuyEnd) {
				Coord nextcoord = Next_Flaming_Guy_Coord();
				if (nextcoord != COORD_NONE) {
					FlamingGuyCoords = nextcoord;
				} else {
					FlamingGuyCoords = COORD_NONE;
					IsFlamingGuyEnd = true;
					Set_Rate(1);
					Set_Stage(Type->RunningFrames * FACING_COUNT + 1);
				}
			}
		}
	}

	if (!IsFlamingGuyEnd) {
		int stage = _min_stage;
		if (FlamingGuyCoords != COORD_NONE) {
			stage = Type->RunningFrames * (Facing_Sub(-1, ::Direction(Center_Coord(), FlamingGuyCoords).As_Dir8()));
		}
		Set_Stage(stage + Frame / _frame_divisor % Type->RunningFrames);
		return;
	} else {
		const auto *image = static_cast<ShapeSet const *>(Get_Image_Data());
		int stage = image ? image->Get_Count() / 2 - 1 : -1;
		if (Fetch_Stage() >= stage) {
			Delete_Me();
		}
	}
}

// FUNCTION: GAMEMD 0x00425D10
Coord AnimClass::Next_Flaming_Guy_Coord(void)
{
	bool any = false;

	Cell cell = PositionCoord.As_Cell();
	int mindist = 10000;
	Cell mincell = CELL_NONE;

	for (int x = cell.X - 5; x < cell.X + 5; x++) {
		any = true;
		for (int y = cell.Y - 5; y < cell.Y + 5; y++) {
			if (Map.In_Local_Radar(Cell(x, y))) {
				CellClass * cellptr = &Map[Cell(x, y)];
				if (cellptr->Land_Type() == LAND_WATER && !cellptr->IsUnderBridge && !cellptr->Adjacent_Cell(FACING_W).IsUnderBridge && !cellptr->Adjacent_Cell(FACING_N).IsUnderBridge) {
					int dist = cellptr->CellID != cell ? Point2D(x - cell.X, y - cell.Y).Length() : 0;
					if (x > cell.X || y > cell.Y) {
						dist -= 3;
					}
					if (dist < mindist) {
						mindist = dist;
						mincell = Cell(x, y);
					}
				}
			}
		}
	}

	if (any && mincell != CELL_NONE) {
		int dx = mincell.X - cell.X;
		int dy = mincell.Y - cell.Y;
		Point2D step(0, 0);
		if (dx < 0) {
			step.X = -1;
		} else if (dx > 0) {
			step.X = 1;
		}
		if (dy < 0) {
			step.Y = -1;
		} else if (dy > 0) {
			step.Y = 1;
		}

		if (Is_Valid_Flaming_Guy_Cell(cell + Cell(step.X, step.Y))) {
			return(Coord(Cell(cell.X + step.X, cell.Y + step.Y)));
		}

		if (Is_Valid_Flaming_Guy_Cell(cell + Cell(step.X, 0))) {
			return(Cell(cell.X + step.X, cell.Y).As_Coord());
		}

		if (Is_Valid_Flaming_Guy_Cell(cell + Cell(0, step.Y))) {
			return(Cell(cell.X, cell.Y + step.Y).As_Coord());
		}
	}

	if (CELL_NONE == Cell(0, 0)) {
		FacingType dir = Random_Pick(FACING_FIRST, FacingType(FACING_COUNT - 1));
		for (int i = 0; i < FACING_COUNT; i++) {
			FacingType facing = FacingType((dir + i) % FACING_COUNT);
			Cell const & offset = AdjacentCell[(int)facing & 7];
			Cell newcell = cell + offset;
			if (Is_Valid_Flaming_Guy_Cell(newcell)) {
				return(newcell.As_Coord());
			}
		}
	}

	return(COORD_NONE);
}

// FUNCTION: GAMEMD 0x004260F0
bool AnimClass::Is_Valid_Flaming_Guy_Cell(Cell const & cell)
{
	CellClass * cptr = &Map[cell];

	if (cptr->IsUnderBridge && Get_Coord().Z - LEVEL_LEPTON_H * cptr->Height > 2 * LEVEL_LEPTON_H) {
		if ((cptr->BridgeFlag.Occupy.Building || cptr->BridgeFlag.Occupy.Monolith || cptr->BridgeFlag.Occupy.Vehicle)) {
			return(false);
		}
	} else {
		if (cptr->Land_Type() == LAND_ROCK || cptr->Land_Type() == LAND_TUNNEL || cptr->Land_Type() == LAND_WALL) {
			return(false);
		}
		if (cptr->Overlay != OVERLAY_NONE && OverlayTypes[cptr->Overlay]->IsWall) {
			return(false);
		}
		if ((cptr->Flag.Occupy.Building || cptr->Flag.Occupy.Monolith || cptr->Flag.Occupy.Vehicle) || LEVEL_LEPTON_H * cptr->Height - Get_Coord().Z > 2 * LEVEL_LEPTON_H) {
			return(false);
		}
	}
	return(true);
}

// FUNCTION: GAMEMD 0x004261D0
void AnimClass::Post_Load_Game(void)
{
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass * anim = Anims[i];
		if (anim->Type->IsAnimatedTiberium) {
			CellClass * cptr = &Map[anim->Get_Coord()];
			TiberiumType tib = cptr->Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE) {
				TiberiumClass * tptr = Tiberiums[tib];
				if (tptr != NULL) {
					anim->AlternativeDrawer = ColorSchemes[tptr->Color]->Converter;
				}
			}
		}
	}
}

// FUNCTION: GAMEMD 0x00426270
void AnimClass::Set_Occupy_Bit(Coord const & coord)
{
	int spot_index = CellClass::Spot_Index(coord);
	CellClass & cell = Map[coord];
	if (Map.Get_Height_GL(coord) + BRIDGE_LEPTON_HEIGHT <= coord.Z && cell.IsUnderBridge) {
		cell.BridgeFlag.Composite |= (1 << spot_index);
		cell.BridgeInfType = ((AbstractClass *)this)->Owner();
	} else {
		cell.Flag.Composite |= (1 << spot_index);
		cell.InfType = ((AbstractClass *)this)->Owner();
	}
}

// FUNCTION: GAMEMD 0x00426300
void AnimClass::Clear_Occupy_Bit(Coord const & coord)
{
	int spot_index = CellClass::Spot_Index(coord);
	CellClass & cell = Map[coord];
	int height = Map.Get_Height_GL(coord);

	if (height + BRIDGE_LEPTON_HEIGHT <= coord.Z) {
		cell.BridgeFlag.Composite &= ~(1 << spot_index);
		if (!(cell.BridgeFlag.Composite & 0x1C)) {
			cell.BridgeInfType = HOUSE_NONE;
		}
	} else {
		cell.Flag.Composite &= ~(1 << spot_index);
		if (!(cell.Flag.Composite & 0x1C)) {
			cell.InfType = HOUSE_NONE;
		}
	}
}

// FUNCTION: GAMEMD 0x00426390
// ObjectClass::Is_Players_Army

// FUNCTION: GAMEMD 0x004263A0
// ObjectClass::Visual_Character

// FUNCTION: GAMEMD 0x004263B0
// ObjectClass::Considered_Vehicle

// FUNCTION: GAMEMD 0x004263C0
// ObjectClass::Full_Name

// FUNCTION: GAMEMD 0x004263D0
// ObjectClass::Fire_Coord

// FUNCTION: GAMEMD 0x00426410
// ObjectClass::Occupies_Cells

// FUNCTION: GAMEMD 0x00426420
// ObjectClass::IsDisguised

// FUNCTION: GAMEMD 0x00426430
// ObjectClass::IsDisguisedAs

// TEMPLATE: GAMEMD 0x00426440
// ?Draw_Pre_Render@ObjectClass@@UBEXABVPoint2D@@ABV?$TRect@H@@@Z

// TEMPLATE: GAMEMD 0x00426450
// ?Draw_Post_Render@ObjectClass@@UBEXABVPoint2D@@ABV?$TRect@H@@@Z

// FUNCTION: GAMEMD 0x00426460
// ObjectClass::IronCurtain

// FUNCTION: GAMEMD 0x00426470
// ObjectClass::StopAirstrikeTimer

// FUNCTION: GAMEMD 0x00426480
// ObjectClass::StartAirstrikeTimer

// FUNCTION: GAMEMD 0x00426490
// ObjectClass::IsIronCurtained

// FUNCTION: GAMEMD 0x004264A0
// ObjectClass::Destroy

// FUNCTION: GAMEMD 0x004264B0
// ObjectClass::Per_Cell_Process

// FUNCTION: GAMEMD 0x004264C0
// ObjectClass::Can_Enter_Cell

// FUNCTION: GAMEMD 0x004264D0
// ObjectClass::Can_Reach

// FUNCTION: GAMEMD 0x004264E0
// ObjectClass::IsBeingWarpedOut

// FUNCTION: GAMEMD 0x004264F0
// ObjectClass::IsWarpingIn

// FUNCTION: GAMEMD 0x00426500
// ObjectClass::IsWarpingSomethingOut

// FUNCTION: GAMEMD 0x00426510
// ObjectClass::IsNotWarping

// FUNCTION: GAMEMD 0x00426520
// ObjectClass::GetRemapColour

// FUNCTION: GAMEMD 0x00426530
// AnimClass::Fetch_Object_Size

// FUNCTION: GAMEMD 0x00426540
// AnimClass::GetClassID

// FUNCTION: GAMEMD 0x00426580
// AnimClass::Fetch_RTTI

// SYNTHETIC: GAMEMD 0x00426590
// ??_GAnimClass@@UAEPAXI@Z

// FUNCTION: GAMEMD 0x004265B0
// DirType::Direction

// TEMPLATE: GAMEMD 0x00426620
// ??0?$CDTimerClass@VFrameTimerClass@@@@QAE@ABVNoInitClass@@@Z

// TEMPLATE: GAMEMD 0x00426630
// ??B?$CDTimerClass@VFrameTimerClass@@@@QBEHXZ
