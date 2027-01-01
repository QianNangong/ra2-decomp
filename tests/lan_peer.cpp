// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#include "always.h"
#include "geometry.h"
#include "globals.h"
#include "goptions.h"
#include "ipxmgr.h"
#include "wspipx.h"
#include "lanpacket.h"
#include "lanconfig.h"
#include "lansession.h"
#include "netdlg.h"
#include "netdlg2.h"
#include "netframe.h"
#include "queue.h"
#include "ftimer.h"
#include "_timer.h"
#include "stimer.h"
#include "mplayer.h"
#include "drive.h"
#include "unit.h"
#include "unittype.h"
#include "rules.h"
#include "_rules.h"
#include "scenario.h"
#include "savearchive.h"
#include "savepath.h"
#include "houstype.h"
#include "lobby_edition.h"
#include "multiplayer.h"
#include "mpcoop.h"
#include "coopmaps.hh"
#include "mixfile.h"
#include "wolopt.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(test) do { if (!(test)) { \
	std::fprintf(stderr, "LAN check failed at line %d: %s\n", __LINE__, #test); \
	std::exit(1); \
} } while (false)

int __fastcall Execute_DoList(int, HousesType, ConnManClass *, CDTimerClass<FrameTimerClass> *, FrameSyncStruct *);
void __fastcall Clean_DoList(ConnManClass *);
extern unsigned int GameCRC, CRC[256];
void Init_Game_Modes(void);
void Free_Game_Modes(void);
int Game_Mode_Total(void);
bool DecodePubGameopt(char *options, char *name);
extern int CurGame;
extern JoinStateType JoinState;
void Net2ServiceGameList();
int __fastcall Net2GetAccept(char *who);
int __fastcall Start_Combo_Data(HWND, int, int);
int __fastcall Team_Combo_Data(HWND, int, int);
extern DynamicVectorClass<MixFileClass *> ExpandYROMix;

