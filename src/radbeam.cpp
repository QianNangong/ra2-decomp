// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "_surface.h"
#include "geometry.h"
#include "rect.h"
#include "radbeam.h"
#include "object.h"
#include "techno.h"
#include "surface.h"
#include "_tactica.h"
#include "absflags.hh"

// SYNTHETIC: GAMEMD 0x00658E80 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00658EB0 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x00658ED0 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x00658EF0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x00658F10 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x00658F30 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00658F50 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00658F90 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00658FC0 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x00658FF0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x00659020 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x00659030 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00659050 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00659070 SYMBOL
// _$E41
// SYNTHETIC: GAMEMD 0x00659090 SYMBOL
// _$E70
// SYNTHETIC: GAMEMD 0x006590D0 SYMBOL
// _$E68
DynamicVectorClass<RadBeam *> TrackedRadBeamList;

// FUNCTION: GAMEMD 0x00659110
RadBeam * RadBeam::Allocate(int type)
{
	RadBeam * beam = new RadBeam(type);
	TrackedRadBeamList.Add(beam);
	return(beam);
}

#include "cast.h"
#include "random.h"
#include "_rand.h"
#include "bound.h"
#include "session.h"

namespace FPSCounter {
extern unsigned CurrentFrameRate;
}

// FUNCTION: GAMEMD 0x006591B0
void RadBeam::Update_All(void)
{
	int total = TrackedRadBeamList.Count();
	if (!total) return;
	int count = 0;
	int active = 0;
	for (int i = total - 1; i >= 0; --i) {
		RadBeam * beam = TrackedRadBeamList[i];
		if (beam->Type == RADBEAM_SWING) {
			++count;
			if (beam->IsVisible)
				++active;
		}
	}
	const double requested_rate = Session.DesiredFrameRate;
	const double relative = requested_rate > 0 && FPSCounter::CurrentFrameRate
		? FPSCounter::CurrentFrameRate / requested_rate : 1.0;
	const double rate = relative * relative * relative;
	const double drop = active > count * rate ? 1.0 - count * rate / active : 0.0;
	const int step = rate <= 0.1 ? 100 : rate >= 1.0 ? 10 : int(10.0 / rate);
	for (int i = total - 1; i >= 0; --i) {
		RadBeam * beam = TrackedRadBeamList[i];
		bool finished;
		if (beam->Type == RADBEAM_PULSE) {
			beam->Set_Segment_Length(step);
			finished = beam->Draw_Pulse();
		} else if (beam->Type == RADBEAM_SWING) {
			if (beam->IsVisible) {
				if (NonCriticalRandomNumber(0, 99) < int(drop * 100.0)) {
					beam->Hide();
				}
			}
			finished = beam->Draw_Swing();
		} else {
			continue;
		}
		if (finished) {
			if (beam->Firer != NULL && beam->Firer->FiringRadBeam == beam) {
				beam->Firer->FiringRadBeam = NULL;
				beam->Firer = NULL;
			}
			if (beam->Owner != NULL && (beam->Owner->AbstractFlags & ABSTRACT_TECHNO)) {
				if (As_Techno(beam->Owner)->FiringRadBeam == beam) {
					As_Techno(beam->Owner)->FiringRadBeam = NULL;
					beam->Owner = NULL;
				}
			}
			TrackedRadBeamList.Delete(beam);
			delete beam;
		}
	}
}

#include "tactical.h"
#include "dsurface.h"
#include "_rect.h"

// FUNCTION: GAMEMD 0x00659590
void RadBeam::Draw_Line(Coord const & from, Coord const & to, Pixel32 color)
{
	Point2D p1;
	TacticalMap->Coord_To_Pixel(from, p1);
	Point2D p2;
	TacticalMap->Coord_To_Pixel(to, p2);
	// The surface clips both endpoints and their depths in one coordinate system.
	int d1 = ZAdjust - Tactical::Z_Lepton_To_Pixel(from.Z) - 2;
	int d2 = -2 - Tactical::Z_Lepton_To_Pixel(to.Z);
	LogicalSurface->Draw_Depth_Shaded_Line(TacticalRect, p1, p2, color, d1, d2, false);
}

