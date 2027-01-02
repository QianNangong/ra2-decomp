// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Linked only by the smoke-test target, never by the production executable.
#include "always.h"
#include "game_edition.h"
#include "game_driver.h"
#include "d2d_display.h"
#include "rect.h"
#include "win.h"
#include "windlg.h"
#include "msgloop.h"
#include "../src/resources/edition_resources.h"
#include "../src/resources/wol_controls.h"
#include "../src/resources/ra2_shell.h"
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "windowscodecs.lib")
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>

extern Rect *CommandBarRect;

namespace {
HANDLE log_file = INVALID_HANDLE_VALUE;
HDESK desktop;
DWORD image_base;
const wchar_t *capture_file;

bool Record_Frame(const Pixel32 *data, int width, int height, int stride)
{
	using Microsoft::WRL::ComPtr;
	ComPtr<IWICImagingFactory> factory;
	ComPtr<IWICStream> stream;
	ComPtr<IWICBitmapEncoder> encoder;
	ComPtr<IWICBitmapFrameEncode> frame;
	WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGR;
	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
		FAILED(factory->CreateStream(&stream)) ||
		FAILED(stream->InitializeFromFilename(capture_file, GENERIC_WRITE)) ||
		FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
		FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
		FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
		FAILED(frame->SetSize(width, height)) || FAILED(frame->SetPixelFormat(&format))) return false;
	ComPtr<IWICBitmap> source;
	ComPtr<IWICFormatConverter> converter;
	return SUCCEEDED(factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppBGR,
			stride, stride * height, (BYTE *)data, &source)) &&
		SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
		SUCCEEDED(converter->Initialize(source.Get(), format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
		SUCCEEDED(frame->WriteSource(converter.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}


void Trace(const char *message)
{
	if (log_file == INVALID_HANDLE_VALUE || !message) return;
	DWORD written;
	WriteFile(log_file, message, DWORD(strlen(message)), &written, nullptr);
}

LONG CALLBACK Report_Fault(EXCEPTION_POINTERS *fault)
{
	auto code = fault->ExceptionRecord->ExceptionCode;
	if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_INT_DIVIDE_BY_ZERO &&
		code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW &&
		code != EXCEPTION_ARRAY_BOUNDS_EXCEEDED) return EXCEPTION_CONTINUE_SEARCH;
	const auto context = fault->ContextRecord;
	char buf[512];
	snprintf(buf, sizeof(buf), "\nFault %08lx at %08lx, base %08lx, address %08lx\n"
		"eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx\n", code, context->Eip,
		image_base, fault->ExceptionRecord->ExceptionInformation[1], context->Eax, context->Ebx,
		context->Ecx, context->Edx, context->Esi, context->Edi);
	Trace(buf);
	void *stack[36];
	auto n = CaptureStackBackTrace(0, 36, stack, nullptr);
	for (unsigned i = 0; i < n; ++i) {
		snprintf(buf, sizeof(buf), "  %08lx\n", DWORD(stack[i]));
		Trace(buf);
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

BOOL CALLBACK Describe_Window(HWND window, LPARAM)
{
	DWORD process;
	GetWindowThreadProcessId(window, &process);
	if (process != GetCurrentProcessId() || !IsWindowVisible(window)) return TRUE;
	char buffer[192]{};
	GetWindowTextA(window, buffer, sizeof(buffer));
	if (!buffer[0]) return TRUE;
	char cname[80]{};
	GetClassNameA(window, cname, sizeof(cname));
	Trace("  window ");
	Trace(cname);
	Trace(" ");
	Trace(buffer);
	Trace("\n");
	if (!strcmp(cname, "#32770")) EnumChildWindows(window, Describe_Window, 0);
	return TRUE;
}

DWORD WINAPI Timeout_Diagnostics(void *)
{
	while (true) {
		Sleep(5000);
		EnumDesktopWindows(desktop, Describe_Window, 0);
	}
}
}

// Old diagnostic call sites contain incompatible printf arguments. Record the
// literal, which identifies each call without dereferencing unrelated data.
void __cdecl DebugString(const char *format, ...)
{
	if (!format) return;
	if (!strchr(format, '%')) Trace(format);
	else if (!strncmp(format, "TEST ", 5)) {
		char buffer[512]{};
		va_list args;
		va_start(args, format);
		vsnprintf(buffer, sizeof(buffer), format, args);
		va_end(args);
		Trace(buffer);
	}
}

void __cdecl DebugStringNoPrefix(const char *format, ...)
{
	DebugString(format);
}

// Test only the address filter. Do not read settings or launch the browser.
static bool Check_WOL_Links()
{
	const char *valid[] = {"http://example.invalid", "HTTPS://example.invalid:8443/ladder?q=a%20b", "https://[::1]/"};
	const char *invalid[] = {
		nullptr, "", "https://", "http:///local", "https://?page", "file:///C:/page", "C:\\page",
		"\\\\server\\page", "http://C:/page", "http://user@example.invalid", "http://example.invalid:65536/",
		"https://example.invalid/a b", "https://example.invalid/\"b", "https://example.invalid/'b",
		"https://example.invalid/\n", "https://example.invalid/\x01", "https://example.invalid/\x7f"
	};
	for (auto url : valid) if (!WOLControls::IsWebLink(url)) return false;
	for (auto url : invalid) if (WOLControls::IsWebLink(url)) return false;
	return true;
}

bool Start_Game_Tests()
{
	log_file = CreateFileA("smoke.log", GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
	if (log_file == INVALID_HANDLE_VALUE) return false;
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
	image_base = DWORD(GetModuleHandle(nullptr));
	AddVectoredExceptionHandler(1, Report_Fault);
	desktop = GetThreadDesktop(GetCurrentThreadId());
	char name[80]{};
	DWORD length;
	if (!desktop || !GetUserObjectInformationA(desktop, UOI_NAME, name, sizeof(name), &length) ||
		strncmp(name, "RA2GameTest-", 12)) {
		Trace("Please run this test with tools/modern/smoke.py.\n");
		return false;
	}
	// Exercise the actual PE lookup for an unchanged dialog, a relocated
	// template and a dialog that was renumbered between releases.
	auto check_dialog = [](int id, int ra2, int yr) {
		auto module = GetModuleHandleA(nullptr);
		auto name = EditionResources::Dialog(module, MAKEINTRESOURCEA(id));
		return name == MAKEINTRESOURCEA(Edition::IsRA2() ? ra2 : yr) && FindResourceA(module, name, RT_DIALOG);
	};
	if (!check_dialog(IDD_TEMPLATE, 198, 198) || !check_dialog(IDD_MAIN_MENU, 226, 10226) ||
		!check_dialog(IDD_WOL_CONNECTING, 300, 304) ||
		!check_dialog(IDD_WOL_CUSTOM_MATCH, 275, 10275) || !check_dialog(IDD_WOL_MYINFO, 276, 10276) ||
		WOLControls::ClanButton(IDD_WOL_CUSTOM_MATCH) != (Edition::IsRA2() ? 1368 : 1672) ||
		WOLControls::ClanButton(IDD_WOL_MYINFO) != 1672) {
		Trace("TEST dialog lookup failed\n");
		return false;
	}
	if (!Check_WOL_Links()) {
		Trace("TEST WOL link filter failed\n");
		return false;
	}
	// Never switch the user's desktop. Ordinary game windows run on this one.
	auto timer = CreateThread(nullptr, 0, Timeout_Diagnostics, nullptr, 0, nullptr);
	if (timer) CloseHandle(timer);
	GameTest::Save = strstr(GetCommandLineA(), "-test-save") != nullptr;
	GameTest::Load = strstr(GetCommandLineA(), "-test-load") != nullptr;
	GameTest::RandomMap = strstr(GetCommandLineA(), "-test-random") != nullptr;
	GameTest::Skirmish = GameTest::RandomMap || strstr(GetCommandLineA(), "-test-skirmish") != nullptr;
	GameTest::CampaignRun = strstr(GetCommandLineA(), "-test-progression") != nullptr;
	GameTest::ReloadAutosaves = GameTest::CampaignRun && strstr(GetCommandLineA(), "-test-reload-autosaves");
	GameTest::Tutorial = strstr(GetCommandLineA(), "-test-tutorial") != nullptr;
	GameTest::Soviet = strstr(GetCommandLineA(), "-test-soviet") != nullptr;
	constexpr char opponent_switch[] = "-test-opponent=";
	for (int i = 1; i < __argc; ++i) {
		if (!strncmp(__argv[i], opponent_switch, sizeof(opponent_switch) - 1))
			GameTest::Opponent = __argv[i] + sizeof(opponent_switch) - 1;
	}
	GameTest::Endurance = strstr(GetCommandLineA(), "-test-endurance") != nullptr;
	if (GameTest::Skirmish && GameTest::Save) {
		extern int CustomSeed;
		constexpr char seed_option[] = "-test-seed=";
		for (int i = 1; i < __argc; ++i) {
			if (strncmp(__argv[i], seed_option, sizeof(seed_option) - 1)) continue;
			char *end = nullptr;
			const long long seed = strtoll(__argv[i] + sizeof(seed_option) - 1, &end, 10);
			if (*end || !seed || seed < INT_MIN || seed > INT_MAX) return false;
			CustomSeed = static_cast<int>(seed);
		}
	}
	GameTest::Extended = strstr(GetCommandLineA(), "-test-extended") != nullptr;
	GameTest::DeleteSave = strstr(GetCommandLineA(), "-test-delete") != nullptr;
	GameTest::Menus = GameTest::DeleteSave || GameTest::RandomMap || strstr(GetCommandLineA(), "-test-menus") != nullptr;
	GameTest::Focus = strstr(GetCommandLineA(), "-test-focus") != nullptr;
	GameTest::Logic = strstr(GetCommandLineA(), "-test-logic") != nullptr;
	if (!FrameProfile::Configure()) return false;
	GameTest::FullMovies = strstr(GetCommandLineA(), "-test-movies") != nullptr;
	if (GameTest::DeleteSave && !GameTest::Begin_Delete_Test(name)) return false;
#ifdef RA2_LAN_TESTS
	if (strncmp(name, "RA2GameTest-LAN-", 16) || !GameTest::Configure_Lan()) return false;
#endif
	Trace("TEST WinMain\n");
	return true;
}

namespace {
void Menu_Record(const char *name, int id, int step, unsigned left, unsigned right, unsigned lit, unsigned gold)
{
	static FILE *trace = fopen("menu-frames.csv", "w");
	static LARGE_INTEGER frequency = {}, start = {};
	if (!trace) return;
	if (!frequency.QuadPart) {
		QueryPerformanceFrequency(&frequency);
		QueryPerformanceCounter(&start);
		fprintf(trace, "us,event,id,step,left,right,lit,gold\n");
	}
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	fprintf(trace, "%lld,%s,%d,%d,%08x,%08x,%u,%u\n",
		(now.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart, name, id, step, left, right, lit, gold);
	fflush(trace);
}
}

void GameTest::Menu_Event(const char *event, int id, int step)
{
	// Save_File blocks immediately after displaying the progress notice.
	// Capture the first fully painted frame while that dialog still exists.
	if (DeleteSave && id == IDD_MSGBOX_1 && !strcmp(event, "ready")) Capture(L"save-progress.png");
	if (!strcmp(event, "title-loop")) TitleLooped = true;
	if (!strcmp(event, "ready")) ReadyDialog = id;
	else if (!strcmp(event, "create") || !strcmp(event, "out")) ReadyDialog = 0;
	if (Menus) Menu_Record(event, id, step, 0, 0, 0, 0);
}

bool GameTest::Post_Click_Control(int id)
{
	auto button = GetDlgItem(WS_Top_Window(), id);
	if (!button || !IsWindowVisible(button) || !IsWindowEnabled(button)) return false;
	RECT rect{};
	GetWindowRect(button, &rect);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&rect), 2);
	int x = (rect.left + rect.right) / 2;
	int y = (rect.top + rect.bottom) / 2;
	Menu_Event("click", id);
	DebugString("TEST click %d at %lu\n", id, GetTickCount());
	Display::GetViewport(MainWindow).ToClient(x, y);
	// Route through the same scaled mouse path as actual player clicks.
	// Do not move the user's cursor or put events on their input desktop.
	return PostMessage(MainWindow, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y)) &&
		PostMessage(MainWindow, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
}

bool GameTest::Click_Control(int id)
{
	if (!Post_Click_Control(id)) return false;
	Windows_Message_Handler();
	return true;
}

void GameTest::Capture(const wchar_t *file)
{
	capture_file = file;
	Display::Flush();
	capture_file = nullptr;
}

namespace {
// Check the submitted RGB image as well as control geometry. A popup
// can be centered while its text is clipped or the old save list shows
// through. The campaign menus render gold text on darker art.
bool Check_Mission_Prompt(const Pixel32 *data, int width, int height, int stride)
{
	HWND dialog = WS_Top_Window();
	RECT panel{}, text{};
	if (!dialog || !GetWindowRect(dialog, &panel) ||
		!GetWindowRect(GetDlgItem(dialog, IDC_MSGBOX_TEXT), &text)) return false;
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&panel), 2);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&text), 2);
	int first_x = width, first_y = height;
	int outside = 0, letters = 0;
	for (int y = 0; y < height; ++y) {
		const auto row = data + y * (stride / sizeof(Pixel32));
		for (int x = 0; x < width; ++x) {
			if ((row[x] & 0xffffff) != 0xffff00) continue;
			if (x < panel.left || x >= panel.right || y < panel.top || y >= panel.bottom) ++outside;
			if (x < text.left || x >= text.right || y < text.top || y >= text.bottom) continue;
			++letters;
			if (x < first_x) first_x = x;
			if (y < first_y) first_y = y;
		}
	}
	const int dx = first_x - text.left, dy = first_y - text.top;
	DebugString("TEST popup %ls text inset=%d,%d gold=%d outside=%d\n", capture_file, dx, dy, letters, outside);
	return letters > 20 && outside < 20 && dx <= 12 && dy <= 12;
}

