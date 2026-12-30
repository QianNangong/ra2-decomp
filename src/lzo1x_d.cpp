// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "lzo1x.h"
#include <cstring>

// The size supplied in *out_len is the actual destination capacity. Decode
// offsets as integers first so invalid matches never form out-of-range pointers.
int lzo1x_decompress(const lzo_byte *in, lzo_uint in_len, lzo_byte *out,
	lzo_uint *out_len, lzo_voidp)
{
	if (!out_len) return LZO_E_ERROR;
	const lzo_uint capacity = *out_len;
	*out_len = 0;
	if (!in || !out || in_len < 3) return LZO_E_INPUT_OVERRUN;

	lzo_uint ip = 0;
	lzo_uint op = 0;
	enum class State { Start, AfterLiteralRun, AfterMatchLiterals };
	State state = State::Start;

	auto extend_length = [&](unsigned long long &length, unsigned base) {
		if (length) return true;
		length = base;
		while (ip < in_len) {
			const unsigned next = in[ip++];
			if (next) {
				length += next;
				return true;
			}
			length += 255;
		}
		return false;
	};
	auto copy_literals = [&](unsigned long long length) {
		if (length > in_len - ip) return LZO_E_INPUT_OVERRUN;
		if (length > capacity - op) return LZO_E_OUTPUT_OVERRUN;
		const auto count = static_cast<lzo_uint>(length);
		memcpy(out + op, in + ip, count);
		op += count;
		ip += count;
		return LZO_E_OK;
	};

	if (in[0] > 17) {
		const unsigned count = in[ip++] - 17;
		if (int error = copy_literals(count)) return error;
		state = count < 4 ? State::AfterMatchLiterals : State::AfterLiteralRun;
	}

	while (ip < in_len) {
		const unsigned token = in[ip++];
		unsigned long long length;
		unsigned distance;
		unsigned trailing = token & 3;
		if (token < 16 && state == State::Start) {
			length = token;
			if (!extend_length(length, 15)) return LZO_E_INPUT_OVERRUN;
			if (int error = copy_literals(length + 3)) return error;
			state = State::AfterLiteralRun;
			continue;
		}
		if (token < 16) {
			if (ip >= in_len) return LZO_E_INPUT_OVERRUN;
			distance = 1 + (token >> 2) + (in[ip++] << 2);
			length = 2;
			if (state == State::AfterLiteralRun) {
#if defined(LZO1Y)
				distance += 0x400;
#else
				distance += 0x800;
#endif
				++length;
			}
		} else if (token >= 64) {
			if (ip >= in_len) return LZO_E_INPUT_OVERRUN;
#if defined(LZO1Y)
			distance = 1 + ((token >> 2) & 3) + (in[ip++] << 2);
			length = (token >> 4) - 1;
#else
			distance = 1 + ((token >> 2) & 7) + (in[ip++] << 3);
			length = (token >> 5) + 1;
#endif
		} else {
			const unsigned mask = token >= 32 ? 31 : 7;
			length = token & mask;
			if (!extend_length(length, mask) || in_len - ip < 2) return LZO_E_INPUT_OVERRUN;
			const unsigned word = in[ip] | (in[ip + 1] << 8);
			ip += 2;
			trailing = word & 3;
			distance = word >> 2;
			if (token >= 32) {
				++distance;
			} else {
				distance += (token & 8) << 11;
				if (distance == 0) {
					if (length != 1 || ip != in_len) return LZO_E_ERROR;
					*out_len = op;
					return LZO_E_OK;
				}
				distance += 0x4000;
			}
			length += 2;
		}

		if (distance > op) return LZO_E_LOOKBEHIND_OVERRUN;
		if (length > capacity - op) return LZO_E_OUTPUT_OVERRUN;
		// Forward copying intentionally expands overlapping matches.
		for (lzo_uint i = 0; i < length; ++i, ++op) out[op] = out[op - distance];
		if (trailing) {
			if (int error = copy_literals(trailing)) return error;
			state = State::AfterMatchLiterals;
		} else {
			state = State::Start;
		}
	}
	return LZO_E_EOF_NOT_FOUND;
}
