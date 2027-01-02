// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#define INCLUDE_COM
#include "always.h"
#include "game_edition.h"
#include "rule_math.h"
#include "ccini.h"
#include "savepath.h"
#include "game_driver.h"
#include "game_display_checks.h"
#include "d2d_display.h"
#include "msgloop.h"
#include "misc.h"
#include "session.h"
#include "loaddlg.h"
#include "mapgen.h"
#include "netshare.h"
#include "preview.h"
#include "../src/resources/resource_ids.h"
#include "windlg.h"
#include "ownrdraw.h"
#undef LoadString
#include "stringtable.h"
#include "ftimer.h"
#include "rect.h"
#include "aircraft.h"
#include "airstrike.h"
#include "building.h"
#include "bullettype.h"
#include "weapon.h"
#include "warhead.h"
#include "builtype.h"
#include "capmgr.h"
#include "ccfile.h"
#include "mixfile.h"
#include "crc.h"
#include "_rules.h"
#include "rules.h"
#include "saveload.h"
#include "savever.h"
#include "unittype.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "event.h"
#include "queue.h"
#include "msanim.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "temporal.h"
#include "hashstr.h"
#include "hsv.h"
#include "pcx.h"
#include "_surface.h"
#include "scenario.h"
#include "unit.h"
#include "health_bars.h"
#include <cstdio>
#include <memory>
#include <new>

extern SHPStruct * PopupBackdropShape;
extern SHPStruct * AlliedPopupBackdropShape;
extern SHPStruct * SovietPopupBackdropShape;
int Get_Starting_Point_Count();
bool Accept_Map_Selection(HWND dialog);
bool Check_Edition_Interactions(BuildingClass *building, InfantryClass *passenger);
bool Check_Bridge_Snapshot(FILE *out, bool saving);
namespace OwnerDraw { extern SHPStruct * CloseButtonShape; }

// Record logical state, never process addresses. Compare at the saving frame
// and again after both the uninterrupted and restored runs advance the same number of frames.
void GameTest::Snapshot(const char *filename)
{
	FILE *out = fopen(filename, "wb");
	if (!out) return;
	fprintf(out, "scenario %s frame %d player %d\n", Scen->ScenarioName, Frame, PlayerPtr->ID);
	const bool saving = Save && !strcmp(filename, "saved.txt");
	if (saving || (Load && !strcmp(filename, "restored.txt"))) {
		for (int i = 1; i < __argc; ++i) {
			if (_stricmp(__argv[i], "-test-bridge")) continue;
			const bool valid = Check_Bridge_Snapshot(out, saving);
			DebugString("TEST bridge %s %s\n", saving ? "save" : "load", valid ? "preserved both lanes" : "failed");
			break;
		}
	}
	Random2Class rng = Scen->RandomNumber;
	fputs("random", out);
	for (int i = 0; i < 16; ++i) fprintf(out, " %d", rng());
	fputc('\n', out);
	for (int i = 0; i < Houses.Count(); ++i) {
		fprintf(out, "house %d %ld\n", Houses[i]->ID, Houses[i]->Available_Money());
	}
	auto objects = [out](const char *type, const auto &list) {
		for (int i = 0; i < list.Count(); ++i) {
			auto obj = list[i];
			const auto pos = obj->Get_Coord();
			fprintf(out, "%s %d house %d at %d %d %d health %d mission %d\n", type, obj->ID,
				obj->House ? obj->House->ID : -1, pos.X, pos.Y, pos.Z, obj->Strength, int(obj->Mission));
		}
	};
	objects("building", Buildings);
	objects("vehicle", Units);
	objects("infantry", Infantry);
	objects("aircraft", Aircraft);
	if (Session.Type != GAME_NORMAL) fprintf(out, "game speed %d\n", Options.GameSpeed);
	if (GameTest::Endurance) fprintf(out, "game seed %d\n", ::Seed);
	fclose(out);
}

namespace {
// Verify that a member of a nested MIX has the same name, position and
// bounds with and without a mapped archive. Use only private synthetic data.
bool Check_Archive_IO()
{
	constexpr char outer_name[] = "test_outer.bin";
	constexpr char inner_name[] = "TEST_INNER.BIN";
	constexpr char entry_name[] = "TEST_ENTRY.BIN";
	constexpr char payload[] = "some data";
	constexpr short count = 1;
	constexpr int inner_size = sizeof(count) + sizeof(int) + sizeof(MixFileClass::SubBlock) + sizeof(payload);
	RawFileClass file(outer_name);
	if (!file.Open(FileClass::WRITE)) return false;
	auto header = [&](const char *name, int length) {
		CRCEngine crc;
		const MixFileClass::SubBlock entry{crc(name, strlen(name)), 0, length};
		return file.Write(&count, sizeof(count)) == sizeof(count) &&
			file.Write(&length, sizeof(length)) == sizeof(length) &&
			file.Write(&entry, sizeof(entry)) == sizeof(entry);
	};
	if (!header(inner_name, inner_size) || !header(entry_name, sizeof(payload)) ||
		file.Write(payload, sizeof(payload)) != sizeof(payload)) return false;
	file.Close();
	if (!file.Open(FileClass::READ)) return false;
	const auto timestamp = file.Get_Date_Time();
	file.Close();
	if (!timestamp) return false;
	MixFileClass outer(outer_name, nullptr);
	if (!outer.Is_Valid_Archive()) return false;
	for (int mapped = 0; mapped <= 1; ++mapped) {
		if (mapped && !outer.Cache()) return false;
		MixFileClass inner(inner_name, nullptr);
		if (!inner.Is_Valid_Archive() || _stricmp(inner.Storage_Name(), outer_name)) return false;
		CCFileClass item(entry_name);
		for (int pass = 0; pass < 3; ++pass) {
			if (pass == 1 && !inner.Cache()) return false;
			if (pass == 2) inner.Free();
			if (item.Get_Date_Time() != timestamp || !item.Open() || item.Is_Resident() != (pass == 1) ||
				item.Get_Date_Time() != timestamp || item.Set_Date_Time(timestamp) ||
				strcmp(item.File_Name(), entry_name) || item.Size() != sizeof(payload)) return false;
			char result[sizeof(payload) + 1]{};
			if (item.Read(result, sizeof(result)) != sizeof(payload) ||
				memcmp(result, payload, sizeof(payload)) || item.Read(result, 1) != 0 ||
				item.Seek(-1, SEEK_END) != sizeof(payload) - 1 || item.Seek(0, SEEK_SET) != 0 ||
				item.Read(result, 1) != 1 || *result != *payload) return false;
			item.Close();
			if (strcmp(item.File_Name(), entry_name) || item.Is_Open()) return false;
		}
	}
	return true;
}

int missing_response;
bool answered_missing_file;

void CALLBACK Answer_Missing_File(HWND window, UINT, UINT_PTR timer, DWORD)
{
	// The real retry/cancel dialog runs its own nested message loop on the
	// isolated desktop. Never post to another process or another dialog.
	HWND popup = GetActiveWindow();
	if (!popup || GetWindow(popup, GW_OWNER) != MainWindow ||
		GetWindowThreadProcessId(popup, nullptr) != GetCurrentThreadId() ||
		!GetDlgItem(popup, IDRETRY) || !GetDlgItem(popup, IDCANCEL)) return;
	KillTimer(window, timer);
	answered_missing_file = true;
	if (missing_response == IDRETRY) {
		RawFileClass retry("test_media\\test_retry.dat");
		if (retry.Write("R", 1) != 1) missing_response = IDCANCEL;
		retry.Close();
	}
	PostMessage(popup, WM_COMMAND, MAKEWPARAM(missing_response, BN_CLICKED), LPARAM(GetDlgItem(popup, missing_response)));
}

bool Check_Required_File(int response)
{
	missing_response = response;
	CCFileClass required(response == IDRETRY ? "test_retry.dat" : "test_cancel.dat");
	if (!SetTimer(MainWindow, 63005, 20, Answer_Missing_File)) return false;
	const bool found = required.Require();
	KillTimer(MainWindow, 63005);
	char value;
	return response == IDCANCEL ? !found : found && required.Read(&value, 1) == 1 && value == 'R';
}

bool Check_Media()
{
	// The test media folder contains a decoy RULESMD.INI. A real MIX file
	// must win, and the decoy may never be written back to.
	char value;
	if (GameTest::Menus) {
		CDFileClass::Refresh_Search_Drives();
		CCFileClass command("test_command.dat");
		if (!command.Is_Available(true) || command.Read(&value, 1) != 1 || value != 'C') return false;
		DebugString("TEST media path with spaces and MIXFILES passed\n");
	}
	char root[] = "test_media";
	if (CDFileClass::Set_Search_Drives(root)) return false;
	struct Reset {
		~Reset() { CDFileClass::Clear_Search_Drives(); }
	} reset;
	CCFileClass local("test_local.dat");
	if (!local.Require() || local.Read(&value, 1) != 1 || value != 'L') return false;
	CCFileClass mixed(Edition::Select("RULES.INI", "RULESMD.INI"));
	if (!mixed.Require() || mixed.Size() < 1000 || !mixed.Open(FileClass::READ)) return false;
	if (mixed.Read(&value, 1) != 1 || value == '!') return false;
	mixed.Close();
	char reopened;
	if (_stricmp(mixed.File_Name(), Edition::Select("RULES.INI", "RULESMD.INI")) || mixed.Read(&reopened, 1) != 1 || reopened != value) return false;
	if (!Check_Archive_IO()) {
		DebugString("TEST nested archive IO failed\n");
		return false;
	}
	if (GameTest::Menus) {
		if (!Check_Required_File(IDRETRY) || !Check_Required_File(IDCANCEL)) return false;
		DebugString("TEST media retry and cancel passed\n");
	}
	CCFileClass fallback("test_fallback.dat");
	if (fallback.Is_Available() || !fallback.Require() || fallback.Read(&value, 1) != 1 || value != 'D') return false;
	if (fallback.Open(FileClass::WRITE) || fallback.Open(fallback.File_Name(), FileClass::WRITE) ||
		fallback.Delete() || fallback.Read(&value, 1) != 1 || value != 'D') return false;
	CCFileClass optional("test_optional.dat");
	optional.SkipCDCheck = true;
	if (optional.Is_Available(true) || optional.Open(FileClass::READ)) return false;
	return !RawFileClass("test_missing.dat").Is_Available(true);
}

bool Check_Pcx()
{
	constexpr int width = 131, height = 3;
	BSurface image(width, height, sizeof(Pixel32));
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			image.Put_Pixel(Point2D(x, y), Pack_RGB32(x < 72 ? 255 : x, 166 + y, 192 + x));
		}
	}
	RawFileClass file("test_pcx.pcx");
	if (!Write_PCX_File(file, image, nullptr)) return false;
	std::unique_ptr<Surface> decoded(Read_PCX_File(file));
	if (!decoded || decoded->Bytes_Per_Pixel() != sizeof(Pixel32) ||
		decoded->Get_Width() != width || decoded->Get_Height() != height) return false;
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			if (decoded->Get_Pixel(Point2D(x, y)) != image.Get_Pixel(Point2D(x, y))) return false;
		}
	}
	Pixel32 short_buffer[3]{};
	if (Read_PCX_File(file, nullptr, short_buffer, sizeof(short_buffer))) return false;
	PCX_HEADER header{};
	header.id = 10;
	header.version = 5;
	header.encoding = 1;
	header.pixelsize = 8;
	header.color_planes = 3;
	header.byte_per_line = 2;
	if (!file.Open(FileClass::WRITE)) return false;
	file.Write(&header, sizeof(header));
	const unsigned char overrun[]{0xff, 255};
	file.Write(overrun, sizeof(overrun));
	file.Close();
	return Read_PCX_File(file) == nullptr;
}
}

bool GameTest::Validate_IO()
{
	if (!Check_Media()) {
		DebugString("TEST media failed\n");
		return false;
	}
	if (!Check_Image_Types()) {
		DebugString("TEST shape cache, foundations or disguise settings failed\n");
		return false;
	}
	if (!Check_Pcx()) {
		DebugString("TEST PCX failed\n");
		return false;
	}
	return true;
}

namespace {
FILE *random_trace;
}

void GameTest::Start_Random_Trace()
{
	random_trace = fopen(GameTest::Load ? "loaded.rng" : "original.rng", "wb");
}

void GameTest::Trace_Random(const void *generator)
{
	if (!random_trace || !Scen || generator != &Scen->RandomNumber) return;
	void *frames[10];
	const unsigned count = CaptureStackBackTrace(1, 10, frames, nullptr);
	fprintf(random_trace, "%d", Frame);
	const auto delta = DWORD(GetModuleHandle(nullptr)) - 0x400000;
	for (unsigned i = 0; i < count; i++) {
		const DWORD pc = DWORD(frames[i]) - delta;
		if (pc >= 0x400000 && pc < 0xc00000) fprintf(random_trace, " %08lx", pc);
	}
	fputc('\n', random_trace);
}

