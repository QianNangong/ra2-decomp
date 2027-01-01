// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#define INCLUDE_COM
#include "always.h"
#include "game_edition.h"
#include "rule_math.h"
#include "ccini.h"
#include "mouse.h"
#include "shapeset.h"
#include "_map.h"
#include "cell.h"
#include <cstring>
#include "game_driver.h"
#include "dbgprint.h"
#include "ftimer.h"
#include "rect.h"
#include "building.h"
#include "bomb.h"
#include "bullettype.h"
#include "weapon.h"
#include "warhead.h"
#include "_warhead.h"
#include "overtype.h"
#include "vanimtype.h"
#include "builtype.h"
#include "_rules.h"
#include "rules.h"
#include "unit.h"
#include "unittype.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "side.h"
#include "scenario.h"
#include "session.h"
#include "taction.h"
#include "tevent.h"
#include "ra2enums.h"
#include "capmgr.h"
#include "house_defeat.h"
#include "infantry.h"
#include "infatype.h"
#include "super.h"
#include <vector>

namespace Powerups {
extern int Weights[CRATE_COUNT];
extern AnimType Anims[CRATE_COUNT];
extern bool Naval[CRATE_COUNT];
extern double Arguments[CRATE_COUNT];
}

namespace {
struct EconomyHistory {
	HouseClass *house = nullptr;
	int produced = 0;
	int productionTicks = 0;
	int peakBuildings = 0;
	int peakMiners = 0;
	int peakRefineries = 0;
	int peakFactories = 0;
	int firstOre = -1;
	int lastOre = -1;
	long long ore = 0;
	bool powered = false;
};
std::vector<EconomyHistory> economy;

bool Combat_Type(const TechnoTypeClass *type)
{
	return type && !type->ResourceGatherer && !type->Slaved && !type->Spawned &&
		!type->IsInsignificant && !type->DontScore &&
		(type->Weapons[0].Weapon || type->Weapons[1].Weapon);
}

void Begin_Economy_Checks()
{
	economy.clear();
	if (!GameTest::Endurance || GameTest::Load || Session.Type != GAME_SKIRMISH) return;
	for (int i = 0; i < Houses.Count(); ++i) {
		auto *house = Houses[i];
		if (!house || !house->Class || house == PlayerPtr || house->Is_Human_Player() ||
			house->Class->IsMultiplayPassive || house->IsDefeated) continue;
		economy.push_back({house});
	}
}
}

// Credits also come from refunds, crates and oil derricks. Record only the
// income applied at the refinery, including YR slave-miner deposits.
void Record_Edition_Ore(HouseClass *house, int income)
{
	for (auto &record : economy) {
		if (record.house != house) continue;
		if (record.firstOre < 0) record.firstOre = ::Frame;
		record.lastOre = ::Frame;
		record.ore += income;
		return;
	}
}

void Record_Edition_Production_Tick(HouseClass *house)
{
	for (auto &record : economy) {
		if (record.house == house) ++record.productionTicks;
	}
}

// Tracking_Add also runs for units still being manufactured and for a
// change of ownership. Only Just_Built confirms that production finished.
void Record_Edition_Production(HouseClass *house, TechnoTypeClass const *type)
{
	for (auto &record : economy) {
		if (record.house != house) continue;
		if (Combat_Type(type)) ++record.produced;
		return;
	}
}

bool Check_Edition_Economy(int elapsed)
{
	if (economy.empty()) {
		DebugString("TEST economy frame=%d no active AI at start\n", elapsed);
		return false;
	}
	bool valid = true;
	for (auto &record : economy) {
		auto *house = record.house;
		if (Houses.ID(house) == -1 || !house->Class) {
			DebugString("TEST economy frame=%d lost AI house\n", elapsed);
			return false;
		}
		int buildings = 0, yards = 0, factories = 0, refineries = 0, miners = 0, combat = 0;
		for (int i = 0; i < Technos.Count(); ++i) {
			auto *object = Technos[i];
			if (!object || object->House != house || !object->IsActive || object->IsInLimbo ||
				object->Strength <= 0 || object->IsSinking || !object->TClass) continue;
			auto *type = object->TClass;
			if (object->RTTI == RTTI_BUILDING) {
				auto *building = static_cast<BuildingClass *>(object);
				auto *kind = building->Class;
				if (!kind || kind->IsWall || kind->IsInvisible || !building->IsDown ||
					building->Get_Mission() == MISSION_CONSTRUCTION ||
					building->Get_Mission() == MISSION_DECONSTRUCTION) continue;
				++buildings;
				if (kind->IsConstructionYard) ++yards;
				if (kind->ToBuild == RTTI_UNITTYPE || kind->ToBuild == RTTI_INFANTRYTYPE ||
					kind->ToBuild == RTTI_AIRCRAFTTYPE) ++factories;
				if (kind->ResourceDestination || kind->IsRefinery) ++refineries;
				// A deployed Yuri slave miner is both a mine and a drop-off.
				if (kind->ResourceGatherer) ++miners;
			} else if (type->ResourceGatherer) {
				++miners;
			} else if (Combat_Type(type)) {
				++combat;
			}
		}
		int granted = 0, ready = 0;
		for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
			auto *power = house->SuperWeapon[i];
			if (!power || !power->Is_Present()) continue;
			++granted;
			if (power->Is_Ready()) ++ready;
		}
		record.peakBuildings = MAX(record.peakBuildings, buildings);
		record.peakFactories = MAX(record.peakFactories, factories);
		record.peakMiners = MAX(record.peakMiners, miners);
		record.peakRefineries = MAX(record.peakRefineries, refineries);
		record.powered |= house->Power > 0;
		const bool defeated = house->IsDefeated || house->IsToDie || house->IsToLose;
		const bool income = record.peakRefineries && record.peakMiners &&
			record.ore > 0 && record.lastOre > record.firstOre;
		const bool base = record.peakBuildings >= 3 && record.peakFactories && record.powered;
		const bool production = house->CreditsSpent > 0 && record.produced > 0;
		// A working economy is historical evidence. Never require that a
		// specific miner, factory or combat unit survive until the cutoff.
		const bool healthy = base && income && production;
		const bool underAttack = house->BuildingsLost > 0 && (record.peakBuildings > buildings ||
			record.peakFactories > factories || record.peakRefineries > refineries);
		// The first or last tick may land on an eighth-frame boundary.
		const int expectedTicks = Edition::IsRA2() ? elapsed : elapsed / 8;
		const bool wrongRate = !defeated && abs(record.productionTicks - expectedTicks) > 1;
		const bool failed = elapsed >= 7200 && !healthy && !defeated && !underAttack;
		DebugString("TEST economy frame=%d ai=%d country=%s cash=%ld spent=%u power=%d/%d buildings=%d yards=%d factories=%d refineries=%d miners=%d combat=%d produced=%d ore=%lld first=%d last=%d supers=%d ready=%d lost=%d/%d peak=%d/%d/%d/%d ticks=%d status=%s\n",
			elapsed, int(house->HeapID), (const char *)house->Class->IniName, house->Available_Money(),
			house->CreditsSpent, house->Power, house->Drain, buildings, yards, factories, refineries, miners,
			combat, record.produced, record.ore, record.firstOre, record.lastOre, granted, ready,
			house->BuildingsLost, house->UnitsLost, record.peakBuildings, record.peakFactories,
			record.peakRefineries, record.peakMiners, record.productionTicks,
			wrongRate ? "wrong-rate" : defeated ? "defeated" : healthy ? "ok" :
				underAttack ? "battle-loss" : failed ? "stalled" : "starting");
		valid &= !wrongRate && !failed;
	}
	return valid;
}

