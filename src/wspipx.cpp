// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "geometry.h"
#include "wspipx.h"
#include "ipxaddr.h"
#include "connect.h"
#include "dbgprint.h"
#include "lanpacket.h"
#include "lanconfig.h"
#include "globals.h"
#include "goptions.h"
#include "random.h"
#include "savearchive.h"
#include "savepath.h"
#ifdef RA2_LAN_TESTS
#include "../tests/game_lan.h"
#endif
#include <iphlpapi.h>
#include <cstdio>
#include <cstring>
#include <memory>

#pragma comment(lib, "iphlpapi.lib")

extern Random2Class NonCriticalRandomNumber;
extern int __cdecl Get_Packet_Loss_Percent(void);

namespace {
bool Loopback(unsigned long address)
{
	return (ntohl(address) >> 24) == 127;
}

struct Datagram {
	lan::Header header;
	unsigned char data[WS_INTERNET_BUFFER_LEN];
};
}

IPXInterfaceClass::IPXInterfaceClass()
{
	NetCard = 0;
}

bool IPXInterfaceClass::Select_Network(int card, Network &result) const
{
#ifdef RA2_LAN_TESTS
	// A co-op rematch creates a new transport. Keep every test socket on loopback.
	const bool host = GameTest::Lan_Host();
	result = {htonl(host ? 0x7f000001 : 0x7f000002), htonl(0xff000000),
		htonl(host ? 0x7f000002 : 0x7f000001)};
	return true;
#else
	return Adapter(card, result);
#endif
}

bool IPXInterfaceClass::Adapter(int card, Network &result)
{
	// Enumerate assigned IPv4 addresses without performing a DNS lookup.
	if (card < 0) return false;
	ULONG size = 0;
	if (GetAdaptersInfo(nullptr, &size) != ERROR_BUFFER_OVERFLOW || !size) return false;
	std::unique_ptr<unsigned char[]> buffer(new (std::nothrow) unsigned char[size]);
	if (!buffer) return false;
	auto *adapters = reinterpret_cast<IP_ADAPTER_INFO *>(buffer.get());
	if (GetAdaptersInfo(adapters, &size) != ERROR_SUCCESS) return false;
	for (auto *adapter = adapters; adapter; adapter = adapter->Next) {
		for (auto *ip = &adapter->IpAddressList; ip; ip = ip->Next) {
			unsigned long address, mask;
			if (!lan::Parse_IPv4(ip->IpAddress.String, address) || !lan::Private_IPv4(address) ||
				!lan::Parse_IPv4(ip->IpMask.String, mask) || !mask || mask == INADDR_NONE) continue;
			const auto broadcast = address | ~mask;
			if (broadcast == address || (address & mask) == address) continue;
			if (card-- == 0) {
				result = {address, mask, broadcast};
				return true;
			}
		}
	}
	return false;
}

int IPXInterfaceClass::Get_Network_Card_Address_As_String(int card, char *buffer, int length)
{
	Network network{};
	if (!buffer || length <= 0 || !Adapter(card, network)) return 0;
	const auto *ip = reinterpret_cast<const unsigned char *>(&network.address);
	const int used = std::snprintf(buffer, length, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
	return used > 0 && used < length;
}

bool IPXInterfaceClass::Validate_Destination(int card, const char *text)
{
	Network network{};
	unsigned long peer;
	return text && (!*text || (lan::Parse_IPv4(text, peer) && Adapter(card, network) &&
		lan::Local_Peer(network.address, network.mask, peer)));
}

unsigned char *IPXInterfaceClass::Get_Local_Address(int index)
{
	if (index != 0 || Socket == INVALID_SOCKET) return nullptr;
	return reinterpret_cast<unsigned char *>(&Interface.address);
}

bool IPXInterfaceClass::Open_Socket(SOCKET socketnum)
{
	if (!WinsockInitialised && !Init()) return false;
	Close_Socket();
	if (!socketnum || socketnum > 0xffff) return false;
	if (!Select_Network(NetCard, Interface) &&
		(NetCard == 0 || !Select_Network(0, Interface))) return false;

	// IPXManagerClass::Set_Socket has already converted the port to network order.
	Port = static_cast<unsigned short>(socketnum);
	const bool local = Loopback(Interface.address);
#ifdef RA2_LAN_TESTS
	if (!local) return false;
#endif
	if (local != Loopback(Interface.discovery)) return false;
	DiscoveryAddress = Interface.discovery;
	const char *peer = lan::DestinationOverride[0] ? lan::DestinationOverride : Options.DestNet;
	if (*peer && (!lan::Parse_IPv4(peer, DiscoveryAddress) || !Is_Peer(DiscoveryAddress))) {
		DebugString("Invalid LAN destination for the selected IPv4 network\n");
		return false;
	}
	Socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (Socket == INVALID_SOCKET) return false;

	sockaddr_in endpoint{};
	endpoint.sin_family = AF_INET;
	endpoint.sin_port = Port;
	// A subnet broadcast needs a wildcard receiver. Restrict incoming and
	// outgoing peers to the selected adapter's subnet in Is_Peer.
	endpoint.sin_addr.s_addr = local ? Interface.address : INADDR_ANY;
	const BOOL enabled = TRUE;
	const int ttl = 1;
	u_long nonblocking = 1;
	if ((!local && setsockopt(Socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&enabled), sizeof(enabled)) != 0) ||
		setsockopt(Socket, IPPROTO_IP, IP_TTL, reinterpret_cast<const char *>(&ttl), sizeof(ttl)) != 0 ||
		bind(Socket, reinterpret_cast<sockaddr *>(&endpoint), sizeof(endpoint)) == SOCKET_ERROR ||
		ioctlsocket(Socket, FIONBIO, &nonblocking) == SOCKET_ERROR) {
		DebugString("Unable to open LAN UDP socket, error %d\n", WSAGetLastError());
		Close_Socket();
		return false;
	}
	Set_Socket_Options(Socket);
	return true;
}