namespace {
bool Check_Damage_States(UnitClass *vehicle)
{
	const int oldStrength = vehicle->Strength;
	auto hit = [&]() {
		int amount = 1;
		const int before = vehicle->Strength;
		auto result = vehicle->Take_Damage(amount, 0, Rule->C4Warhead, nullptr, true, true);
		return result == RESULT_ALREADY_DESTROYED && before == vehicle->Strength;
	};
	vehicle->Strength = 0;
	bool valid = hit();
	vehicle->Strength = oldStrength;
	vehicle->IsActive = false;
	valid &= hit();
	vehicle->IsActive = true;
	vehicle->IsSinking = true;
	valid &= hit();
	vehicle->IsSinking = false;
	vehicle->DeathCounter = 0;
	valid &= hit();
	vehicle->DeathCounter = -1;
	vehicle->IsRocking = true;
	valid &= hit();
	vehicle->IsAttackedByLocomotor = true;
	// A healthy unit held by a magnetron uses part of the crash state.
	int amount = -1;
	valid &= vehicle->Take_Damage(amount, 0, Rule->C4Warhead, nullptr, true, true) != RESULT_ALREADY_DESTROYED;
	vehicle->IsRocking = false;
	vehicle->IsAttackedByLocomotor = false;
	vehicle->Strength = oldStrength;
	if (valid) DebugString("TEST postmortem and magnetic damage states correct\n");
	return valid;
}

bool Check_Weapons(UnitClass *carrier, InfantryClass *passenger, UnitClass *target)
{
	BulletTypeClass first("TestBulletA"), second("TestBulletB");
	WeaponTypeClass primary("TestGunA"), secondary("TestGunB");
	primary.Bullet = &first;
	secondary.Bullet = &second;
	primary.WarheadPtr = secondary.WarheadPtr = Rule->C4Warhead;
	first.IsAntiAircraft = second.IsAntiAircraft = true;
	primary.Range = 8 * CELL_LEPTON;
	secondary.Range = 4 * CELL_LEPTON;
	primary.FireInTransport = secondary.FireInTransport = true;
	auto type = carrier->Class;
	auto soldier = passenger->Class;
	const bool gatling = type->IsGattling;
	const int turrets = type->TurretCount;
	const int transportWeapon = soldier->OpenTransportWeapon;
	WeaponTypeClass *saved[] = {type->Weapons[0].Weapon, type->Weapons[1].Weapon, type->Weapons[2].Weapon,
		type->Weapons[3].Weapon, soldier->Weapons[0].Weapon, soldier->Weapons[1].Weapon};
	type->Weapons[0].Weapon = type->Weapons[2].Weapon = soldier->Weapons[0].Weapon = &primary;
	type->Weapons[1].Weapon = type->Weapons[3].Weapon = soldier->Weapons[1].Weapon = &secondary;
	soldier->OpenTransportWeapon = 1;
	type->IsGattling = false;
	type->TurretCount = 0;
	passenger->InOpenToppedTransport = true;
	bool valid = carrier->Weapon_Range(0) == secondary.Range && carrier->Weapon_Range(-1) == 0 &&
		passenger->What_Weapon_Should_I_Use(nullptr) == 1;
	secondary.FireInTransport = false;
	valid &= carrier->Weapon_Range(0) == primary.Range;
	target->PositionCoord = Units[0]->PositionCoord;
	target->Set_Height_AGL(4 * LEVEL_LEPTON_H);
	target->IsDown = true;
	valid &= target->In_Air() && carrier->What_Weapon_Should_I_Use(target) == 0;
	first.IsAntiAircraft = false;
	valid &= carrier->What_Weapon_Should_I_Use(target) == 1;
	type->IsGattling = true;
	carrier->CurrentGattlingStage = 1;
	valid &= carrier->What_Weapon_Should_I_Use(target) == 3;
	first.IsAntiAircraft = true;
	valid &= carrier->What_Weapon_Should_I_Use(target) == 2;
	carrier->CurrentGattlingStage = 0;
	target->IsDown = false;
	passenger->InOpenToppedTransport = false;
	soldier->OpenTransportWeapon = transportWeapon;
	type->IsGattling = gatling;
	type->TurretCount = turrets;
	for (int i = 0; i < 4; ++i) type->Weapons[i].Weapon = saved[i];
	soldier->Weapons[0].Weapon = saved[4];
	soldier->Weapons[1].Weapon = saved[5];
	if (valid) DebugString("TEST transport range and anti-air weapon selection correct\n");
	return valid;
}

bool Check_Upgrades(BuildingClass *host, HouseClass *other)
{
	auto *base = host->Class;
	if (!base || base == Rule->WallTower || BuildingTypes.Count() < 2 || strlen(base->IniName) > 23) return false;
	auto *item = BuildingTypes[base == BuildingTypes[0] ? 1 : 0];
	const auto oldTarget = item->PowersUpBuilding;
	const auto oldImage = item->GraphicName;
	const auto oldLevel = item->PowersUpToLevel;
	const auto oldCapacity = base->Upgrades;
	const auto oldSuper = item->SuperWeapon;
	const bool oldSat = item->SpySat, oldBaseSat = base->SpySat, oldTurret = item->IsTurretEquipped;
	const auto oldArt = base->AnimData[BANIM_UPGRADE_THREE];
	// A single attachment can use the third art entry. Empty the name to
	// exercise the image fallback without touching any on-map instances.
	base->AnimData[BANIM_UPGRADE_THREE].Anim[0] = 0;
	item->GraphicName = "TEST_NO_ART";
	item->PowersUpBuilding = static_cast<const char *>(base->IniName);
	item->IsTurretEquipped = false;
	item->SuperWeapon = SUPER_NONE;
	item->SpySat = true;
	base->SpySat = false;
	base->Upgrades = 0;
	item->PowersUpToLevel = -1;
	bool ok = !host->Has_Spy_Satellite() && !host->Add_Upgrade(item) && host->UpgradeLevel == 0;
	base->Upgrades = 1;
	item->PowersUpToLevel = 4;
	ok = ok && !host->Add_Upgrade(item);
	item->PowersUpToLevel = 3;
	ok = ok && !host->Can_Upgrade(item, other) && host->Add_Upgrade(item) && host->UpgradeLevel == 1 &&
		host->Upgrades[0] == item && !host->Upgrades[1] && !host->Upgrades[2] &&
		host->Upgrade_Animation(0) == BANIM_UPGRADE_THREE && host->Upgrade_Animation(1) == BANIM_NONE &&
		host->Has_Spy_Satellite() && !host->Add_Upgrade(item) &&
		!base->AnimData[BANIM_UPGRADE_THREE].Anim[0] && host->Remove_Upgrade() &&
		!host->Has_Spy_Satellite() && !host->UpgradeLevel && !host->Remove_Upgrade();
	while (host->Remove_Upgrade()) {}
	base->AnimData[BANIM_UPGRADE_THREE] = oldArt;
	base->Upgrades = oldCapacity;
	base->SpySat = oldBaseSat;
	item->PowersUpBuilding = oldTarget;
	item->PowersUpToLevel = oldLevel;
	item->SpySat = oldSat;
	item->GraphicName = oldImage;
	item->SuperWeapon = oldSuper;
	item->IsTurretEquipped = oldTurret;
	if (ok) DebugString("TEST upgrade capacity, spy satellite and art checked\n");
	return ok;
}

bool Check_Building_Orders(BuildingClass *host, InfantryClass *passenger)
{
	if (OutList.Count != 0) return false;
	auto *type = host->Class;
	const auto factory = type->ToBuild;
	const bool gap = type->GapGenerator, absorber = type->InfantryAbsorb;
	const bool on = host->IsOn, primary = host->IsLeader, powered = type->IsPowered, needs = type->NeedsEngineer;
	type->ToBuild = RTTI_UNITTYPE;
	type->InfantryAbsorb = true;
	type->GapGenerator = false;
	type->NeedsEngineer = type->IsPowered = false;
	host->IsOn = true;
	host->IsLeader = false;
	host->Cargo.Attach(passenger);
	host->Active_Click_With(ACTION_SELF, host, false);
	bool ok = OutList.Count == 1 && OutList.First().Type == EventClass::PRIMARY && !host->Can_Unload_By_Command();
	while (OutList.Count) OutList.Next();
	host->IsLeader = true;
	host->Active_Click_With(ACTION_SELF, host, false);
	ok &= OutList.Count == 0;
	while (OutList.Count) OutList.Next();
	type->ToBuild = RTTI_NONE;
	ok &= host->Can_Unload_By_Command();
	type->GapGenerator = true;
	ok &= !host->Can_Unload_By_Command();
	type->GapGenerator = false;
	ok &= host->Cargo.Detach_Object() == passenger;
	ok &= !host->Can_Unload_By_Command();
	type->ToBuild = factory;
	type->GapGenerator = gap;
	type->InfantryAbsorb = absorber;
	type->IsPowered = powered;
	type->NeedsEngineer = needs;
	host->IsOn = on;
	host->IsLeader = primary;
	if (ok) DebugString("TEST primary factory and passenger orders checked\n");
	return ok;
}

bool Check_Repairs(BuildingClass *building)
{
	auto *type = building->Class;
	const int original_max = type->MaxStrength, original_hp = building->Strength;
	const int original_estimate = building->EstimatedHealth, original_step = Rule->RepairStep;
	const double original_rate = Rule->RepairRate;
	const bool original_c4 = type->CanC4;

	type->MaxStrength = 4;
	type->CanC4 = false;
	building->Strength = building->EstimatedHealth = 2;
	Rule->RepairRate = Rule->RepairStep = 0;
	bool valid = Rule->Repair_Interval() == 1 && type->Repair_Step() == 1 && type->Repair_Cost() >= 1;
	Rule->RepairStep = INT_MAX;
	const int expected = int(type->Raw_Cost() * Rule->RepairPercent);
	valid &= type->Repair_Cost() == MAX(1, expected);
	int heal = -1;
	building->ObjectClass::Take_Damage(heal, 0, Rule->C4Warhead, nullptr, true, true);
	valid &= building->Strength == 3 && heal == -1;
	building->Apply_Repair_Step(type->Repair_Step());
	valid &= building->Strength == 4 && building->EstimatedHealth == 4;

	type->MaxStrength = original_max;
	type->CanC4 = original_c4;
	building->Strength = original_hp;
	building->EstimatedHealth = original_estimate;
	Rule->RepairStep = original_step;
	Rule->RepairRate = original_rate;
	if (valid) DebugString("TEST repair steps, intervals and C4-proof healing correct\n");
	return valid;
}

bool Check_Airstrikes(BuildingClass *building, UnitClass *vehicle)
{
	AirstrikeClass own(building), first(vehicle), second(vehicle);
	auto *previous = building->Airstrike;
	building->Airstrike = &own;
	first.IsOnMission = second.IsOnMission = true;
	first.ResetTarget(building);
	second.ResetTarget(building);
	bool valid = building->Airstrike == &own && AirstrikeClass::Is_Targeted(building) &&
		!AirstrikeClass::Is_Targeted(vehicle) && building->AirstrikeTimer.Value() > 0;
	// The most recent designator moves on. The other one is still
	// attacking, and the building must keep its own controller.
	second.ResetTarget(nullptr);
	valid &= building->Airstrike == &own && AirstrikeClass::Is_Targeted(building) &&
		building->AirstrikeTimer.Value() > 0;
	second.ResetTarget(building);
	first.InvalidatePointer(building, true);
	valid &= !first.Target && second.Target == building && AirstrikeClass::Is_Targeted(building);
	second.EndMission();
	valid &= building->Airstrike == &own && !AirstrikeClass::Is_Targeted(building) &&
		!building->AirstrikeTimer.Value() && !building->unknown_int_6FC;
	second.InvalidatePointer(building, true);
	valid &= !second.Target;
	own.AirstrikeTeamType = own.EliteAirstrikeTeamType = nullptr;
	own.LaunchPlanes(vehicle);
	valid &= !own.IsOnMission && !own.PlanesLeft && !own.Target;
	building->Airstrike = previous;
	if (valid) DebugString("TEST overlapping airstrike designations correct\n");
	return valid;
}

bool Check_Combat_Links(UnitClass *vehicle, BuildingClass *building)
{
	const HashString first("same"), second("same"), third("other");
	const HSVClass color(1, 2, 3), same(1, 2, 3), other(1, 2, 4);
	if (first != second || first == third || color != same || color == other ||
		vehicle->Is_Valid_Weapon_Index(-1) || vehicle->Is_Valid_Weapon_Index(TechnoTypeClass::MAX_WEAPONS) ||
		vehicle->Get_Class_Weapon_Data(-1) || vehicle->Class->GetEliteWeapon(TechnoTypeClass::MAX_WEAPONS)) return false;

	auto *passenger = new InfantryClass(InfantryTypes[0], vehicle->House);
	if (!GameTest::Check_Health_Bar(*passenger, 8) || !GameTest::Check_Health_Bar(*vehicle, 17) ||
		!GameTest::Check_Health_Bar(*building, 0) || !GameTest::Check_Rank_Pips(*passenger) ||
		!GameTest::Check_Rank_Pips(*vehicle) || !GameTest::Check_Ammo_And_Ore_Pips()) {
		delete passenger;
		return false;
	}
	DebugString("TEST infantry, vehicle and building health bar colors and insignia passed\n");
	{
		WarheadTypeClass test("TestInfDeath9");
		test.InfantryDeath = 9;
		const auto old_position = passenger->PositionCoord;
		const int old_strength = passenger->Strength;
		passenger->PositionCoord = Units[0]->PositionCoord;
		passenger->Set_Height_AGL(4 * LEVEL_LEPTON_H);
		int damage = 1;
		passenger->Take_Damage(damage, 0, &test, nullptr, true, true);
		const bool hit = passenger->HeightAGL > 0 && passenger->Strength == old_strength - 1;
		passenger->PositionCoord = old_position;
		passenger->Strength = passenger->EstimatedHealth = old_strength;
		if (!hit) {
			delete passenger;
			return false;
		}
		DebugString("TEST airborne infantry took damage from InfDeath 9\n");
	}
	if (!Check_Edition_Interactions(building, passenger) || !Check_Building_Orders(building, passenger)) {
		delete passenger;
		return false;
	}
	// The off-map building has no valid exit. A player unload must leave
	// its occupant alive and available for a later attempt.
	building->PositionCoord = COORD_NONE;
	building->Occupants.Resize(1);
	building->Occupants.Add(passenger);
	building->Eject_Occupants(BuildingClass::GarrisonExit::Order);
	const bool retained = building->GetOccupantCount() == 1 && building->Occupants[0] == passenger &&
		passenger->IsActive && passenger->IsInLimbo;
	building->Occupants.Delete_All();
	if (!retained) {
		DebugString("TEST blocked unload lost its occupant\n");
		return false;
	}

	auto *source = new UnitClass(vehicle->Class, vehicle->House);
	auto *victim = new UnitClass(vehicle->Class, vehicle->House);
	const bool old_open = vehicle->Class->OpenTopped;
	const bool old_warp = vehicle->Class->Warpable;
	vehicle->Class->OpenTopped = true;
	vehicle->Class->Warpable = true;
	vehicle->Cargo.Attach(passenger);
	const bool combat = Check_Damage_States(source) && Check_Weapons(vehicle, passenger, victim);
	auto *old_link = passenger->TemporalImUsing;
	TemporalClass passenger_beam(passenger);
	TemporalClass freeze(source);
	passenger->TemporalImUsing = &passenger_beam;
	passenger_beam.Target = victim;
	victim->BeingWarpedOut = true;
	victim->TemporalTargetingMe = &passenger_beam;
	victim->LocomotorSource = vehicle;
	vehicle->LocomotorTarget = victim;
	freeze.Fire(vehicle);
	const bool released = freeze.Target == vehicle && !passenger_beam.Target && !victim->BeingWarpedOut &&
		!victim->TemporalTargetingMe && !victim->LocomotorSource && !vehicle->LocomotorTarget;
	freeze.LetGo();
	// A slave may have detached from an effect before its owner does.
	passenger_beam.Detach();
	passenger->TemporalImUsing = old_link;
	vehicle->Cargo.Detach_Object();
	vehicle->Class->OpenTopped = old_open;
	vehicle->Class->Warpable = old_warp;
	delete passenger;
	delete victim;
	delete source;
	if (released) DebugString("TEST blocked unload and temporal links correct\n");
	return released && combat;
}
}

static bool Check_Map_Seed()
{
	char name[_MAX_PATH];
	sprintf_s(name, "game-test-random-map-validation-%08lX-%08lX.sed", GetCurrentProcessId(), GetTickCount());
	const save::Path path(name);
	if (!path.Available(true)) return false;
	HANDLE temp = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
	if (temp == INVALID_HANDLE_VALUE) return false;
	CloseHandle(temp);

	MapSeedClass source, loaded;
	source.Width = -1;
	source.Height = MAPSIZE_COUNT;
	source.NumPlayers = 99;
	source.Time = TIME_OF_DAY_COUNT;
	source.Biome = -1;
	source.Cliffs = -1;
	source.Seed = 123456;
	const wchar_t description[] = L"RMG \u5cb8\u6ee9";
	WIN32_FIND_DATAA info{};
	strcpy_s(info.cFileName, name);
	FileEntryClass entry;
	const bool valid = source.Save_File(name, description) && loaded.Read_File(&entry, &info)
		&& entry.Valid && !entry.Old && !strcmp(entry.Filename, name) && !wcscmp(entry.Descr, description)
		&& loaded.Load_File(entry.Filename) && !wcscmp(loaded.MapDescription, description)
		&& loaded.Width == MAPSIZE_SMALL && loaded.Height == MAPSIZE_VERY_LARGE
		&& loaded.NumPlayers == MAX_PLAYERS && loaded.Time == TIME_OF_DAY_NIGHT
		&& loaded.Biome == THEATER_TEMPERATE && loaded.Cliffs == 0 && loaded.Seed == 65535;
	if (!DeleteFileA(path.c_str()) || !valid) return false;
	DebugString("TEST random map seed name, description and bounds passed\n");
	return true;
}

bool __fastcall Main_Loop_End(void);

