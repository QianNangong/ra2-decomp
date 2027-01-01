// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "map.h"
#include "savefields.h"
#include <climits>
#include <unordered_map>
#include <vector>

namespace save {

// Updating a block retires its old IDs and appends new ones. A flood fill
// after loading would renumber them, reorder neighbors and change diagonal
// costs. Equal-cost A* paths depend on that order. Keep the holes so that
// the next incremental update also allocates the same IDs.
template<bool Reading>
bool Subzones(Archive &archive, MapClass &map)
{
	const int stride = map.PlayRect.Width + map.PlayRect.Height + 1;
	if (!map.CellZones || !map.CellSubzones || map.ZoneCount <= 0 || stride <= 0 || stride > MAP_CELL_W ||
			map.CellZoneCount != stride * stride) return false;

	auto field = [&](auto &value) {
		if constexpr (Reading) return SUCCEEDED(Read(&archive, value));
		else return SUCCEEDED(Write(&archive, value));
	};
	for (int level = SUBZONE_COARSE; level >= SUBZONE_FINE; --level) {
		auto &nodes = map.SubzoneTracking[level];
		const int count = map.SubzoneTrackingEntryCount[level];
		// CellSubzoneStruct and the pathfinder both use signed short indices.
		if (count < 1 || count > SHRT_MAX + 1) return false;
		if constexpr (Reading) {
			nodes.Clear();
			if (!nodes.Resize(count)) return false;
			nodes.Set_Active(count);
			nodes[0].Passability = PASSABLE_OUTSIDE;
		} else if (nodes.Count() != count) return false;

		// The live zone grid and the hierarchical pathfinder are updated
		// independently. A floating crate can change one cell from WATER to
		// NO without splitting the cached water node. Preserve that snapshot
		// rather than changing the paths of other units after a load.
		std::vector<int> first(count, -1);
		std::vector<bool> parent_seen(count, false);
		int unpartitioned = 0;
		for (int i = 0; i < map.CellZoneCount; ++i) {
			auto &cell = map.CellSubzones[i];
			const auto &zone = map.CellZones[i];
			if (zone.Passability >= PASSABLE_COUNT || zone.ZoneID >= map.ZoneCount) return false;
			auto &id = cell.SubzoneID[level];
			if (zone.Passability == PASSABLE_OUTSIDE) {
				if constexpr (Reading) {
					cell.ZoneID = 0;
					cell.Height = zone.Height;
					id = 0;
				}
				continue;
			}
			if (!field(id)) return false;
			// This cached flood-fill label can predate a global renumbering.
			// It is compared for equality, never used to index the live Zones.
			if (level == SUBZONE_COARSE && (!field(cell.ZoneID) || !field(cell.Height) ||
					static_cast<unsigned short>(cell.ZoneID) > map.CellZoneCount)) return false;
			// An oversized partition is disabled as a whole. Its active
			// cells still have explicit zero IDs, and it has no edges.
			if (count == 1) {
				if (id != 0) return false;
				++unpartitioned;
				continue;
			}
			if (id <= 0 || id >= count) return false;
			auto &node = nodes[id];
			if (first[id] < 0) {
				first[id] = i;
				unsigned char terrain = 0;
				if constexpr (!Reading) {
					if (node.Passability < 0 || node.Passability >= PASSABLE_OUTSIDE) return false;
					terrain = static_cast<unsigned char>(node.Passability);
				}
				if (!field(terrain) || terrain >= PASSABLE_OUTSIDE) return false;
				if (level != SUBZONE_COARSE && !field(node.ParentSubzoneID)) return false;
				if constexpr (Reading) {
					node.Passability = static_cast<PassabilityType>(terrain);
					node.ThreatRegion = map.Cell_Region(Cell(i % stride, i / stride));
					node.Connections.Set_Growth_Step(16);
				}
			} else {
				const int origin = first[id];
				const int shift = level + 1;
				if (((origin % stride) >> shift) != ((i % stride) >> shift) ||
						((origin / stride) >> shift) != ((i / stride) >> shift)) return false;
			}
			// A coarser block can be refreshed without rebuilding all of its
			// children. Check the saved parent against every member of this node.
			if (level != SUBZONE_COARSE && node.ParentSubzoneID == cell.SubzoneID[level + 1])
				parent_seen[id] = true;
		}
		if (unpartitioned && unpartitioned <= SHRT_MAX) return false;

		// A repaired bridge adds all three lanes. Several lanes can share
		// both endpoints, so keep their order and match the reverse edges
		// by multiplicity and cost. Bit 15 holds the cost flag.
		std::unordered_map<unsigned, int> pending;
		int budget = MaxEntries;
		// An entrance at the edge of the playable area can link to zero,
		// the permanent outside node. Other empty slots are retired IDs.
		for (int i = 0; i < count; ++i) {
			if (i && first[i] < 0) continue;
			if (i && level != SUBZONE_COARSE && !parent_seen[i]) return false;
			auto &edges = nodes[i].Connections;
			int size = edges.Count();
			if (!field(size) || size < 0 || size > budget) return false;
			if (unpartitioned && size) return false;
			budget -= size;
			if constexpr (Reading) {
				// Even a list of entirely self-directed pairs consumes one
				// packed word per two entries.
				if (size_t((size + 1) / 2) > archive.Remaining() / sizeof(unsigned short)) return false;
				if (size && !edges.Resize(size)) return false;
				edges.Set_Active(size);
			}
			for (int j = 0; j < size; ++j) {
				auto &edge = edges[j];
				unsigned short packed = 0;
				if constexpr (!Reading) {
					if (edge.SubzoneID < 0 || edge.SubzoneID >= count) return false;
					packed = static_cast<unsigned short>(edge.SubzoneID | (edge.IsCrossBlock ? 0x8000 : 0));
				}
				if (!field(packed)) return false;
				const int target = packed & 0x7fff;
				if (target >= count || (target && first[target] < 0)) return false;
				if constexpr (Reading) {
					edge.SubzoneID = target;
					edge.IsCrossBlock = (packed & 0x8000) != 0;
				}
				// Both ends of a bridge or tunnel can lie in one subzone.
				// Map registers both directions consecutively. Store this
				// pair once and restore the second slot in its original place.
				if (target == i) {
					if (++j >= size) return false;
					if constexpr (Reading) edges[j] = edge;
					else if (edges[j].SubzoneID != i || edges[j].IsCrossBlock != edge.IsCrossBlock) return false;
				} else if (i < target) {
					++pending[(unsigned(i) << 16) | packed];
				} else {
					auto it = pending.find((unsigned(target) << 16) | (packed & 0x8000) | i);
					if (it == pending.end()) return false;
					if (!--it->second) pending.erase(it);
				}
			}
		}
		if (!pending.empty()) return false;
	}
	return true;
}
}
