// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#pragma once

#include "csf.h"
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace CsfText {

struct IgnoreCase {
	using is_transparent = void;
	bool operator()(const std::string &a, const std::string &b) const { return _stricmp(a.c_str(), b.c_str()) < 0; }
	bool operator()(const std::string &a, const char *b) const { return _stricmp(a.c_str(), b) < 0; }
	bool operator()(const char *a, const std::string &b) const { return _stricmp(a, b.c_str()) < 0; }
};

struct Value {
	std::wstring Text;
	std::string Extra;
};

struct Table {
	CSFLanguages Language = CSF_UNKNOWN;
	int LabelCount = 0;
	std::map<std::string, Value, IgnoreCase> Values;
};

class Reader {
public:
	Reader(const void *data, size_t length) : Cursor(static_cast<const char *>(data)), Remaining(length) {}

	bool Parse(Table &result)
	{
		static_assert(sizeof(CSFHeader) == 24 && sizeof(wchar_t) == 2);
		CSFHeader header;
		if (!Cursor || !Read(header) || header.Signature != CSF_SIGNATURE ||
			header.NumLabels <= 0 || header.NumValues <= 0 ||
			static_cast<size_t>(header.NumLabels) > Remaining / 12 ||
			static_cast<size_t>(header.NumValues) > Remaining / 8) return false;

		Table table;
		table.LabelCount = header.NumLabels;
		table.Language = header.CSFVersion < 2 ? CSF_US : header.Language;
		if (static_cast<unsigned>(table.Language) >= CSF_UNKNOWN) table.Language = CSF_UNKNOWN;

		int remainingValues = header.NumValues;
		for (int label = 0; label < header.NumLabels; ++label) {
			int id, count;
			std::string key;
			if (!Read(id) || id != CSF_LABEL_SIGNATURE || !Read(count) ||
				count < 0 || count > remainingValues || !ReadBytes(key)) return false;
			remainingValues -= count;
			for (int i = 0; i < count; ++i) {
				Value value;
				if (!Read(id) || (id != CSF_VALUE_SIGNATURE && id != CSF_EXVALUE_SIGNATURE) ||
					!ReadText(value.Text)) return false;
				if (id == CSF_EXVALUE_SIGNATURE && !ReadBytes(value.Extra)) return false;
				// The game displays the first value. Some shipped files also
				// contain duplicate labels differing only in capitalization.
				if (i == 0) table.Values.emplace(std::move(key), std::move(value));
			}
		}
		if (Remaining || remainingValues) return false;
		result = std::move(table);
		return true;
	}

private:
	template<class T> bool Read(T &value)
	{
		if (Remaining < sizeof(value)) return false;
		std::memcpy(&value, Cursor, sizeof(value));
		Cursor += sizeof(value);
		Remaining -= sizeof(value);
		return true;
	}

	bool ReadBytes(std::string &value)
	{
		int length;
		if (!Read(length) || length < 0 || static_cast<size_t>(length) > Remaining) return false;
		value.assign(Cursor, length);
		Cursor += length;
		Remaining -= length;
		return value.find('\0') == std::string::npos;
	}

	bool ReadText(std::wstring &value)
	{
		int length;
		if (!Read(length) || length < 0 || static_cast<size_t>(length) > Remaining / sizeof(wchar_t)) return false;
		value.reserve(length);
		bool lineStart = true;
		bool space = false;
		for (int i = 0; i < length; ++i) {
			wchar_t raw;
			if (!Read(raw)) return false;
			const wchar_t c = static_cast<wchar_t>(~raw);
			if (c == L' ') {
				space = !lineStart;
			} else {
				lineStart = c == L'\n' || c == L'\t';
				if (space && !lineStart) value.push_back(L' ');
				value.push_back(c);
				space = false;
			}
		}
		return true;
	}

	const char *Cursor;
	size_t Remaining;
};

}
