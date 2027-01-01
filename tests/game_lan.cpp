// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Only compiled by RA2LanTests. Run with tools/modern/lan_game_test.py.
#define INCLUDE_COM
#include "always.h"
#include "game_driver.h"
#include "session.h"
#include "ipxmgr.h"
#include "netframe.h"
#include "special.hh"
#include "lansession.h"
#include "wspipx.h"
#include "netdlg2.h"
#include "netshare.h"
#include "ccfile.h"
#include "ccini.h"
#include "mpcoop.h"
#include "coopmaps.hh"
#include "houstype.h"
#include "windlg.h"
#include "ownrdraw.h"
#include "_surface.h"
#include "surface.h"
#include "../src/resources/resource_ids.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "scenario.h"
#include "unit.h"
#include "unittype.h"
#include "cell.h"
#include "overtype.h"
#include "_rules.h"
#include "rules.h"
#include "_map.h"
#include "queue.h"
#include "saveload.h"
#include "savepath.h"
#include "wolopt.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void __fastcall Set_Address_Protocol(int);
void PregameSetup();
bool __fastcall Main_Loop_End();
bool DecodePubGameopt(char *options, char *name);
void __fastcall Net2EncodeGameopt(char *out);
void __fastcall SendPublicGameopts(char const *text);
int __fastcall Coop_House_From_Name(char const *name);
void Init_Random();
extern unsigned int GameCRC, CRC[256];
extern FrameSyncStruct TheirFrameSync[MAX_PLAYERS - 1];
extern bool GameInFocus, MainWindowMinimized;
extern CCINIClass ConfigINI;
extern int CampaignScoreDifficulty, CampaignDifficulty, CampaignScoreNumber;
extern bool HasNextMission;

namespace {
bool host;
bool resume;
int coopNumber;
unsigned short port;
constexpr int StopFrame = 150;

bool Handshake(NodeNameType &local, NodeNameType &peer)
{
	const int rules = RulesClass::Get_Rule_Unique_ID();
	const int art = RulesClass::Get_Art_Unique_ID();
	const int ai = RulesClass::Get_AI_Unique_ID();
	VerNum.Init_Clipping();
	if (!lan::New_Session_ID(local.Player.Serial)) return false;
	GlobalPacketType outgoing{};
	std::strcpy(outgoing.Name, Session.Handle);
	std::strcpy(outgoing.Serial, local.Player.Serial);
	outgoing.Command = NET_QUERY_GAME;
	IPXAddressClass other;
	bool sent_join = false;
	bool confirmed = false;
	DWORD start = GetTickCount(), last = start - 1000;
	while (GetTickCount() - start < 30000) {
		if (!Ipx.Service()) return false;
		if (confirmed && !Ipx.Global_Num_Send()) return true;
		if (!host && !sent_join && GetTickCount() - last > 300) {
			last = GetTickCount();
			if (!Ipx.Send_Global_Message(&outgoing, sizeof(outgoing))) return false;
		}
		GlobalPacketType packet{};
		unsigned short product = 0;
		int length = 0;
		if (!Ipx.Get_Global_Message(&packet, &length, &other, &product)) {
			Sleep(2);
			continue;
		}
		if (length != sizeof(packet) || product != IPXGlobalConnClass::COMMAND_AND_CONQUER4) continue;
		if (host && packet.Command == NET_QUERY_GAME) {
			if (!Process_Global_Packet(&packet, &other)) return false;
		} else if (!host && !sent_join && packet.Command == NET_ANSWER_GAME && packet.GameInfo.IsOpen) {
			peer.Address = other;
			outgoing.Command = NET_QUERY_JOIN;
			lan::Set_Join_Version(outgoing, rules, art, ai);
			if (!Ipx.Send_Global_Message(&outgoing, sizeof(outgoing), 1, &other)) return false;
			sent_join = true;
		} else if (host && packet.Command == NET_QUERY_JOIN) {
			unsigned version;
			int error = lan::Join_Error(packet, rules, art, ai, version);
			if (error >= 0 || VerNum.Version_Protocol(version) != COMM_PROTOCOL_MULTI_E_COMP) {
				DebugString("TEST LAN join error %d\n", error);
				return false;
			}
			peer.Address = other;
			std::memcpy(peer.Player.Serial, packet.Serial, sizeof(packet.Serial));
			outgoing.Command = NET_CONFIRM_JOIN;
			lan::Set_Join_Version(outgoing, rules, art, ai);
			if (!Ipx.Send_Global_Message(&outgoing, sizeof(outgoing), 1, &other)) return false;
			confirmed = true;
		} else if (!host && sent_join && packet.Command == NET_CONFIRM_JOIN && other == peer.Address) {
			unsigned version = 0;
			if (lan::Join_Error(packet, rules, art, ai, version) >= 0 ||
				VerNum.Version_Protocol(version) != COMM_PROTOCOL_MULTI_E_COMP) return false;
			std::memcpy(peer.Player.Serial, packet.Serial, sizeof(packet.Serial));
			confirmed = true;
		}
	}
	return false;
}

#define COOP_REQUIRE(test) do { if (!(test)) { \
	DebugString("TEST LAN co-op failed line %d: " #test "\n", __LINE__); return false; \
} } while (false)

MPCooperative *campaign;
int roundNumber;
bool scoreClicked, endClicked, scoreValid;
DWORD scoreReady;

