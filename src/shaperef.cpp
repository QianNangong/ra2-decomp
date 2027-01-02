// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "msanim.h"
#include "shp_validation.h"
#include "ccfile.h"
#include "data.h"
#include <string.h>
#include <stdlib.h>

// SYNTHETIC: GAMEMD 0x0069E070 SYMBOL
// _$E2

SHPReference * SHPHead = NULL;
static SHPStruct * SHPCache = NULL;
static int SHPCacheSize = 0;
static int SHPCacheIndex = 0;
int SHPReferenceCount = 1;

// Owned SHP bytes have no C++ reference object. A file cannot use the
// in-memory reference marker or claim frames beyond the directory.
SHPStruct * SHPStruct::Load_Allocated(FileClass &file, bool *completeRows)
{
	char *data = static_cast<char *>(Load_Alloc_Data(file));
	if (!data || !ShapeValidation::File(reinterpret_cast<SHPStruct *>(data), file.Size(), completeRows)) {
		delete[] data;
		return nullptr;
	}
	return reinterpret_cast<SHPStruct *>(data);
}

// FUNCTION: GAMEMD 0x0069E090
void SHPStruct::Load(void)
{
	if (Flags == -1) {
		SHPReference * ref = (SHPReference *)this;
		if (!ref->Loaded) {
			CCFileClass file(ref->Filename);
			ref->Data = Load_Allocated(file, &ref->CompleteRows);
			ref->Loaded = ref->Data != nullptr;
		}
	}
}

// FUNCTION: GAMEMD 0x0069E100
void SHPStruct::Unload(void)
{
	if (Flags == -1) {
		SHPReference * ref = (SHPReference *)this;
		if (ref->Loaded) {
			delete[] reinterpret_cast<char *>(ref->Data);
			ref->Data = NULL;
			ref->Loaded = false;
			ref->CompleteRows = false;
		}
	}
}

// FUNCTION: GAMEMD 0x0069E180
void __fastcall SHPFreeAll(void)
{
	SHPUnloadAll();
	SHPReference * cur = SHPHead;
	while (cur) {
		SHPReference * next = cur->Next;
		delete cur;
		cur = next;
	}
	SHPHead = NULL;
}

// FUNCTION: GAMEMD 0x0069E210
void __fastcall SHPUnloadAll(void)
{
	for (SHPReference * cur = SHPHead; cur; cur = cur->Next) {
		cur->Unload();
	}
	if (SHPCache) {
		::operator delete(SHPCache);
		SHPCache = NULL;
		SHPCacheSize = 0;
		SHPCacheIndex = 0;
	}
}

// FUNCTION: GAMEMD 0x0069E320
void __fastcall SHPUnloadFrom(unsigned int level)
{
	for (SHPReference * cur = SHPHead; cur; cur = cur->Next) {
		if (cur->Reserved <= level) cur->Unload();
	}
	if (SHPCache) {
		::operator delete(SHPCache);
		SHPCache = NULL;
		SHPCacheSize = 0;
		SHPCacheIndex = 0;
	}
}

// FUNCTION: GAMEMD 0x0069E430
SHPReference::SHPReference(char const * filename)
{
	Index = SHPReferenceCount;
	SHPReferenceCount++;
	Filename = strdup(filename);
	Loaded = false;
	Data = NULL;
	Width = 0;
	Height = 0;
	Count = 0;
	CCFileClass file(Filename);
	if (!file.Is_Available() || file.Read(this, sizeof(SHPStruct)) != sizeof(SHPStruct) ||
		!ShapeValidation::Header(this, file.Size())) {
		Width = Height = Count = 0;
	}
	Flags = -1;
	Next = SHPHead;
	Prev = NULL;
	if (SHPHead) SHPHead->Prev = this;
	SHPHead = this;
	Reserved = 0;
}