namespace {
// The smoke test owns the off-map instances. Some of their settings live
// on shared type objects, so restore them even if an assertion fails.
template<class T>
struct TemporarySetting {
	T &field;
	T saved;
	TemporarySetting(T &field, T value) : field(field), saved(field) { field = value; }
	~TemporarySetting() { field = saved; }
};

// Exercise the normal INI reader, crate pickup and the same integer
// conversions used by moving and firing units. Restore nearby recipients too.
bool Check_Crate_Bonuses()
{
	int crate = 0;
	while (crate < OverlayTypes.Count() && (!OverlayTypes[crate] ||
		!OverlayTypes[crate]->IsCrate)) ++crate;
	if (crate == OverlayTypes.Count()) {
		DebugString("TEST crate type unavailable, overlays=%d\n", crate);
		return false;
	}
	TemporarySetting<bool> noTrigger(OverlayTypes[crate]->IsCrateTrigger, false);
	auto &layer = DisplayClass::Layer[LAYER_GROUND];
	UnitClass *unit = nullptr;
	std::vector<std::pair<double *, double>> biases;
	for (int i = 0; i < layer.Count(); ++i) {
		auto *obj = layer[i];
		if (!obj || !obj->Is_Techno()) continue;
		auto *techno = static_cast<TechnoClass *>(obj);
		biases.emplace_back(&techno->ArmorBias, techno->ArmorBias);
		biases.emplace_back(&techno->FirepowerBias, techno->FirepowerBias);
		if (obj->Is_Foot()) {
			auto *foot = static_cast<FootClass *>(techno);
			biases.emplace_back(&foot->SpeedBias, foot->SpeedBias);
		}
		if (!unit && obj->Fetch_RTTI() == RTTI_UNIT && techno->House && techno->House->Class &&
			obj->IsDown && !obj->IsInLimbo) unit = static_cast<UnitClass *>(techno);
	}
	if (!unit) {
		DebugString("TEST crate missing vehicle layer=%d units=%d\n", layer.Count(), Units.Count());
		return false;
	}
	auto &cell = Map[unit->Get_Coord()];
	TemporarySetting<GameType> solo(Session.Type, GAME_NORMAL);
	TemporarySetting<OverlayType> overlay(cell.Overlay, static_cast<OverlayType>(crate));
	TemporarySetting<unsigned char> crateType(cell.OverlayData, CRATE_SPEED);
	TemporarySetting<int> radius(Rule->CrateRadius, 2 * CELL_LEPTON_W);
	TemporarySetting<MPHType> maxSpeed(unit->Class->MaxSpeed, static_cast<MPHType>(16));
	TemporarySetting<double> throttle(unit->Speed, 0.5);
	TemporarySetting<float> speedFactor(unit->House->Class->SpeedUnitsMult, 1.0f);
	TemporarySetting<float> armorFactor(unit->House->Class->ArmorUnitsMult, 1.0f);
	TemporarySetting<double> firepower(unit->House->FirepowerBias, 1.0);
	TemporarySetting<VeterancyClass> rookie(unit->Veterancy, VeterancyClass());
	TemporarySetting<HousesType> flag(unit->Flagged, HOUSE_NONE);
	TemporarySetting<int> maxDamage(Rule->MaxDamage, 100000);
	decltype(Powerups::Weights) weights;
	decltype(Powerups::Anims) anims;
	decltype(Powerups::Naval) naval;
	decltype(Powerups::Arguments) arguments;
	std::memcpy(weights, Powerups::Weights, sizeof(weights));
	std::memcpy(anims, Powerups::Anims, sizeof(anims));
	std::memcpy(naval, Powerups::Naval, sizeof(naval));
	std::memcpy(arguments, Powerups::Arguments, sizeof(arguments));

	WarheadTypeClass warhead("CrateWH");
	WeaponTypeClass gun("CrateGun");
	gun.WarheadPtr = &warhead;
	gun.Attack = 1;
	CCINIClass ini;
	ini.Put_String("Powerups", "Speed", "1,none,no,-268435440");
	ini.Put_String("Powerups", "Firepower", "1,none,no,-429490176000%");
	ini.Put_String("Powerups", "Armor", "1,none,no,-0.000000000931322574615478515625");
	unit->ArmorBias = unit->SpeedBias = unit->FirepowerBias = 1;
	bool ok = Rule->Powerups(ini);
	auto pickup = [&](CrateType bonus) {
		cell.Overlay = static_cast<OverlayType>(crate);
		cell.OverlayData = static_cast<unsigned char>(bonus);
		return cell.Goodie_Check(unit);
	};
	ok &= pickup(CRATE_SPEED);
	const int speed = unit->Current_Speed();
	ok &= pickup(CRATE_FIREPOWER);
	const int attack = unit->Estimate_Damage(unit, &gun);
	unit->FirepowerBias = 1;
	gun.Attack = 3;
	ok &= pickup(CRATE_ARMOR);
	const int armor = unit->Estimate_Damage(unit, &gun);
	gun.Attack = -20;
	const int healing = unit->Estimate_Damage(unit, &gun);
	DebugString("TEST crate overflow speed=%d firepower=%d armor=%d repair=%d\n", speed, attack, armor, healing);
	ok &= speed == 128 && attack == 65536 && armor == Rule->MaxDamage && healing == -20;
	std::memcpy(Powerups::Weights, weights, sizeof(weights));
	std::memcpy(Powerups::Anims, anims, sizeof(anims));
	std::memcpy(Powerups::Naval, naval, sizeof(naval));
	std::memcpy(Powerups::Arguments, arguments, sizeof(arguments));
	for (auto &bias : biases) *bias.first = bias.second;
	return ok;
}

bool Check_Cloning_Vat(BuildingClass *building, InfantryClass *soldier)
{
	auto *type = building->Class;
	TemporarySetting<bool> selectable(type->IsSelectable, true);
	TemporarySetting<bool> cloning(type->Cloning, true);
	TemporarySetting<bool> grinding(type->Grinding, false);
	TemporarySetting<bool> hospital(type->IsHospital, false);
	TemporarySetting<bool> armory(type->IsArmory, false);
	TemporarySetting<bool> occupiable(type->CanBeOccupied, false);
	TemporarySetting<int> seats(type->MaxPassengers, 0);
	TemporarySetting<decltype(type->UndeploysInto)> deployed(type->UndeploysInto, nullptr);
	TemporarySetting<bool> engineer(soldier->Class->IsEngineer, false);
	TemporarySetting<bool> selectableNow(building->IsSelected, false);
	TemporarySetting<bool> loan(soldier->IsALoaner, false);
	// The temporary building lives outside the revealed playfield. The
	// campaign fog override in FootClass would turn both orders into Move.
	TemporarySetting<decltype(Session.Type)> sessionType(Session.Type, GAME_SKIRMISH);
	const auto cloningOrder = soldier->What_Action(building, true);
	type->Cloning = false;
	type->Grinding = true;
	const auto grindingOrder = soldier->What_Action(building, true);
	const bool valid = (cloningOrder == ACTION_EATEN) == Edition::IsRA2() &&
		(grindingOrder == ACTION_EATEN) != Edition::IsRA2();
	if (!valid) DebugString("TEST vat orders cloning=%d grinding=%d eaten=%d selectable=%d player=%d\n",
		int(cloningOrder), int(grindingOrder), int(ACTION_EATEN), int(building->CanBeSelected()), int(soldier->House->Is_Player_Control()));
	return valid;
}

bool Check_Garrison_Fire(BuildingClass *building, InfantryClass *soldier)
{
	auto *type = building->Class;
	BulletTypeClass projectile("TestGarrisonShot");
	WeaponTypeClass primary("TestGarrisonA"), secondary("TestGarrisonB");
	primary.Bullet = secondary.Bullet = &projectile;
	primary.WarheadPtr = secondary.WarheadPtr = Rule->C4Warhead;
	primary.Burst = secondary.Burst = 1;
	primary.ROF = secondary.ROF = 60;
	TemporarySetting<WeaponTypeClass *> first(type->Weapons[0].Weapon, &primary);
	TemporarySetting<WeaponTypeClass *> second(type->Weapons[1].Weapon, &secondary);
	TemporarySetting<bool> occupiable(type->CanBeOccupied, true);
	TemporarySetting<bool> useSoldierWeapon(type->CanOccupyFire, false);
	TemporarySetting<bool> overpowered(building->IsOverpowered, false);
	TemporarySetting<bool> gatling(type->IsGattling, false);
	TemporarySetting<int> turrets(type->TurretCount, 0);
	TemporarySetting<decltype(building->UpgradeLevel)> upgrades(building->UpgradeLevel, 0);
	TemporarySetting<decltype(building->House->ROFBias)> rof(building->House->ROFBias, 1);
	TemporarySetting<int> burst(building->BurstIndex, 1);
	TemporarySetting<int> ammo(building->Ammo, -1);
	TemporarySetting<HousesType> side(soldier->House->ActLike, HOUSE_GOOD);
	TemporarySetting<bool> lock(Scen->RandomNumber.IsLocked, true);
	if (!building->Occupants.Resize(2) || !building->Occupants.Add(soldier)) {
		DebugString("TEST garrison allocation failed\n");
		return false;
	}
	const int allied = building->What_Weapon_Should_I_Use(nullptr);
	const int one = building->Rearm_Delay(0);
	soldier->House->ActLike = HOUSE_BAD;
	const int soviet = building->What_Weapon_Should_I_Use(nullptr);
	// Only the count and the first occupant's side are observed here.
	bool valid = building->Occupants.Add(soldier);
	const int two = building->Rearm_Delay(0);
	building->Occupants.Delete_All();
	valid &= allied == 0 && soviet == (Edition::IsRA2() ? 1 : 0) &&
		one > 1 && two == (Edition::IsRA2() ? one / 2 : one);
	if (!valid) DebugString("TEST garrison weapons=%d,%d delays=%d,%d\n", allied, soviet, one, two);
	return valid;
}

bool Check_Naval_Targeting(BuildingClass *attacker, InfantryClass *target)
{
	// The INI numbers select the naval weapon policy. Reuse the two
	// off-map instances so this cannot launch aircraft or move the RNG.
	auto *sourceType = attacker->Class;
	auto *targetType = target->Class;
	TemporarySetting<int> policy(sourceType->NavalTargeting, 0);
	TemporarySetting<bool> underwater(targetType->Underwater, true);
	TemporarySetting<bool> organic(targetType->Organic, false);
	TemporarySetting<bool> unnatural(targetType->Unnatural, false);
	TemporarySetting<CloakType> cloak(target->Cloak, CLOAKED);
	if (attacker->SelectNavalTargeting(target) != -1) return false;
	target->Cloak = UNCLOAKED;
	if (attacker->SelectNavalTargeting(target) != 0) return false;
	sourceType->NavalTargeting = 1;
	if (attacker->SelectNavalTargeting(target) != 1) return false;
	sourceType->NavalTargeting = 2;
	if (attacker->SelectNavalTargeting(target) != 0) return false;
	targetType->Underwater = false;
	if (attacker->SelectNavalTargeting(target) != -1) return false;
	sourceType->NavalTargeting = 3;
	targetType->Unnatural = true;
	if (attacker->SelectNavalTargeting(target) != (Edition::IsRA2() ? 0 : 1)) return false;
	targetType->Organic = true;
	return attacker->SelectNavalTargeting(target) == 1;
}

bool Check_Rule_Detach()
{
	// Isolate the reference table. No loaded game object is detached or destroyed.
	if (Warheads.Count() < 2 || BuildingTypes.Count() < 2 || !UnitTypes.Count() ||
		!OverlayTypes.Count() || !VoxelAnimTypes.Count()) return false;
	RulesClass rules;
	rules.C4Warhead = Warheads[0];
	rules.CrushWarhead = Warheads[1];
	rules.Detach(Warheads[1]);
	if (rules.CrushWarhead || rules.C4Warhead != Warheads[0]) return false;

	rules.ThirdPowerPlant = BuildingTypes[0];
	rules.PrismType = BuildingTypes[1];
	rules.PrerequisiteProcAlternate = UnitTypes[0];
	rules.Detach(UnitTypes[0]);
	if (rules.PrerequisiteProcAlternate || rules.ThirdPowerPlant != BuildingTypes[0]) return false;
	rules.Detach(BuildingTypes[1]);
	if (rules.PrismType || rules.ThirdPowerPlant != BuildingTypes[0]) return false;

	rules.CrateImg = rules.WoodCrateImg = rules.WaterCrateImg = OverlayTypes[0];
	rules.Detach(OverlayTypes[0]);
	if (rules.CrateImg || rules.WoodCrateImg || rules.WaterCrateImg) return false;
	if (!rules.ExplosiveVoxelDebris.Add(VoxelAnimTypes[0]) ||
		!rules.ExplosiveVoxelDebris.Add(VoxelAnimTypes[0]) ||
		!rules.BarrelDebris.Add(VoxelAnimTypes[0])) return false;
	rules.Detach(VoxelAnimTypes[0]);
	return !rules.ExplosiveVoxelDebris.Count() && !rules.BarrelDebris.Count();
}

bool Check_Turret_Rotation()
{
	// Validate_Logic creates its temporary vehicle last. Keep this check off-map.
	UnitClass *vehicle = nullptr;
	for (int i = Units.Count() - 1; i >= 0; --i) {
		if (Units[i] && Units[i]->IsInLimbo && !Units[i]->IsUnderEMP()) {
			vehicle = Units[i];
			break;
		}
	}
	if (!vehicle) {
		DebugString("TEST edition turret missing off-map vehicle\n");
		return false;
	}
	TemporarySetting<bool> equipped(vehicle->Class->IsTurretEquipped, true);
	TemporarySetting<bool> spinning(vehicle->Class->TurretSpins, true);
	TemporarySetting<AbstractClass *> target(vehicle->TarCom, nullptr);
	TemporarySetting<AbstractClass *> destination(vehicle->NavCom, nullptr);
	TemporarySetting<FacingClass> hull(vehicle->PrimaryFacing, FacingClass(1));
	TemporarySetting<FacingClass> turret(vehicle->SecondaryFacing, FacingClass(1));
	TemporarySetting<bool> rotating(vehicle->IsRotating, false);
	TemporarySetting<int> turning(vehicle->TurretIsRotating, 0);
	TemporarySetting<int> lastFire(vehicle->LastFireBulletFrame, ::Frame);
	TemporarySetting<int> delay(Rule->GuardAreaTargetingDelay, 10);
	vehicle->Rotation_AI();
	const Dir256 current = vehicle->SecondaryFacing.Current().As_Dir256();
	const Dir256 desired = vehicle->SecondaryFacing.Desired().As_Dir256();
	const bool moving = vehicle->SecondaryFacing.Is_Rotating();

	// The same frame as the last shot, face east with a stationary north turret.
	vehicle->Class->TurretSpins = false;
	vehicle->SecondaryFacing = FacingClass(1);
	vehicle->PrimaryFacing.Set(DIR_E);
	vehicle->Rotation_AI();
	const Dir256 returning = vehicle->SecondaryFacing.Desired().As_Dir256();
	DebugString("TEST edition turret current=%d desired=%d moving=%d return=%d\n",
		current, desired, moving, returning);
	return desired == DIR_STEP_32 && moving != Edition::IsRA2() &&
		current == (Edition::IsRA2() ? DIR_STEP_32 : DIR_N) &&
		returning == (Edition::IsRA2() ? DIR_E : DIR_N);
}

bool Check_Building_Power(BuildingClass *building)
{
	auto *type = building->Class;
	TemporarySetting<int> production(building->House->Power, 0);
	TemporarySetting<int> load(building->House->Drain, 50);
	TemporarySetting<int> drain(type->Drain, 50);
	TemporarySetting<bool> powered(type->IsPowered, true);
	TemporarySetting<bool> special(type->PoweredSpecial, false);
	TemporarySetting<bool> toggle(type->IsCanTogglePower, true);
	TemporarySetting<bool> engineer(type->NeedsEngineer, false);
	TemporarySetting<bool> switchedOn(building->IsOn, true);
	TemporarySetting<MissionType> mission(building->CurrentMission, MISSION_GUARD);
	const bool lowPower = building->IsPowerOnline();
	type->IsCanTogglePower = false;
	const bool fixedPower = building->IsPowerOnline();
	type->IsCanTogglePower = true;
	building->House->Power = 50;
	const bool normal = building->IsPowerOnline();
	building->CurrentMission = MISSION_CONSTRUCTION;
	const bool buildingUp = building->IsPowerOnline();
	building->CurrentMission = MISSION_DECONSTRUCTION;
	const bool selling = building->IsPowerOnline();
	DebugString("TEST edition power low=%d fixed=%d normal=%d building=%d selling=%d\n",
		lowPower, fixedPower, normal, buildingUp, selling);
	return !lowPower && normal && fixedPower == Edition::IsRA2() &&
		buildingUp == Edition::IsRA2() && selling == Edition::IsRA2();
}

bool Check_Guard_Area(BuildingClass *point, InfantryClass *soldier)
{
	// Use the real mission handler without pathfinding or acquiring map objects.
	// Distance() subtracts the building footprint from its centre distance.
	const int footprint = (point->Class->Width() + point->Class->Height()) * (CELL_LEPTON / 4);
	TemporarySetting<Coord> position(soldier->Position,
		point->Center_Coord() + Coord(7 * CELL_LEPTON + footprint, 0, 0));
	TemporarySetting<MissionType> mission(soldier->CurrentMission, MISSION_GUARD_AREA);
	TemporarySetting<MissionType> queue(soldier->MissionQueue, MISSION_NONE);
	TemporarySetting<AbstractClass *> guard(soldier->ArchivedTarget, point);
	TemporarySetting<AbstractClass *> target(soldier->TarCom, nullptr);
	TemporarySetting<AbstractClass *> destination(soldier->NavCom, nullptr);
	TemporarySetting<bool> skipMove(soldier->IsMoveToSkipped, true);
	TemporarySetting<bool> firing(soldier->IsFiring, false);
	TemporarySetting<decltype(soldier->IdleTimer)> idle(soldier->IdleTimer, 30);
	TemporarySetting<decltype(soldier->TargetingTimer)> scan(soldier->TargetingTimer, 30);
	TemporarySetting<decltype(soldier->Class->ThreatRange)> range(soldier->Class->ThreatRange, 4 * CELL_LEPTON);
	TemporarySetting<bool> melee(soldier->Class->CloseRange, true);
	TemporarySetting<bool> lock(Scen->RandomNumber.IsLocked, true);
	const int normal = soldier->Current_Mission_Control().Normal_Delay() + 1;
	const int farDelay = soldier->FootClass::Do_MISSION_GUARD_AREA();
	const bool returning = soldier->NavCom == point;

	// A queued mission may already have cleared the guard point. Only YR
	// shortens the polling interval for a melee target two cells away.
	soldier->NavCom = soldier->ArchivedTarget = nullptr;
	soldier->MissionQueue = MISSION_MOVE;
	soldier->Position = point->Center_Coord() + Coord(2 * CELL_LEPTON, 0, 0);
	soldier->TarCom = point;
	const int nearDelay = soldier->FootClass::Do_MISSION_GUARD_AREA();

	// Keep Approach_Target from starting a real path during the attack test.
	TemporarySetting<bool> skipPath(soldier->ShouldLoseTargetNow, true);
	soldier->CurrentMission = MISSION_ATTACK;
	const int attack = soldier->Current_Mission_Control().Normal_Delay();
	const int attackDelay = soldier->FootClass::Do_MISSION_ATTACK();
	DebugString("TEST guard area return=%d delays=%d/%d normal=%d attack=%d/%d\n",
		returning, farDelay, nearDelay, normal, attackDelay, attack);
	return returning == Edition::IsRA2() && farDelay == normal &&
		nearDelay == (Edition::IsRA2() ? normal : normal / 6) &&
		attackDelay == (Edition::IsRA2() ? attack : attack / 2);
}

bool Check_Control_On_Defeat()
{
	const auto gi = InfantryTypeClass::From_Name("E1");
	const auto yuri = InfantryTypeClass::From_Name("YURI");
	if (gi == INFANTRY_NONE || yuri == INFANTRY_NONE) return false;

	// Only destroy objects of a disposable house. Construct both houses
	// without a type so they do not register in the scenario's AI lists.
	if (Houses.Count() + 2 > int(ARRAY_SIZE(PlayerPtr->UnitsKilled))) {
		DebugString("TEST control defeat skipped, no free house slots\n");
		return true;
	}
	HouseClass *civilian = nullptr;
	const auto side = SideClass::From_Name("Civilian");
	for (int i = 0; i < Houses.Count(); ++i) {
		if (Houses[i]->Class->Side == side) { civilian = Houses[i]; break; }
	}
	HouseClass original, captor;
	original.Class = captor.Class = PlayerPtr->Class;
	captor.IsHuman = true;
	InfantryClass controller(InfantryTypes[yuri], &captor);
	auto *manager = controller.CaptureManager;
	if (!manager) return false;
	auto *soldier = new InfantryClass(InfantryTypes[gi], &original);
	bool valid = manager->CaptureUnit(soldier) && soldier->MindControlledBy == &controller &&
		soldier->House == &captor && soldier->GetOriginalOwner() == &original;
	if (valid) original.Blowup_All();

	// A fatal hit can either remove the object or leave a death animation.
	const bool present = Technos.ID(soldier) >= 0;
	const bool dead = !present || soldier->Strength <= 0;
	const int nodes = manager->GetControlledCount();
	if (Edition::IsRA2() || !civilian) {
		valid = valid && dead && nodes == 0;
	} else {
		auto *owner = present ? soldier->GetOriginalOwner() : nullptr;
		valid = valid && !dead && nodes == 1 && soldier->House == &captor &&
			owner == civilian;
		manager->FreeAll();
		valid = valid && soldier->House == owner && !soldier->MindControlledBy && !manager->GetControlledCount();
	}
	if (present) delete soldier;
	DebugString("TEST control defeat dead=%d nodes=%d cleared=%d valid=%d\n",
		dead, nodes, !manager->GetControlledCount(), valid);
	return valid && !manager->GetControlledCount();
}

bool Check_Infantry_Reacquisition()
{
	const auto giType = InfantryTypeClass::From_Name("E1");
	const auto enemyType = InfantryTypeClass::From_Name("E2");
	const auto yuriType = InfantryTypeClass::From_Name("YURI");
	if (giType == INFANTRY_NONE || enemyType == INFANTRY_NONE || yuriType == INFANTRY_NONE) return false;
	HouseClass *enemy = nullptr;
	for (int i = 0; i < Houses.Count(); ++i) {
		auto *house = Houses[i];
		if (!house || !house->Class || PlayerPtr->Is_Ally(house)) continue;
		// Evaluate_Object also permits hostile passive houses in campaigns.
		if (!house->Class->IsMultiplayPassive) {
			enemy = house;
			break;
		}
		if (Session.Type == GAME_NORMAL) enemy = house;
	}
	if (!enemy) return false;

	// Place one hostile conscript in an empty cell. Keep the other test actors
	// off the map to avoid revealing terrain or scoring an actual capture.
	InfantryClass candidate(InfantryTypes[enemyType], enemy);
	InfantryClass previous(InfantryTypes[enemyType], enemy);
	InfantryClass controller(InfantryTypes[yuriType], PlayerPtr);
	InfantryClass gi(InfantryTypes[giType], PlayerPtr);
	TemporarySetting<int> scans(TargetScan, 0);
	gi.CurrentMission = MISSION_ATTACK;
	gi.Doing = DO_DEPLOYED;
	for (int i = 0; i < Map.Array.Length(); ++i) {
		auto *cell = Map.Array[i];
		if (!cell || cell->IsUnderBridge || !Map.In_Local_Radar(cell) || cell->Cell_Occupier() ||
			!cell->Is_Clear_To_Move(candidate.Class->Speed, false, false)) continue;
		const Cell origin = cell->CellID + Cell(1, 0);
		if (!Map.In_Local_Radar(origin) || Map[origin].Height != cell->Height || Map[origin].Cell_Occupier()) continue;
		if (!candidate.Unlimbo(cell->Cell_Coord(), DIR_N)) continue;
		gi.Position = Map[origin].Cell_Coord();
		break;
	}
	candidate.IsDiscoveredByPlayer = true;
	candidate.CurrentMission = MISSION_GUARD;
	if (candidate.IsInLimbo || !gi.IsDeployed() ||
		gi.Greatest_Threat(THREAT_RANGE, gi.PositionCoord, false) != &candidate) {
		DebugString("TEST reacquire fixture failed limbo=%d deployed=%d\n", candidate.IsInLimbo, gi.IsDeployed());
		return false;
	}

	// A valid old target must survive even though another enemy is available.
	previous.Position = candidate.PositionCoord;
	gi.MindControlledBy = &controller;
	gi.TarCom = &previous;
	TargetScan = 0;
	gi.Reacquire_Target();
	const bool retained = gi.TarCom == &previous && TargetScan == 0;
	previous.Position = gi.PositionCoord + Coord(16 * CELL_LEPTON, 0, 0);
	gi.Do_MISSION_ATTACK();
	const bool controlled = gi.TarCom == (Edition::IsRA2() ? nullptr : &candidate);
	const int controlScans = TargetScan;
	gi.CurrentMission = MISSION_GUARD;
	gi.TarCom = nullptr;
	gi.Path[0] = FACING_N;
	gi.IsOverpowering = true;
	gi.Reacquire_Target();
	const bool idle = gi.TarCom == (Edition::IsRA2() ? nullptr : &candidate) &&
		gi.Path[0] == FACING_NONE && !gi.IsOverpowering;

	// With no target on either side, only 1.006 still calls Assign_Target.
	gi.MindControlledBy = nullptr;
	gi.TarCom = nullptr;
	gi.Path[0] = FACING_N;
	gi.IsOverpowering = true;
	{
		TemporarySetting<bool> holdFire(gi.Class->IsNoAutoFire, true);
		gi.Reacquire_Target();
	}
	const bool empty = !gi.TarCom && gi.Path[0] == (Edition::IsRA2() ? FACING_NONE : FACING_N) &&
		gi.IsOverpowering == !Edition::IsRA2();
	gi.TarCom = &previous;
	TargetScan = 0;
	gi.Reacquire_Target();
	const bool normal = gi.TarCom == &candidate && TargetScan == 1;
	DebugString("TEST reacquire retained=%d controlled=%d scans=%d idle=%d empty=%d normal=%d\n",
		retained, controlled, controlScans, idle, empty, normal);
	return retained && controlled && controlScans == (Edition::IsRA2() ? 0 : 1) && idle && empty && normal;
}

bool Check_Bomb_Animation()
{
	TemporarySetting<int> duration(Rule->IvanTimedDelay, 450);
	TemporarySetting<int> flicker(Rule->IvanIconFlickerRate, 8);
	BombClass bomb;
	bomb.DeathBomb = FALSE;
	const int alternate = ::Frame % 16 >= 8 ? 1 : 0;
	for (int pair = 0; pair < 6; ++pair) {
		bomb.PlantingFrame = ::Frame - pair * 75;
		if (bomb.Get_Current_Flicker_Frame() != pair * 2 + alternate) return false;
	}
	Rule->IvanTimedDelay = 3;
	Rule->IvanIconFlickerRate = 0;
	bomb.PlantingFrame = ::Frame - 1;
	if (bomb.Get_Current_Flicker_Frame() != 2) return false;
	bomb.PlantingFrame = ::Frame - 7;
	if (bomb.Get_Current_Flicker_Frame() != 11) return false;
	bomb.DeathBomb = TRUE;
	return bomb.Get_Current_Flicker_Frame() == 12;
}

bool Check_Spy_Events(InfantryClass *spy)
{
	// A skirmish can have multiple players with the same country. These
	// mission parameters use the first house for that country.
	const auto country = PlayerPtr->Class->House;
	auto *house = HouseClass::House_From_HousesType(country);
	if (!house || country == HOUSE_NONE) return false;
	TemporarySetting<bool> debug(Debug_Map, false);
	TemporarySetting<HouseClass *> owner(spy->DisguisedAsHouse, house);
	TemporarySetting<ObjectTypeClass *> disguise(spy->Disguise, spy->Class);
	TEventClass event;
	CDTimerClass<FrameTimerClass> timer;
	auto check = [&](TEventType signal, bool expected, bool remember) {
		bool tripped = false;
		const bool result = event(signal, PlayerPtr, spy, timer, tripped, nullptr);
		return result == expected && tripped == remember;
	};

	const bool original = Edition::IsRA2();
	event.Event = TEVENT_SPY_AS_HOUSE;
	event.Data.House = country;
	if (!check(TEVENT_SPY_AS_HOUSE, true, original) || !check(TEVENT_SPIED, !original, false)) return false;
	event.Data.House = HOUSE_NONE;
	if (!check(TEVENT_SPY_AS_HOUSE, false, false)) return false;
	event.Event = TEVENT_SPY_AS_INFANTRY;
	event.Data.Value = spy->Class->Fetch_Heap_ID();
	if (!check(TEVENT_SPY_AS_INFANTRY, true, original) || !check(TEVENT_SPY_AS_HOUSE, !original, false)) return false;
	++event.Data.Value;
	if (!check(TEVENT_SPY_AS_INFANTRY, false, false)) return false;
	event.Event = TEVENT_PLAYER_ENTERED;
	event.Data.House = HOUSE_NONE;
	return check(TEVENT_PLAYER_ENTERED, true, true) &&
		event.Get_Event_House() == (original ? nullptr : PlayerPtr);
}
}

