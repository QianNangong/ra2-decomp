// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "ftimer.h"
#include "rect.h"
#include "saveload.h"
#include "_logic.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_script.h"
#include "_tactica.h"
#include "_vanim.h"
#include "_warhead.h"
#include "_weapon.h"
#include "aircraft.h"
#include "airctype.h"
#include "aitrig.h"
#include "alphashp.h"
#include "anim.h"
#include "animtype.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "dbgprint.h"
#include "empulse.h"
#include "enviro.h"
#include "factory.h"
#include "fog.h"
#include "globals.h"
#include "goptions.h"
#include "options.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "init.h"
#include "ion.h"
#include "loaddlg.h"
#include "light.h"
#include "logic.h"
#include "overlay.h"
#include "overtype.h"
#include "ovrlight.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "progress.h"
#include "ptype.h"
#include "revent.h"
#include "rules.h"
#include "savever.h"
#include "scenario.h"
#include "script.h"
#include "session.h"
#include "side.h"
#include "sidebar.h"
#include "smudtype.h"
#include "sun.h"
#include "super.h"
#include "suprtype.h"
#include "swizzle.h"
#include "tactical.h"
#include "taction.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "terrain.h"
#include "terrtype.h"
#include "tevent.h"
#include "tiberium.h"
#include "trigger.h"
#include "trigtype.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "vein.h"
#include "vox.h"
#include "warhead.h"
#include "wave.h"
#include "waypoint.h"
#include "weapon.h"
#include <math.h>
#include "geometry.h"
#include "airstrike.h"
#include "bomb.h"
#include "capmgr.h"
#include "parasite.h"
#include "slavemgr.h"
#include "spawnmgr.h"
#include "temporal.h"
#include "disklaser.h"
#include "radsite.h"

#include "savefields.h"
#include "saveplans.h"
#include "savesubzones.h"
#include "astar.h"
#include "_astar.h"
#include "stringtable.h"
#include "_rand.h"
#include <optional>

// FUNCTION: GAMEMD 0x0067C6E0
CRCEngine Object_CRCs(void)
{
	int i;
	CRCEngine crc;
	Scen->Compute_CRC(crc);

#define DO_OBJ_CRC(VECTOR) \
	for (i = 0; i < VECTOR.Count(); i++) { \
		VECTOR[i]->Compute_CRC(crc); \
	} \

	DO_OBJ_CRC(HouseTypes);
	DO_OBJ_CRC(Houses);
	DO_OBJ_CRC(UnitTypes);
	DO_OBJ_CRC(Units);
	DO_OBJ_CRC(InfantryTypes);
	DO_OBJ_CRC(Infantry);
	DO_OBJ_CRC(BuildingTypes);
	DO_OBJ_CRC(Buildings);
	DO_OBJ_CRC(AircraftTypes);
	DO_OBJ_CRC(Aircraft);
	DO_OBJ_CRC(AITriggerTypes);
	DO_OBJ_CRC(Anims);
	DO_OBJ_CRC(AnimTypes);
	DO_OBJ_CRC(TaskForces);
	DO_OBJ_CRC(TeamTypes);
	DO_OBJ_CRC(Teams);
	DO_OBJ_CRC(ScriptTypes);
	DO_OBJ_CRC(Scripts);
	DO_OBJ_CRC(TagTypes);
	DO_OBJ_CRC(Tags);
	DO_OBJ_CRC(TriggerTypes);
	DO_OBJ_CRC(Triggers);
	DO_OBJ_CRC(Actions);
	DO_OBJ_CRC(Events);
	DO_OBJ_CRC(Factories);
	DO_OBJ_CRC(VoxelAnimTypes);
	DO_OBJ_CRC(VoxelAnims);
	DO_OBJ_CRC(Warheads);
	DO_OBJ_CRC(Weapons);
	DO_OBJ_CRC(ParticleTypes);
	DO_OBJ_CRC(Particles);
	DO_OBJ_CRC(ParticleSystems);
	DO_OBJ_CRC(ParticleSystemTypes);
	DO_OBJ_CRC(BulletTypes);
	DO_OBJ_CRC(Bullets);
	DO_OBJ_CRC(WaypointPaths);
	DO_OBJ_CRC(SmudgeTypes);
	DO_OBJ_CRC(OverlayTypes);
	DO_OBJ_CRC(LightSources);
	DO_OBJ_CRC(BuildingLights);
	DO_OBJ_CRC(Tubes);
	DO_OBJ_CRC(Sides);
	DO_OBJ_CRC(Tiberiums);
	DO_OBJ_CRC(EMPulseClass::EMPulses);
	DO_OBJ_CRC(SuperWeaponTypes);
	DO_OBJ_CRC(SuperWeapons);
	DO_OBJ_CRC(TerrainTypes);
	DO_OBJ_CRC(Terrains);

#undef DO_OBJ_CRC

	if (PlayerPtr != NULL) {
		crc(PlayerPtr->HeapID);
	}
	crc((int)Frame);
	crc(CurrentObject.Count());
	return(crc);
}

