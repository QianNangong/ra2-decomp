// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "rect.h"
#include <windows.h>
#include <string.h>
#include "movies.h"
#include "subtitle.h"
#include "surface.h"
#include "bsurface.h"
#include "pixel32.h"
#include "display_viewport.h"
#include "_surface.h"
#include "_keyboar.h"
#include "keyboard.h"
#include "globals.h"
#include "gscreen.h"
#include "rawfile.h"
#include "mixfile.h"
#include "goptions.h"
#ifdef RA2_GAME_TESTS
#include "../tests/movie_focus.h"
#endif

extern "C" {
__declspec(dllimport) BinkInfo * __stdcall BinkOpen(void const *, unsigned int);
__declspec(dllimport) int __stdcall BinkSetSoundSystem(void *, unsigned int);
__declspec(dllimport) void * __stdcall BinkOpenDirectSound(unsigned int);
__declspec(dllimport) int __stdcall BinkSetVolume(BinkInfo *, int);
__declspec(dllimport) int __stdcall BinkDoFrame(BinkInfo *);
__declspec(dllimport) void __stdcall BinkNextFrame(BinkInfo *);
__declspec(dllimport) void __stdcall BinkClose(BinkInfo *);
__declspec(dllimport) void __stdcall BinkGoto(BinkInfo *, unsigned int, int);
__declspec(dllimport) int __stdcall BinkPause(BinkInfo *, int);
__declspec(dllimport) int __stdcall BinkWait(BinkInfo *);
__declspec(dllimport) char * __stdcall BinkGetError(void);
__declspec(dllimport) int __stdcall BinkCopyToBuffer(BinkInfo *, void *, int, unsigned int, unsigned int, unsigned int, unsigned int);
}


#include "dbgprint.h"
extern int MessageLoopCount;
int AudioDeviceAvailable(void);
struct IDirectSound;
IDirectSound * GetDirectSoundObject(void);
float BinkVoiceVolume;

int __fastcall Peek_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max, unsigned int remove);
int __fastcall Get_Windows_Message(MSG * msg, HWND window, unsigned int filter_min, unsigned int filter_max);

// SYNTHETIC: GAMEMD 0x00432670 SYMBOL
// _$E2

// FUNCTION: GAMEMD 0x00432690
BinkHandle::BinkHandle(char const * name)
{
	Flag = false;
	Bink = NULL;
	DrawSurface = NULL;
	Subtitles = NULL;
	Finished = false;
	FileHandle = INVALID_HANDLE_VALUE;
	Playing = true;
	Open(name);
}

// FUNCTION: GAMEMD 0x004326C0
BinkHandle::BinkHandle(char const * name, Surface * surface)
{
	Flag = false;
	DrawSurface = surface;
	Bink = NULL;
	Subtitles = NULL;
	FileHandle = INVALID_HANDLE_VALUE;
	Playing = true;
	Finished = false;
	Open(name);
}

// FUNCTION: GAMEMD 0x00432700
BinkHandle::~BinkHandle(void)
{
	Close();
}

// Flags of the Bink SDK.
#define BINKFILEHANDLE	0x00800000
#define BINKCOPYALL		0x80000000
#define BINKSURFACE32	3 // B,G,R,X in the Bink 1.x API

