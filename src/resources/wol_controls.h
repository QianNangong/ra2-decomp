// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "game_edition.h"
#include "resource_ids.h"

namespace WOLControls {
	// RA2 has a combined clan and ladder button. Only the custom match
	// lobby uses a different control ID. My Information uses 1672 in both.
	inline int ClanButton(int dialog)
	{
		return Edition::IsRA2() && dialog == IDD_WOL_CUSTOM_MATCH ? IDC_LADDER : IDC_CLAN;
	}

	// ShellExecute also accepts local paths and registered protocols. Only
	// allow web links without embedded credentials or command delimiters.
	inline bool IsWebLink(const char *url)
	{
		if (!url) return false;
		const char *host;
		if (!_strnicmp(url, "https://", 8)) host = url + 8;
		else if (!_strnicmp(url, "http://", 7)) host = url + 7;
		else return false;
		for (const char *p = host; *p; ++p) {
			if ((unsigned char)*p <= ' ' || *p == 127 || strchr("\"'\\<>", *p)) return false;
		}
		const char *end = host + strcspn(host, "/?#");
		if (host == end || memchr(host, '@', end - host)) return false;
		const char *port = host;
		if (*host == '[') {
			// A bracketed IPv6 host can contain colons before the port.
			port = host + 1 + strspn(host + 1, "0123456789abcdefABCDEF:.");
			if (port == host + 1 || port >= end || *port++ != ']') return false;
		} else {
			port += strcspn(host, ":/?#");
			if (port == host || *host == '.' || port[-1] == '.') return false;
		}
		if (port == end) return true;
		if (*port++ != ':' || port == end) return false;
		unsigned number = 0;
		for (; port < end; ++port) {
			if (*port < '0' || *port > '9') return false;
			number = number * 10 + (*port - '0');
			if (number > 65535) return false;
		}
		return number != 0;
	}
}
