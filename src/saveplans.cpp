// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#define INCLUDE_COM
#include "always.h"
#include "ftimer.h"
#include "geometry.h"
#include "rect.h"
#include "globals.h"
#include "planning.h"
#include "saveplans.h"
#include "savefields.h"
#include "swizzle.h"
#include "techno.h"

#include <unordered_set>

extern int PlanningPerHouseCounts[24];
void __fastcall Planning_Reset_State();
PlanningTokenClass * __fastcall Planning_New_Token(TechnoClass *owner);

namespace save {
namespace {
constexpr int MaxNodesPerToken = 16;

template<bool Reading>
struct PlanStream {
	IStream *stream;

	template<class T> bool field(T &value)
	{
		if constexpr (Reading) return SUCCEEDED(Read(stream, value));
		return SUCCEEDED(Write(stream, value));
	}
	template<class... T> bool fields(T &...values) { return (field(values) && ...); }

	template<class T> bool size(std::vector<T> &items, int limit = MaxEntries)
	{
		if constexpr (Reading) {
			int count = 0;
			if (FAILED(ReadCount(stream, count, limit))) return false;
			items.resize(count);
			return true;
		} else {
			return SUCCEEDED(WriteCount(stream, int(items.size()), limit));
		}
	}

	bool target(xTargetClass &value)
	{
		return fields(value.ID, value.RTTI) && value.RTTI < RTTI_COUNT;
	}