bool Check_Edition_Interactions(BuildingClass *building, InfantryClass *passenger)
{
	if (!building || !passenger || !PlayerPtr || !Scen || !Rule || !Rule->C4Warhead ||
		building->GetOccupantCount()) {
		DebugString("TEST edition interaction setup failed c4=%d occupants=%d\n",
			int(Rule && Rule->C4Warhead), building ? building->GetOccupantCount() : -1);
		return false;
	}
	DebugString("TEST edition interactions building=%s passenger=%s\n", building->Class->Name(), passenger->Class->Name());
	TemporarySetting<HouseClass *> buildingOwner(building->House, PlayerPtr);
	TemporarySetting<HouseClass *> soldierOwner(passenger->House, PlayerPtr);
	if (!Check_Cloning_Vat(building, passenger)) return false;
	DebugString("TEST edition vat orders checked\n");
	if (!Check_Garrison_Fire(building, passenger)) return false;
	DebugString("TEST edition cloning and garrison orders checked\n");
	if (!Check_Naval_Targeting(building, passenger)) return false;
	DebugString("TEST edition submarine and organic weapons checked\n");
	if (!Check_Guard_Area(building, passenger)) return false;
	if (!Check_Infantry_Reacquisition()) return false;
	if (!Check_Control_On_Defeat()) return false;
	if (!Check_Turret_Rotation()) return false;
	if (!Check_Building_Power(building)) return false;
	if (!Check_Rule_Detach()) return false;
	DebugString("TEST edition rule detach checked\n");
	if (!Check_Crate_Bonuses()) return false;
	if (!Check_Bomb_Animation()) return false;
	DebugString("TEST edition bomb frames checked\n");
	if (!Check_Spy_Events(passenger)) return false;
	DebugString("TEST edition spy and cell events checked\n");
	return true;
}

