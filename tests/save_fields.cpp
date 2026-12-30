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

#define CHECK(test) do { if (!(test)) { \
	std::fprintf(stderr, "Failed line %d %s\n", __LINE__, #test); return 1; \
} } while (false)

int main(int argc, char **argv)
{
	CHECK(argc == 2);
	save::Archive archive;
	SaveVersionInfo info;
	static RulesClass rules;
	Rule = &rules;
	static ScenarioClass scenario;
	Scen = &scenario;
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
		Map.PlayRect = Rect(0, 0, 8, 8);
		Map.CellZoneCount = 17 * 17;
		Map.CellZones = new CellZoneStruct[Map.CellZoneCount]();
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
				action.Data.Value = first->SuperWeapon.Count();
				CHECK(!action(first, nullptr, nullptr, CELL_NONE));
				action.Data.Value = -1;
				CHECK(!action(first, nullptr, nullptr, CELL_NONE));
				action.Data.Value = 0;
				CHECK(!action(nullptr, nullptr, nullptr, CELL_NONE));
			}
			action.Action = TACTION_SET_SW_RECHARGE_TIME;
			action.Data.Value = 1;
			action.Value2 = 85;
			CHECK(action(first, nullptr, nullptr, CELL_NONE) && sphere.GetRechargeTime() == 85);
			action.Value2 = -7;
			CHECK(!action(first, nullptr, nullptr, CELL_NONE) && sphere.GetRechargeTime() == 85);
			scenario.Set_Waypoint(0, surface->CellID);
			CHECK(Map.Is_Valid(scenario.Get_Waypoint_Cell(0)));
			for (auto kind : {TACTION_PLAY_ANIM, TACTION_PARTICLE_ANIM, TACTION_METEOR_IMPACT,
				TACTION_METEOR_SHOWER, TACTION_DO_EXPLOSION, TACTION_CREATE_BUILDING_AT}) {
				action.Action = kind;
				action.Data.Value = -1;
				action.EffectLocation = WAYPT_COUNT;
				CHECK(!action(first, nullptr, nullptr, CELL_NONE));
				action.EffectLocation = 0;
				CHECK(!action(first, nullptr, nullptr, CELL_NONE));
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
			filter.Event = TEVENT_SPIED;
			CHECK(!filter.Is_To_Flag_As_Tripped());
			CHECK(filter(TEVENT_SPIED, nullptr, a, timer, flag, nullptr));
			CHECK(!filter(TEVENT_PLAYER_ENTERED, nullptr, a, timer, flag, nullptr));
			filter.Event = TEVENT_ATTACKED_BY;
			filter.Data.Value = 4475; // <Player @ A>
			scenario.HouseIndices[0] = -1;
			CHECK(!filter(TEVENT_ATTACKED_BY, nullptr, a, timer, flag, b));
			scenario.HouseIndices[0] = 0;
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