bool Select_Coop_Map()
{
	const int index = campaign->CampaignScenarioIndex();
	COOP_REQUIRE(index >= 0 && Set_Scenario_Info_From_Index(index));
	Session.Options.ScenarioIndex = index;
	CCFileClass map(Session.ScenarioFileName);
	CCINIClass ini;
	COOP_REQUIRE(ini.Load(map, false, false));
	Scen->ReadStartPoints(ini);
	DebugString("TEST LAN cooperative map %s spots %d limit %d\n", Session.ScenarioFileName,
		Scen->NumCoopHumanStartSpots, Session.Scenarios[index]->Get_Max_Players());
	return true;
}

bool Start_Campaign()
{
	for (int i = 0; i < Game_Modes().Count(); ++i) {
		if (Game_Modes()[i]->IsCooperative()) campaign = dynamic_cast<MPCooperative *>(Game_Modes()[i]);
	}
	COOP_REQUIRE(campaign);
	Session.MPGameMode = campaign;
	Session.Options.MPModeIndex = campaign->MPModeIndex;
	Options.CampDifficulty = static_cast<DiffType>(coopNumber % DIFF_COUNT);
	std::memset(&Session.Options.AISlots, -1, sizeof(Session.Options.AISlots));
	CoopCampEntry *entry = nullptr;
	COOP_REQUIRE(CoopCampaignList.Get_Campaign(coopNumber - 1, &entry));
	DebugString("TEST LAN campaign %d of %d stages %d difficulty %s\n", coopNumber, CoopCampaignList.EntryCount, int(entry->MapCount), entry->AIName);
	COOP_REQUIRE(entry->MapCount > 0);
	for (int i = 0; i < entry->MapCount; ++i) {
		const char *variants = entry->Maps + i * COOP_STAGE_NAMES_SIZE;
		DebugString("TEST LAN stage %d variants %s %s %s\n", i + 1, variants, variants + _MAX_PATH, variants + 2 * _MAX_PATH);
	}
	if (host) {
		COOP_REQUIRE(campaign->New_Campaign());
		COOP_REQUIRE(campaign->Current->Load_Campaign(coopNumber - 1));
		// Select reproducible stock variants. Only the host chooses maps and opponents.
		for (int i = 0; i < entry->MapCount; ++i) {
			strcpy_s(static_cast<char *>(campaign->Current->Items[i]), _MAX_PATH,
				entry->Maps + i * COOP_STAGE_NAMES_SIZE);
		}
		COOP_REQUIRE(Select_Coop_Map());
		COOP_REQUIRE(campaign->SendCampaignOptions());
		Init_Random();
		for (int i = 0; i < 2; ++i) {
			Session.Slots[i]->Set_Country(campaign->RandomHumanCountryIndex());
			Session.Slots[i]->Set_Start(LOBBY_RANDOM);
		}
		COOP_REQUIRE(campaign->AddAIPlayers());
		Session.Assign_Random_Choices();
		char options[sizeof(Session.GPacket.Options.Buf)]{};
		Net2EncodeGameopt(options);
		COOP_REQUIRE(options[0]);
		SendPublicGameopts(options);
		COOP_REQUIRE(campaign->SendCampaignAISettings());
	}
	bool maps = host, settings = host, opponents = host;
	const auto start = GetTickCount();
	while (GetTickCount() - start < 15000) {
		COOP_REQUIRE(Ipx.Service());
		if (maps && settings && opponents && !Ipx.Global_Num_Send()) break;
		GlobalPacketType packet{};
		IPXAddressClass from;
		unsigned short product;
		int length;
		if (!Ipx.Get_Global_Message(&packet, &length, &from, &product)) {
			Sleep(2);
			continue;
		}
		if (host || packet.Command != NET_PUB_GAMEOPT || !(from == Session.HostAddress)) continue;
		auto *text = packet.Options.Buf;
		DebugString("TEST LAN campaign options %.24s\n", text);
		DecodePubGameopt(text, packet.Name);
		if (!strncmp(text, "C0", 2)) {
			COOP_REQUIRE(campaign->Current && Select_Coop_Map());
			maps = true;
		} else if (!strncmp(text, "C1", 2)) {
			opponents = true;
		} else {
			settings = true;
		}
	}
	COOP_REQUIRE(maps && settings && opponents && !Ipx.Global_Num_Send());
	COOP_REQUIRE(campaign->Current && campaign->Current->CampaignType == coopNumber - 1 &&
		campaign->CampaignIndex == coopNumber - 1 && campaign->Current->CurrentMap == 0);
	COOP_REQUIRE(campaign->HouseChoices[2].Count() == entry->MapCount);
	COOP_REQUIRE(campaign->CampaignScenarioIndex() == Session.Options.ScenarioIndex && Session.Options.AIPlayers > 0);
	DebugString("TEST LAN cooperative start %s players %d ai %d\n", Scen->ScenarioName, Session.Players.Count(), Session.Options.AIPlayers);
	return true;
}

