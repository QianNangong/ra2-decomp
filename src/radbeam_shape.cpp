// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "radbeam.h"
#include "fastmath.h"
#include <cmath>

static constexpr double DegreesToRadians = 3.14159265358979323846 / 180.0;

// FUNCTION: GAMEMD 0x006593F0
RadBeam::RadBeam(int type) :
	Firer(NULL),
	Owner(NULL),
	IsInitialized(0),
	IsVisible(1),
	ZAdjust(0),
	Type(type),
	SegmentLength(type == RADBEAM_PULSE ? 10 : 20),
	Color(0, 0, 0),
	SourceLocation(0, 0, 0),
	TargetLocation(0, 0, 0),
	Period(1),
	Amplitude(0),
	DriftScale(0),
	Drift(0),
	FrameStep(1),
	IsContinuous(false),
	Frame(0),
	Tint(0, 0, 0)
{
}

// FUNCTION: GAMEMD 0x00659470
void RadBeam::Set_Color(RGBClass const & color)
{
	Color = color;
}

// FUNCTION: GAMEMD 0x00659490
void RadBeam::Set_Z_Adjust(int zadjust)
{
	ZAdjust = zadjust;
}

// FUNCTION: GAMEMD 0x006594A0
void RadBeam::Set_Source(Coord const & coord)
{
	SourceLocation = coord;
}

// FUNCTION: GAMEMD 0x006594C0
void RadBeam::Set_Target(Coord const & coord)
{
	TargetLocation = coord;
}

// FUNCTION: GAMEMD 0x006594E0
void RadBeam::Set_Period(int period)
{
	Period = period > 0 ? period : 1;
}

// FUNCTION: GAMEMD 0x006594F0
void RadBeam::Set_Amplitude(double amplitude)
{
	Amplitude = amplitude;
}

// FUNCTION: GAMEMD 0x00659510
void RadBeam::Set_Drift_Scale(double scale)
{
	DriftScale = scale;
}

// FUNCTION: GAMEMD 0x00659530
void RadBeam::Set_Drift(int drift)
{
	Drift = drift;
}

// FUNCTION: GAMEMD 0x00659540
void RadBeam::Set_Frame_Step(int value)
{
	FrameStep = value;
}

// FUNCTION: GAMEMD 0x00659550
void RadBeam::Set_Continuous(bool value)
{
	IsContinuous = value;
}

// FUNCTION: GAMEMD 0x00659560
void RadBeam::Hide(void)
{
	IsVisible = false;
}

// FUNCTION: GAMEMD 0x00659570
unsigned char RadBeam::Is_Visible(void)
{
	return(IsVisible);
}

// FUNCTION: GAMEMD 0x00659580
void RadBeam::Set_Segment_Length(int value)
{
	SegmentLength = value > 0 ? value : 1;
}

static double Beam_Length(Point3D const & delta)
{
	return fastmath::sqrt(double(delta.X) * delta.X + double(delta.Y) * delta.Y + double(delta.Z) * delta.Z);
}

// FUNCTION: GAMEMD 0x006599C0
void RadBeam::Compute_Delta(void)
{
	Delta = TargetLocation - SourceLocation;
	Length = Beam_Length(Delta);
}

// FUNCTION: GAMEMD 0x00659A30
void RadBeam::Start_Pass(void)
{
	SegmentCount = int(std::ceil(Length / SegmentLength));
	CurrentAmplitude = double(Frame) / Period * Amplitude;
	PointA = SourceLocation;
	Tint = Color;
}

void RadBeam::Compute_Step(double span)
{
	// Interpolate from the full delta so short beams and the last partial
	// segment meet the target, without accumulating integer rounding errors.
	auto sample = [&](int index, Coord & position) {
		auto offset = [&](int delta) { return int(1LL * index * delta / SegmentCount); };
		const double angle = double(index) / SegmentCount * span * DegreesToRadians;
		const double wave = fastmath::sin(angle) * CurrentAmplitude;
		position = Coord(SourceLocation.X + offset(Delta.X), SourceLocation.Y + offset(Delta.Y),
			int(SourceLocation.Z + offset(Delta.Z) + wave));
		return wave;
	};
	sample(Segment, PointA);
	const double wave = sample(Segment + 1, PointB);
	ColorScale = Amplitude > 0 ? 0.5 + 0.5 * abs(int(wave)) / Amplitude : 1.0;
	if (ColorScale > 1.0) ColorScale = 1.0;
	Tint.Set_Red(int(Color.Get_Red() * ColorScale));
	Tint.Set_Green(int(Color.Get_Green() * ColorScale));
	Tint.Set_Blue(int(Color.Get_Blue() * ColorScale));
}

// FUNCTION: GAMEMD 0x00659AC0
void RadBeam::Compute_Pulse_Step(void)
{
	Compute_Step((Length < 360.0 ? 360.0 : Length) * 2.0);
}

// FUNCTION: GAMEMD 0x00659E30
void RadBeam::Setup_Swing(void)
{
	Compute_Delta();
	SegmentCount = int(std::ceil(Length / SegmentLength));
	SwingDelta = Delta;
	if (SegmentCount) SwingDelta /= SegmentCount;
}

// FUNCTION: GAMEMD 0x00659EE0
void RadBeam::Update_Swing(void)
{
	int period = Period;
	double phase;
	if (Frame < period / 2) {
		phase = Frame * 2;
	} else {
		phase = period - (Frame * 2) % period;
	}
	CurrentAmplitude = phase / (double)period * Amplitude;
	Delta = Delta + SwingDelta * (int)(Drift * Frame * DriftScale);
	Length = Beam_Length(Delta);
	SegmentCount = int(std::ceil(Length / SegmentLength));
}

// FUNCTION: GAMEMD 0x00659FF0
void RadBeam::Compute_Swing_Step(void)
{
	Compute_Step(180.0);
}