static bool Check_Trigger_Conditions()
{
	for (auto type : {TEVENT_SPY_AS_HOUSE, TEVENT_SPY_AS_INFANTRY}) {
		const int expected = Edition::IsRA2() ? ATTACH_CELL : (ATTACH_CELL | ATTACH_OBJECT);
		if (Attaches_To(type) != expected) return false;
	}
	if (Attaches_To(TEVENT_POWER_FULL) != (Edition::IsRA2() ? ATTACH_NONE : ATTACH_HOUSE)) return false;
	TEventClass event;
	for (auto type : {TEVENT_PLAYER_ENTERED, TEVENT_ATTACKED, TEVENT_ATTACKED_BY}) {
		event.Event = type;
		if (event.Is_To_Flag_As_Tripped()) return false;
	}
	for (auto type : {TEVENT_SPY_AS_HOUSE, TEVENT_SPY_AS_INFANTRY, TEVENT_BRIDGE_DESTROYED}) {
		event.Event = type;
		if (event.Is_To_Flag_As_Tripped() != Edition::IsRA2()) return false;
	}
	TActionClass action;
	action.Action = TACTION_BEGIN_AI_TRIGGERS;
	action.Data.House = HOUSE_NONE;
	return action(PlayerPtr, nullptr, nullptr, CELL_NONE) == Edition::IsRA2();
}

