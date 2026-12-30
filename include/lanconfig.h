// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <cstring>

namespace lan {
// Command-line settings are local to this run. Never persist them in RA2MD.INI.
inline char DestinationOverride[16]{};
inline int SocketOverride = -1;

inline bool Parse_Socket(const char *text, int &result)
{
	if (!text || !*text) return false;
	int value = 0;
	for (int i = 0; text[i]; ++i) {
		if (i >= 5 || text[i] < '0' || text[i] > '9') return false;
		value = value * 10 + text[i] - '0';
	}
	if (value >= 0x4000) return false;
	result = value;
	return true;
}

inline unsigned short Socket_Setting(int index)
{
	return index >= 0 && index < 0x4000 ? static_cast<unsigned short>(index) : 0xffff;
}

// Parse four decimal octets exactly. inet_addr also accepts shortened,
// octal and hexadecimal inputs, which would change the intended destination.
inline bool Parse_IPv4(const char *text, unsigned long &result)
{
	if (!text) return false;
	unsigned char octets[4]{};
	static_assert(sizeof(result) == sizeof(octets));
	for (int i = 0; i < 4; ++i) {
		const char *start = text;
		int value = 0;
		while (*text >= '0' && *text <= '9') {
			if (text - start >= 3 || (text != start && *start == '0')) return false;
			value = value * 10 + *text++ - '0';
		}
		if (text == start || value > 255 || *text != (i == 3 ? '\0' : '.')) return false;
		octets[i] = static_cast<unsigned char>(value);
		if (i != 3) ++text;
	}
	std::memcpy(&result, octets, sizeof(result));
	return true;
}

inline bool Private_IPv4(unsigned long address)
{
	const auto *ip = reinterpret_cast<const unsigned char *>(&address);
	return ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) ||
		(ip[0] == 192 && ip[1] == 168) || (ip[0] == 169 && ip[1] == 254);
}

inline bool Local_Peer(unsigned long local, unsigned long mask, unsigned long peer)
{
	const auto network = local & mask;
	return mask && peer != local && peer != network && peer != (network | ~mask) &&
		(peer & mask) == network && Private_IPv4(local) && Private_IPv4(peer);
}
}
