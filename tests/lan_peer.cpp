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
#include "drive.h"
#include "unit.h"
#include "unittype.h"
#include "rules.h"
#include "_rules.h"
#include "scenario.h"
#include "savearchive.h"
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

namespace {
constexpr int Rules = 100, Art = 125, AI = 77;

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
			htonl(packet.BufferLen), htonl(packet.CRC)};
		char bytes[sizeof(lan::Header) + sizeof(query) + sizeof(global)]{};
		std::memcpy(bytes + sizeof(valid), packet.Buffer, packet.BufferLen);
		sockaddr_in peer{};
		peer.sin_family = AF_INET;
		peer.sin_port = htons(port);
		peer.sin_addr.s_addr = htonl(0x7f000001);
		for (int i = 0; i < 6; ++i) {
			auto bad = valid;
			if (i == 0) bad.magic = 0;
			if (i == 1) bad.revision = htonl(lan::Revision + 1);
			if (i == 2) bad.game = htonl(save::Version - 1);
			if (i == 3) bad.size = htonl(packet.BufferLen - 1);
			if (i == 4) bad.checksum ^= 1;
			std::memcpy(bytes, &bad, sizeof(bad));
			const int size = i == 5 ? 3 : int(sizeof(bytes));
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

GlobalPacketType Receive_Global(NetCommandType expected, IPXAddressClass &source)
{
	GlobalPacketType result{};
	unsigned short product = 0;
	int size = 0;
	Wait([&] { return Ipx.Get_Global_Message(&result, &size, &source, &product); });
	CHECK(size == sizeof(result) && product == IPXGlobalConnClass::COMMAND_AND_CONQUER4);
	CHECK(result.Command == expected);
	return result;
}

void Lobby(bool host, IPXAddressClass &peer)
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
	const int expected[] = {REJECT_VERSION_TOO_OLD, REJECT_VERSION_TOO_NEW, REJECT_MISMATCH, REJECT_MISMATCH, -1};
	for (int i = 0; i < 5; ++i) {
		IPXAddressClass incoming;
		if (host) {
			auto request = Receive_Global(NET_QUERY_JOIN, incoming);
			CHECK(incoming == peer && std::strcmp(join.Serial, request.Serial));
			unsigned version = 0;
			const auto error = lan::Join_Error(request, Rules, Art, AI, version);
			CHECK(error == expected[i]);
			GlobalPacketType response{};
			response.Command = error < 0 ? NET_CONFIRM_JOIN : NET_REJECT_JOIN;
			response.Reject.Why = error;
			CHECK(Ipx.Send_Global_Message(&response, sizeof(response), 1, &peer));
			if (error < 0) CHECK(VerNum.Version_Protocol(version) == COMM_PROTOCOL_MULTI_E_COMP);
		} else {
			lan::Set_Join_Version(join, Rules, Art, AI);
			if (i == 0) join.PlayerInfo.MinVersion = join.PlayerInfo.MaxVersion = VerNum.Min_Version() - 1;
			if (i == 1) join.PlayerInfo.MaxVersion = join.PlayerInfo.MinVersion = VerNum.Max_Version() + 1;
			if (i == 2) ++join.PlayerInfo.BuildNumber;
			if (i == 3) ++join.PlayerInfo.AICheatCheck;
			CHECK(Ipx.Send_Global_Message(&join, sizeof(join), 1, &peer));
			auto reply = Receive_Global(i == 4 ? NET_CONFIRM_JOIN : NET_REJECT_JOIN, incoming);
			CHECK(incoming == peer && reply.Reject.Why == expected[i]);
		}
	}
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
	CHECK(argc == 3);
	const bool host = !std::strcmp(argv[1], "host");
	CHECK(host || !std::strcmp(argv[1], "guest"));
	const int port = std::atoi(argv[2]);
	CHECK(port >= 1024 && port <= 65535);
	static RulesClass rules;
	static ScenarioClass scenario;
	Rule = &rules;
	Scen = &scenario;
	Session.Type = GAME_IPX;
	Session.ViaPacketRouter = false;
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
	} else {
		transport->Send_Invalid(port);
	}
	IPXAddressClass peer;
	Lobby(host, peer);
	Frames(host, peer);
	CHECK(transport->dropped);
	delete PacketTransport;
	PacketTransport = nullptr;
	std::puts("LAN lobby, version rejection, reliable queues and synchronized event execution passed");
	return 0;
}
