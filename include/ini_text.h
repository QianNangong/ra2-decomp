// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#pragma once

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

namespace IniText {

// A final line without CR/LF still contains a complete value. Reuse capacity
// for the next line and reserve a second nul for the section parser.
template<class Source>
int ReadLine(Source &file, std::string &line, bool &eof)
{
	line.clear();
	eof = false;
	for (;;) {
		char c;
		if (file.Get(&c, 1) != 1) {
			eof = line.empty();
			break;
		}
		if (c == '\n') break;
		if (c != '\r') line.push_back(c);
	}
	const int length = static_cast<int>(line.size());
	line.push_back('\0');
	return length;
}

// Each parser owns its cursor. Type lookups can themselves parse other lists.
class Tokens {
public:
	explicit Tokens(std::string value) : Data(std::move(value)) {}
	bool Empty() const { return Data.empty(); }

	char *Next()
	{
		while (Position < Data.size()) {
			size_t begin = Position;
			while (Position < Data.size() && Data[Position] != ',') ++Position;
			size_t end = Position;
			if (Position < Data.size()) ++Position;
			while (begin < end && static_cast<unsigned char>(Data[begin]) <= ' ') ++begin;
			while (end > begin && static_cast<unsigned char>(Data[end - 1]) <= ' ') --end;
			if (begin != end) {
				if (end < Data.size()) Data[end] = '\0';
				return Data.data() + begin;
			}
		}
		return nullptr;
	}

	bool Integer(int &value)
	{
		const char *field = Next();
		if (!field) return false;
		char *end = nullptr;
		const long long parsed = std::strtoll(field, &end, 10);
		if (*end || parsed < INT_MIN || parsed > INT_MAX) return false;
		value = static_cast<int>(parsed);
		return true;
	}

private:
	std::string Data;
	size_t Position = 0;
};

template<class... Args>
void Append(std::string &out, const char *format, Args... args)
{
	const int length = std::snprintf(nullptr, 0, format, args...);
	if (length <= 0) return;
	const size_t start = out.size();
	out.resize(start + length);
	std::snprintf(out.data() + start, length + 1, format, args...);
}

}
