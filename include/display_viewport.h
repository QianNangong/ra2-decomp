// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "game_edition.h"

namespace Display {
	inline constexpr int MaxDimension = 4096;

	constexpr bool ValidMode(int width, int height)
	{
		return width >= 640 && width <= MaxDimension && height >= 480 && height <= MaxDimension;
	}

	// RA2 can switch to a 640x400 menu. Do not expose that canvas as a
	// selectable battlefield resolution or as a YR display mode.
	inline bool ValidCanvas(int width, int height)
	{
		return ValidMode(width, height) || (Edition::IsRA2() && width == 640 && height == 400);
	}

	inline bool ParseDimension(const char *&text, int &dimension)
	{
		if (!text || *text < '0' || *text > '9') return false;
		int value = 0;
		while (*text >= '0' && *text <= '9') {
			value = value * 10 + *text++ - '0';
			if (value > MaxDimension) return false;
		}
		dimension = value;
		return true;
	}

	inline bool ParseMode(const char *text, int &width, int &height)
	{
		int w, h;
		if (!ParseDimension(text, w) || (*text != 'x' && *text != 'X')) return false;
		++text;
		if (!ParseDimension(text, h) || *text || !ValidMode(w, h)) return false;
		width = w;
		height = h;
		return true;
	}

	// Command-line dimensions have priority. Apply a complete, valid pair or
	// a known shell-compatible default, including when the INI is empty.
	inline void ReadMode(int &width, int &height, const char *widthText, const char *heightText)
	{
		if (ValidMode(width, height)) return;
		if (width <= 0 && (!ParseDimension(widthText, width) || *widthText)) width = 0;
		if (height <= 0 && (!ParseDimension(heightText, height) || *heightText)) height = 0;
		if (!ValidMode(width, height)) {
			width = Edition::IsRA2() ? 640 : 800;
			height = Edition::IsRA2() ? 480 : 600;
		}
	}

	struct Viewport {
		int left;
		int top;
		int width;
		int height;
		int logical_width;
		int logical_height;

		static Viewport Fit(int client_w, int client_h, int game_w, int game_h)
		{
			if (client_w <= 0 || client_h <= 0 || game_w <= 0 || game_h <= 0) return {};
			int w = client_w;
			int h = client_h;
			if (1LL * client_w * game_h > 1LL * client_h * game_w)
				w = int(1LL * client_h * game_w / game_h);
			else
				h = int(1LL * client_w * game_h / game_w);
			if (w == 0) w = 1;
			if (h == 0) h = 1;
			return {(client_w - w) / 2, (client_h - h) / 2, w, h, game_w, game_h};
		}

		// Outside the picture we still track the nearest edge for map scrolling.
		bool ToGame(int &x, int &y, bool clamp = true) const
		{
			if (!width || !height) return false;
			x -= left;
			y -= top;
			// Match Direct2D sampling at the center of each output pixel.
			const bool inside = x >= 0 && y >= 0 && x < width && y < height;
			x = x < 0 ? (clamp ? 0 : -1) : x >= width ? logical_width - int(clamp) : int((2LL * x + 1) * logical_width / (2LL * width));
			y = y < 0 ? (clamp ? 0 : -1) : y >= height ? logical_height - int(clamp) : int((2LL * y + 1) * logical_height / (2LL * height));
			return inside;
		}

		void ToClient(int &x, int &y) const
		{
			if (!logical_width || !logical_height) return;
			x = left + int((2LL * x + 1) * width / (2 * logical_width));
			y = top + int((2LL * y + 1) * height / (2 * logical_height));
		}
	};
}
