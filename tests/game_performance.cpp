// SPDX-License-Identifier: GPL-3.0-or-later
// The same commands, score dialog and display path used by a real skirmish.
#define INCLUDE_COM
#include "always.h"
#include "game_driver.h"
#include "frame_profile.h"
#include "d2d_adapter.h"
#include "game_edition.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "session.h"
#include "scenario.h"
#include "_map.h"
#include "map.h"
#include "cell.h"
#include "_rules.h"
#include "rules.h"
#include "unittype.h"
#include "unit.h"
#include "house.h"
#include "houstype.h"
#include "_tactica.h"
#include "tactical.h"
#include "windlg.h"
#include "_rect.h"
#include "wwmous.h"
#include "_xmouse.h"
#include "../src/resources/resource_ids.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "frame_damage.h"
#include "frame_timing.h"
#include "d2d_display.h"

extern int CustomSeed;
extern int AudioDeviceAvailable(void);
namespace FrameProfile {
using FrameTiming::Clock;
namespace {
	LARGE_INTEGER Frequency;
	FrameTiming::Sample sample;
	FILE *times, *scores;
	int frameCount = 1000, order = 160, current = -1, lastHP = -1;
	bool verify, mismatch, stressScore;
	LONGLONG scoreReady;
	int checks, textures, barChecks, restoredBars, repaints;
	bool contact, pan, results, clicked, stay, spotted, hover, deploy, early, shake, toolbar;
	unsigned textPaints, textTimers, emptyTimers, delayedPaints;
	Coord base;
	int targetX = -1, targetY = -1;
	Point2D origin, lastCamera;
	unsigned cameraMoves;
	LONGLONG previous, started, lastPresent;
	int lastX, lastY, lastUnits;

	double Ms(LONGLONG ticks)
	{
		return ticks * 1000.0 / Frequency.QuadPart;
	}

	void Write()
	{
		if (current < 0 || !times) return;
		const auto now = Clock();
		fprintf(times, "%d,%.4f,%u,%d,%d,%d,%d", current, Ms(now - previous),
			sample.presents, lastHP, lastX, lastY, lastUnits);
		for (auto t : sample.elapsed) fprintf(times, ",%.4f", Ms(t));
		fprintf(times, ",%u,%u,%u,%u,%u,%u,%u,%u\n", sample.calls[FrameTiming::Media], sample.calls[FrameTiming::Audio],
			sample.calls[FrameTiming::Path], sample.uploads, sample.pixels,
			sample.calls[FrameTiming::ShapeDraw], sample.calls[FrameTiming::VoxelDraw], sample.calls[FrameTiming::VoxelShadow]);
		if (current % 128 == 0 || Ms(now - previous) > 100) fflush(times);
		current = -1;
	}

