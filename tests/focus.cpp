// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Used only on the private smoke-test desktop.
#define INCLUDE_COM
#include "always.h"
#include "game_driver.h"
#include "../src/resources/resource_ids.h"
#include "dbgprint.h"
#include "ftimer.h"
#include "globals.h"
#include "rect.h"
#include "scenario.h"
#include "special.hh"
#include "windlg.h"
#include "xmouse.h"
#include <mmsystem.h>
#include <dsound.h>

extern void *GetPrimaryBuffer(void);

extern int AudioFocusLocks;
extern Mouse *MouseCursor;

namespace GameTest {
namespace {
constexpr UINT_PTR focusTimer = 63002;
enum class Stage { Idle, Inactive, Resuming, Finished };
Stage stage = Stage::Idle;
DWORD started;
int pausedFrame, locks;
bool primaryWasPlaying;

bool Primary_Playing()
{
	auto *buffer = static_cast<IDirectSoundBuffer *>(GetPrimaryBuffer());
	DWORD status = 0;
	return buffer && SUCCEEDED(buffer->GetStatus(&status)) &&
		(status & (DSBSTATUS_PLAYING | DSBSTATUS_BUFFERLOST)) == DSBSTATUS_PLAYING;
}

bool CheckMove(LONG x, LONG y)
{
	RECT target{x, y, x + 800, y + 600};
	const RECT original = target;
	SendMessage(MainWindow, WM_MOVING, 0, LPARAM(&target));
	return EqualRect(&original, &target) != FALSE;
}

void Activate(bool active)
{
	// Duplicate notifications must never stack two audio pauses.
	for (int i = 0; i < 2; ++i) SendMessage(MainWindow, WM_ACTIVATEAPP, active, 0);
}

void Resume(HWND dialog)
{
	if (HWND button = GetDlgItem(dialog, IDC_GOPTIONS_RESUME)) {
		PostMessage(dialog, WM_COMMAND, MAKEWPARAM(IDC_GOPTIONS_RESUME, BN_CLICKED), LPARAM(button));
	}
}

void Fail(const char *why)
{
	DebugString("TEST focus failed %s, stage %d, frame %d, active %d, menu %d, locks %d\n",
		why, int(stage), Frame, int(GameInFocus), WS_Top_Window_ID(), AudioFocusLocks);
	stage = Stage::Finished;
	KillTimer(MainWindow, focusTimer);
	if (!GameInFocus) Activate(true);
	if (WS_Top_Window_ID() == IDD_OPT_CTRL_SP) Resume(WS_Top_Window());
}

void CALLBACK Poll(HWND, UINT, UINT_PTR, DWORD)
{
	const DWORD now = GetTickCount();
	if (stage == Stage::Finished) return;
	if (now - started > 8000) return Fail("waiting for menu transition");

	if (stage == Stage::Resuming) {
		if (Frame > pausedFrame) Finish_Focus_Check();
		return;
	}

	if (Frame != pausedFrame || SpecialDialog != SDLG_NONE || WS_Top_Window()) return Fail("advanced or opened a menu while inactive");
	if (GameInFocus || AudioFocusLocks != locks + 1 || MouseCursor->Is_Captured()) return Fail("background activation or audio");
	if (now - started < 750) return;

	// Re-activation must resume this match without a synthetic Escape,
	// a click or user input. The timer also proves the message pump runs.
	Capture(L"unfocused.png");
	DebugString("TEST local focus held frame %d for %lu ms without a dialog\n", Frame, now - started);
	stage = Stage::Resuming;
	Activate(true);
}
}

bool Check_Open_Menu_Focus(HWND dialog)
{
	const int frame = Frame;
	const int audio = AudioFocusLocks;
	Activate(false);
	const bool paused = !GameInFocus && AudioFocusLocks == audio + 1 && WS_Top_Window() == dialog;
	Activate(true);
	return paused && GameInFocus && AudioFocusLocks == audio && Frame == frame && WS_Top_Window() == dialog &&
		SpecialDialog == SDLG_OPTIONS && !Scen->ElapsedTimer.Is_Active() && !MouseCursor->Is_Captured();
}

void Finish_Focus_Check()
{
	if (stage == Stage::Finished) return;
	if (stage != Stage::Resuming || Frame <= pausedFrame || !GameInFocus ||
		SpecialDialog != SDLG_NONE || WS_Top_Window() || !Scen->ElapsedTimer.Is_Active() ||
		AudioFocusLocks != locks || !MouseCursor->Is_Captured()) {
		return Fail("did not resume gameplay");
	}
	const bool playing = Primary_Playing();
	DebugString("TEST DirectSound primary playing before=%d after=%d\n", primaryWasPlaying, playing);
	if (primaryWasPlaying && !playing) return Fail("audio buffer stopped");
	stage = Stage::Finished;
	KillTimer(MainWindow, focusTimer);
	DebugString("TEST focus and movement checks complete\n");
}

void Begin_Focus_Check()
{
	if (stage != Stage::Idle) return;
	if (!GameInFocus || !MouseCursor || !Scen || SpecialDialog != SDLG_NONE || WS_Top_Window()) {
		return Fail("invalid initial state");
	}
	// Exercise the production WM_MOVING handler even on a single-monitor host.
	if (!CheckMove(-1630, -740) || !CheckMove(-250, 70) ||
		!CheckMove(GetSystemMetrics(SM_CXSCREEN) + 48, 20) ||
		!CheckMove(40, GetSystemMetrics(SM_CYSCREEN) + 64)) return Fail("primary monitor clamp");

	pausedFrame = Frame;
	primaryWasPlaying = Primary_Playing();
	locks = AudioFocusLocks;
	started = GetTickCount();
	stage = Stage::Inactive;
	// Losing focus during a map drag must also release Win32 capture.
	SetCapture(MainWindow);
	if (GetCapture() != MainWindow) return Fail("map capture");
	Activate(false);
	if (GameInFocus || SpecialDialog != SDLG_NONE || WS_Top_Window() || AudioFocusLocks != locks + 1 ||
		GetCapture() == MainWindow) {
		return Fail("lost deactivation");
	}
	if (!SetTimer(MainWindow, focusTimer, 20, Poll)) return Fail("timer");
}
}
