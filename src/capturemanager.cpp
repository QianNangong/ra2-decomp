// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "game_edition.h"
#include "saverefs.h"
#include "capmgr.h"
#include "geometry.h"
#include "_rules.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "mission.h"
#include "unit.h"
#include "unittype.h"
#include "house.h"
#include "partsys.h"
#include "rules.h"
#include "scenario.h"
#include "techno.h"
#include "voc.h"
#include "ccrand.h"

#include "side.h"

enum CaptureDecisionType {
	CAPTURE_DONT_CARE,
	CAPTURE_ADD_TO_TEAM,
	CAPTURE_GRINDER,
	CAPTURE_BIO_REACTOR,
	CAPTURE_HUNT,
	CAPTURE_DO_NOTHING
};

enum CaptureReasonType {
	CAPTURE_REASON_LOW_MONEY,
	CAPTURE_REASON_LOW_POWER,
	CAPTURE_REASON_WOUNDED,
	CAPTURE_REASON_NORMAL
};

extern "C" const CLSID CLSID_CaptureManagerClass;

// SYNTHETIC: GAMEMD 0x00471540 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00471570 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x00471590 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x004715B0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x004715D0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x004715F0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00471610 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00471650 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00471680 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x004716B0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x004716E0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x004716F0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00471710 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00471730 SYMBOL
// _$E46
// SYNTHETIC: GAMEMD 0x00471750 SYMBOL
// _$E86
// SYNTHETIC: GAMEMD 0x00471790 SYMBOL
// _$E84
DynamicVectorClass<CaptureManagerClass *> CaptureManagerArray;

#include "swizzle.h"
#include "absflags.hh"

// FUNCTION: GAMEMD 0x004717D0
CaptureManagerClass::CaptureManagerClass(TechnoClass * owner, int damage, bool infinite) :
	AbstractClass(),
	ControlNodes(),
	Owner(owner)
{
	// GAME.EXE has one Unit and one OriginalOwner. Reuse the modern
	// controller node so deployment and save/load keep their validated IDs.
	MaxControlNodes = Edition::IsRA2() ? 1 : damage;
	InfiniteMindControl = !Edition::IsRA2() && infinite;
	OverloadDeathSoundPlayed = false;
	OverloadDamageDelay = 30;
	OverloadPipState = 0;
	CaptureManagerArray.Add(this);
}

// FUNCTION: GAMEMD 0x00471890
CaptureManagerClass::CaptureManagerClass(void) :
	AbstractClass(),
	ControlNodes()
{
	Owner = NULL;
	MaxControlNodes = 1;
	InfiniteMindControl = false;
	OverloadDeathSoundPlayed = false;
	OverloadDamageDelay = 30;
	OverloadPipState = 0;
	CaptureManagerArray.Add(this);
}

// FUNCTION: GAMEMD 0x00471950
CaptureManagerClass::CaptureManagerClass(NoInitClass const & x) :
	AbstractClass(x),
	ControlNodes()
{
}

// FUNCTION: GAMEMD 0x004719A0
CaptureManagerClass::~CaptureManagerClass(void)
{
	for (int i = 0; i < ControlNodes.Count(); ++i) delete ControlNodes[i];
	CaptureManagerArray.Delete(this);
}

// FUNCTION: GAMEMD 0x00471A50
void CaptureManagerClass::HandleOverload(void)
{
	if (!InfiniteMindControl) return;
	if (OverloadPipState > 0) --OverloadPipState;
	if (OverloadDamageDelay > 0) {
		--OverloadDamageDelay;
		return;
	}
	int stage = 0;
	while (ControlNodes.Count() > Rule->OverloadCount[stage]) {
		if (stage >= Rule->OverloadCount.Count() - 1) break;
		++stage;
	}
	OverloadDamageDelay = Rule->OverloadFrames[stage];
	int damage = Rule->OverloadDamage[stage];
	if (damage > 0) {
		OverloadPipState = 10;
		Owner->Take_Damage(damage, 0, Rule->C4Warhead, NULL, false, false, NULL);
		if (!OverloadDeathSoundPlayed) {
			VocClass::PlayAt(Rule->MasterMindOverloadDeathSound, Owner->PositionCoord, NULL);
			OverloadDeathSoundPlayed = true;
		}
		for (int i = 0; i < 5; ++i) {
			Coord where(Owner->PositionCoord.X + Random_Pick(-200, 200),
				Owner->PositionCoord.Y + Random_Pick(-200, 200),
				Owner->PositionCoord.Z + 100);
			new ParticleSystemClass(Rule->DefaultSparkSystem, where);
		}
		if (stage > 0 && Owner->IsActive) {
			float rate = 0.015f;
			if (stage != 1) rate = 0.03f;
			if (Random_Pick(0, 100) < 50) rate = -rate;
			Owner->RockingSidewaysPerFrame = rate;
		}
	} else {
		OverloadDeathSoundPlayed = false;
	}
}