static bool Check_Player_Defeat()
{
	const int sides = Edition::IsRA2() ? 2 : 3;
	if (Rule->BaseUnit.Count() < sides) return false;
	CounterClass units;
	if (!HouseDefeat::Short_Game(0, units, *Rule) || HouseDefeat::Short_Game(1, units, *Rule)) return false;
	for (int i = 0; i < sides; ++i) {
		if (!Rule->BaseUnit[i]) return false;
		units.Increment(Rule->BaseUnit[i]->HeapID);
		if (HouseDefeat::Short_Game(0, units, *Rule)) return false;
		units.Clear();
	}
	if (!Edition::IsRA2()) return true;
	if (Rule->HarvesterUnit.Count() < 2 || !Rule->HarvesterUnit[0] || !Rule->HarvesterUnit[1]) return false;
	for (int i = 0; i < 2; ++i) units.Increment(Rule->HarvesterUnit[i]->HeapID);
	return HouseDefeat::RA2_Long_Game(0, 0, 0, 2, true, units, *Rule) &&
		!HouseDefeat::RA2_Long_Game(0, 0, 0, 2, false, units, *Rule) &&
		!HouseDefeat::RA2_Long_Game(0, 0, 0, 3, true, units, *Rule) &&
		!HouseDefeat::RA2_Long_Game(0, 1, 0, 2, true, units, *Rule) &&
		!HouseDefeat::RA2_Long_Game(0, 0, 1, 2, true, units, *Rule);
}

