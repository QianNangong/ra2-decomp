// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
// Adapted from Joe L. Bostic's Red Alert BlowfishEngine as used by Phobos
// (Phobos-developers/Phobos@34989b89e98b7f20b80d896488457899657335cf, src/Blowfish).

#pragma once

#include <cstdint>

// Westwood archive stream format. Only complete 8-byte blocks are transformed.
// A null output requests in-place operation. An unkeyed engine passes data through.
class BlowfishEngine {
public:
	enum { MAX_KEY_LENGTH = 56, BYTES_PER_BLOCK = 8 };

	BlowfishEngine() = default;
	~BlowfishEngine();
	BlowfishEngine(const BlowfishEngine &) = delete;
	BlowfishEngine &operator=(const BlowfishEngine &) = delete;

	void Submit_Key(const void *key, int length);
	int Encrypt(const void *plaintext, int length, void *cyphertext) const;
	int Decrypt(const void *cyphertext, int length, void *plaintext) const;

private:
	enum { ROUNDS = 16 };
	static const uint32_t P_Init[ROUNDS + 2];
	static const uint32_t S_Init[4][256];

	bool IsKeyed = false;
	uint32_t P_Encrypt[ROUNDS + 2];
	uint32_t P_Decrypt[ROUNDS + 2];
	uint32_t bf_S[4][256];

	void Clear_Key();
	void Process_Block(uint32_t &left, uint32_t &right, const uint32_t *ptable) const;
	int Process(const void *source, int length, void *output, const uint32_t *ptable) const;
};