bool IPXInterfaceClass::Start_Listening()
{
	// The manager polls Read from both the lobby and simulation. This also
	// works while the UI thread is inside a modal dialog or a loading screen.
	Listening = Socket != INVALID_SOCKET;
	return Listening;
}

void IPXInterfaceClass::Stop_Listening()
{
	Listening = false;
}

void IPXInterfaceClass::Close_Socket()
{
	Stop_Listening();
	BASECLASS::Close_Socket();
}

bool IPXInterfaceClass::Is_Peer(unsigned long address) const
{
	if (Loopback(Interface.address)) return address == Interface.discovery;
	return lan::Local_Peer(Interface.address, Interface.mask, address);
}

void IPXInterfaceClass::Send_Datagram(const void *data, int size, unsigned long address)
{
	if (!Listening || !data || size < int(sizeof(CommHeaderType)) || size >= WS_INTERNET_BUFFER_LEN) return;
	if (address != Interface.discovery && !Is_Peer(address)) return;
	WinsockBufferType packet{};
	packet.BufferLen = size;
	std::memcpy(packet.Buffer, data, size);
	Build_Packet_CRC(&packet);

	Datagram wire;
	wire.header = {htonl(lan::Magic), htonl(lan::Revision), htonl(save::Version),
		htonl(save::EditionID()), htonl(size), htonl(packet.CRC)};
	std::memcpy(wire.data, data, size);
	sockaddr_in peer{};
	peer.sin_family = AF_INET;
	peer.sin_port = Port;
	peer.sin_addr.s_addr = address;
	if (sendto(Socket, reinterpret_cast<const char *>(&wire), int(sizeof(wire.header)) + size, 0,
			reinterpret_cast<const sockaddr *>(&peer), sizeof(peer)) == SOCKET_ERROR) {
		// Reliable channels own retransmission and timeouts.
		DebugString("LAN UDP send failed, error %d\n", WSAGetLastError());
	}
}

void IPXInterfaceClass::Broadcast(void *buffer, int length, bool)
{
	Send_Datagram(buffer, length, DiscoveryAddress);
}

void IPXInterfaceClass::WriteTo(void *buffer, int length, void *address, int address_length, bool, bool, unsigned short)
{
	if (!address || address_length < int(sizeof(IPXAddressClass))) return;
	auto *target = static_cast<IPXAddressClass *>(address);
	if (target->Is_Broadcast()) {
		Broadcast(buffer, length, false);
		return;
	}
	NetNodeType node;
	target->Get_Node(node);
	unsigned long destination;
	std::memcpy(&destination, node, sizeof(destination));
	if (std::memcmp(node + 4, &Port, sizeof(Port)) != 0 || !Is_Peer(destination)) return;
	Send_Datagram(buffer, length, destination);
}

int IPXInterfaceClass::Read(void *buffer, int &length, void *address, int &address_length, unsigned short &port)
{
	if (!Listening || !buffer || !address || address_length < int(sizeof(IPXAddressClass))) return 0;
	for (int tries = 0; tries < 32; ++tries) {
		Datagram wire;
		sockaddr_in source{};
		int source_size = sizeof(source);
		const int received = recvfrom(Socket, reinterpret_cast<char *>(&wire), sizeof(wire), 0,
			reinterpret_cast<sockaddr *>(&source), &source_size);
		if (received == SOCKET_ERROR) {
			if (WSAGetLastError() == WSAEMSGSIZE) continue;
			return 0;
		}
		if (source_size != sizeof(source) || source.sin_family != AF_INET || source.sin_port != Port ||
			!Is_Peer(source.sin_addr.s_addr)) continue;
		const int size = received - int(sizeof(wire.header));
		if (size < int(sizeof(CommHeaderType)) || size >= WS_INTERNET_BUFFER_LEN || size > length ||
			ntohl(wire.header.magic) != lan::Magic || ntohl(wire.header.revision) != lan::Revision ||
			ntohl(wire.header.game) != save::Version || ntohl(wire.header.edition) != save::EditionID() ||
			ntohl(wire.header.size) != unsigned(size)) continue;
		WinsockBufferType packet{};
		packet.BufferLen = size;
		packet.CRC = ntohl(wire.header.checksum);
		std::memcpy(packet.Buffer, wire.data, size);
		if (!Passes_CRC_Check(&packet)) continue;
		const int loss = Get_Packet_Loss_Percent();
		if (loss > 0 && NonCriticalRandomNumber(0, 99) < loss) continue;

		// A six-byte game node is IPv4 followed by UDP port. Always derive
		// identity from recvfrom, never from data supplied inside the packet.
		NetNumType network{};
		NetNodeType node;
		std::memcpy(node, &source.sin_addr.s_addr, 4);
		std::memcpy(node + 4, &source.sin_port, 2);
		IPXAddressClass sender(network, node, 0);
		std::memcpy(address, &sender, sizeof(sender));
		address_length = sizeof(sender);
		std::memcpy(buffer, wire.data, size);
		length = size;
		port = 0; // WOL port translation is not used for LAN nodes.
		return size;
	}
	return 0;
}
