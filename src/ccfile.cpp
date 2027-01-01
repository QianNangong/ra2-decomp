// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "game_edition.h"
#include "win.h"
#include "rect.h"

#include "ccfile.h"

#include "_mixfile.h"
#include "assert.h"
#include "cd.h"
#include "mixfile.h"
#include "wstring.h"

#include <math.h>

// SYNTHETIC: GAMEMD 0x004739D0 SYMBOL
// _$E2

// What the last look for the file found.
#define FILE_UNCHECKED	0
#define FILE_FOUND		1
#define FILE_MISSING	2

// FUNCTION: GAMEMD 0x004739F0
CCFileClass::CCFileClass(char const * filename) :
	Position(0)
{
	Availability = FILE_UNCHECKED;
	CDFileClass::Set_Name(filename);
}

// FUNCTION: GAMEMD 0x00473A30
CCFileClass::CCFileClass(Wstring const & filename) :
	Position(0)
{
	Availability = FILE_UNCHECKED;
	char const * name = filename.text();
	Availability = FILE_UNCHECKED;
	CDFileClass::Set_Name(name);
}

// FUNCTION: GAMEMD 0x00473A80
CCFileClass::CCFileClass(void) :
	Position(0)
{
	Availability = FILE_UNCHECKED;
}

// FUNCTION: GAMEMD 0x00473AB0
void CCFileClass::Error(int, int, char const *)
{
#if RA2_REQUIRE_CD
	if (!SkipCDCheck) {
		CD().Force_Available(CD::Get_Required_Disk());
	}
#endif
}

bool CCFileClass::Require(void)
{
	for (;;) {
		if (Is_Available(true)) return true;
		if (!File_Name() || SkipCDCheck) return false;
		char message[MAX_PATH + 128];
		sprintf_s(message, "Required file missing: %.*s\nInsert the game disc or restore the file, then retry.",
			MAX_PATH, File_Name());
		if (MessageBoxA(MainWindow, message, Edition::WindowName(), MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY) return false;
	}
}

// FUNCTION: GAMEMD 0x00473AE0
int CCFileClass::Write(void const * buffer, int size)
{
	if (Is_Resident()) {
		Error(EACCES, false, File_Name());
		return 0;
	}
	return(BASECLASS::Write(buffer, size));
}

// FUNCTION: GAMEMD 0x00473B10
int CCFileClass::Read(void * buffer, int size)
{
	bool opened = false;

	if (!buffer || size <= 0) return 0;
	if (!Is_Open()) {
		if (!Open()) return 0;
		opened = true;
	}

	if (Is_Resident()) {
		int maximum = Data.Get_Size() - Position;
		size = maximum < size ? maximum : size;
		if (size) {
			memmove(buffer, (char *)Data + Position, size);
			Position += size;
		}
		if (opened) Close();
		return(size);
	}

	int s = BASECLASS::Read(buffer, size);
	if (opened) Close();
	return(s);
}

// FUNCTION: GAMEMD 0x00473BA0
int CCFileClass::Seek(int pos, int dir)
{
	if (Is_Resident()) {
		switch (dir) {
			case SEEK_END:
				Position = Data.Get_Size();
				break;
			case SEEK_SET:
				Position = 0;
				break;
			case SEEK_CUR:
			default:
				break;
		}
		const long long next = static_cast<long long>(Position) + pos;
		Position = next < 0 ? 0 : next > Data.Get_Size() ? Data.Get_Size() : int(next);
		return(Position);
	}
	return(BASECLASS::Seek(pos, dir));
}

// FUNCTION: GAMEMD 0x00473C00
int CCFileClass::Size(void)
{
	if (Is_Resident()) return Data.Get_Size();
	if (Is_Open()) return BASECLASS::Size();

	if (!BASECLASS::Is_Available()) {
		int length = 0;
		MFCD::Offset(File_Name(), NULL, NULL, NULL, &length);
		return(length);
	}
	return(BASECLASS::Size());
}

// FUNCTION: GAMEMD 0x00473C50
bool CCFileClass::Is_Available(int forced)
{
	if (!forced && Availability == FILE_FOUND) return true;
	if (Is_Open()) {
		Availability = FILE_FOUND;
		return(true);
	}
	if (MFCD::Offset(File_Name())) {
		Availability = FILE_FOUND;
		return(true);
	}
	if (BASECLASS::Is_Available() || (forced && Try_Media())) {
		Availability = FILE_FOUND;
		return(true);
	}
	Availability = FILE_MISSING;
	return(false);
}

// FUNCTION: GAMEMD 0x00473CD0
bool CCFileClass::Is_Open(void) const
{
	if (Is_Resident()) return(true);
	return(BASECLASS::Is_Open());
}

// FUNCTION: GAMEMD 0x00473CE0
void CCFileClass::Close(void)
{
	Data.Reset();
	Position = 0;
	BASECLASS::Close();
	Bias(0);
	Availability = FILE_UNCHECKED;
}

// FUNCTION: GAMEMD 0x00473D10
int CCFileClass::Open(int rights)
{
	Close();

	if ((rights & WRITE) || BASECLASS::Is_Available()) {
		return(BASECLASS::Open(rights));
	}

	MFCD * mixfile = NULL;
	void * pointer = NULL;
	int length = 0;
	int start = 0;
	if (!MFCD::Offset(File_Name(), &pointer, &mixfile, &start, &length)) {
		return BASECLASS::Open(rights);
	}
	if (pointer) {
		Data = ::Buffer(pointer, length);
		BiasStart = start;
		BiasLength = length;
		return true;
	}
	return mixfile && Open_Region(mixfile->Storage_Name(), start, length);
}

// FUNCTION: GAMEMD 0x00473E50
unsigned int CCFileClass::Get_Date_Time(void)
{
	if (BASECLASS::Is_Open()) return BASECLASS::Get_Date_Time();
	if (!File_Name()) return 0;
	MFCD *archive = nullptr;
	const char *path = File_Name();
	if ((Is_Resident() || !BASECLASS::Is_Available()) && MFCD::Offset(path, nullptr, &archive) && archive) {
		path = archive->Storage_Name();
	}
	RawFileClass physical(path);
	return physical.Open(READ) ? physical.Get_Date_Time() : 0;
}

// FUNCTION: GAMEMD 0x00473F00
bool CCFileClass::Set_Date_Time(unsigned int datetime)
{
	// Archive members have no independent timestamp.
	return !Is_Resident() && BASECLASS::Set_Date_Time(datetime);
}

// FUNCTION: GAMEMD 0x00473FC0
char const * CCFileClass::Set_Name(char const * filename)
{
	Availability = FILE_UNCHECKED;
	return(CDFileClass::Set_Name(filename));
}