namespace {
int mission_number;
DWORD score_ready;
void CALLBACK Continue_After_Score(HWND window, UINT, UINT_PTR timer, DWORD)
{
	if (WS_Top_Window_ID() != IDD_SINGLE_PLAYER_SCORE || GameTest::ReadyDialog != IDD_SINGLE_PLAYER_SCORE
		|| !IsWindowVisible(WS_Top_Window())) return;
	if (!score_ready) score_ready = GetTickCount();
	const DWORD elapsed = GetTickCount() - score_ready;
	if (elapsed < 1000) return;
	// The campaign typewriter fades each letter from white to gold. On a
	// busy desktop a one-second screenshot can still catch the white phase.
	// Leave the timer running until the final paint, with a bounded fallback
	// so that stalled animations still reach the pixel assertions.
	if (elapsed < 5000) {
		const int fields[] = {IDC_SCORE_TITLE, IDC_SCORE_MESSAGE, IDC_SCORE_KILLS_LABEL,
			IDC_SCORE_HEADS_TAKEN, IDC_SCORE_PAR_TIME_LABEL, IDC_SCORE_PAR_TIME,
			IDC_SCORE_YOUR_TIME_LABEL, IDC_SCORE_YOUR_TIME};
		for (int field : fields) {
			if (!OwnerDraw::Text_Revealed(GetDlgItem(WS_Top_Window(), field))) return;
		}
	}
	wchar_t name[64];
	swprintf_s(name, L"score-%02d.png", mission_number);
	GameTest::Capture(name);
	if (GameTest::Post_Click_Control(IDC_SCORE_CONTINUE)) {
		KillTimer(window, timer);
		DebugString("TEST score continued %d\n", mission_number);
	}
}
}

// Exercise actual campaign links, automatic saves, score dialogs and map
// re-initialization. The test signals a victory after running the map. It
// does not pretend to solve the scripted objectives or play the final credits.
bool GameTest::Advance_Campaign()
{
	if (Session.Type != GAME_NORMAL || !Scen || !PlayerPtr || mission_number >= 16) return false;
	char previous[MAX_PATH];
	strcpy_s(previous, Scen->ScenarioName);
	if (ReloadAutosaves) {
		// The ordinary main loop has written the mission's own slot at
		// frame zero. Run to the same checkpoint again before advancing.
		static bool replaying = false;
		char report[64];
		sprintf_s(report, "autosave-%02d-%s.txt", mission_number + 1, replaying ? "replayed" : "original");
		Snapshot(report);
		if (!replaying) {
			char slot[MAX_PATH];
			strcpy_s(slot, previous);
			if (char *dot = strrchr(slot, '.')) *dot = 0;
			strcat_s(slot, ".sav");
			if (!Load_Game(slot) || !Scen || !PlayerPtr || Session.Type != GAME_NORMAL ||
					_stricmp(previous, Scen->ScenarioName) || Frame != 0) {
				DebugString("TEST could not restore autosave %s at frame 0\n", slot);
				return false;
			}
			Session.Resume();
			DebugString("TEST restored autosave %s at frame 0\n", slot);
			replaying = true;
			return true;
		}
		replaying = false;
	}
	++mission_number;
	DebugString("TEST mission %d %s frame=%d next=%s stage=%u final=%d\n", mission_number,
		previous, Frame, Scen->NextScenarioName, Scen->Stage, int(Scen->IsEndOfGame));
	wchar_t name[64];
	swprintf_s(name, L"mission-%02d.png", mission_number);
	Capture(name);
	if (Tutorial && !_strnicmp(previous, "ALL01", 5)) {
		DebugString("TEST Boot Camp handed off to Allied campaign\n");
		return false;
	}
	if (Scen->IsEndOfGame || Scen->IsOneTimeOnly) {
		DebugString("TEST campaign reached final mission\n");
		return false;
	}
	score_ready = 0;
	const auto timer = SetTimer(MainWindow, 63007, 50, Continue_After_Score);
	if (!timer) return false;
	// Use the same session suspension and artwork transition as a real win.
	PlayerWins = true;
	const bool finished = Main_Loop_End();
	KillTimer(MainWindow, timer);
	return !finished && Scen && _stricmp(previous, Scen->ScenarioName);
}

static bool Check_Weapon_Ini()
{
	CCINIClass ini;
	ini.Put_String("TestShell", "Verses", "50%, ,25%");
	ini.Put_Bool("TestShell", "ElectricAssault", true);
	ini.Put_Bool("TestShell", "Airstrike", true);
	ini.Put_Bool("TestShell", "AffectsAllies", false);
	ini.Put_Bool("TestShell", "Psychedelic", true);
	ini.Put_Int("TestShell", "MaxDebris", 3);
	ini.Put_String("TestCannon", "Damage", "-4294967239");
	ini.Put_String("TestCannon", "AmbientDamage", "-4294901760");
	ini.Put_String("TestCannon", "Speed", "-4294967280");
	ini.Put_String("TestCannon", "Inherit", "-1");
	ini.Put_String("TestCannon", "Stopped", "-2");
	if (ini.Get_MPHType("TestCannon", "Inherit", static_cast<MPHType>(12)) != 12 ||
		ini.Get_MPHType("TestCannon", "Stopped", static_cast<MPHType>(12)) != 0) return false;
	ini.Put_String("TestCannon", "HexDamage", "$80000001");
	if (ini.Get_Gameplay_Int("TestCannon", "HexDamage", 0) != INT_MIN + 1) return false;
	ini.Put_Bool("TestCannon", "DiskLaser", true);
	ini.Put_Bool("TestCannon", "DrainWeapon", true);
	ini.Put_Bool("TestCannon", "FireWhileMoving", false);
	ini.Put_Bool("TestGat", "IsGattling", true);
	ini.Put_Int("TestGat", "WeaponStages", 12);
	ini.Put_Int("TestGat", "EliteStage6", 106);
	ini.Put_Bool("TestGat", "OpenTopped", true);
	ini.Put_Bool("TestGat", "CloseRange", true);
	ini.Put_String("TestGat", "BuildTimeMultiplier", "1.5");
	UnitTypeClass staged("TestGat");
	staged.Read_Expansion_Rules(ini);

	WarheadTypeClass shell("TestShell");
	WeaponTypeClass gun("TestCannon");
	const bool yr = !Edition::IsRA2();
	// A map overlay can supply tags for both editions. Damage fields obey
	// the same wrapping rules as weapons, including when read in a second pass.
	RulesClass settings;
	const auto cmislAcceleration = settings.CMisl.Acceleration;
	const auto cmislDamage = settings.CMisl.Damage;
	const auto occupied = settings.OccupyDamageMultiplier;
	ini.Put_String("General", "V3RocketDamage", "-4294901760");
	ini.Put_String("General", "DMislEliteDamage", "-4294901760");
	ini.Put_String("General", "CMislDamage", "-4294901760");
	ini.Put_String("General", "DMislAcceleration", "0.25");
	ini.Put_String("General", "LightningDamage", "-4294901760");
	ini.Put_String("General", "VeinDamage", "-4294901760");
	ini.Put_Int("General", "ForceShieldDuration", 1397);
	ini.Put_String("CombatDamage", "OccupyDamageMultiplier", "1.5");
	ini.Put_String("CombatDamage", "IvanDamage", "-4294967239");
	const auto shield = settings.ForceShieldDuration;
	if (!settings.General(ini) || !settings.Combat_Damage(ini) ||
		settings.V3Rocket.Damage != 65536 || settings.DMisl.EliteDamage != 65536 ||
		settings.CMisl.Damage != (yr ? 65536 : cmislDamage) || settings.CMisl.Acceleration != cmislAcceleration ||
		settings.VeinDamage != 65536 || settings.LightningDamage != 65536 || settings.IvanDamage != 57 ||
		settings.ForceShieldDuration != (yr ? 1397 : shield) ||
		settings.OccupyDamageMultiplier != (yr ? 1.5f : occupied)) return false;
	DebugString("TEST edition damage and missile rules passed\n");
	shell.Modifier[ARMOR_FIRST + 1] = 0.75f;
	if (staged.IsGattling != yr || staged.WeaponStages != (yr ? 6 : 0) || staged.EliteStage[5] != (yr ? 106 : 0) ||
		staged.OpenTopped != yr || staged.CloseRange != yr || staged.BuildTimeMultiplier != (yr ? 1.5f : 1.0f)) return false;
	return shell.Read_INI(ini) && gun.Read_INI(ini) &&
		shell.Modifier[ARMOR_FIRST] == 0.5f && shell.Modifier[ARMOR_FIRST + 1] == 0.75f &&
		shell.Modifier[ARMOR_FIRST + 2] == 0.25f && shell.Modifier[ARMOR_COUNT - 1] == 1.0f &&
		shell.ElectricAssault && shell.Airstrike == yr && shell.AffectsAllies == !yr &&
		shell.Psychedelic == yr && shell.MaxDebris == (yr ? 3 : 0) &&
		gun.Attack == 57 && gun.AmbientDamage == 65536 && gun.MaxSpeed == 40 &&
		gun.DiskLaser == yr && gun.DrainWeapon == yr && gun.FireWhileMoving == !yr;
}

static bool Check_Map_Lighting()
{
	CCINIClass ini;
	ini.Put_String("Lighting", "Ambient", "0.75");
	ini.Put_String("Lighting", "Red", "1.25");
	ini.Put_String("Lighting", "Ground", "0.125");
	ini.Put_String("Lighting", "IonGreen", "0.5");
	ScenarioClass::LightingStruct normal{100, 100, 100, 100, 16};
	const int ambient = normal.Read(ini, false, 100);
	auto storm = normal;
	const int stormAmbient = storm.Read(ini, true, ambient);
	const int level = Edition::IsRA2() ? 0 : 16;
	return ambient == 75 && stormAmbient == 75 && normal.RedTint == 125 &&
		normal.GreenTint == 100 && normal.GroundLight == 125 && normal.LevelLight == level &&
		storm.RedTint == 125 && storm.GreenTint == 50 && storm.LevelLight == level &&
		storm.GroundLight == (Edition::IsRA2() ? 0 : 125);
}

bool GameTest::Validate_Logic()
{
	if (!Check_Weapon_Ini()) return false;
	DebugString("TEST edition weapons and incomplete Verses checked\n");
	if (!Check_Map_Lighting()) return false;
	DebugString("TEST map lighting defaults checked\n");
	if (!Check_Map_Seed()) return false;
	if (!Check_Building_Modes()) return false;
	if (!Validate_Models()) return false;
	if (Units.Count() < 2 || Houses.Count() < 2 || !Buildings.Count()) return false;
	auto vehicle = Units[0];
	auto location = vehicle->Center_Coord();
	if (vehicle->Relative_Distance(location + Coord(3, 4, 1500)) != 25 ||
		vehicle->Relative_Distance(Coord(INT_MIN, INT_MAX, 0)) != INT_MAX ||
		vehicle->Relative_Distance(location + Coord(40000, 40000, 0)) != INT_MAX ||
		Rule->Color_Tint(-1) || Rule->Color_Tint(INT_MAX)) return false;
	DebugString("TEST ranges and tint bounds\n");

	auto type = Buildings[0]->Class;
	auto old_points = type->MuzzleFlash;
	type->MuzzleFlash.resize(13);
	type->MuzzleFlash[12] = Point2D(43, 81);
	bool slots = type->Occupant_Muzzle(12) == Point2D(43, 81) &&
		type->Occupant_Muzzle(13) == Point2D(0, 0) && type->Occupant_Muzzle(-1) == Point2D(0, 0);
	type->MuzzleFlash.swap(old_points);
	if (!slots) return false;
	DebugString("TEST garrison muzzle slots\n");

	// Use real vehicle and building constructors but keep the temporary
	// objects off-map to avoid issuing AI orders in the test scenario.
	auto owner = Units[1];
	auto original = owner->House == Houses[0] ? Houses[1] : Houses[0];
	auto old_manager = owner->CaptureManager;
	CaptureManagerClass manager(owner, 1, true);
	owner->CaptureManager = &manager;
	auto mobile = new UnitClass(vehicle->Class, owner->House);
	auto deployed = new BuildingClass(type, owner->House);
	auto node = new ControlNode;
	node->OriginalOwner = original;
	node->Unit = mobile;
	manager.ControlNodes.Add(node);
	mobile->MindControlledBy = owner;
	mobile->OriginallyOwnedByHouse = original;
	CaptureManagerClass::Transfer_Control(mobile, deployed);
	bool moved = !mobile->MindControlledBy && deployed->MindControlledBy == owner &&
		manager.GetOriginalOwner(deployed) == original && manager.CanControlOnlyOne() == Edition::IsRA2() &&
		manager.CannotControlAnyMore() == Edition::IsRA2() && manager.GetControlledCount() == 1;
	CaptureManagerClass::Transfer_Control(deployed, mobile);
	moved = moved && !deployed->MindControlledBy && mobile->MindControlledBy == owner &&
		manager.GetOriginalOwner(mobile) == original && mobile->OriginallyOwnedByHouse == original;
	CaptureManagerClass::End_Control(mobile);
	moved = moved && !mobile->MindControlledBy && manager.GetControlledCount() == 0;
	owner->CaptureManager = old_manager;
	moved = moved && Check_Repairs(deployed) && Check_Upgrades(deployed, original) && Check_Airstrikes(deployed, mobile) && Check_Combat_Links(mobile, deployed);
	delete deployed;
	delete mobile;
	if (moved) DebugString("TEST control transfer and capture release\n");
	return moved;
}