static bool Check_Flash_Action()
{
	const char *entry = Edition::Select("115,9,1,0,0,0,0,30", "115,9,E1,0,0,0,0,30");
	IniText::Tokens fields(entry);
	TActionClass action;
	if (!action.Read_INI(fields)) return false;
	std::string rebuilt;
	action.Build_INI_Entry(rebuilt);
	if (rebuilt != entry) return false;
	if (!Edition::IsRA2()) return action.Data.Value == 30 && action.TechnoID == "E1";
	if (action.Data.Value != 1 || action.Value2 != 30) return false;
	IniText::Tokens invalid("115,9,E1,0,0,0,0,30");
	return !action.Read_INI(invalid);
}

static bool Check_Mind_Control()
{
	// The expansion supports an unlimited controller with a capacity
	// threshold. The same settings must never enable overload in GAME.EXE.
	CaptureManagerClass manager(nullptr, 4, true);
	return Edition::IsRA2()
		? manager.CanControlOnlyOne() && manager.MaxControlNodes == 1 && !manager.InfiniteMindControl
		: !manager.CanControlOnlyOne() && manager.MaxControlNodes == 4 && manager.InfiniteMindControl;
}

static bool Check_RA2_Prediction()
{
	const float savedAir = PlayerPtr->EnemyAirForcePrediction;
	const float savedArmor = PlayerPtr->EnemyArmorForcePrediction;
	const float savedInfantry = PlayerPtr->EnemyInfantryForcePrediction;
	PlayerPtr->EnemyAirForcePrediction = 1.0f;
	PlayerPtr->EnemyArmorForcePrediction = 0.0f;
	PlayerPtr->EnemyInfantryForcePrediction = 0.0f;
	PlayerPtr->Calculate_Enemy_Predictions();
	const bool balanced = PlayerPtr->EnemyAirForcePrediction == 0.33f &&
		PlayerPtr->EnemyArmorForcePrediction == 0.33f && PlayerPtr->EnemyInfantryForcePrediction == 0.33f;
	PlayerPtr->EnemyAirForcePrediction = savedAir;
	PlayerPtr->EnemyArmorForcePrediction = savedArmor;
	PlayerPtr->EnemyInfantryForcePrediction = savedInfantry;
	return balanced;
}

