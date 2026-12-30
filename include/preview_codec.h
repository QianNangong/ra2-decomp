// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <vector>

class Surface;
class DSurface;

namespace PreviewCodec {
	// PreviewPack stores RGB triples. Transfers between matching game builds use
	// a full-color thumbnail with a header so dimensions travel with the pixels.
	constexpr int NetworkLimit = 512;
	int Capacity(int width, int height);
	bool EncodeMap(const Surface &surface, std::vector<unsigned char> &bytes);
	DSurface *DecodeMap(const void *bytes, int length, int width, int height);
	bool EncodeNetwork(const Surface &surface, std::vector<unsigned char> &bytes);
	DSurface *DecodeNetwork(const void *bytes, int length);
}