// FUNCTION: GAMEMD 0x0069E500
SHPStruct::~SHPStruct(void)
{
	if (Flags == -1) {
		Unload();
		SHPReference * ref = (SHPReference *)this;
		if (ref->Next) ref->Next->Prev = ref->Prev;
		if (ref->Prev) ref->Prev->Next = ref->Next;
		else SHPHead = ref->Next;
		if (ref->Filename) {
			free(ref->Filename);
			ref->Filename = NULL;
		}
	}
}

// FUNCTION: GAMEMD 0x0069E580
SHPStruct * SHPStruct::GetData(void)
{
	if (Flags != -1) return this;
	SHPReference * ref = (SHPReference *)this;
	if (ref->Loaded) return ref->Data;
	if (SHPCacheIndex == ref->Index) return SHPCache;
	CCFileClass file(ref->Filename);
	if (!file.Is_Available()) return nullptr;
	const int length = file.Size();
	if (length < int(sizeof(SHPStruct))) return nullptr;
	if (SHPCacheSize < length || !SHPCache) {
		const int capacity = MAX(0x300000, length);
		auto *next = static_cast<SHPStruct *>(::operator new(capacity));
		if (!next) return nullptr;
		::operator delete(SHPCache);
		SHPCache = next;
		SHPCacheSize = capacity;
	}
	SHPCacheIndex = 0;
	if (file.Read(SHPCache, length) != length || !ShapeValidation::File(SHPCache, length)) return nullptr;
	SHPCacheIndex = ref->Index;
	return SHPCache;
}

// FUNCTION: GAMEMD 0x0069E740
unsigned char * SHPStruct::Get_Data(int frame) const
{
	((SHPStruct *)this)->Load();
	SHPFile * file = (SHPFile *)((SHPStruct *)this)->GetData();
	if (file && (unsigned)frame < (unsigned)file->Count) {
		SHPFrame * header = &file->Frames[frame];
		if (header->Offset > 0 && header->Width > 0 && header->Height > 0) return((unsigned char *)file + header->Offset);
	}
	return(NULL);
}

// FUNCTION: GAMEMD 0x0069E7E0
Rect SHPStruct::Get_Rect(int frame) const
{
	SHPFile * file = (SHPFile *)((SHPStruct *)this)->GetData();
	if (file && (unsigned)frame < (unsigned)file->Count) {
		SHPFrame * header = &file->Frames[frame];
		if (header) return(Rect(header->Left, header->Top, header->Width, header->Height));
	}
	return(RECT_NONE);
}

// FUNCTION: GAMEMD 0x0069E860
RGBClass SHPStruct::Get_Color(int frame) const
{
	SHPFile * file = (SHPFile *)((SHPStruct *)this)->GetData();
	if (file && (unsigned)frame < (unsigned)file->Count) {
		SHPFrame * header = &file->Frames[frame];
		if (header) return(RGBClass(header->Color.Red, header->Color.Green, header->Color.Blue));
	}
	return(RGBClass(0, 0, 0));
}

// Flags of a frame in a shape file.
#define SFLAG_TRANSPARENT	0x01
#define SFLAG_RLE			0x02

// FUNCTION: GAMEMD 0x0069E8D0
bool SHPStruct::HasTransparency(int frame) const
{
	SHPFile * file = (SHPFile *)((SHPStruct *)this)->GetData();
	if (file && (unsigned)frame < (unsigned)file->Count) {
		SHPFrame * header = &file->Frames[frame];
		if (header) return(header->Flags & SFLAG_TRANSPARENT);
	}
	return(false);
}

// FUNCTION: GAMEMD 0x0069E900
bool SHPStruct::Is_RLE_Compressed(int frame) const
{
	SHPFile * file = (SHPFile *)((SHPStruct *)this)->GetData();
	if (file && (unsigned)frame < (unsigned)file->Count) {
		SHPFrame * header = &file->Frames[frame];
		if (header) return((char)(header->Flags & SFLAG_RLE) >> 1);
	}
	return(false);
}

// SYNTHETIC: GAMEMD 0x0069E930
// ??_GSHPStruct@@QAEPAXI@Z
