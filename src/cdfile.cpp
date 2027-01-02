// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "frame_timing.h"
#include "cdfile.h"
#include "diskswap.h"
#include "wstring.h"
#include <math.h>
#include <string>


HANDLE FindFileHandle = INVALID_HANDLE_VALUE;

CDFileClass::SearchDriveType * CDFileClass::First = NULL;
int CDFileClass::CurrentCDDrive = 0;
int CDFileClass::LastCDDrive = 0;
char CDFileClass::RawPath[512] = { 0 };

// FUNCTION: GAMEMD 0x0047A9D0
CDFileClass::CDFileClass(char const * filename) :
	IsDisabled(false)
{
	CDFileClass::Set_Name(filename);
}

// FUNCTION: GAMEMD 0x0047AA00
CDFileClass::CDFileClass(Wstring const & filename) :
	IsDisabled(false)
{
	CDFileClass::Set_Name(filename.text());
}

// FUNCTION: GAMEMD 0x0047AA30
CDFileClass::CDFileClass(void) :
	IsDisabled(false)
{
}

// FUNCTION: GAMEMD 0x0047AA50
int Is_Disk_Inserted(int disk)
{
	WIN32_FIND_DATA fb;
	HANDLE file_handle;

	char	scan[] = "?:\\*.*";

	scan[0] = (char)('A' + disk);

	file_handle = FindFirstFile(scan, &fb);
	if (file_handle == INVALID_HANDLE_VALUE) {
		return(false);
	}
	FindClose(file_handle);
	return(true);
}

// FUNCTION: GAMEMD 0x0047AAB0
int CDFileClass::Open(int rights)
{
	if (FromMedia && (rights & WRITE)) return false;
	if (BASECLASS::Open(rights)) return true;
	return rights == READ && Try_Media() && BASECLASS::Open(READ);
}

bool CDFileClass::Try_Media(void)
{
	FrameTiming::Scope measure(FrameTiming::Media);
	if (IsDisabled || SkipCDCheck || !File_Name() || !*File_Name()) return false;
	const std::string name(File_Name());
	if (name.front() == '\\' || name.front() == '/' || name.find(':') != std::string::npos ||
		name.find("..\\") != std::string::npos || name.find("../") != std::string::npos) return false;

	// A drive without a disc must not open a system-wide error dialog.
	DWORD previous = 0;
	const BOOL changed = SetThreadErrorMode(GetThreadErrorMode() | SEM_FAILCRITICALERRORS, &previous);
	auto search = [&](const char *root) {
		const std::string path = root + name;
		if (path.size() >= MAX_PATH || !RawFileClass(path.c_str()).Is_Available()) return false;
		if (!BASECLASS::Set_Name(path.c_str())) return false;
		FromMedia = true;
		return true;
	};
	bool found = false;
	for (auto *p = First; !found && p; p = static_cast<SearchDriveType *>(p->Next)) {
		found = search(p->Path) || search((std::string(p->Path) + "MIXFILES\\").c_str());
	}
	if (!found) {
		const DWORD drives = GetLogicalDrives();
		char root[] = "A:\\";
		for (int drive = 0; drive < 26 && !found; ++drive) {
			if (!(drives & (1u << drive))) continue;
			root[0] = char('A' + drive);
			if (GetDriveTypeA(root) != DRIVE_CDROM) continue;
			found = search(root) || search((std::string(root) + "MIXFILES\\").c_str());
			if (found) Set_CD_Drive(drive);
		}
	}
	if (changed) SetThreadErrorMode(previous, nullptr);
	return found;
}

// FUNCTION: GAMEMD 0x0047AAC0
void CDFileClass::Refresh_Search_Drives (void)
{
	char paths[sizeof(RawPath)];
	strcpy_s(paths, RawPath);
	Clear_Search_Drives();
	Set_Search_Drives(paths);
}

// FUNCTION: GAMEMD 0x0047AB10
int CDFileClass::Set_Search_Drives(char * pathlist)
{
	bool found = false;

	if (!pathlist) return(0);

	char *copy_pathlist = strdup(pathlist);

	if (!copy_pathlist) return 1;
	if (pathlist != RawPath) {
		if (strlen(RawPath) + strlen(copy_pathlist) + 2 > sizeof(RawPath)) {
			free(copy_pathlist);
			return 1;
		}
		if (*RawPath) strcat(RawPath, ";");
		strcat(RawPath, copy_pathlist);
	}

	char const * ptr = strtok(copy_pathlist, ";");
	while (ptr != NULL) {
		if (*ptr && strlen(ptr) < MAX_PATH - 1) {
			char path[MAX_PATH];

			strcpy(path, ptr);
			switch (path[strlen(path)-1]) {
				case '/':
				case '\\':
					break;

				default:
					strcat(path, "\\");
					break;
			}

#if RA2_REQUIRE_CD
			if (strncmp(path, "?:", 2) == 0) {
				if (CurrentCDDrive) {
					found = true;
					if (DiskSwap::Get_Disk_ID(CurrentCDDrive, 2*60) > -1) {
						path[0] = (char)(CurrentCDDrive + 'A');
						Add_Search_Drive(path);
					}
				}
				ptr = strtok(NULL, ";");
				continue;
			}

			int drive = path[0] - 'A';
			if (drive > 0 && drive < 26 && DiskSwap::Get_Disk_ID(drive, 2*60) >= DISK_FIRST) {
				found = true;
				Add_Search_Drive(path);
			}
#else
			if (strncmp(path, "?:", 2) != 0) {
				Add_Search_Drive(path);
				found = true;
			}
#endif
		}
		ptr = strtok(NULL, ";");
	}

	free(copy_pathlist);

	if (!found) return(1);
	return(0);
}

