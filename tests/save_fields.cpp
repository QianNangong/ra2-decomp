// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#define INCLUDE_COM
#include "always.h"
#include "ftimer.h"
#include "geometry.h"
#include "globals.h"
#include "savefields.h"
#include "savever.h"
#include "session.h"
#include "side.h"
#include "swizzle.h"
#include "waypoint.h"
#include "base.h"
#include "_rules.h"
#include "rules.h"
#include "scenario.h"
#include "_map.h"
#include "cell.h"
#include "mouse.h"
#include "savesubzones.h"
#include "house.h"
#include "partsys.h"
#include "light.h"
#include "tactical.h"
#include "houstype.h"
#include "saveload.h"
#include "audlist.h"
#include "astar.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "bullet.h"
#include "bullettype.h"
#include "superlookup.h"
#include "drive.h"
#include "planning.h"
#include "saveplans.h"
#include "script.h"
#include "teamtype.h"
#include "trigger.h"
#include "trigtype.h"
#include "tevent.h"
#include "taction.h"
#include "capmgr.h"
#include "revent.h"
#include "kamikaze.h"
#include "bomblist.h"
#include "saverefs.h"
#include "game_edition.h"
#include "savepath.h"
#include "saveaux.h"
#include "mapgen.h"
#include "coopcamp.h"
#include "coopmaps.hh"
#include "sun.h"
#include "ra2enums.h"

#include <cstdio>
#include <cstring>

extern ListHead Audio_Static_Sound_List;
void __fastcall Reset_Radar_Event_Cells();
void __fastcall Remember_Radar_Event_Cell(const Cell &cell);
Cell __fastcall Recall_Radar_Event_Cell();
Cell __fastcall Recall_Previous_Radar_Event_Cell();
void __fastcall Planning_Reset_State();
PlanningTokenClass * __fastcall Planning_New_Token(TechnoClass *owner);
bool __fastcall Do_Reinforcements(TeamTypeClass const *, WAYPOINT);
bool __fastcall Do_Chrono_Reinforcements(TeamTypeClass const *, WAYPOINT);
void __fastcall Clean_Up_RMCache();

#define CHECK(test) do { if (!(test)) { \
	std::fprintf(stderr, "Failed line %d %s\n", __LINE__, #test); return 1; \
} } while (false)

// A local rebuild retired ID 2. IDs 1 and 4 are connected across a block
// boundary, and 1 must keep 4 ahead of 3 when both routes have equal cost.
static int CheckSubzones()
{
	constexpr int start = 8 * 17 + 8;
	constexpr short ids[] = {1, 3, 4};
	Map.ZoneCount = 5;
	for (int i = 0; i < Map.CellZoneCount; ++i) Map.CellZones[i].ZoneID = 0;
	for (int i = 0; i < 3; ++i) {
		Map.CellZones[start + i].Passability = PASSABLE_LAND;
		Map.CellZones[start + i].ZoneID = ids[i];
		Map.CellSubzones[start + i].ZoneID = ids[i];
	}
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		auto &nodes = Map.SubzoneTracking[level];
		CHECK(nodes.Resize(5));
		nodes.Set_Active(5);
		Map.SubzoneTrackingEntryCount[level] = 5;
		for (int i = 0; i < 3; ++i) {
			Map.CellSubzones[start + i].SubzoneID[level] = ids[i];
			if (level != SUBZONE_COARSE) nodes[ids[i]].ParentSubzoneID = ids[i];
		}
		CHECK(nodes[1].Connections.Add(SubzoneConnectionStruct(4)));
		CHECK(nodes[1].Connections.Add(SubzoneConnectionStruct(3)));
		CHECK(nodes[3].Connections.Add(SubzoneConnectionStruct(1)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(1)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(4)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(4)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(0)));
		CHECK(nodes[0].Connections.Add(SubzoneConnectionStruct(4)));
		nodes[1].Connections[0].IsCrossBlock = nodes[4].Connections[0].IsCrossBlock = true;
	}

	save::Archive output;
	CHECK(save::Subzones<false>(output, Map) && output.BeginRestore());
	std::vector<unsigned char> data(output.Remaining());
	CHECK(output.Read(data.data(), static_cast<ULONG>(data.size()), nullptr) == S_OK);
	auto restore = [](const std::vector<unsigned char> &bytes) {
		save::Archive input;
		return input.Write(bytes.data(), static_cast<ULONG>(bytes.size()), nullptr) == S_OK &&
			input.BeginRestore() && save::Subzones<true>(input, Map) && input.Finished();
	};
	Map.CellZones[start].ZoneID = Map.ZoneCount;
	CHECK(!restore(data));
	Map.CellZones[start].ZoneID = ids[0];
	Map.SubzoneTrackingEntryCount[SUBZONE_COARSE] = 1;
	CHECK(!restore(data));
	Map.SubzoneTrackingEntryCount[SUBZONE_COARSE] = 5;
	// Each of the three coarse nodes starts at a different cell. Each
	// record has two short labels, cached height and cached passability.
	constexpr int coarse = 2 * sizeof(short) + 2;
	constexpr int first = 3 * coarse + sizeof(int) + sizeof(short);
	constexpr int target = first + sizeof(int);
	CHECK(data.size() > target + 4);
	for (auto offset : {0, first, target, target + 2}) {
		auto damaged = data;
		damaged[offset] = offset == target + 2 ? 4 : 6;
		CHECK(!restore(damaged));
	}
	auto damaged = data;
	damaged[coarse - 1] = PASSABLE_COUNT; // invalid cached terrain
	CHECK(!restore(damaged));
	damaged = data;
	damaged[3] = 0x7f; // cached flood-fill label outside even the largest past partition
	CHECK(!restore(damaged));
	damaged = data;
	// Skip the coarse adjacency lists: 4 count fields and 7 packed
	// entries (the self edge pair is stored once).
	constexpr int middle = 3 * coarse + 4 * sizeof(int) + 7 * sizeof(short);
	CHECK(data.size() > middle + 4);
	damaged[middle + sizeof(short) + 1] = 4; // another node's parent
	CHECK(!restore(damaged));
	damaged = data;
	damaged[target] = 2; // retired destination
	CHECK(!restore(damaged));
	damaged = data;
	damaged[target + 1] = 0; // disagree with the reverse edge
	CHECK(!restore(damaged));
	damaged = data;
	damaged.pop_back();
	CHECK(!restore(damaged));
	CHECK(restore(data));
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		auto &nodes = Map.SubzoneTracking[level];
		CHECK(nodes.Count() == 5 && nodes[2].Connections.Count() == 0);
		CHECK(nodes[1].Connections.Count() == 2 && nodes[1].Connections[0].SubzoneID == 4);
		CHECK(nodes[1].Connections[0].IsCrossBlock && nodes[1].Connections[1].SubzoneID == 3);
		CHECK(Map.CellSubzones[start + 1].SubzoneID[level] == 3);
		CHECK(nodes[4].ParentSubzoneID == (level == SUBZONE_COARSE ? 0 : 4));
		CHECK(nodes[4].Connections.Count() == 4 && nodes[4].Connections[1].SubzoneID == 4 &&
			nodes[4].Connections[2].SubzoneID == 4 && nodes[4].Connections[3].SubzoneID == 0);
	}

	// Reopening a three-lane bridge can append the same neighbor three
	// times, even alongside an existing diagonal with a different cost.
	auto &nodes = Map.SubzoneTracking[SUBZONE_COARSE];
	for (int lane = 0; lane < 3; ++lane) {
		CHECK(nodes[1].Connections.Add(SubzoneConnectionStruct(4)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(1)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(4)));
		CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(4)));
	}
	save::Archive bridge;
	CHECK(save::Subzones<false>(bridge, Map) && bridge.BeginRestore());
	std::vector<unsigned char> lanes(bridge.Remaining());
	CHECK(bridge.Read(lanes.data(), static_cast<ULONG>(lanes.size()), nullptr) == S_OK);
	damaged = lanes;
	damaged[target + 5] = 0x80; // one lane now has the wrong reverse cost
	CHECK(!restore(damaged));
	damaged = lanes;
	damaged[target + 4] = 3; // all endpoints exist, multiplicities disagree
	CHECK(!restore(damaged));
	CHECK(restore(lanes));
	CHECK(nodes[1].Connections.Count() == 5 && nodes[4].Connections.Count() == 13);
	CHECK(nodes[1].Connections[0].IsCrossBlock && nodes[1].Connections[1].SubzoneID == 3);
	for (int lane = 0; lane < 3; ++lane) {
		auto &edge = nodes[1].Connections[2 + lane];
		CHECK(edge.SubzoneID == 4 && !edge.IsCrossBlock);
		auto &reverse = nodes[4].Connections[4 + 3 * lane];
		CHECK(reverse.SubzoneID == 1 && !reverse.IsCrossBlock);
		CHECK(nodes[4].Connections[5 + 3 * lane].SubzoneID == 4);
		CHECK(nodes[4].Connections[6 + 3 * lane].SubzoneID == 4);
	}
	CHECK(nodes[4].Connections.Add(SubzoneConnectionStruct(4)));
	save::Archive unpaired;
	CHECK(!save::Subzones<false>(unpaired, Map));
	CHECK(restore(data));
	return 0;
}

