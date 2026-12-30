// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "timer.h"
#include "stimer.h"

class ConnManClass;

struct FrameSyncStruct {
	int frame;
	unsigned int sent;
	unsigned int recv;
	unsigned int lasttime;
	unsigned int response;
	unsigned int timing;

	FrameSyncStruct(void);
};

enum RetcodeType {
	RC_NORMAL,
	RC_PLAYER_READY,
	RC_SCENARIO_MISMATCH,
	RC_DOLIST_FULL,
	RC_SERIAL_PROCESSED,
	RC_PLAYER_LEFT,
	RC_HUNG_UP,
	RC_NOT_RESPONDING,
	RC_CANCEL,
	RC_DISCON_ABORT,
};

void __fastcall Send_FrameSync(ConnManClass *net, int cmd_count);
int __fastcall Send_Packets(ConnManClass *net, char *buf, int capacity, int max_ahead, int my_sent);
int __fastcall Process_Receive_Packet(ConnManClass *net, char *buf, int id, int length,
	FrameSyncStruct *their, BasicTimerClass<SystemTimerClass> *timer);