// FUNCTION: GAMEMD 0x0047AD50
void CDFileClass::Add_Search_Drive(char *path)
{
	SearchDriveType *srch;
	srch	= new SearchDriveType;

	srch->Path = strdup(path);
	srch->Next = NULL;

	if (!First) {
		First = srch;
	} else {
		SearchDriveType * chain = First;

		while (chain->Next) {
			chain = (SearchDriveType *)chain->Next;
		}
		chain->Next = srch;
	}
}

// FUNCTION: GAMEMD 0x0047ADA0
void CDFileClass::Set_CD_Drive (int drive)
{
	LastCDDrive = CurrentCDDrive;
	CurrentCDDrive = drive;
}

// FUNCTION: GAMEMD 0x0047ADC0
void CDFileClass::Clear_Search_Drives(void)
{
	SearchDriveType	* chain;

	chain = First;
	while (chain) {
		SearchDriveType	*next;

		next = (SearchDriveType *)chain->Next;
		if (chain->Path) {
			free((char *)chain->Path);
		}
		delete chain;

		chain = next;
	}
	First = nullptr;
	RawPath[0] = '\0';
}

// FUNCTION: GAMEMD 0x0047AE10
char const * CDFileClass::Set_Name(char const *filename)
{
	// A stream can be reopened with its own File_Name(). Keep the search
	// result read-only, even when the alternate media is a writable folder.
	if (FromMedia && filename && File_Name() && !_stricmp(filename, File_Name())) return File_Name();
	if (!BASECLASS::Set_Name(filename)) return nullptr;
	FromMedia = false;
#if RA2_REQUIRE_CD
	if (IsDisabled || !First || BASECLASS::Is_Available()) return(File_Name());
	const std::string requested(File_Name());
	SearchDriveType * srch = First;

	while (srch) {
		const std::string path = srch->Path + requested;
		if (path.size() < MAX_PATH && RawFileClass(path.c_str()).Is_Available() && BASECLASS::Set_Name(path.c_str())) {
			FromMedia = true;
			return(File_Name());
		}
		srch = (SearchDriveType *)srch->Next;
	}
#endif
	return(File_Name());
}

// FUNCTION: GAMEMD 0x0047AF10
int CDFileClass::Open(char const *filename, int rights)
{
	CDFileClass::Close();
	if (!filename) {
		Error(ENOENT, false);
		return false;
	}
	if (IsDisabled || (rights & WRITE)) {
		if (FromMedia && File_Name() && !_stricmp(filename, File_Name())) {
			return !(rights & WRITE) && BASECLASS::Open(rights);
		}
		FromMedia = false;

		BASECLASS::Set_Name( filename );
		return( BASECLASS::Open( rights ) );
	}
	Set_Name(filename);
	return CDFileClass::Open(rights);
}

namespace {
std::string found_directory;

bool Accept_Match(char *result, WIN32_FIND_DATAA const &entry)
{
	if (entry.dwFileAttributes & (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_DIRECTORY |
		FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) return false;
	if (found_directory.size() + strlen(entry.cFileName) >= MAX_PATH) return false;
	strcpy_s(result, MAX_PATH, found_directory.c_str());
	strcat_s(result, MAX_PATH, entry.cFileName);
	return true;
}
}

// FUNCTION: GAMEMD 0x0047AF70
bool CDFileClass::Find_First_File(char *fname)
{
	Find_Close();
	if (!fname || !*fname) return false;
	auto find = [&](std::string const &pattern) {
		if (pattern.size() >= MAX_PATH) return false;
		WIN32_FIND_DATAA entry;
		FindFileHandle = FindFirstFileA(pattern.c_str(), &entry);
		if (FindFileHandle == INVALID_HANDLE_VALUE) return false;
		found_directory = pattern.substr(0, pattern.find_last_of("\\/") + 1);
		do {
			if (Accept_Match(fname, entry)) return true;
		} while (FindNextFileA(FindFileHandle, &entry));
		Find_Close();
		return false;
	};
	if (find(fname)) return true;
	for (auto drive = First; drive; drive = static_cast<SearchDriveType *>(drive->Next)) {
		if (find(std::string(drive->Path) + fname)) return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x0047B0C0
bool CDFileClass::Find_Next_File(char *buffer)
{
	if (!buffer || FindFileHandle == INVALID_HANDLE_VALUE) return false;
	WIN32_FIND_DATAA entry;
	while (FindNextFileA(FindFileHandle, &entry)) {
		if (Accept_Match(buffer, entry)) return true;
	}
	buffer[0] = '\0';
	return false;
}

// FUNCTION: GAMEMD 0x0047B130
void CDFileClass::Find_Close(void)
{
	if (FindFileHandle != INVALID_HANDLE_VALUE) {
		FindClose(FindFileHandle);
		FindFileHandle = INVALID_HANDLE_VALUE;
	}
}