bool GameTest::Validate_Bad_Saves()
{
	auto before = PlayerPtr;
	auto start = Frame;
	auto count = Buildings.Count();
	for (const char *name : {"old.sav", "truncated.sav", "damaged.sav"}) {
		if (Load_Game(name) || Frame != start || before != PlayerPtr || count != Buildings.Count()) return false;
	}
	auto lock = CreateFileA(save::Path("locked.sav").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (lock == INVALID_HANDLE_VALUE) return false;
	const bool published = Save_Game("locked.sav", L"Cannot replace an open file");
	CloseHandle(lock);
	if (published) return false;
	const int lobbySpeed = Session.Options.GameSpeed;
	const int scenarioIndex = Session.Options.ScenarioIndex;
	if (Session.Type == GAME_SKIRMISH) Options.GameSpeed = lobbySpeed == 3 ? 1 : 3;
	const int speed = Options.GameSpeed;
	Snapshot("before-failure.txt");
	if (Load_Game("invalid-count.sav")) return false;
	Snapshot("after-failure.txt");
	return Frame == start && count == Buildings.Count() && PlayerPtr &&
		Session.Options.GameSpeed == lobbySpeed && Session.Options.ScenarioIndex == scenarioIndex &&
		Options.GameSpeed == speed;
}

namespace {
char campaign_save[32]{};
constexpr char second_save[] = "UITEST02.sav";
wchar_t delete_directory[MAX_PATH];
wchar_t overwrite_title[80];
wchar_t second_title[80];

// Do not let an ordinary test process point this destructive UI sequence
// at an existing profile. The launcher pairs a fresh private desktop with
// a fresh working directory and copies neither saves nor links to saves.
bool Check_Delete_Directory(bool campaign, bool second = false)
{
	wchar_t current[MAX_PATH];
	const DWORD length = GetCurrentDirectoryW(_countof(current), current);
	if (!length || length >= _countof(current) || wcscmp(current, delete_directory)) return false;
	WIN32_FIND_DATAA entry{};
	HANDLE search = INVALID_HANDLE_VALUE;
	if (!save::EnsureDirectory()) return false;
	char mask[MAX_PATH];
	sprintf_s(mask, "%s\\*.sav", save::Directory());
	search = FindFirstFileA(mask, &entry);
	if (search == INVALID_HANDLE_VALUE) return !campaign && !second && GetLastError() == ERROR_FILE_NOT_FOUND;
	bool valid = true;
	do {
		if (entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) valid = false;
		if (campaign && !_stricmp(entry.cFileName, campaign_save)) campaign = false;
		else if (second && !_stricmp(entry.cFileName, second_save)) second = false;
		else valid = false; // No other file may be a candidate for these clicks.
	} while (valid && FindNextFileA(search, &entry));
	valid = valid && !campaign && !second && GetLastError() == ERROR_NO_MORE_FILES;
	FindClose(search);
	return valid;
}
}

bool GameTest::Begin_Delete_Test(const char *desktop_name)
{
	strcpy_s(campaign_save, Soviet ? Edition::Select("SOV01T.sav", "SOV01UMD.sav") :
		Edition::Select("ALL01T.sav", "ALL01UMD.sav"));
	constexpr char prefix[] = "RA2GameTest-delete-";
	constexpr wchar_t parent[] = L"\\build\\modern\\Delete";
	if (strncmp(desktop_name, prefix, sizeof(prefix) - 1) || Skirmish || Tutorial || Save || Load || Logic || Focus) return false;
	const DWORD length = GetCurrentDirectoryW(_countof(delete_directory), delete_directory);
	if (!length || length >= _countof(delete_directory) ||
			(GetFileAttributesW(delete_directory) & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
	// WinMain later changes to the directory of the executable.
	wchar_t executable[MAX_PATH]{};
	const DWORD size = GetModuleFileNameW(nullptr, executable, _countof(executable));
	if (!size || size >= _countof(executable) || _wcsnicmp(executable, delete_directory, length) ||
			_wcsicmp(executable + length, L"\\gamemd-modern.exe")) return false;
	const auto leaf = wcsrchr(delete_directory, L'\\');
	wchar_t expected[80]{};
	if (!leaf || leaf - delete_directory < _countof(parent) - 1 ||
		_wcsnicmp(leaf - (_countof(parent) - 1), parent, _countof(parent) - 1)) return false;
	swprintf_s(expected, L"%hs", desktop_name + 12);
	if (wcscmp(leaf + 1, expected) || !Check_Delete_Directory(false)) return false;
	swprintf_s(overwrite_title, L"Allied campaign %ls", expected);
	swprintf_s(second_title, L"Reserve %ls", expected);
	DebugString("TEST private delete directory starts empty\n");
	return true;
}

namespace {
enum class MenuStage { Initial, Settings, Returned, FilePage, FileReturn, Abort, Closing, Finished };
MenuStage menu_stage;
DWORD menu_changed;
bool menu_valid;
Cell preview_starts[MAX_PLAYERS];
int preview_players;
int menu_speed;

struct MenuButton {
	int command;
	const char *label;
};

const MenuButton escape_buttons[] = {
	{IDC_GAME_CONTROLS, "GUI:GameControls"}, {IDC_LOAD_GAME, "GUI:LoadGame"},
	{IDC_SAVE_GAME, "GUI:SaveGame"}, {IDC_DELETE_GAME, "GUI:DeleteGame"},
	{IDC_ABORT_MISSION, "GUI:AbortMission"}, {IDC_GOPTIONS_RESUME, "GUI:ResumeMission"}
};

const MenuButton settings_buttons[] = {
	{IDC_OPT_SOUND_BTN, "GUI:Sound"}, {IDC_OPT_KEYBOARD_BTN, "GUI:Keyboard"}, {IDC_BACK, "GUI:Back"}
};

const struct FileMenu {
	int command;
	int dialog;
	int list;
	MenuButton action;
	const wchar_t *capture;
} file_menus[] = {
	{IDC_SAVE_GAME, IDD_MISSION_SAVE, IDC_MISSION_SAVE_LIST, {IDC_MISSION_SAVE, "GUI:Save"}, L"save-page.png"},
	{IDC_LOAD_GAME, IDD_MISSION_LOAD, IDC_MISSION_LOAD_LIST, {IDC_MISSION_LOAD, "GUI:Load"}, L"load-page.png"},
	{IDC_DELETE_GAME, IDD_MISSION_DELETE, IDC_MISSION_DELETE_LIST, {IDC_MISSION_DELETE, "GUI:Delete"}, L"delete-page.png"}
};
size_t menu_page;

// Hit testing succeeds even if Windows clipped a logical child entirely
// outside a scaled game window. Check the same RGB buffer that Direct2D
// presents, including the art to the left of the paused game sidebar.
int Count_Menu_Pixels(const RECT &area, bool gold_only = false)
{
	const auto screen = VisibleSurface;
	if (!screen || screen->Bytes_Per_Pixel() != sizeof(Pixel32) ||
			area.left < 0 || area.top < 0 || area.right > screen->Get_Width() ||
			area.bottom > screen->Get_Height() || area.left >= area.right || area.top >= area.bottom) return 0;
	const auto pixels = static_cast<const Pixel32 *>(screen->Lock(Point2D(area.left, area.top)));
	if (!pixels) return 0;
	const int pitch = screen->Stride() / sizeof(Pixel32);
	int count = 0;
	for (int y = 0; y < area.bottom - area.top; ++y) {
		for (int x = 0; x < area.right - area.left; ++x) {
			const auto color = pixels[y * pitch + x] & 0x00ffffff;
			if (gold_only ? color == 0xffff00 : color != 0) ++count;
		}
	}
	screen->Unlock();
	return count;
}

bool Check_Menu_Background(int width, int height)
{
	// Each of the shipped UI themes has a dark, non-black backdrop,
	// a metallic edge and a command bar up to the first sidebar button.
	int blank = 0;
	for (int x = width / 8; x < width; x += width / 4) {
		for (int y = height / 8; y < height; y += height / 4) {
			if (!Count_Menu_Pixels({x - 4, y - 4, x + 4, y + 4})) ++blank;
		}
		if (!Count_Menu_Pixels({x - 4, height - 28, x + 4, height - 4})) ++blank;
	}
	DebugString("TEST Escape blank background patches=%d\n", blank);
	return !blank;
}

bool Check_Left_Panel(HWND dialog, HWND item, int tolerance, bool center_y)
{
	RECT panel{}, area{};
	if (!item || !IsWindowVisible(item) || !GetWindowRect(item, &area) || !GetClientRect(dialog, &panel)) return false;
	// Longer save lists acquire a separate vertical scrollbar. Its width
	// is taken from the list, so their union is the authored panel.
	for (HWND bar = FindWindowExA(dialog, nullptr, "Scrollbar", nullptr); bar;
	     bar = FindWindowExA(dialog, bar, "Scrollbar", nullptr)) {
		RECT edge{};
		if (IsWindowVisible(bar) && GetWindowRect(bar, &edge) &&
			abs(edge.left - area.right) <= 1 && edge.top == area.top && edge.bottom == area.bottom) {
			area.right = edge.right;
			break;
		}
	}
	MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&area), 2);
	panel.right -= 168;
	panel.bottom -= 32;
	const int dx = (area.left + area.right - panel.right) / 2;
	const int dy = (area.top + area.bottom - panel.bottom) / 2;
	DebugString("TEST Escape content id=%d offset=%d,%d\n", GetDlgCtrlID(item), dx, dy);
	return area.left >= 0 && area.right <= panel.right && area.top >= 0 && area.bottom <= panel.bottom &&
		abs(dx) <= tolerance && (!center_y || abs(dy) <= tolerance);
}

template<size_t Size>
bool Check_Menu_Buttons(HWND dialog, const MenuButton (&expected)[Size])
{
	bool valid = true;
	RECT prev{}, client{};
	GetClientRect(dialog, &client);
	for (const auto &item : expected) {
		auto button = GetDlgItem(dialog, item.command);
		RECT area{};
		GetWindowRect(button, &area);
		MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&area), 2);
		const POINT center{(area.left + area.right) / 2, (area.top + area.bottom) / 2};
		HWND hit = ChildWindowFromPointEx(dialog, center, CWP_SKIPINVISIBLE);
		wchar_t text[256]{};
		SendMessage(button, OD_GETTEXTW, _countof(text), LPARAM(text));
		const wchar_t *label = StringTable::LoadString(item.label, nullptr, __FILE__, __LINE__);
		const bool matches = label && *text && !wcscmp(text, label);
		RECT draw = area;
		MapWindowPoints(dialog, MainWindow, reinterpret_cast<POINT *>(&draw), 2);
		InflateRect(&draw, -4, -2);
		const int pixels = Count_Menu_Pixels(draw);
		DebugString("TEST Escape id=%d x=%ld y=%ld w=%ld h=%ld visible=%d hit=%d label=%d pixels=%d\n", item.command,
			area.left, area.top, area.right - area.left, area.bottom - area.top, IsWindowVisible(button),
			GetDlgCtrlID(hit), int(matches), pixels);
		if (item.command == IDC_GAME_CONTROLS && menu_stage == MenuStage::Initial) {
			valid &= area.left > 64 && client.bottom > 64 && Check_Menu_Background(area.left - 32, client.bottom);
		}
		// On the small RA2 keyboard page, Reset and the sidebar's Back
		// button occupy different columns on the same row.
		const bool same_column = area.left < prev.right && prev.left < area.right;
		const bool overlap = same_column && area.top < prev.bottom;
		if (!button || !IsWindowVisible(button) || hit != button || !matches || pixels < 100 || overlap ||
			area.right <= area.left || area.bottom <= area.top || area.left < 0 ||
			area.right > client.right || area.bottom > client.bottom) valid = false;
		prev = area;
	}
	return valid;
}

void Click_Game_Point(int x, int y)
{
	Display::GetViewport(MainWindow).ToClient(x, y);
	PostMessage(MainWindow, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
	PostMessage(MainWindow, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
	Windows_Message_Handler();
}

bool Click_List_Row(HWND list, int row)
{
	if (!list || !IsWindowVisible(list) || row < 0 || row >= SendMessage(list, LB_GETCOUNT, 0, 0)) return false;
	SendMessage(list, LB_SETTOPINDEX, row, 0);
	RECT item{};
	if (SendMessage(list, LB_GETITEMRECT, row, LPARAM(&item)) == LB_ERR || IsRectEmpty(&item)) return false;
	MapWindowPoints(list, MainWindow, reinterpret_cast<POINT *>(&item), 2);
	Click_Game_Point((item.left + item.right) / 2, (item.top + item.bottom) / 2);
	return SendMessage(list, LB_GETCURSEL, 0, 0) == row;
}

enum class ShellStage { Start, Extras, BackFromExtras, ConfirmExit, Cancelled, Options, Keyboard, Returned, Done };
ShellStage shell_stage;
DWORD shell_started;
bool keyboard_valid;

int mode_prompts;
bool reject_mode;

void CALLBACK Reply_To_Display_Prompt(HWND, UINT, UINT_PTR, DWORD)
{
	if (WS_Top_Window_ID() != IDD_OPT_CONFIRM_MODE || GameTest::ReadyDialog != IDD_OPT_CONFIRM_MODE) return;
	const int reply = ++mode_prompts == 2 && reject_mode ? IDC_TRY_MODE_CANCEL : IDC_TRY_MODE_OK;
	PostMessage(WS_Top_Window(), WM_COMMAND, MAKEWPARAM(reply, BN_CLICKED), 0);
}

// Exercise the actual combo notification and both nested confirmation dialogs.
// Always finish on the launch mode so the remaining menu checks use that size.
bool Check_Shell_Mode_Changes(HWND dialog)
{
	HWND combo = GetDlgItem(dialog, IDC_OPTMAIN_RESOLUTION);
	const int original = SendMessage(combo, CB_GETCURSEL, 0, 0);
	int low = -1, medium = -1, large = -1, hd = -1, wide = -1;
	for (int i = 0; i < SendMessage(combo, CB_GETCOUNT, 0, 0); ++i) {
		char label[64]{};
		SendMessage(combo, OD_COMBOGETTEXT, i, LPARAM(label));
		if (!strcmp(label, "640 x 480 x 32")) low = i;
		if (!strcmp(label, "800 x 600 x 32")) medium = i;
		if (!strcmp(label, "1024 x 768 x 32")) large = i;
		if (!strcmp(label, "1280 x 720 x 32")) hd = i;
		if (!strcmp(label, "1920 x 1080 x 32")) wide = i;
	}
	if (original < 0 || low < 0 || medium < 0 || large < 0) return false;
	struct Trial { int index; bool cancel; };
	const Trial modes[] = {{low}, {medium}, {large}, {hd}, {wide}, {medium, true}, {low}, {original}};
	bool valid = true;
	int step = 0;
	for (const auto &trial : modes) {
		const int target = trial.index;
		const int before = SendMessage(combo, CB_GETCURSEL, 0, 0);
		++step;
		if (target < 0 || target == before) continue;
		reject_mode = trial.cancel;
		mode_prompts = 0;
		if (!SetTimer(MainWindow, 63008, 80, Reply_To_Display_Prompt)) return false;
		SendMessage(combo, CB_SETCURSEL, target, 0);
		SendMessage(dialog, WM_COMMAND, MAKEWPARAM(IDC_OPTMAIN_RESOLUTION, CBN_SELCHANGE), LPARAM(combo));
		KillTimer(MainWindow, 63008);
		Windows_Message_Handler();
		wchar_t frame[48];
		swprintf_s(frame, L"shell-resize-%d.png", step);
		GameTest::Capture(frame);
		const int expected = reject_mode ? before : target;
		char label[64]{};
		SendMessage(combo, OD_COMBOGETTEXT, expected, LPARAM(label));
		int width = 0, height = 0;
		sscanf_s(label, "%d x %d", &width, &height);
		RECT panel{};
		GetClientRect(dialog, &panel);
		bool correct = mode_prompts == 2 && width == panel.right && height == panel.bottom &&
			VisibleSurface && width == VisibleSurface->Get_Width() && height == VisibleSurface->Get_Height() &&
			SendMessage(combo, CB_GETCURSEL, 0, 0) == expected;
		// The Win32 controls still exist when the backing surface contains
		// just a few repainted sliders and the previous confirmation box.
		const int labels[] = {IDC_OPTMAIN_RESOLUTION, IDC_DIFFICULTY_LABEL, IDC_SCROLL_SPEED_LABEL,
			IDC_OPTMAIN_KEYBOARD, IDC_OPTMAIN_NETWORK, IDC_BACK};
		for (int id : labels) {
			RECT area{};
			GetWindowRect(GetDlgItem(dialog, id), &area);
			MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&area), 2);
			if (Count_Menu_Pixels(area, true) < 5) {
				DebugString("TEST missing settings label id=%d\n", id);
				correct = false;
			}
		}
		DebugString("TEST shell resize step=%d %dx%d prompts=%d cancel=%d correct=%d\n",
			step, width, height, mode_prompts, int(trial.cancel), int(correct));
		valid &= correct;
	}
	return valid;
}

