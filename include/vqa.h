// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "ccfile.h"
#include "pixel32.h"

#include <vqaplay.h>

typedef void (*VQA_SURF_DRAW_CALLBACK) (void);

#define SIZE_OF_PALETTE				256

#define PLAY_LAST_FRAME			-1

#define VQA_INIT_NO_ERROR				-1
#define VQA_INIT_FAILED_MEM_POOL_ALLOC	-2
#define VQA_INIT_FAILED_SCRATCH_ALLOC	-3

#define CACHE_REST_OF_FILE		0

#define CACHE_NO_ERROR			-1
#define CACHE_EOF				-2
#define CACHE_FAILED_MEM_ALLOC	-3
#define CACHE_OPEN_FILE_ERROR	-4
#define CACHE_READ_ERROR		-5

#define VQA_PLAY_NO_ERROR		0
#define VQA_PLAY_USER_BREAK		1

#define VECTOR_FORMAT_OFFSETS	1
#define VECTOR_FORMAT_INDEXES	2
#define MAX_CODEBOOK_OFFSET		32766

enum {
	VQACF_PLAY_FROM_MIXFILE = 1 << 0,
	VQACF_2 = 1 << 1,
	VQACF_4 = 1 << 2,
};

struct VQACacheHeader {
	unsigned long	file_size;
	unsigned long	file_offset;
	unsigned long	file_buffer_pos;
	unsigned char	*file_buffer;
};

class MovieSubtitles;
class Surface;

class VQAClass
{
	public:
		MovieSubtitles * Subtitles;
	private:
		CCFileClass FileHandle;
		bool IsFileOpen;
		char Filename[MAX_PATH];
		VQAConfig Config;
		VQAHandle * Handle;
		Pixel32 Palette[SIZE_OF_PALETTE] = {};
		int CurrentFrame;
		int TotalFrames;
		int DesiredColorMode;
		bool IsOpen;
		int Width;
		int Height;
		int Flags;
		VQACacheHeader Cache;
		VQA_SURF_DRAW_CALLBACK SurfaceDrawCallback;
		int Event3Frame;
		bool IsPaused;
		bool IsAdvanceReady;

	public:
		VQAClass(char const * filename, int flags, VQA_SURF_DRAW_CALLBACK surface_draw, int frame_rate = -1, int draw_rate = -1);
		~VQAClass (void);

		bool Open_And_Load_Buffers(void);
		bool Set_Loop(int loop_id, int iterations);
		bool Set_Loop(int start, int end, int iterations);
		void Seek_To_Frame(int frame);
		int Play_VQA(int last_frame_to_play, bool breakout);
		void Play_VQA_Frame(int frame_number);
		bool Advance_Frame(bool &);
		void Pause_VQA(void);
		void Resume_VQA(void);
		void Close_And_Free_VQA(void);
		void Reset_VQA(void);
		long Cache_VQA(unsigned long bytes_to_cache);


		int Get_VQA_Width(void) const;
		int Get_VQA_Height(void) const;
		int Get_VQA_Version(void) const;

		int Set_VQA_Volume(int vol);

		bool Seek_To_Stored_Frame(void);

		void Handle_Palette_Event(void const *buffer, int bytes);
		void Handle_Codebook_Event(void *buf, unsigned int num);

		bool Copy_Frame(Surface &target, int x, int y) const;

		bool Is_Paused(void) const { return(IsPaused); }

		long CCFileHandler(long action, void * buffer, long nbytes);
		long MixFileHandler(long action, void * buffer, long nbytes);
		long CacheHandler(long action, void * buffer, long nbytes);

};

bool VQA_Message_Handler(void);
