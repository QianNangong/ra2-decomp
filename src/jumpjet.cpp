// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "game_edition.h"
#include "savefields.h"
#include "geometry.h"
#include "jumpjet.h"
#include "shadow_plane.h"
#include "tactical.h"
#include "fire.hh"
#include "movement.h"
#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "inline.h"
#include "ion.h"
#include "mouse.h"
#include "rules.h"
#include "infantry.h"
#include "unit.h"
#include "unittype.h"
#include "layer.hh"
#include <new.h>
#include "ccrand.h"
#include <math.h>
#include "slavemgr.h"
#include "cast.h"
#include "ra2enums.h"
#include "noticeid.hh"

// SYNTHETIC: GAMEMD 0x0054AA30 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x0054AA60 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x0054AA80 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x0054AAA0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x0054AAC0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x0054AAE0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x0054AB00 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x0054AB40 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x0054AB70 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x0054ABA0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x0054ABD0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x0054ABE0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x0054AC00 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x0054AC20 SYMBOL
// _$E52


// FUNCTION: GAMEMD 0x0054AC40
JumpjetLocomotionClass::JumpjetLocomotionClass(void) :
	BASECLASS(),
	HeadToCoord(COORD_NONE),
	IsMoving(false),
	CurrentState(GROUNDED),
	Facing(Rule->JumpjetTurnRate),
	CurrentSpeed(0.0),
	TargetSpeed(0.0),
	FlightLevel(0),
	CurrentWobble(0.0),
	IsLanding(false),
	IsPiggyReady(false),
	Piggybacker(NULL)
{
	Facing.Set_Desired(DIR_E);
	Facing.Set(DIR_E);
}

// FUNCTION: GAMEMD 0x0054AD00
JumpjetLocomotionClass::~JumpjetLocomotionClass(void)
{
}

// FUNCTION: GAMEMD 0x0054AD30
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::Link_To_Object(void * object)
{
	FootClass * foot = (FootClass *)object;
	TurnRate = foot->TClass->JumpjetTurnRate;
	Speed = foot->TClass->JumpjetSpeed;
	Climb = foot->TClass->JumpjetClimb;
	Crash = foot->TClass->JumpjetCrash;
	int height = foot->TClass->JumpjetHeight;
	Height = MAX(height, LEVEL_LEPTON_H * 2);
	Accel = foot->TClass->JumpjetAccel;
	Wobbles = foot->TClass->JumpjetWobbles;
	Deviation = foot->TClass->JumpjetDeviation;
	NoWobbles = foot->TClass->JumpjetNoWobbles;
	Facing.Set_ROT(TurnRate);
	const HRESULT result = BASECLASS::Link_To_Object(object);
	if (SUCCEEDED(result)) {
		foot->PrimaryFacing.Set_ROT(TurnRate);
		Unlimbo();
	}
	return result;
}

// FUNCTION: GAMEMD 0x0054AE50
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Is_Moving(void)
{
	return(IsMoving);
}

// FUNCTION: GAMEMD 0x0054AE60
CoordStruct STDMETHODCALLTYPE JumpjetLocomotionClass::Destination(void)
{
	if (Is_Moving()) {
		return(HeadToCoord);
	} else {
		return(COORD_NONE);
	}
}

// FUNCTION: GAMEMD 0x0054AEC0
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Process(void)
{
	if (CurrentState == UNKNOWN) return false;
	LayerType layer = In_Which_Layer();
	if (Is_Moving() || Is_Moving_Now() || LinkedTo->IsRocking) {
		Movement_AI();
		if (!LinkedTo->IsActive) return false;
		if (LinkedTo->House->IonSensitivesShouldBeOffline()) {
			if (CurrentState != GROUNDED && CurrentState != CRASHING) LinkedTo->Crash(NULL);
		}
		if (LinkedTo->IsRocking && CurrentState != CRASHING && CurrentState != UNKNOWN &&
			(LinkedTo->Get_Height_AGL() > 0 || LinkedTo->Strength <= 0)) {
			Coord position = LinkedTo->Center_Coord();
			FootClass * moving = LinkedTo;
			Coord center = Map[moving->Center_Coord().As_Cell()].Center_Coord();
			if (!LinkedTo->IsAttackedByLocomotor || LinkedTo->Strength <= 0
				|| (position.X == center.X && position.Y == center.Y)) {
				FlightLevel = -5;
				CurrentState = CRASHING;
				if (LinkedTo->Fetch_RTTI() == RTTI_INFANTRY) ((InfantryClass *)LinkedTo)->Do_Action(DO_AIR_DEATH_START, false, false);
			} else HeadToCoord = center;
		}
		switch (CurrentState) {
		case GROUNDED: Process_Grounded(); break;
		case ASCENDING: Process_Ascent(); break;
		case HOVERING: Process_Hover(); break;
		case CRUISING: Process_Cruise(); break;
		case DESCENDING: Process_Descent(); break;
		case CRASHING: Process_Crashing(); break;
		case UNKNOWN: goto done;
		}
done:
		if (!LinkedTo->IsActive || LinkedTo->IsInLimbo) return false;
		if (LinkedTo->IsSelected && LinkedTo->House != PlayerPtr) {
			if (Map.Is_Shrouded(LinkedTo->PositionCoord) || (Scen->Special.IsFogOfWar && Map.Is_Fogged(LinkedTo->PositionCoord))) LinkedTo->Unselect();
		}
		if (!LinkedTo->IsDiscoveredByPlayer && LinkedTo->House != PlayerPtr) {
			if (!Map.Is_Shrouded(LinkedTo->PositionCoord)) LinkedTo->Revealed(PlayerPtr);
		}
	}
	if (LinkedTo->IsActive && In_Which_Layer() != layer) Map.Submit(LinkedTo);
	return false;
}

