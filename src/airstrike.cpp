// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "airstrike.h"
#include "ftimer.h"
#include "globals.h"
#include "geometry.h"
#include "_rules.h"
#include "aircraft.h"
#include "foot.h"
#include "house.h"
#include "rules.h"
#include "swizzle.h"
#include "techno.h"
#include "techtype.h"
#include "voc.h"
#include "cast.h"
#include "absflags.hh"

// SYNTHETIC: GAMEMD 0x0041D070 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x0041D0A0 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x0041D0C0 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x0041D0E0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x0041D100 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x0041D120 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x0041D140 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x0041D180 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x0041D1B0 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x0041D1E0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x0041D210 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x0041D220 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x0041D240 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x0041D260 SYMBOL
// _$E41
extern "C" const CLSID CLSID_AirstrikeClass;

// SYNTHETIC: GAMEMD 0x0041D280 SYMBOL
// _$E71
// SYNTHETIC: GAMEMD 0x0041D2C0 SYMBOL
// _$E69
DynamicVectorClass<AirstrikeClass *> Airstrikes;

// FUNCTION: GAMEMD 0x0041D300
AirstrikeClass::AirstrikeClass(void) :
	AirstrikeTeam(0), EliteAirstrikeTeam(0), PlaneCount(0), PlanesLeft(0), PlanesReleased(0), unknown_38(0),
	IsOnMission(false), IsAttacking(false), TeamDissolveFrame(0), AirstrikeRechargeTime(0),
	EliteAirstrikeRechargeTime(0), Owner(nullptr), Target(nullptr), AirstrikeTeamType(nullptr),
	EliteAirstrikeTeamType(nullptr), FirstObject(nullptr)
{
	Airstrikes.Add(this);
}

// FUNCTION: GAMEMD 0x0041D380
AirstrikeClass::AirstrikeClass(TechnoClass * owner) : AirstrikeClass()
{
	Owner = owner;
	AirstrikeTeam = Owner->Techno_Type_Class()->AirstrikeTeam;
	EliteAirstrikeTeam = Owner->Techno_Type_Class()->EliteAirstrikeTeam;
	AirstrikeRechargeTime = Owner->Techno_Type_Class()->AirstrikeRechargeTime;
	EliteAirstrikeRechargeTime = Owner->Techno_Type_Class()->EliteAirstrikeRechargeTime;
	AirstrikeTeamType = Owner->Techno_Type_Class()->AirstrikeTeamType;
	EliteAirstrikeTeamType = Owner->Techno_Type_Class()->EliteAirstrikeTeamType;
}

// FUNCTION: GAMEMD 0x0041D490
AirstrikeClass::AirstrikeClass(NoInitClass const & x) :
	AbstractClass(x)
{
}

// FUNCTION: GAMEMD 0x0041D4C0
AirstrikeClass::~AirstrikeClass(void)
{
	Airstrikes.Delete(this);
}

// FUNCTION: GAMEMD 0x0041D540
void AirstrikeClass::InvalidatePointer(AbstractClass * ptr, bool removed)
{
	if (!ptr) return;
	if (ptr == Owner) {
		if (GameActive && IsAttacking && FirstObject && Owner->House && Owner->House->Is_Player_Control()) {
			VocClass::PlayAt(Rule->AirstrikeAbortSound, FirstObject->Get_Coord());
		}
		ClearTarget();
		while (FirstObject) RemovePlane(FirstObject);
	} else if (ptr == Target) {
		// Each controller owns its target link. An overlapping strike may
		// have been the last to designate this same building.
		if (removed || !Target->IsActive || Target->Strength <= 0) ClearTarget();
	} else if (auto *foot = As_Foot(ptr); foot && foot->Airstrike == this) {
		RemovePlane(foot);
	}
}

// FUNCTION: GAMEMD 0x0041D6E0
void AirstrikeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
}

// FUNCTION: GAMEMD 0x0041D6F0
HRESULT STDMETHODCALLTYPE AirstrikeClass::Load(IStream * stream)
{
	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		Swizzle_Pointer(&Owner);
		Swizzle_Pointer(&Target);
		Swizzle_Pointer(&AirstrikeTeamType);
		Swizzle_Pointer(&EliteAirstrikeTeamType);
		Swizzle_Pointer(&FirstObject);
	}
	return(result);
}

// FUNCTION: GAMEMD 0x0041D780
HRESULT STDMETHODCALLTYPE AirstrikeClass::Save(IStream * stream, BOOL cleardirty)
{
	return(BASECLASS::Save(stream, cleardirty));
}

