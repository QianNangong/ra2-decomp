// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2027 ra2-decomp contributors
#pragma once

#include <windows.h>

namespace FrameTiming {
// The test driver and the optional -PERFLOG trace use the same boundaries.
// Workers never add time to the game thread's sample.
enum Stage {
	Input, Pan, Background, UI, Foreground, Composite, Logic, Queue, Callback,
	Upload, Draw, Timer, Terrain, Objects, Shroud, Buffer, Media, Audio, Path, Mouse, Speech, OpenFile, ReadFileData,
	MessageAdd, MessageList, MessageDraw,
#ifdef RA2_GAME_TESTS
	ShapeDraw, VoxelDraw, VoxelShadow, BitmapDraw, RLEDraw,
#endif
	Count
};

inline constexpr const char *Names[] = {
	"input", "pan", "background", "ui", "foreground", "composite", "logic", "queue", "callback",
	"upload", "draw", "timer", "terrain", "objects", "shroud", "buffer", "media", "audio", "path",
	"mouse", "speech", "open", "read",
	"message_add", "message_manage", "message_draw",
#ifdef RA2_GAME_TESTS
	"sprite_ms", "voxel_ms", "shadow_ms", "bitmap_ms", "rle_ms",
#endif
};
static_assert(sizeof(Names) / sizeof(*Names) == Count);

struct Sample {
	LONGLONG elapsed[Count] = {};
	unsigned calls[Count] = {};
	unsigned presents = 0, uploads = 0, pixels = 0, expired = 0;
	LONGLONG lastSubmit = 0, longestGap = 0;
};

inline thread_local Sample *active = nullptr;

inline LONGLONG Clock()
{
	LARGE_INTEGER counter;
	QueryPerformanceCounter(&counter);
	return counter.QuadPart;
}

class Scope {
	Sample *sample;
	Stage stage;
	LONGLONG begin;
	void Finish(LONGLONG now)
	{
		sample->elapsed[stage] += now - begin;
		++sample->calls[stage];
	}

public:
	explicit Scope(Stage s, bool enabled = true) : sample(enabled ? active : nullptr), stage(s), begin(sample ? Clock() : 0) {}
	~Scope() { if (sample) Finish(Clock()); }
	void Next(Stage s)
	{
		if (!sample) return;
		auto now = Clock();
		Finish(now);
		begin = now;
		stage = s;
	}
};

inline void RecordUpload(unsigned pixels)
{
	if (active) {
		++active->uploads;
		active->pixels += pixels;
	}
}

// Count completed submissions, including more than one in the same tick.
// Only the player log needs an extra clock read for presentation cadence.
inline void RecordPresent()
{
	if (!active) return;
	++active->presents;
	if (active->lastSubmit) {
		const auto now = Clock();
		const auto gap = now - active->lastSubmit;
		if (gap > active->longestGap) active->longestGap = gap;
		active->lastSubmit = now;
	}
}

void FocusEvent(bool foreground, int frame, LONGLONG begin);
enum class ScorePhase { Begin, Ready, Pump, Dismiss, Closed };
void ScoreEvent(ScorePhase phase);

void EnableLog(bool ra2);
extern bool logging;

class FrameLog {
	int number;
	LONGLONG begin = 0;
	bool ending = false;
	void Start();
	void Report();
public:
	explicit FrameLog(int n) : number(n) { if (logging) Start(); }
	void Ending() { ending = true; }
	~FrameLog() { if (begin) Report(); }
};
}