// FUNCTION: GAMEMD 0x0054B1C0
void STDMETHODCALLTYPE JumpjetLocomotionClass::Move_To(CoordStruct to)
{
	if (HeadToCoord != COORD_NONE && CurrentState != GROUNDED && IsLanding) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		IsLanding = false;
	}

	HeadToCoord = to;

	if ((Coord)to != COORD_NONE) {
		Cell cell;
		if (LinkedTo->RTTI == RTTI_UNIT && !((UnitClass *)LinkedTo)->Class->BalloonHover) {
			cell = Map.Nearby_Location(((Coord&)to).As_Cell(), SPEED_HOVER, -1, MZONE_FLYER, false, Point2D(1, 1), false, false, false, false);
		} else {
			cell = Map.Nearby_Location(((Coord&)to).As_Cell(), SPEED_HOVER, -1, MZONE_FLYER, Map[to].IsUnderBridge);
		}
		Coord free = Closest_Free_Spot(Coord(cell, 0));
		if (free != COORD_NONE) {
			if (LinkedTo->RTTI != RTTI_UNIT || (!LinkedTo->TClass->BalloonHover && LinkedTo->MissionQueue != MISSION_ENTER && LinkedTo->Get_Mission() != MISSION_ENTER)) {
				HeadToCoord = free;
			}
			if (!LinkedTo->IsAttackedByLocomotor && LinkedTo->MissionQueue != MISSION_ENTER && LinkedTo->Get_Mission() != MISSION_ENTER) {
				LinkedTo->NavCom = &Map[HeadToCoord];
			}
			IsMoving = true;
			if (CurrentState == DESCENDING) {
				CurrentState = ASCENDING;
				FlightLevel = Height;
				LinkedTo->InAir = false;
				if (LinkedTo->Get_Mission() == MISSION_UNLOAD) {
					LinkedTo->QueueMission(MISSION_GUARD, true);
					LinkedTo->IsMissionUnloadStandby = true;
					if (LinkedTo->Ready_To_Commence()) {
						LinkedTo->Commence();
					}
				}
			}
		}
	} else {
		IsMoving = false;
	}
}

// FUNCTION: GAMEMD 0x0054B4D0
void STDMETHODCALLTYPE JumpjetLocomotionClass::Stop_Moving(void)
{
	if (!ScenarioInit && IsMoving) {
		if (HeadToCoord != COORD_NONE && CurrentState != GROUNDED && IsLanding) {
			LinkedTo->Clear_Occupy_Bit(HeadToCoord);
			IsLanding = false;
		}
		Coord position = LinkedTo->Position;
		Cell cell = position.As_Cell();
		Cell nearby;
		nearby = Map.Nearby_Location(Cell(cell), LinkedTo->TClass->Speed, -1, LinkedTo->TClass->MZone, false, Point2D(1, 1), false, false, false, true);
		if (nearby != CELL_NONE) {
			Coord nearby_coord = nearby.As_Coord();
			nearby_coord.Z = Map.Get_Height_GL(nearby_coord);
			if (Map[nearby].IsUnderBridge) {
				nearby_coord.Z += BRIDGE_LEPTON_HEIGHT;
			}
			Move_To(nearby_coord);
		} else {
			if (LinkedTo->Strength > 0) {
				LinkedTo->Take_Damage(LinkedTo->Strength, 0, Rule->C4Warhead, NULL, true, true);
				HeadToCoord = COORD_NONE;
			}
		}
	}
}

// FUNCTION: GAMEMD 0x0054B6E0
void STDMETHODCALLTYPE JumpjetLocomotionClass::Do_Turn(DirStruct coord)
{
	// Flying direction belongs to the locomotor. In cruise it must continue
	// following the route even when a target asks the unit to turn.
	if (CurrentState == CRUISING || CurrentState == CRASHING) return;
	Facing.Set_Desired(coord);
	LinkedTo->PrimaryFacing.Set_Desired(coord);
}

void STDMETHODCALLTYPE JumpjetLocomotionClass::Unlimbo()
{
	Facing.Set(LinkedTo->PrimaryFacing.Current());
	Facing.Set_Desired(LinkedTo->PrimaryFacing.Desired());
}

FireErrorType STDMETHODCALLTYPE JumpjetLocomotionClass::Can_Fire()
{
	if (CurrentState == CRASHING || CurrentState == UNKNOWN || LinkedTo->IsRocking) return FIRE_CANT;
	return BASECLASS::Can_Fire();
}

// FUNCTION: GAMEMD 0x0054B710
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_JumpjetLocomotion;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x0054B750
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::Load(IStream * stream)
{
	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		bool haspiggy = false;
		if (FAILED(save::Read(stream, haspiggy))) return STG_E_READFAULT;

		if (haspiggy) {
			result = save::LoadObject(stream, IID_ILocomotion, (void**)&Piggybacker);
		}
	}
	return(result);
}

// FUNCTION: GAMEMD 0x0054B7E0
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::Save(IStream * stream, BOOL cleardirty)
{
	HRESULT result = BASECLASS::Save(stream, cleardirty);
	if (SUCCEEDED(result)) {
		bool haspiggy;
		if (Piggybacker != NULL) {
			haspiggy = true;
			if (FAILED(save::Write(stream, haspiggy))) return STG_E_WRITEFAULT;
			IPersistStreamPtr ptr(Piggybacker);
			result = save::SaveObject(stream, ptr);
		} else {
			haspiggy = false;
			if (FAILED(save::Write(stream, haspiggy))) return STG_E_WRITEFAULT;
		}
	}
	return(result);
}

// FUNCTION: GAMEMD 0x0054B8D0
LayerType STDMETHODCALLTYPE JumpjetLocomotionClass::In_Which_Layer(void)
{
	int height = LinkedTo->HeightAGL;
	if (!LinkedTo->IsOnBridge) {
		if (Map[LinkedTo->Get_Coord()].IsUnderBridge && height >= BRIDGE_LEPTON_HEIGHT && !LinkedTo->IsFalling) {
			height -= BRIDGE_LEPTON_HEIGHT;
		}
	}

	if (!LinkedTo->In_Air()) {
		return(LAYER_GROUND);
	}
	if (height == 0) {
		return(LAYER_GROUND);
	}
	int layer = LAYER_AIR;
	layer += (height >= Height);
	return((LayerType)layer);
}