	bool packet(EventClass &event)
	{
		if (!field(event.Type)) return false;
		if (event.Type == EventClass::EMPTY) return true;
		bool executed = !Reading && event.IsExecuted;
		if (!fields(event.ID, event.Frame, executed)) return false;
		if constexpr (Reading) event.IsExecuted = executed;
		switch (event.Type) {
		case EventClass::MEGAMISSION: {
			auto &m = event.Data.MegaMission;
			return target(m.Whom) && fields(m.Mission, m.Slot) && target(m.Target) &&
				target(m.Destination) && target(m.Follow) && field(m.IsPlanningEvent);
		}
		case EventClass::MEGAMISSION_F: {
			auto &m = event.Data.MegaMission_F;
			return target(m.Whom) && field(m.Mission) && target(m.Target) &&
				target(m.Destination) && fields(m.Speed, m.MaxSpeed);
		}
		case EventClass::DEPLOY:
		case EventClass::SCATTER:
		case EventClass::IDLE:
			return target(event.Data.Target.Whom);
		default:
			return false;
		}
	}
};
} // namespace

bool Plans::Capture()
{
	planningMode = PlanningNodeClass::PlanningModeActive;
	std::copy_n(PlanningPerHouseCounts, ARRAY_SIZE(houseCounts), houseCounts);
	std::unordered_map<TechnoClass *, int> owners;
	std::unordered_map<PlanningNodeClass *, int> indices;
	auto &sourceNodes = PlanningNodeClass::PlanNodeArray;
	auto &sourceTokens = PlanningTokenClass::Tokens;
	for (int i = 0; i < sourceNodes.Count(); ++i) {
		if (!sourceNodes[i] || !indices.emplace(sourceNodes[i], i).second) return false;
	}
	for (int i = 0; i < sourceTokens.Count(); ++i) {
		auto *source = sourceTokens[i];
		if (!source || !source->OwnerUnit || !owners.emplace(source->OwnerUnit, i).second) return false;
		auto &token = tokens.emplace_back();
		token.owner = source->OwnerUnit;
		token.pending = source->EventPending;
		token.popped = source->Popped;
		token.firstNew = source->FirstNewIndex;
		token.loopCount = source->ClosedLoopNodeCount;
		token.loopStart = source->StepsToClosedLoop;
		token.newLoop = source->LoopIsNew;
		token.hasLooped = source->HasLooped;
		for (int j = 0; j < source->PlanningNodes.Count(); ++j) {
			auto found = indices.find(source->PlanningNodes[j]);
			if (found == indices.end()) return false;
			token.path.push_back(found->second);
		}
	}
	for (int i = 0; i < sourceNodes.Count(); ++i) {
		auto *source = sourceNodes[i];
		auto &node = nodes.emplace_back();
		node.frame = source->Id;
		node.color = source->Color;
		for (int j = 0; j < source->PlanningMembers.Count(); ++j) {
			auto *member = source->PlanningMembers[j];
			if (!member || !member->Packet) return false;
			auto found = owners.find(member->Owner);
			if (found == owners.end()) return false;
			node.members.push_back({found->second, *member->Packet});
		}
	}
	for (int i = 0; i < PlanningTokenClass::Technos.Count(); ++i) {
		auto found = owners.find(PlanningTokenClass::Technos[i]);
		if (found == owners.end()) return false;
		active.push_back(found->second);
	}
	for (int i = 0; i < PlanningTokenClass::OwnedEventVector.Count(); ++i)
		queued.push_back(*PlanningTokenClass::OwnedEventVector[i]);
	return true;
}

template<bool Reading>
bool Plans::Transfer(IStream *stream)
{
	PlanStream<Reading> io{stream};
	if (!io.fields(planningMode, houseCounts) || !io.size(tokens)) return false;
	int remaining = MaxEntries;
	for (auto &token : tokens) {
		if constexpr (Reading) {
			unsigned id = 0;
			if (FAILED(ReadID(stream, id)) || !id || FAILED(Swizzler.RequestObject(id, &token.owner))) return false;
		} else if (FAILED(WriteID(stream, token.owner))) return false;
		if (!io.fields(token.pending, token.firstNew, token.loopCount, token.loopStart, token.newLoop, token.hasLooped) ||
			!io.packet(token.popped) || !io.size(token.path, MaxNodesPerToken)) return false;
		remaining -= int(token.path.size());
		if (remaining < 0) return false;
		for (int &index : token.path) if (!io.field(index)) return false;
	}
	remaining = MaxEntries - remaining;
	if (!io.size(nodes, remaining)) return false;
	for (auto &node : nodes) {
		if (!io.fields(node.frame, node.color) || !io.size(node.members, remaining)) return false;
		remaining -= int(node.members.size());
		for (auto &member : node.members) {
			if (!io.field(member.token) || !io.packet(member.packet)) return false;
		}
	}
	if (remaining || !io.size(active, int(tokens.size()))) return false;
	for (int &index : active) if (!io.field(index)) return false;
	if (!io.size(queued)) return false;
	for (auto &event : queued) if (!io.packet(event)) return false;
	return true;
}

bool Plans::Validate() const
{
	std::unordered_set<TechnoClass *> units;
	for (int i = 0; i < Technos.Count(); ++i) units.insert(Technos[i]);
	std::vector<bool> listed(tokens.size(), false);
	std::unordered_set<uint64_t> links;
	auto key = [](unsigned unit, unsigned node) { return (uint64_t(unit) << 32) | node; };
	for (int index : active) {
		if (unsigned(index) >= tokens.size() || listed[index]) return false;
		listed[index] = true;
	}
	for (unsigned i = 0; i < tokens.size(); ++i) {
		auto &token = tokens[i];
		if (!token.owner || !units.erase(token.owner)) return false;
		for (int node : token.path) {
			if (unsigned(node) >= nodes.size() || !links.insert(key(i, node)).second) return false;
		}
	}
	for (unsigned i = 0; i < nodes.size(); ++i) {
		if (nodes[i].members.empty()) return false;
		for (auto &member : nodes[i].members) {
			if (!links.erase(key(member.token, i)) || member.packet.Type == EventClass::EMPTY) return false;
		}
	}
	return links.empty();
}

bool Plans::Save(IStream *stream)
{
	return Capture() && Validate() && Transfer<false>(stream);
}

bool Plans::Load(IStream *stream)
{
	return Transfer<true>(stream);
}

bool Plans::Restore()
{
	// Owner slots have been resolved by Swizzler.Reset at this point. Build
	// the complete graph before any branch asks its member for a neighbor.
	if (!Validate()) return false;
	Planning_Reset_State();
	auto &allNodes = PlanningNodeClass::PlanNodeArray;
	for (auto &source : nodes) {
		auto *node = new PlanningNodeClass(source.frame);
		node->Color = source.color;
		allNodes.Add(node);
		for (auto &member : source.members) {
			auto *item = new PlanningMemberClass;
			item->Owner = tokens[member.token].owner;
			item->Packet = new EventClass(member.packet);
			node->PlanningMembers.Add(item);
		}
	}
	for (auto &source : tokens) {
		auto *token = Planning_New_Token(source.owner);
		token->EventPending = source.pending;
		token->Popped = source.popped;
		token->FirstNewIndex = source.firstNew;
		token->ClosedLoopNodeCount = source.loopCount;
		token->StepsToClosedLoop = source.loopStart;
		token->LoopIsNew = source.newLoop;
		token->HasLooped = source.hasLooped;
		for (int index : source.path) token->PlanningNodes.Add(allNodes[index]);
	}
	for (int index : active) PlanningTokenClass::Technos.Add(tokens[index].owner);
	for (auto &event : queued) PlanningTokenClass::OwnedEventVector.Add(new EventClass(event));
	PlanningNodeClass::PlanningModeActive = planningMode;
	std::copy_n(houseCounts, ARRAY_SIZE(houseCounts), PlanningPerHouseCounts);
	for (int i = 0; i < allNodes.Count(); ++i) allNodes[i]->Rebuild();
	return true;
}

} // namespace save