namespace {
constexpr int Rules = 100, Art = 125, AI = 77;

void Option_Checks(MultiplayerGameMode *mode, const char *filename)
{
	Session.MPGameMode = mode;
	Session.Options.MPModeIndex = mode->MPModeIndex;
	Session.ScenarioMaxPlayers = MAX_PLAYERS;
	Session.ScenarioFileLength = 100;
	Session.ScenarioIsOfficial = false;
	strcpy_s(Session.ScenarioFileName, filename);
	strcpy_s(Session.ScenarioDigest, "58xQFrhZD2E6sDgEOeJa2nA+34M=");
	wcscpy_s(Session.Options.ScenarioDescription, L"Map 123456789012345678901234567890123456789");
	Session.Options.Credits = 10000;
	Session.Options.UnitCount = 8;
	Session.Options.ShortGame = true;
	Session.Options.SWAllowed = false;
	Session.Options.BuildOffAlly = true;
	Session.Options.MCVRedeploy = false;
	Session.Options.Goodies = true;
	Options.CampDifficulty = DIFF_HARD;
	NodeNameType players[MAX_PLAYERS]{};
	for (int i = 0; i < MAX_PLAYERS; ++i) {
		swprintf_s(players[i].Name, L"Player%05d", i);
		players[i].Set_Country(i == 0 ? COUNTRY_RUSSIA : LOBBY_RANDOM);
		players[i].Set_Color(i);
		players[i].Set_Start(i);
		players[i].Set_Team(i % 4);
		Session.Slots[i] = &players[i];
		Session.Players.Add(&players[i]);
	}
	strcpy_s(Session.Handle, "Player00000");
	wcscpy_s(Session.GameName, L"Host");
	memset(&Session.Options.AISlots, -1, sizeof(Session.Options.AISlots));
	GlobalPacketType packet{};
	packet.Options.Color = 123;
	Net2EncodeGameopt(packet.Options.Buf);
	CHECK(packet.Options.Color == 123 && strlen(packet.Options.Buf) < sizeof(packet.Options.Buf));
	CHECK(strstr(packet.Options.Buf, "Player00007") && strstr(packet.Options.Buf, ":@:"));
	// The last slot can contain the only AI in a nearly full room.
	Session.Players.Delete_Index(MAX_PLAYERS - 1);
	Session.Options.AISlots.Countries[MAX_PLAYERS - 1] = COUNTRY_RUSSIA;
	Session.Options.AISlots.Difficulties[MAX_PLAYERS - 1] = 2;
	Net2EncodeGameopt(packet.Options.Buf);
	CHECK(strstr(packet.Options.Buf, ":@:-,-,-,-,-,-,-,2,"));
	memset(&Session.Options.AISlots, -1, sizeof(Session.Options.AISlots));
	while (Session.Players.Count() > 1) Session.Players.Delete_Index(1);
	auto &ai = Session.Options.AISlots;
	ai.Countries[2] = COUNTRY_KOREA;
	ai.Difficulties[2] = 1;
	ai.Colors[2] = 3;
	ai.Starts[2] = 5;
	ai.Allies[2] = 3;
	Net2EncodeGameopt(packet.Options.Buf);
	Session.Options.Credits = 0;
	Session.Options.UnitCount = 0;
	Session.Options.Goodies = false;
	players[0].Set_Country(COUNTRY_FRANCE);
	players[0].Set_Color(LOBBY_RANDOM);
	players[0].Set_Start(4);
	players[0].Set_Team(1);
	memset(&ai, -1, sizeof(ai));
	char host[] = "Host";
	DecodePubGameopt(packet.Options.Buf, Session.Handle);
	CHECK(Session.Options.Credits == 0 && Session.Options.UnitCount == 0);
	DecodePubGameopt(packet.Options.Buf, host);
	CHECK(Session.Options.Credits == 10000 && Session.Options.UnitCount == 8 && Session.Options.Goodies);
	CHECK(players[0].Get_Country() == COUNTRY_RUSSIA && players[0].Get_Color() == 0);
	CHECK(players[0].Get_Start() == (Edition::IsRA2() ? LOBBY_RANDOM : 0));
	CHECK(players[0].Get_Team() == (Edition::IsRA2() ? LOBBY_RANDOM : 0));
	CHECK(Session.Options.AIPlayers == 1 && ai.Difficulties[2] == 1 && ai.Countries[2] == COUNTRY_KOREA);
	CHECK(ai.Starts[2] == (Edition::IsRA2() ? LOBBY_RANDOM : 5));
	CHECK(ai.Allies[2] == (Edition::IsRA2() ? -1 : 3));
	char accept[] = "A1";
	DecodePubGameopt(accept, Session.Handle);
	CHECK(Net2GetAccept(nullptr) == 1);
	DecodePubGameopt(packet.Options.Buf, host);
	CHECK(Net2GetAccept(nullptr) == 1);
	ai.Difficulties[2] = 2;
	DecodePubGameopt(packet.Options.Buf, host);
	CHECK(Net2GetAccept(nullptr) == 0);
	Session.ScenarioDigest[0] = 0;
	Net2EncodeGameopt(packet.Options.Buf);
	CHECK(strstr(packet.Options.Buf, ",No Digest:Player00000,"));
	wcscpy_s(players[0].Name, L"A:@%2C");
	strcpy_s(Session.ScenarioFileName, Edition::Select("Map, 20%.MPR", "Map, 20%.YRM"));
	strcpy_s(Session.ScenarioDigest, "No Digest");
	Net2EncodeGameopt(packet.Options.Buf);
	CHECK(strstr(packet.Options.Buf, "Map%2C 20%25.") && strstr(packet.Options.Buf, "A%3A%40%252C"));
	players[0].Set_Country(COUNTRY_FRANCE);
	DecodePubGameopt(packet.Options.Buf, host);
	CHECK(players[0].Get_Country() == COUNTRY_RUSSIA && strstr(Session.ScenarioFileName, "Map, 20%."));
	Session.ScenarioFileName[0] = 0;
	Net2EncodeGameopt(packet.Options.Buf);
	CHECK(!packet.Options.Buf[0]);
	Session.Players.Clear();
	memset(Session.Slots, 0, sizeof(Session.Slots));
	Session.MPGameMode = nullptr;
}

void Discovery_Checks()
{
	CHECK(JoinState == JOIN_NOTHING && Session.Games.Count() == 0);
	for (int i = 0; i < 5; ++i) {
		auto *room = new NodeNameType{};
		swprintf_s(room->Name, L"Game%d", i);
		room->Game.LastTime = TickCount - (i == 3 ? 0 : 6 * TIMER_SECOND);
		Session.Games.Add(room);
	}
	CurGame = 3;
	wcscpy_s(Session.GameName, Session.Games[CurGame]->Name);
	Net2ServiceGameList();
	CHECK(Session.Games.Count() == 2 && CurGame == 1 && !wcscmp(Session.Games[CurGame]->Name, L"Game3"));
	Session.Games[CurGame]->Game.LastTime = TickCount - 6 * TIMER_SECOND;
	JoinState = JOIN_CONFIRMED;
	Net2ServiceGameList();
	CHECK(Session.Games.Count() == 2 && CurGame == 1);
	JoinState = JOIN_NOTHING;
	Net2ServiceGameList();
	CHECK(Session.Games.Count() == 1 && CurGame == 0 && !Session.GameName[0]);
	Clear_Vector(&Session.Games);
}

void Map_Checks()
{
	const bool ra2 = Edition::IsRA2();
	const char *suffix = Edition::Select("Custom.MPR", "Custom.YRM");
	CHECK(Lobby::IsCustomMap(suffix));
	CHECK(Lobby::IsOtherEditionMap(Edition::Select("custom.yrm", "custom.mpr")));
	CHECK(!Lobby::IsOtherEditionMap("Both.Map"));
	for (int round = 0; round < 2; ++round) {
		Init_Game_Modes();
		CHECK(Game_Mode_Total() == 6);
		auto *man = MultiplayerGameMode::Get(42);
		auto *siege = MultiplayerGameMode::Get(47);
		auto *unholy = MultiplayerGameMode::Get(64);
		auto *freeforall = MultiplayerGameMode::Get(82);
		CHECK(man && !man->AreAIPlayersAllowed() && man->AreRandomMapsAllowed());
		CHECK(siege && !siege->AreAIPlayersAllowed() && !siege->AreRandomMapsAllowed());
		CHECK(unholy && !unholy->AreAIPlayersAllowed() && unholy->AreRandomMapsAllowed());
		Session.Options.Bases = false;
		CHECK(unholy->ApplyModeDefaults() && Session.Options.Bases);
		CHECK(freeforall && freeforall->AreAIPlayersAllowed() && freeforall->AreRandomMapsAllowed());
		CHECK(!MultiplayerGameMode::Get(ra2 ? 22 : 11));
		MultiplayerGameMode *mode = MultiplayerGameMode::Get(ra2 ? 11 : 22);
		CHECK(mode && mode->AreAIPlayersAllowed());
		CHECK(mode->AreRandomMapsAllowed() == ra2);
		CHECK(!stricmp(mode->INIFilename.get(), Edition::Select("Battle.ini", "BattleMD.ini")));
		CHECK(mode->IsCountryAllowed(COUNTRY_RUSSIA));
		CHECK(mode->IsCountryAllowed(COUNTRY_YURI) == !ra2);
		CHECK(mode->IsCountryAllowed(LOBBY_RANDOM) && mode->IsCountryAllowed(LOBBY_OBSERVER));
		Session.Read_Scenario_Descriptions();
		CHECK(ExpandYROMix.Count() == 1);
		CHECK(Session.Scenarios.Count() == (ra2 ? 9 : 13));
		auto find = [](char const *name) -> MultiMission * {
			for (int i = 0; i < Session.Scenarios.Count(); ++i) {
				if (!stricmp(name, Session.Scenarios[i]->Get_Filename())) return Session.Scenarios[i];
			}
			std::fprintf(stderr, "Missing lobby map %s\n", name);
			std::exit(1);
		};
		CHECK(find(Edition::Select("Retail.MAP", "RetailMD.MAP"))->Get_Official());
		for (const char *theater : {"TEMPERATE", "SNOW", "URBAN", "DESERT", "NEWURBAN", "LUNAR", "UNKNOWN"}) {
			char name[32];
			sprintf_s(name, "%s.%s", theater, Edition::Select("MPR", "YRM"));
			const bool common = !strcmp(theater, "TEMPERATE") || !strcmp(theater, "SNOW") || !strcmp(theater, "URBAN");
			bool listed = false;
			for (int i = 0; i < Session.Scenarios.Count(); ++i)
				if (!stricmp(name, Session.Scenarios[i]->Get_Filename())) listed = true;
			CHECK(listed == (common || (!ra2 && strcmp(theater, "UNKNOWN") != 0)));
		}
		CHECK(find("First.MAP") && find("Second.MAP"));
		if (!ra2) CHECK(find("Sand.MAP"));
		for (int i = 0; i < Session.Scenarios.Count(); ++i) {
			const char *filename = Session.Scenarios[i]->Get_Filename();
			CHECK(stricmp(filename, "UnknownMap.MAP") && (!ra2 || stricmp(filename, "Sand.MAP")));
		}
		auto *pack = find(Edition::Select("Pack.MAP", "PackMD.MAP"));
		CHECK(!wcscmp(pack->Description(), ra2 ? L"RA2 (2-6)" : L"YR (2-6)"));
		auto *custom = find(suffix);
		CHECK(!custom->Get_Official());
		CHECK(!strcmp(custom->Get_Digest(), Edition::Select("RA2-DIGEST", "YR-DIGEST")));
		CHECK(custom->Supports_Game_Mode(mode->MapFilter));
		auto *plain = find(Edition::Select("Plain.MPR", "Plain.YRM"));
		CHECK(!strcmp(plain->Get_Digest(), "No Digest"));
		Wstring standard("standard");
		CHECK(plain->Supports_Game_Mode(standard) && !plain->Supports_Game_Mode(mode->MapFilter));
		auto *coop = dynamic_cast<MPCooperative *>(MultiplayerGameMode::Get(33));
		CHECK(coop && !coop->AreAIPlayersAllowed() && !coop->AreRandomMapsAllowed());
		CoopCampEntry *entry = nullptr;
		CHECK(CoopCampaignList.Get_Campaign(0, &entry));
		CHECK(entry->Map_Variant(0, "TESTa.MAP") == 0 && entry->Map_Variant(1, "NextC") == 2);
		CHECK(entry->Map_Variant(0, "TestAExtra.MAP") < 0 && entry->Map_Variant(1, "TestA") < 0);
		CHECK(entry->Map_Variant(0, "TestA.MPR") < 0 && entry->Map_Variant(2, "NextA") < 0);
		Options.CampDifficulty = DIFF_NORMAL;
		CHECK(MPCooperative::ScoreDifficulty(0) == (ra2 ? DIFF_EASY : DIFF_NORMAL));
		CHECK(MPCooperative::ScoreDifficulty(1) == (ra2 ? DIFF_EASY : DIFF_NORMAL));
		CHECK(MPCooperative::ScoreDifficulty(2) == DIFF_NORMAL && MPCooperative::ScoreDifficulty(3) == DIFF_NORMAL);
		CHECK(MPCooperative::ScoreDifficulty(4) == (ra2 ? DIFF_HARD : DIFF_NORMAL));
		CoopCampaignClass campaign{};
		campaign.Init_Empty();
		CHECK(campaign.Load_Campaign(0) && campaign.CurrentMap == 0 && campaign.ItemCount == 2);
		campaign.CurrentMap = 1;
		CHECK(campaign.Load_Campaign(0) && campaign.CurrentMap == 0);
		auto *previous = coop->Current;
		coop->Current = &campaign;
		campaign.CurrentMap = 1;
		CHECK(coop->CampaignScenarioIndex() == -1);
		strcpy_s(static_cast<char *>(campaign.Items[1]), _MAX_PATH, "sEcOnD");
		const int next = coop->CampaignScenarioIndex();
		CHECK(next >= 0 && Session.Scenarios[next] == find("Second.MAP") && !coop->AccomplishmentCode());
		campaign.CurrentMap = campaign.ItemCount;
		CHECK(coop->CampaignScenarioIndex() == -1 && coop->AccomplishmentCode() == 1);
		DynamicVectorClass<int> picks;
		picks.Add(1);
		CHECK(!coop->SetCampaignInfo(0, picks, "Host", "Guest"));
		CHECK(campaign.CurrentMap == campaign.ItemCount);
		picks.Add(2);
		CHECK(coop->SetCampaignInfo(0, picks, "Host", "Guest"));
		CHECK(!strcmp(static_cast<const char *>(campaign.Items[0]), "TestB"));
		CHECK(!strcmp(static_cast<const char *>(campaign.Items[1]), "NextC"));
		wcscpy_s(Session.GameName, L"Host");
		char host[] = "Host";
		char message[] = "C0,0,1,900,1,2,3,4,5,6,7,8,0,1,-1,Host,Guest";
		DecodePubGameopt(message, host);
		CHECK(campaign.CurrentMap == 1 && campaign.Time == 900);
		CHECK(!strcmp(campaign.Name, "Guest") && !strcmp(campaign.Map, "Host"));
		CHECK(campaign.Score[0] == 8 && campaign.Score[1] == 4);
		CHECK(!strcmp(static_cast<const char *>(campaign.Items[1]), "NextB"));
		char bad_options[] = "C0,0,2,100,1,2,3,4,5,6,7,8,1,1,-1,Host,Guest";
		DecodePubGameopt(bad_options, host);
		CHECK(campaign.CurrentMap == 1 && campaign.Time == 900 && campaign.Score[0] == 8);
		// A six-player packet has four AI slots. The next stage uses different
		// countries and colors, and slots left by a larger map must be removed.
		char choices[] = "C1,2,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,0,0,1,1,8,6,7,5,6,4,5,3,4,2,3,7";
		DecodePubGameopt(choices, host);
		CHECK(coop->HouseChoices[2].Count() == 2 && coop->HouseChoices[2][1] == COUNTRY_RUSSIA);
		char incomplete[] = "C1,2,0,0,1,1";
		DecodePubGameopt(incomplete, host);
		CHECK(coop->HouseChoices[2].Count() == 2 && coop->HouseChoices[2][1] == COUNTRY_RUSSIA);
		Session.Options.AIPlayers = 6;
		Session.Options.AISlots.Countries[6] = COUNTRY_FRANCE;
		CHECK(coop->PrepareRematchAI(next));
		CHECK(Session.Options.AIPlayers == (ra2 ? 4 : 6));
		if (ra2) {
			CHECK(Session.Options.AISlots.Countries[2] == COUNTRY_RUSSIA && Session.Options.AISlots.Colors[2] == 6);
			CHECK(Session.Options.AISlots.Difficulties[2] == 0 && Session.Options.AISlots.Countries[6] == -1);
			CHECK(Session.Options.AISlots.Difficulties[7] == -1 && Session.Options.AISlots.Colors[7] == -1);
		} else {
			CHECK(Session.Options.AISlots.Countries[6] == COUNTRY_FRANCE);
		}
		// At exactly ten stages the old decoder consumed the -1 separator as a player name.
		auto *regularMaps = entry->Maps;
		entry->MapCount = 10;
		entry->Maps = new char[10 * COOP_STAGE_NAMES_SIZE]{};
		for (int stage = 0; stage < entry->MapCount; ++stage)
			strcpy_s(entry->Maps + stage * COOP_STAGE_NAMES_SIZE, _MAX_PATH, "First");
		char ten_stages[] = "C0,0,9,2600,1,2,3,4,5,6,7,8,0,0,0,0,0,0,0,0,0,0,-1,Host,Guest";
		DecodePubGameopt(ten_stages, host);
		CHECK(campaign.ItemCount == 10 && campaign.CurrentMap == 9 && !strcmp(campaign.Name, "Guest"));
		CHECK(!strcmp(campaign.Map, "Host") && !coop->AccomplishmentCode());
		delete[] entry->Maps;
		entry->Maps = regularMaps;
		entry->MapCount = 2;
		coop->Current = previous;
		campaign.Free_Maps();
		CHECK(entry && entry->MapCount == 2 && entry->Players.Count() == 2 && entry->Enemies.Count() == 2);
		CHECK(!strcmp((*entry->Players[0])[0], "Americans"));
		CHECK(!strcmp((*entry->Players[1])[0], Edition::Select("Americans", "French")));
		CHECK(!strcmp((*entry->Enemies[1])[0], Edition::Select("Russians", "YuriCountry")));
		CHECK(entry->LoadScreenName.length() == (ra2 ? 0 : 5));
		CHECK(!strcmp(entry->AIName, Edition::Select("Hard", "Easy")));
		for (int i = 0; i < Session.Scenarios.Count(); ++i) {
			if (Session.Scenarios[i] == custom) Session.Options.ScenarioIndex = i;
		}
		Scen->NumCoopHumanStartSpots = 3;
		Options.CampDifficulty = DIFF_EASY;
		CHECK(coop->AddAIPlayers() && Session.Options.AIPlayers == (ra2 ? 2 : 1));
		CHECK(Session.Options.AISlots.Difficulties[3] == (ra2 ? 0 : 2));
		if (ra2) {
			DynamicVectorClass<Cell> positions;
			positions.Add(Cell(10, 10));
			positions.Add(Cell(11, 10));
			positions.Add(Cell(20, 20));
			positions.Add(Cell(70, 70));
			unsigned char taken[] = {1, 0, 0, 0};
			CHECK(coop->Pick_Start_Position(1, &positions, taken) == 1);
			CHECK(coop->Pick_Start_Position(2, &positions, taken) == 3);
			CHECK(coop->Pick_Start_Position(3, &positions, taken) == 2);
			CHECK(coop->Pick_Start_Position(4, &positions, taken) == -1);
		}
		Option_Checks(mode, suffix);
	}
	Session.Free_Scenario_Descriptions();
	while (ExpandYROMix.Count()) {
		delete ExpandYROMix[0];
		ExpandYROMix.Delete_Index(0);
	}
	Free_Game_Modes();
	CHECK(Game_Mode_Total() == 0);

	NodeNameType player{};
	player.Set_Country(COUNTRY_YURI);
	player.Set_Start(2);
	player.Set_Team(3);
	CHECK(player.Get_Country() == (ra2 ? LOBBY_RANDOM : COUNTRY_YURI));
	CHECK(player.Get_Start() == (ra2 ? LOBBY_RANDOM : 2));
	CHECK(player.Get_Team() == (ra2 ? LOBBY_RANDOM : 3));
	if (ra2) {
		CHECK(Start_Combo_Data(nullptr, 0, -1) == LOBBY_RANDOM);
		CHECK(Team_Combo_Data(nullptr, 0, -1) == LOBBY_RANDOM);
	}
	CHECK(!HouseTypes.Count());
	HouseTypeClass types[12];
	for (int i = 0; i < 12; ++i) {
		types[i].IsMultiplay = (i != 1 && i != 11);
		types[i].IsMultiplayPassive = (i == 3 || i >= 9);
	}
	Scen->RandomNumber = Random2Class(123);
	Random2Class expected(123);
	for (int n = 0; n < 128; ++n) {
		int pick;
		if (ra2) {
			do {
				pick = expected(0, 11);
			} while (!types[pick].IsMultiplay || types[pick].IsMultiplayPassive);
		} else {
			pick = expected(COUNTRY_AMERICA, COUNTRY_YURI);
		}
		CHECK(Session.Random_Side() == pick);
	}
	CHECK(Scen->RandomNumber() == expected());
	std::puts("Lobby map catalogs, game modes, player slots and country selection passed");
}

void Address_Checks()
{
	int socket = -1;
	CHECK(lan::Parse_Socket("0", socket) && socket == 0);
	CHECK(lan::Parse_Socket("16383", socket) && socket == 16383);
	for (auto text : {"", "-1", "16384", "65536", "2a", "10000000000"}) {
		CHECK(!lan::Parse_Socket(text, socket));
	}
	CHECK(lan::Socket_Setting(-1) == 0xffff && lan::Socket_Setting(65536) == 0xffff);
	unsigned long address{}, mask{}, peer{};
	for (auto text : {"", "1", "1.2.3", "1..2.3.4", "1.2.3.4.", "1.2.3.4.5.6.7.8.9.0.1",
		" 1.2.3.4", "10.01.2.3", "0xa.0.0.1", "10.0.0.-1", "172.16.0.256", "localhost"}) {
		CHECK(!lan::Parse_IPv4(text, address));
	}
	CHECK(lan::Parse_IPv4("192.168.100.1", address) && ntohl(address) == 0xc0a86401);
	CHECK(lan::Parse_IPv4("255.255.255.0", mask));
	CHECK(lan::Parse_IPv4("192.168.100.254", peer) && lan::Local_Peer(address, mask, peer));
	for (auto text : {"192.168.100.0", "192.168.100.1", "192.168.100.255", "192.168.101.1",
		"127.0.0.2", "203.0.113.9", "224.0.0.1"}) {
		CHECK(lan::Parse_IPv4(text, peer) && !lan::Local_Peer(address, mask, peer));
	}
}

// Use actual production sockets, framing and queues. Test discovery is a
// directed loopback send and neither process enumerates the machine's NICs.
class Loopback final : public IPXInterfaceClass {
	const bool host;
public:
	explicit Loopback(bool is_host) : host(is_host) {}
	bool dropped = false;
	void WriteTo(void *buffer, int length, void *address, int size, bool alternate, bool flag, unsigned short port) override
	{
		const auto &header = *static_cast<CommHeaderType *>(buffer);
		if (!dropped && header.MagicNumber == IPXGlobalConnClass::COMMAND_AND_CONQUER4 &&
			header.Code == ConnectionClass::PACKET_DATA_ACK) {
			dropped = true;
			return;
		}
		IPXInterfaceClass::WriteTo(buffer, length, address, size, alternate, flag, port);
	}
	bool Select_Network(int, Network &net) const override
	{
		net = {htonl(host ? 0x7f000001 : 0x7f000002), htonl(0xff000000),
			htonl(host ? 0x7f000002 : 0x7f000001)};
		return true;
	}