// Check the actual pixels in each inset of the fixed score artwork, without
// deriving the expected positions from the dialog or its control rectangles.
bool Check_Mission_Score(const Pixel32 *data, int width, int height, int stride)
{
	const auto frame = RA2Shell::Layout(width, height);
	if (frame.x < 0 || frame.y < 0 || frame.height < 400) return false;
	const int left = (width - 640) / 2;
	auto row_y = [&](int y) {
		// The small frame keeps a 30-pixel command bar at the bottom.
		return frame.y + (frame.Shortfall() ? MulDiv(y, frame.height - 30, 450) : y);
	};
	static constexpr struct {
		const char *name;
		int x0, y0, x1, y1;
		bool centered;
	} fields[] = {
		{"rank",       43,   8, 428,  31, false},
		{"message",    43,  32, 428, 104, false},
		{"kills",      43, 105, 210, 128, false},
		{"count",     216, 105, 427, 128, false},
		{"par label",  80, 372, 215, 399, true},
		{"par",        80, 400, 215, 427, true},
		{"time label",256, 372, 390, 399, true},
		{"time",      256, 400, 390, 427, true},
	};
	bool valid = true;
	for (const auto &field : fields) {
		int pixels = 0, first = field.x1, last = field.x0;
		const int bottom = row_y(field.y1);
		for (int y = row_y(field.y0); y < bottom; ++y) {
			const auto line = data + y * (stride / sizeof(Pixel32)) + left;
			for (int x = field.x0; x < field.x1; ++x) {
				// Recently revealed digits can be lighter than pure yellow.
				const auto p = line[x];
				if (((p >> 16) & 255) < 200 || ((p >> 8) & 255) < 200 || (p & 255) > 64) continue;
				if (x < first) first = x;
				if (x > last) last = x;
				++pixels;
			}
		}
		const int offset = (first + last + 1 - field.x0 - field.x1) / 2;
		if (pixels < 10 || (field.centered && abs(offset) > 9)) {
			DebugString("TEST score %ls field %s gold=%d offset=%d\n", capture_file, field.name, pixels, offset);
			valid = false;
		}
	}
	return valid;
}
}

