// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "session.h"

namespace lan {
// The Serial field in the shared lobby packet carries an ephemeral session
// ID on LAN. The online account protocol has its own independent lifecycle.
bool New_Session_ID(char (&id)[SERIAL_MAX]);
void Set_Join_Version(GlobalPacketType &packet, int rules, int art, int ai);
int Join_Error(const GlobalPacketType &packet, int rules, int art, int ai, unsigned &version);
}
