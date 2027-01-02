// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2027 ra2-decomp contributors
#include "frame_timing.h"
#include <cstdio>

namespace FrameTiming {
bool logging;
namespace {
	FILE *stream;
	LARGE_INTEGER frequency;
	Sample current;
	bool inFrame;
	LONGLONG lastEnd, lastSubmit;
	bool afterMessage;

	// Summarize once a second. Keep detail around hitches and message changes.
	// No per-frame file I/O, command line, player or network information.
	struct Interval {
		LONGLONG total, longest, longestGap, stages[Count];
		int worstFrame, lastFrame, gapFrame;
		unsigned frames, presents;
		unsigned long long pixels;
	} interval;

	double Ms(LONGLONG ticks) { return ticks * 1000.0 / frequency.QuadPart; }
}

void EnableLog(bool ra2)
{
	if (stream || !QueryPerformanceFrequency(&frequency)) return;
	stream = std::fopen(ra2 ? "RA2-frames.log" : "YR-frames.log", "a");
	if (!stream) return;
	logging = true;
	SYSTEMTIME t;
	GetSystemTime(&t);
	std::fprintf(stream, "\n%04d-%02d-%02d %02d:%02d:%02d UTC  frame timings in ms, stages may overlap. Summaries give means, slow frames give ms/calls.\n",
		t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	std::fflush(stream);
}

void FocusEvent(bool foreground, int frame, LONGLONG begin)
{
	static LONGLONG lost;
	const auto end = Clock();
	if (!foreground) lost = begin;
	std::fprintf(stream, "focus %s frame=%d handler_ms=%.2f", foreground ? "gained" : "lost",
		frame, Ms(end - begin));
	if (foreground && lost) {
		std::fprintf(stream, " inactive_ms=%.2f", Ms(begin - lost));
		lost = 0;
	}
	std::fputc('\n', stream);
	std::fflush(stream);
	lastSubmit = 0;
}

// Capture the full transition, including idle gaps between animation events.
// No log writes in the input loop or between dismissal and the exit slide.
void ScoreEvent(ScorePhase phase)
{
	static LONGLONG start, ready, previous, longest, dismiss;
	const auto now = Clock();
	switch (phase) {
	case ScorePhase::Begin:
		start = now;
		break;
	case ScorePhase::Ready:
		ready = previous = now;
		longest = 0;
		break;
	case ScorePhase::Pump:
		if (now - previous > longest) longest = now - previous;
		previous = now;
		break;
	case ScorePhase::Dismiss:
		dismiss = now;
		break;
	case ScorePhase::Closed:
		std::fprintf(stream, "score enter_ms=%.2f longest_pump_ms=%.2f close_ms=%.2f\n",
			Ms(ready - start), Ms(longest), Ms(now - dismiss));
		std::fflush(stream);
		break;
	}
}

void FrameLog::Start()
{
	if (inFrame) return;
	inFrame = true;
	if (!active) {
		current = {};
		active = &current;
	}
	begin = Clock();
	// Menus, losing focus and work outside Main_Loop are distinct from a
	// long game frame. Do not charge these gaps to AI or to rendering.
	if (lastEnd && begin - lastEnd >= frequency.QuadPart / 10) {
		std::fprintf(stream, "gap before=%d ms=%.2f\n", number, Ms(begin - lastEnd));
		std::fflush(stream);
		begin = Clock();
		lastSubmit = 0;
	}
	active->lastSubmit = lastSubmit ? lastSubmit : begin;
}

void FrameLog::Report()
{
	const auto now = Clock();
	lastEnd = ending ? 0 : now;
	const auto ticks = now - begin;
	const auto &s = *active;
	if (active == &current) active = nullptr;
	inFrame = false;

	lastSubmit = ending ? 0 : s.lastSubmit;
	const bool slow = ticks >= frequency.QuadPart / 10;
	// Logic queues and removes text after drawing. Keep the following
	// tick too, where the changed message actually reaches the display.
	const bool changed = s.calls[MessageAdd] || s.expired;
	const bool detail = slow || changed || afterMessage;
	afterMessage = changed && !ending;
	if (detail) {
		std::fprintf(stream, "%s frame=%d ms=%.2f presents=%u uploads=%u pixels=%u",
			ending ? "ending" : slow ? "slow" : "message", number, Ms(ticks), s.presents, s.uploads, s.pixels);
		std::fprintf(stream, " submit_gap_ms=%.2f expired=%u", Ms(s.longestGap), s.expired);
		for (int i = 0; i < Count; ++i) {
			if (s.calls[i]) std::fprintf(stream, " %s=%.2f/%u", Names[i], Ms(s.elapsed[i]), s.calls[i]);
		}
		std::fputc('\n', stream);
	}
	if (!ending) {
		interval.total += ticks;
		interval.lastFrame = number;
		if (ticks > interval.longest) {
			interval.longest = ticks;
			interval.worstFrame = number;
		}
		if (s.longestGap > interval.longestGap) {
			interval.longestGap = s.longestGap;
			interval.gapFrame = number;
		}
		for (int i = 0; i < Count; ++i) interval.stages[i] += s.elapsed[i];
		++interval.frames;
		interval.presents += s.presents;
		interval.pixels += s.pixels;
	}
	if (ending || interval.total >= frequency.QuadPart) {
		if (interval.frames) {
			const double ms = Ms(interval.total);
			std::fprintf(stream, "through=%d frames=%u presents=%u pixels=%llu ms=%.2f fps=%.1f worst=%.2f at=%d",
				interval.lastFrame, interval.frames, interval.presents, interval.pixels, ms,
				ms ? interval.frames * 1000.0 / ms : 0.0, Ms(interval.longest), interval.worstFrame);
			std::fprintf(stream, " submit_gap_ms=%.2f gap_at=%d", Ms(interval.longestGap), interval.gapFrame);
			for (int i = 0; i < Count; ++i) {
				if (interval.stages[i]) std::fprintf(stream, " %s=%.3f", Names[i], Ms(interval.stages[i]) / interval.frames);
			}
			std::fputc('\n', stream);
		}
		interval = {};
	} else if (!detail) {
		return;
	}
	std::fflush(stream);
}
}
