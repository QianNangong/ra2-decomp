// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "lzostraw.h"
#include "assert.h"
#include "lzo.h"
#include <cstring>

// FUNCTION: GAMEMD 0x0055C720
LZOStraw::LZOStraw(CompControl control, int blocksize) :
		Control(control),
		Counter(0),
		Buffer(NULL),
		Buffer2(NULL),
		BlockSize(blocksize > 0 && blocksize <= 61440 ? blocksize : 8192)
{
	SafetyMargin = BlockSize < 256 ? 256 : BlockSize;
	Buffer = new char[BlockSize+SafetyMargin];
	Buffer2 = new char[BlockSize+SafetyMargin];
}

// FUNCTION: GAMEMD 0x0055C780
LZOStraw::~LZOStraw(void)
{
	delete [] Buffer;
	Buffer = NULL;

	delete [] Buffer2;
	Buffer2 = NULL;
}

// FUNCTION: GAMEMD 0x0055C7C0
int LZOStraw::Get(void * destbuf, int slen)
{
	int total = 0;

	if (Counter < 0 || destbuf == NULL || slen < 1) {
		return(0);
	}

	while (slen > 0) {
		if (Counter > 0) {
			int len = (slen < Counter) ? slen : Counter;
			if (Control == DECOMPRESS) {
				memmove(destbuf, &Buffer[BlockHeader.UncompCount-Counter], len);
			} else {
				memmove(destbuf, &Buffer2[(BlockHeader.CompCount+sizeof(BlockHeader))-Counter], len);
			}
			destbuf = ((char *)destbuf) + len;
			slen -= len;
			Counter -= len;
			total += len;
		}
		if (slen == 0) break;

		if (Control == DECOMPRESS) {
			if (BASECLASS::Get(&BlockHeader, sizeof(BlockHeader)) != sizeof(BlockHeader)) break;
			unsigned length = BlockHeader.UncompCount;
			if (length == 0 || length > unsigned(BlockSize) || BlockHeader.CompCount < 3
					|| BlockHeader.CompCount > BlockSize + SafetyMargin
					|| BASECLASS::Get(Buffer2, BlockHeader.CompCount) != BlockHeader.CompCount
					|| lzo1x_decompress((unsigned char *)Buffer2, BlockHeader.CompCount,
						(unsigned char *)Buffer, &length, nullptr) != LZO_E_OK
					|| length != BlockHeader.UncompCount) {
				Counter = -1;
				break;
			}
			Counter = BlockHeader.UncompCount;
		} else {
			BlockHeader.UncompCount = (unsigned short)BASECLASS::Get(Buffer, BlockSize);
			if (BlockHeader.UncompCount == 0) break;
			char *dictionary = new char [64*1024]();
			unsigned int length = BlockSize + SafetyMargin - sizeof(BlockHeader);
			lzo1x_1_compress ((unsigned char*)Buffer, BlockHeader.UncompCount, (unsigned char*)(&Buffer2[sizeof(BlockHeader)]), &length, dictionary);
			BlockHeader.CompCount = (unsigned short)length;
			delete [] dictionary;
			memmove(Buffer2, &BlockHeader, sizeof(BlockHeader));
			Counter = BlockHeader.CompCount+sizeof(BlockHeader);
		}
	}

	return(total);
}

// SYNTHETIC: GAMEMD 0x0055C990
// ??_GLZOStraw@@UAEPAXI@Z