// FUNCTION: GAMEMD 0x0054B980
void JumpjetLocomotionClass::Process_Grounded(void)
{
	if (Is_Moving()) {
		LinkedTo->Set_Speed(1.0);
		Facing.Set(LinkedTo->PrimaryFacing.Current());
		CurrentSpeed = 0;
		TargetSpeed = 0;
		FlightLevel = Height;
		if (!LinkedTo->House->IonSensitivesShouldBeOffline()) {
			if (LinkedTo->GetLastFlightMapCoords() == CELL_NONE) {
				AircraftTracker.Add(LinkedTo);
			}
			CurrentState = ASCENDING;
		}
	}
}

static void Face_Destination(FacingClass & facing, Coord const & from, Coord const & dest)
{
	// A purely vertical move has no heading. Keep the last order on arrival.
	if (from.X != dest.X || from.Y != dest.Y) {
		facing.Set_Desired(DirType(fastmath::atan2(double(from.Y) - dest.Y, double(dest.X) - from.X)));
	}
}

// FUNCTION: GAMEMD 0x0054BA30
void JumpjetLocomotionClass::Process_Ascent(void)
{
	int height = LinkedTo->HeightAGL;
	if (!LinkedTo->IsOnBridge) {
		if (Map[LinkedTo->Get_Coord()].IsUnderBridge && height >= BRIDGE_LEPTON_HEIGHT) {
			height -= BRIDGE_LEPTON_HEIGHT;
		}
	}

	Cell cell = LinkedTo->Get_Cell();
	if (cell != LinkedTo->LastFlightMapCoords) {
		AircraftTracker.Update(LinkedTo, LinkedTo->LastFlightMapCoords, cell);
	}

	if (height >= FlightLevel) {
		if (AircraftTracker.IsJumpjet(LinkedTo)) {
			FacingType face = Random_Pick(FACING_N, FACING_NW);
			LinkedTo->Assign_Destination(&Map[cell].Adjacent_Cell(face), true);
			bool down = LinkedTo->IsDown;
			LinkedTo->Mark(MARK_UP);
			LinkedTo->IsDown = down;
			CurrentState = CRUISING;
			return;
		} else {
			LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(LinkedTo);
			bool down = LinkedTo->IsDown;
			LinkedTo->Mark(MARK_UP);
			LinkedTo->IsDown = down;
			CurrentState = HOVERING;
			return;
		}
	}

	int limit;
	if (LinkedTo->Fetch_RTTI() == RTTI_UNIT && LinkedTo->TClass->BalloonHover) {
		limit = FlightLevel / 2;
	} else {
		limit = FlightLevel / 4;
	}
	if (height > limit) {
		TargetSpeed = Speed;
		Face_Destination(Facing, LinkedTo->PositionCoord, HeadToCoord);

		TechnoClass * contact = LinkedTo->Radio_Link(0);
		if (contact != NULL && contact->Fetch_RTTI() == RTTI_BUILDING) {
			BuildingTypeClass * btype = ((BuildingClass *)contact)->Class;
			if (btype->IsWeaponsFactory || btype->IsGDIBarracks || btype->IsNODBarracks || btype->IsYuriBarracks) {
				LinkedTo->Handle_Notification(NOTICE_LEFT_FACTORY, 0);
			}
		}

		if (cell == HeadToCoord.As_Cell() && !LinkedTo->TClass->BalloonHover) {
			FlightLevel = LinkedTo->HeightAGL;
			bool down = LinkedTo->IsDown;
			LinkedTo->Mark(MARK_UP);
			CurrentState = CRUISING;
			LinkedTo->IsDown = down;
		}
	}
}

// FUNCTION: GAMEMD 0x0054BD30
void JumpjetLocomotionClass::Process_Hover(void)
{
	if (Is_Moving()) {
		Coord headto = HeadToCoord;
		Coord position = LinkedTo->PositionCoord;
		if (Point2D(headto) == Point2D(position)) {
			if (LinkedTo->TarCom == NULL) {
				FootClass * foot = LinkedTo;
				if (foot->Fetch_RTTI() == RTTI_UNIT && static_cast<UnitClass *>(foot)->Class->IsSimpleDeployer &&
					foot->Techno_Type_Class()->DeployToLand && !LinkedTo->IsAttackedByLocomotor) {
					if (!foot->InAir) {
						FlightLevel = Height;
						bool down = LinkedTo->IsDown;
						LinkedTo->Mark(MARK_UP);
						LinkedTo->IsDown = down;
						CurrentState = HOVERING;
					} else {
						if (LinkedTo->Get_Cell_Ptr()->Jumpjet == LinkedTo) {
							LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(NULL);
						}
						CurrentState = DESCENDING;
					}
				} else if (LinkedTo->Techno_Type_Class()->BalloonHover) {
					bool down = LinkedTo->IsDown;
					LinkedTo->Mark(MARK_UP);
					LinkedTo->IsDown = down;
					CurrentState = HOVERING;
				} else {
					if (LinkedTo->Get_Cell_Ptr()->Jumpjet == LinkedTo) {
						LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(NULL);
					}
					CurrentState = DESCENDING;
				}
				LinkedTo->Next_Planning_Node();
			}
		} else {
			Face_Destination(Facing, LinkedTo->PositionCoord, HeadToCoord);
			if (LinkedTo->Get_Cell_Ptr()->Jumpjet == NULL && Map[LinkedTo->LastFlightMapCoords].Jumpjet == LinkedTo) {
				Map[LinkedTo->LastFlightMapCoords].TryAssignJumpjet(NULL);
			}
			LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(NULL);
			bool down = LinkedTo->IsDown;
			LinkedTo->Mark(MARK_UP);
			LinkedTo->IsDown = down;
			CurrentState = CRUISING;
		}
	}
}