static bool Check_Tech_Action()
{
	if (!TechnoTypes.Count()) return false;
	// Both versions call this parameter type 9. The first field holds
	// an index in GAME.EXE and an INI name in GAMEMD.EXE.
	const char *entry = Edition::Select("106,9,0,0,0,0,0,7", "106,9,E1,0,0,0,0,7");
	IniText::Tokens fields(entry);
	TActionClass action;
	if (!action.Read_INI(fields)) return false;
	std::string rebuilt;
	action.Build_INI_Entry(rebuilt);
	if (rebuilt != entry) return false;
	if (!Edition::IsRA2()) return action.Data.Value == 7 && action.TechnoID == "E1";

	auto *type = TechnoTypes[0];
	const int oldLevel = type->Level;
	const bool wasDirty = PlayerPtr->IsRecalcNeeded;
	PlayerPtr->IsRecalcNeeded = false;
	type->Level = -1;
	const bool applied = action(PlayerPtr, nullptr, nullptr, Cell(0, 0));
	const bool changed = applied && type->Level == 7 && PlayerPtr->IsRecalcNeeded;
	type->Level = oldLevel;
	PlayerPtr->IsRecalcNeeded = wasDirty;
	action.Data.Value = TechnoTypes.Count();
	return changed && !action(PlayerPtr, nullptr, nullptr, Cell(0, 0));
}

static bool Check_Edition_Cursors()
{
	// Query both map and radar cursors without changing the live mouse state.
	const struct {
		MouseType cursor;
		int first, ra2Radar, yrRadar, ra2Rate;
	} cases[] = {
		{MOUSE_UNNAMED_FRAME_191, 191, 191, 191, 0},
		{MOUSE_UNNAMED_FRAME_199, 199, 199, 199, 0},
		{MOUSE_IVAN_BOMB, 204, 204, 204, 0},
		{MOUSE_PARA_DROP, 259, 259, 516, 0},
		{MOUSE_LIGHTNING_STORM, 279, 279, 514, 4},
		{MOUSE_NUCLEAR_BOMB, 319, 319, 513, 4},
		{MOUSE_IRON_CURTAIN, 346, 346, 346, 0},
		{MOUSE_CHRONOSPHERE, 357, 357, 357, 0},
		{MOUSE_ATTACK_MOVE, 404, 404, 63, 4},
		{MOUSE_CAN_ATTACK, 58, 63, 63, 4},
		{MOUSE_CAN_MOVE, 31, 42, 42, 4}
	};
	if (!MouseClass::MouseShapes) return false;
	const int count = MouseClass::MouseShapes->Get_Count();
	for (const auto &item : cases) {
		const int first = Map.Get_Mouse_Start_Frame(item.cursor, false);
		const int radar = Map.Get_Mouse_Start_Frame(item.cursor, true);
		const int rate = Map.Get_Mouse_Frame_Rate(item.cursor);
		if (first != item.first || first + Map.Get_Mouse_Frame_Count(item.cursor) > count ||
			radar != (Edition::IsRA2() ? item.ra2Radar : item.yrRadar) || radar >= count ||
			rate != (Edition::IsRA2() ? item.ra2Rate : 4)) {
			DebugString("TEST cursor %d first=%d radar=%d rate=%d shapes=%d failed\n", int(item.cursor), first, radar, rate, count);
			return false;
		}
	}
	DebugString("TEST edition radar cursors passed shapes=%d\n", count);
	return true;
}