void CALLBACK Continue_Campaign(HWND, UINT, UINT_PTR, DWORD)
{
	const int id = WS_Top_Window_ID();
	if ((id != IDD_CAMPAIGN_SCORE && id != IDD_CAMPAIGN_END_SCORE) || !IsWindowVisible(WS_Top_Window())) return;
	const bool ending = id == IDD_CAMPAIGN_END_SCORE;
	if (ending ? endClicked : scoreClicked) return;
	if (!scoreReady) {
		scoreReady = GetTickCount();
		DebugString("TEST LAN score dialog %d stage %d\n", id, roundNumber);
	}
	if (GetTickCount() - scoreReady < (host ? 1300u : 1000u)) return;
	const bool final = roundNumber == campaign->Current->ItemCount;
	// On YR the last results page hides the next mission setup, leaving Exit.
	const int button = final && !ending && !Edition::IsRA2() ? IDC_CANCEL : IDC_CAMPAIGN_OK;
	auto control = GetDlgItem(WS_Top_Window(), button);
	if (!control || !IsWindowVisible(control) || !IsWindowEnabled(control)) return;
	const int difficulty = Edition::IsRA2() ? (coopNumber - 1) / 2 : coopNumber % DIFF_COUNT;
	if (ending) {
		scoreValid &= CampaignDifficulty == difficulty && CampaignScoreNumber == coopNumber;
	} else {
		scoreValid &= HasNextMission == !final && (!Edition::IsRA2() || CampaignScoreDifficulty == difficulty);
	}
	DebugString("TEST LAN score status %d next %d difficulty %d\n", id, int(HasNextMission),
		ending ? CampaignDifficulty : Edition::IsRA2() ? CampaignScoreDifficulty : Options.CampDifficulty);
	wchar_t filename[48];
	swprintf_s(filename, L"coop-%02d-%s.png", roundNumber, ending ? L"end" : L"score");
	GameTest::Capture(filename);
	if (GameTest::Post_Click_Control(button)) {
		DebugString("TEST LAN score click %d stage %d\n", id, roundNumber);
		(ending ? endClicked : scoreClicked) = true;
		scoreReady = 0;
	}
}

bool Check_Opponents(int index)
{
	CoopCampEntry *entry = nullptr;
	COOP_REQUIRE(CoopCampaignList.Get_Campaign(coopNumber - 1, &entry));
	const int spots = Edition::IsRA2() ? 2 : Scen->NumCoopHumanStartSpots;
	const int expected = (Edition::IsRA2() && roundNumber > 1
		? Session.Scenarios[index]->Get_Max_Players() : RandomMapWaypointCount(index)) - spots;
	COOP_REQUIRE(expected > 0 && expected == Session.Options.AIPlayers);
	const int difficulty = Edition::IsRA2() ? (!_stricmp(entry->AIName, "Hard") ? 0 :
		!_stricmp(entry->AIName, "Normal") ? 1 : 2) : 2 - coopNumber % DIFF_COUNT;
	const auto &ai = Session.Options.AISlots;
	auto *enemies = entry->Enemies[roundNumber - 1];
	int active = 0, computers = 0, humans = 0;
	for (int i = 0; i < MAX_PLAYERS; ++i) {
		if (ai.Countries[i] < 0) continue;
		++active;
		COOP_REQUIRE(ai.Difficulties[i] == difficulty && ai.Colors[i] >= 0 && ai.Colors[i] < MAX_PLAYERS);
		bool allowed = false;
		for (int n = 0; n < enemies->Count(); ++n) {
			const int country = Coop_House_From_Name((*enemies)[n]);
			if (country == LOBBY_RANDOM || country == ai.Countries[i]) allowed = true;
		}
		COOP_REQUIRE(allowed);
		if (Edition::IsRA2() && roundNumber > 1) {
			COOP_REQUIRE(campaign->HouseChoices[i][roundNumber - 1] == ai.Countries[i]);
			COOP_REQUIRE(campaign->ColorChoices[i][roundNumber - 1] == ai.Colors[i]);
		}
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		const auto *house = Houses[i];
		if (!house || !house->Class || house->Class->IsMultiplayPassive) continue;
		if (house->IsHuman) {
			++humans;
			continue;
		}
		++computers;
		bool matched = false;
		for (int slot = 0; slot < MAX_PLAYERS; ++slot) {
			if (ai.Countries[slot] == house->Class->HeapID && ai.Difficulties[slot] == house->Difficulty &&
				Session.Color_Index_To_Scheme(ai.Colors[slot]) == house->Scheme) matched = true;
		}
		COOP_REQUIRE(matched);
	}
	COOP_REQUIRE(active == expected && computers == expected && humans == 2);
	return true;
}

bool Check_Campaign_Progress(bool finished)
{
	const auto *live = campaign->Current;
	// YR's last campaign has just one mission and never writes a checkpoint.
	if (live->ItemCount == 1) return finished;
	CoopCampaignClass saved{};
	saved.Init_For_Players(host ? L"Host" : L"Guest", host ? L"Guest" : L"Host");
	char selection[_MAX_PATH];
	COOP_REQUIRE(saved.Has_Saved_Campaign(selection) && saved.Load_Saved_Campaign());
	// Each win advances the checkpoint. The final win leaves the last map playable.
	const int stage = finished ? roundNumber - 1 : roundNumber;
	bool valid = saved.CampaignType == coopNumber - 1 && saved.ItemCount == live->ItemCount &&
		saved.CurrentMap == stage && !_stricmp(selection, static_cast<const char *>(live->Items[stage]));
	for (int i = 0; valid && i < saved.ItemCount; ++i) {
		valid = !_stricmp(static_cast<const char *>(saved.Items[i]), static_cast<const char *>(live->Items[i]));
	}
	saved.Free_Maps();
	COOP_REQUIRE(valid);
	DebugString("TEST LAN checkpoint stage %d map %s\n", stage + 1, selection);
	return true;
}

