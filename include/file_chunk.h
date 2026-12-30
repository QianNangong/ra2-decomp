// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "sendfile.h"
#include <cstring>
#include <vector>

namespace FileChunk {
	// Both serial and global control packets have space for this descriptor
	// in their existing unions. Payload and block number sizes are unchanged.
	struct Metadata {
		unsigned Version;
		unsigned Length;
		char Name[192];
	};
	constexpr unsigned Version = 0x32544652; // RFT2
	static_assert(sizeof(Metadata) == 200);

	// Block numbers are 16-bit and count from zero on both transports.
	constexpr bool Fits(unsigned bytes, unsigned payload)
	{
		return bytes && payload && bytes <= 65536ULL * payload;
	}

	constexpr bool Valid(unsigned bytes, unsigned payload, unsigned index, unsigned length, int received)
	{
		if (!Fits(bytes, payload) || received < 0 || length > unsigned(received)) return false;
		const auto offset = 1ULL * index * payload;
		if (offset >= bytes) return false;
		const unsigned left = bytes - unsigned(offset);
		return length == (left < payload ? left : payload);
	}

	inline bool IsName(const char *name, size_t capacity, DownloadKind kind)
	{
		if (!name || !capacity || !*name || strnlen(name, capacity) == capacity) return false;
		if (kind == DownloadKind::Preview) return _stricmp(name, "Preview.bin") == 0;
		if (kind == DownloadKind::RandomImage) return _stricmp(name, "RandMap.img") == 0;
		if (*name == '.' || *name == ' ' || std::strpbrk(name, "\\/:?*\"<>|")) return false;
		for (auto *p = name; *p; ++p) {
			if (static_cast<unsigned char>(*p) < 32) return false;
		}
		const char *extension = std::strrchr(name, '.');
		return extension && (!_stricmp(extension, ".yrm") || !_stricmp(extension, ".map") ||
			!_stricmp(extension, ".mpr") || !_stricmp(extension, ".sed"));
	}

	inline bool Describe(Metadata &dest, const char *path, unsigned length, unsigned payload)
	{
		if (!path || !Fits(length, payload)) return false;
		const char *name = path;
		for (auto *p = path; *p; ++p) {
			if (*p == '/' || *p == '\\') name = p + 1;
		}
		const size_t size = std::strlen(name);
		if (!size || size >= sizeof(dest.Name)) return false;
		dest = {};
		dest.Version = Version;
		dest.Length = length;
		std::memcpy(dest.Name, name, size + 1);
		return true;
	}

	inline bool ReadName(const Metadata &info, char *name, size_t capacity, DownloadKind kind, unsigned payload)
	{
		if (!name || info.Version != Version || !Fits(info.Length, payload) ||
			!IsName(info.Name, sizeof(info.Name), kind)) return false;
		const size_t length = std::strlen(info.Name);
		if (length >= capacity) return false;
		std::memcpy(name, info.Name, length + 1);
		return true;
	}

	class Receiver {
	public:
		Receiver(unsigned bytes, unsigned payload)
			: Payload(payload), Bytes(Fits(bytes, payload) ? bytes : 0),
			  Seen(Bytes.empty() ? 0 : (bytes - 1) / payload + 1) {}

		template<class Packet>
		bool Accept(const Packet &packet, int received)
		{
			constexpr int header = offsetof(Packet, RawData);
			if (received < header || Payload > sizeof(packet.RawData) || received > header + int(Payload)) return false;
			const unsigned index = packet.BlockNumber;
			if (!Valid(static_cast<unsigned>(Bytes.size()), Payload, index, packet.BlockLength, received - header)
				|| Seen[index]) return false;
			std::memcpy(Bytes.data() + index * Payload, packet.RawData, packet.BlockLength);
			Seen[index] = true;
			++Count;
			return true;
		}

		bool Complete() const { return Count && Count == Seen.size(); }
		unsigned Percent() const { return Seen.empty() ? 0 : Count * 100 / static_cast<unsigned>(Seen.size()); }
		const unsigned char *Data() const { return Complete() ? Bytes.data() : nullptr; }

	private:
		unsigned Payload;
		unsigned Count = 0;
		std::vector<unsigned char> Bytes;
		std::vector<unsigned char> Seen;
	};
}