	void Check_Bind(unsigned short port)
	{
		sockaddr_in addr{};
		int size = sizeof(addr);
		CHECK(!getsockname(Socket, reinterpret_cast<sockaddr *>(&addr), &size));
		CHECK(ntohs(addr.sin_port) == port && ntohl(addr.sin_addr.s_addr) == (host ? 0x7f000001 : 0x7f000002));
	}

	void Check_Isolation()
	{
		// Prove the opposite-edition packet reached the real socket before
		// testing rejection. A missing peer or lost datagram must fail the test.
		auto send = [&](NetCommandType command) {
			GlobalHeaderType hdr{};
			hdr.MagicNumber = 0x1236;
			hdr.Code = ConnectionClass::PACKET_DATA_NOACK;
			hdr.ProductID = IPXGlobalConnClass::COMMAND_AND_CONQUER4;
			GlobalPacketType packet{};
			packet.Command = command;
			std::strcpy(packet.Name, host ? "Host" : "Guest");
			if (command == NET_ANSWER_GAME) packet.GameInfo.IsOpen = true;
			unsigned char bytes[sizeof(hdr) + sizeof(packet)]{};
			std::memcpy(bytes, &hdr, sizeof(hdr));
			std::memcpy(bytes + sizeof(hdr), &packet, sizeof(packet));
			Broadcast(bytes, sizeof(bytes), false);
		};
		auto reject = [&] {
			fd_set pending;
			FD_ZERO(&pending);
			FD_SET(Socket, &pending);
			timeval limit{5, 0};
			CHECK(select(0, &pending, nullptr, nullptr, &limit) == 1);
			char bytes[WS_INTERNET_BUFFER_LEN + sizeof(lan::Header)]{};
			CHECK(recv(Socket, bytes, sizeof(bytes), MSG_PEEK) ==
				sizeof(lan::Header) + sizeof(GlobalHeaderType) + sizeof(GlobalPacketType));
			lan::Header header{};
			std::memcpy(&header, bytes, sizeof(header));
			CHECK(ntohl(header.edition) == (Edition::IsRA2() ? 2u : 1u));
			CHECK(ntohl(header.revision) == lan::Revision && ntohl(header.game) == save::Version);
			IPXAddressClass sender;
			int length = sizeof(bytes), addrlen = sizeof(sender);
			unsigned short port = 0;
			CHECK(!Read(bytes, length, &sender, addrlen, port));
			unsigned long queued = 0;
			CHECK(!ioctlsocket(Socket, FIONREAD, &queued) && queued == 0);
		};
		if (host) {
			reject();
			send(NET_ANSWER_GAME);
		} else {
			send(NET_QUERY_GAME);
			reject();
		}
	}