#include "bomblist.h"
#include "kamikaze.h"
#include "theme.h"

extern bool IgnoreInput;
extern const int SidebarWidth;
extern DynamicVectorClass<BuildingClass *> SecretLaboratoryVector;
bool __fastcall Prep_For_Side(int side);
Rect __fastcall Get_Title_Screen_Area(void);
void __cdecl DebugString(char const * format, ...);
HRESULT __fastcall Static_Sounds_Load(IStream * stream);
HRESULT __fastcall Speech_Load(IStream * stream);

extern DynamicVectorClass<AirstrikeClass *> Airstrikes;
extern DynamicVectorClass<BombClass *> AllBombObjects;
HRESULT __fastcall Voc_Static_Save(IStream *stream);
HRESULT __fastcall Speech_Save(IStream *stream);
void __fastcall Free_Interface_Art(void);

namespace Powerups {
extern int Weights[CRATE_COUNT];
extern AnimType Anims[CRATE_COUNT];
extern double Arguments[CRATE_COUNT];
extern bool Naval[CRATE_COUNT];
}
extern int ScenarioInputUnlockFrame;
extern int SavedGameSpeed;
extern HouseClass * ObserverHouse;

unsigned int ExpectedGameVersion = save::Version;

namespace {

#ifdef RA2_GAME_TESTS
#define SAVE_STAGE(name) save::TraceStage(name)
#else
#define SAVE_STAGE(name) ((void)0)
#endif

template<bool Reading>
class GameState {
public:
	explicit GameState(save::Archive &stream) : archive(stream) {}