bool Campaign_Frame(bool &finished)
{
	auto *current = campaign->Current;
	COOP_REQUIRE(current && PlayerPtr && Session.Type == GAME_IPX && Ipx.Num_Connections() == 1);
	COOP_REQUIRE(current->CurrentMap == roundNumber && current->CurrentMap < current->ItemCount);
	if (Frame % 15 == 0) {
		DebugString("TEST LAN coop frame %d:%d crc %08x houses %d units %d buildings %d\n",
			roundNumber + 1, Frame, GameCRC, Houses.Count(), Units.Count(), Buildings.Count());
	}
	if (Frame < 60) return true;
	const int index = campaign->CampaignScenarioIndex();
	COOP_REQUIRE(index >= 0 && Session.Options.ScenarioIndex == index);
	COOP_REQUIRE(!_stricmp(Scen->ScenarioName, Session.Scenarios[index]->Get_Filename()));
	COOP_REQUIRE(!_wcsicmp(PlayerPtr->UIName, host ? L"Host" : L"Guest"));
	COOP_REQUIRE(Options.GameSpeed == 4 && Session.Options.GameSpeed == 4);
	++roundNumber;
	DebugString("TEST LAN coop round %d of %d map %s ai %d limit %d speed %d\n", roundNumber,
		current->ItemCount, Scen->ScenarioName, Session.Options.AIPlayers, Session.Scenarios[index]->Get_Max_Players(), Options.GameSpeed);
	for (int i = 0; i < MAX_PLAYERS; ++i) {
		const auto &ai = Session.Options.AISlots;
		if (ai.Countries[i] >= 0) DebugString("TEST LAN coop slot %d country %d color %d difficulty %d\n",
			i, ai.Countries[i], ai.Colors[i], ai.Difficulties[i]);
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		auto *house = Houses[i];
		if (!house || !house->Class || house->Class->IsMultiplayPassive) continue;
		DebugString("TEST LAN coop house %d country %d human %d scheme %d difficulty %d\n",
			i, house->Class->HeapID, int(house->IsHuman), house->Scheme, int(house->Difficulty));
	}
	COOP_REQUIRE(Check_Opponents(index));
	char snapshot[48];
	sprintf_s(snapshot, "coop-%02d.txt", roundNumber);
	GameTest::Snapshot(snapshot);
	scoreClicked = endClicked = false;
	scoreValid = true;
	scoreReady = 0;
	const auto timer = SetTimer(MainWindow, 63017, 50, Continue_Campaign);
	COOP_REQUIRE(timer);
	// Exercise the real score screens and network rematch without playing out the scripted objectives.
	PlayerWins = true;
	finished = Main_Loop_End();
	KillTimer(MainWindow, timer);
	DebugString("TEST LAN round finished %d end %d index %d frame %d\n", roundNumber, int(finished), current->CurrentMap, Frame);
	COOP_REQUIRE(scoreClicked && scoreValid && current->CurrentMap == roundNumber);
	COOP_REQUIRE(finished == (roundNumber == current->ItemCount) && endClicked == finished);
	COOP_REQUIRE(Check_Campaign_Progress(finished));
	if (finished) {
		COOP_REQUIRE(campaign->CampaignScenarioIndex() == -1 && campaign->AccomplishmentCode() == (1 << (coopNumber - 1)));
		DebugString("TEST LAN campaign complete %d\n", roundNumber);
	}
	return true;
}
#undef COOP_REQUIRE
}

bool GameTest::Lan_Host() { return host; }

bool GameTest::Configure_Lan()
{
	LanLobby = std::strstr(GetCommandLineA(), "-test-lan-lobby") != nullptr;
	if (Skirmish == LanLobby || Save || Load || FullMovies || Menus || Logic || Focus) return false;
	host = std::strstr(GetCommandLineA(), "-test-lan-host") != nullptr;
	resume = std::strstr(GetCommandLineA(), "-test-lan-resume") != nullptr;
	if (const char *value = std::strstr(GetCommandLineA(), "-test-lan-coop=")) {
		coopNumber = std::atoi(value + std::strlen("-test-lan-coop="));
		if (resume || coopNumber < 1 || coopNumber > (Edition::IsRA2() ? 5 : 4)) return false;
	}
	if (LanLobby && (resume || coopNumber)) return false;
	if (host == (std::strstr(GetCommandLineA(), "-test-lan-guest") != nullptr)) return false;
	const char *number = std::strstr(GetCommandLineA(), "-test-port=");
	if (!number) return false;
	const long selected = std::strtol(number + std::strlen("-test-port="), nullptr, 10);
	if (selected < 1024 || selected > 65535) return false;
	port = static_cast<unsigned short>(selected);
	// Reuse the existing skirmish setup click path. The LAN test has its own
	// main loop and clears this menu flag before starting the scenario.
	Save = !LanLobby;
	DebugString("TEST LAN private desktop %d on port %d edition %s\n", int(host), int(port), Edition::Select("RA2", "YR"));
	return true;
}

bool Check_Player_Columns(HWND dialog, int kind);