void CALLBACK Inspect_Shell_Menu(HWND window, UINT, UINT_PTR timer, DWORD)
{
	const bool exit = shell_stage == ShellStage::ConfirmExit;
	const bool keyboard = shell_stage == ShellStage::Keyboard;
	const bool extras = shell_stage == ShellStage::Extras;
	const int expected = extras ? IDD_MOVIES_AND_CREDITS : exit ? IDD_MSGBOX_2BUTTON : keyboard ? IDD_OPT_KEYBOARD : IDD_OPT_MAIN;
	const auto dialog = WS_Top_Window();
	const DWORD elapsed = GetTickCount() - shell_started;
	if (elapsed < 800) return;
	if (!dialog || WS_Top_Window_ID() != expected || GameTest::ReadyDialog != expected || !IsWindowVisible(dialog)) {
		if (elapsed < 8000) return;
		DebugString("TEST shell transition failed expected=%d dialog=%d\n", expected, WS_Top_Window_ID());
		KillTimer(window, timer);
		shell_stage = ShellStage::Done;
		return;
	}
	KillTimer(window, timer);
	if (exit) GameTest::Capture(L"exit-confirm.png");
	if (shell_stage == ShellStage::Options) GameTest::Capture(L"shell-options.png");
	RECT area{};
	GetWindowRect(dialog, &area);
	MapWindowPoints(nullptr, window, reinterpret_cast<POINT *>(&area), 2);
	const auto surface = VisibleSurface;
	bool valid = surface && abs(area.left + area.right - surface->Get_Width()) <= 2 &&
		abs(area.top + area.bottom - surface->Get_Height()) <= 2;
	DebugString("TEST shell dialog=%d x=%ld y=%ld w=%ld h=%ld centered=%d\n", expected, area.left, area.top,
		area.right - area.left, area.bottom - area.top, int(valid));
	int next = IDC_BACK;
	if (extras) {
		const MenuButton buttons[] = {{IDC_PLAY_MOVIES, "GUI:PlayMovies"}, {IDC_VIEW_CREDITS, "GUI:ViewCredits"},
			{IDC_BACK, "GUI:MainMenu"}};
		valid &= Check_Menu_Buttons(dialog, buttons);
		GameTest::Capture(L"extras.png");
		shell_stage = ShellStage::BackFromExtras;
	} else if (exit) {
		const MenuButton buttons[] = {{IDC_MSGBOX_OK, Edition::Select("GUI:Ok", "TXT_OK")}, {IDCANCEL, "GUI:Cancel"}};
		valid &= Check_Menu_Buttons(dialog, buttons);
		// A centered but undersized dialog clips both the background and
		// the right-hand ends of otherwise clickable, correctly named buttons.
		valid &= PopupBackdropShape && area.right - area.left == PopupBackdropShape->Get_Width() &&
			area.bottom - area.top == PopupBackdropShape->Get_Height();
		for (const auto &item : buttons) {
			RECT button{};
			GetClientRect(GetDlgItem(dialog, item.command), &button);
			valid &= OwnerDraw::CloseButtonShape && button.right == OwnerDraw::CloseButtonShape->Get_Width() &&
				button.bottom == OwnerDraw::CloseButtonShape->Get_Height();
		}
		shell_stage = ShellStage::Cancelled;
		next = IDCANCEL;
	} else if (keyboard) {
		const MenuButton buttons[] = {{IDC_KEY_ASSIGN, "GUI:Assign"}, {IDC_KEY_RESET_ALL, "GUI:ResetAll"},
			{IDC_BACK, "GUI:Back"}};
		auto category = GetDlgItem(dialog, IDC_KEY_CATEGORY);
		auto commands = GetDlgItem(dialog, IDC_KEY_COMMANDS);
		RECT left{}, right{};
		GetWindowRect(category, &left);
		GetWindowRect(commands, &right);
		MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&left), 2);
		MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&right), 2);
		const int dx = (left.left + right.right - (area.right - area.left - 168)) / 2;
		const int categories = SendMessage(category, CB_GETCOUNT, 0, 0);
		const int count = SendMessage(commands, LB_GETCOUNT, 0, 0);
		const bool clicked = Click_List_Row(commands, count > 1 ? 1 : 0);
		DebugString("TEST keyboard categories=%d commands=%d offset=%d clicked=%d\n", categories, count, dx, int(clicked));
		valid &= left.right <= right.left && abs(dx) < 24 && categories > 0 && count > 0 && clicked;
		if (Edition::IsRA2() && area.bottom - area.top < 480) {
			RECT box{}, text{};
			valid &= GetWindowRect(GetDlgItem(dialog, IDC_KEY_DESCRIPTION_BOX), &box) &&
				GetWindowRect(GetDlgItem(dialog, IDC_KEY_DESCRIPTION), &text);
			MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&box), 2);
			MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&text), 2);
			DebugString("TEST keyboard description gap=%ld inset=%ld\n", box.top - left.bottom, text.top - box.top);
			valid &= box.top >= left.bottom && text.top > box.top && text.bottom <= box.bottom;
		}
		valid &= Check_Menu_Buttons(dialog, buttons);
		GameTest::Capture(L"shell-keyboard.png");
		keyboard_valid &= valid;
		shell_stage = ShellStage::Returned;
	} else {
		const MenuButton buttons[] = {{IDC_OPTMAIN_KEYBOARD, "GUI:Keyboard"},
			{IDC_OPTMAIN_NETWORK, "GUI:Network"}, {IDC_BACK, "GUI:MainMenu"}};
		valid &= Check_Menu_Buttons(dialog, buttons);
		if (shell_stage == ShellStage::Options) {
			keyboard_valid = valid;
			shell_stage = ShellStage::Keyboard;
			next = IDC_OPTMAIN_KEYBOARD;
		} else {
			valid &= keyboard_valid;
			if (GameTest::Extended && Edition::IsRA2() && !Debug_IngameModeChange) {
				valid &= Check_Shell_Mode_Changes(dialog);
			}
			shell_stage = ShellStage::Done;
		}
	}
	if (!GameTest::Post_Click_Control(next)) {
		PostMessage(dialog, WM_COMMAND, MAKEWPARAM(next, BN_CLICKED), 0);
		valid = false;
		keyboard_valid = false;
	}
	if (shell_stage == ShellStage::Keyboard || shell_stage == ShellStage::Returned) {
		shell_started = GetTickCount();
		SetTimer(window, timer, 20, Inspect_Shell_Menu);
		return;
	}
	if (valid) DebugString(extras ? "TEST extras correct\n" : exit ? "TEST exit confirmation correct\n" : "TEST shell options correct\n");
}

enum class DeleteStage { Enter, SaveRow, Overwrite, SavePrompt, Notice, OpenDelete, DeleteRow,
	FirstDelete, Cancel, Restored, Confirm, Returned, Remaining, ConfirmLast };
DeleteStage delete_stage;
wchar_t original_title[128];

struct MissionTestFile {
	const char *name;
	BY_HANDLE_FILE_INFORMATION identity{};
	std::unique_ptr<unsigned char[]> bytes;

	bool Check(const wchar_t *title, bool remember = false);
};
MissionTestFile campaign_file{campaign_save};
MissionTestFile second_file{second_save};

// The first save must have been created by this campaign after the empty
// directory check. Recheck the actual file, not just its displayed label,
// before either positive confirmation and after cancelling deletion.
bool MissionTestFile::Check(const wchar_t *title, bool remember)
{
	HANDLE file = CreateFileA(save::Path(name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
		FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	BY_HANDLE_FILE_INFORMATION info{};
	SaveVersionInfo header;
	bool valid = GetFileInformationByHandle(file, &info) && info.nNumberOfLinks == 1 &&
		!(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
		Get_Savefile_Info(name, &header) && header.Get_Game_Type() == GAME_NORMAL &&
		header.Get_Scenario_Number() == Scen->Scenario && header.Get_Campaign_Number() == Scen->Campaign &&
		!wcscmp(header.Get_Scenario_Description(), title);
	if (valid && !remember) {
		valid = info.dwVolumeSerialNumber == identity.dwVolumeSerialNumber &&
			info.nFileIndexHigh == identity.nFileIndexHigh && info.nFileIndexLow == identity.nFileIndexLow &&
			info.nFileSizeHigh == identity.nFileSizeHigh && info.nFileSizeLow == identity.nFileSizeLow &&
			!CompareFileTime(&info.ftLastWriteTime, &identity.ftLastWriteTime);
	}
	if (valid && GameTest::Extended) {
		// Hold a read-only handle while comparing, then release it before
		// each click so the game exercises normal file sharing semantics.
		DWORD length = info.nFileSizeLow;
		if (remember) bytes.reset(new (std::nothrow) unsigned char[length]);
		valid = !info.nFileSizeHigh && length && bytes;
		unsigned char chunk[16384];
		DWORD offset = 0;
		while (valid && offset < length) {
			const DWORD wanted = MIN(DWORD(sizeof(chunk)), length - offset);
			DWORD read = 0;
			auto saved = bytes.get() + offset;
			valid = ReadFile(file, remember ? saved : chunk, wanted, &read, nullptr) && read == wanted &&
				(remember || !memcmp(saved, chunk, wanted));
			offset += wanted;
		}
	}
	CloseHandle(file);
	if (valid && remember) identity = info;
	return valid;
}

bool Check_Test_File(const wchar_t *title, bool remember = false)
{
	return Check_Delete_Directory(true) && campaign_file.Check(title, remember);
}

bool Check_Extra_Row(HWND list, bool select, bool remaining)
{
	const int count = remaining ? 1 : 2;
	if (!list || SendMessage(list, LB_GETCOUNT, 0, 0) != count ||
		!Check_Delete_Directory(!remaining, true) || !second_file.Check(second_title) ||
		(!remaining && !campaign_file.Check(overwrite_title))) return false;
	// Do not infer identity from sort order. Filesystems with coarse
	// timestamps may give two independent saves the same last-write time.
	int target = -1;
	for (int i = 0; i < count; ++i) {
		const auto entry = reinterpret_cast<const FileEntryClass *>(SendMessage(list, LB_GETITEMDATA, i, 0));
		if (!entry || entry == reinterpret_cast<const FileEntryClass *>(LB_ERR) || !entry->Valid || entry->Old ||
			entry->Type != GAME_NORMAL) return false;
		const bool second = !_stricmp(entry->Filename, second_save);
		if (!second && (remaining || _stricmp(entry->Filename, campaign_save))) return false;
		const wchar_t *wanted = second ? second_title : overwrite_title;
		wchar_t caption[128]{};
		const int length = SendMessage(list, LB_GETTEXTLEN, i, 0);
		if (length <= 0 || length >= int(_countof(caption))) return false;
		SendMessage(list, OD_GETITEMTEXTW, i, LPARAM(caption));
		if (wcscmp(entry->Descr, wanted) || wcscmp(caption, wanted)) return false;
		if (second == remaining) {
			if (target >= 0) return false;
			target = i;
		}
	}
	if (target < 0) return false;
	if (select) {
		SendMessage(list, LB_SETCURSEL, WPARAM(-1), 0);
		if (!Click_List_Row(list, target)) return false;
	}
	return SendMessage(list, LB_GETCURSEL, 0, 0) == target &&
		SendMessage(list, LB_GETSELCOUNT, 0, 0) == 1 && SendMessage(list, LB_GETSEL, target, 0) == 1;
}

bool Check_Test_Row(bool save, bool select = false)
{
	const HWND page = WS_Find_Dialog(save ? IDD_MISSION_SAVE : IDD_MISSION_DELETE);
	const HWND list = GetDlgItem(page, save ? IDC_MISSION_SAVE_LIST : IDC_MISSION_DELETE_LIST);
	if (GameTest::Extended && !save) return page && Check_Extra_Row(list, select,
		delete_stage == DeleteStage::Remaining || delete_stage == DeleteStage::ConfirmLast);
	const int row = save ? 1 : 0; // Only the Save page has a "new slot" row.
	const auto title = save ? original_title : overwrite_title;
	if (!page || !list || SendMessage(list, LB_GETCOUNT, 0, 0) != row + 1 || !Check_Test_File(title)) return false;
	const auto entry = reinterpret_cast<const FileEntryClass *>(SendMessage(list, LB_GETITEMDATA, row, 0));
	if (!entry || entry == reinterpret_cast<const FileEntryClass *>(LB_ERR) || !entry->Valid || entry->Old ||
		entry->Type != GAME_NORMAL || _stricmp(entry->Filename, campaign_save) || wcscmp(entry->Descr, title)) return false;
	if (select) {
		SendMessage(list, LB_SETCURSEL, WPARAM(-1), 0);
		if (!Click_List_Row(list, row)) return false;
	}
	return SendMessage(list, LB_GETCURSEL, 0, 0) == row;
}

// Compare the exact region covered by the modal, away from the command
// sidebar. Tolerate a cursor, changed selection focus or a blinking caret.
bool Check_Delete_Background(bool restored, HWND changed_list = nullptr)
{
	const auto shape = GameTest::Soviet ? SovietPopupBackdropShape : AlliedPopupBackdropShape;
	const auto screen = VisibleSurface;
	if (!shape || !screen) return false;
	const int width = shape->Get_Width(), height = shape->Get_Height();
	const int left = (screen->Get_Width() - width + 1) / 2;
	const int top = (screen->Get_Height() - height + 1) / 2;
	if (width <= 0 || height <= 0 || left < 0 || top < 0) return false;
	RECT changed{};
	if (changed_list) {
		// Only these rows may change after deleting one of the two files.
		if (!GetWindowRect(changed_list, &changed)) return false;
		MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&changed), 2);
		changed.bottom = changed.top + 2 * SendMessage(changed_list, LB_GETITEMHEIGHT, 0, 0) + 4;
	}
	const auto pixels = static_cast<const Pixel32 *>(screen->Lock(Point2D(left, top)));
	if (!pixels) return false;
	const int pitch = screen->Stride() / sizeof(Pixel32);
	static Pixel32 samples[48][80];
	int different = 0;
	for (int y = 0; y < 48; ++y) {
		for (int x = 0; x < 80; ++x) {
			const POINT point{left + width * x / 80, top + height * y / 48};
			if (changed_list && PtInRect(&changed, point)) continue;
			const auto rgb = pixels[(height * y / 48) * pitch + (width * x / 80)] & 0x00ffffff;
			if (!restored) samples[y][x] = rgb;
			else if (samples[y][x] != rgb) ++different;
		}
	}
	screen->Unlock();
	if (changed_list) DebugString("TEST after deletion %d changed pixels outside updated rows\n", different);
	else if (restored) DebugString("TEST restored list changed %d of 3840 pixels under popup\n", different);
	return different <= 384;
}

// A correct LB_GETCURSEL does not guarantee that the rendered highlight
// or text moved when the old row was removed.
bool Check_Delete_Rows_Drawn(HWND list, bool remaining)
{
	const int height = SendMessage(list, LB_GETITEMHEIGHT, 0, 0);
	const int selected = SendMessage(list, LB_GETCURSEL, 0, 0);
	RECT area{};
	if (!IsWindowVisible(list) || !GetClientRect(list, &area) || height < 8 || area.bottom < 2 * height) return false;
	MapWindowPoints(list, MainWindow, reinterpret_cast<POINT *>(&area), 2);
	const auto screen = VisibleSurface;
	if (!screen || area.left < 0 || area.top < 0 || area.right > screen->Get_Width() ||
		area.bottom > screen->Get_Height()) return false;
	const auto pixels = static_cast<const Pixel32 *>(screen->Lock(Point2D(area.left, area.top)));
	if (!pixels) return false;
	const int pitch = screen->Stride() / sizeof(Pixel32);
	int gold[2]{}, red[2]{};
	for (int row = 0; row < 2; ++row) {
		for (int y = row * height + 3; y < (row + 1) * height - 2; ++y) {
			for (int x = 4; x < area.right - area.left - 4; ++x) {
				const auto color = pixels[y * pitch + x] & 0x00ffffff;
				if (color == 0xffff00) ++gold[row];
				if (color == 0xff0000) ++red[row];
			}
		}
	}
	screen->Unlock();
	DebugString("TEST deletion list selected=%d gold=%d,%d red=%d,%d\n", selected, gold[0], gold[1], red[0], red[1]);
	return selected >= 0 && selected < 2 && red[selected] > 100 && red[1 - selected] < 20 &&
		gold[0] > 20 && (remaining ? gold[1] < 20 : gold[1] > 20);
}

bool Check_Test_Popup(HWND dialog, const wchar_t *expected, bool notice = false)
{
	wchar_t text[512]{};
	HWND label = GetDlgItem(dialog, IDC_MSGBOX_TEXT);
	if (!label || !IsWindowVisible(label)) return false;
	SendMessage(label, OD_GETTEXTW, _countof(text), LPARAM(text));
	if (!expected || !*expected || wcscmp(expected, text)) return false;
	RECT area{}, content{};
	GetWindowRect(dialog, &area);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&area), 2);
	GetWindowRect(label, &content);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&content), 2);
	const auto shape = GameTest::Soviet ? SovietPopupBackdropShape : AlliedPopupBackdropShape;
	const auto screen = VisibleSurface;
	bool valid = screen && shape && area.right - area.left == shape->Get_Width() &&
		area.bottom - area.top == shape->Get_Height() &&
		abs(area.left + area.right - screen->Get_Width()) <= 2 &&
		abs(area.top + area.bottom - screen->Get_Height()) <= 2 &&
		content.left >= area.left && content.right <= area.right && content.top >= area.top &&
		content.bottom <= area.bottom && Count_Menu_Pixels(content) > 100;
	const MenuButton yes_no[] = {{IDC_MSGBOX_OK, "TXT_YES"}, {IDCANCEL, "TXT_NO"}};
	const MenuButton ok[] = {{IDC_MSGBOX_OK, "TXT_OK"}};
	valid &= notice ? Check_Menu_Buttons(dialog, ok) : Check_Menu_Buttons(dialog, yes_no);
	// 300 x 200 DLU templates place the text at (40,40) and stack the
	// actions on the right. Test their real hit boxes in the native SHP.
	const int width = area.right - area.left, height = area.bottom - area.top;
	valid &= abs(content.left - area.left - MulDiv(40, width, 300)) <= 2 &&
		abs(content.top - area.top - MulDiv(40, height, 200)) <= 2;
	for (int id : {IDC_MSGBOX_OK, IDCANCEL}) {
		if (notice && id == IDCANCEL) continue;
		RECT button{};
		GetWindowRect(GetDlgItem(dialog, id), &button);
		MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&button), 2);
		const int y = notice || id == IDCANCEL ? 175 : 155;
		valid &= OwnerDraw::CloseButtonShape && button.right - button.left == OwnerDraw::CloseButtonShape->Get_Width() &&
			button.bottom - button.top == OwnerDraw::CloseButtonShape->Get_Height() &&
			abs((button.left + button.right) / 2 - MulDiv(207 * 2 + 83, width, 600)) <= 2 &&
			abs((button.top + button.bottom) / 2 - MulDiv(y * 2 + 15, height, 400)) <= 2;
	}
	DebugString("TEST campaign popup stage=%d x=%ld y=%ld w=%ld h=%ld correct=%d\n",
		int(delete_stage), area.left, area.top, area.right - area.left, area.bottom - area.top, int(valid));
	// Complete the sequence and leave all captures if a visual check failed.
	// A wrong message, save, or list selection always stops the test.
	menu_valid &= valid;
	return true;
}

