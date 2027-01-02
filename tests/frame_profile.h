// SPDX-License-Identifier: GPL-3.0-or-later
// Linked only into the private-desktop test executable.
#pragma once
#include <windows.h>
#include "pixel32.h"
#include "frame_timing.h"
namespace Display { class Damage; struct Scroll; }

namespace FrameProfile {
inline bool Enabled, Detail;
inline unsigned OriginShifts, BitmapScrolls;
inline int Speed = 6, Opponents = 1;
void EndOfPlay();
void TextEvent(unsigned message, bool empty);
inline const char *MapName = "";
void CheckBlit(const Pixel32 *dst, int pitch, const Pixel32 *src, int srcPitch, int width, int height);
void CheckBar(const Pixel32 *dst, int pitch, const Pixel32 *src, int width, int height, bool restored, int dx);
void CheckTexture(const Pixel32 *pixels, int width, int height, int stride, const Display::Damage *damage, const Display::Scroll *scroll);
bool Configure();
bool Tick(int frame);
void Finish();
using FrameTiming::ScorePhase;
void Score(ScorePhase phase);
void Present();
}
