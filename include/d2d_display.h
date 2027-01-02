// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <windows.h>
#include "display_viewport.h"
#include "pixel32.h"

namespace Display {
	constexpr UINT PresentMessage = WM_APP + 0x273;

	bool SetMode(HWND window, int width, int height);
	bool SizeWindow(HWND window, int width, int height);
	void FitPosition(int &x, int &y, int width, int height, const RECT &work);
	void Shutdown();
	// Collect related writes on the window thread. The cursor can still
	// signal from its worker, and explicit animation presents still work.
	class FrameBatch {
		bool active;
	public:
		explicit FrameBatch(bool enable = true);
		~FrameBatch();
		FrameBatch(const FrameBatch &) = delete;
		FrameBatch &operator=(const FrameBatch &) = delete;
	};
	void FrameChanged();
	void Repaint();
	bool Flush();
	void FlushPending();
	void OnPresentMessage();
	class Damage;
	struct Scroll;
	bool Present(const Pixel32 *pixels, int width, int height, int stride, const Damage *changes = nullptr,
		const Scroll *scroll = nullptr);

	Viewport GetViewport(HWND window);
	bool FromScreen(HWND window, int &x, int &y);
	void SetCursorAt(HWND window, int x, int y);
	void TranslateMouse(MSG &message);
	POINT LogicalScreenPoint(LPARAM coordinates);
	HWND LogicalControlAt(POINT point);
	BOOL GetLogicalCursorPos(POINT *point);
}
