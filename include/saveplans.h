// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "savearchive.h"
#include "event.h"

class TechnoClass;

namespace save {

// A shared node can belong to several units in unrelated positions in their
// queues. Capture both orders. Branches used to draw plans are derived data.
class Plans {
public:
	bool Save(IStream *stream);
	bool Load(IStream *stream);
	bool Restore();

private:
	struct Token {
		TechnoClass *owner = nullptr;
		std::vector<int> path;
		EventClass popped;
		int firstNew = -1;
		int loopCount = -1;
		int loopStart = -1;
		bool pending = false;
		bool newLoop = false;
		bool hasLooped = false;
	};
	struct Member {
		int token = -1;
		EventClass packet;
	};
	struct Node {
		int frame = 0;
		int color = -1;
		std::vector<Member> members;
	};

	std::vector<Token> tokens;
	std::vector<Node> nodes;
	std::vector<int> active;
	std::vector<EventClass> queued;
	int houseCounts[24]{};
	bool planningMode = false;

	bool Capture();
	bool Validate() const;
	template<bool Reading> bool Transfer(IStream *stream);
};

} // namespace save