namespace {
constexpr UINT_PTR LobbyTimer = 63018;
constexpr unsigned SharedLobbyID = 0x4c414e31;
bool lobbyValid = true;

// Only the guest loses focus. Use a real minimized window on its private
// desktop so WM_SIZE and the renderer follow the ordinary Windows path.
void Change_Focus(bool active, bool minimize)
{
	if (minimize) ShowWindow(MainWindow, active ? SW_RESTORE : SW_MINIMIZE);
	SendMessage(MainWindow, WM_ACTIVATEAPP, active, 0);
}

bool Background(bool minimized)
{
	return !GameInFocus && MainWindowMinimized == minimized && !!IsIconic(MainWindow) == minimized;
}

bool Foreground()
{
	return GameInFocus && !MainWindowMinimized && !IsIconic(MainWindow);
}

char acceptedMap[sizeof(Session.ScenarioFileName)];
unsigned int advertisedAt;
bool waitingForGame, waitingForMap;

bool Host_Advertised()
{
	return Session.Games.Count() == 2 && Session.Games[1]->Game.IsOpen && !wcscmp(Session.Games[1]->Name, L"Host");
}

// The owner-drawn controls can be clickable before the game paints them.
// Require a visible label in the actual frame before sending a mouse click.
bool Click_Lobby_Button(int id, wchar_t const *capture)
{
	HWND button = GetDlgItem(WS_Top_Window(), id);
	if (!button || !IsWindowEnabled(button) || !IsWindowVisible(button)) return false;
	RECT rect{};
	GetWindowRect(button, &rect);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&rect), 2);
	if (!VisibleSurface || VisibleSurface->Bytes_Per_Pixel() != sizeof(Pixel32) ||
		rect.left < 0 || rect.top < 0 || rect.right > VisibleSurface->Get_Width() ||
		rect.bottom > VisibleSurface->Get_Height()) return false;
	const auto *data = static_cast<const Pixel32 *>(VisibleSurface->Lock());
	if (!data) return false;
	const int stride = VisibleSurface->Stride() / int(sizeof(Pixel32));
	int pixels = 0;
	for (int y = rect.top; y < rect.bottom; ++y) {
		for (int x = rect.left; x < rect.right; ++x) {
			const Pixel32 color = data[y * stride + x];
			if ((color >> 16 & 255) > 190 && (color >> 8 & 255) > 190 && (color & 255) < 80) ++pixels;
		}
	}
	VisibleSurface->Unlock();
	if (pixels < 8) return false;
	const int kind = WS_Top_Window_ID();
	if (kind == IDD_MPLAYER_GAME_LIST || kind == IDD_MPLAYER_HOST || kind == IDD_MPLAYER_GUEST) {
		lobbyValid &= Check_Player_Columns(WS_Top_Window(), kind);
	}
	GameTest::Capture(capture);
	return GameTest::Post_Click_Control(id);
}

// The explicitly opened multiplayer Esc dialog calls Main_Loop itself.
// Its nested loop does not return to Lan_Complete until Resume is clicked.
constexpr UINT_PTR FocusTimer = 63019;
constexpr int LobbyStopFrame = 210;
int lostFrame, peerFrame;
DWORD started;
bool escapePosted, clicked, resumed;
int menuFrame = -1;

void CALLBACK Check_Menu(HWND, UINT, UINT_PTR, DWORD)
{
	if (clicked) return;
	if (GetTickCount() - started > 20000) {
		DebugString("TEST LAN focus timeout at frame %d menu %d\n", Frame, WS_Top_Window_ID());
		KillTimer(MainWindow, FocusTimer);
		if (WS_Top_Window_ID() == IDD_OPT_CTRL_MP) {
			// Unwind the dialog on failure. Only a real Resume click passes.
			PostMessage(WS_Top_Window(), WM_COMMAND, MAKEWPARAM(IDC_GOPTIONS_RESUME, BN_CLICKED), 0);
		}
		return;
	}
	if (WS_Top_Window_ID() != IDD_OPT_CTRL_MP) return;
	if (!Foreground() || SpecialDialog != SDLG_OPTIONS || Session.Suspended ||
		!Scen->ElapsedTimer.Is_Active() || Session.NumPlayers != 2 || Ipx.Num_Connections() != 1) return;
	if (menuFrame < 0) {
		menuFrame = Frame;
		peerFrame = TheirFrameSync[0].frame;
	}
	if (Frame - menuFrame < 24 || TheirFrameSync[0].frame - peerFrame < 12) return;
	if (!Click_Lobby_Button(IDC_GOPTIONS_RESUME, L"lobby-escape.png")) return;
	DebugString("TEST LAN focus manual frames %d %d peer %d %d\n",
		menuFrame, Frame, peerFrame, TheirFrameSync[0].frame);
	clicked = true;
	KillTimer(MainWindow, FocusTimer);
}

bool Check_Game_Focus()
{
	if (Session.Suspended || !Scen->ElapsedTimer.Is_Active() || SpecialDialog != SDLG_NONE || WS_Top_Window()) return false;
	if (host) {
		static int lastPeer;
		if (TheirFrameSync[0].frame > lastPeer) {
			lastPeer = TheirFrameSync[0].frame;
			DebugString("TEST LAN peer frame %d received %d\n", Frame, lastPeer);
		}
		return Foreground();
	}
	if (Frame == 50 || Frame == 80) {
		if (!Foreground()) return false;
		lostFrame = Frame;
		peerFrame = TheirFrameSync[0].frame;
		Change_Focus(false, Frame == 80);
	}
	if (lostFrame) {
		const bool minimized = lostFrame == 80;
		if (!Background(minimized) || SpecialDialog != SDLG_NONE || WS_Top_Window()) return false;
		if (Frame - lostFrame < 24) return true;
		DebugString("TEST LAN focus %s frames %d %d peer %d %d\n",
			minimized ? "minimized" : "inactive", lostFrame, Frame, peerFrame, TheirFrameSync[0].frame);
		Change_Focus(true, minimized);
		lostFrame = 0;
	}
	if (!Foreground() || SpecialDialog != SDLG_NONE || WS_Top_Window()) return false;
	if (Frame == 150) {
		started = GetTickCount();
		escapePosted = SetTimer(MainWindow, FocusTimer, 20, Check_Menu) &&
			PostMessage(MainWindow, WM_KEYDOWN, VK_ESCAPE, 0x00010001) &&
			PostMessage(MainWindow, WM_KEYUP, VK_ESCAPE, LPARAM(0xc0010001u));
		return escapePosted;
	}
	if (clicked && !resumed) {
		DebugString("TEST LAN focus resumed at frame %d\n", Frame);
		resumed = true;
	}
	return Frame < LobbyStopFrame || (escapePosted && resumed);
}

int lobbyMap = -1;
int guestCountry = -1;
int acceptCount;