bool Inspect_Delete_Menu(HWND dialog)
{
	auto click = [](DeleteStage stage, int id) {
		delete_stage = stage;
		return GameTest::Post_Click_Control(id);
	};
	auto label = [](const char *id) { return StringTable::LoadString(id, nullptr, __FILE__, __LINE__); };
	switch (delete_stage) {
	case DeleteStage::Enter:
		GameTest::Capture(L"escape.png");
		menu_valid = Check_Menu_Buttons(dialog, escape_buttons);
		if (Session.Type != GAME_NORMAL || !Scen || _strnicmp(Scen->ScenarioName, campaign_save, strlen(campaign_save) - 3)) return false;
		swprintf_s(original_title, L"[%.125ls]", Scen->UINameLoaded);
		if (!Check_Test_File(original_title, true)) return false;
		if (GameTest::Soviet) {
			// Reproduce the localized first-mission filename in the confirmation.
			if (wcscpy_s(overwrite_title, original_title)) return false;
		}
		DebugString("TEST isolated %s autosave verified\n", GameTest::Soviet ? "Soviet" : "Allied");
		return click(DeleteStage::SaveRow, IDC_SAVE_GAME);
	case DeleteStage::SaveRow:
		if (!Check_Test_Row(true, true)) return false;
		SendMessage(GetDlgItem(dialog, IDC_MISSION_SAVE_DESC), OD_SETTEXTW, 0, LPARAM(overwrite_title));
		delete_stage = DeleteStage::Overwrite;
		return true;
	case DeleteStage::Overwrite: {
		GameTest::Capture(L"save-page.png");
		wchar_t edit[80]{};
		SendMessage(GetDlgItem(dialog, IDC_MISSION_SAVE_DESC), OD_GETTEXTW, _countof(edit), LPARAM(edit));
		if (!Check_Test_Row(true) || wcscmp(edit, overwrite_title)) return false;
		return click(DeleteStage::SavePrompt, IDC_MISSION_SAVE);
	}
	case DeleteStage::SavePrompt:
		GameTest::Capture(L"save-overwrite.png");
		if (!Check_Test_Popup(dialog, label("TXT_CONFIRM_SAVE")) || !Check_Test_Row(true)) return false;
		return click(DeleteStage::Notice, IDC_MSGBOX_OK);
	case DeleteStage::Notice:
		GameTest::Capture(L"save-notice.png");
		if (!Check_Test_Popup(dialog, label("TXT_GAME_WAS_SAVED"), true) ||
			!Check_Test_File(overwrite_title, true)) return false;
		DebugString("TEST overwrite and save notice correct\n");
		return click(DeleteStage::OpenDelete, IDC_MSGBOX_OK);
	case DeleteStage::OpenDelete:
		if (!Check_Test_File(overwrite_title)) return false;
		if (GameTest::Extended) {
			if (GetFileAttributesA(save::Path(second_save).c_str()) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND ||
				!Save_Game(second_save, second_title, false) || !Check_Delete_Directory(true, true) ||
				!campaign_file.Check(overwrite_title) || !second_file.Check(second_title, true)) return false;
			DebugString("TEST two isolated mission saves verified\n");
		}
		return click(DeleteStage::DeleteRow, IDC_DELETE_GAME);
	case DeleteStage::DeleteRow:
		if (!Check_Test_Row(false, true)) return false;
		delete_stage = DeleteStage::FirstDelete;
		return true;
	case DeleteStage::FirstDelete:
	case DeleteStage::Restored: {
		const bool restored = delete_stage == DeleteStage::Restored;
		GameTest::Capture(restored ? L"delete-restored.png" : L"delete-page.png");
		if (!Check_Test_Row(false)) return false;
		menu_valid &= Check_Delete_Background(restored);
		const MenuButton buttons[] = {{IDC_MISSION_DELETE, "GUI:Delete"}, {IDC_BACK, "GUI:Back"}};
		menu_valid &= Check_Menu_Buttons(dialog, buttons);
		menu_valid &= Check_Left_Panel(dialog, GetDlgItem(dialog, IDC_MISSION_DELETE_LIST), 4, false);
		if (GameTest::Extended) menu_valid &= Check_Delete_Rows_Drawn(GetDlgItem(dialog, IDC_MISSION_DELETE_LIST), false);
		if (restored) DebugString("TEST delete cancelled and list restored\n");
		return click(restored ? DeleteStage::Confirm : DeleteStage::Cancel, IDC_MISSION_DELETE);
	}
	case DeleteStage::Cancel:
	case DeleteStage::Confirm:
	case DeleteStage::ConfirmLast: {
		const bool last = delete_stage == DeleteStage::ConfirmLast;
		const bool cancel = delete_stage == DeleteStage::Cancel;
		GameTest::Capture(last ? L"delete-last-confirm.png" : cancel ? L"delete-confirm.png" : L"delete-confirm-again.png");
		wchar_t question[256]{};
		_snwprintf_s(question, _countof(question), _TRUNCATE, L"%ls\n\n%ls", label("TXT_DELETE_FILE_QUERY"),
			last ? second_title : overwrite_title);
		if (!Check_Test_Popup(dialog, question) || !Check_Test_Row(false)) return false;
		if (cancel) return click(DeleteStage::Restored, IDCANCEL);
		return click(GameTest::Extended && !last ? DeleteStage::Remaining : DeleteStage::Returned, IDC_MSGBOX_OK);
	}
	case DeleteStage::Remaining: {
		GameTest::Capture(L"delete-remaining.png");
		const HWND list = GetDlgItem(dialog, IDC_MISSION_DELETE_LIST);
		if (!Check_Test_Row(false) || WS_Find_Dialog(IDD_MSGBOX_2BUTTON) ||
			!IsWindowEnabled(GetDlgItem(dialog, IDC_MISSION_DELETE))) return false;
		const MenuButton buttons[] = {{IDC_MISSION_DELETE, "GUI:Delete"}, {IDC_BACK, "GUI:Back"}};
		menu_valid &= Check_Menu_Buttons(dialog, buttons);
		menu_valid &= Check_Left_Panel(dialog, list, 4, false);
		menu_valid &= Check_Delete_Background(true, list);
		menu_valid &= Check_Delete_Rows_Drawn(list, true);
		DebugString("TEST selected save removed and remaining save unchanged\n");
		return click(DeleteStage::ConfirmLast, IDC_MISSION_DELETE);
	}
	case DeleteStage::Returned:
		GameTest::Capture(L"delete-returned.png");
		if (!Check_Delete_Directory(false) || WS_Find_Dialog(IDD_MISSION_DELETE) ||
			IsWindowEnabled(GetDlgItem(dialog, IDC_DELETE_GAME)) || IsWindowEnabled(GetDlgItem(dialog, IDC_LOAD_GAME))) return false;
		menu_valid &= Check_Menu_Buttons(dialog, escape_buttons);
		DebugString("TEST last save deleted and Escape restored\n");
		menu_stage = MenuStage::Closing;
		return GameTest::Post_Click_Control(IDC_GOPTIONS_RESUME);
	}
	return false;
}

void CALLBACK Inspect_Escape_Menu(HWND window, UINT, UINT_PTR timer, DWORD)
{
	if (menu_stage == MenuStage::Finished) return;
	HWND dialog = WS_Top_Window();
	const int type = WS_Top_Window_ID();
	const DWORD elapsed = GetTickCount() - menu_changed;
	if (menu_stage == MenuStage::Closing && !dialog && SpecialDialog == SDLG_NONE) {
		KillTimer(window, timer);
		menu_stage = MenuStage::Finished;
		if (menu_valid && Options.GameSpeed == menu_speed) DebugString("TEST Escape layout correct\n");
		return;
	}
	if (elapsed > 6000) {
		DebugString("TEST Escape transition failed at stage %d dialog %d\n", int(menu_stage), type);
		if (GameTest::DeleteSave) DebugString("TEST delete transition timed out at stage %d\n", int(delete_stage));
		menu_stage = MenuStage::Finished;
		KillTimer(window, timer);
		if (dialog) SendMessage(GetDlgItem(dialog, IDC_BACK), BM_CLICK, 0, 0);
		return;
	}
	if (elapsed < 400 || !dialog || !IsWindowVisible(dialog)) return;
	if (GameTest::DeleteSave) {
		static bool checking = false;
		constexpr int expected[] = {IDD_OPT_CTRL_SP, IDD_MISSION_SAVE, IDD_MISSION_SAVE,
			IDD_MSGBOX_2BUTTON, IDD_MSGBOX_3, IDD_OPT_CTRL_SP, IDD_MISSION_DELETE,
			IDD_MISSION_DELETE, IDD_MSGBOX_2BUTTON, IDD_MISSION_DELETE, IDD_MSGBOX_2BUTTON, IDD_OPT_CTRL_SP,
			IDD_MISSION_DELETE, IDD_MSGBOX_2BUTTON};
		if (checking || menu_stage == MenuStage::Closing || type != expected[int(delete_stage)] || elapsed < 650) return;
		// A slow save can exhaust the debounce interval before the notice
		// even opens. Its first visible WM_TIMER can precede the owner-draw
		// pass. Wait for that pass before reading pixels or sending a click.
		if ((type == IDD_MSGBOX_2BUTTON || type == IDD_MSGBOX_3) && GameTest::ReadyDialog != type) return;
		// Row clicks pump messages. Ignore nested callbacks until the
		// current selection has been verified.
		checking = true;
		DebugString("TEST delete stage %d dialog %d\n", int(delete_stage), type);
		if (!Inspect_Delete_Menu(dialog)) {
			DebugString("TEST delete check failed at stage %d\n", int(delete_stage));
			menu_stage = MenuStage::Finished;
			KillTimer(window, timer);
			ExitProcess(1);
			return;
		}
		menu_changed = GetTickCount();
		checking = false;
		return;
	}
	if (menu_stage == MenuStage::Initial && type == IDD_OPT_CTRL_SP) {
		GameTest::Capture(L"escape.png");
		menu_valid = Check_Menu_Buttons(dialog, escape_buttons);
		if (GameTest::Focus) menu_valid &= GameTest::Check_Open_Menu_Focus(dialog);
		if (GameTest::RandomMap) {
			bool matches = preview_players >= 2 && Session.Is_Random_Map();
			for (int i = 0; i < preview_players; ++i) {
				const Cell actual = Scen->Get_Waypoint_Cell(i);
				if (actual != preview_starts[i]) {
					DebugString("TEST start %d preview=%d,%d actual=%d,%d\n", i, preview_starts[i].X,
						preview_starts[i].Y, actual.X, actual.Y);
					matches = false;
				}
			}
			DebugString("TEST random map %d starts match preview=%d\n", preview_players, int(matches));
			menu_valid &= matches;
		}
		menu_stage = MenuStage::Settings;
		menu_changed = GetTickCount();
		menu_valid &= GameTest::Post_Click_Control(IDC_GAME_CONTROLS);
	} else if (menu_stage == MenuStage::Settings && type == IDD_OPT_CTRL_GAME_MP) {
		GameTest::Capture(L"settings.png");
		menu_valid &= Check_Menu_Buttons(dialog, settings_buttons);
		menu_valid &= Check_Left_Panel(dialog, GetDlgItem(dialog, IDC_SCROLL_SPEED_SLIDER), 24, false);
		menu_stage = MenuStage::Returned;
		menu_changed = GetTickCount();
		menu_valid &= GameTest::Post_Click_Control(IDC_BACK);
	} else if ((menu_stage == MenuStage::Returned || menu_stage == MenuStage::FileReturn) && type == IDD_OPT_CTRL_SP) {
		if (menu_stage == MenuStage::Returned) GameTest::Capture(L"escape-returned.png");
		menu_valid &= Check_Menu_Buttons(dialog, escape_buttons);
		menu_changed = GetTickCount();
		// Visit only available pages, then go back without committing an
		// action. A fresh skirmish may not have any loadable saves yet.
		while (GameTest::Menus && menu_page < _countof(file_menus)) {
			HWND button = GetDlgItem(dialog, file_menus[menu_page].command);
			if (IsWindowEnabled(button)) {
				menu_stage = MenuStage::FilePage;
				menu_valid &= GameTest::Post_Click_Control(file_menus[menu_page].command);
				return;
			}
			if (!menu_page) menu_valid = false;
			++menu_page;
		}
		if (GameTest::Menus) {
			menu_stage = MenuStage::Abort;
			menu_valid &= GameTest::Post_Click_Control(IDC_ABORT_MISSION);
			return;
		}
		menu_stage = MenuStage::Closing;
		PostMessage(dialog, WM_KEYDOWN, VK_ESCAPE, 0x00010001);
		PostMessage(dialog, WM_KEYUP, VK_ESCAPE, LPARAM(0xc0010001u));
	} else if (menu_stage == MenuStage::FilePage && type == file_menus[menu_page].dialog) {
		const auto &page = file_menus[menu_page++];
		GameTest::Capture(page.capture);
		const MenuButton buttons[] = {page.action, {IDC_BACK, "GUI:Back"}};
		menu_valid &= Check_Menu_Buttons(dialog, buttons);
		menu_valid &= Check_Left_Panel(dialog, GetDlgItem(dialog, page.list), 4, false);
		menu_stage = MenuStage::FileReturn;
		menu_changed = GetTickCount();
		menu_valid &= GameTest::Post_Click_Control(IDC_BACK);
	} else if (menu_stage == MenuStage::Abort && type == IDD_MISSION_ABORT) {
		GameTest::Capture(L"abort-confirm.png");
		const MenuButton leave{IDC_GOPTIONS_LEAVE, "GUI:Leave"};
		const MenuButton resume{IDC_GOPTIONS_RESUME, "GUI:ResumeMission"};
		if (GameTest::Skirmish) {
			const MenuButton buttons[] = {leave, resume};
			menu_valid &= Check_Menu_Buttons(dialog, buttons) && !IsWindowVisible(GetDlgItem(dialog, IDC_GOPTIONS_RESTART));
		} else {
			const MenuButton buttons[] = {leave, {IDC_GOPTIONS_RESTART, "GUI:Restart"}, resume};
			menu_valid &= Check_Menu_Buttons(dialog, buttons);
		}
		auto prompt = GetDlgItem(dialog, -1);
		if (!prompt) prompt = GetDlgItem(dialog, 0xffff);
		menu_valid &= Check_Left_Panel(dialog, prompt, 2, true);
		menu_stage = MenuStage::Closing;
		menu_changed = GetTickCount();
		menu_valid &= GameTest::Post_Click_Control(IDC_GOPTIONS_RESUME);
	}
}
}

