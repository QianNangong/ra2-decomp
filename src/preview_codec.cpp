// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#include "always.h"
#include "preview_codec.h"
#include "dsurface.h"
#include "display_viewport.h"
#include "lzopipe.h"
#include "lzostraw.h"
#include "xpipe.h"
#include "xstraw.h"
#include <cstring>
#include <memory>

namespace PreviewCodec {
namespace {
	constexpr int Limit = 4096;
	constexpr int BlockSize = 8192;
	constexpr unsigned Magic = 0x32504d52; // RMP2, little endian.
	constexpr int HeaderSize = 3 * sizeof(unsigned);

	bool ValidDimensions(int width, int height)
	{
		return width > 0 && height > 0 && width <= Limit && height <= Limit;
	}

	int MaxPackedSize(int raw)
	{
		const int blocks = (raw + BlockSize - 1) / BlockSize;
		return raw + raw / 16 + blocks * (64 + 3 + 4);
	}

	bool Encode(const Surface &surface, std::vector<unsigned char> &bytes, bool network)
	{
		const int width = surface.Get_Width();
		const int height = surface.Get_Height();
		if (!ValidDimensions(width, height) || surface.Bytes_Per_Pixel() != sizeof(Pixel32)) return false;
		const int rowBytes = width * (network ? 4 : 3);
		const int header = network ? HeaderSize : 0;
		const int capacity = MaxPackedSize(height * rowBytes);
		bytes.resize(header + capacity);
		if (network) {
			const unsigned fields[] = {Magic, unsigned(width), unsigned(height)};
			memcpy(bytes.data(), fields, sizeof(fields));
		}
		BufferPipe sink(bytes.data() + header, capacity);
		LZOPipe compressor(LZOPipe::COMPRESS, BlockSize);
		compressor.Put_To(&sink);
		std::vector<unsigned char> row(rowBytes);
		auto *src = static_cast<const unsigned char *>(surface.Lock());
		if (!src) return false;
		int size = 0;
		for (int y = 0; y < height; ++y, src += surface.Stride()) {
			if (network) {
				size += compressor.Put(src, rowBytes);
			} else {
				auto *pixels = reinterpret_cast<const Pixel32 *>(src);
				for (int x = 0; x < width; ++x) {
					row[x * 3] = static_cast<unsigned char>(pixels[x] >> 16);
					row[x * 3 + 1] = static_cast<unsigned char>(pixels[x] >> 8);
					row[x * 3 + 2] = static_cast<unsigned char>(pixels[x]);
				}
				size += compressor.Put(row.data(), rowBytes);
			}
		}
		surface.Unlock();
		size += compressor.End();
		if (size <= 0 || size > capacity) return false;
		bytes.resize(header + size);
		return true;
	}

	DSurface *Decode(const void *bytes, int length, int width, int height, bool network)
	{
		if (!bytes || length <= 0 || !ValidDimensions(width, height)) return nullptr;
		const int rowBytes = width * (network ? 4 : 3);
		if (length > MaxPackedSize(rowBytes * height)) return nullptr;
		// Validate the complete sequence of LZO block lengths before allocating
		// a DIB. A short final block must not leave part of a previous image.
		const auto *p = static_cast<const unsigned char *>(bytes);
		int expected = height * rowBytes;
		for (int offset = 0; offset < length;) {
			if (length - offset < 4) return nullptr;
			const int compressed = p[offset] | (p[offset + 1] << 8);
			const int raw = p[offset + 2] | (p[offset + 3] << 8);
			offset += 4;
			if (raw <= 0 || raw > BlockSize || raw > expected || compressed < 3 || compressed > length - offset) return nullptr;
			expected -= raw;
			offset += compressed;
		}
		if (expected != 0) return nullptr;

		BufferStraw source(bytes, length);
		LZOStraw decompressor(LZOStraw::DECOMPRESS, BlockSize);
		decompressor.Get_From(&source);
		auto image = std::make_unique<DSurface>(width, height);
		std::vector<unsigned char> row(rowBytes);
		auto *dest = static_cast<unsigned char *>(image->Lock());
		if (!dest) return nullptr;
		for (int y = 0; y < height; ++y, dest += image->Stride()) {
			if (decompressor.Get(network ? dest : row.data(), rowBytes) != rowBytes) {
				image->Unlock();
				return nullptr;
			}
			if (!network) {
				auto *pixels = reinterpret_cast<Pixel32 *>(dest);
				for (int x = 0; x < width; ++x) {
					pixels[x] = Pack_RGB32(row[x * 3], row[x * 3 + 1], row[x * 3 + 2]);
				}
			}
		}
		image->Unlock();
		return image.release();
	}
}

int Capacity(int width, int height)
{
	return ValidDimensions(width, height) ? MaxPackedSize(width * height * 4) + HeaderSize : 0;
}

bool EncodeMap(const Surface &surface, std::vector<unsigned char> &bytes)
{
	return Encode(surface, bytes, false);
}

DSurface *DecodeMap(const void *bytes, int length, int width, int height)
{
	return Decode(bytes, length, width, height, false);
}

bool EncodeNetwork(const Surface &surface, std::vector<unsigned char> &bytes)
{
	if (!ValidDimensions(surface.Get_Width(), surface.Get_Height())) return false;
	int width = (surface.Get_Width() + 1) / 2;
	int height = (surface.Get_Height() + 1) / 2;
	if (width > NetworkLimit || height > NetworkLimit) {
		auto box = Display::Viewport::Fit(NetworkLimit, NetworkLimit, width, height);
		width = box.width;
		height = box.height;
	}
	DSurface thumbnail(width, height);
	return thumbnail.Blit_From(surface) && Encode(thumbnail, bytes, true);
}

DSurface *DecodeNetwork(const void *bytes, int length)
{
	if (!bytes || length <= HeaderSize) return nullptr;
	unsigned fields[3];
	memcpy(fields, bytes, HeaderSize);
	if (fields[0] != Magic || fields[1] > NetworkLimit || fields[2] > NetworkLimit) return nullptr;
	return Decode(static_cast<const unsigned char *>(bytes) + HeaderSize, length - HeaderSize, fields[1], fields[2], true);
}
}
