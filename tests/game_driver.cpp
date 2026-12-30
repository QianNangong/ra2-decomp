// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Linked only by the smoke-test target, never by the production executable.
#include "always.h"
#include "game_driver.h"
#include "d2d_display.h"
#include "win.h"
#include "windlg.h"
#include "msgloop.h"
#include "../src/resources/resource_ids.h"
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "windowscodecs.lib")
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>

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
	// Never switch the user's desktop. Ordinary game windows run on this one.
	auto timer = CreateThread(nullptr, 0, Timeout_Diagnostics, nullptr, 0, nullptr);
	if (timer) CloseHandle(timer);
	GameTest::Save = strstr(GetCommandLineA(), "-test-save") != nullptr;
	GameTest::Load = strstr(GetCommandLineA(), "-test-load") != nullptr;
	GameTest::RandomMap = strstr(GetCommandLineA(), "-test-random") != nullptr;
	GameTest::Skirmish = GameTest::RandomMap || strstr(GetCommandLineA(), "-test-skirmish") != nullptr;
	GameTest::Soviet = strstr(GetCommandLineA(), "-test-soviet") != nullptr;
	GameTest::Extended = strstr(GetCommandLineA(), "-test-extended") != nullptr;
	GameTest::DeleteSave = strstr(GetCommandLineA(), "-test-delete") != nullptr;
	GameTest::Menus = GameTest::DeleteSave || GameTest::RandomMap || strstr(GetCommandLineA(), "-test-menus") != nullptr;
	GameTest::Focus = strstr(GetCommandLineA(), "-test-focus") != nullptr;
	GameTest::Logic = strstr(GetCommandLineA(), "-test-logic") != nullptr;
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
// through. The Allied menu renders text in pure yellow on darker art.
bool Check_Mission_Prompt(const Pixel32 *data, int width, int height, int stride, bool progress)
{
	HWND dialog = WS_Top_Window();
	RECT panel{}, text{};
	if (!dialog || !GetWindowRect(dialog, &panel) ||
		!GetWindowRect(GetDlgItem(dialog, IDC_MSGBOX_TEXT), &text)) return false;
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&panel), 2);
	MapWindowPoints(nullptr, MainWindow, reinterpret_cast<POINT *>(&text), 2);
	int first_x = width, first_y = height, last_x = 0, last_y = 0;
	int outside = 0, letters = 0;
	for (int y = 0; y < height; ++y) {
		const auto row = data + y * (stride / sizeof(Pixel32));
		for (int x = 0; x < width; ++x) {
			if ((row[x] & 0xffffff) != 0xffff00) continue;
			if (x < panel.left || x >= panel.right || y < panel.top || y >= panel.bottom) ++outside;
			if (x < text.left || x >= text.right || y < text.top || y >= text.bottom) continue;
			++letters;
			if (x < first_x) first_x = x;
			if (x > last_x) last_x = x;
			if (y < first_y) first_y = y;
			if (y > last_y) last_y = y;
		}
	}
	const int dx = (first_x + last_x + 1 - width) / 2;
	const int dy = (first_y + last_y + 1 - height) / 2;
	DebugString("TEST popup %ls text offset=%d,%d gold=%d outside=%d\n", capture_file, dx, dy, letters, outside);
	return letters > 20 && outside < 20 && abs(dx) <= 12 && (!progress || abs(dy) <= 12);
}
}

void GameTest::Present(const Pixel32 *data, int width, int height, int stride)
{
	if (Menus && width == 800 && height == 600) {
		unsigned left = 0, right = 0, lit = 0, gold = 0;
		for (int y = 15; y < 562; y += 5) {
			const auto row = data + y * (stride / sizeof(Pixel32));
			for (int x = 15; x < 617; x += 5) {
				const unsigned pixel = row[x] & 0xffffff;
				left = left * 16777619u ^ pixel;
				if (pixel & 0xe0e0e0) ++lit;
			}
			for (int x = 650; x < 785; ++x) {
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
			if (Check_Mission_Prompt(data, width, height, stride, is(L"save-progress.png")))
				Trace("TEST popup text visible without background controls\n");
		}
		auto count = [&](int left, int top, int right, int bottom, Pixel32 color = 0xffff00) {
			unsigned pixels = 0;
			if (width != 800 || height != 600) return pixels;
			for (int y = top; y < bottom; ++y) {
				const auto line = data + y * (stride / sizeof(Pixel32));
				for (int x = left; x < right; ++x) {
					if ((line[x] & 0xffffff) == color) ++pixels;
				}
			}
			return pixels;
		};
		// Inspect the submitted frame before any hover can invalidate controls.
		// Checking the HWND state alone misses a blank or misplaced dialog.
		if (is(L"menu.png") || is(L"single.png")) {
			if (count(640, 200, 800, 600) > 100) Trace("TEST menu rendered with gold text\n");
		} else if (is(L"map-first.png") || is(L"map-returned.png")) {
			if (count(114, 126, 310, 250) > 50 && count(336, 126, 515, 470) > 200 &&
				count(645, 200, 790, 575) > 100) Trace("TEST map lists and buttons drawn\n");
		} else if (is(L"lobby-first.png") || is(L"skirmish.png") || is(L"skirmish-returned.png") ||
			is(L"map-cancel.png") || is(L"map-accepted.png")) {
			if (count(220, 55, 277, 109, 0xffffff) > 40) Trace("TEST lobby flags drawn\n");
			if (count(50, 30, 590, 110) > 100 && count(70, 282, 535, 393) > 100 &&
				count(645, 242, 790, 575) > 100) Trace("TEST lobby settings and buttons drawn\n");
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
