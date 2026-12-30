// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "rle.h"
#include <string.h>

// FUNCTION: GAMEMD 0x00661530
int RLEEngine::Compress(void const * source, void * dest, int length) const
{
	int outlen = 0;
	unsigned char const * sptr = (unsigned char const *) source;
	unsigned char * dptr = (unsigned char *)dest;
	while (length > 0) {
		if (*sptr == '\0') {
			int runcount = 0;
			while (runcount < length && runcount < 255 && sptr[runcount] == '\0') {
				runcount++;
			}

			if (dptr != NULL) {
				*dptr++ = '\0';
				*dptr++ = (unsigned char)runcount;
			}
			outlen += 2;
			sptr += runcount;
			length -= runcount;
		} else {
			if (dptr != NULL) {
				*dptr++ = *sptr++;
			} else {
				sptr++;
			}
			outlen++;
			length--;
		}
	}

	return(outlen);
}

// FUNCTION: GAMEMD 0x00661590
int RLEEngine::Line_Compress(void const * source, void * dest, int length) const
{
	if (dest != NULL) {
		auto *buffer = static_cast<unsigned char *>(dest);
		int complen = Compress(source, buffer + sizeof(unsigned short), length) + sizeof(unsigned short);
		const unsigned short stored = static_cast<unsigned short>(complen);
		memcpy(buffer, &stored, sizeof(stored));
		return(complen);
	}

	return(Compress(source, NULL, length) + sizeof(short));
}

// FUNCTION: GAMEMD 0x006615D0
int RLEEngine::Decompress(void const * source, void * dest, int length) const
{
	unsigned char * dptr = (unsigned char *)dest;
	unsigned char const * sptr = (unsigned char const *)source;

	while (length > 0) {
		unsigned char value = *sptr++;
		length--;
		if (value == '\0') {
			if (!length || !*sptr) return -1;
			int outlen = *sptr++;
			length--;
			while (outlen > 0) {
				*dptr++ = '\0';
				outlen--;
			}
		} else {
			*dptr++ = value;
		}
	}

	return(dptr - (unsigned char const *)dest);
}

// FUNCTION: GAMEMD 0x00661640
int RLEEngine::Line_Decompress(void const * source, void * dest) const
{
	if (!source || !dest) return -1;
	unsigned short length;
	memcpy(&length, source, sizeof(length));
	if (length < sizeof(length)) return -1;
	return Decompress(static_cast<const unsigned char *>(source) + sizeof(length), dest, length - sizeof(length));
}