namespace {
enum class MapVisit { Enter, Returned, Select, Generate, Done };
MapVisit map_visit;
DWORD map_opened;
bool random_dialog_ok;

bool Check_Map_Media(HWND dialog, HWND list)
{
	const int row = SendMessage(list, LB_GETCURSEL, 0, 0);
	if (row < 0) return false;
	auto *map = reinterpret_cast<MultiMission *>(SendMessage(list, LB_GETITEMDATA, row, 0));
	const int index = Session.Options.ScenarioIndex;
	if (!map || map == reinterpret_cast<MultiMission *>(LB_ERR) ||
		index < 0 || index >= Session.Scenarios.Count()) return false;
	const int chosen = Session.Scenarios.ID(map);
	if (chosen < 0) return false;

	// Place the same map on simulated media under a unique logical name.
	CCFileClass input(map->Get_Filename());
	const int length = input.Size();
	if (length <= 0 || length > 16 * 1024 * 1024) return false;
	std::unique_ptr<char[]> contents(new char[length]);
	if (input.Read(contents.get(), length) != length) return false;
	RawFileClass media("test_media\\test_map.yrm");
	if (media.Write(contents.get(), length) != length) return false;
	media.Close();
	char root[] = "test_media";
	if (CDFileClass::Set_Search_Drives(root)) return false;
	char name[MAX_PATH];
	strcpy_s(name, map->Get_Filename());
	map->Set_Filename("test_map.yrm");
	MapPreviewClass preview;
	const bool selected = Set_Scenario_Info_From_Index(chosen);
	const int starts = RandomMapWaypointCount(chosen);
	const bool drawn = preview.Read_INI_Preview("test_map.yrm") && preview.Get_Preview_Surface();
	bool valid = selected && Session.ScenarioFileLength == unsigned(length) &&
		!strcmp(Session.ScenarioFileName, "test_map.yrm") && starts > 0 && drawn;
	DebugString("TEST selected map read=%d size=%d/%d name=%s starts=%d preview=%d\n",
		int(selected), Session.ScenarioFileLength, length, Session.ScenarioFileName, starts, int(drawn));
	map->Set_Filename(name);
	CDFileClass::Clear_Search_Drives();
	valid &= Set_Scenario_Info_From_Index(index);
	valid &= !Set_Scenario_Info_From_Index(Session.Scenarios.Count()) && !Set_Scenario_Info_From_Index(-2);

	// Simulate removal between preview and confirmation. The real picker
	// must stay open when Cancel is clicked in the nested retry prompt.
	char original[MAX_PATH];
	strcpy_s(original, Session.ScenarioFileName);
	map->Set_Filename("test_missing_map.yrm");
	missing_response = IDCANCEL;
	answered_missing_file = false;
	if (SetTimer(MainWindow, 63005, 20, Answer_Missing_File)) {
		valid &= !Accept_Map_Selection(dialog) && answered_missing_file;
		KillTimer(MainWindow, 63005);
	} else {
		valid = false;
	}
	map->Set_Filename(name);
	valid &= IsWindowVisible(dialog) && IsWindowVisible(list) && Session.Options.ScenarioIndex == index &&
		!strcmp(original, Session.ScenarioFileName) && SendMessage(list, LB_GETCURSEL, 0, 0) == row;
	if (valid) DebugString("TEST selected map on media and cancelled missing map correct\n");
	else DebugString("TEST map selection dialog=%d list=%d selected=%d/%d row=%d/%d retained=%d\n",
		IsWindowVisible(dialog), IsWindowVisible(list), Session.Options.ScenarioIndex, index,
		int(SendMessage(list, LB_GETCURSEL, 0, 0)), row, !strcmp(original, Session.ScenarioFileName));
	return valid;
}

bool Check_Map_Rows(HWND list)
{
	RECT client{};
	if (!IsWindowVisible(list) || !GetClientRect(list, &client)) return false;
	const int height = SendMessage(list, LB_GETITEMHEIGHT, 0, 0);
	const int count = SendMessage(list, LB_GETCOUNT, 0, 0);
	if (count <= 0 || height <= 0) return false;
	for (int i = 0; i < count; ++i) {
		const auto map = reinterpret_cast<const MultiMission *>(SendMessage(list, LB_GETITEMDATA, i, 0));
		const int length = SendMessage(list, LB_GETTEXTLEN, i, 0);
		wchar_t name[512]{};
		if (!map || map == reinterpret_cast<const MultiMission *>(LB_ERR) || length <= 0 || length >= int(_countof(name))) return false;
		SendMessage(list, OD_GETITEMTEXTW, i, LPARAM(name));
		if (wcscmp(name, map->Description())) return false;
	}
	const int visible = client.bottom / height;
	if (count <= visible) return true;
	RECT rect{};
	GetWindowRect(list, &rect);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&rect), 2);
	int x = (rect.left + rect.right) / 2, y = (rect.top + rect.bottom) / 2;
	Display::GetViewport(MainWindow).ToClient(x, y);
	POINT point{x, y};
	ClientToScreen(MainWindow, &point);
	const auto wheel = [&](short delta) {
		PostMessage(MainWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), MAKELPARAM(point.x, point.y));
		Windows_Message_Handler();
		return SendMessage(list, LB_GETTOPINDEX, 0, 0);
	};
	const int selected = SendMessage(list, LB_GETCURSEL, 0, 0);
	const int top = SendMessage(list, LB_GETTOPINDEX, 0, 0);
	SendMessage(list, LB_SETTOPINDEX, 0, 0);
	const int half = wheel(-WHEEL_DELTA / 2);
	const int down = wheel(-WHEEL_DELTA / 2);
	GameTest::Capture(L"map-scrolled.png");
	const int up = wheel(WHEEL_DELTA);
	SendMessage(list, LB_SETTOPINDEX, top, 0);
	UINT lines = 3;
	SystemParametersInfoA(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
	DebugString("TEST map wheel top=%d half=%d down=%d up=%d lines=%u\n", top, half, down, up, lines);
	return !half && (!lines || down > 0) && !up && selected == SendMessage(list, LB_GETCURSEL, 0, 0);
}
}

bool GameTest::Check_Map_Choice(HWND dialog)
{
	if (map_visit == MapVisit::Done) {
		// If a generation attempt fails, close the remaining selection
		// window so the smoke process reports failure instead of hanging.
		if (!map_opened) map_opened = GetTickCount();
		return GetTickCount() - map_opened < 1500 || Post_Click_Control(IDC_CANCEL);
	}
	if (!map_opened) {
		map_opened = GetTickCount();
		if (map_visit == MapVisit::Enter) Capture(L"map-first.png");
		if (map_visit == MapVisit::Returned) Capture(L"map-returned.png");
		return true;
	}
	if (GetTickCount() - map_opened < 200) return true;
	map_opened = 0;
	auto list = GetDlgItem(dialog, IDC_SELECTMAP_LIST);
	const int count = SendMessage(list, LB_GETCOUNT, 0, 0);
	if (count <= 0) return false;
	if (map_visit == MapVisit::Enter) {
		Capture(L"map-list.png");
		if (!Check_Map_Media(dialog, list)) DebugString("TEST map media selection failed\n");
		map_visit = MapVisit::Returned;
		return Post_Click_Control(IDC_CREATE_RANDOM_MAP);
	}
	const bool returning = map_visit == MapVisit::Returned;
	if (returning) {
		const bool rows = Check_Map_Rows(list);
		if (rows && random_dialog_ok) DebugString("TEST random map dialog returned\n");
		else DebugString("TEST map return invalid rows=%d random=%d\n", int(rows), int(random_dialog_ok));
	}
	const int button = returning ? IDC_CANCEL : RandomMap ? IDC_CREATE_RANDOM_MAP : IDC_USE_MAP;
	map_visit = returning ? MapVisit::Select : RandomMap ? MapVisit::Generate : MapVisit::Done;
	if (!Post_Click_Control(button)) return false;
	DebugString("TEST map choice visible with %d maps, command %d\n", count, button);
	return true;
}

bool GameTest::Check_Random_Map(HWND dialog)
{
	const bool generate = map_visit == MapVisit::Generate;
	const MenuButton buttons[] = {{IDC_MAPGEN_USE, "GUI:UseMap"}, {IDC_MAPGEN_LOAD, "GUI:LoadMap"},
		{IDC_MAPGEN_SAVE, "GUI:SaveMap"}, {IDC_MAPGEN_DELETE, "GUI:DeleteMap"}, {IDC_CANCEL, "GUI:Cancel"}};
	const MenuButton preview[] = {{IDC_MAPGEN_PREVIEW, "GUI:PreviewMap"}};
	const MenuButton surprise[] = {{IDC_MAPGEN_SURPRISE, "GUI:SurpriseMe"}};
	Capture(L"random-map.png");
	bool valid = Check_Menu_Buttons(dialog, buttons) && Check_Menu_Buttons(dialog, preview) && Check_Menu_Buttons(dialog, surprise);
	for (int id : {IDC_MAPGEN_MAP_TYPE, IDC_MAPGEN_TIME_OF_DAY, IDC_MAPGEN_THEATER, IDC_MAPGEN_MAP_SIZE, IDC_MAPGEN_RESOURCES}) {
		const int count = SendDlgItemMessage(dialog, id, CB_GETCOUNT, 0, 0);
		const int selected = SendDlgItemMessage(dialog, id, CB_GETCURSEL, 0, 0);
		valid &= count >= 2 && selected >= 0 && selected < count;
		DebugString("TEST random combo id=%d count=%d selected=%d\n", id, count, selected);
	}
	if (!generate) {
		random_dialog_ok = valid;
		return Click_Control(IDC_CANCEL);
	}
	map_visit = MapVisit::Done;
	if (!valid || !Click_Control(IDC_MAPGEN_PREVIEW)) return false;
	Windows_Message_Handler();
	if (Extended) {
		Capture(L"random-first-preview.png");
		if (!RandomMapGen.MapPreview || !RandomMapGen.MapPreview->Get_Preview_Surface() ||
			Get_Starting_Point_Count() != RandomMapGen.SeedData.NumPlayers) return false;
		const auto select = [dialog](int id, int value) {
			const auto combo = GetDlgItem(dialog, id);
			const int count = SendMessage(combo, CB_GETCOUNT, 0, 0);
			for (int i = 0; i < count; ++i) {
				if (SendMessage(combo, CB_GETITEMDATA, i, 0) != value) continue;
				SendMessage(combo, CB_SETCURSEL, i, 0);
				SendMessage(dialog, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), LPARAM(combo));
				return SendMessage(combo, CB_GETCURSEL, 0, 0) == i;
			}
			return false;
		};
		if (!select(IDC_MAPGEN_THEATER, THEATER_SNOW) || !select(IDC_MAPGEN_MAP_SIZE, MAPSIZE_VERY_LARGE)
			|| !select(IDC_MAPGEN_TIME_OF_DAY, TIME_OF_DAY_NIGHT)) return false;
		const auto players = GetDlgItem(dialog, IDC_MAPGEN_PLAYERS);
		SendMessage(players, TBM_SETPOS, TRUE, MAX_PLAYERS);
		SendMessage(dialog, WM_HSCROLL, MAKEWPARAM(TB_ENDTRACK, MAX_PLAYERS), LPARAM(players));
		if (RandomMapGen.SeedData.NumPlayers != MAX_PLAYERS || RandomMapGen.SeedData.Biome != THEATER_SNOW ||
			RandomMapGen.SeedData.Width != MAPSIZE_VERY_LARGE || RandomMapGen.SeedData.Time != TIME_OF_DAY_NIGHT ||
			IsWindowEnabled(GetDlgItem(dialog, IDC_MAPGEN_USE)) || !Click_Control(IDC_MAPGEN_PREVIEW)) return false;
		Windows_Message_Handler();
	}
	Capture(L"random-preview.png");
	const int starts = Get_Starting_Point_Count();
	DebugString("TEST random map starts=%d requested=%d\n", starts, RandomMapGen.SeedData.NumPlayers);
	if (starts < 2 || starts > MAX_PLAYERS) return false;
	preview_players = starts;
	for (int i = 0; i < starts; ++i) {
		if (Scen->HouseHomeCells[i] == CELL_NONE || Scen->HouseHomeCells[i] != Scen->Get_Waypoint_Cell(i)) return false;
		for (int j = 0; j < i; ++j) if (Scen->HouseHomeCells[i] == Scen->HouseHomeCells[j]) return false;
		preview_starts[i] = Scen->HouseHomeCells[i];
	}
	if (!RandomMapGen.MapPreview || !RandomMapGen.MapPreview->Get_Preview_Surface()
		|| starts != RandomMapGen.SeedData.NumPlayers || !Click_Control(IDC_MAPGEN_USE)) return false;
	DebugString("TEST random map preview accepted\n");
	return true;
}

bool GameTest::Select_Load_Game(HWND dialog)
{
	HWND list = GetDlgItem(dialog, IDC_MISSION_LOAD_LIST);
	const int count = SendMessage(list, LB_GETCOUNT, 0, 0);
	int target = -1;
	for (int row = 0; row < count; ++row) {
		const auto entry = reinterpret_cast<const FileEntryClass *>(SendMessage(list, LB_GETITEMDATA, row, 0));
		if (!entry || entry == reinterpret_cast<const FileEntryClass *>(LB_ERR) || !entry->Valid || entry->Old) return false;
		if (!lstrcmpiA(entry->Filename, Filename)) target = row;
	}
	DebugString("TEST shell load list rows=%d smoke row=%d\n", count, target);
	// Deselect the default row so only a successful pointer click can load.
	SendMessage(list, LB_SETCURSEL, WPARAM(-1), 0);
	bool valid = Click_List_Row(list, target);
	valid &= Check_Left_Panel(dialog, list, 4, true);
	const MenuButton buttons[] = {{IDC_MISSION_LOAD, "GUI:Load"}, {IDC_BACK, "GUI:Back"}};
	valid &= Check_Menu_Buttons(dialog, buttons);
	GameTest::Capture(L"shell-load.png");
	if (!valid || !GameTest::Click_Control(IDC_MISSION_LOAD)) return false;
	DebugString("TEST selected smoke.sav through load dialog\n");
	return true;
}