// FUNCTION: GAMEMD 0x0054BFF0
void JumpjetLocomotionClass::Process_Cruise(void)
{
	Coord position = LinkedTo->PositionCoord;

	Cell cell = LinkedTo->Get_Cell();
	if (cell != LinkedTo->LastFlightMapCoords) {
		AircraftTracker.Update(LinkedTo, LinkedTo->LastFlightMapCoords, cell);
	}

	Face_Destination(Facing, position, HeadToCoord);
	DirType turn = Facing.Difference();
	bool balloon = LinkedTo->Techno_Type_Class()->BalloonHover;

	int distance = Point2D(position).Distance_To(Point2D(HeadToCoord));

	FootClass * foot = LinkedTo;
	UnitClass * unit;
	if (foot == NULL) {
		unit = NULL;
	} else {
		unit = (foot->Fetch_RTTI() == RTTI_UNIT) ? (UnitClass *)foot : NULL;
	}

	if (distance < 20) {
		CurrentSpeed = 0;
		TargetSpeed = 0;
		position.X = HeadToCoord.X;
		position.Y = HeadToCoord.Y;
		bool down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->Set_Coord(position);
		LinkedTo->IsDown = down;
		if (LinkedTo->IsAttackedByLocomotor) {
			FlightLevel = 0;
			if (LinkedTo->LocomotorSource != NULL) {
				LinkedTo->LocomotorSource->ReleaseLocomotor(true);
			}
			CurrentState = DESCENDING;
		} else if (LinkedTo->TarCom == NULL && !balloon) {
			if (unit != NULL && unit->Class->IsSimpleDeployer && unit->Techno_Type_Class()->DeployToLand && !LinkedTo->IsAttackedByLocomotor) {
				if (AircraftTracker.IsJumpjet(LinkedTo)) {
					FacingType face = Random_Pick(FACING_N, FACING_NW);
					LinkedTo->Assign_Destination(&Map[cell].Adjacent_Cell(face), true);
					LinkedTo->Next_Planning_Node();
				} else {
					LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(LinkedTo);
					FlightLevel = Height;
					bool d = LinkedTo->IsDown;
					LinkedTo->Mark(MARK_UP);
					LinkedTo->IsDown = d;
					CurrentState = HOVERING;
					LinkedTo->Next_Planning_Node();
				}
			} else {
				FlightLevel = 0;
				CurrentState = DESCENDING;
				LinkedTo->Next_Planning_Node();
			}
		} else {
			if (AircraftTracker.IsJumpjet(LinkedTo)) {
				FacingType face = Random_Pick(FACING_N, FACING_NW);
				LinkedTo->Assign_Destination(&Map[cell].Adjacent_Cell(face), true);
			} else {
				LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(LinkedTo);
				bool d = LinkedTo->IsDown;
				LinkedTo->Mark(MARK_UP);
				LinkedTo->IsDown = d;
				CurrentState = HOVERING;
			}
		}
	} else if (distance < Speed) {
		TargetSpeed = MAX(1, Speed / 8);
		if (LinkedTo->TarCom == NULL) {
			FlightLevel = Height / 2;
		}
	} else if (distance < Speed * 2) {
		TargetSpeed = MAX(1, Speed / 4);
		if (LinkedTo->TarCom == NULL) {
			FlightLevel = Height / 2;
		}
		if (turn.As_Dir256() > TurnRate) {
			TargetSpeed = Speed / 10;
			if (TargetSpeed < 1.0) {
				TargetSpeed = 1.0;
			}
		}
	} else if (TurnRate > 0 && distance < Speed * 50 / TurnRate) {
		TargetSpeed = MAX(1, Speed / 2);
		if (LinkedTo->TarCom == NULL) {
			FlightLevel = Height * 0.75;
		}
		if (turn.As_Dir256() > TurnRate * 5) {
			TargetSpeed = Speed / 5;
			if (TargetSpeed < 1.0) {
				TargetSpeed = 1.0;
			}
		}
	} else {
		TargetSpeed = Speed;
		FlightLevel = Height;
	}

	CellClass * dest = &Map[HeadToCoord];
	if (balloon || dest->Land_Type() == LAND_WATER || dest->Land_Type() == LAND_BEACH || (unit != NULL && unit->Techno_Type_Class()->DeployToLand)) {
		FlightLevel = Height;
	}
}