// FUNCTION: GAMEMD 0x00471C90
bool CaptureManagerClass::CanCapture(TechnoClass * techno)
{
	if (!Owner || !techno || !techno->IsActive || techno->Strength <= 0 || techno->IsSinking) return false;
	if (techno->Owner_HouseClass() == Owner->Owner_HouseClass()) {
		return false;
	}
	if (techno->Techno_Type_Class()->ImmuneToPsionics) {
		return false;
	}
	if (techno->BunkerLinkedItem != NULL && techno->RTTI == RTTI_UNIT) {
		return false;
	}
	if (techno->IsMindControlled()) {
		return false;
	}
	if (techno->MindControlledByHouse != NULL) {
		return false;
	}
	if (techno->IsIronCurtained()) {
		return false;
	}
	if (InfiniteMindControl || ControlNodes.Count() < MaxControlNodes || MaxControlNodes == 1) {
		if (techno->CurrentMission == MISSION_DECONSTRUCTION || techno->CurrentMission == MISSION_CONSTRUCTION) {
			return false;
		}
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x00471D40
bool CaptureManagerClass::CaptureUnit(AbstractClass * target)
{
	if (Edition::IsRA2()) FreeAll();
	if (target == NULL) {
		return false;
	}
	TechnoClass * techno = (target->AbstractFlags & ABSTRACT_TECHNO) ? (TechnoClass *)target : NULL;
	if (!CanCapture(techno)) {
		return false;
	}

	if (!Edition::IsRA2() && CanControlOnlyOne()) {
		FreeAll();
	}

	HouseClass * previous = techno->Owner_HouseClass();
	if (!techno->Captured(Owner->Owner_HouseClass(), true)) {
		return false;
	}

	ControlNode * node = new ControlNode;
	node->Unit = techno;
	node->OriginalOwner = previous;
	ControlNodes.Add(node);
	techno->MindControlledBy = Owner;
	if (Edition::IsRA2()) {
		node->LinkDrawTimer = 0;
		DecideUnitFate(techno);
		return true;
	}
	node->LinkDrawTimer = Rule->MindControlAttackLineFrames;

	if (techno != NULL && techno->RTTI == RTTI_UNIT && ((techno->RTTI == RTTI_UNIT) ? (UnitClass *)techno : NULL)->Class->IsSimpleDeployer && techno->CurrentMission == MISSION_UNLOAD) {
	} else if (techno->CurrentMission != MISSION_DECONSTRUCTION && techno->CurrentMission != MISSION_CONSTRUCTION) {
		techno->Guard();
	}

	DecideUnitFate(techno);

	Attach_Ring(techno);
	return true;
}

void CaptureManagerClass::Attach_Ring(TechnoClass *target)
{
	if (!target || target->IsInLimbo || !target->IsMindControlled() ||
		target->MindControlRingAnim || !Rule->ControlledAnimationType) return;
	auto building = target->Fetch_RTTI() == RTTI_BUILDING ? static_cast<BuildingClass *>(target) : nullptr;
	const int z = building ? building->Class->ZHeight * LEVEL_LEPTON_H :
		target->Techno_Type_Class()->MindControlRingOffset;
	auto anim = new AnimClass(Rule->ControlledAnimationType, target->Center_Coord() + Coord(0, 0, z),
		0, 1, ShapeFlags_Type(SHAPE_WIN_REL | SHAPE_CENTER), 0, false);
	target->MindControlRingAnim = anim;
	anim->Attach_To(target);
	if (building) anim->ZAdjust = -1024;
}

// Both deployment paths construct the replacement for the current owner.
// Redirect the original node before Limbo invalidates the old object. Keeping
// the node preserves its pre-capture owner and consumes no extra control slot.
void CaptureManagerClass::Transfer_Control(TechnoClass *from, TechnoClass *to)
{
	if (!from || !to || from == to) return;
	if (from->MindControlledBy && from->MindControlledBy->CaptureManager) {
		auto &nodes = from->MindControlledBy->CaptureManager->ControlNodes;
		for (int i = 0; i < nodes.Count(); ++i) {
			if (nodes[i]->Unit == from) {
				nodes[i]->Unit = to;
				to->MindControlledBy = from->MindControlledBy;
				break;
			}
		}
	}
	to->MindControlledByAUnit = from->MindControlledByAUnit;
	to->MindControlledByHouse = from->MindControlledByHouse;
	to->OriginallyOwnedByHouse = from->OriginallyOwnedByHouse;
	from->MindControlledBy = nullptr;
	from->MindControlledByAUnit = false;
	from->MindControlledByHouse = nullptr;
	from->OriginallyOwnedByHouse = nullptr;
	if (from->MindControlRingAnim) {
		auto ring = from->MindControlRingAnim;
		from->MindControlRingAnim = nullptr;
		ring->Delete_Me();
	}
	Attach_Ring(to);
}

// An engineer is changing ownership outright. Discard the controller's slot
// without crediting an extra capture to the owner before mind control.
void CaptureManagerClass::End_Control(TechnoClass *target)
{
	if (!target) return;
	if (target->MindControlledBy && target->MindControlledBy->CaptureManager) {
		target->MindControlledBy->CaptureManager->Detach_Target(target);
	}
	target->MindControlledBy = nullptr;
	target->MindControlledByAUnit = false;
	target->MindControlledByHouse = nullptr;
	target->OriginallyOwnedByHouse = nullptr;
	if (target->MindControlRingAnim) {
		auto ring = target->MindControlRingAnim;
		target->MindControlRingAnim = nullptr;
		ring->Delete_Me();
	}
}

// FUNCTION: GAMEMD 0x00471F90
bool CaptureManagerClass::Detach_Target(AbstractClass * ptr)
{
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		ControlNode * node = ControlNodes[index];
		if (node->Unit == ptr) {
			delete node;
			ControlNodes.Delete_Index(index);
		}
	}
	return true;
}

// FUNCTION: GAMEMD 0x00471FF0
bool CaptureManagerClass::FreeUnit(TechnoClass * techno)
{
	if (techno == NULL) {
		return false;
	}
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		ControlNode * node = ControlNodes[index];
		if (node->Unit == techno) {
			if (techno->MindControlRingAnim != NULL) {
				techno->MindControlRingAnim->Delete_Me();
				techno->MindControlRingAnim = NULL;
			}
			int sound = techno->Techno_Type_Class()->MindClearedSound;
			if (sound != VOC_NONE) {
				VocClass::PlayAt(techno->Techno_Type_Class()->MindClearedSound, techno->PositionCoord);
			} else if (Rule->MindClearedSound != VOC_NONE) {
				VocClass::PlayAt(Rule->MindClearedSound, techno->PositionCoord);
			}
			auto original = node->OriginalOwner;
			techno->MindControlledBy = nullptr;
			ControlNodes.Delete_Index(index);
			delete node;
			if (original) techno->Captured(original, true);
			if (!Edition::IsRA2() && techno->IsActive && techno->House && Owner) DecideUnitFate(techno);
			return true;
		}
	}
	return true;
}