// The mission damages both bridges in its opening sequence. Rebuild the first
// one at the save frame, after the trigger, and only inspect it on reload.
bool Check_Bridge_Snapshot(FILE *out, bool saving)
{
	if (!Edition::IsRA2() || _stricmp(Scen->ScenarioName, "ALL01T.MAP")) return false;
	const Cell span(62, 58);
	const int index = Map.Zone_Connection_Index(span, 0);
	if (index < 0 || !Map[span].IsUnderBridge) return false;
	if (saving) {
		Map.DestroyConcreteBridgeAt(span);
		if (Map[span].IsUnderBridge || Map.ZoneConnections[index].IsPassable || !Map.Can_Repair_Bridge(span)) return false;
		Map.Repair_Bridge(span);
	}
	const auto &bridge = Map.ZoneConnections[index];
	if (!Map[span].IsUnderBridge || !bridge.IsPassable) return false;

	// Two of the three lanes share the same pair of fine subzones. Record
	// both adjacency lists in order, so the roundtrip also checks tie breaks.
	const int from = Map.CellSubzones[Map.Get_Cell_Zone_Index(bridge.From)].SubzoneID[SUBZONE_FINE];
	const int to = Map.CellSubzones[Map.Get_Cell_Zone_Index(bridge.To)].SubzoneID[SUBZONE_FINE];
	if (from <= 0 || to <= 0 || from == to) return false;
	auto lanes = [out](int a, int b) {
		const auto &edges = Map.SubzoneTracking[SUBZONE_FINE][a].Connections;
		int count = 0;
		fprintf(out, "bridge %d", a);
		for (int i = 0; i < edges.Count(); ++i) {
			fprintf(out, " %d/%d", edges[i].SubzoneID, int(edges[i].IsCrossBlock));
			if (edges[i].SubzoneID == b && !edges[i].IsCrossBlock) ++count;
		}
		fputc('\n', out);
		return count;
	};
	return lanes(from, to) == 2 && lanes(to, from) == 2;
}

// Run against the loaded scenario, after all mission and mode INI layers.
// This check must not advance the simulation or consume a random number.
bool Check_Edition_Gameplay()
{
	if (!Check_Edition_Cursors()) return false;
	if (!Rule || !PlayerPtr || !Scen || Rule->HarvestersPerRefinery.Count() < DIFF_COUNT) return false;
	Begin_Economy_Checks();
	if (!Check_Trigger_Conditions()) return false;
	// Both stock INIs mention these earlier game mechanics. Only 1.006
	// registers their types, even if this map never places one.
	if (Edition::IsRA2()) {
		if (!Rule->UnloadingHarvester || !Rule->GDIHunterSeeker || !Rule->NodHunterSeeker ||
			!Rule->GDIPowerTurbine || !Rule->GDIFirestormGenerator || !Rule->DefaultFirestormExplosionSystem ||
			!Rule->FirestormWarhead || !Rule->VeinholeWarhead || !Rule->FirestormActiveAnim ||
			Rule->HSBuilding.Count() != 2 || Rule->HunterSeekerEmergeSpeed != 6 ||
			Rule->HunterSeekerAscentSpeed != 40 || Rule->HunterSeekerDescentSpeed != 50) return false;
	} else if (Rule->FirestormWarhead || Rule->VeinholeWarhead || Rule->GDIHunterSeeker || Rule->HSBuilding.Count()) {
		return false;
	}
	DebugString("TEST edition legacy rule references passed\n");
	DebugString("TEST edition animations bodies=%d clouds=%d bolts=%d parachute=%d\n",
		Rule->DeadBodies.Count(), Rule->WeatherConClouds.Count(), Rule->WeatherConBolts.Count(), int(Rule->Parachute != nullptr));
	// Stock data supplies these in different sections. Merely avoiding
	// division by zero when the lists are empty would hide a parser bug.
	if (!Rule->DeadBodies.Count() || !Rule->WeatherConClouds.Count() ||
		!Rule->WeatherConBolts.Count() || !Rule->Parachute) return false;
	if (!Check_Player_Defeat() || !Check_Tech_Action() || !Check_Flash_Action() || !Check_Mind_Control()) return false;
	if (!Edition::IsRA2()) {
		// The expansion reads faction-specific defense lists and difficulty
		// settings. It must not go through the two-side fallback.
		return Rule->ThirdBaseDefenses.Count() > 0 && Rule->AIForcePredictionFudge.Count() >= DIFF_COUNT;
	}
	if (!Check_RA2_Prediction()) return false;
	for (int i = 0; i < TechnoTypes.Count(); ++i) {
		const auto *type = TechnoTypes[i];
		if (type->ImmuneToPsionicWeapons != type->ImmuneToPsionics) return false;
	}
	for (int i = 1; i < DIFF_COUNT; ++i) {
		if (Rule->HarvestersPerRefinery[i] != Rule->HarvestersPerRefinery[0]) return false;
	}
	int miners = 0, refineries = 0, defenses = 0;
	for (int i = 0; i < UnitTypes.Count(); ++i) {
		const auto *type = UnitTypes[i];
		if (type->Harvester != type->ResourceGatherer) return false;
		if (type->Harvester) ++miners;
	}
	for (int i = 0; i < BuildingTypes.Count(); ++i) {
		const auto *type = BuildingTypes[i];
		if (type->IsRefinery != type->ResourceDestination) return false;
		if (type->IsRefinery) ++refineries;
		if (!type->IsBaseDefense) continue;
		const auto *weapon = type->Get_Weapon(0)->Weapon;
		if (!weapon || !weapon->Bullet || !weapon->WarheadPtr || weapon->ROF <= 0) continue;
		if (!weapon->Bullet->IsAntiAircraft && type->AntiAirValue) return false;
		if (!weapon->Bullet->IsAntiGround && (type->AntiArmorValue || type->AntiInfantryValue)) return false;
		if (type->AntiAirValue > Rule->MaximumBaseDefenseValue ||
			type->AntiArmorValue > Rule->MaximumBaseDefenseValue ||
			type->AntiInfantryValue > Rule->MaximumBaseDefenseValue) return false;
		if (type->AntiAirValue || type->AntiArmorValue || type->AntiInfantryValue) ++defenses;
	}
	return miners > 0 && refineries > 0 && defenses > 0;
}