bool GameTest::Check_Version_Text(HWND dialog)
{
	const auto label = GetDlgItem(dialog, IDC_VERSION_TEXT);
	wchar_t text[128]{}, expected[128]{};
	SendMessage(label, OD_GETTEXTW, _countof(text), LPARAM(text));
	swprintf_s(expected, _countof(expected), L"%ls %ls",
		StringTable::LoadString("GUI:Version", nullptr, __FILE__, __LINE__),
		Edition::IsRA2() ? L"1.006 RE" : L"1.001 RE");
	RECT area{};
	const bool valid = label && IsWindowVisible(label) && !wcscmp(text, expected) &&
		Get_Display_Rect(label, &area) && !IsRectEmpty(&area) && Count_Menu_Pixels(area, true) > 20;
	DebugString("TEST menu version %s %s at %ld,%ld\n", Edition::Select("1.006 RE", "1.001 RE"),
		valid ? "visible" : "incorrect", area.left, area.top);
	return valid;
}

bool GameTest::Begin_Shell_Check()
{
	if (DeleteSave) return false;
	if (shell_stage != ShellStage::Start && shell_stage != ShellStage::BackFromExtras &&
			shell_stage != ShellStage::Cancelled) return false;
	const bool extras = shell_stage == ShellStage::Start;
	const bool exit = shell_stage == ShellStage::BackFromExtras;
	shell_stage = extras ? ShellStage::Extras : exit ? ShellStage::ConfirmExit : ShellStage::Options;
	shell_started = GetTickCount();
	if (!SetTimer(MainWindow, 63002, 20, Inspect_Shell_Menu)) return false;
	return GameTest::Click_Control(extras ? IDC_MOVIES_AND_CREDITS : exit ? IDC_EXIT_GAME : IDC_OPTIONS);
}

void GameTest::Begin_Menu_Check()
{
	menu_stage = MenuStage::Initial;
	menu_page = 0;
	menu_speed = Options.GameSpeed;
	menu_changed = GetTickCount();
	SetTimer(MainWindow, 63001, 20, Inspect_Escape_Menu);
	SpecialDialog = SDLG_OPTIONS;
}

void Read_Skirmish_Sliders(HWND dialog);
int __fastcall AI_Combo_ID(int slot);
int __fastcall Player_Side_Combo_ID(int slot);

// Check all eight slots, including the ones hidden by the current map.
bool Check_Player_Columns(HWND dialog, int kind)
{
	auto bounds = [dialog](int id, RECT &r) {
		return Get_Display_Rect(GetDlgItem(dialog, id), &r) && !IsRectEmpty(&r);
	};
	RECT frame{}, first{};
	if (!Get_Display_Rect(dialog, &frame)) return false;
	if (kind == IDD_MPLAYER_GAME_LIST) {
		RECT list{};
		return bounds(IDC_YOURNAME, first) && bounds(IDC_GAMELIST, list) &&
			first.left > frame.left && first.right < frame.right && first.top > frame.top && first.bottom < list.top;
	}
	const bool skirmish = kind == IDD_SKIRMISH_GAME;
	if (!bounds(skirmish ? IDC_SKIRMISH_AI1 : IDC_PLAYER1, first)) return false;
	for (int i = 0; i < MAX_PLAYERS; ++i) {
		const int id = skirmish ? (i ? AI_Combo_ID(i - 1) : IDC_PLAYER_NAME) : IDC_PLAYER1 + i;
		RECT name{}, flag{}, side{}, ready{};
		if (!bounds(id, name) || !bounds(IDC_FLAG1 + i, flag) || !bounds(Player_Side_Combo_ID(i), side)) return false;
		// The edit uses an inclusive right edge. The combos use a width.
		if (skirmish && !i) ++name.right;
		if (name.left != first.left || name.right != first.right || name.right + 2 > flag.left ||
			flag.right > side.left - 2 || name.left <= frame.left + 2 || side.right >= frame.right ||
			(!skirmish && (!bounds(IDC_READY1 + i, ready) || ready.left < frame.left || ready.right > name.left - 2))) {
			DebugString("TEST misplaced player slot dialog=%d row=%d name=%ld..%ld expected=%ld..%ld ready=%ld..%ld flag=%ld..%ld side=%ld\n",
				kind, i, name.left, name.right, first.left, first.right, ready.left, ready.right, flag.left, flag.right, side.left);
			return false;
		}
	}
	DebugString("TEST player column dialog=%d left=%ld right=%ld rows=%d\n", kind, first.left, first.right, MAX_PLAYERS);
	return true;
}

namespace {
bool Check_Skirmish_Lists(HWND dialog)
{
	HWND ai = GetDlgItem(dialog, IDC_SKIRMISH_AI1);
	RECT original{}, frame{}, combo{}, list{};
	if (!ai || !GetWindowRect(MainWindow, &original) || !Get_Display_Rect(dialog, &frame) ||
			!Get_Display_Rect(ai, &combo)) return false;
	const int selected = SendMessage(ai, CB_GETCURSEL, 0, 0);
	const int line = SendMessage(ai, CB_GETITEMHEIGHT, 0, 0);
	if (selected < 1 || line <= 0 || SendMessage(ai, CB_GETCOUNT, 0, 0) != 4) return false;

	// At the lower position the native dropdown's screen Y exceeds the
	// bottom of the logical dialog. All four rows must still be clickable.
	const UINT flags = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE;
	bool valid = true;
	for (int pass = 0; pass < 2; ++pass) {
		if (WindowedMode) valid &= SetWindowPos(MainWindow, nullptr, 16,
			pass ? frame.bottom - combo.top : 0, 0, 0, flags) != FALSE;
		Click_Game_Point(combo.right - 8, (combo.top + combo.bottom) / 2);
		const HWND popup = GetCapture();
		const int row = pass ? selected : (selected == 1 ? 2 : 1);
		if (!popup || GetParent(popup) != dialog || !Get_Display_Rect(popup, &list) ||
				list.left != combo.left || list.top != combo.bottom + 1 ||
				list.bottom - list.top != 4 * line || list.bottom > frame.bottom) {
			DebugString("TEST AI dropdown failed pass=%d combo=%ld,%ld list=%ld,%ld,%ld line=%d\n",
				pass, combo.left, combo.bottom, list.left, list.top, list.bottom, line);
			SendMessage(ai, CB_SHOWDROPDOWN, FALSE, 0);
			valid = false;
			break;
		}
		if (pass) GameTest::Capture(L"ai-dropdown.png");
		Click_Game_Point(list.left + 8, list.top + line * row + line / 2);
		valid &= !IsWindow(popup) && SendMessage(ai, CB_GETCURSEL, 0, 0) == row;
	}
	if (WindowedMode) valid &= SetWindowPos(MainWindow, nullptr, original.left, original.top, 0, 0, flags) != FALSE;

	// The country list owns a separate scrollbar in the same dialog.
	// Programmatic dismissal must leave no floating window above the page.
	const HWND side = GetDlgItem(dialog, Player_Side_Combo_ID(0));
	if (!side || !Get_Display_Rect(side, &combo) || SendMessage(side, CB_GETCOUNT, 0, 0) <= 7) return false;
	Click_Game_Point(combo.right - 8, (combo.top + combo.bottom) / 2);
	const auto popup = GetCapture();
	HWND scrollbar = nullptr;
	if (popup && GetParent(popup) == dialog && Get_Display_Rect(popup, &list)) {
		for (HWND item = GetWindow(dialog, GW_CHILD); item; item = GetWindow(item, GW_HWNDNEXT)) {
			RECT bounds{};
			if (Get_Display_Rect(item, &bounds) && bounds.left == list.right &&
					bounds.top == list.top && bounds.bottom == list.bottom && bounds.right == combo.right) {
				scrollbar = item;
				break;
			}
		}
	}
	if (scrollbar && list.bottom - list.top == 7 * line) {
		const int x = (list.right + combo.right) / 2;
		Click_Game_Point(x, list.bottom - 10);
		valid &= GetCapture() == popup && SendMessage(popup, CB_GETTOPINDEX, 0, 0) == 1;
		GameTest::Capture(L"country-dropdown.png");
		Click_Game_Point(x, list.top + 10);
		valid &= GetCapture() == popup && SendMessage(popup, CB_GETTOPINDEX, 0, 0) == 0;
	} else {
		DebugString("TEST country dropdown failed list=%ld,%ld,%ld,%ld combo=%ld,%ld scrollbar=%p\n",
			list.left, list.top, list.right, list.bottom, combo.left, combo.right, scrollbar);
		valid = false;
	}
	SendMessage(side, CB_SHOWDROPDOWN, FALSE, 0);
	valid &= !IsWindow(popup) && !IsWindow(scrollbar) && !GetCapture();
	if (valid) DebugString("TEST skirmish dropdowns correct\n");
	return valid;
}

bool Slider_Mouse(HWND slider, UINT message, int logical_x)
{
	RECT rect{};
	GetClientRect(slider, &rect);
	MapWindowPoints(slider, MainWindow, reinterpret_cast<POINT *>(&rect), 2);
	int x = rect.left + logical_x;
	int y = (rect.top + rect.bottom) / 2;
	Display::GetViewport(MainWindow).ToClient(x, y);
	if (!PostMessage(MainWindow, message, message == WM_LBUTTONUP ? 0 : MK_LBUTTON, MAKELPARAM(x, y))) return false;
	Windows_Message_Handler();
	return message == WM_LBUTTONUP ? GetCapture() != slider : GetCapture() == slider;
}

bool Slider_Pixels(HWND slider, RECT grip, RECT channel)
{
	RECT area{};
	GetClientRect(slider, &area);
	if (grip.left < 0 || grip.right > channel.right || channel.right + 40 > area.right) return false;
	MapWindowPoints(slider, MainWindow, reinterpret_cast<POINT *>(&area), 2);
	if (!VisibleSurface || area.left < 0 || area.top < 0 || area.right > VisibleSurface->Get_Width() ||
			area.bottom > VisibleSurface->Get_Height()) return false;
	RedrawWindow(slider, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
	const auto data = static_cast<const Pixel32 *>(VisibleSurface->Lock(Point2D(area.left, area.top)));
	if (!data) return false;
	// The original grip is bright red. YR uses polished metal.
	auto is_grip = [](Pixel32 pixel) {
		return Edition::IsRA2() ? (pixel & 0xffffff) >= 0xc00000 && !(pixel & 0xffff)
		                        : (pixel & 0x808080) == 0x808080;
	};
	int thumb = 0, digits = 0, overlap = 0;
	for (int y = 4; y < area.bottom - area.top - 4; ++y) {
		const auto row = data + y * (VisibleSurface->Stride() / sizeof(Pixel32));
		for (int x = grip.left; x < grip.right; ++x) {
			if (is_grip(row[x])) ++thumb;
		}
		for (int x = channel.right + 4; x < area.right - area.left - 4; ++x) {
			if (is_grip(row[x])) ++overlap;
			if ((row[x] & 0xffffff) == 0xffff00) ++digits;
		}
	}
	VisibleSurface->Unlock();
	return thumb > 12 && digits > 4 && !overlap;
}
}

bool GameTest::Check_Sliders(HWND dialog)
{
	struct Slider {
		int id, minimum, maximum, step;
		int *option, *saved;
		int old_option, old_saved, original;
	};
	Slider entries[] = {
		{IDC_GAME_SPEED_SLIDER, 0, OptionsClass::MAX_SPEED_SETTING - 1, 1,
			&Session.Options.GameSpeed, &Session.Skirmish.GameSpeed},
		{IDC_SKIRMISH_CREDITS, Rule->MinMoney, Rule->MPMaxMoney, Rule->MoneyIncrement,
			&Session.Options.Credits, &Session.Skirmish.Credits},
		{IDC_SKIRMISH_UNITCOUNT, Rule->MinUnitCount, Rule->MaxUnitCount, 1,
			&Session.Options.UnitCount, &Session.Skirmish.UnitCount}
	};
	const int old_speed = Options.GameSpeed;
	for (auto &item : entries) {
		item.old_option = *item.option;
		item.old_saved = *item.saved;
		item.original = SendDlgItemMessage(dialog, item.id, TBM_GETPOS, 0, 0);
	}
	bool valid = Check_Player_Columns(dialog, IDD_SKIRMISH_GAME);
	valid &= Check_Skirmish_Lists(dialog);
	for (const auto &item : entries) {
		const auto slider = GetDlgItem(dialog, item.id);
		RECT grip{}, track{};
		SendMessage(slider, TBM_GETTHUMBRECT, 0, LPARAM(&grip));
		SendMessage(slider, TBM_GETCHANNELRECT, 0, LPARAM(&track));
		const int range = item.maximum - item.minimum;
		const int travel = track.right - (grip.right - grip.left) - 4;
		if (!slider || range <= 0 || item.step <= 0 || travel <= 0 ||
				SendMessage(slider, TBM_GETRANGEMIN, 0, 0) != item.minimum ||
				SendMessage(slider, TBM_GETRANGEMAX, 0, 0) != item.maximum) {
			valid = false;
			continue;
		}
		// Keep the mouse captured while crossing both edges of the track.
		// All messages pass through the real viewport and hit-test path.
		valid &= Slider_Mouse(slider, WM_LBUTTONDOWN, (grip.left + grip.right) / 2);
		const int mid = item.minimum + range / (2 * item.step) * item.step;
		const int positions[] = {item.minimum, mid, item.maximum};
		for (int expected : positions) {
			int x = 2 + (grip.right - grip.left) / 2 + MulDiv(expected - item.minimum, travel, range);
			if (expected == item.minimum) x = -8;
			if (expected == item.maximum) x = track.right + 20;
			valid &= Slider_Mouse(slider, WM_MOUSEMOVE, x);
			const int actual = SendMessage(slider, TBM_GETPOS, 0, 0);
			SendMessage(slider, TBM_GETTHUMBRECT, 0, LPARAM(&grip));
			const bool drawn = Slider_Pixels(slider, grip, track);
			Read_Skirmish_Sliders(dialog);
			const bool speed = item.id == IDC_GAME_SPEED_SLIDER;
			const int target = speed ? item.maximum - expected : expected;
			DebugString("TEST slider id=%d expected=%d value=%d applied=%d pixels=%d\n",
				item.id, expected, actual, *item.option, int(drawn));
			valid &= drawn && actual == expected && *item.option == target && *item.saved == target &&
				(!speed || Options.GameSpeed == target);
		}
		valid &= Slider_Mouse(slider, WM_LBUTTONUP, track.right + 20);
		valid &= SendMessage(slider, TBM_GETPOS, 0, 0) == item.maximum;
	}
	for (auto &item : entries) {
		*item.option = item.old_option;
		*item.saved = item.old_saved;
		SendDlgItemMessage(dialog, item.id, TBM_SETPOS, TRUE, item.original);
		valid &= SendDlgItemMessage(dialog, item.id, TBM_GETPOS, 0, 0) == item.original;
	}
	Options.GameSpeed = old_speed;
	RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
	return valid;
}