	// Keep the two directions in one sequence. Factories install new instances
	// into their native per-type vectors as each record is read.
	bool Transfer(SaveVersionInfo *header = nullptr)
	{
		int savedNextID = 0;
		std::optional<Random2Class> savedRandom;
		SAVE_STAGE("clear");
		if constexpr (Reading) Clear_Scenario();
		if (!Objects(Sides)) return false;
		SAVE_STAGE("scenario");
		if constexpr (Reading) {
			Scen->Load(&archive);
			if (FAILED(archive.Status()) || !Theater_Available(Scen->Theater) ||
				Scen->PlayerSideIndex < -1 || Scen->PlayerSideIndex >= Sides.Count()) return false;
			// The dialog used the header to select the campaign disk. Do not
			// switch to a different campaign or mission while restoring the world.
			if (header && (header->Get_Campaign_Number() != Scen->Campaign ||
				header->Get_Scenario_Number() != Scen->Scenario)) return false;
			// Constructors used to rebuild map cells, art and game objects can
			// allocate IDs and consume randomness. Continue at the saved values.
			savedNextID = Scen->UniqueID;
			savedRandom.emplace(Scen->RandomNumber);
			IgnoreInput = Scen->IsInputLocked;
			if (!Prep_For_Side(Scen->PlayerSideIndex)) return false;

			Rect temp = Get_Title_Screen_Area();
			Rect main(0, 0, temp.Width, VisibleRect.Height);
			if (!Allocate_Surfaces(VisibleRect, main, main, Rect(0, 0, SidebarWidth, VisibleRect.Height), false))
				return false;
			Map.Set_View_Dimensions(temp);
			if (FAILED(Environment.Load(&archive))) return false;
			Init_Theater(Scen->Theater);
			Rule->Load(&archive);
		} else {
			Scen->Save(&archive);
			if (FAILED(Environment.Save(&archive))) return false;
			Rule->Save(&archive);
		}
		if (FAILED(archive.Status()) || !Objects(AnimTypes)) return false;
		SAVE_STAGE("map");
		if constexpr (Reading) {
			if (FAILED(Map.Load(&archive))) return false;
		} else if (FAILED(Map.Save(&archive))) {
			return false;
		}

		if (!Objects(Tubes) || !Misc()) return false;
		SAVE_STAGE("pathfinding subzones");
		if (!save::Subzones<Reading>(archive, Map)) return false;
		SAVE_STAGE("logic and tactical");
		if constexpr (Reading) {
			Search.Reset();
			if (FAILED(Logic.Load(&archive))) return false;
			delete TacticalMap;
			TacticalMap = nullptr;
			void *object = nullptr;
			if (FAILED(save::LoadObject(&archive, IID_IUnknown, &object, &typeid(Tactical))) || !TacticalMap) return false;
		} else {
			if (FAILED(Logic.Save(&archive)) || FAILED(save::SaveObject(&archive, TacticalMap))) return false;
		}

		if (!Objects(HouseTypes, Houses, Units, UnitTypes, InfantryTypes, Infantry, BuildingTypes, Buildings,
			AircraftTypes, Aircraft, Anims, TaskForces, TeamTypes, Teams, ScriptTypes, Scripts, TagTypes, Tags,
			TriggerTypes, Triggers, AITriggerTypes, Actions, Events, Factories, VoxelAnimTypes, VoxelAnims,
			Warheads, Weapons, ParticleTypes, Particles, ParticleSystemTypes, ParticleSystems, BulletTypes,
			Bullets, WaypointPaths, SmudgeTypes, OverlayTypes, LightSources, BuildingLights, Tiberiums,
			EMPulseClass::EMPulses, SuperWeaponTypes, SuperWeapons)) return false;
		SAVE_STAGE("timer and secret lists");
		if (!References(ShowTimers) || !References(SecretLaboratoryVector)) return false;
		if (!Objects(TerrainTypes, Terrains, FoggedObjectClass::FoggyObjects, AlphaShapes, Waves)) return false;
		SAVE_STAGE("veinhole and radar");

		if constexpr (Reading) {
			if (!VeinholeMonsterClass::Load_All(&archive) || !RadarEventClass::Load(&archive)) return false;
		} else {
			if (!VeinholeMonsterClass::Save_All(&archive) || !RadarEventClass::Save(&archive)) return false;
		}
		if (!Objects(CaptureManagerArray, InGameDiskLasers, LiveParasites, GameTemporalRegistry, Airstrikes,
			SpawnManagerList, SlaveManagers)) return false;

		SAVE_STAGE("trackers");
		if (!Tracker(AircraftTracker) || !Tracker(KamikazeTargetManager) || !Tracker(BombListInstance)) return false;
		if (!Objects(AllBombObjects, TrackedRadSites)) return false;
		SAVE_STAGE("options audio lighting");
		if constexpr (Reading) {
			if (Session.Type != GAME_NORMAL && (!Session.Options.Load(&archive) ||
				Session.Options.GameSpeed < 0 || Session.Options.GameSpeed >= OptionsClass::MAX_SPEED_SETTING)) return false;
			if (FAILED(Static_Sounds_Load(&archive)) || FAILED(Speech_Load(&archive)) || FAILED(Theme.Load(&archive)))
				return false;
			if (!save::LoadLighting(&archive)) return false;
			Scen->UniqueID = savedNextID;
			Scen->RandomNumber = *savedRandom;
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			if (Session.Type == GAME_NORMAL) ScenarioClass::WasGameSaved = true;
		} else {
			if (Session.Type != GAME_NORMAL) {
				// Changes in the game controls and network events update the live speed,
				// which can differ from the lobby setting. It also controls animation timing.
				auto settings = Session.Options;
				settings.GameSpeed = Options.GameSpeed;
				if (settings.GameSpeed < 0 || settings.GameSpeed >= OptionsClass::MAX_SPEED_SETTING ||
					!settings.Save(&archive)) return false;
			}
			if (FAILED(Voc_Static_Save(&archive)) || FAILED(Speech_Save(&archive)) || FAILED(Theme.Save(&archive)))
				return false;
			if (!save::SaveLighting(&archive)) return false;
		}
		SAVE_STAGE("generator and unit plans");
		if (!Value(Seed) || !Value(NonCriticalRandomNumber)) return false;
		if constexpr (Reading) {
			if (!plans.Load(&archive)) return false;
		} else if (!plans.Save(&archive)) return false;
		return SUCCEEDED(archive.Status());
	}

	bool RestorePlans() { return plans.Restore(); }

private:
	save::Archive &archive;
	save::Plans plans;

	template<class T>
	bool Tracker(T &tracker)
	{
		if constexpr (Reading) {
			tracker.Clear();
			return SUCCEEDED(tracker.Load(&archive));
		} else {
			return SUCCEEDED(tracker.Save(&archive));
		}
	}

