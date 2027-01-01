// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "data.h"
#include "resources/edition_resources.h"
#include "abuffer.h"
#include "ccfile.h"
#include "filesystem.h"
#include "wstring.h"
#include "zbuffer.h"
#include <new.h>

// SYNTHETIC: GAMEMD 0x004A3250 SYMBOL
// _$E2

HINSTANCE LanguageResources;

// FUNCTION: GAMEMD 0x004A3890
void * Load_Alloc_Data(FileClass & file)
{
	if (!file.Is_Available()) return nullptr;
	const int size = file.Size();
	if (size <= 0) return nullptr;
	char *bytes = new char[size];
	if (!bytes || file.Read(bytes, size) != size) {
		delete[] bytes;
		return nullptr;
	}
	return bytes;
}

// FUNCTION: GAMEMD 0x004A38D0
void * FileSystem::LoadWholeFileEx(char const * name, bool & allocated)
{
	allocated = false;
	void * loaded = (void *)LoadFile(name, false);
	if (loaded != NULL) return(loaded);

	CCFileClass file(name);
	void *ptr = Load_Alloc_Data(file);
	allocated = (ptr != NULL);
	return(ptr);
}

// FUNCTION: GAMEMD 0x004A3970
void * __fastcall Load_Cached_Or_Allocated_File_Wstring(Wstring const & name, bool * loaded)
{
	if (!loaded) return nullptr;
	return FileSystem::LoadWholeFileEx(name.text(), *loaded);
}

// FUNCTION: GAMEMD 0x004A3A10
int Load_Uncompress(FileClass & file, Buffer & uncomp_buff, Buffer & dest_buff, void * reserved_data)
{
	unsigned short	size;
	void	* sptr = uncomp_buff.Get_Buffer();
	void	* dptr = dest_buff.Get_Buffer();
	int	opened = false;
	CompHeaderType	header;

	if (!file.Is_Open()) {
		if (!file.Open()) {
			return(0);
		}
		opened = true;
	}

	file.Read(&size, sizeof(size));

	file.Read(&header, sizeof(header));
	size -= (unsigned short)sizeof(header);

	if (header.Skip) {
		size -= header.Skip;
		if (reserved_data) {
			file.Read(reserved_data, header.Skip);
		} else {
			file.Seek(header.Skip, SEEK_CUR);
		}
		header.Skip = 0;
	}

	if (uncomp_buff.Get_Buffer() == dest_buff.Get_Buffer()) {
		sptr = (char *)sptr + uncomp_buff.Get_Size()-(size+sizeof(header));
	}

	memmove(sptr, &header, sizeof(header));
	file.Read((char *)sptr + sizeof(header), size);

	size = (unsigned short) Uncompress_Data(sptr, dptr);

	if (opened) {
		file.Close();
	}
	return((int)size);
}

// FUNCTION: GAMEMD 0x004A3B30
int FUN_004A3B30(void)
{
	return(0);
}

// FUNCTION: GAMEMD 0x004A3B40
void const * Fetch_Resource(LPCSTR resname, LPCSTR restype)
{
	if (restype == RT_DIALOG) resname = EditionResources::Dialog(LanguageResources, resname);
	HRSRC handle = FindResource(LanguageResources, resname, restype);
	if (handle == NULL) {
		return(NULL);
	}

	HGLOBAL rhandle = LoadResource(LanguageResources, handle);
	if (rhandle == NULL) {
		return(NULL);
	}

	return(LockResource(rhandle));
}

// FUNCTION: GAMEMD 0x004A3B80
int Load_Picture(FileClass & file, Buffer & scratchbuf, Buffer & destbuf, unsigned char * palette, PicturePlaneType )
{
	return(Load_Uncompress(file, scratchbuf, destbuf,  palette ) / 8000);
}

// FUNCTION: GAMEMD 0x004A3BB0
void * Hires_Load(FileClass & file)
{
	return Load_Alloc_Data(file);
}

// FUNCTION: GAMEMD 0x004A3BF0
bool Init_Language_Resources(bool show_error)
{
	return(true);
}

// FUNCTION: GAMEMD 0x004A3C00
void Get_Language_Version(char * version_string)
{
	version_string[0] = '\0';
}
