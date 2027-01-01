// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>

namespace AudioFocus {
// Check the current state again after Restore. A buffer can also be lost
// between GetStatus and Play. Try at most one restore on each activation.
template<class Buffer>
HRESULT ResumePrimary(Buffer &buffer)
{
	for (int attempt = 0; ; ++attempt) {
		DWORD status = 0;
		HRESULT result = buffer.GetStatus(&status);
		if (SUCCEEDED(result) && !(status & DSBSTATUS_BUFFERLOST)) {
			if (status & DSBSTATUS_PLAYING) return DS_OK;
			result = buffer.Play(0, 0, DSBPLAY_LOOPING);
			if (result != DSERR_BUFFERLOST) return result;
		} else if (FAILED(result) && result != DSERR_BUFFERLOST) {
			return result;
		}
		if (attempt != 0) return DSERR_BUFFERLOST;
		result = buffer.Restore();
		if (FAILED(result)) return result;
	}
}
}