// FUNCTION: GAMEMD 0x00472140
void CaptureManagerClass::FreeAll(void)
{
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		FreeUnit(ControlNodes[index]->Unit);
	}
}

// FUNCTION: GAMEMD 0x00472160
void CaptureManagerClass::DrawLinks(void) const
{
	if (!Owner || !Owner->House || Owner->IsInLimbo) return;
	const bool ownerSelected = Owner->IsSelected;
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		ControlNode * node = ControlNodes[index];
		TechnoClass * unit = node->Unit;
		if (!unit || unit->IsInLimbo || !unit->IsActive) continue;
		bool draw = false;
		if (node->LinkDrawTimer.Value() > 0) {
			draw = true;
		}
		if (unit->IsSelected) {
			draw = true;
		}
		if (Owner != NULL && unit != NULL && (ownerSelected || draw)) {
			Coord target = unit->Position;
			target.Z += Edition::IsRA2() ? 70 : unit->Techno_Type_Class()->LeptonMindControlOffset;
			const int weapon = Edition::IsRA2() ? 0 : -1 - index % 5;
			Owner->Draw_A_Link_To(Owner->Fire_Coord(weapon, Coord(0, 0, 0)), target, Owner->House->RemapColorRGB);
		}
	}
}

// FUNCTION: GAMEMD 0x004722A0
bool CaptureManagerClass::CannotControlAnyMore(void)
{
	if (InfiniteMindControl) {
		return false;
	}
	if (ControlNodes.Count() >= MaxControlNodes) {
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x004722C0
bool CaptureManagerClass::IsControllingSomething(void) const
{
	return ControlNodes.Count() > 0;
}

// FUNCTION: GAMEMD 0x004722D0
int CaptureManagerClass::GetControlledCount(void) const
{
	return ControlNodes.Count();
}

// FUNCTION: GAMEMD 0x004722E0
bool CaptureManagerClass::CanControlOnlyOne(void) const
{
	return !InfiniteMindControl && MaxControlNodes == 1;
}

// FUNCTION: GAMEMD 0x004722F0
HouseClass * CaptureManagerClass::GetOriginalOwner(TechnoClass * techno) const
{
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		if (ControlNodes[index]->Unit == techno) {
			return ControlNodes[index]->OriginalOwner;
		}
	}
	return NULL;
}

#include "houstype.h"

// FUNCTION: GAMEMD 0x00472330
bool CaptureManagerClass::MakeOriginalOwnerCivilian(TechnoClass * techno)
{
	int count = Houses.Count();
	SideType side = SideClass::From_Name("Civilian");
	HouseClass * civilian = NULL;
	for (int i = 0; i < count; i++) {
		if (Houses[i]->Class->Side == side) {
			civilian = Houses[i];
			break;
		}
	}
	if (civilian == NULL) {
		return false;
	}
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		if (ControlNodes[index]->Unit == techno) {
			ControlNodes[index]->OriginalOwner = civilian;
		}
	}
	return true;
}

