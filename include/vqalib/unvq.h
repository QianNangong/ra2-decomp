// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

// All decoder pitches are in samples, not bytes. A sample is a palette index
// (mode 0) or an RGB555 word (modes 1 and 4) in the persistent codec frame.
using VQA_Block_Decoder = void __cdecl(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch);

VQA_Block_Decoder UnVQ1_C0_4x2;
VQA_Block_Decoder UnVQ1_C0_4x4;
VQA_Block_Decoder UnVQ1_C0_4x4_HALF;
VQA_Block_Decoder UnVQ1_C0_4x4_HALF_PACKED;
VQA_Block_Decoder UnVQ1_C0_4x8;
VQA_Block_Decoder UnVQ1_C0_8x4;
VQA_Block_Decoder UnVQ2_C0_4x2_TRANS;
VQA_Block_Decoder UnVQ2_C0_4x2_KEY;
VQA_Block_Decoder UnVQ2_C0_4x4_TRANS;
VQA_Block_Decoder UnVQ2_C0_4x4_KEY;
VQA_Block_Decoder UnVQ2_C0_4x4_TRANS_HALF;

VQA_Block_Decoder UnVQ1_C1_4x2;
VQA_Block_Decoder UnVQ1_C1_4x4;
VQA_Block_Decoder UnVQ1_C1_4x4_ALT;
VQA_Block_Decoder UnVQ2_C1_4x2;
VQA_Block_Decoder UnVQ2_C1_4x4;

VQA_Block_Decoder UnVQ1_C4_4x2;
VQA_Block_Decoder UnVQ1_C4_4x4;
VQA_Block_Decoder UnVQ2_C4_4x2;
VQA_Block_Decoder UnVQ2_C4_4x4;
