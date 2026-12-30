// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "lcw.h"
#include "lcwblock.h"
#include <climits>
#include <cstring>
#include <vector>

namespace {
using Byte = unsigned char;

unsigned Read_Word(Byte const *&input)
{
	const unsigned value = input[0] | (unsigned(input[1]) << 8);
	input += 2;
	return value;
}

void Write_Word(Byte *&out, unsigned value)
{
	*out++ = static_cast<Byte>(value);
	*out++ = static_cast<Byte>(value >> 8);
}

// VQA can encode all references relative to the current output. Standard LCW uses absolute long references.
unsigned Decode(Byte const *input, unsigned in_size, Byte *out, unsigned capacity, bool relative,
	bool strict = false)
{
	if (!input || !out) return 0;
	const Byte *begin = input;
	unsigned written = 0;
	auto available = [&](unsigned n) {
		return n <= in_size - static_cast<unsigned>(input - begin);
	};
	while (written < capacity && available(1)) {
		const unsigned op = *input++;
		if (op == 0x80) break;
		const unsigned remaining = capacity - written;
		unsigned count;
		unsigned start;
		if (op < 0x80) {
			if (!available(1)) break;
			count = 3 + (op >> 4);
			start = written - (((op & 15) << 8) | *input++);
		} else if (op < 0xc0) {
			count = op & 63;
			if (strict && count > remaining) return 0;
			if (count > remaining) count = remaining;
			if (!available(count)) break;
			memmove(out + written, input, count);
			input += count;
			written += count;
			continue;
		} else if (op == 0xfe) {
			if (!available(3)) break;
			count = Read_Word(input);
			if (strict && count > remaining) return 0;
			if (count > remaining) count = remaining;
			memset(out + written, *input++, count);
			written += count;
			continue;
		} else {
			if (!available(op == 0xff ? 4 : 2)) break;
			count = op == 0xff ? Read_Word(input) : 3 + (op & 63);
			const unsigned offset = Read_Word(input);
			start = relative ? written - offset : offset;
		}
		if (start >= written) break;
		if (strict && count > remaining) return 0;
		if (count > remaining) count = remaining;
		// A match may read samples written earlier in the same match.
		while (count--) out[written++] = out[start++];
	}
	return written;
}
}

bool LCW_Decode_Block(void const *source, unsigned in_size, void *dest, unsigned out_size)
{
	if (!source || !in_size || (out_size && !dest)) return false;
	if (!out_size) return *static_cast<Byte const *>(source) == 0x80;
	return Decode(static_cast<Byte const *>(source), in_size, static_cast<Byte *>(dest), out_size, false, true) == out_size;
}

// FUNCTION: GAMEMD 0x00551C60
int LCW_Uncomp(void const *source, void *dest, unsigned long length)
{
	return Decode(static_cast<Byte const *>(source), UINT_MAX, static_cast<Byte *>(dest),
		length ? length : INT_MAX, false);
}

// FUNCTION: GAMEMD 0x007C8110
extern "C" unsigned long __cdecl OLD_VQA_LCW_Uncompress(char const *source, char *dest, unsigned long length)
{
	return Decode(reinterpret_cast<Byte const *>(source), UINT_MAX, reinterpret_cast<Byte *>(dest), length, false);
}

// FUNCTION: GAMEMD 0x007C81DB
extern "C" unsigned long __cdecl VQA_LCW_Uncompress(char const *source, char *dest, unsigned long length)
{
	if (!source || !length) return 0;
	bool relative = *source == 0;
	return Decode(reinterpret_cast<Byte const *>(source) + relative, UINT_MAX, reinterpret_cast<Byte *>(dest), length, relative);
}

// FUNCTION: GAMEMD 0x00551E50
int LCW_Comp(void const *source, void *dest, int datasize)
{
	if (datasize < 0 || !dest || (datasize && !source)) return 0;
	const Byte *data = static_cast<const Byte *>(source);
	Byte *out = static_cast<Byte *>(dest);
	Byte *literal = nullptr;
	int last[256] = {};
	std::vector<int> previous(datasize);
	int indexed = 0;

	for (int pos = 0; pos < datasize;) {
		const int remaining = datasize - pos;
		const int limit = remaining > 65535 ? 65535 : remaining;
		if (pos && remaining > 65 && data[pos] == data[pos + 64]) {
			int count = 1;
			// A terminal fill reserves the final byte for a literal.
			while (count < limit && count < remaining - 1 && data[pos + count] == data[pos]) ++count;
			if (count >= 65) {
				*out++ = 0xfe;
				Write_Word(out, count);
				*out++ = data[pos];
				pos += count;
				literal = nullptr;
				continue;
			}
		}

		// Search equal first bytes newest first. Equal-length matches prefer the nearest source.
		while (indexed < pos) {
			const Byte first = data[indexed];
			previous[indexed] = last[first];
			last[first] = indexed + 1;
			++indexed;
		}
		int best = 2;
		int match = 0;
		for (int candidate = last[data[pos]] - 1; candidate >= 0 && best < limit; candidate = previous[candidate] - 1) {
			const int distance = pos - candidate;
			int length_limit = limit;
			if (candidate > 65535) {
				if (distance > 4095) continue;
				if (length_limit > 10) length_limit = 10;
			}
			if (best >= length_limit || data[candidate + best] != data[pos + best]) continue;
			int length = 1;
			while (length < length_limit && data[candidate + length] == data[pos + length]) ++length;
			if (length > best) {
				match = candidate;
				best = length;
			}
		}

		if (best < 3) {
			if (!literal || *literal == 0xbf) {
				literal = out;
				*out++ = 0x80;
			}
			++*literal;
			*out++ = data[pos++];
			continue;
		}

		const int distance = pos - match;
		if (best <= 10 && distance <= 4095) {
			*out++ = static_cast<Byte>(((best - 3) << 4) | (distance >> 8));
			*out++ = static_cast<Byte>(distance);
		} else {
			if (best <= 64) {
				*out++ = static_cast<Byte>(0xc0 | (best - 3));
			} else {
				*out++ = 0xff;
				Write_Word(out, best);
			}
			Write_Word(out, match);
		}
		pos += best;
		literal = nullptr;
	}
	*out++ = 0x80;
	return static_cast<int>(out - static_cast<Byte *>(dest));
}