void CALLBACK Drive_Lobby(HWND, UINT, UINT_PTR, DWORD)
{
	static int previous;
	static DWORD since;
	static bool named, rejoined, selected;
	auto dialog = WS_Top_Window();
	const int id = WS_Top_Window_ID();
	if (waitingForGame || waitingForMap) {
		if (!Background(waitingForGame) || SpecialDialog != SDLG_NONE ||
				id != (waitingForGame ? IDD_MPLAYER_GAME_LIST : IDD_MPLAYER_GUEST)) {
			lobbyValid = false;
		} else if (waitingForGame ? (!Host_Advertised() || Session.Games[1]->Game.LastTime == advertisedAt) :
				!std::strcmp(acceptedMap, Session.ScenarioFileName)) {
			return;
		}
		Change_Focus(true, waitingForGame);
		if (!Foreground() || WS_Top_Window() != dialog) lobbyValid = false;
		DebugString("TEST LAN focus received %s in background\n", waitingForGame ? "host" : "map");
		waitingForGame = waitingForMap = false;
		since = GetTickCount();
		return;
	}
	if (!dialog || !IsWindowVisible(dialog) || !IsWindowEnabled(dialog)) return;
	if (id != previous) {
		previous = id;
		since = GetTickCount();
		return;
	}
	if (GetTickCount() - since < 800) return;
	since = GetTickCount();
	if (id == IDD_MPLAYER_GAME_LIST) {
		if (!named) {
			HWND edit = GetDlgItem(dialog, IDC_YOURNAME);
			SendMessage(edit, OD_SETTEXTW, 0, (LPARAM)(host ? L"Host" : L"Guest"));
			SendMessage(dialog, WM_COMMAND, MAKEWPARAM(IDC_YOURNAME, EN_CHANGE), (LPARAM)edit);
			named = true;
			if (!host) {
				// The handle can already be saved from a previous run. In that
				// case require a fresh update to any existing room advertisement.
				advertisedAt = Host_Advertised() ? Session.Games[1]->Game.LastTime : 0;
				waitingForGame = true;
				Change_Focus(false, true);
			}
			return;
		}
		if (host) {
			// Wait for a fresh announcement as well as initial discovery.
			// The minimized guest must still send its periodic lobby traffic.
			static unsigned int guestSeen;
			if (Session.Chat.Count() != 2 || wcscmp(Session.Chat[1]->Name, L"Guest")) return;
			if (!guestSeen) guestSeen = Session.Chat[1]->Chat.LastTime;
			if (guestSeen == Session.Chat[1]->Chat.LastTime) return;
		} else {
			if (!Host_Advertised()) return;
			HWND list = GetDlgItem(dialog, IDC_GAMELIST);
			if (SendMessage(list, LB_GETCURSEL, 0, 0) != 1) {
				SendMessage(list, LB_SETCURSEL, 1, 0);
				return;
			}
		}
		Click_Lobby_Button(host ? IDC_MPLAYER_NEW : IDC_MPLAYER_JOIN, L"lobby-list.png");
	} else if (host && id == IDD_MPLAYER_HOST) {
		if (Session.Players.Count() != 2 || !Session.Players[1]->Slot.Status) return;
		if (lobbyMap < 0) {
			if (Click_Lobby_Button(IDC_MULTIMAP, L"lobby-before.png")) lobbyMap = Session.Options.ScenarioIndex;
		} else if (lobbyMap != Session.Options.ScenarioIndex) {
			Click_Lobby_Button(IDC_GO, L"lobby-room.png");
		}
	} else if (host && id == IDD_CHOOSE_MAP) {
		if (!selected) {
			HWND list = GetDlgItem(dialog, IDC_SELECTMAP_LIST);
			SendMessage(list, LB_SETCURSEL, SendMessage(list, LB_GETCURSEL, 0, 0) == 0 ? 1 : 0, 0);
			selected = true;
			return;
		}
		Click_Lobby_Button(IDC_USE_MAP, L"lobby-map.png");
	} else if (!host && id == IDD_MPLAYER_GUEST) {
		if (!rejoined) {
			rejoined = Click_Lobby_Button(IDCANCEL, L"lobby-first.png");
		} else if (guestCountry < 0) {
			HWND combo = GetDlgItem(dialog, IDC_SIDE2);
			if (!combo || !IsWindowEnabled(combo) || SendMessage(combo, CB_GETCOUNT, 0, 0) < 5 || !Session.Players.Count()) return;
			const int original = Session.Players[0]->Get_Country();
			SendMessage(combo, CB_SETCURSEL, SendMessage(combo, CB_GETCURSEL, 0, 0) == 3 ? 4 : 3, 0);
			SendMessage(dialog, WM_COMMAND, MAKEWPARAM(IDC_SIDE2, CBN_SELCHANGE), (LPARAM)combo);
			if (original != Session.Players[0]->Get_Country()) guestCountry = Session.Players[0]->Get_Country();
		} else if (acceptCount == 1 && !std::strcmp(acceptedMap, Session.ScenarioFileName)) {
			waitingForMap = true;
			Change_Focus(false, false);
		} else if (Click_Lobby_Button(IDC_ACCEPT, acceptCount ? L"lobby-room.png" : L"lobby-before.png")) {
			// Only the host changes its list index. Guests receive the map filename.
			std::strcpy(acceptedMap, Session.ScenarioFileName);
			++acceptCount;
		}
	}
}
}

