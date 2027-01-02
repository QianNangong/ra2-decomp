// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2027 ra2-decomp contributors
#pragma once

#include "display_viewport.h"
#include <cstdint>
#include <cstring>

namespace Display {
// Exclusive right and bottom, like a Direct2D bitmap upload.
struct Region {
	int left, top, right, bottom;
	int Area() const { return (right - left) * (bottom - top); }
	Region Union(const Region &r) const
	{
		return {left < r.left ? left : r.left, top < r.top ? top : r.top,
			right > r.right ? right : r.right, bottom > r.bottom ? bottom : r.bottom};
	}
};

// Relative to the last complete image of the same tactical viewport.
struct Scroll {
	int dx = 0, dy = 0, width = 0, height = 0;
	bool Active() const { return dx || dy; }
	Region Source() const
	{
		return {dx < 0 ? -dx : 0, dy < 0 ? -dy : 0,
			width - (dx > 0 ? dx : 0), height - (dy > 0 ? dy : 0)};
	}
};

// A 32-bit mask covers 256 horizontal pixels of one tile band. A raw
// lock invalidates everything. Bounds on individual draws are conservative,
// so this never needs to predict which sprites will move or become hidden.
class Damage {
public:
	static constexpr int Limit = MaxDimension;
	static constexpr int TileW = 8, TileH = 16;

private:
	using Mask = std::uint32_t;
	static constexpr int Chunk = 32 * TileW;
	static_assert(Limit % Chunk == 0 && Limit % TileH == 0);
	Mask rows[Limit / Chunk][Limit / TileH] = {};
	bool full = false;
	bool empty = true;

public:
	bool Empty() const { return empty; }
	bool Full() const { return full; }
	void All() { full = true; empty = false; }
	void Clear()
	{
		std::memset(rows, 0, sizeof(rows));
		full = false;
		empty = true;
	}

	void Add(int x, int y, int width, int height)
	{
		if (full || width <= 0 || height <= 0) return;
		if (unsigned(x) >= Limit || unsigned(y) >= Limit || width > Limit - x || height > Limit - y) {
			All();
			return;
		}
		empty = false;
		const int first = x / Chunk, last = (x + width - 1) / Chunk;
		const int end = (y + height - 1) / TileH;
		for (int col = first; col <= last; ++col) {
			const auto left = col == first ? x % Chunk / TileW : 0;
			const auto right = col == last ? (x + width - 1) % Chunk / TileW : 31;
			const Mask bits = (~Mask(0) << left) & (~Mask(0) >> (31 - right));
			for (int i = y / TileH; i <= end; ++i) rows[col][i] |= bits;
		}
	}

	void Merge(const Damage &other)
	{
		if (full || other.empty) return;
		if (other.full) {
			All();
			return;
		}
		empty = false;
		for (int col = 0; col < Limit / Chunk; ++col)
			for (int i = 0; i < Limit / TileH; ++i) rows[col][i] |= other.rows[col][i];
	}

	void AddEdges(const Scroll &s)
	{
		if (s.dx < 0) Add(s.width + s.dx, 0, -s.dx, s.height);
		if (s.dx > 0) Add(0, 0, s.dx, s.height);
		if (s.dy < 0) Add(0, s.height + s.dy, s.width, -s.dy);
		if (s.dy > 0) Add(0, 0, s.width, s.dy);
	}

	Damage Shifted(const Scroll &scroll) const
	{
		Damage result;
		Visit(scroll.width, scroll.height, [&](Region r) {
			int x = r.left + scroll.dx, y = r.top + scroll.dy;
			int right = r.right + scroll.dx, bottom = r.bottom + scroll.dy;
			if (x < 0) x = 0;
			if (y < 0) y = 0;
			if (right > scroll.width) right = scroll.width;
			if (bottom > scroll.height) bottom = scroll.height;
			result.Add(x, y, right - x, bottom - y);
		});
		return result;
	}

	// Adjacent identical masks form a single set of tall blits.
	template<class F>
	void Visit(int width, int height, F visit) const
	{
		if (empty || width <= 0 || height <= 0) return;
		if (full || width > Limit || height > Limit) {
			visit(Region{0, 0, width, height});
			return;
		}
		const int count = (height + TileH - 1) / TileH;
		for (int col = 0; col * Chunk < width; ++col) {
			const int remaining = width - col * Chunk;
			const Mask visible = remaining >= Chunk ? ~Mask(0) : ~Mask(0) >> (31 - (remaining - 1) / TileW);
			const Mask *band = rows[col];
			for (int i = 0; i < count;) {
				const int top = i * TileH;
				Mask bits = band[i++] & visible;
				if (!bits) continue;
				while (i < count && (band[i] & visible) == bits) ++i;
				const int bottom = i * TileH < height ? i * TileH : height;
				int x = col * Chunk;
				while (bits) {
					while (!(bits & 1)) { bits >>= 1; x += TileW; }
					const int left = x;
					do { bits >>= 1; x += TileW; } while (bits & 1);
					visit(Region{left, top, x < width ? x : width, bottom});
				}
			}
		}
	}
};

// Keep the number of driver calls bounded even for scattered effects. Merge
// nearby updates if the extra pixels cost less than another upload.
struct UploadPlan {
	static constexpr int Capacity = 6;
	Region regions[Capacity];
	int count = 0;
	int area = 0;

	void Add(Region r)
	{
		int index = 0, cost = LimitCost;
		for (int i = 0; i < count; ++i) {
			const auto combined = regions[i].Union(r);
			int extra = combined.Area() - regions[i].Area() - r.Area();
			if (extra < cost) {
				cost = extra;
				index = i;
			}
		}
		if (count < Capacity && cost > 16384) regions[count++] = r;
		else regions[index] = regions[index].Union(r);
	}

	UploadPlan(const Damage &damage, int width, int height)
	{
		damage.Visit(width, height, [this](Region r) { Add(r); });
		for (int i = 0; i < count; ++i) area += regions[i].Area();
		if (area >= width * height * 3 / 4 && count > 1) {
			count = 1;
			area = width * height;
			regions[0] = {0, 0, width, height};
		}
	}

private:
	static constexpr int LimitCost = Damage::Limit * Damage::Limit + 1;
};
}