	void Send_Invalid(unsigned short port)
	{
		// Each invalid envelope contains an otherwise valid, checksummed
		// discovery packet. Only the subsequent control should reach the game.
		WinsockBufferType packet{};
		GlobalHeaderType global{};
		global.MagicNumber = 0x1236;
		global.Code = ConnectionClass::PACKET_DATA_NOACK;
		global.ProductID = IPXGlobalConnClass::COMMAND_AND_CONQUER4;
		GlobalPacketType query{};
		query.Command = NET_QUERY_GAME;
		std::strcpy(query.Name, "Discard");
		static_assert(sizeof(query) + sizeof(global) < sizeof(packet.Buffer));
		packet.BufferLen = sizeof(query) + sizeof(global);
		std::memcpy(packet.Buffer, &global, sizeof(global));
		std::memcpy(packet.Buffer + sizeof(global), &query, sizeof(query));
		Build_Packet_CRC(&packet);
		lan::Header valid{htonl(lan::Magic), htonl(lan::Revision), htonl(save::Version),
			htonl(save::EditionID()), htonl(packet.BufferLen), htonl(packet.CRC)};
		char bytes[sizeof(lan::Header) + sizeof(query) + sizeof(global)]{};
		std::memcpy(bytes + sizeof(valid), packet.Buffer, packet.BufferLen);
		sockaddr_in peer{};
		peer.sin_family = AF_INET;
		peer.sin_port = htons(port);
		peer.sin_addr.s_addr = htonl(0x7f000001);
		for (int i = 0; i < 7; ++i) {
			auto bad = valid;
			if (i == 0) bad.magic = 0;
			if (i == 1) bad.revision = htonl(lan::Revision + 1);
			if (i == 2) bad.game = htonl(save::Version - 1);
			if (i == 3) bad.size = htonl(packet.BufferLen - 1);
			if (i == 4) bad.checksum ^= 1;
			if (i == 5) bad.edition = htonl(Edition::IsRA2() ? 2 : 1);
			std::memcpy(bytes, &bad, sizeof(bad));
			const int size = i == 6 ? 3 : int(sizeof(bytes));
			CHECK(sendto(Socket, bytes, size, 0, reinterpret_cast<sockaddr *>(&peer), sizeof(peer)) == size);
		}
	}
};

template<class Predicate> void Wait(Predicate done)
{
	const DWORD start = GetTickCount();
	while (true) {
		CHECK(Ipx.Service());
		if (done()) return;
		CHECK(GetTickCount() - start < 6000);
		Sleep(1);
	}
}

GlobalPacketType Receive_Global(NetCommandType expected, IPXAddressClass &source, int expected_size = sizeof(GlobalPacketType))
{
	GlobalPacketType result{};
	unsigned short product = 0;
	int size = 0;
	Wait([&] { return Ipx.Get_Global_Message(&result, &size, &source, &product); });
	CHECK(size == expected_size && product == IPXGlobalConnClass::COMMAND_AND_CONQUER4);
	CHECK(result.Command == expected);
	return result;
}

void Lobby_Checks(bool host, IPXAddressClass &peer)
{
	std::strcpy(Session.Handle, host ? "Host" : "Guest");
	VerNum.Init_Clipping();
	if (host) {
		std::wcscpy(Session.GameName, L"Host");
		Session.NetStealth = false;
		Session.NetOpen = true;
		auto packet = Receive_Global(NET_QUERY_GAME, peer);
		CHECK(!std::strcmp(packet.Name, "Guest"));
		CHECK(Process_Global_Packet(&packet, &peer));
	} else {
		GlobalPacketType query{};
		query.Command = NET_QUERY_GAME;
		std::strcpy(query.Name, Session.Handle);
		CHECK(Ipx.Send_Global_Message(&query, sizeof(query)));
		auto answer = Receive_Global(NET_ANSWER_GAME, peer);
		CHECK(answer.GameInfo.IsOpen && !std::strcmp(answer.Name, "Host"));
	}
	NetNodeType node;
	peer.Get_Node(node);
	CHECK(node[0] == 127 && node[1] == 0 && node[2] == 0 && node[3] == (host ? 2 : 1));

	GlobalPacketType join{};
	join.Command = NET_QUERY_JOIN;
	std::strcpy(join.Name, Session.Handle);
	CHECK(lan::New_Session_ID(join.Serial));
	const int expected[] = {REJECT_VERSION_TOO_OLD, REJECT_VERSION_TOO_NEW, REJECT_MISMATCH,
		REJECT_MISMATCH, REJECT_MISMATCH, REJECT_MISMATCH, -1};
	for (int i = 0; i < int(ARRAY_SIZE(expected)); ++i) {
		IPXAddressClass incoming;
		if (host) {
			auto request = Receive_Global(NET_QUERY_JOIN, incoming);
			CHECK(incoming == peer && std::strcmp(join.Serial, request.Serial));
			unsigned version = 0;
			const auto error = lan::Join_Error(request, Rules, Art, AI, version);
			CHECK(error == expected[i]);
			GlobalPacketType response{};
			response.Command = error < 0 ? NET_CONFIRM_JOIN : NET_REJECT_JOIN;
			if (error < 0) {
				strcpy_s(response.Name, join.Name);
				strcpy_s(response.Serial, join.Serial);
				lan::Set_Join_Version(response, Rules, Art, AI);
			} else {
				response.Reject.Why = error;
			}
			CHECK(Ipx.Send_Global_Message(&response, sizeof(response), 1, &peer));
			if (error < 0) CHECK(VerNum.Version_Protocol(version) == COMM_PROTOCOL_MULTI_E_COMP);
		} else {
			lan::Set_Join_Version(join, Rules, Art, AI);
			if (i == 0) join.PlayerInfo.MinVersion = join.PlayerInfo.MaxVersion = VerNum.Min_Version() - 1;
			if (i == 1) join.PlayerInfo.MaxVersion = join.PlayerInfo.MinVersion = VerNum.Max_Version() + 1;
			if (i == 2) ++join.PlayerInfo.BuildNumber;
			if (i == 3) ++join.PlayerInfo.AICheatCheck;
			if (i == 4) join.PlayerInfo.Edition = Edition::IsRA2() ? 2 : 1;
			if (i == 5) ++join.PlayerInfo.LanRevision;
			CHECK(Ipx.Send_Global_Message(&join, sizeof(join), 1, &peer));
			auto reply = Receive_Global(expected[i] < 0 ? NET_CONFIRM_JOIN : NET_REJECT_JOIN, incoming);
			CHECK(incoming == peer);
			if (expected[i] < 0) {
				unsigned version = 0;
				CHECK(lan::Join_Error(reply, Rules, Art, AI, version) < 0);
				++reply.PlayerInfo.LanRevision;
				CHECK(lan::Join_Error(reply, Rules, Art, AI, version) == REJECT_MISMATCH);
			} else {
				CHECK(reply.Reject.Why == expected[i]);
			}
		}
	}
}

void Startup_Checks(bool host, IPXAddressClass &peer)
{
	IPXAddressClass source;
	GlobalPacketType packet{};
	if (host) {
		packet.Command = NET_GO;
		packet.ResponseTime.OneWay = 6;
		CHECK(Ipx.Send_Global_Message(&packet, sizeof(packet), 1, &peer));
		Receive_Global(NET_READY_TO_GO, source);
	} else {
		auto start = Receive_Global(NET_GO, source);
		CHECK(start.ResponseTime.OneWay == 6);
		packet.Command = NET_READY_TO_GO;
		CHECK(Ipx.Send_Global_Message(&packet, sizeof(packet), 1, &peer));
	}
	CHECK(source == peer);

	// Match the partial packet and final acknowledged update in SessionClass::Update_Progress.
	const int size = offsetof(GlobalPacketType, Progress) + sizeof(packet.Progress);
	packet.Command = NET_PROGRESS_REPORT;
	strcpy_s(packet.Name, Session.Handle);
	for (int percent : {25, 100}) {
		packet.Progress.Percent = percent;
		const bool final = percent == 100;
		CHECK(Ipx.Send_Global_Message(&packet, size, final, final ? &peer : nullptr));
		auto report = Receive_Global(NET_PROGRESS_REPORT, source, size);
		CHECK(source == peer && !strcmp(report.Name, host ? "Guest" : "Host"));
		CHECK(report.Progress.Percent == percent);
	}
	Wait([] { return !Ipx.Global_Num_Send(); });
}

void Frames(bool host, IPXAddressClass &peer)
{
	const int mine = host ? 0 : 1;
	const int other = 1 - mine;
	Session.CommProtocol = COMM_PROTOCOL_MULTI_E_COMP;
	Session.MaxAhead = 6;
	Session.FrameSendRate = 2;
	Session.NumPlayers = 2;
	ScenarioCRC = 0xdecaf;
	auto *first = new HouseClass;
	auto *second = new HouseClass;
	first->IsHuman = second->IsHuman = true;
	std::wcscpy(first->UIName, L"Host");
	std::wcscpy(second->UIName, L"Guest");
	PlayerPtr = host ? first : second;
	CHECK(PlayerPtr->HeapID == mine);
	for (int id : {mine, other}) {
		auto *player = new NodeNameType{};
		player->Player.ID = id;
		std::wcscpy(player->Name, Houses[id]->UIName);
		if (id == other) player->Address = peer;
		Session.Players.Add(player);
	}
	CHECK(Session.Create_Connections() && Ipx.Num_Connections() == 1);
	CHECK(Ipx.Connection_ID(0) == other);
	Frame = 20;
	FrameSyncStruct their;
	BasicTimerClass<SystemTimerClass> timer;
	char input[MAX_IPX_PACKET_SIZE]{}, output[MAX_IPX_PACKET_SIZE]{};
	auto receive = [&](int type, int expected) {
		int length, source = -1;
		Wait([&] {
			length = sizeof(input);
			return Ipx.Get_Private_Message(input, &length, &source);
		});
		CHECK(source == other && reinterpret_cast<EventClass *>(input)->Type == type);
		CHECK(Process_Receive_Packet(&Ipx, input, source, length, &their, &timer) == expected);
	};
	if (!host) {
		++ScenarioCRC;
		Send_FrameSync(&Ipx, 0);
		--ScenarioCRC;
		Send_FrameSync(&Ipx, 0);
	} else {
		receive(EventClass::FRAMESYNC, RC_SCENARIO_MISMATCH);
		CHECK(their.frame == -1);
	}
	receive(EventClass::FRAMESYNC, RC_PLAYER_READY);
	CHECK(their.frame == Frame && !their.sent);
	if (host) Send_FrameSync(&Ipx, 0);

	auto advance = [&](int expected) {
		CHECK(DoList.Count == expected);
		Frame += Session.MaxAhead;
		for (int i = 0; i < DoList.Count; ++i) {
			const auto &event = DoList[i];
			CHECK(!event.IsExecuted && event.Frame == Frame);
			if (event.Type == EventClass::FRAMEINFO) {
				CHECK(event.Data.FrameInfo.CRC == CRC[(Frame - event.Data.FrameInfo.Delay) & 255]);
			}
		}
		CHECK(Execute_DoList(2, HOUSE_FIRST, &Ipx, nullptr, &their));
		CHECK(DoList.First().IsExecuted);
		Clean_DoList(&Ipx);
		CHECK(!DoList.Count);
	};
	for (int step = 0; step < 12; ++step) {
		Frame += 2;
		CRC[Frame & 255] = GameCRC = 1000 + step;
		const bool sender = (step % 2) == mine;
		const int delay = 4 + 2 * (step % 3);
		if (sender) {
			EventClass update;
			std::memset(&update, 0, sizeof(update));
			update.Type = EventClass::RESPONSE_TIME;
			update.Data.FrameInfo.Delay = delay;
			CHECK(OutList.Add(update));
			CHECK(Send_Packets(&Ipx, output, sizeof(output), Session.MaxAhead, step / 2) == 1);
		} else {
			receive(EventClass::FRAMEINFO, RC_NORMAL);
			CHECK(their.frame == Frame && their.recv == unsigned(step / 2 + 1));
			CHECK(DoList.Count == 2 && DoList.First().Type == EventClass::FRAMEINFO);
		}
		const auto &command = DoList[sender ? 0 : 1];
		CHECK(command.Type == EventClass::RESPONSE_TIME && command.ID == (step % 2));
		advance(sender ? 1 : 2);
		CHECK(Session.MaxAhead == unsigned(delay));
	}
	auto *type = new UnitTypeClass("LanTest");
	UnitClass *units[3];
	for (auto &unit : units) {
		unit = new UnitClass;
		unit->Class = type;
		unit->House = first;
		unit->IsActive = true;
		unit->IsInLimbo = false;
		unit->Strength = 100;
		unit->Locomotion = static_cast<ILocomotion *>(new DriveLocomotionClass);
		CHECK(SUCCEEDED(unit->Locomotion->Link_To_Object(unit)));
		CHECK(TargetClass(unit).As_Techno() == unit);
	}
	for (int pass = 0; pass < 2; ++pass) {
		Frame += 2;
		CRC[Frame & 255] = GameCRC = 2000 + pass;
		for (auto *unit : units) {
			unit->CurrentMission = MISSION_NONE;
			unit->MissionQueue = MISSION_NONE;
			if (host) {
				TargetClass none(nullptr);
				CHECK(OutList.Add(EventClass(mine, TargetClass(unit), MISSION_GUARD, none, none, none)));
			}
		}
		if (host) {
			CHECK(Send_Packets(&Ipx, output, sizeof(output), Session.MaxAhead, 6 + pass * 3) == 3);
		} else {
			receive(EventClass::FRAMEINFO, RC_NORMAL);
			CHECK(their.recv == unsigned(9 + pass * 3));
		}
		for (int i = 0; i < 3; ++i) {
			const auto &mission = DoList[i + (host ? 0 : 1)];
			CHECK(mission.Type == EventClass::MEGAMISSION && mission.Data.MegaMission.Whom.As_Techno() == units[i]);
		}
		advance(host ? 3 : 4);
		for (auto *unit : units) CHECK(unit->MissionQueue == MISSION_GUARD);
	}
	Wait([] { return !Ipx.Private_Num_Send() && !Ipx.Global_Num_Send(); });
	PlayerPtr = nullptr;
}
}