#include "temporal.h"
#include "foot.h"
#include "team.h"
#include "teamtype.h"
#include "dbgprint.h"
char const * AICaptureReasonNames[4] = {
	"Low on Money", "Low on Power", "Unit is Wounded", "Nothing Special",
};
char const * AICaptureDecisionNames[6] = {
	"<Don't care>", "Add To Team", "Put in Grinder", "Put in Bio Reactor",
	"Go to Hunt", "Do Nothing",
};

// FUNCTION: GAMEMD 0x004723B0
void CaptureManagerClass::DecideUnitFate(TechnoClass * techno)
{
	if (techno == NULL) {
		return;
	}
	if (techno->AbstractFlags & ABSTRACT_FOOT) {
		if (((FootClass *)techno)->Team != NULL) {
			((FootClass *)techno)->Team->Remove((FootClass *)techno, -1, false);
		}
	}
	if (Edition::IsRA2()) {
		techno->Assign_Destination(nullptr, true);
		techno->Assign_Target(nullptr);
		techno->Assign_Archive_Target(nullptr);
		techno->QueueMission(MISSION_GUARD, true);
	}
	if (techno->TemporalImUsing != NULL && techno->TemporalImUsing->Target != NULL) {
		techno->TemporalImUsing->LetGo();
	}
	if (Edition::IsRA2()) return;
	if (techno->Techno_Type_Class()->OpenTopped) {
		techno->SetTargetForPassengers(NULL);
	}

	bool changed = false;
	if (techno->House != Owner->House) {
		changed = true;
	}
	if (techno->House->IsHuman) return;
	if (techno->Fetch_RTTI() == RTTI_BUILDING) {
		if (techno->CurrentMission != MISSION_CONSTRUCTION && techno->CurrentMission != MISSION_DECONSTRUCTION)
			techno->QueueMission(MISSION_GUARD, false);
		return;
	}
	int decision = CAPTURE_DONT_CARE;
	int reason;
	TypeList<int> * list;
	if (Owner->House->Available_Money() < Rule->AICaptureLowMoneyMark) {
		reason = CAPTURE_REASON_LOW_MONEY;
		list = &Rule->AICaptureLowMoney;
	} else if (Owner->House->Power_Fraction() < 1.0) {
		reason = CAPTURE_REASON_LOW_POWER;
		list = &Rule->AICaptureLowPower;
	} else if ((float)techno->Strength / techno->Techno_Type_Class()->MaxStrength < Rule->AICaptureWoundedMark) {
		reason = CAPTURE_REASON_WOUNDED;
		list = &Rule->AICaptureWounded;
	} else {
		reason = CAPTURE_REASON_NORMAL;
		list = &Rule->AICaptureNormal;
	}

	int roll = Scen->RandomNumber(1, 100);
	int sum = 0;
	int i = 0;
	while (roll > sum) {
		if (decision == ARRAY_SIZE(AICaptureDecisionNames)) {
			return;
		}
		if (i == list->Count()) {
			return;
		}
		decision++;
		sum += list->GetItem(i++);
	}
	DebugString("AICapture: I think (%s) so I roll a %d and decide (%s) with a %s.\n", AICaptureReasonNames[reason], roll, AICaptureDecisionNames[decision], techno->Techno_Type_Class()->Full_Name());

	if (Owner != NULL && (Owner->AbstractFlags & ABSTRACT_FOOT) && ((FootClass *)Owner)->Team != NULL) {
		int forced = ((FootClass *)Owner)->Team->Class->MindControlDecision;
		if (forced != CAPTURE_DONT_CARE) {
			decision = forced;
			DebugString("AICapture: Capturer's Team overrides with (%s).\n", AICaptureDecisionNames[forced]);
		}
	}

	bool result = false;
	if (decision == CAPTURE_ADD_TO_TEAM) {
		if (!changed && Owner != NULL && (Owner->AbstractFlags & ABSTRACT_FOOT) && ((FootClass *)Owner)->Team != NULL) {
			FootClass * foot = (techno->AbstractFlags & ABSTRACT_FOOT) ? (FootClass *)techno : NULL;
			result = ((FootClass *)Owner)->Team->Add(foot);
		}
	} else if (decision == CAPTURE_GRINDER) {
		result = techno->EnterGrinder();
	} else if (decision == CAPTURE_BIO_REACTOR) {
		result = techno->EnterBioReactor();
	} else if (decision == CAPTURE_DO_NOTHING) {
		result = true;
	}
	if (result) {
		return;
	}
	DebugString("AICapture: Naw, let's put him in hunt.\n");
	techno->QueueMission(MISSION_HUNT, false);
}