	UnitClass *MCV(bool human)
	{
		for (int i = 0; i < Units.Count(); ++i) {
			auto *u = Units[i];
			if (!u || (u->House == PlayerPtr) != human || u->IsInLimbo || u->Strength <= 0) continue;
			for (int j = 0; j < Rule->BaseUnit.Count(); ++j) {
				if (u->Class == Rule->BaseUnit[j]) return u;
			}
		}
		return nullptr;
	}
}

void CheckBlit(const Pixel32 *dst, int pitch, const Pixel32 *src, int srcPitch, int width, int height)
{
	if (!verify || mismatch) return;
	++checks;
	for (int y = 0; y < height; ++y) {
		auto line = dst + y * pitch;
		auto ref = src + y * srcPitch;
		if (memcmp(line, ref, sizeof(*line) * width)) {
			int x = 0;
			while (x < width && line[x] == ref[x]) ++x;
			DebugString("TEST stale pixels on %s frame %d at %d,%d cutoff %dx%d\n",
				pitch != srcPitch ? "primary" : "terrain", current, x, y, width, height);
			mismatch = true;
			break;
		}
	}
}

// An exact copy of an already blank source also passes CheckBlit. Check
// the original button art independently, including ordinarily cropped ticks.
void CheckBar(const Pixel32 *dst, int pitch, const Pixel32 *src, int width, int height, bool restored, int dx)
{
	if (!verify || mismatch || current < 0 || height <= 0) return;
	++barChecks;
	if (restored) {
		++restoredBars;
		// On the frame Y settles the picture may still be shifted on X.
		CheckBlit(dst + (dx > 0 ? dx : 0), pitch, src + (dx < 0 ? -dx : 0), width, width - abs(dx), height);
	}
	for (int i = 0; i < width * height; ++i) {
		if (src[i] & 0xffffff) return;
	}
	DebugString("TEST stale command bar on frame %d\n", current);
	mismatch = true;
}

void CheckTexture(const Pixel32 *pixels, int width, int height, int stride, const Display::Damage *damage, const Display::Scroll *scroll)
{
	if (!verify || mismatch) return;
	static std::vector<Pixel32> texture;
	texture.resize(size_t(width) * height);
	const int pitch = stride / sizeof(Pixel32);
	if (!damage) {
		for (int y = 0; y < height; ++y)
			memcpy(texture.data() + y * width, pixels + y * pitch, width * sizeof(Pixel32));
	} else {
		if (scroll) {
			const auto previous = texture;
			const auto r = scroll->Source();
			for (int y = r.top; y < r.bottom; ++y) {
				memcpy(texture.data() + (y + scroll->dy) * width + r.left + scroll->dx,
					previous.data() + y * width + r.left, (r.right - r.left) * sizeof(Pixel32));
			}
		}
		const Display::UploadPlan plan(*damage, width, height);
		for (int i = 0; i < plan.count; ++i) {
			auto r = plan.regions[i];
			for (int y = r.top; y < r.bottom; ++y) {
				memcpy(texture.data() + y * width + r.left, pixels + y * pitch + r.left, (r.right - r.left) * sizeof(Pixel32));
			}
		}
	}
	++textures;
	for (int y = 0; y < height; ++y) {
		if (memcmp(texture.data() + y * width, pixels + y * pitch, width * sizeof(Pixel32))) {
			DebugString("TEST stale texture on frame %d line %d\n", current, y);
			mismatch = true;
			break;
		}
	}
}

bool Configure()
{
	const auto cmd = GetCommandLineA();
	Enabled = strstr(cmd, "-test-perf") != nullptr;
	if (!Enabled) return true;
	Detail = strstr(cmd, "-test-detail") != nullptr;
	verify = strstr(cmd, "-test-verify") != nullptr;
	stressScore = strstr(cmd, "-test-slowpaint") != nullptr;
	GameTest::Skirmish = true;
	QueryPerformanceFrequency(&Frequency);
	stay = strstr(cmd, "-test-stay") != nullptr;
	contact = strstr(cmd, "-test-contact") != nullptr;
	results = strstr(cmd, "-test-score") != nullptr;
	pan = strstr(cmd, "-test-pan") != nullptr;
	shake = strstr(cmd, "-test-shake") != nullptr;
	toolbar = strstr(cmd, "-test-toolbar") != nullptr;
	hover = strstr(cmd, "-test-hover") != nullptr;
	deploy = strstr(cmd, "-test-deploy") != nullptr;
	early = strstr(cmd, "-test-early") != nullptr;
	MapName = "";
	CustomSeed = 1006;
	for (int i = 1; i < __argc; ++i) {
		const char *s = __argv[i];
		constexpr char gpu[] = "-test-gpu=";
		if (!strncmp(s, gpu, sizeof(gpu) - 1)) {
			char *end = nullptr;
			const char *value = s + sizeof(gpu) - 1;
			const long n = strtol(value, &end, 10);
			if (end == value || *end || n < 0 || n > 255) return false;
			TestAdapter::index = int(n);
			TestAdapter::verify = verify;
		}
		if (!strncmp(s, "-test-target=", 13)) {
			if (!contact || sscanf(s + 13, "%dx%d", &targetX, &targetY) != 2 ||
				targetX < 0 || targetY < 0 || targetX >= 512 || targetY >= 512) return false;
		}
		if (!strncmp(s, "-test-players=", 14)) Opponents = atoi(s + 14) - 1;
		if (!strncmp(s, "-test-speed=", 12)) Speed = atoi(s + 12);
		if (!strncmp(s, "-test-map=", 10)) MapName = s + 10;
		if (!strncmp(s, "-test-frames=", 13)) frameCount = atoi(s + 13);
		if (!strncmp(s, "-test-order=", 12)) order = atoi(s + 12);
		if (!strncmp(s, "-test-seed=", 11)) CustomSeed = atoi(s + 11);
	}
	if (Edition::IsRA2() && Opponents == 1 && !*MapName) MapName = "MP02T2";
	return Opponents >= 1 && Opponents < MAX_PLAYERS && Speed >= 1 && Speed <= 6 && CustomSeed && frameCount > 0 && frameCount <= 1000000 &&
		!(contact && deploy) && ((!contact && !deploy) || (order >= 0 && order < frameCount));
}

// Expose the top-level window between completed frames. The retained
// picture must be presented unmodified, with no new bitmap uploads.
// CheckTexture and (when selected) GPU readback verify the pixels.
static void CheckRepaint()
{
	Display::FlushPending();
	const auto oldUploads = sample.uploads;
	const auto oldDraws = sample.presents;
	const bool painted = RedrawWindow(MainWindow, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOCHILDREN);
	Display::FlushPending();
	++repaints;
	if (!painted || sample.presents != oldDraws + 1 || sample.uploads != oldUploads) {
		if (!mismatch) DebugString("TEST stale repaint at %d ok=%d presents=%u uploads=%u\n", current,
			int(painted), sample.presents - oldDraws, sample.uploads - oldUploads);
		mismatch = true;
	}
}

// All four tabs use the same screen coordinates but have separate hit
// targets. At 2160p there are 38 rows and the last cell has no buildable.
static bool CheckSidebar()
{
	using Strip = SidebarClass::StripClass;
	const int rows = Map.Max_Visible(), count = Map.GetVisibleCameoCount();
	if (rows <= 0 || count != rows * SidebarClass::COLUMNS ||
		count + SidebarClass::COLUMNS > SidebarClass::BUTTONS_PER_STRIP) return false;
	const auto &origin = Strip::SelectButton[0][0];
	// The benchmark always starts the local player as Americans.
	if (origin.X != SidebarRect.X + 22 || origin.Y != SidebarRect.Y + 70) return false;
	for (int tab = 0; tab < SidebarClass::STRIPS; ++tab) {
		for (int i = 0; i < count; ++i) {
			const auto &cell = Strip::SelectButton[tab][i];
			const int row = i / SidebarClass::COLUMNS;
			if (cell.Strip != &Map.Column[tab] || cell.Strip->ID != tab || cell.Index != i ||
				cell.X != origin.X + 63 * (i % SidebarClass::COLUMNS) ||
				cell.Y != origin.Y + row * SidebarClass::CAMEO_ROW_HEIGHT ||
				cell.Width != 60 || cell.Height != 48 || cell.X < SidebarRect.X ||
				cell.X + cell.Width > SidebarRect.X + SidebarRect.Width ||
				cell.Y + cell.Height > SidebarRect.Y + SidebarRect.Height) return false;
		}
	}
	DebugString("TEST sidebar rows=%d buttons_per_tab=%d tabs=%d\n", rows, count, int(SidebarClass::STRIPS));
	return true;
}

bool Tick(int n)
{
	Write();
	if (n == 0) {
		if (verify && !CheckSidebar()) {
			DebugString("TEST stale sidebar geometry\n");
			mismatch = true;
			return true;
		}
		times = fopen("frames.csv", "w");
		const auto *player = MCV(true);
		const auto *enemy = MCV(false);
		if (!times || !player || !enemy || Session.Options.AIPlayers != Opponents) {
			DebugString("TEST benchmark setup failed map=%s csv=%d player_mcv=%d enemy_mcv=%d units=%d ai=%d expected=%d\n",
				Scen->ScenarioName, int(times != nullptr), int(player != nullptr), int(enemy != nullptr),
				Units.Count(), Session.Options.AIPlayers, Opponents);
			return true;
		}
		fputs("frame,ms,presents,hp,x,y,units", times);
		for (const auto *name : FrameTiming::Names) fprintf(times, ",%s", name);
		fputs(",media_calls,sounds,paths,uploads,pixels,sprites,voxels,shadows\n", times);
		base = enemy->Get_Coord();
		DebugString("TEST perf factions %s vs %s start=(%d,%d)\n", player->House->Class->Name(), enemy->House->Class->Name(),
			player->Get_Coord().X / 256, player->Get_Coord().Y / 256);
		DebugString("TEST perf audio=%d opponents=%d\n", AudioDeviceAvailable(), Session.Options.AIPlayers);
		origin = lastCamera = TacticalMap->Get_Tactical_Position();
		DebugString("TEST perf map=%s speed=%d (internal=%d) seed=%d ally=%s enemy=%s AI=%d base=(%d,%d)\n",
			Scen->ScenarioName, Speed, Options.GameSpeed, CustomSeed, player->Class->Name(),
			enemy->Class->Name(), int(enemy->House->IQ), base.X, base.Y);
	}
	// Count effective motion after map-edge clamping, separately from
	// requests and shake (which can also shift the retained bitmap).
	const auto camera = TacticalMap->Get_Tactical_Position();
	if (camera.X != lastCamera.X || camera.Y != lastCamera.Y) ++cameraMoves;
	lastCamera = camera;
	if (n >= frameCount) {
		FrameTiming::active = nullptr;
		GameTest::Capture(L"battle.png");
		GameTest::Snapshot("battle.txt");
		if (!results) return true;
		PlayerLoses = true;
		return false;
	}
	auto *mcv = MCV(true);
	lastHP = mcv ? mcv->Strength : 0;
	lastX = mcv ? mcv->Get_Coord().X : 0;
	lastY = mcv ? mcv->Get_Coord().Y : 0;
	lastUnits = Units.Count();
	// Apply the same displacements to each run. The game still handles
	// reversal, decay, newly exposed borders and the command bar.
	if (shake && n % 29 == 4) {
		Map.ScreenX = n % 2 ? -6 : 5;
		Map.ScreenY = n % 4 == 1 ? -7 : n % 4 == 0 ? 0 : 8;
	}
	if (shake && n % 61 == 23) {
		Map.ScreenX = 0;
		Map.ScreenY = -9;
	}
	if (toolbar) {
		if (n % 1149 == 397) Map.Close_Thumb();
		if (n % 1149 == 728) Map.Open_Thumb();
	}
	if (toolbar && MouseCursor && n % 420 >= 360) {
		const int x = TacticalRect.Width - 29 - n % 100;
		const int y = TacticalRect.Height + 15;
		MouseCursor->Set_Mouse_Point(x, y);
		static_cast<WWMouseClass *>(MouseCursor)->Update_Mouse_Position(x, y, false);
	} else if (hover && MouseCursor) {
		const int x = TacticalRect.Width / 2 + (n * 3 % 310) - 155;
		const int y = TacticalRect.Height / 2 + (n % 140) - 70;
		// Update only the test process's software mouse.
		MouseCursor->Set_Mouse_Point(x, y);
		static_cast<WWMouseClass *>(MouseCursor)->Update_Mouse_Position(x, y, false);
	}
	if (deploy && n == order && mcv) {
		mcv->Select();
		mcv->Player_Assign_Mission(MISSION_UNLOAD);
		DebugString("TEST perf deployment ordered at %d\n", n);
	}
	if (contact && n >= order && !spotted && mcv) {
		for (int i = 0; i < Units.Count(); ++i) {
			auto *u = Units[i];
			if (!u || u->IsInLimbo || u->House == PlayerPtr || u->Strength <= 0 || !u->IsDiscoveredByPlayer) continue;
			if (_stricmp(u->Class->Name(), "HTNK") && _stricmp(u->Class->Name(), "MTNK")) continue;
			auto c = u->Get_Coord();
			if (!Map[c].IsVisible || Map[c].Is_Shrouded()) continue;
			DebugString("TEST perf spotted %s at %d (%d,%d) MCV=(%d,%d)\n", u->Class->Name(), n, c.X / 256, c.Y / 256, lastX / 256, lastY / 256);
			spotted = true;
			break;
		}
	}
	if (contact && n == order && mcv) {
		// By the time a late order arrives, a building may cover the
		// original start cell. Allow a real move order to a nearby cell.
		const Cell destination = targetX < 0 ? base.As_Cell() : Cell(targetX, targetY);
		if (!Map.In_Radar(destination)) {
			DebugString("TEST destination outside map\n");
			return true;
		}
		mcv->Select();
		mcv->Player_Assign_Mission(MISSION_MOVE, nullptr, &Map[destination], nullptr);
		DebugString("TEST perf ordered MCV at frame %d from (%d,%d) to cell (%d,%d)\n",
			n, lastX, lastY, destination.X, destination.Y);
	}
	if (pan) {
		const int phase = n % 192;
		TacticalMap->Set_Tactical_Position(Point2D(origin.X + (phase < 96 ? phase : 192 - phase) * 6, origin.Y));
	} else if (contact && !stay && n >= order && mcv) {
		TacticalMap->Set_Tactical_Position(mcv->Get_Coord());
	}
	current = n;
	sample = {};
	FrameTiming::active = &sample;
	previous = Clock();
	if (verify && n % 97 == 25) CheckRepaint();
	return false;
}

void EndOfPlay()
{
	FrameTiming::active = nullptr;
	if (current >= 0)
		DebugString("TEST end sequence at frame %d, %.2f ms\n", current, Ms(Clock() - previous));
	current = -1;
}

void TextEvent(unsigned message, bool empty)
{
	if (!scores) return;
	if (message == WM_TIMER) {
		if (empty) ++emptyTimers;
		else ++textTimers;
	} else if (message == WM_PAINT && !empty) {
		++textPaints;
		// Simulate slow text painting on a busy machine. Stop after
		// three seconds so even an unbounded message loop can return.
		if (stressScore && scoreReady && Ms(Clock() - scoreReady) < 3000) {
			++delayedPaints;
			Sleep(1);
		}
	}
}

void Finish()
{
	FrameTiming::active = nullptr;
	Write();
	if (times) fclose(times);
	if (scores) fclose(scores);
	times = scores = nullptr;
	DebugString("TEST perf scroll origin=%u bitmap=%u camera=%u\n", OriginShifts, BitmapScrolls, cameraMoves);
	if (verify) DebugString("TEST pixel comparison %s cpu=%d uploads=%d bars=%d restored=%d repaints=%d\n",
		mismatch ? "FAILED" : "passed", checks, textures, barChecks, restoredBars, repaints);
	if (TestAdapter::index >= 0) {
		DebugString("TEST GPU check %s readbacks=%u\n", TestAdapter::failed ? "FAILED" : "passed", TestAdapter::checked);
	}
	DebugString("TEST performance finished\n");
}

void Present()
{
	if (!scores) return;
	const auto now = Clock();
	fprintf(scores, "present,%.4f,%.4f\n", Ms(now - started), Ms(now - lastPresent));
	lastPresent = now;
}

void Score(ScorePhase phase)
{
	if (!Enabled) return;
	if (phase == ScorePhase::Begin) {
		FrameTiming::active = nullptr;
		scores = fopen("scores.csv", "w");
		started = lastPresent = Clock();
		scoreReady = 0;
	}
	if (phase == ScorePhase::Ready) scoreReady = Clock();
	if (phase == ScorePhase::Pump) {
		const bool due = stressScore ? Ms(Clock() - scoreReady) > (early ? 250 : 4100) :
			Ms(Clock() - started) > (early ? 830 : 4700);
		if (!clicked && due) {
			GameTest::Capture(L"score.png");
			clicked = GameTest::Post_Click_Control(IDC_MPSCORE_OK);
			if (clicked && scores) fprintf(scores, "click,%.4f,0\n", Ms(Clock() - started));
		}
		return;
	}
	if (!scores) return;
	fprintf(scores, "%s,%.4f,0\n", phase == ScorePhase::Begin ? "init" : phase == ScorePhase::Ready ? "ready" :
		phase == ScorePhase::Dismiss ? "exit" : "closed", Ms(Clock() - started));
	if (phase == ScorePhase::Closed) {
		fclose(scores);
		scores = nullptr;
		DebugString("TEST score text paints=%u timers=%u empty=%u delayed=%u\n", textPaints, textTimers, emptyTimers, delayedPaints);
	}
}
}