// FUNCTION: GAMEMD 0x0041D7A0
HRESULT STDMETHODCALLTYPE AirstrikeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_AirstrikeClass;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x0041D7E0
bool AirstrikeClass::CanStartMission(ObjectClass * target)
{
	if (!Owner || !target) return false;
	int recharge = Owner->Veterancy.Is_Elite() ? EliteAirstrikeRechargeTime : AirstrikeRechargeTime;
	if (!IsOnMission && (int)TeamDissolveFrame + recharge <= ::Frame) {
		return true;
	}
	if (target != Target) {
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x0041D830
void AirstrikeClass::StartMission(ObjectClass * target)
{
	if (!IsOnMission) {
		LaunchPlanes(target);
	} else if (target != Target) {
		ResetTarget(target);
	}
}

#include "airctype.h"
#include "building.h"
#include "_map.h"
#include "cell.h"
#include "infatype.h"
#include "map.h"

extern int __fastcall Create_Airstrike_Planes(HouseClass * house, int type, int count, MissionType mission, AbstractClass * target, AbstractClass * destination, int infantrytype, int infantrycount, AirstrikeClass * sender);

// TechnoClass::Airstrike belongs to a designator or one of its planes.
// Derive incoming strikes from the saved mission links so a designation
// cannot overwrite a building's own controller or another attacker's link.
bool AirstrikeClass::Is_Targeted(ObjectClass const * object)
{
	if (!object || object->RTTI != RTTI_BUILDING) return false;
	for (int i = Airstrikes.Count() - 1; i >= 0; --i) {
		const auto *strike = Airstrikes[i];
		if (strike->Target == object && strike->IsOnMission) return true;
	}
	return false;
}

static void Release_Designation(ObjectClass *target)
{
	if (!GameActive || !target || !target->IsActive || AirstrikeClass::Is_Targeted(target)) return;
	// Detach notifications can also arrive after the derived destructor.
	if (auto *building = As_Building(target)) {
		building->StopAirstrikeTimer();
		building->ColorAdd = building->ColorAddG = building->ColorAddB = 0;
		building->unknown_int_6FC = 0;
		building->Mark(MARK_CHANGE);
	}
}

void AirstrikeClass::ChangeTarget(ObjectClass * next)
{
	if (!next && !Target) return;
	auto *previous = Target;
	Target = next;
	if (previous != next) Release_Designation(previous);
	if (auto *building = As_Building(next)) {
		building->StartAirstrikeTimer(100000);
		const auto color = Rule->Color_Tint(Rule->LaserTargetColor);
		building->ColorAdd = (color >> 16) & 255;
		building->ColorAddG = (color >> 8) & 255;
		building->ColorAddB = color & 255;
		building->unknown_int_6FC = 1;
		building->Mark(MARK_CHANGE);
	}
}

// FUNCTION: GAMEMD 0x0041D860
void AirstrikeClass::LaunchPlanes(ObjectClass * target)
{
	if (!Owner || !target) return;
	const bool elite = Owner->Veterancy.Is_Elite();
	const auto *type = elite ? EliteAirstrikeTeamType : AirstrikeTeamType;
	const int count = elite ? EliteAirstrikeTeam : AirstrikeTeam;
	if (!type || count <= 0) return;
	Cell cell(target->Center_Coord());
	PlanesReleased = 0;
	PlaneCount = PlanesLeft = Create_Airstrike_Planes(Owner->Owner_HouseClass(), type->HeapID, count,
		MISSION_ATTACK, &Map[cell], nullptr, -1, 0, this);
	IsOnMission = IsAttacking = PlanesLeft > 0;
	if (!IsOnMission) return;
	if (FirstObject) VocClass::PlayAt(Rule->AirstrikeAttackVoice, FirstObject->Get_Coord());
	ChangeTarget(target);
}

// FUNCTION: GAMEMD 0x0041DA20
void AirstrikeClass::ResetTarget(ObjectClass * target)
{
	FootClass * member = FirstObject;
	if (member != NULL) {
		FootClass * next = member->Member;
		for (; next != NULL; next = next->Member) {
			if (next->Ammo != member->Ammo) {
				ClearTarget();
				return;
			}
		}
	}

	ChangeTarget(target);
	FootClass * foot = FirstObject;
	for (int i = 0; i < PlanesLeft; i++) {
		if (foot != NULL) {
			if (foot->Ammo > 0) {
				foot->Assign_Target(target);
				foot->QueueMission(MISSION_ATTACK, false);
				IsAttacking = true;
			}
			foot = foot->Member;
		}
	}
}

// FUNCTION: GAMEMD 0x0041DB40
void AirstrikeClass::ClearTarget(void)
{
	if (GameActive) {
		FootClass * foot = FirstObject;
		if (foot != NULL) {
			while (foot != NULL && foot->Ammo != 0) {
				foot = foot->Member;
			}
			if (foot != NULL) {
				for (foot = FirstObject; foot != NULL; foot = foot->Member) {
					foot->Ammo = 0;
				}
			}
		}
		foot = FirstObject;
		for (int i = 0; foot != NULL; ) {
			foot->QueueMission(MISSION_RETREAT, false);
			foot->Assign_Target(NULL);
			foot->Assign_Destination(NULL, true);
			foot = foot->Member;
			if (++i > 100) break;
		}
	}
	IsAttacking = false;
	ChangeTarget(nullptr);
}

// FUNCTION: GAMEMD 0x0041DC50
void AirstrikeClass::AI(void)
{
}

// FUNCTION: GAMEMD 0x0041DC60
void AirstrikeClass::CountReleasedPlane(void)
{
	PlanesReleased++;
	if (PlanesReleased >= PlanesLeft) {
		IsAttacking = false;
	}
}

// FUNCTION: GAMEMD 0x0041DC80
void AirstrikeClass::RemovePlane(FootClass * foot)
{
	FootClass * current = FirstObject;
	int i = 0;
	if (current == foot) {
		FirstObject = foot->Member;
		foot->Member = NULL;
		PlanesLeft--;
		foot->Airstrike = NULL;
	} else {
		while (current != NULL) {
			FootClass * next = current->Member;
			if (next == foot) {
				current->Member = foot->Member;
				foot->Member = NULL;
				current = NULL;
				PlanesLeft--;
				foot->Airstrike = NULL;
			} else {
				current = next;
			}
			if (++i > 100) break;
		}
	}
	if (PlanesLeft <= 0) {
		EndMission();
	}
}

// FUNCTION: GAMEMD 0x0041DD10
void AirstrikeClass::EndMission(void)
{
	TeamDissolveFrame = ::Frame;
	IsOnMission = false;
	IsAttacking = false;
	// Remember the last target for CanStartMission's recharge check.
	Release_Designation(Target);
}

// FUNCTION: GAMEMD 0x0041DD30
int AirstrikeClass::Fetch_Object_Size(void) const
{
	return(sizeof(AirstrikeClass));
}

// FUNCTION: GAMEMD 0x0041DD40
RTTIType AirstrikeClass::Fetch_RTTI(void) const
{
	return(RTTI_AIRSTRIKE);
}

// SYNTHETIC: GAMEMD 0x0041DD50
// ??_GAirstrikeClass@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x0041DDE0
// ?Clear@?$DynamicVectorClass@PAVAirstrikeClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x0041DE10
// ?ID@?$DynamicVectorClass@PAVAirstrikeClass@@@@UAEHPBQAVAirstrikeClass@@@Z
// TEMPLATE: GAMEMD 0x0041DE30
// ?GetItem@?$VectorClass@PAVAirstrikeClass@@@@UBEPAVAirstrikeClass@@H@Z

// TEMPLATE: GAMEMD 0x0041DE40
// ??8?$VectorClass@PAVAirstrikeClass@@@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x0041DE80
// ?Resize@?$VectorClass@PAVAirstrikeClass@@@@UAE_NHPBQAVAirstrikeClass@@@Z
// TEMPLATE: GAMEMD 0x0041DF30
// ?Clear@?$VectorClass@PAVAirstrikeClass@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x0041DF60
// ?ID@?$VectorClass@PAVAirstrikeClass@@@@UAEHABQAVAirstrikeClass@@@Z
// TEMPLATE: GAMEMD 0x0041DFA0
// ?ID@?$VectorClass@PAVAirstrikeClass@@@@UAEHPBQAVAirstrikeClass@@@Z
// TEMPLATE: GAMEMD 0x0041DFC0
// ?Resize@?$DynamicVectorClass@PAVAirstrikeClass@@@@UAE_NHPBQAVAirstrikeClass@@@Z
// TEMPLATE: GAMEMD 0x0041E070
// ?ID@?$DynamicVectorClass@PAVAirstrikeClass@@@@UAEHABQAVAirstrikeClass@@@Z
// SYNTHETIC: GAMEMD 0x0041E0A0
// ??_G?$VectorClass@PAVAirstrikeClass@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x0041E0F0
// ??_G?$DynamicVectorClass@PAVAirstrikeClass@@@@UAEPAXI@Z
