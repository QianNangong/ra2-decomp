// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#include "always.h"
#include "blowpipe.h"
#include "blwstraw.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
void Check(bool ok, int line)
{
	if (!ok) {
		std::fprintf(stderr, "Blowfish compatibility check failed on line %d\n", line);
		std::exit(1);
	}
}
#define CHECK(test) Check((test), __LINE__)

// Standard Blowfish known-answer vectors, including non-symmetric input bytes.
void Check_Blocks()
{
	const struct Vector {
		unsigned char key[8], plain[8], cipher[8];
	} cases[] = {
		{ {}, {}, {0x4e,0xf9,0x97,0x45,0x61,0x98,0xdd,0x78} },
		{ {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff}, {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
			{0x51,0x86,0x6f,0xd5,0xb8,0x5e,0xcb,0x8a} },
		{ {0x30}, {0x10,0,0,0,0,0,0,1}, {0x7d,0x85,0x6f,0x9a,0x61,0x30,0x63,0xf2} },
	};
	BlowfishEngine engine;
	unsigned char buf[8];
	for (const auto &test : cases) {
		engine.Submit_Key(test.key, sizeof(test.key));
		CHECK(engine.Encrypt(test.plain, sizeof(buf), buf) == sizeof(buf));
		CHECK(!std::memcmp(buf, test.cipher, sizeof(buf)));
		CHECK(engine.Decrypt(buf, sizeof(buf), nullptr) == sizeof(buf));
		CHECK(!std::memcmp(buf, test.plain, sizeof(buf)));
	}
	engine.Submit_Key(nullptr, 0);
	CHECK(engine.Encrypt(cases[1].plain, sizeof(buf), buf) == sizeof(buf));
	CHECK(!std::memcmp(buf, cases[1].plain, sizeof(buf)));
	CHECK(engine.Decrypt(buf, -1, buf) == 0);
	CHECK(engine.Encrypt(nullptr, 8, buf) == 0);
}

class Fragments final : public Straw {
public:
	Fragments(const unsigned char *data, int length, int limit) : Data(data), Left(length), Limit(limit) {}
	int Get(void *out, int count) override
	{
		const int n = std::min(Left, std::min(count, Limit));
		std::memcpy(out, Data, n);
		Data += n;
		Left -= n;
		return n;
	}
private:
	const unsigned char *Data;
	int Left;
	int Limit;
};

class Sink final : public Pipe {
public:
	unsigned char Data[40]{};
	int Size = 0;
	int Put(const void *input, int count) override
	{
		CHECK(count >= 0 && count <= int(sizeof(Data)) - Size);
		std::memcpy(Data + Size, input, count);
		Size += count;
		return count;
	}
};

void Check_Stream(const unsigned char *key, const unsigned char *input, const unsigned char *expected,
	int length, int fragment, bool decrypt)
{
	Sink sink;
	BlowPipe writer(decrypt ? BlowPipe::DECRYPT : BlowPipe::ENCRYPT);
	writer.Put_To(sink);
	writer.Key(key, BlowfishEngine::MAX_KEY_LENGTH);
	int written = 0;
	for (int i = 0; i < length; i += fragment) {
		written += writer.Put(input + i, std::min(fragment, length - i));
	}
	CHECK(written + writer.End() == length);
	CHECK(writer.Flush() == 0 && sink.Size == length);
	CHECK(!std::memcmp(expected, sink.Data, length));

	Fragments source(input, length, fragment);
	BlowStraw reader(decrypt ? BlowStraw::DECRYPT : BlowStraw::ENCRYPT);
	reader.Get_From(source);
	reader.Key(key, BlowfishEngine::MAX_KEY_LENGTH);
	unsigned char result[40]{};
	int got = 0;
	while (got < length) {
		const int n = reader.Get(result + got, 5);
		CHECK(n == std::min(5, length - got));
		got += n;
	}
	CHECK(reader.Get(result, 1) == 0);
	CHECK(!std::memcmp(expected, result, length));
}

void Check_Archive_Format()
{
	// PyCryptodome Blowfish ECB with key bytes 0..55 and input bytes 0..31.
	// A MIX stream leaves the final incomplete block in its original byte order.
	constexpr unsigned char blocks[] = {
		0x37,0x3c,0x66,0xbb,0xa5,0x0e,0xb9,0xcc,0x49,0x1f,0x7a,0xa0,0x2c,0xc4,0x09,0xa2,
		0x12,0x12,0x5b,0x24,0x69,0x71,0x44,0xab,0x35,0x98,0xa1,0xdd,0xdc,0x74,0x68,0x22,
	};
	unsigned char bytes[56];
	for (int i = 0; i < 56; ++i) bytes[i] = static_cast<unsigned char>(i);
	BlowfishEngine engine;
	engine.Submit_Key(bytes, sizeof(bytes));
	for (int size = 0; size < 40; ++size) {
		const int whole = size - size % 8;
		unsigned char expected[40], out[41]{};
		std::memcpy(expected, blocks, whole);
		std::memcpy(expected + whole, bytes + whole, size - whole);
		CHECK(engine.Encrypt(bytes, size, out + 1) == whole);
		CHECK(!std::memcmp(out + 1, expected, size));
		CHECK(engine.Decrypt(out + 1, size, out + 1) == whole);
		CHECK(!std::memcmp(out + 1, bytes, size));
		for (const int fragment : {1, 3, 8, 13, 40}) {
			Check_Stream(bytes, bytes, expected, size, fragment, false);
			Check_Stream(bytes, expected, bytes, size, fragment, true);
		}
	}
}
}

int __cdecl main()
{
	Check_Blocks();
	Check_Archive_Format();
	std::puts("Blowfish compatibility passed (3 vectors, 56-byte key, 400 fragmented stream cases)");
	return 0;
}