void GameTest::Present(const Pixel32 *data, int width, int height, int stride)
{
	const auto frame = RA2Shell::Layout(width, height);
	const int panel = frame.width - 168;
	if (Menus && frame.x >= 0 && frame.y >= 0) {
		unsigned left = 0, right = 0, lit = 0, gold = 0;
		for (int y = 15; y < frame.height - 38; y += 5) {
			const auto row = data + (y + frame.y) * (stride / sizeof(Pixel32)) + frame.x;
			for (int x = 15; x < panel - 15; x += 5) {
				const unsigned pixel = row[x] & 0xffffff;
				left = left * 16777619u ^ pixel;
				if (pixel & 0xe0e0e0) ++lit;
			}
			for (int x = panel + 18; x < frame.width - 15; ++x) {
				const unsigned pixel = row[x] & 0xffffff;
				right = right * 16777619u ^ pixel;
				if (pixel == 0xffff00) ++gold;
			}
		}
		Menu_Record("frame", 0, 0, left, right, lit, gold);
	}
	if (capture_file) {
		Trace(Record_Frame(data, width, height, stride) ? "TEST screenshot recorded\n" : "TEST screenshot failed\n");
		auto is = [](const wchar_t *name) { return wcscmp(capture_file, name) == 0; };
		if (DeleteSave && (is(L"save-overwrite.png") || is(L"save-progress.png") || is(L"save-notice.png") ||
			is(L"delete-confirm.png") || is(L"delete-confirm-again.png") || is(L"delete-last-confirm.png"))) {
			if (Check_Mission_Prompt(data, width, height, stride))
				Trace("TEST popup text visible without background controls\n");
		}
		auto count = [&](int left, int top, int right, int bottom, Pixel32 color = 0xffff00) {
			unsigned pixels = 0;
			if (left < 0 || top < 0 || right > frame.width || bottom > frame.height) return pixels;
			for (int y = top; y < bottom; ++y) {
				const auto line = data + (y + frame.y) * (stride / sizeof(Pixel32)) + frame.x;
				for (int x = left; x < right; ++x) {
					if ((line[x] & 0xffffff) == color) ++pixels;
				}
			}
			return pixels;
		};
		// Inspect the submitted frame before any hover can invalidate controls.
		// Checking the HWND state alone misses a blank or misplaced dialog.
		if (is(L"command-bar.png")) {
			// The sidebar can be visible even when the whole command strip is black.
			if (CommandBarRect && CommandBarRect->X == 0 && CommandBarRect->Width > 0 &&
				CommandBarRect->Width <= width && CommandBarRect->Y >= 0 && CommandBarRect->Y < height &&
				CommandBarRect->Y + CommandBarRect->Height == height) {
				int lit = 0;
				for (int y = CommandBarRect->Y; y < height; ++y) {
					const auto line = data + y * (stride / sizeof(Pixel32));
					for (int x = 0; x < CommandBarRect->Width; ++x) if (line[x] & 0xffffff) ++lit;
				}
				if (lit > CommandBarRect->Width) Trace("TEST command bar visible after menu\n");
			}
		} else if (!wcsncmp(capture_file, L"score-", 6)) {
			Trace(Check_Mission_Score(data, width, height, stride)
				? "TEST score all eight fields drawn\n" : "TEST score fields misplaced\n");
		} else if (is(L"menu.png") || is(L"single.png")) {
			if (count(panel + 13, 160, frame.width, frame.height) > 100) Trace("TEST menu rendered with gold text\n");
		} else if (is(L"map-first.png") || is(L"map-returned.png")) {
			const int cx = panel / 2, cy = frame.height / 2;
			if (count(cx - 212, cy - 174, cx - 6, cy - 50) > 50 &&
				count(cx + 20, cy - 174, cx + 199, cy + 170) > 200 &&
				count(panel + 13, 200, frame.width - 10, frame.height - 25) > 100) Trace("TEST map lists and buttons drawn\n");
		} else if (is(L"lobby-first.png") || is(L"skirmish.png") || is(L"skirmish-returned.png") ||
			is(L"map-cancel.png") || is(L"map-accepted.png")) {
			const int cx = panel / 2, cy = frame.height / 2;
			const int flag = cx - (Edition::IsRA2() ? 23 : 96);
			const int flag_y = frame.Shortfall() ? 6 : cy - (Edition::IsRA2() ? 225 : 245);
			if (count(flag, flag_y, flag + 57, flag_y + 54, 0xffffff) > 40) Trace("TEST lobby flags drawn\n");
			if (count(30, 15, panel - 20, cy - 110) > 100 && count(40, cy - 18, panel - 40, cy + 125) > 100 &&
				count(panel + 13, 210, frame.width - 10, frame.height - 25) > 100) Trace("TEST lobby settings and buttons drawn\n");
		}
	}
	static bool seen = false;
	if (seen) return;
	for (int y = 0; y < height; y += 4) {
		for (int x = 0; x < width; x += 4) {
			if (data[y * (stride / sizeof(Pixel32)) + x] != data[0]) {
				Trace("TEST color frame presented\n");
				seen = true;
				return;
			}
		}
	}
}