// FUNCTION: GAMEMD 0x0054C550
void JumpjetLocomotionClass::Process_Descent(void)
{
	CellClass * cellptr = &Map[HeadToCoord];

	if (!LinkedTo->IsAttackedByLocomotor) {
		if ((cellptr->Land_Type() == LAND_WATER || cellptr->Land_Type() == LAND_BEACH) && LinkedTo->MissionQueue != MISSION_ENTER && LinkedTo->Get_Mission() != MISSION_ENTER) {
			if (AircraftTracker.IsJumpjet(LinkedTo)) {
				FacingType face = Random_Pick(FACING_N, FACING_NW);
				LinkedTo->Assign_Destination(&LinkedTo->Get_Cell_Ptr()->Adjacent_Cell(face), true);
				bool down = LinkedTo->IsDown;
				LinkedTo->Mark(MARK_UP);
				LinkedTo->IsDown = down;
				CurrentState = CRUISING;
				return;
			} else {
				LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(LinkedTo);
				bool down = LinkedTo->IsDown;
				LinkedTo->Mark(MARK_UP);
				LinkedTo->IsDown = down;
				CurrentState = HOVERING;
				FlightLevel = Height;
				return;
			}
		}

		MoveType move = LinkedTo->Can_Enter_Cell(cellptr, FACING_NONE, -1, NULL, true);
		int spot = CellClass::Spot_Index(HeadToCoord);
		bool landing = cellptr->Is_Spot_Free(spot, cellptr->IsUnderBridge) || IsLanding;
		if (LinkedTo->Fetch_RTTI() == RTTI_UNIT && spot == 0) {
			landing = true;
		}

		if (LinkedTo->MissionQueue != MISSION_ENTER && LinkedTo->Get_Mission() != MISSION_ENTER) {
			if (!landing || !(Map[HeadToCoord].IsUnderBridge || move <= MOVE_MOVING_BLOCK && (move != MOVE_MOVING_BLOCK || IsLanding))) {
				Stop_Moving();
				return;
			}
			if (!IsLanding) {
				IsLanding = true;
				LinkedTo->Set_Occupy_Bit(HeadToCoord);
			}
		}
	}

	FootClass * foot = LinkedTo;
	if (foot != NULL && foot->Fetch_RTTI() == RTTI_UNIT && ((UnitClass *)foot)->Class->IsSimpleDeployer && !LinkedTo->IsAttackedByLocomotor) {
		if (Facing.Current() != DirType((Dir256)Rule->DeployDir)) {
			Facing.Set_Desired(DirType((Dir256)Rule->DeployDir));
		}
	}

	FlightLevel = 0;

	int height = LinkedTo->HeightAGL;
	if (!LinkedTo->IsOnBridge) {
		if (Map[LinkedTo->Get_Coord()].IsUnderBridge && height >= BRIDGE_LEPTON_HEIGHT) {
			height -= BRIDGE_LEPTON_HEIGHT;
		}
	}

	if (height == 0) {
		LinkedTo->Set_Speed(0.0);
		LinkedTo->Mark(MARK_UP);
		if (!LinkedTo->IsAttackedByLocomotor) {
			LinkedTo->Set_Coord(HeadToCoord);
		}

		Coord position = LinkedTo->PositionCoord;
		if (position.Z > Map.Get_Height_GL(LinkedTo->PositionCoord)) {
			if (Map[LinkedTo->Get_Coord()].IsUnderBridge) {
				LinkedTo->IsOnBridge = true;
			}
		}

		LinkedTo->Mark(MARK_DOWN);
		HeadToCoord = COORD_NONE;
		IsMoving = false;
		LinkedTo->Per_Cell_Process(PCP_END);
		LinkedTo->Assign_Destination(NULL, true);

		if (LinkedTo->IsActive && !LinkedTo->IsInLimbo && !LinkedTo->IsFalling) {
			LinkedTo->RemoveSight(false, false, false, NULL);
			if (LinkedTo->IsActive) {
				LinkedTo->UpdateSight(false, false, false, NULL, 0);
			}
			if (LinkedTo->IsActive) {
				Map.RevealArea3(LinkedTo->PositionCoord, LinkedTo->LastSightRange - 3, LinkedTo->LastSightRange + 3, false);
			}

			if (LinkedTo->Get_Cell_Ptr()->Jumpjet == LinkedTo) {
				LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(NULL);
			}
			AircraftTracker.Remove(LinkedTo);
			CurrentState = GROUNDED;
			LinkedTo->Get_Cell_Ptr()->Goodie_Check(LinkedTo);
			LinkedTo->IsLetGoByLocomotor = true;
			LinkedTo->IsBeingManipulated = false;
			LinkedTo->IsRocking = false;
			IsLanding = false;

			if (LinkedTo != NULL && LinkedTo->Fetch_RTTI() == RTTI_UNIT) {
				foot = LinkedTo;
				UnitClass * unit;
				if (foot == NULL) {
					unit = NULL;
				} else {
					unit = (foot->Fetch_RTTI() == RTTI_UNIT) ? (UnitClass *)foot : NULL;
				}
				if (unit->Techno_Type_Class()->DeployToLand) {
					LinkedTo->InAir = false;
				}
			}
		}
	}
}