	template<class T>
	bool ObjectList(DynamicVectorClass<T *> &list)
	{
		SAVE_STAGE(typeid(T).name());
		if constexpr (Reading) {
			int count = 0;
			if (FAILED(save::ReadCount(&archive, count))) return false;
			for (int i = 0; i < count; ++i) {
				void *object = nullptr;
				if (FAILED(save::LoadObject(&archive, IID_IUnknown, &object, &typeid(T)))) return false;
			}
		} else {
			if (FAILED(save::WriteCount(&archive, list.Count()))) return false;
			for (int i = 0; i < list.Count(); ++i) {
				if (FAILED(save::SaveObject(&archive, list[i]))) return false;
			}
		}
		return true;
	}

	template<class... T>
	bool Objects(T &...vectors) { return (ObjectList(vectors) && ...); }

	template<class T>
	bool References(DynamicVectorClass<T *> &list)
	{
		if constexpr (Reading) {
			int count = 0;
			if (FAILED(save::ReadCount(&archive, count))) return false;
			list.Clear();
			if (count && !list.Resize(count)) return false;
			for (int i = 0; i < count; ++i) {
				if (!list.Add(nullptr) || !Reference(list[i])) return false;
			}
		} else {
			if (FAILED(save::WriteCount(&archive, list.Count()))) return false;
			for (int i = 0; i < list.Count(); ++i) {
				if (!Reference(list[i])) return false;
			}
		}
		return true;
	}

	template<class T>
	bool Reference(T *&pointer)
	{
		if constexpr (Reading) {
			unsigned id = 0;
			pointer = nullptr;
			return SUCCEEDED(archive.GetID(id, false)) && SUCCEEDED(Swizzler.RequestObject(id, &pointer));
		} else {
			return SUCCEEDED(archive.PutID(pointer, false));
		}
	}

	template<class T>
	bool Value(T &value)
	{
		if constexpr (Reading) return SUCCEEDED(save::Read(&archive, value));
		return SUCCEEDED(save::Write(&archive, value));
	}

	bool Misc()
	{
		SAVE_STAGE("misc");
		if (!Reference(GasSystem) || !Reference(PlayerPtr) || !Reference(ObserverHouse) || !Value(Frame) ||
			!References(CurrentObject) || !Value(Ground)) return false;
		if constexpr (Reading) {
			if (FAILED(IonStormClass::Load(&archive))) return false;
		} else if (FAILED(IonStormClass::Save(&archive))) {
			return false;
		}
		return References(LogicTags) && References(MapTags) && Value(Powerups::Weights) &&
			Value(Powerups::Anims) && Value(Powerups::Arguments) && Value(Powerups::Naval) &&
			Value(MissionControl) && Value(ScenarioInputUnlockFrame);
	}
};

bool ValidInfo(SaveVersionInfo &info)
{
	const int campaign = info.Get_Campaign_Number();
	return info.Get_Internal_Version() == save::Version &&
		info.Get_Game_Type() >= GAME_NORMAL && info.Get_Game_Type() <= GAME_SERIAL_MODEM &&
		(campaign == CAMPAIGN_NONE || (campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign]));
}

} // namespace

bool Save_Game(const char *file_name, const wchar_t *descr, bool)
{
	SAVE_STAGE("save entry");
	if (!file_name || !descr || !PlayerPtr || !PlayerPtr->Class || !Scen || !TacticalMap) {
#ifdef RA2_GAME_TESTS
		save::Trace("SAVE invalid args file=%p desc=%p player=%p type=%p scen=%p tactical=%p\n",
			file_name, descr, PlayerPtr, PlayerPtr ? PlayerPtr->Class : nullptr, Scen, TacticalMap);
#endif
		return false;
	}

	try {
		SaveVersionInfo info;
		info.Set_Internal_Version(save::Version);
		info.Set_Scenario_Description(descr);
		info.Set_Player_House(PlayerPtr->Class->UIName);
		info.Set_Campaign_Number(Scen->Campaign);
		info.Set_Scenario_Number(Scen->Scenario);
		info.Set_Game_Type(Session.Type);
		FILETIME time;
		GetSystemTimeAsFileTime(&time);
		info.Set_Last_Time(time);

		save::Archive archive;
		const bool transferred = GameState<false>(archive).Transfer();
		if (!transferred || !archive.Publish(file_name, info)) {
#ifdef RA2_GAME_TESTS
			save::TraceFailure(transferred ? "publish" : "serialize", archive.Status());
			save::Trace("SAVE OS error %lu\n", GetLastError());
#endif
			DebugString("Cannot save %s (0x%08lx)\n", file_name, archive.Status());
			return false;
		}
		return true;
	} catch (const std::bad_alloc &) {
		SAVE_STAGE("out of memory");
		return false;
	} catch (const _com_error &) {
		SAVE_STAGE("COM exception");
		return false;
	}
}

