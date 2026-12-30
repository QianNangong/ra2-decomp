// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#pragma once
#include <cstddef>

enum class DownloadKind { Scenario, Preview, RandomImage };

bool Get_File_From_Host(char *name, size_t capacity, int gametype, bool show_progress, DownloadKind kind);
bool Send_Remote_File(char const *name, int gametype, bool send_to_all, bool show_progress);
bool Find_Local_Scenario(char *filename, unsigned length, char *digest, bool official, bool checkcd);