// FUNCTION: GAMEMD 0x00472640
bool CaptureManagerClass::NeedsToDrawLinks(void) const
{
	if (Edition::IsRA2()) return Owner && Owner->House && Owner->House->Is_Player_Control() &&
		Owner->IsSelected && IsControllingSomething();
	if (Owner->IsSelected) {
		return true;
	}
	if (Owner->Transporter != NULL && Owner->Transporter->IsSelected) {
		return true;
	}
	for (int index = ControlNodes.Count() - 1; index >= 0; index--) {
		ControlNode * node = ControlNodes[index];
		if (node->Unit->IsSelected) {
			return true;
		}
		if (node->LinkDrawTimer.Value() > 0) {
			return true;
		}
	}
	return false;
}

// FUNCTION: GAMEMD 0x004726C0
bool CaptureManagerClass::IsOverloading(bool * pip_on)
{
	if (InfiniteMindControl && ControlNodes.Count() > MaxControlNodes) {
		*pip_on = OverloadPipState > 0;
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x004726F0
void CaptureManagerClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	if (Owner != NULL) {
		crc(Owner->Fetch_ID());
	}
}

// FUNCTION: GAMEMD 0x00472720
HRESULT STDMETHODCALLTYPE CaptureManagerClass::Load(IStream * stream)
{
	HRESULT result = BASECLASS::Load(stream);
	return FAILED(result) ? result : save::ReadRecords(stream, ControlNodes);
}

// FUNCTION: GAMEMD 0x004728E0
HRESULT STDMETHODCALLTYPE CaptureManagerClass::Save(IStream * stream, BOOL cleardirty)
{
	HRESULT result = BASECLASS::Save(stream, cleardirty);
	if (SUCCEEDED(result)) {
		int count = ControlNodes.Count();
		HRESULT written = save::WriteCount(stream, count);
		if (FAILED(written)) {
			return written;
		}
		for (int index = 0; index < count; index++) {
			ControlNode * node = ControlNodes[index];
			if (!node) return save::Error(stream, E_POINTER);
			written = save::Write(stream, *node);
			if (FAILED(written)) {
				return written;
			}
		}
	}
	return result;
}

// FUNCTION: GAMEMD 0x00472960
HRESULT STDMETHODCALLTYPE CaptureManagerClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_CaptureManagerClass;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x004729A0
int CaptureManagerClass::Fetch_Object_Size(void) const
{
	return(sizeof(CaptureManagerClass));
}

// FUNCTION: GAMEMD 0x004729B0
RTTIType CaptureManagerClass::Fetch_RTTI(void) const
{
	return(RTTI_CAPTUREMANAGER);
}

// SYNTHETIC: GAMEMD 0x004729C0
// ??_GCaptureManagerClass@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x00472A80
// ?Clear@?$DynamicVectorClass@PAUControlNode@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x00472AB0
// ?ID@?$DynamicVectorClass@PAUControlNode@@@@UAEHPBQAUControlNode@@@Z

// TEMPLATE: GAMEMD 0x00472AD0
// ?GetItem@?$VectorClass@PAUControlNode@@@@UBEPAUControlNode@@H@Z

// TEMPLATE: GAMEMD 0x00472AE0
// ?Clear@?$DynamicVectorClass@PAVCaptureManagerClass@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x00472B10
// ?ID@?$DynamicVectorClass@PAVCaptureManagerClass@@@@UAEHPBQAVCaptureManagerClass@@@Z

// TEMPLATE: GAMEMD 0x00472B30
// ?GetItem@?$VectorClass@PAVCaptureManagerClass@@@@UBEPAVCaptureManagerClass@@H@Z

// TEMPLATE: GAMEMD 0x00472B40
// ??8?$VectorClass@PAUControlNode@@@@UBE_NABV0@@Z

// TEMPLATE: GAMEMD 0x00472B80
// ?Resize@?$VectorClass@PAUControlNode@@@@UAE_NHPBQAUControlNode@@@Z

// TEMPLATE: GAMEMD 0x00472C30
// ?Clear@?$VectorClass@PAUControlNode@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x00472C60
// ?ID@?$VectorClass@PAUControlNode@@@@UAEHABQAUControlNode@@@Z

// TEMPLATE: GAMEMD 0x00472CA0
// ?ID@?$VectorClass@PAUControlNode@@@@UAEHPBQAUControlNode@@@Z

// TEMPLATE: GAMEMD 0x00472CC0
// ?Resize@?$DynamicVectorClass@PAUControlNode@@@@UAE_NHPBQAUControlNode@@@Z

// TEMPLATE: GAMEMD 0x00472D70
// ?ID@?$DynamicVectorClass@PAUControlNode@@@@UAEHABQAUControlNode@@@Z

// TEMPLATE: GAMEMD 0x00472DA0
// ??8?$VectorClass@PAVCaptureManagerClass@@@@UBE_NABV0@@Z

// TEMPLATE: GAMEMD 0x00472DE0
// ?Resize@?$VectorClass@PAVCaptureManagerClass@@@@UAE_NHPBQAVCaptureManagerClass@@@Z

// TEMPLATE: GAMEMD 0x00472E90
// ?Clear@?$VectorClass@PAVCaptureManagerClass@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x00472EC0
// ?ID@?$VectorClass@PAVCaptureManagerClass@@@@UAEHABQAVCaptureManagerClass@@@Z

// TEMPLATE: GAMEMD 0x00472F00
// ?ID@?$VectorClass@PAVCaptureManagerClass@@@@UAEHPBQAVCaptureManagerClass@@@Z

// TEMPLATE: GAMEMD 0x00472F20
// ?Resize@?$DynamicVectorClass@PAVCaptureManagerClass@@@@UAE_NHPBQAVCaptureManagerClass@@@Z

// TEMPLATE: GAMEMD 0x00472FD0
// ?ID@?$DynamicVectorClass@PAVCaptureManagerClass@@@@UAEHABQAVCaptureManagerClass@@@Z

// TEMPLATE: GAMEMD 0x00473000
// ??_G?$VectorClass@PAUControlNode@@@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x00473050
// ??_G?$DynamicVectorClass@PAUControlNode@@@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x004730A0
// ??_G?$VectorClass@PAVCaptureManagerClass@@@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x004730F0
// ??_G?$DynamicVectorClass@PAVCaptureManagerClass@@@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x00473140
// ??0?$VectorClass@PAUControlNode@@@@QAE@HPBQAUControlNode@@@Z
