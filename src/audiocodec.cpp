// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

// SOS ADPCM routines derived from the game codec. Copyright (c) 1994, HMI, INC. All Rights Reserved.
#include "soscomp.h"
#include "vqalib/cmp.h"
#include <cstdint>
#include <cstring>
#include <vector>

namespace {
using Byte = unsigned char;

int Clamp(int value, int low, int high)
{
	return value < low ? low : value > high ? high : value;
}

int Decode_Frame(void const *source, void *dest, int count)
{
	static constexpr int delta2[] = {-2, -1, 0, 1};
	static constexpr int delta4[] = {-9, -8, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 8};
	if (!source || !dest || count <= 0) return 0;
	const Byte *input = static_cast<const Byte *>(source);
	Byte *out = static_cast<Byte *>(dest);
	Byte *end = out + count;
	int sample = 128;

	while (out < end) {
		const unsigned op = *input++;
		const unsigned kind = op >> 6;
		int length = (op & 63) + 1;
		if (kind < 2) {
			const int bits = kind ? 4 : 2;
			const int *delta = kind ? delta4 : delta2;
			const int mask = (1 << bits) - 1;
			while (length-- && out < end) {
				const unsigned packet = *input++;
				for (int shift = 0; shift < 8 && out < end; shift += bits) {
					sample = Clamp(sample + delta[(packet >> shift) & mask], 0, 255);
					*out++ = static_cast<Byte>(sample);
				}
			}
		} else if (kind == 2 && (op & 32)) {
			// The inline signed five-bit delta wraps. Packed deltas saturate.
			const int delta = int(op & 15) - int(op & 16);
			sample = static_cast<Byte>(sample + delta);
			*out++ = static_cast<Byte>(sample);
		} else {
			if (length > end - out) length = end - out;
			if (kind == 2) {
				memmove(out, input, length);
				input += length;
				sample = out[length - 1];
			} else {
				memset(out, sample, length);
			}
			out += length;
		}
	}
	return static_cast<int>(input - static_cast<const Byte *>(source));
}

constexpr int Steps[] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
	34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
	157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
	724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
	2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
	7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
	20350, 22385, 24623, 27086, 29794, 32767
};
constexpr int Index_Delta[] = {-1, -1, -1, -1, 2, 4, 6, 8};

struct Decoder {
	int sample;
	int index;
	int step;
	int packet = 0;
	int code = 0;
	int difference = 0;

	void Decode(const Byte *source, unsigned src_stride, Byte *dest, unsigned dst_stride, unsigned samples, bool wide)
	{
		for (unsigned i = 0; i < samples; ++i) {
			if (!(i & 1)) packet = source[(i >> 1) * src_stride];
			code = (packet >> ((i & 1) * 4)) & 15;

			difference = step >> 3;
			if (code & 4) difference += step;
			if (code & 2) difference += step >> 1;
			if (code & 1) difference += step >> 2;
			if (code & 8) difference = -difference;
			sample = Clamp(sample + difference, -32768, 32767);
			index = Clamp(index + Index_Delta[code & 7], 0, 88);
			step = Steps[index];

			if (wide) {
				dest[i * dst_stride] = static_cast<Byte>(sample);
				dest[i * dst_stride + 1] = static_cast<Byte>(sample >> 8);
			} else {
				dest[i * dst_stride] = static_cast<Byte>((sample >> 8) ^ 128);
			}
		}
	}
};

// Fast SOS and VQA store a byte offset into a 16-column table of two-byte entries.
void Decode_Plane(const Byte *source, Byte *dest, unsigned stride, unsigned samples, long &predicted, short &offset)
{
	const int index = Clamp(offset / 32, 0, 88);
	Decoder decoder{Clamp(predicted, -32768, 32767), index, Steps[index]};
	decoder.Decode(source, 1, dest, stride, samples, true);
	predicted = decoder.sample;
	offset = static_cast<short>(decoder.index * 32);
}
}

// FUNCTION: GAMEMD 0x007C5BC0
extern "C" int __cdecl Decompress_Frame(void *source, void *dest, int count)
{
	return Decode_Frame(source, dest, count);
}

// FUNCTION: GAMEMD 0x007C7F20
extern "C" long __cdecl AudioUnzap(void *source, void *dest, long count)
{
	return Decode_Frame(source, dest, count);
}

// FUNCTION: GAMEMD 0x007C6730
extern "C" void __cdecl sosCODECInitStream(_SOS_COMPRESS_INFO *info)
{
	info->dwPredicted = info->dwPredicted2 = 0;
	info->wIndex = info->wIndex2 = 0;
}