// FUNCTION: GAMEMD 0x0054CA90
void JumpjetLocomotionClass::Process_Crashing(void)
{
	Coord coord = LinkedTo->Position;
	int oldz = LinkedTo->PositionCoord.Z;

	if (LinkedTo->IsAttackedByLocomotor) {
		CurrentSpeed = 0;
		TargetSpeed = 0;
		coord.Z -= Crash;
		Crash += 1.0f;
	} else {
		coord.Z -= Crash;
		Facing.Set_Desired(Facing.Current() + DirType((Dir256)0x2D));
	}

	const bool inside = Map.In_Radar(coord.As_Cell());
	const int bridge_height = inside ? Map.Get_Height_GL(coord) + BRIDGE_LEPTON_HEIGHT : 0;
	const bool hit_bridge = inside && Map[coord].IsUnderBridge && oldz >= bridge_height && coord.Z < bridge_height;

	if (inside) {
		Map.Remove(LinkedTo);
		LinkedTo->Mark(MARK_UP);
		LinkedTo->Set_Coord(coord);
		LinkedTo->Mark(MARK_DOWN);
		Map.Submit(LinkedTo);
	}

	bool destroyed = !inside || LinkedTo->Strength <= 0;
	if (inside && (LinkedTo->HeightAGL <= 0 || hit_bridge)) {
		if (LinkedTo->IsBeingManipulated && !destroyed) {
			// Each layer has its own chain. Removing a crushed occupant can
			// detach its Next link, so keep the successor before dealing damage.
			CellClass & cell = Map[coord];
			for (ObjectClass * next = cell.Cell_Occupier(hit_bridge); next;) {
				ObjectClass * victim = next;
				next = victim->Next;
				if (victim == LinkedTo || !victim->IsActive || victim->IsInLimbo) continue;

				switch (victim->RTTI) {
					case RTTI_UNIT:
					case RTTI_BUILDING:
					case RTTI_AIRCRAFT:
						destroyed = true;
						break;
					case RTTI_INFANTRY:
						VocClass::PlayAt(victim->Class_Of()->CrushSound, victim->Get_Coord());
						if (LinkedTo->BeingManipulatedBy) {
							victim->Record_The_Kill(LinkedTo->BeingManipulatedBy);
						} else if (LinkedTo->ChronoWarpedByHouse) {
							victim->Record_House_Kill(LinkedTo->ChronoWarpedByHouse);
						} else {
							victim->Record_The_Kill(LinkedTo);
						}
						victim->Mark(MARK_UP);
						victim->Limbo();
						victim->Delete_Me();
						break;
					case RTTI_TERRAIN:
						if (!victim->Class_Of()->IsImmune) {
							TechnoClass * source = LinkedTo->BeingManipulatedBy;
							HouseClass * owner = source ? source->House : LinkedTo->ChronoWarpedByHouse;
							int damage = victim->Strength;
							victim->Take_Damage(damage, 0, Rule->CrushWarhead, source ? source : LinkedTo,
								true, false, owner ? owner : LinkedTo->House);
						}
						break;
					default:
						break;
				}
				if (!LinkedTo->IsActive || LinkedTo->IsInLimbo) return;
			}

			if (!destroyed) {
				CellClass * cellptr = &Map[LinkedTo->Get_Coord()];
				bool water = cellptr->Land_Type() == LAND_WATER && !hit_bridge;
				bool beach = cellptr->Land_Type() == LAND_BEACH && !hit_bridge;
				MoveType move = LinkedTo->Can_Enter_Cell(cellptr, FACING_NONE, -1, NULL, true);
				if (LinkedTo != NULL && LinkedTo->RTTI == RTTI_AIRCRAFT && !cellptr->Is_Clear_To_Move(SPEED_WHEEL, true, true, -1, MZONE_NORMAL, -1, true)) {
					move = MOVE_NO;
				}

				if ((LinkedTo->Techno_Type_Class()->JumpJet && !cellptr->Is_Clear_To_Move(SPEED_WHEEL, true, true, -1, MZONE_NORMAL, -1, true)) || move != MOVE_OK) {
					if (water) {
						LinkedTo->IsSinking = true;
						LinkedTo->Stun();
						if (LinkedTo->SlaveManager != NULL) {
							LinkedTo->SlaveManager->Killed(LinkedTo->BeingManipulatedBy);
							delete LinkedTo->SlaveManager;
							LinkedTo->SlaveManager = NULL;
						}
						if (LinkedTo->BeingManipulatedBy != NULL) {
							LinkedTo->Record_The_Kill(LinkedTo->BeingManipulatedBy);
						} else if (LinkedTo->ChronoWarpedByHouse != NULL) {
							LinkedTo->Record_House_Kill(LinkedTo->ChronoWarpedByHouse);
						}
					} else {
						destroyed = true;
					}
				} else if (!water && (LinkedTo->TClass->Speed == SPEED_FLOAT
					|| (LinkedTo->TClass->Speed == SPEED_CREEP && !beach))) {
					// The TibSun header names RA2's FloatBeach speed type SPEED_CREEP.
					destroyed = true;
				} else {
					if (LinkedTo->Get_Cell_Ptr()->Jumpjet == LinkedTo) {
						LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(NULL);
					}
					CurrentState = DESCENDING;
					LinkedTo->Assign_Destination(NULL, true);
				}
			}

			if (LinkedTo != NULL && LinkedTo->HeightAGL > 0 && !hit_bridge) {
				if (!LinkedTo->IsAttackedByLocomotor || destroyed) {
					LinkedTo->BeingManipulatedBy = NULL;
					LinkedTo->ChronoWarpedByHouse = NULL;
				}
			} else if (hit_bridge && !destroyed) {
				LinkedTo->IsOnBridge = true;
			}
		}
	}

	if ((!inside || LinkedTo->HeightAGL <= 0 || hit_bridge) && (!LinkedTo->IsAttackedByLocomotor || destroyed)) {
		if (inside && LinkedTo->Get_Cell_Ptr()->Jumpjet == LinkedTo) {
			LinkedTo->Get_Cell_Ptr()->TryAssignJumpjet(NULL);
		}
		if (LinkedTo->TClass->SensorsSight) LinkedTo->RemoveSensorsAt(CELL_NONE);
		AircraftTracker.Remove(LinkedTo);
		CurrentState = UNKNOWN;
		TargetSpeed = 0;
		LinkedTo->Handle_Notification(NOTICE_JUMPJET_CRASHED, 0);
		if (LinkedTo != NULL) {
			LinkedTo->BeingManipulatedBy = NULL;
			LinkedTo->ChronoWarpedByHouse = NULL;
		}
	}
}

// FUNCTION: GAMEMD 0x0054D0C0
void JumpjetLocomotionClass::Process_Unknown(void)
{
}

// FUNCTION: GAMEMD 0x0054D0D0
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Is_Moving_Now(void)
{
	if (CurrentState != GROUNDED && CurrentState != HOVERING) {
		return(true);
	}
	return(false);
}

#include "infatype.h"

// FUNCTION: GAMEMD 0x0054D0F0
void JumpjetLocomotionClass::Movement_AI(void)
{
	bool need_to_mark = CurrentState != HOVERING && CurrentState != CRUISING;
	bool was_down = LinkedTo->IsDown;
	if (need_to_mark) LinkedTo->Mark(MARK_UP);
	else LinkedTo->IsDown = false;

	// Recompute from the immutable type rather than compounding crate and
	// veterancy modifiers each frame. A zero multiplier may be temporary.
	Speed = Movement::Step(LinkedTo->TClass->JumpjetSpeed, LinkedTo->Movement_Speed_Multiplier());
	CurrentSpeed = Movement::Jet_Speed(CurrentSpeed, TargetSpeed, Speed, Accel);
	bool at_destination = LinkedTo->Get_Cell() == HeadToCoord.As_Cell();
	if ((CurrentState == HOVERING || CurrentState == CRUISING) && !NoWobbles
		&& Movement::Powered(LinkedTo->Deactivated, LinkedTo->IsUnderEMP())) {
		CurrentWobble += DEG_TO_RAD(360) * Wobbles / 15.0;
	} else CurrentWobble = 0;

	int desired_height = fastmath::sin(CurrentWobble) * Deviation + FlightLevel;
	int height = LinkedTo->Height;
	int ground_height = Map.Get_Height_GL(LinkedTo->PositionCoord);
	if (Map[LinkedTo->Get_Coord()].IsUnderBridge && LinkedTo->PositionCoord.Z >= ground_height + BRIDGE_CELL_HEIGHT * LEVEL_LEPTON_H - Crash) {
		ground_height += BRIDGE_LEPTON_HEIGHT;
	}
	int height_diff = 0;
	if (CurrentState != DESCENDING && CurrentState != GROUNDED && (!at_destination || LinkedTo->TClass->BalloonHover)) {
		height_diff = height - Desired_Flight_Level();
	} else height_diff = height - ground_height;

	bool moved = false;
	// Process_Crashing applies the vertical fall. Avoid climbing over obstacles
	// or descending twice while the crash is in progress.
	if (CurrentState == CRASHING) desired_height = height_diff;
	if (height_diff < desired_height) {
		int height_agl = LinkedTo->HeightAGL;
		if (Map[LinkedTo->Get_Coord()].IsUnderBridge && !LinkedTo->IsOnBridge) {
			if (LinkedTo->PositionCoord.Z >= Map.Get_Height_GL(LinkedTo->PositionCoord) + BRIDGE_LEPTON_HEIGHT) height_agl -= BRIDGE_LEPTON_HEIGHT;
		}
		if (height_agl == 0) {
			LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
			LinkedTo->IsOnBridge = false;
		}
		if (height_diff + Climb > desired_height) height += desired_height - height_diff;
		else height += Climb;
		moved = true;
	} else if (height_diff > desired_height) {
		if (height_diff - Climb < desired_height) height += desired_height - height_diff;
		else height -= Climb;
		if (height <= ground_height) height = ground_height;
		height_diff = MAX(height_diff, 0);
		moved = true;
	}
	if (!LinkedTo->IsRocking && CurrentState != CRASHING && !at_destination) {
		if (height_diff < desired_height / 2) CurrentSpeed = 0;
	}
	LinkedTo->Set_Speed(Speed ? MIN(1.0, CurrentSpeed / Speed) : 0.0);
	if (moved) {
		LinkedTo->Height = height;
		if (need_to_mark) LinkedTo->Mark(MARK_UP);
	}
	Coord new_coord = Move_Coord(LinkedTo->PositionCoord, Facing.Current(), CurrentSpeed);
	LinkedTo->Set_Coord(new_coord);
	if (LinkedTo->TClass->SensorsSight && CurrentState != CRASHING && !LinkedTo->IsRocking) {
		LinkedTo->AddSensorsAt(new_coord.As_Cell());
	}
	if (!LinkedTo->IsAttackedByLocomotor) {
		if (LinkedTo != NULL && LinkedTo->Fetch_RTTI() == RTTI_INFANTRY
			&& As_Infantry(LinkedTo)->Class->JumpJetTurn
			&& CurrentState == HOVERING && LinkedTo->TarCom != NULL) {
			Facing.Set(LinkedTo->Direction(LinkedTo->TarCom));
		} else LinkedTo->PrimaryFacing.Set(Facing.Current());
	}
	if (need_to_mark) LinkedTo->Mark(MARK_DOWN);
	else LinkedTo->IsDown = was_down;
	if (Edition::IsRA2()) {
		auto *wall = Map[new_coord].Cell_Building();
		if (wall && wall->Class->IsFirestormWall && wall->House->FirestormDefenseActivated) {
			wall->Crossing_Firestorm(LinkedTo, true);
		}
	}
}