// Isolated cells on a height pattern with no adjacent passable pairs.
// One more active cell than signed short IDs forces even a fresh partition
// to use regular pathfinding. Removing it must re-enable the full graph.
static int CheckSubzoneLimit()
{
	constexpr int width = 192, stride = width * 2 + 1;
	Map.LocalRect = Map.PlayRect = Rect(0, 0, width, width);
	Map.ZoneCount = SHRT_MAX + 2;
	Map.CellZoneCount = stride * stride;
	Map.CellZones = new CellZoneStruct[Map.CellZoneCount]();
	Map.CellSubzones = new CellSubzoneStruct[Map.CellZoneCount]();
	for (int i = 0; i < Map.CellZoneCount; ++i) Map.CellZones[i].ZoneID = 0;
	for (auto &nodes : Map.SubzoneTracking) nodes.Set_Growth_Step(4096);
	auto index = [stride](int i) { return 100 + i % 184 + (100 + i / 184) * stride; };
	for (int i = 0; i <= SHRT_MAX; ++i) {
		auto &zone = Map.CellZones[index(i)];
		zone.Passability = PASSABLE_LAND;
		zone.Height = (i % 2) * 3 + (i / 184 % 2) * 6;
		zone.ZoneID = i + 1;
	}
	Map.Reset_All_Subzones();
	save::Archive output;
	CHECK(save::Subzones<false>(output, Map) && output.BeginRestore());
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		CHECK(Map.SubzoneTrackingEntryCount[level] == 1);
		CHECK(Map.CellSubzones[index(SHRT_MAX)].SubzoneID[level] == 0);
		Map.SubzoneTracking[level].Clear();
	}
	CHECK(save::Subzones<true>(output, Map) && output.Finished());
	Map.Update_Cell_Subzones(Cell(100, 100));
	CHECK(Map.SubzoneTracking[SUBZONE_FINE].Count() == 1);
	Map.CellZones[index(SHRT_MAX)].Passability = PASSABLE_OUTSIDE;
	Map.CellZones[index(SHRT_MAX)].ZoneID = 0;
	save::Archive invalid;
	CHECK(!save::Subzones<false>(invalid, Map));
	Map.Update_Cell_Subzones(Cell(100, 100));
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		CHECK(Map.SubzoneTrackingEntryCount[level] == SHRT_MAX + 1);
		CHECK(Map.CellSubzones[index(SHRT_MAX-1)].SubzoneID[level] == SHRT_MAX);
	}
	save::Archive full;
	CHECK(save::Subzones<false>(full, Map) && full.BeginRestore());
	CHECK(save::Subzones<true>(full, Map) && full.Finished());
	for (auto &nodes : Map.SubzoneTracking) {
		nodes.Clear();
		nodes.Set_Growth_Step(10);
	}
	delete[] Map.CellSubzones;
	delete[] Map.CellZones;
	Map.CellSubzones = nullptr;
	Map.CellZones = nullptr;
	return 0;
}

