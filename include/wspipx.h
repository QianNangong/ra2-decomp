// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "wsproto.h"

// Retain the game's IPX-style addresses, channels and reliable queues. The
// transport itself uses one nonblocking IPv4 UDP socket on the selected LAN.
class IPXInterfaceClass : public WinsockInterfaceClass {
	using BASECLASS = WinsockInterfaceClass;

public:
	IPXInterfaceClass();
	bool Open_Socket(SOCKET socketnum) override;
	bool Start_Listening() override;
	void Stop_Listening() override;
	void Close_Socket() override;
	int Read(void *buffer, int &length, void *address, int &address_length, unsigned short &port) override;
	void WriteTo(void *buffer, int length, void *address, int address_length, bool, bool, unsigned short) override;
	void Broadcast(void *buffer, int length, bool) override;
	ProtocolEnum Get_Protocol() override { return PROTOCOL_IPX; }
	int Protocol_Event_Message(SOCKET) override { return WM_IPXASYNCEVENT; }
	static int Get_Network_Card_Address_As_String(int card, char *buffer, int length);
	static bool Validate_Destination(int card, const char *text);
	int Get_Num_Local_Addresses() override { return Socket != INVALID_SOCKET ? 1 : 0; }
	unsigned char *Get_Local_Address(int index) override;

protected:
	// Addresses and mask are in network byte order. A loopback interface
	// always uses its single loopback peer for discovery, never a broadcast.
	struct Network {
		unsigned long address;
		unsigned long mask;
		unsigned long discovery;
	};
	virtual bool Select_Network(int card, Network &result) const;

private:
	static bool Adapter(int card, Network &result);
	bool Is_Peer(unsigned long address) const;
	void Send_Datagram(const void *data, int size, unsigned long address);

	Network Interface{};
	unsigned long DiscoveryAddress = 0;
	unsigned short Port = 0;
	bool Listening = false;
};
