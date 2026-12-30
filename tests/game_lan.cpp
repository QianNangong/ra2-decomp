// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Only compiled by RA2LanTests. Run with tools/modern/lan_game_test.py.
#define INCLUDE_COM
#include "always.h"
#include "game_driver.h"
#include "session.h"
#include "ipxmgr.h"
#include "lansession.h"
#include "wspipx.h"
#include "netdlg2.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "scenario.h"
#include "unit.h"
#include "unittype.h"
#include "rules.h"
#include "_map.h"
#include "queue.h"
#include "saveload.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void __fastcall Set_Address_Protocol(int);
void PregameSetup();
extern unsigned int GameCRC;

namespace {
bool host;
bool resume;
unsigned short port;
constexpr int StopFrame = 150;

class LocalTransport final : public IPXInterfaceClass {
	bool Select_Network(int, Network &net) const override
	{
		net = {htonl(host ? 0x7f000001 : 0x7f000002), htonl(0xff000000),
			htonl(host ? 0x7f000002 : 0x7f000001)};
		return true;
	}
};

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
			if (!Ipx.Send_Global_Message(&outgoing, sizeof(outgoing), 1, &other)) return false;
			confirmed = true;
		} else if (!host && sent_join && packet.Command == NET_CONFIRM_JOIN && other == peer.Address) {
			std::memcpy(peer.Player.Serial, packet.Serial, sizeof(packet.Serial));
			confirmed = true;
		}
	}
	return false;
}
}

bool GameTest::Configure_Lan()
{
	if (!Skirmish || Save || Load || FullMovies || Menus || Logic || Focus) return false;
	host = std::strstr(GetCommandLineA(), "-test-lan-host") != nullptr;
	resume = std::strstr(GetCommandLineA(), "-test-lan-resume") != nullptr;
	if (host == (std::strstr(GetCommandLineA(), "-test-lan-guest") != nullptr)) return false;
	const char *number = std::strstr(GetCommandLineA(), "-test-port=");
	if (!number) return false;
	const long selected = std::strtol(number + std::strlen("-test-port="), nullptr, 10);
	if (selected < 1024 || selected > 65535) return false;
	port = static_cast<unsigned short>(selected);
	// Reuse the existing skirmish setup click path. The LAN test has its own
	// main loop and clears this menu flag before starting the scenario.
	Save = true;
	DebugString("TEST LAN private desktop %d on port %d\n", int(host), int(port));
	return true;
}

bool GameTest::Prepare_Lan()
{
	Save = false;
	if (Session.Players.Count() != 1 || !Session.MPGameMode || PacketTransport) {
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
	PacketTransport = new LocalTransport;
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
	Session.House = local->Get_Country();
	Session.PrefColor = local->Get_Color();
	Session.Start = local->Get_Start();
	Session.Team = local->Get_Team();
	Session.HostAddress = Session.Slots[0]->Address;
	Session.NetOpen = false;
	Seed = 2941701;
	PregameSetup();
	Session.FrameSendRate = 5;
	Session.MaxAhead = NETWORK_MIN_MAX_AHEAD * Session.FrameSendRate;
	Session.LatencyFudge = 0;
	Session.PrecalcMaxAhead = Session.PrecalcDesiredFrameRate = 0;
	if (resume) {
		if (!Load_Game(NET_SAVE_FILE_NAME) || Session.Type != GAME_IPX || Frame <= 0 || Frame >= 25 ||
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

bool GameTest::Lan_Complete()
{
	if (Session.Type != GAME_IPX || Session.NumPlayers != 2 || Ipx.Num_Connections() != 1 ||
		!PlayerPtr || PlayerPtr->HeapID != (host ? 0 : 1)) {
		DebugString("TEST LAN bad session at frame %d\n", Frame);
		return true;
	}
	if (Frame % 15 == 0) {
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
	if (!resume && host && Frame == 5) {
		if (!OutList.Add(EventClass(PlayerPtr->HeapID, EventClass::SAVEGAME))) return true;
		DebugString("TEST LAN queued save\n");
	}
	if (!resume && !captured && GetFileAttributesA(NET_SAVE_FILE_NAME) != INVALID_FILE_ATTRIBUTES) {
		captured = true;
		GameTest::Snapshot("saved.txt");
		DebugString("TEST LAN saved at frame %d\n", Frame);
	}
	if (Frame == (host ? 25 : 45)) {
		for (int i = 0; i < Units.Count(); ++i) {
			auto *unit = Units[i];
			if (unit->House != PlayerPtr || !unit->Class->DeploysInto || unit->IsInLimbo) continue;
			if (!OutList.Add(EventClass(PlayerPtr->HeapID, EventClass::DEPLOY, TargetClass(unit)))) return true;
			DebugString("TEST LAN queued deployment %d at frame %d\n", unit->Fetch_ID(), Frame);
			break;
		}
	}
	if (Frame < StopFrame) return false;
	GameTest::Snapshot("final.txt");
	GameTest::Capture(L"final.png");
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