// Rebuilding a whole 2x2 fine block must unlink the previous ID from the
// neighboring block, while preserving the untouched block's ID and order.
static int CheckSubzoneRebuild()
{
	Map.LocalRect = Map.PlayRect;
	CellClass cells[8];
	for (int i = 0; i < 8; ++i) {
		auto &cell = cells[i];
		cell.CellID = Cell(8 + i % 4, 8 + i / 4);
		cell.ITType = ISOTILE_NONE;
		cell.Height = 0;
		cell.Overlay = OVERLAY_NONE;
		Map.Array[cell.CellID.X + cell.CellID.Y * MAP_CELL_W] = &cell;
		cell.Recalc_Attributes();
	}
	Map.Zone_Reset();
	Map.Reset_All_Subzones();
	auto fine = [](int x) { return Map.CellSubzones[Map.Get_Cell_Zone_Index(Cell(x, 8))].SubzoneID[SUBZONE_FINE]; };
	auto &nodes = Map.SubzoneTracking[SUBZONE_FINE];
	const int old = fine(8), neighbor = fine(10);
	CHECK(old > 0 && neighbor > 0 && old != neighbor);
	CHECK(nodes[neighbor].Connections.Count() == 1 && nodes[neighbor].Connections[0].SubzoneID == old);
	save::Archive before;
	CHECK(save::Subzones<false>(before, Map));
	// A WCRATE can occupy the first or a later cell in an existing
	// water subzone. Zone_Reset refreshes the global labels without
	// necessarily rebuilding this block. Keep both grids independent.
	const int origin = Map.Get_Cell_Zone_Index(Cell(8, 8));
	const int initial_count = Map.ZoneCount;
	for (int i = 0; i < 2; ++i) {
		auto &zone = Map.CellZones[origin + i];
		zone.Passability = i ? PASSABLE_WATER : PASSABLE_NO;
		zone.ZoneID = i + 1;
		Map.CellSubzones[origin + i].ZoneID = 7;
	}
	Map.ZoneCount = MAX(initial_count, 3);
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		auto &node = Map.SubzoneTracking[level][Map.CellSubzones[origin].SubzoneID[level]];
		node.Passability = PASSABLE_WATER;
	}
	save::Archive crate;
	CHECK(save::Subzones<false>(crate, Map) && crate.BeginRestore());
	Map.CellSubzones[origin].ZoneID = 0;
	nodes[old].Passability = PASSABLE_NO;
	CHECK(save::Subzones<true>(crate, Map) && crate.Finished());
	CHECK(Map.CellZones[origin].Passability == PASSABLE_NO && Map.CellZones[origin + 1].ZoneID == 2);
	CHECK(Map.CellSubzones[origin].ZoneID == 7 && Map.CellSubzones[origin + 1].ZoneID == 7);
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		const int id = Map.CellSubzones[origin].SubzoneID[level];
		CHECK(id == Map.CellSubzones[origin + 1].SubzoneID[level]);
		CHECK(Map.SubzoneTracking[level][id].Passability == PASSABLE_WATER);
	}
	for (auto &cell : cells) cell.Recalc_Attributes();
	Map.Zone_Reset();
	CHECK(Map.ZoneCount == initial_count);
	CHECK(before.BeginRestore() && save::Subzones<true>(before, Map) && before.Finished());
	Map.Recalc_Cells_In_Rect(Rect(8, 8, 2, 2));
	const int current = fine(8);
	CHECK(current != old && fine(10) == neighbor);
	save::Archive after;
	CHECK(save::Subzones<false>(after, Map));
	CHECK(!nodes[old].Connections.Count());
	CHECK(nodes[neighbor].Connections.Count() == 1 && nodes[neighbor].Connections[0].SubzoneID == current);
	CHECK(nodes[current].Connections.Count() == 1 && nodes[current].Connections[0].SubzoneID == neighbor);
	CHECK(after.BeginRestore() && save::Subzones<true>(after, Map) && after.Finished());
	CHECK(fine(8) == current && fine(10) == neighbor);
	// Retired IDs can also fill the index space on a small map. The
	// last signed ID is usable, then an incremental change compacts once.
	CHECK(nodes.Resize(SHRT_MAX));
	nodes.Set_Active(SHRT_MAX);
	Map.SubzoneTrackingEntryCount[SUBZONE_FINE] = SHRT_MAX;
	Map.Recalc_Cells_In_Rect(Rect(8, 8, 2, 2));
	CHECK(fine(8) == SHRT_MAX && nodes.Count() == SHRT_MAX + 1);
	Map.Recalc_Cells_In_Rect(Rect(8, 8, 2, 2));
	CHECK(fine(8) == old && fine(10) == neighbor && nodes.Count() == 3);
	CHECK(nodes[neighbor].Connections.Count() == 1 && nodes[neighbor].Connections[0].SubzoneID == old);
	for (auto &cell : cells) Map.Array[cell.CellID.X + cell.CellID.Y * MAP_CELL_W] = nullptr;
	return 0;
}