namespace {
bool RestoreGame(save::Archive &archive, GameType mode, SaveVersionInfo *header = nullptr)
{
	Swizzler.Discard();
	ScenarioActive = false;
	TacticalActive = false;
	Session.Pause();
	Session.Type = mode;
	Progress.Initialize(100.0, 0, nullptr);

	try {
		GameState<true> state(archive);
		if (!state.Transfer(header) || !archive.Finished() || FAILED(Swizzler.Reset()) ||
			!PlayerPtr || !PlayerPtr->Class || !state.RestorePlans()) {
#ifdef RA2_GAME_TESTS
			save::TraceFailure("restore", archive.Status());
#endif
			DebugString("Cannot restore game (0x%08lx)\n", archive.Status());
			Swizzler.Discard();
			return false;
		}
		for (int i = 0; i < SuperWeapons.Count(); ++i) {
			SuperClass *weapon = SuperWeapons[i];
			if (!weapon || !weapon->Class || !weapon->House) return false;
			weapon->UIName = weapon->Class->UIName ? weapon->Class->UIName : L"";
		}
		if (mode != GAME_NORMAL) Options.GameSpeed = Session.Options.GameSpeed;
		Post_Load_Game();
		Map.Init_IO();
		Map.Activate(1);
		Map.Reposition_Sidebar();
		Map.Complete_Radar_Refresh();
		Toggle_Display_Mode(true);
		Free_Interface_Art();
		ScenarioActive = true;
		TacticalActive = true;
		return true;
	} catch (const std::bad_alloc &) {
		SAVE_STAGE("out of memory");
		Swizzler.Discard();
		return false;
	} catch (const _com_error &) {
		SAVE_STAGE("COM exception");
		Swizzler.Discard();
		return false;
	}
}
}

bool Load_Game(const char *file_name)
{
	SAVE_STAGE("load entry");
	SaveVersionInfo info;
	save::Archive archive;
	// Reject old formats, incomplete files and invalid ID tables before
	// changing the active scenario, audio state or current game mode.
	if (!archive.Open(file_name, info) || !ValidInfo(info)) return false;

	const GameType oldMode = Session.Type;
	const auto oldOptions = Session.Options;
	const int oldSpeed = Options.GameSpeed;
	const int oldSavedSpeed = SavedGameSpeed;
	const bool inGame = Session.Is_In_Game();
	const bool oldSaved = ScenarioClass::WasGameSaved;
	const bool oldTactical = TacticalActive;
	const bool hadScenario = ScenarioActive && PlayerPtr && TacticalMap && Scen;
	save::Archive backup;
	if (hadScenario) {
		// Field validation and resource initialization can fail later. Use
		// the same ID-based protocol for rollback without touching a save slot.
		try {
			if (!GameState<false>(backup).Transfer() || !backup.BeginRestore()) return false;
		} catch (const std::bad_alloc &) {
			return false;
		} catch (const _com_error &) {
			return false;
		}
	}

	if (RestoreGame(archive, static_cast<GameType>(info.Get_Game_Type()), &info)) return true;
	Session.Type = oldMode;
	if (hadScenario && RestoreGame(backup, oldMode)) {
#ifdef RA2_GAME_TESTS
		DebugString("TEST recovered previous scenario after failed load\n");
#endif
		TacticalActive = oldTactical;
		if (inGame) Session.Resume();
	}
	// RestoreGame replaces the lobby selection, and Resume can adjust both
	// speeds. A rejected load must preserve even a mid-game speed change.
	Session.Options = oldOptions;
	Options.GameSpeed = oldSpeed;
	SavedGameSpeed = oldSavedSpeed;
	ScenarioClass::WasGameSaved = oldSaved;
	return false;
}

bool Get_Savefile_Info(const char *name, SaveVersionInfo *info)
{
	return info && save::Archive::Inspect(name, *info) && ValidInfo(*info);
}

void Report_Save_Failure()
{
	// A local disk error must not block other players on a modal dialog.
	if (!PlayerPtr || !Rule) return;
	Session.Messages.Add_Message(nullptr, 0,
		StringTable::LoadString("TXT_ERROR_SAVING_GAME", nullptr, __FILE__, __LINE__),
		PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
		int(Rule->MessageDelay * TICKS_PER_MINUTE), false);
}