// FUNCTION: GAMEMD 0x007C6752
extern "C" unsigned long __cdecl sosCODECDecompressData(_SOS_COMPRESS_INFO *info, unsigned long bytes)
{
	if (!info || !info->lpSource || !info->lpDest || info->wBitSize != 16 || info->wChannels != 1) return 0;
	Decode_Plane(reinterpret_cast<const Byte *>(info->lpSource), reinterpret_cast<Byte *>(info->lpDest),
		2, bytes / 2, info->dwPredicted, info->wIndex);
	return bytes;
}

// FUNCTION: GAMEMD 0x007C6270
extern "C" void __cdecl General_sosCODECInitStream(_SOS_COMPRESS_INFO *info)
{
	sosCODECInitStream(info);
	info->wStep = info->wStep2 = Steps[0];
	info->dwSampleIndex = info->dwSampleIndex2 = 0;
}

// FUNCTION: GAMEMD 0x007C62AC
extern "C" unsigned long __cdecl General_sosCODECDecompressData(_SOS_COMPRESS_INFO *info, unsigned long bytes)
{
	if (!info || !info->lpSource || !info->lpDest) return 0;
	const unsigned channels = info->wChannels;
	if ((channels != 1 && channels != 2) || (info->wBitSize != 8 && info->wBitSize != 16)) return 0;
	const unsigned size = info->wBitSize / 8;
	const unsigned stride = size * channels;
	const unsigned samples = bytes / stride;
	const Byte *source = reinterpret_cast<const Byte *>(info->lpSource);
	Byte *dest = reinterpret_cast<Byte *>(info->lpDest);
	info->dwSampleIndex = info->dwSampleIndex2 = 0;
	if (!samples) return 0;

	// In the general codec, left and right packets alternate in the compressed stream.
	Decoder left{info->dwPredicted, info->wIndex, info->wStep};
	left.Decode(source, channels, dest, stride, samples, size == 2);
	info->dwSampleIndex = samples;
	info->dwPredicted = left.sample;
	info->dwDifference = left.difference;
	info->wIndex = static_cast<short>(left.index);
	info->wStep = static_cast<short>(left.step);
	info->wCodeBuf = static_cast<short>(left.packet);
	info->wCode = static_cast<short>(left.code);
	if (channels == 2) {
		Decoder right{info->dwPredicted2, info->wIndex2, info->wStep2};
		right.Decode(source + 1, channels, dest + size, stride, samples, size == 2);
		info->dwSampleIndex2 = samples;
		info->dwPredicted2 = right.sample;
		info->dwDifference2 = right.difference;
		info->wIndex2 = static_cast<short>(right.index);
		info->wStep2 = static_cast<short>(right.step);
		info->wCodeBuf2 = static_cast<short>(right.packet);
		info->wCode2 = static_cast<short>(right.code);
	}
	return samples * stride;
}

// FUNCTION: GAMEMD 0x007C7350
extern "C" void __cdecl VQA_sosCODECInitStream(_VQA_SOS_COMPRESS_INFO *info)
{
	*info = {};
}

// FUNCTION: GAMEMD 0x007C7371
extern "C" void __cdecl VQA_sosCODECDecompressData(void *src, void *dst, unsigned short bits,
	unsigned short channels, unsigned long bytes, _VQA_SOS_COMPRESS_INFO *info)
{
	if (!src || !dst || !info || !bytes || bits != 16 || (channels != 1 && channels != 2)) return;
	const unsigned stride = 2 * channels;
	if (bytes % stride || (channels == 2 && bytes % 8)) return;
	const unsigned samples = bytes / stride;
	const Byte *source = static_cast<const Byte *>(src);
	Byte *dest = static_cast<Byte *>(dst);
	std::vector<Byte> scratch;
	// The loader may stage the packed source in the tail of the output buffer.
	const unsigned packed_size = ((samples + 1) / 2) * channels;
	if (uintptr_t(src) - uintptr_t(dst) < bytes || uintptr_t(dst) - uintptr_t(src) < packed_size) {
		scratch.assign(source, source + packed_size);
		source = scratch.data();
	}
	Decode_Plane(source, dest, stride, samples, info->dwPredicted, info->wIndex);
	if (channels == 2) {
		Decode_Plane(source + packed_size / 2, dest + 2, stride, samples, info->dwPredicted2, info->wIndex2);
	}
}
