// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include <stddef.h>
#include "win.h"

struct IStream;
class SaveVersionInfo;

bool Get_Savefile_Info(char const * name, SaveVersionInfo * info);
bool Load_Game(const char *file_name);
bool Save_Game(const char *file_name, wchar_t const * descr, bool bargraph=false);
void Report_Save_Failure();

// SAVEGAME requests a save. Queue_AI publishes this flag to Main_Loop
// only on the agreed frame, after the corresponding orders have executed.
inline bool PendingLanSave = false;
extern unsigned int ExpectedGameVersion;
