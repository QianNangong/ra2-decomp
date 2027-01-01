// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "game_driver.h"
#include "dbgprint.h"
#include "globals.h"
#include "movies.h"

namespace GameTest {
// The movie loop is synchronous. Drive this check by wall time so a stalled
// decoder still receives the activation message and reports the failure.
class MovieFocusCheck
{
public:
	explicit MovieFocusCheck(const BinkInfo &movie, bool title = false)
		: enabled((title ? Focus : FullMovies) && 1LL * movie.Frames * movie.FrameRateDiv >= 3LL * movie.FrameRate) {}

	void Poll(unsigned frame)
	{
		if (!enabled || frame < 3) return;
		if (!departed) {
			departed = frame;
			started = GetTickCount();
			SendMessage(MainWindow, WM_ACTIVATEAPP, FALSE, 0);
		} else if (!returned) {
			if (GetTickCount() - started < 750) return;
			returned = frame;
			if (GameInFocus || returned != departed) DebugString("TEST Bink invalid background pause\n");
			SendMessage(MainWindow, WM_ACTIVATEAPP, TRUE, 0);
		} else if (GameInFocus && frame > returned) {
			DebugString("TEST Bink focus frames %u -> %u -> %u\n", departed, returned, frame);
			enabled = false;
		}
	}

	~MovieFocusCheck()
	{
		if (!enabled) return;
		if (departed && !returned) SendMessage(MainWindow, WM_ACTIVATEAPP, TRUE, 0);
		DebugString("TEST Bink invalid focus transition\n");
	}

private:
	bool enabled;
	DWORD started = 0;
	unsigned departed = 0, returned = 0;
};
}