bool GameTest::Open_Lan_Lobby()
{
	// Reproduce simultaneous startups with the same legacy session ID.
	// Each party must still discover the other by its UDP endpoint.
	Session.UniqueID = SharedLobbyID;
	DebugString("TEST LAN shared lobby ID %08x\n", Session.UniqueID);
	// A random crate can legitimately block a starting construction yard.
	// Check that the host's setting wins over the guest's local preference.
	ConfigINI.Put_Bool("LAN", "CratesAppear", !host);
	Options.DestNet[0] = 0;
	Ipx.Set_Socket(port);
	return SetTimer(MainWindow, LobbyTimer, 200, Drive_Lobby) && Click_Control(IDC_NETWORK);
}

bool GameTest::Prepare_Lan()
{
	Save = false;
	if (LanLobby) {
		KillTimer(MainWindow, LobbyTimer);
		if (!lobbyValid || Session.Type != GAME_IPX || Session.Players.Count() != 2 ||
			Session.UniqueID != SharedLobbyID) return false;
		if (Session.Options.Goodies) {
			DebugString("TEST LAN expected the host to disable random crates\n");
			return false;
		}
		if (host) {
			if (lobbyMap < 0 || lobbyMap == Session.Options.ScenarioIndex) return false;
			guestCountry = Session.Players[1]->Get_Country();
		} else if (acceptCount != 2 || guestCountry != Session.Players[0]->Get_Country()) {
			DebugString("TEST LAN guest country %d expected %d accepts %d\n",
				Session.Players[0]->Get_Country(), guestCountry, acceptCount);
			return false;
		}
		DebugString("TEST LAN joined through lobby after map change: %s guest country %d\n", Scen->ScenarioName, guestCountry);
		return true;
	}
	if (Session.Type != GAME_SKIRMISH || Session.Players.Count() != 1 || !Session.MPGameMode || PacketTransport) {
		DebugString("TEST LAN invalid setup players %d mode %p transport %p\n",
			Session.Players.Count(), Session.MPGameMode, PacketTransport);
		return false;
	}
	DebugString("TEST LAN map %s\n", Scen->ScenarioName);
	Set_Address_Protocol(PROTOCOL_IPX);
	Session.Type = GAME_IPX;
	Session.ViaPacketRouter = false;
	Session.IsBridge = false;
	Session.NetStealth = false;
	Session.NetOpen = true;
	// Exercise the explicit peer path on reload, even if the original
	// installation has a custom LAN setting. Both paths are loopback-only.
	std::strcpy(Options.DestNet, resume ? (host ? "127.0.0.2" : "127.0.0.1") : "");
	Ipx.Set_Socket(port);
	PacketTransport = new IPXInterfaceClass;
	if (!PacketTransport->Init() || !Net2Init_Network()) return false;
	Ipx.Set_Timing(4, unsigned(-1), 1200);
	Session.Options.AIPlayers = 0;
	Session.Options.GameSpeed = 4;
	Session.Options.UnitCount = 3;
	Session.Options.Credits = 10000;
	Session.Options.Goodies = false;
	Session.Options.Bases = true;
	Session.LocalSlot = host ? 0 : 1;
	std::strcpy(Session.Handle, host ? "Host" : "Guest");
	std::wcscpy(Session.GameName, L"Host");
	std::wcscpy(Session.MasterPlayerName, L"Host");
	auto *local = Session.Players[0];
	auto *peer = new NodeNameType{};
	Session.Players.Add(peer);
	for (int slot = 0; slot < 2; ++slot) {
		auto *player = slot == Session.LocalSlot ? local : peer;
		*player = NodeNameType{};
		std::wcscpy(player->Name, slot ? L"Guest" : L"Host");
		player->Set_Country(slot ? 6 : 0);
		player->Set_Color(slot);
		player->Set_Start(slot);
		player->Set_Team(-1);
		if (player->Get_Start() != (Edition::IsRA2() ? LOBBY_RANDOM : slot) ||
			player->Get_Team() != (Edition::IsRA2() ? LOBBY_RANDOM : -1)) return false;
		player->Slot.Time = -1;
		player->Slot.Status = 1;
		player->Slot.ModeTeamIndex = 0;
		Session.Slots[slot] = player;
	}
	NetNumType network{};
	NetNodeType node{};
	std::memcpy(node, PacketTransport->Get_Local_Address(0), 4);
	const auto udp = htons(port);
	std::memcpy(node + 4, &udp, 2);
	local->Address.Set_Address(network, node, 0);
	if (!Handshake(*local, *peer)) return false;
	DebugString("TEST LAN joined\n");
	Session.HostAddress = Session.Slots[0]->Address;
	Seed = 2941701;
	if (coopNumber && !Start_Campaign()) return false;
	Session.House = local->Get_Country();
	Session.PrefColor = local->Get_Color();
	Session.Start = local->Get_Start();
	Session.Team = local->Get_Team();
	Session.NetOpen = false;
	PregameSetup();
	Session.FrameSendRate = 5;
	Session.MaxAhead = NETWORK_MIN_MAX_AHEAD * Session.FrameSendRate;
	Session.LatencyFudge = 0;
	Session.PrecalcMaxAhead = Session.PrecalcDesiredFrameRate = 0;
	if (resume) {
		// Both peers must pick up the saved speed even with different local defaults.
		Options.GameSpeed = host ? 1 : 3;
		// Sent on 5, confirmed on 15, the last possible order from 15
		// executes on 25. The saved frame is the next simulation step.
		if (!Load_Game(NET_SAVE_FILE_NAME) || Session.Type != GAME_IPX || Frame != 26 ||
			Options.GameSpeed != 4 ||
			!PlayerPtr || PlayerPtr->HeapID != Session.LocalSlot) {
			DebugString("TEST LAN load failed at frame %d\n", Frame);
			return false;
		}
		// Tickets, addresses and ports are negotiated anew. Reattach the
		// lobby slots to their original houses and use the normal CRC barrier.
		for (int slot = 0; slot < 2; ++slot) {
			auto *player = Session.Slots[slot];
			if (!player || slot >= Houses.Count() || !Houses[slot] ||
					_wcsicmp(player->Name, Houses[slot]->UIName)) {
				DebugString("TEST LAN loaded player mismatch at slot %d\n", slot);
				return false;
			}
			player->Player.ID = slot;
		}
		Session.LoadGame = true;
		Session.EmergencySave = false;
		DebugString("TEST LAN loaded at frame %d\n", Frame);
	}
	return true;
}