// FUNCTION: GAMEMD 0x00659650
bool RadBeam::Draw_Pulse(void)
{
	if (!IsInitialized) {
		IsInitialized = 1;
		Compute_Delta();
	}
	if (IsContinuous && Owner != NULL) {
		Coord target;
		if (!(Owner->AbstractFlags & ABSTRACT_OBJECT)) {
			target = Owner->As_Coord();
		} else {
			target = ((ObjectClass *)Owner)->Target_Coord();
		}
		TargetLocation = target;
		Compute_Delta();
	}
	if (IsVisible) {
		Start_Pass();
		for (Segment = 0; Segment < SegmentCount; Segment++) {
			Compute_Pulse_Step();
			Draw_Line(PointA, PointB, DSurface::Build_Hicolor_Pixel(Tint));
		}
	}
	if (IsContinuous) {
		Frame += FrameStep;
		if (Frame <= 0 || Frame >= Period) {
			FrameStep = -FrameStep;
			if (Frame < 0) {
				Frame = 0;
			}
		}
		return(false);
	}
	return(++Frame >= Period);
}

// FUNCTION: GAMEMD 0x00659CA0
bool RadBeam::Draw_Swing(void)
{
	if (!IsInitialized) {
		IsInitialized = true;
		Setup_Swing();
	}
	if (IsVisible) {
		Update_Swing();
		for (Segment = 0; Segment < SegmentCount; Segment++) {
			Compute_Swing_Step();
			Draw_Line(PointA, PointB, DSurface::Build_Hicolor_Pixel(Tint));
		}
	}
	return ++Frame >= Period;
}

// TEMPLATE: GAMEMD 0x0065A1B0
// ??_0?$TPoint3D@H@@QAEABV0@H@Z

// TEMPLATE: GAMEMD 0x0065A1E0
// ?Clear@?$DynamicVectorClass@PAVRadBeam@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x0065A210
// ?ID@?$DynamicVectorClass@PAVRadBeam@@@@UAEHPBQAVRadBeam@@@Z

// TEMPLATE: GAMEMD 0x0065A230
// ?GetItem@?$VectorClass@PAVRadBeam@@@@UBEPAVRadBeam@@H@Z

// TEMPLATE: GAMEMD 0x0065A240
// ??8?$VectorClass@PAVRadBeam@@@@UBE_NABV0@@Z

// TEMPLATE: GAMEMD 0x0065A280
// ?Resize@?$VectorClass@PAVRadBeam@@@@UAE_NHPBQAVRadBeam@@@Z

// TEMPLATE: GAMEMD 0x0065A330
// ?Clear@?$VectorClass@PAVRadBeam@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x0065A360
// ?ID@?$VectorClass@PAVRadBeam@@@@UAEHABQAVRadBeam@@@Z

// TEMPLATE: GAMEMD 0x0065A3A0
// ?ID@?$VectorClass@PAVRadBeam@@@@UAEHPBQAVRadBeam@@@Z

// TEMPLATE: GAMEMD 0x0065A3C0
// ?Resize@?$DynamicVectorClass@PAVRadBeam@@@@UAE_NHPBQAVRadBeam@@@Z

// TEMPLATE: GAMEMD 0x0065A470
// ?ID@?$DynamicVectorClass@PAVRadBeam@@@@UAEHABQAVRadBeam@@@Z

// SYNTHETIC: GAMEMD 0x0065A4A0
// ??_G?$VectorClass@PAVRadBeam@@@@UAEPAXI@Z

// SYNTHETIC: GAMEMD 0x0065A4F0
// ??_G?$DynamicVectorClass@PAVRadBeam@@@@UAEPAXI@Z