int main(int argc, char **argv)
{
	Edition::Initialize(nullptr, argc, argv);
	static RulesClass rules;
	static ScenarioClass scenario;
	Rule = &rules;
	Scen = &scenario;
	Session.Type = GAME_IPX;
	Session.ViaPacketRouter = false;
	if (argc == 3 && !std::strcmp(argv[1], "maps")) {
		Discovery_Checks();
		Map_Checks();
		return 0;
	}
	CHECK(argc == 4 || argc == 5);
	const bool host = !std::strcmp(argv[1], "host");
	CHECK(host || !std::strcmp(argv[1], "guest"));
	const int port = std::atoi(argv[2]);
	CHECK(port >= 1024 && port <= 65535);
	auto *transport = new Loopback(host);
	PacketTransport = transport;
	CHECK(transport->Init());
	Address_Checks();
	std::strcpy(Options.DestNet, "127.0.0.3");
	CHECK(!transport->Open_Socket(htons(port)));
	std::strcpy(Options.DestNet, host ? "127.0.0.2" : "127.0.0.1");
	Ipx.Set_Socket(static_cast<unsigned short>(port));
	Ipx.Set_Timing(1, 20, 300);
	CHECK(Ipx.Init());
	CHECK(Ipx.Init());
	transport->Check_Bind(port);
	if (host) {
		auto *ready = std::fopen("ready", "w");
		CHECK(ready && !std::fclose(ready));
	} else if (argc == 4) {
		transport->Send_Invalid(port);
	}
	if (argc == 5) {
		CHECK(!std::strcmp(argv[4], "isolated"));
		transport->Check_Isolation();
		delete PacketTransport;
		PacketTransport = nullptr;
		std::puts("Cross-edition LAN discovery correctly isolated");
		return 0;
	}
	IPXAddressClass peer;
	Lobby_Checks(host, peer);
	Startup_Checks(host, peer);
	Frames(host, peer);
	CHECK(transport->dropped);
	delete PacketTransport;
	PacketTransport = nullptr;
	std::puts("LAN lobby, version rejection, startup progress, reliable queues and synchronized event execution passed");
	return 0;
}