// FUNCTION: GAMEMD 0x00432750
bool BinkHandle::Open(char const * name)
{
	Close();
	StartFrame = 0;
	Finished = false;
	Playing = true;
	if (AudioDeviceAvailable()) {
		BinkSetSoundSystem(BinkOpenDirectSound, (unsigned int)GetDirectSoundObject());
	}
	bool exists = (RawFileClass(name).Is_Available() == true);
	if (exists) {
		Bink = BinkOpen(name, 0);
	} else {
		int offset = 0;
		MixFileClass * mix = NULL;
		if (MixFileClass::Offset(name, NULL, &mix, &offset, NULL) == true) {
			FileHandle = CreateFileA(mix->Storage_Name(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN | FILE_ATTRIBUTE_NORMAL, NULL);
			if (FileHandle != INVALID_HANDLE_VALUE) {
				if (SetFilePointer(FileHandle, offset, NULL, FILE_BEGIN) == DWORD(offset)) {
					Bink = BinkOpen(FileHandle, BINKFILEHANDLE);
				}
			}
		}
	}
	if (Bink == NULL) {
		DebugString("Bink Error: %s\n", BinkGetError());
		return false;
	}
	if (Bink->Width <= 0 || Bink->Height <= 0 || !Bink->Frames || !Bink->FrameRate || !Bink->FrameRateDiv
			|| 1LL * Bink->Width * Bink->Height > INT_MAX / sizeof(Pixel32)) {
		Close();
		return false;
	}
#ifdef RA2_GAME_TESTS
	DebugString("Bink opening %s at %dx%d, %u frames\n", name, Bink->Width, Bink->Height, Bink->Frames);
#endif
	BinkVoiceVolume = Options.VoiceVolume;
	BinkSetVolume(Bink, (int)(BinkVoiceVolume * 32768.0f));
	Subtitles = Subtitles_Open(name);
	DestRect = Rect(0, 0, Bink->Width, Bink->Height);
	if (!DrawSurface) {
		DrawSurface = Subtitles && Subtitles->mSubTitles ? HiddenSurface : VisibleSurface;
		if (!DrawSurface) {
			Close();
			return false;
		}
		int w = DrawSurface->Get_Width();
		int h = DrawSurface->Get_Height();
		if (w < Bink->Width || h < Bink->Height) {
			auto fit = Display::Viewport::Fit(w, h, Bink->Width, Bink->Height);
			DestRect = Rect(fit.left, fit.top, fit.width, fit.height);
		} else {
			DestRect.X = (w - Bink->Width) / 2;
			DestRect.Y = (h - Bink->Height) / 2;
		}
	}
	// Bink writes whole frames at their encoded resolution. Clip and scale
	// separately so offset, partly visible movies cannot overwrite a DIB.
	FrameBuffer = new BSurface(Bink->Width, Bink->Height, sizeof(Pixel32));
	if (!FrameBuffer || !FrameBuffer->Fill(0)) {
		Close();
		return false;
	}
	return true;
}

// FUNCTION: GAMEMD 0x00432A60
void BinkHandle::Close(void)
{
	delete FrameBuffer;
	FrameBuffer = nullptr;
	CachedFrame = 0;
	if (Subtitles != NULL) {
		delete Subtitles;
		Subtitles = NULL;
	}
	if (Bink != NULL) {
		BinkClose(Bink);
		Bink = NULL;
	}
	if (FileHandle != INVALID_HANDLE_VALUE) {
		CloseHandle(FileHandle);
		FileHandle = INVALID_HANDLE_VALUE;
	}
}

// FUNCTION: GAMEMD 0x00432AB0
void BinkHandle::Set_Position(int x, int y)
{
	if (Bink) DestRect = Rect(x, y, Bink->Width, Bink->Height);
}

// FUNCTION: GAMEMD 0x00432BD0
void BinkHandle::Goto_Frame(int frame)
{
	if (!Bink) return;
	unsigned int target = frame > 0 ? frame : 1;
	BinkGoto(Bink, target > Bink->Frames ? Bink->Frames : target, 1);
	StartFrame = CachedFrame = 0;
	Finished = false;
	if (Subtitles) Subtitles->Reset();
}

// FUNCTION: GAMEMD 0x00432BF0
int BinkHandle::Frame_Time(void)
{
	return int(1000LL * Bink->FrameRateDiv / Bink->FrameRate);
}

// FUNCTION: GAMEMD 0x00432C10
void BinkHandle::Set_Subtitle_Callback(void (__fastcall * callback)(void *))
{
	if (Subtitles != NULL) {
		Subtitles->SetCallback(callback);
	}
}

// FUNCTION: GAMEMD 0x00432C30
void BinkHandle::Pause(bool pause)
{
	if (Bink) BinkPause(Bink, pause);
}

// FUNCTION: GAMEMD 0x00432C50
bool BinkHandle::Is_Finished(void)
{
	return !Bink || StartFrame >= Bink->Frames || Bink->FrameNum < StartFrame;
}

// FUNCTION: GAMEMD 0x00432C70
void BinkHandle::Play(void)
{
	if (Bink == NULL) {
		DebugString("Bink Error: %s\n", BinkGetError());
		return;
	}
	Keyboard->Clear();
	Playing = true;
	Finished = false;
#ifdef RA2_GAME_TESTS
	GameTest::MovieFocusCheck focus(*Bink);
	// Exercise a WM_PAINT before the first playback timer, as in static menu controls.
	Redraw();
	if (CachedFrame != 1 || StartFrame != 0) DebugString("TEST Bink invalid initial redraw\n");
#endif
	for (;;) {
		if (Is_Finished()) {
			break;
		}
		MessageLoopCount++;
		MSG msg;
		if (Peek_Windows_Message(&msg, NULL, 0, 0, PM_NOREMOVE)) {
			if (!Get_Windows_Message(&msg, NULL, 0, 0)) {
				break;
			}
			TranslateMessage(&msg);
			DispatchMessage(&msg);
			continue;
		}
		if (Draw_Frame(DrawSurface, DestRect.X, DestRect.Y)) {
			if (DrawSurface != VisibleSurface) {
				VisibleSurface->Blit_From(DestRect, *DrawSurface, DestRect, false, true);
			}
		} else {
			Sleep(Playing ? 1 : 33);
		}
#ifdef RA2_GAME_TESTS
		focus.Poll(StartFrame);
		if (StartFrame >= 5 && !GameTest::FullMovies) {
			DebugString("TEST movie frames decoded\n");
			break;
		}
#endif
		if (Keyboard->Check() != KN_NONE && Flag == false) {
			if (Keyboard->Get() == (KN_ESC | KN_RLSE_BIT)) {
				break;
			}
		}
	}
#ifdef RA2_GAME_TESTS
	if (Is_Finished() && StartFrame) DebugString("TEST movie completed\n");
#endif
	Keyboard->Clear();
}

// FUNCTION: GAMEMD 0x00432E40
bool BinkHandle::Draw_Frame(Surface * surface, int x, int y)
{
	if (!Bink || !surface) return false;
	if (BinkVoiceVolume != Options.VoiceVolume) {
		BinkVoiceVolume = Options.VoiceVolume;
		BinkSetVolume(Bink, (int)(BinkVoiceVolume * 32768));
	}
	const bool resuming = !Playing && GameInFocus;
	Update_Focus();
	if (!Playing || Is_Finished()) return false;

	// Present the first frame once even if opening the next page took longer
	// than a frame interval. Only subsequent calls may catch up with audio.
	bool first = !StartFrame;
	if (!first && !Finished && BinkWait(Bink) != 0) return resuming;
	do {
		if (!Decode_Frame()) {
			StartFrame = Bink->Frames;
			return false;
		}
		Finished = false;
		const bool subtitle = Subtitles && Subtitles->Process(Current_Time());
		Copy_Frame(surface, x, y, subtitle);
		StartFrame = Bink->FrameNum;
		BinkNextFrame(Bink);
	} while (!first && !Is_Finished() && BinkWait(Bink) == 0);
	return true;
}

// FUNCTION: GAMEMD 0x00433020
void BinkHandle::Check_Frame_Ready(void)
{
	if (Bink && (!StartFrame || BinkWait(Bink) == 0)) {
		Finished = true;
	}
}

// FUNCTION: GAMEMD 0x00433040
bool BinkHandle::Render_Frame(void)
{
	return Draw_Frame(DrawSurface, DestRect.X, DestRect.Y);
}

// FUNCTION: GAMEMD 0x00433060
void BinkHandle::Redraw(void)
{
	Redraw_Frame(DrawSurface, DestRect.X, DestRect.Y);
}

// FUNCTION: GAMEMD 0x00433180
void BinkHandle::Redraw_Frame(Surface * surface, int x, int y)
{
	// A paint can precede the first timer tick or follow BinkNextFrame.
	// Never copy uninitialised YUV planes or advance playback on a repaint.
	if (CachedFrame || Decode_Frame()) Copy_Frame(surface, x, y, true);
}

bool BinkHandle::Decode_Frame(void)
{
	if (!Bink || !FrameBuffer || !Bink->FrameNum) return false;
	if (CachedFrame == Bink->FrameNum) return true;
	void *buffer = FrameBuffer->Lock();
	if (!buffer) return false;
	BinkDoFrame(Bink);
	BinkCopyToBuffer(Bink, buffer, FrameBuffer->Stride(), Bink->Height, 0, 0, BINKSURFACE32 | BINKCOPYALL);
	CachedFrame = Bink->FrameNum;
#ifdef RA2_GAME_TESTS
	if (CachedFrame <= 5) {
		// Uninitialised YUV planes convert to saturated green. A black intro is valid.
		unsigned green = 0;
		unsigned pixels = Bink->Width * Bink->Height;
		for (int row = 0; row < Bink->Height; ++row) {
			auto data = reinterpret_cast<const Pixel32 *>(static_cast<const char *>(buffer) + row * FrameBuffer->Stride());
			for (int col = 0; col < Bink->Width; ++col) {
				Pixel32 color = data[col];
				if ((color & 0x00f000f0) == 0 && (color & 0x0000ff00) >= 0x4000) ++green;
			}
		}
		if (green >= pixels - pixels / 100) {
			DebugString("TEST Bink invalid frame %u, green %u/%u\n", CachedFrame, green, pixels);
		} else if (CachedFrame == 1) {
			DebugString("TEST Bink first frame verified, green %u/%u\n", green, pixels);
		}
	}
#endif
	FrameBuffer->Unlock();
	return true;
}

// FUNCTION: GAMEMD 0x004331F0
void BinkHandle::Copy_Frame(Surface * surface, int x, int y, bool subtitle)
{
	if (!CachedFrame || !surface || surface->Bytes_Per_Pixel() != sizeof(Pixel32)) return;
	if (subtitle) Erase_Subtitle(surface);
	surface->Blit_From(Rect(x, y, DestRect.Width, DestRect.Height), *FrameBuffer, FrameBuffer->Get_Rect());
	Draw_Subtitle(surface);
}

// FUNCTION: GAMEMD 0x00433270
void BinkHandle::Draw_Subtitle(Surface * surface)
{
	MovieSubtitles * subtitles = Subtitles;
	if (subtitles != NULL && subtitles->mSubTitles != NULL && subtitles->SubSurface) {
		Rect * caption = &subtitles->CaptionRect;
		if (caption->Width > 0 && caption->Height > 0) {
			Surface * image = subtitles->SubSurface;
			Rect size = image->Get_Rect();
			Rect dest = *caption;
			int dx = (DestRect.Width - size.Width) / 2;
			int dy = DestRect.Height - size.Height;
			dest.X += dx;
			dest.Y += dy;
			dest.X += DestRect.X;
			dest.Y += DestRect.Y;
			surface->Blit_From(dest, *image, *caption, true, true);
		}
	}
}

// FUNCTION: GAMEMD 0x00433330
void BinkHandle::Erase_Subtitle(Surface * surface)
{
	if (Subtitles != NULL && Subtitles->mSubTitles != NULL && Subtitles->SubSurface) {
		Rect rect = Subtitles->PreviousRect;
		if (rect.Width > 0 && rect.Height > 0) {
			Rect size = Subtitles->SubSurface->Get_Rect();
			int dx = (DestRect.Width - size.Width) / 2;
			int dy = DestRect.Height - size.Height;
			rect.X += dx;
			rect.Y += dy;
			rect.X += DestRect.X;
			rect.Y += DestRect.Y;
			surface->Fill_Rect(rect, 0);
		}
	}
}

// FUNCTION: GAMEMD 0x004333E0
int BinkHandle::Current_Time(void)
{
	return int(60LL * Bink->FrameNum * Bink->FrameRateDiv / Bink->FrameRate);
}

// FUNCTION: GAMEMD 0x004333F0
void BinkHandle::Update_Focus(void)
{
	if (!GameInFocus) {
		if (Playing == true) {
			DebugString("Pause bink movie\n");
			Playing = false;
			BinkPause(Bink, 1);
		}
	} else if (!Playing) {
		DebugString("Resume bink movie\n");
		Playing = true;
		BinkPause(Bink, 0);
		Redraw();
	}
}

struct BitCursor {
	unsigned char * Ptr;
	unsigned char Bit;
};

// FUNCTION: GAMEMD 0x00433560
unsigned char __fastcall Bits_Open_Read(BitCursor * cursor, unsigned char * ptr)
{
	cursor->Ptr = ptr;
	cursor->Bit = 0;
	unsigned char first = *ptr;
	first &= 1;
	return first;
}

// FUNCTION: GAMEMD 0x00433570
bool __fastcall Bits_Read(BitCursor * cursor)
{
	cursor->Bit++;
	if (cursor->Bit == 8) {
		cursor->Bit = 0;
		cursor->Ptr++;
	}
	if ((*cursor->Ptr & (1 << cursor->Bit)) > 0) return true;
	return false;
}

// FUNCTION: GAMEMD 0x004335A0
void __fastcall Bits_Open_Write(BitCursor * cursor, unsigned char * ptr, unsigned char value)
{
	cursor->Ptr = ptr;
	cursor->Bit = 0;
	*ptr = value;
}

// FUNCTION: GAMEMD 0x004335B0
void __fastcall Bits_Write(BitCursor * cursor, unsigned char bit)
{
	cursor->Bit++;
	if (cursor->Bit == 8) {
		cursor->Bit = 0;
		cursor->Ptr++;
		*cursor->Ptr = 0;
	}
	*cursor->Ptr |= (unsigned char)(bit << cursor->Bit);
}

// FUNCTION: GAMEMD 0x004335E0
int __fastcall Bit_Stuff(unsigned char * source, unsigned char * dest, int count)
{
	BitCursor in;
	BitCursor out;
	int stuffed = 1;
	unsigned int index = 0;
	Bits_Open_Write(&out, dest, Bits_Open_Read(&in, source));
	while (--count != 0) {
		index++;
		if (index % 7 == 0) {
			Bits_Write(&out, 1);
			stuffed++;
		}
		Bits_Write(&out, Bits_Read(&in));
	}
	return stuffed;
}

// FUNCTION: GAMEMD 0x004336C0
unsigned int __fastcall Bit_Unstuff(unsigned char * source, unsigned char * dest, unsigned int count)
{
	BitCursor in;
	BitCursor out;
	unsigned int bytes = (count + 7) >> 3;
	Bits_Open_Write(&out, dest, Bits_Open_Read(&in, source));
	unsigned int index = 0;
	while (--count != 0) {
		index++;
		if (index % 7 == 0) {
			Bits_Read(&in);
		}
		Bits_Write(&out, Bits_Read(&in));
	}
	return bytes;
}

// FUNCTION: GAMEMD 0x00433770
unsigned int __fastcall Bit_Unstuff_String(unsigned char * source, wchar_t * dest, unsigned int count)
{
	BitCursor in;
	BitCursor out;
	Bits_Open_Write(&out, (unsigned char *)dest, Bits_Open_Read(&in, source));
	unsigned int index = 0;
	int bits = 0;
	unsigned int words = 0;
	while (words < count) {
		++index;
		if (index % 7 == 0) Bits_Read(&in);
		Bits_Write(&out, Bits_Read(&in));
		if (++bits % 16 == 0) {
			++words;
			if (*(wchar_t *)(out.Ptr - 2) == 0) return words;
		}
	}
	dest[count - 1] = 0;
	return words;
}