// The parent runs both writers before either reader in the same directory.
// The players, slot names and map names intentionally coincide.
static int CheckEditionFiles(bool writing)
{
	const int marker = Edition::IsRA2() ? 1006 : 1001;
	LoadOptionsClass slots;
	MapSeedClass seed;
	CoopCampaignClass coop{};
	coop.Init_Empty();
	strcpy_s(coop.Name, "Host");
	strcpy_s(coop.Map, "Guest");
	CoopCampaignList.Loaded = true;
	CoopCampaignList.EntryCount = 1;
	CoopCampaignList.Entries = new CoopCampEntry[1]{};
	char missions[][16] = {"COOP01", "COOP02", "COOP03"};
	const int stage = Edition::IsRA2() ? 1 : 2;
	auto &entry = CoopCampaignList.Entries[0];
	entry.MapCount = _countof(missions);
	entry.Maps = new char[_countof(missions) * COOP_STAGE_NAMES_SIZE]{};
	for (int i = 0; i < entry.MapCount; ++i)
		strcpy_s(entry.Maps + i * COOP_STAGE_NAMES_SIZE, _MAX_PATH, missions[i]);
	if (writing) {
		CHECK(!slots.Files_Present() && !seed.Files_Present() && !coop.Has_Saved_Campaign());
		seed.Seed = marker;
		wcscpy_s(seed.MapDescription, L"Random map");
		CHECK(seed.Save(RANDOM_MAP_FILE_NAME) && !seed.Files_Present());
		CHECK(seed.Save("SAVE0001.SED") && seed.Files_Present());
		CHECK(!seed.Save("..\\outside.SED"));
		void *maps[]{missions[0], missions[1], missions[2]};
		coop.Items = maps;
		coop.IsActive = true;
		coop.CampaignType = 0;
		coop.CurrentMap = stage;
		coop.ItemCount = _countof(maps);
		coop.Score[0] = marker;
		coop.Score[1] = marker + 1;
		coop.Kills[1] = 10;
		coop.Built[0] = 20;
		coop.Lost[1] = 3;
		coop.Time = 1800;
		CHECK(coop.Save_Campaign() && coop.Has_Saved_Campaign());
	} else {
		CHECK(slots.Files_Present() && seed.Files_Present());
		CHECK(seed.Load(RANDOM_MAP_FILE_NAME) && seed.Seed == marker);
		CHECK(seed.Load("SAVE0001.SED") && seed.Seed == marker);
		CHECK(seed.Delete_File("SAVE0001.SED") && !seed.Files_Present());
		char selection[_MAX_PATH];
		CHECK(coop.Has_Saved_Campaign(selection) && !std::strcmp(selection, missions[stage]));
		CHECK(coop.Load_Saved_Campaign() && coop.ItemCount == _countof(missions) && coop.Score[0] == marker);
		CHECK(coop.Score[1] == marker + 1 && coop.Kills[1] == 10 && coop.Built[0] == 20 &&
			coop.Lost[1] == 3 && coop.Time == 1800);
		coop.Score[0] = 0;
		coop.CurrentMap = 0;
		CHECK(coop.Load_Saved_Campaign() && coop.CurrentMap == stage && coop.Score[0] == marker);
		void *current = nullptr;
		CHECK(coop.Get_Map(&current, -1) && !std::strcmp(static_cast<const char *>(current), missions[stage]));
		// A completed campaign has no next map. Its last playable checkpoint survives.
		coop.CurrentMap = coop.ItemCount;
		CHECK(!coop.Get_Map(&current, -1) && !current && !coop.Next_Map());
		CHECK(coop.Save_Campaign() && coop.Load_Saved_Campaign() && coop.CurrentMap == stage);
		// Even an earlier missing stage invalidates the whole campaign, without changing live scores.
		strcpy_s(entry.Maps, _MAX_PATH, "COOP02");
		CHECK(!coop.Has_Saved_Campaign() && !coop.Load_Saved_Campaign() && !coop.Save_Campaign());
		CHECK(coop.CurrentMap == stage && coop.Score[0] == marker);
		strcpy_s(entry.Maps, _MAX_PATH, missions[0]);
		CCINIClass ini;
		RawFileClass file(save::Path("coopsave.ini").c_str());
		CHECK(file.Open(FileClass::READ) && ini.Load(file, false, false));
		file.Close();
		CHECK(ini.Get_Int("HostGuest", "GameEdition", 0) == save::EditionID());
		ini.Put_Int("HostGuest", "GameEdition", Edition::IsRA2() ? 2 : 1);
		CHECK(save::PublishAuxiliary("coopsave.ini", [&](FileClass &out) { return ini.Save(out, false) > 0; }));
		CHECK(!coop.Has_Saved_Campaign() && !coop.Load_Saved_Campaign());
		CHECK(coop.CurrentMap == stage && coop.Score[0] == marker);
		coop.Free_Maps();
		CHECK(coop.Clear_Saved_Campaign() && !coop.Has_Saved_Campaign());
		Clean_Up_RMCache();
	}
	return 0;
}