// FUNCTION: GAMEMD 0x0054D6D0
Coord JumpjetLocomotionClass::Closest_Free_Spot(Coord const & to) const
{
	Coord closest;
	if (LinkedTo != NULL && LinkedTo->Fetch_RTTI() == RTTI_UNIT) {
		closest = Map[to].Center_Coord();
		if (closest != COORD_NONE) {
			closest.Z = Map.Get_Height_GL(closest);
			if (Map[closest].IsUnderBridge) {
				closest.Z += BRIDGE_LEPTON_HEIGHT;
			}
		}
	} else {
		closest = Map.Closest_Free_Spot(to);
		if (closest != COORD_NONE) {
			closest.Z = Map.Get_Height_GL(closest);
			if (Map[closest].IsUnderBridge) {
				closest.Z += BRIDGE_LEPTON_HEIGHT;
			}
		}
	}
	return(closest);
}

// FUNCTION: GAMEMD 0x0054D820
int JumpjetLocomotionClass::Desired_Flight_Level(void) const
{
	Coord coord = LinkedTo->PositionCoord;

	int height = Map[coord].Occupier_Height();
	if (Map[coord].IsUnderBridge) {
		height += BRIDGE_LEPTON_HEIGHT;
	}

	if (CurrentSpeed > 0) {
		coord = Adjacent_Cell(coord, (FacingType)Facing.Current().As_Dir8());
		int adjacent_height = Map[coord].Occupier_Height();
		if (Map[coord].IsUnderBridge) {
			adjacent_height += BRIDGE_LEPTON_HEIGHT;
		}
		if (adjacent_height > height) {
			return(adjacent_height);
		}
		return((height + adjacent_height) / 2);
	}
	return(height);
}

// FUNCTION: GAMEMD 0x0054D930
void STDMETHODCALLTYPE JumpjetLocomotionClass::Mark_All_Occupation_Bits(int mark)
{
	if (mark == MARK_UP) {
		Coord headto = Head_To_Coord();
		if (headto != COORD_NONE && (CurrentState == GROUNDED || IsLanding)) {
			LinkedTo->Clear_Occupy_Bit(headto);
			IsLanding = false;
		}
	}
}

// FUNCTION: GAMEMD 0x0054D9B0
CoordStruct STDMETHODCALLTYPE JumpjetLocomotionClass::Head_To_Coord(void)
{
	if (CurrentState == GROUNDED) {
		return(LinkedTo->PositionCoord);
	} else {
		return(HeadToCoord);
	}
}

// FUNCTION: GAMEMD 0x0054DA00
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::Begin_Piggyback(ILocomotion * pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker == NULL) {
		Piggybacker = pointer;
		return(S_OK);
	}
	return(E_FAIL);
}

// FUNCTION: GAMEMD 0x0054DA50
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::End_Piggyback(ILocomotion ** pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (LinkedTo != NULL) {
		if (LinkedTo->IsAttackedByLocomotor || LinkedTo->IsLetGoByLocomotor) {
			LinkedTo->IsAttackedByLocomotor = false;
			LinkedTo->IsLetGoByLocomotor = false;
			if (!LinkedTo->House->IsHuman) {
				if (LinkedTo->Techno_Type_Class()->ResourceGatherer) {
					LinkedTo->QueueMission(MISSION_HARVEST, false);
				}
			}
		}
		LinkedTo->BeingManipulatedBy = NULL;
		LinkedTo->ChronoWarpedByHouse = NULL;
		LinkedTo->PrimaryFacing.Set_ROT(LinkedTo->TClass->ROT);
	}
	if (Piggybacker != NULL) {
		*pointer = Piggybacker;
		Piggybacker.Detach();
		Restore_Power(*pointer);
		return(S_OK);
	}
	return(S_FALSE);
}