static bool Finish_Lan()
{
	auto *ready = std::fopen("synchronized", "w");
	if (!ready) return true;
	std::fclose(ready);
	const DWORD start = GetTickCount();
	while (GetTickCount() - start < 20000) {
		if (!Ipx.Service()) return true;
		if (GetFileAttributesA("exit") != INVALID_FILE_ATTRIBUTES) {
			DebugString("TEST LAN synchronized\n");
			break;
		}
		Sleep(5);
	}
	return true;
}

bool GameTest::Lan_Complete()
{
	if (coopNumber) {
		bool finished = false;
		if (!Campaign_Frame(finished)) return true;
		return finished && Finish_Lan();
	}
	if (Session.Type != GAME_IPX || Session.NumPlayers != 2 || Ipx.Num_Connections() != 1 ||
		!PlayerPtr || (!LanLobby && PlayerPtr->HeapID != (host ? 0 : 1))) {
		DebugString("TEST LAN bad session at frame %d\n", Frame);
		return true;
	}
	if (LanLobby && !Check_Game_Focus()) {
		DebugString("TEST LAN focus failed at frame %d active %d iconic %d menu %d\n",
			Frame, int(GameInFocus), int(IsIconic(MainWindow)), WS_Top_Window_ID());
		return true;
	}
	if (Frame % 15 == 0 && (!LanLobby || Frame <= StopFrame)) {
		DebugString("TEST LAN frame %d crc %08x houses %d units %d buildings %d\n",
			Frame, GameCRC, Houses.Count(), Units.Count(), Buildings.Count());
	}
	static bool first = true;
	static bool captured = false;
	if (first) {
		first = false;
		const int width = Map.PlayRect.Width, height = Map.PlayRect.Height;
		if (!Map.Excluded_Shroud_Cell(Cell(7, width + 5)) ||
			!Map.Excluded_Shroud_Cell(Cell(13, width + 11)) ||
			!Map.Excluded_Shroud_Cell(Cell(height + 13, width + height - 15)) ||
			Map.Excluded_Shroud_Cell(Cell(8, width + 5))) {
			DebugString("TEST LAN unexpected shroud exclusions\n");
			return true;
		}
		DebugString("TEST LAN shroud exclusions checked\n");
		GameTest::Snapshot("initial.txt");
	}
	if (!LanLobby && !resume && host && Frame == 5) {
		if (!OutList.Add(EventClass(PlayerPtr->HeapID, EventClass::SAVEGAME))) return true;
		DebugString("TEST LAN queued save\n");
	}
	if (!LanLobby && !resume && !captured && save::Path(NET_SAVE_FILE_NAME).Available()) {
		captured = true;
		GameTest::Snapshot("saved.txt");
		DebugString("TEST LAN saved at frame %d\n", Frame);
	}
	// Exercise both directions. This order is already in flight when
	// SAVEGAME executes. The other player gives a new order after reload.
	const bool early = host == Edition::IsRA2();
	const int deployFrame = LanLobby ? (host ? 25 : 45) : early ? (host ? 10 : 15) : 45;
	if (Frame == deployFrame) {
		for (int i = 0; i < Units.Count(); ++i) {
			auto *unit = Units[i];
			if (unit->House != PlayerPtr || !unit->Class->DeploysInto || unit->IsInLimbo) continue;
			if (LanLobby) {
				// Reproduce the blocked corner from Blood Feud, without
				// consuming random numbers or leaving an overlay on the map.
				const Cell center = unit->PositionCell;
				const Cell corner = unit->Deployment_Origin(center);
				if (!Rule->WoodCrateImg || !unit->Can_Deploy_At(center) || Map[corner].Overlay != OVERLAY_NONE) {
					DebugString("TEST LAN invalid starting deployment at %d,%d\n", center.X, center.Y);
					return true;
				}
				Map[corner].Overlay = Rule->WoodCrateImg->HeapID;
				const bool blocked = !unit->Can_Deploy_At(center);
				Map[corner].Overlay = OVERLAY_NONE;
				if (!blocked || !unit->Can_Deploy_At(center)) return true;
				DebugString("TEST LAN crate blocks the yard at %d,%d until cleared\n", corner.X, corner.Y);
			}
			if (!OutList.Add(EventClass(PlayerPtr->HeapID, EventClass::DEPLOY, TargetClass(unit)))) return true;
			DebugString("TEST LAN queued deployment %d at frame %d\n", unit->Fetch_ID(), Frame);
			break;
		}
	}
	if (Frame < (LanLobby ? LobbyStopFrame : StopFrame)) return false;
	if (LanLobby) {
		if (Frame != LobbyStopFrame) return true;
		// queue.cpp clears frame zero during the initial handshake. The ring
		// retains all subsequent CRCs, including frames spent in modal dialogs.
		static_assert(LobbyStopFrame <= ARRAY_SIZE(CRC));
		for (int i = 1; i < Frame; ++i) DebugString("TEST LAN crc %d %08x\n", i, CRC[i]);
	}
	GameTest::Snapshot("final.txt");
	GameTest::Capture(L"final.png");
	return Finish_Lan();
}