int main(int argc, char **argv)
{
	CHECK(argc == 3);
	Edition::Initialize(nullptr, argc, argv);
	save::Archive archive;
	SaveVersionInfo info;
	static RulesClass rules;
	Rule = &rules;
	static ScenarioClass scenario;
	Scen = &scenario;
	CHECK(!CheckEditionFiles(!std::strcmp(argv[1], "write")));
	Random2Class expected(410);
	expected.IsLocked = false;
	expected();
	GameOptionsType options{};
	BaseClass base;
	save::Plans plans;
	Map.PlayRect = Rect(0, 0, 8, 8);
	const int cells = Map_Cell_Count();
	const int oreCell = Map_Cell_Index(Cell(8, 9));

	if (!std::strcmp(argv[1], "write")) {
		Frame = 190;
		options.Credits = 23450;
		options.UnitCount = 11;
		options.ShortGame = true;
		options.BuildOffAlly = true;
		options.AISlots.Starts[0] = 4;
		CHECK(options.Save(&archive));
		base.House = nullptr;
		base.PercentBuilt = 35;
		base.Nodes.Add(BaseNodeClass(static_cast<StructType>(7), Cell(17, 22)));
		base.InnerCells.Add(Cell(20, 42));
		CHECK(SUCCEEDED(base.Save(&archive)));
		rules.DetailMinFrameRateNormal = 47;
		rules.EnablePowerSurplus = true;
		rules.PowerSurplusScaleToDrainAmount = 650;
		rules.AIAirTargetingFix = true;
		rules.EnemyInsignia = false;
		rules.DisguiseBlinkingVisibility = 11;
		rules.Save(&archive);
		CHECK(SUCCEEDED(archive.Status()));
		scenario.RandomNumber = expected;
		scenario.Scenario = 17;
		scenario.Save(&archive);
		CHECK(SUCCEEDED(archive.Status()));
		WaypointPathClass path;
		CHECK(path.Add_Waypoint(Coord(128, 384, 19)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, &path)));
		SideClass side("GDI");
		side.Houses.Add(3);
		side.Houses.Add(10);
		CHECK(SUCCEEDED(save::SaveObject(&archive, &side)));
		CellClass surface, bridge;
		surface.CellID = Cell(8, 9);
		bridge.CellID = Cell(8, 10);
		surface.BridgeDeckCell = &bridge;
		bridge.UnusedCell = &surface;
		surface.Passability = PASSABLE_CRUSH;
		surface.Overlay = OVERLAY_CRATE;
		CHECK(SUCCEEDED(save::SaveObject(&archive, &surface)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, &bridge)));
		auto *first = new HouseClass;
		auto *second = new HouseClass;
		first->Credits = 7281;
		first->BuildUnit = static_cast<UnitType>(0);
		first->BuildNavalUnit = static_cast<UnitType>(1);
		first->PowerSurplus = 85;
		first->DropshipLoadouts[2].Entries[4] = reinterpret_cast<TechnoTypeClass *>(0x0123008C);
		first->ScoutNodes.Add(first);
		first->ScoutNodes.Add(second);
		first->ScoutNodes[1].IsScouted = true;
		first->BQuantity.Increment(2);
		first->FlagLocation = &bridge;
		ParticleSystemClass gas;
		gas.OwnerHouse = second;
		CHECK(SUCCEEDED(save::SaveObject(&archive, &gas)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, first)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, second)));
		TiberiumClass ore("Riparius");
		ore.SpreadTimer = 37;
		ore.GrowthTimer = 49;
		ore.SpreadQueue = new PriorityQueueClass<CellNode>(cells);
		ore.SpreadNodes = new CellNode[cells];
		ore.SpreadState = new bool[cells]();
		ore.GrowthQueue = new PriorityQueueClass<CellNode>(cells);
		ore.GrowthNodes = new CellNode[cells];
		ore.GrowthState = new bool[cells]();
		ore.GrowthState[oreCell] = true;
		ore.SpreadState[oreCell + 1] = true;
		for (int i = 0; i < 3; ++i) {
			auto &node = ore.SpreadNodes[ore.SpreadCount++];
			node.Element = Cell(8, 9 + i);
			node.Score = i == 1 ? 2.5f : 4.75f;
			CHECK(ore.SpreadQueue->Insert(node));
		}
		CHECK(ore.SpreadQueue->Extract_Min() == &ore.SpreadNodes[1]);
		ore.GrowthNodes[0] = ore.SpreadNodes[0];
		ore.GrowthCount = 1;
		CHECK(ore.GrowthQueue->Insert(ore.GrowthNodes[0]));
		CHECK(SUCCEEDED(save::SaveObject(&archive, &ore)));

		auto *a = new UnitClass;
		auto *b = new UnitClass;
		auto *node = new PlanningNodeClass(200);
		PlanningNodeClass::PlanNodeArray.Add(node);
		PlanningNodeClass::PlanningModeActive = true;
		for (auto *unit : {a, b}) {
			unit->House = first;
			unit->Locomotion = static_cast<ILocomotion *>(new DriveLocomotionClass);
			CHECK(SUCCEEDED(unit->Locomotion->Link_To_Object(unit)));
			Planning_New_Token(unit);
			PlanningTokenClass::Technos.Add(unit);
			EventClass order;
			order.Type = EventClass::MEGAMISSION;
			order.Frame = 201;
			order.ID = 0;
			order.IsExecuted = false;
			auto &move = order.Data.MegaMission;
			move = {};
			move.Whom = {unit->Fetch_ID(), RTTI_UNIT};
			move.Mission = MISSION_MOVE;
			move.IsPlanningEvent = true;
			node->Add_Member(unit, &order);
		}
		// Rules and maps can award deliberate wraparound bonuses. Preserve
		// the actual double, not a clamped or already narrowed result.
		a->ArmorBias = -0x1p-30;
		a->SpeedBias = -268435440.0;
		a->FirepowerBias = -4294901760.0;
		a->AirstrikeTimer = 114;
		a->AirstrikeTintTimer = 17;
		a->DeployFireReadyFrame = 275;
		a->CurrentTargets.Add(b);
		a->CurrentTargetThreatValues.Add(309);
		a->AttackedTargets.Add(b);
		b->FollowingMe = a;
		CHECK(SUCCEEDED(save::SaveObject(&archive, a)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, b)));
		HouseTypeClass type("Americans");
		type.DisguiseBlinkingVisibility = 5;
		CHECK(SUCCEEDED(save::SaveObject(&archive, &type)));
		BulletTypeClass projectile("TestBullet");
		BulletClass shot;
		shot.Set_Bullet_Data(&projectile, b, a, 25, nullptr, 100, false);
		shot.Detach(a);
		CHECK(shot.Firer_House() == first);
		// The standalone archive deliberately has no art assets.
		shot.Class = nullptr;
		CHECK(SUCCEEDED(save::SaveObject(&archive, &shot)));
		shot.Class = &projectile;
		ScriptTypeClass routine("AirGuard");
		routine.MissionCount = 2;
		routine.MissionList[0] = TeamMissionClass(TMISSION_GUARD, 7);
		routine.MissionList[1] = TeamMissionClass(TMISSION_DO, MISSION_GUARD_AREA);
		CHECK(!routine.Requires_Enemy_Reachability());
		routine.MissionList[1] = TeamMissionClass(TMISSION_DO, MISSION_MOVE);
		CHECK(routine.Requires_Enemy_Reachability());
		ScriptClass running(&routine);
		CHECK(running.Next_Mission() && running.Get_Current_Mission().Mission == TMISSION_GUARD);
		CHECK(!running.Set_Line(-2) && !running.Set_Line(MAX_TEAM_MISSIONS));
		CHECK(SUCCEEDED(save::SaveObject(&archive, &routine)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, &running)));
		TriggerTypeClass timed("Alarm");
		timed.FirstEvent = new TEventClass;
		timed.FirstEvent->Event = TEVENT_TIME;
		timed.FirstEvent->Data.Value = 5;
		TriggerClass alarm(&timed);
		CHECK(!alarm.Should_Spring());
		CHECK(SUCCEEDED(save::SaveObject(&archive, &timed)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, timed.FirstEvent)));
		CHECK(SUCCEEDED(save::SaveObject(&archive, &alarm)));
		Reset_Radar_Event_Cells();
		Remember_Radar_Event_Cell(Cell(3, 4));
		Remember_Radar_Event_Cell(Cell(4, 5));
		Remember_Radar_Event_Cell(Cell(5, 6));
		CHECK(Recall_Previous_Radar_Event_Cell() == Cell(4, 5));
		CHECK(RadarEventClass::Save(&archive));
		ControlNode control{};
		control.Unit = b;
		control.OriginalOwner = first;
		control.LinkDrawTimer = 57;
		CHECK(SUCCEEDED(save::WriteCount(&archive, 1)) && SUCCEEDED(save::Write(&archive, control)));
		KamikazeTargetManager.UpdateTimer = 89;
		BombListInstance.UpdateDelay = 37;
		CHECK(SUCCEEDED(KamikazeTargetManager.Save(&archive)));
		CHECK(SUCCEEDED(BombListInstance.Save(&archive)));
		CHECK(plans.Save(&archive));
		CHECK(archive.Publish("schema.SAV", info));

		// Exercise the real save entry point without starting a window,
		// audio device, networking or reading any game installation files.
		ListInit(&Audio_Static_Sound_List);
		Map.MapClass::One_Time();
		CHECK(CheckSubzoneLimit() == 0);
		Map.PlayRect = Rect(0, 0, 8, 8);
		Map.CellZoneCount = 17 * 17;
		Map.CellZones = new CellZoneStruct[Map.CellZoneCount]();
		Map.CellSubzones = new CellSubzoneStruct[Map.CellZoneCount]();
		CHECK(CheckSubzones() == 0);
		CHECK(CheckSubzoneRebuild() == 0);
		Map.Array[8 + 9 * MAP_CELL_W] = &surface;
		Map.Array[8 + 10 * MAP_CELL_W] = &bridge;
		CHECK(Map.Is_Valid(Cell(8, 9)) && !Map.Is_Valid(Cell(-1, -1)) && !Map.Is_Valid(Cell(MAP_CELL_W, MAP_CELL_H)));
		a->IsInLimbo = b->IsInLimbo = false;
		a->IsOwnedByPlayer = b->IsOwnedByPlayer = true;
		a->ObjectClass::Set_Coord(Cell(8, 9).As_Coord());
		b->ObjectClass::Set_Coord(Cell(300, 300).As_Coord());
		Map.Compute_Start_Pos();
		CHECK(Scen->Views[0] == Cell(8, 9) && Scen->Views[3] == Cell(8, 9));
		a->IsInLimbo = b->IsInLimbo = true;
		a->IsOwnedByPlayer = b->IsOwnedByPlayer = false;
		Tactical tactical;
		first->Class = &type;
		PlayerPtr = first;
		Session.Type = GAME_SKIRMISH;
		CHECK(Save_Game("SAVE0001.SAV", L"遭遇战"));
		Session.Type = GAME_NORMAL;
		CHECK(Save_Game("AUTOSAVE.sav", L"自动保存"));
		Session.Type = GAME_IPX;
		extern HouseClass *ObserverHouse;
		ObserverHouse = second;
		CHECK(Save_Game("SAVEGAME.NET", L"联机对局"));
		CHECK(!Save_Game("missing-directory\\SAVE0001.SAV", L"test failure"));
		CHECK(PlayerPtr == first && ObserverHouse == second && a->Get_Planning_Token()->Node_At(0) == node);
		ObserverHouse = nullptr;
		Map.Array[8 + 9 * MAP_CELL_W] = nullptr;
		Map.Array[8 + 10 * MAP_CELL_W] = nullptr;
		PlayerPtr = nullptr;
		Planning_Reset_State();
		delete b;
		delete a;
		first->Class = nullptr;
		gas.OwnerHouse = nullptr;
		delete second;
		delete first;
	} else {
		save::Archive match;
		CHECK(match.Open("SAVE0001.SAV", info));
		CHECK(info.Get_Game_Type() == GAME_SKIRMISH && !std::wcscmp(info.Get_Scenario_Description(), L"遭遇战"));
		save::Archive campaign, network;
		CHECK(campaign.Open("AUTOSAVE.sav", info));
		CHECK(info.Get_Game_Type() == GAME_NORMAL && !std::wcscmp(info.Get_Scenario_Description(), L"自动保存"));
		CHECK(network.Open("SAVEGAME.NET", info));
		CHECK(info.Get_Game_Type() == GAME_IPX && !std::wcscmp(info.Get_Scenario_Description(), L"联机对局"));
		// The shell must not treat a LAN world as a single-player save even
		// after it has been given a normal .sav name.
		LoadOptionsClass slots;
		WIN32_FIND_DATAA file{};
		FileEntryClass entry;
		strcpy_s(file.cFileName, "renamed-network.sav");
		CHECK(CopyFileA(save::Path("SAVEGAME.NET").c_str(), save::Path(file.cFileName).c_str(), TRUE));
		CHECK(Get_Savefile_Info(file.cFileName, &info) && info.Get_Game_Type() == GAME_IPX);
		CHECK(!slots.Read_File(&entry, &file));
		CHECK(slots.Delete_File(file.cFileName));
		CHECK(archive.Open("schema.SAV", info));
		CHECK(options.Load(&archive));
		CHECK(options.Credits == 23450 && options.UnitCount == 11 && options.ShortGame);
		CHECK(options.AISlots.Starts[0] == 4 && options.BuildOffAlly);
		CHECK(SUCCEEDED(base.Load(&archive)));
		CHECK(base.House == nullptr && base.PercentBuilt == 35 && base.Nodes.Count() == 1);
		CHECK(base.Nodes[0].Type == 7 && base.Nodes[0].CellID == Cell(17, 22));
		CHECK(base.InnerCells.Count() == 1 && base.InnerCells[0] == Cell(20, 42));
		CHECK(base.OuterCells.Count() == 0);
		rules.Load(&archive);
		CHECK(SUCCEEDED(archive.Status()) && rules.DetailMinFrameRateNormal == 47);
		CHECK(rules.EnablePowerSurplus && rules.PowerSurplusScaleToDrainAmount == 650 && rules.AIAirTargetingFix);
		CHECK(!rules.EnemyInsignia && rules.DisguiseBlinkingVisibility == 11);
		scenario.Load(&archive);
		CHECK(SUCCEEDED(archive.Status()) && scenario.Scenario == 17);
		CHECK(scenario.RandomNumber() == expected());
		void *result = nullptr;
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(WaypointPathClass))));
		auto *path = dynamic_cast<WaypointPathClass *>(static_cast<IUnknown *>(result));
		CHECK(path && path->Waypoint_Count() == 1);
		CHECK(path->Get_Waypoint(0)->Location == Coord(128, 384, 19));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(SideClass))));
		auto *side = dynamic_cast<SideClass *>(static_cast<IUnknown *>(result));
		CHECK(side && *side == "GDI");
		CHECK(side->Houses.Count() == 2 && side->Houses[0] == 3 && side->Houses[1] == 10);
		CHECK(Map.Array.Resize(MAP_CELL_TOTAL));
		for (int i = 0; i < Map.Array.Length(); ++i) Map.Array[i] = nullptr;
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(CellClass))));
		auto *surface = dynamic_cast<CellClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(CellClass))));
		auto *bridge = dynamic_cast<CellClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(ParticleSystemClass))));
		auto *gas = dynamic_cast<ParticleSystemClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(HouseClass))));
		auto *first = dynamic_cast<HouseClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(HouseClass))));
		auto *second = dynamic_cast<HouseClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(TiberiumClass))));
		auto *ore = dynamic_cast<TiberiumClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(UnitClass))));
		auto *a = dynamic_cast<UnitClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(UnitClass))));
		auto *b = dynamic_cast<UnitClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(HouseTypeClass))));
		auto *country = dynamic_cast<HouseTypeClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(BulletClass))));
		auto *shot = dynamic_cast<BulletClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(ScriptTypeClass))));
		auto *routine = dynamic_cast<ScriptTypeClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(ScriptClass))));
		auto *running = dynamic_cast<ScriptClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(TriggerTypeClass))));
		auto *timed = dynamic_cast<TriggerTypeClass *>(static_cast<IUnknown *>(result));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(TEventClass))));
		CHECK(SUCCEEDED(save::LoadObject(&archive, IID_IUnknown, &result, &typeid(TriggerClass))));
		auto *alarm = dynamic_cast<TriggerClass *>(static_cast<IUnknown *>(result));
		Reset_Radar_Event_Cells();
		CHECK(RadarEventClass::Load(&archive));
		CHECK(Recall_Previous_Radar_Event_Cell() == Cell(3, 4));
		CHECK(Recall_Radar_Event_Cell() == Cell(5, 6));
		DynamicVectorClass<ControlNode *> controls;
		CHECK(SUCCEEDED(save::ReadRecords(&archive, controls)) && controls.Count() == 1);
		CHECK(!controls[0]->Unit && !controls[0]->OriginalOwner);
		CHECK(SUCCEEDED(KamikazeTargetManager.Load(&archive)));
		CHECK(SUCCEEDED(BombListInstance.Load(&archive)));
		CHECK(plans.Load(&archive));
		CHECK(archive.Finished() && SUCCEEDED(Swizzler.Reset()));
		CHECK(country && country->DisguiseBlinkingVisibility == 5);
		CHECK(shot && shot->Firer_House() == first);
		Frame = 193;
		CHECK(controls[0]->Unit == b && controls[0]->OriginalOwner == first && controls[0]->LinkDrawTimer() == 54);
		CHECK(KamikazeTargetManager.UpdateTimer() == 86 && BombListInstance.UpdateDelay == 37);
		delete controls[0];
		controls.Clear();
		CHECK(ore && ore->SpreadTimer() == 34 && ore->GrowthTimer() == 46);
		CHECK(ore->SpreadCount == 3 && ore->SpreadQueue->Count() == 2);
		CHECK(ore->SpreadState[oreCell + 1] && !ore->SpreadState[oreCell]);
		CHECK(ore->GrowthState[oreCell] && !ore->GrowthState[oreCell + 1]);
		CHECK(ore->GrowthQueue->Extract_Min() == &ore->GrowthNodes[0]);
		CHECK(ore->GrowthNodes[0].Element == Cell(8, 9) && ore->GrowthNodes[0].Score == 4.75f);
		CHECK(ore->SpreadQueue->Extract_Min() == &ore->SpreadNodes[2]);
		CHECK(ore->SpreadQueue->Extract_Min() == &ore->SpreadNodes[0]);
		CHECK(a && b && a->House == first && b->FollowingMe == a);
		CHECK(!first->DropshipLoadouts[2].Entries[4] && !first->DropshipLoadouts[2].EntryCount);
		CHECK(a->DeployFireReadyFrame == 275 && b->DeployFireReadyFrame == 0);
		CHECK(a->ArmorBias == -0x1p-30 && a->SpeedBias == -268435440.0 && a->FirepowerBias == -4294901760.0);
		UnitClass *resolved = nullptr;
		HouseClass *wrong = nullptr;
		CHECK(SUCCEEDED(Swizzler.RegisterObject(1, a)));
		CHECK(SUCCEEDED(Swizzler.RequestObject(1, &resolved)));
		CHECK(SUCCEEDED(Swizzler.RequestObject(1, &wrong)));
		CHECK(FAILED(Swizzler.Reset()) && !resolved && !wrong);
		CHECK(a->AirstrikeTimer() == 111 && a->AirstrikeTintTimer() == 14);
		CHECK(a->CurrentTargets.Count() == 1 && a->CurrentTargets[0] == b);
		CHECK(a->CurrentTargetThreatValues.Count() == 1 && a->CurrentTargetThreatValues[0] == 309);
		CHECK(a->AttackedTargets.Count() == 1 && a->AttackedTargets[0] == b);
		CHECK(plans.Restore() && PlanningNodeClass::PlanningModeActive);
		auto *node = a->Get_Planning_Token()->Node_At(0);
		CHECK(node && node == b->Get_Planning_Token()->Node_At(0) && node->Get_Count() == 2);
		CHECK(node->Get_Event_For(a).Data.MegaMission.Whom.ID == a->Fetch_ID());
		CHECK(node->Get_Event_For(b).Data.MegaMission.Mission == MISSION_MOVE);
		CHECK(surface->BridgeDeckCell == bridge && bridge->UnusedCell == surface);
		CHECK(surface->Passability == PASSABLE_CRUSH && surface->Overlay == OVERLAY_CRATE);
		CHECK(first->Credits == 7281 && first->ScoutNodes.Count() == 2);
		UnitTypeClass tank("TestTank"), ship("TestShip");
		ship.Naval = true;
		CHECK(first->Suggest_New_Object(RTTI_UNIT, false) == &tank && first->Suggest_New_Object(RTTI_UNIT, true) == &ship);
		first->Pending_Unit(true) = UNIT_NONE;
		CHECK(first->Suggest_New_Object(RTTI_UNIT, false) == &tank && !first->Suggest_New_Object(RTTI_UNIT, true));
		CHECK(first->PowerSurplus == 85);
		{
			SuperWeaponTypeClass warpType("TestWarp"), sphereType("TestSphere");
			warpType.Type = SUPER_CHRONO_WARP;
			sphereType.Type = SUPER_CHRONO_SPHERE;
			SuperClass warp(&warpType, first), sphere(&sphereType, first);
			first->SuperWeapon.Add(&warp);
			first->SuperWeapon.Add(&sphere);
			CHECK(Find_House_Super(first, SUPER_CHRONO_WARP) == &warp);
			CHECK(Find_House_Super(first, SUPER_CHRONO_SPHERE) == &sphere);
			CHECK(!Find_House_Super(first, SUPER_IRON_CURTAIN));
			sphere.IsPresent = true;
			sphere.SetRechargeTime(0);
			CHECK(!Super_Nearly_Ready(&sphere, 0.8) && sphere.Anim_Stage() == 0);
			sphere.SetReadiness(true);
			CHECK(Super_Nearly_Ready(&sphere, 0.8) && sphere.Anim_Stage() > 0);
			CHECK(!first->Place_Special_Blast(static_cast<SuperWeaponType>(1), CELL_NONE));
			TActionClass action;
			for (auto kind : {TACTION_1_SPECIAL, TACTION_FULL_SPECIAL, TACTION_SET_SW_CHARGE_LEVEL,
				TACTION_SET_SW_RECHARGE_TIME, TACTION_RESET_SW_RECHARGE_TIME, TACTION_RESET_SW}) {
				action.Action = kind;
				// The 1.006 dispatcher ignores actions after 117.
				const bool ignored = Edition::IsRA2() && kind > TACTION_PLAY_INGAME_MOVIE_PAUSE;
				action.Data.Value = first->SuperWeapon.Count();
				CHECK(action(first, nullptr, nullptr, CELL_NONE) == ignored);
				action.Data.Value = -1;
				CHECK(action(first, nullptr, nullptr, CELL_NONE) == ignored);
				action.Data.Value = 0;
				CHECK(action(nullptr, nullptr, nullptr, CELL_NONE) == ignored);
			}
			action.Action = TACTION_SET_SW_RECHARGE_TIME;
			action.Data.Value = 1;
			action.Value2 = 85;
			const int recharge = Edition::IsRA2() ? sphere.GetRechargeTime() : 85;
			CHECK(action(first, nullptr, nullptr, CELL_NONE) && sphere.GetRechargeTime() == recharge);
			action.Value2 = -7;
			CHECK(action(first, nullptr, nullptr, CELL_NONE) == Edition::IsRA2() && sphere.GetRechargeTime() == recharge);
			scenario.Set_Waypoint(0, surface->CellID);
			CHECK(Map.Is_Valid(scenario.Get_Waypoint_Cell(0)));
			for (auto kind : {TACTION_PLAY_ANIM, TACTION_PARTICLE_ANIM, TACTION_METEOR_IMPACT,
				TACTION_METEOR_SHOWER, TACTION_DO_EXPLOSION, TACTION_CREATE_BUILDING_AT}) {
				action.Action = kind;
				const bool ignored = Edition::IsRA2() && kind > TACTION_PLAY_INGAME_MOVIE_PAUSE;
				action.Data.Value = -1;
				action.EffectLocation = WAYPT_COUNT;
				CHECK(action(first, nullptr, nullptr, CELL_NONE) == ignored);
				action.EffectLocation = 0;
				CHECK(action(first, nullptr, nullptr, CELL_NONE) == ignored);
			}
			first->SuperWeapon.Clear();
		}
		CHECK(first->ScoutNodes[0].House == first && first->ScoutNodes[1].House == second);
		CHECK(first->ScoutNodes[1].IsScouted && first->FlagLocation == bridge);
		CHECK(first->BQuantity.Value(2) == 1);
		CHECK(gas->OwnerHouse == second);
		CHECK(routine && routine->Requires_Enemy_Reachability());
		CHECK(running && running->Get_Current_Mission().Data.Value == 7);
		CHECK(running->Next_Mission() && running->Get_Current_Mission().Data.Mission == MISSION_MOVE);
		CHECK(!running->Next_Mission() && running->Get_Current_Mission().Mission == TMISSION_NONE);
		CHECK(alarm && alarm->Class == timed);
		Frame = 190 + 5 * TICKS_PER_SECOND - 1;
		CHECK(!alarm->Should_Spring());
		++Frame;
		CHECK(alarm->Should_Spring(TEVENT_ANY, nullptr, false, true));
		CHECK(!alarm->Should_Spring());
		alarm->Flag_Event_Tripped(32);
		CHECK(!alarm->Is_Event_Tripped(0));
		{
			TEventClass filter;
			CDTimerClass<FrameTimerClass> timer;
			bool flag = false;
			// RA2 1.006 remembers a completed spy or bridge event. Both
			// games re-evaluate the attacker and player-entry conditions.
			for (auto event : {TEVENT_SPIED, TEVENT_SPY_AS_HOUSE, TEVENT_SPY_AS_INFANTRY, TEVENT_BRIDGE_DESTROYED}) {
				filter.Event = event;
				CHECK(filter.Is_To_Flag_As_Tripped() == Edition::IsRA2());
			}
			for (auto event : {TEVENT_PLAYER_ENTERED, TEVENT_ATTACKED, TEVENT_ATTACKED_BY}) {
				filter.Event = event;
				CHECK(!filter.Is_To_Flag_As_Tripped());
			}
			filter.Event = TEVENT_SPIED;
			CHECK(filter(TEVENT_SPIED, nullptr, a, timer, flag, nullptr));
			CHECK(!filter(TEVENT_PLAYER_ENTERED, nullptr, a, timer, flag, nullptr));
			filter.Event = TEVENT_ATTACKED_BY;
			filter.Data.Value = 4475; // <Player @ A>
			scenario.HouseIndices[0] = -1;
			CHECK(!filter(TEVENT_ATTACKED_BY, nullptr, a, timer, flag, b));
			scenario.HouseIndices[0] = 0;
			// Only YR resolves a multiplayer slot. RA2 compares the attacking
			// house's actual index, which remains valid in both editions.
			CHECK(filter(TEVENT_ATTACKED_BY, nullptr, a, timer, flag, b) == !Edition::IsRA2());
			CHECK(b->House == first);
			filter.Data.Value = second->HeapID;
			CHECK(!filter(TEVENT_ATTACKED_BY, nullptr, a, timer, flag, b));
			filter.Data.Value = first->HeapID;
			CHECK(filter(TEVENT_ATTACKED_BY, nullptr, a, timer, flag, b));
			TeamTypeClass invalid("Miss");
			CHECK(!Do_Reinforcements(&invalid, -1) && !Do_Chrono_Reinforcements(&invalid, -1));
			a->IsSinking = true;
			CHECK(!invalid.Can_Recruit(a, first));
			a->IsSinking = false;
		}
		delete alarm;
		delete timed;
		delete running;
		delete routine;
		Planning_Reset_State();
		delete b;
		delete a;
		delete ore;
		delete gas;
		delete second;
		delete first;
		Map.Free_Cells();
		delete side;
		delete path;
	}
	return 0;
}