// FUNCTION: GAMEMD 0x0054DB00
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Is_Ok_To_End(void)
{
	if (!Is_Moving() && Piggybacker != NULL && !IsPiggyReady) {
		if (!LinkedTo->IsAttackedByLocomotor || LinkedTo->IsLetGoByLocomotor) {
			return(true);
		}
	}
	return(false);
}

// FUNCTION: GAMEMD 0x0054DB50
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::Piggyback_CLSID(GUID * classid)
{
	if (classid == NULL) {
		return(E_POINTER);
	}

	if (Piggybacker != NULL) {
		IPersistPtr ptr(Piggybacker);
		if (ptr == NULL) {
			return(E_FAIL);
		}
		return(ptr->GetClassID(classid));
	}

	IPersistPtr ptr(this);
	if (ptr == NULL) {
		return(E_FAIL);
	}
	return(ptr->GetClassID(classid));
}

// FUNCTION: GAMEMD 0x0054DC60
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	HRESULT result = BASECLASS::QueryInterface(riid, ppvObject);

	if (result == E_NOINTERFACE) {
		if (riid == IID_IPiggyback) {
			*ppvObject = (IPiggyback*)this;
		}
		if (*ppvObject == NULL) {
			result = E_NOINTERFACE;
		} else {
			AddRef();
			result = S_OK;
		}
	}
	return(result);
}

Point2DStruct STDMETHODCALLTYPE JumpjetLocomotionClass::Shadow_Point(void)
{
	// Carried units already have an offset from the carrier's bridge check.
	if (!LinkedTo) return Point2D(0, 0);
	if (LinkedTo->IsInTransport) return BASECLASS::Shadow_Point();
	const Coord position = LinkedTo->Get_Coord();
	const int altitude = position.Z - Map.Get_Height_GL(position);
	const int deck = ShadowPlane::Height(Map[position], altitude);
	return Point2D(0, Tactical::Z_Lepton_To_Pixel(altitude - deck));
}

Matrix3DStruct STDMETHODCALLTYPE JumpjetLocomotionClass::Shadow_Matrix(int * key)
{
	// A vehicle lifted by a locomotor weapon may temporarily use this
	// locomotor. Its tilted shadow must not reuse a level hover frame.
	Matrix3D matrix;
	matrix = BASECLASS::Shadow_Matrix(key);
	if (ShadowPlane::Tilt(CurrentState == CRASHING, LinkedTo->TClass->TiltCrashJumpjet,
		fabs(LinkedTo->AngleRotatedSideways) >= 0.005 || fabs(LinkedTo->AngleRotatedForwards) >= 0.005)) {
		if (key) *key = -1;
		matrix.Rotate_Y(LinkedTo->AngleRotatedForwards);
		matrix.Rotate_X(LinkedTo->AngleRotatedSideways);
	}
	return (Matrix3DStruct &)matrix;
}

// FUNCTION: GAMEMD 0x0054DCC0
Matrix3DStruct STDMETHODCALLTYPE JumpjetLocomotionClass::Draw_Matrix(int * key)
{
	if (ShadowPlane::Tilt(CurrentState == CRASHING, LinkedTo->TClass->TiltCrashJumpjet,
		fabs(LinkedTo->AngleRotatedSideways) >= 0.005 || fabs(LinkedTo->AngleRotatedForwards) >= 0.005)) {
		if (key) {
			*key = -1;
		}

		Matrix3D m1(true), m2(true);

		float val = LinkedTo->TClass->VoxelCenterY;
		float val2 = LinkedTo->TClass->VoxelCenterX;

		float scos, fcos, fsin;
		fcos = fastmath::cos(LinkedTo->AngleRotatedForwards);
		fsin = fastmath::sin(LinkedTo->AngleRotatedForwards);

		scos = fastmath::cos(LinkedTo->AngleRotatedSideways);
		float ssin = fastmath::sin(LinkedTo->AngleRotatedSideways);

		int num = fabs(ssin) * val + fabs(fsin) * val2;

		int x_offset = (int)(val2 - (float)(int)(fcos * val2));
		int y_offset = (int)(val - (float)(int)(scos * val));
		if (LinkedTo->AngleRotatedForwards < 0.0f) {
			x_offset = -x_offset;
		}
		if (LinkedTo->AngleRotatedSideways > 0.0f) {
			y_offset = -y_offset;
		}

		m1.Translate_Z(num);
		m2.Translate_X(x_offset);
		m2.Translate_Y(y_offset);
		m2.Rotate_X(LinkedTo->AngleRotatedSideways);
		m2.Rotate_Y(LinkedTo->AngleRotatedForwards);

		return((Matrix3DStruct &)((m1 * BASECLASS::Draw_Matrix(key)) * m2));
	}

	return(BASECLASS::Draw_Matrix(key));
}

// FUNCTION: GAMEMD 0x0054DF50
ULONG STDMETHODCALLTYPE JumpjetLocomotionClass::AddRef(void)
{
	return(BASECLASS::AddRef());
}

// FUNCTION: GAMEMD 0x0054DF60
ULONG STDMETHODCALLTYPE JumpjetLocomotionClass::Release(void)
{
	return(BASECLASS::Release());
}

// FUNCTION: GAMEMD 0x0054DF70
// JumpjetLocomotionClass::Is_Piggybacking

// FUNCTION: GAMEMD 0x0054DF90
// JumpjetLocomotionClass::Fetch_Object_Size

// SYNTHETIC: GAMEMD 0x0054DFA0
// ??_GJumpjetLocomotionClass@@UAEPAXI@Z

// FUNCTION: GAMEMD 0x0054DFF0
// JumpjetLocomotionClass::QueryInterface

// FUNCTION: GAMEMD 0x0054E000
// JumpjetLocomotionClass::AddRef

// FUNCTION: GAMEMD 0x0054E010
// JumpjetLocomotionClass::Release

// FUNCTION: GAMEMD 0x0054E020
// JumpjetLocomotionClass::QueryInterface

// FUNCTION: GAMEMD 0x0054E030
// JumpjetLocomotionClass::AddRef

// FUNCTION: GAMEMD 0x0054E040
// JumpjetLocomotionClass::Release
