// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#include <winsock2.h>
#include "always.h"
#include "session.h"
#include "_timer.h"
#include "dsurface.h"
#include "preview_codec.h"
#include "csf_reader.h"
#include "cstream.h"
#include "xstraw.h"
#include "ini.h"
#include <cstdio>
#include <cstdlib>
#include <memory>

TTimerClass<SystemTimerClass> TickCount;
ULONG COMRefCount = 0;

// session.h instantiates a vector deleting destructor even though these
// packets contain no Wstring. Reject any unexpected owned text.
Wstring::~Wstring() { if (str) std::abort(); }

#define CHECK(expr) do { if (!(expr)) { \
	std::fprintf(stderr, "%s(%d) failed %s\n", __FILE__, __LINE__, #expr); \
	std::exit(1); \
} } while (0)

static void CheckCompressedStream()
{
	CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
	IStream *backing = nullptr;
	CHECK(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &backing)));
	CStreamClass stream;
	std::vector<unsigned char> raw(2 * 65536 + 123), copy(raw.size());
	unsigned rng = 7;
	for (auto &byte : raw) {
		rng = rng * 1664525 + 1013904223;
		byte = static_cast<unsigned char>(rng >> 24);
	}
	ULONG count;
	CHECK(SUCCEEDED(stream.Link_Stream(backing)));
	CHECK(stream.Write(raw.data(), 35, &count) == S_OK && count == 35);
	CHECK(stream.Write(raw.data() + 35, raw.size() - 35, &count) == S_OK && count == raw.size() - 35);
	CHECK(stream.Commit(STGC_DEFAULT) == S_OK);
	CHECK(SUCCEEDED(stream.Unlink_Stream(nullptr)));
	CHECK(backing->Seek({}, STREAM_SEEK_SET, nullptr) == S_OK);
	CHECK(SUCCEEDED(stream.Link_Stream(backing)));
	CHECK(stream.Read(copy.data(), 65536 + 3, &count) == S_OK && count == 65536 + 3);
	CHECK(stream.Read(copy.data() + count, copy.size() - count, &count) == S_OK && count == 65536 + 120);
	CHECK(copy == raw);
	CHECK(SUCCEEDED(stream.Unlink_Stream(nullptr)));

	for (unsigned mode = 0; mode < 4; ++mode) {
		unsigned sizes[] = {3u, 1u};
		if (mode == 0) sizes[0] = CStreamClass::COMPRESSED_CAPACITY + 1;
		if (mode == 1) sizes[1] = CStreamClass::BUFFER_SIZE + 1;
		if (mode == 2) sizes[1] = 0;
		CHECK(backing->SetSize({}) == S_OK);
		CHECK(backing->Seek({}, STREAM_SEEK_SET, nullptr) == S_OK);
		CHECK(backing->Write(sizes, sizeof(sizes), &count) == S_OK);
		CHECK(backing->Seek({}, STREAM_SEEK_SET, nullptr) == S_OK);
		CHECK(SUCCEEDED(stream.Link_Stream(backing)));
		CHECK(FAILED(stream.Read(copy.data(), 1, &count)) && count == 0);
		CHECK(SUCCEEDED(stream.Unlink_Stream(nullptr)));
	}
	backing->Release();
	CoUninitialize();
}

static void CheckIni()
{
	std::string list;
	for (int i = 0; i < 2500; ++i) IniText::Append(list, i ? ", %d" : "%d", i);
	const std::string text = "[First]\r\nlist=" + list + "\r\n[Second]\r\nlist=last";
	BufferStraw input(text.data(), int(text.size()));
	INIClass ini;
	CHECK(ini.Load(input));
	char section[16] = "First";
	auto value = ini.Get_Value(section, "list");
	CHECK(value == list);
	std::strcpy(section, "Second");
	CHECK(ini.Get_Value(section, "list") == "last");
	IniText::Tokens tokens(value);
	for (int i = 0; i < 2500; ++i) {
		int number;
		CHECK(tokens.Integer(number) && number == i);
		IniText::Tokens nested("12,13");
		CHECK(nested.Integer(number) && number == 12);
	}
	CHECK(!tokens.Next());
	IniText::Tokens invalid("2147483648,-2147483649,10oops");
	int number;
	CHECK(!invalid.Integer(number) && !invalid.Integer(number) && !invalid.Integer(number));

	const std::string merge = "[First]\nkey=" + list;
	BufferStraw patch(merge.data(), int(merge.size()));
	CHECK(ini.Load(patch) && ini.Get_Value("First", "key") == list);
	char one[2] = {'x', 'y'};
	CHECK(!ini.Get_String("First", "key", nullptr, one, 1) && !one[0] && one[1] == 'y');
	std::wstring wide(7000, L'\x4e2d');
	CHECK(ini.Put_UnicodeString("First", "wide", wide.c_str()));
	std::vector<wchar_t> target(wide.size() + 2, L'!');
	CHECK(ini.Get_UnicodeString("First", "wide", nullptr, target.data(), wide.size() + 1) == wide.size());
	CHECK(wide == target.data() && target.back() == L'!');
	CHECK(ini.Get_UnicodeString("First", "wide", nullptr, target.data(), 3) == 2 && !target[2] && target[3] != 0);
	CHECK(ini.Get_UnicodeString("First", "none", nullptr, target.data(), 3) == 0 && !target[0]);
}

static void CheckStringTable()
{
	std::string bytes;
	auto append = [&bytes](int number) { bytes.append(reinterpret_cast<const char *>(&number), 4); };
	for (int field : {CSF_SIGNATURE, 3, 1, 1, 0, 9, CSF_LABEL_SIGNATURE, 1, 96}) append(field);
	bytes.append(96, 'K');
	append(CSF_EXVALUE_SIGNATURE);
	std::wstring text = L"  word  one \n two\t  ";
	text.append(10000, L'\x6c49');
	append(int(text.size()));
	for (wchar_t symbol : text) {
		symbol = static_cast<wchar_t>(~symbol);
		bytes.append(reinterpret_cast<const char *>(&symbol), 2);
	}
	append(5000);
	bytes.append(5000, 'x');
	CsfText::Table table;
	CHECK(CsfText::Reader(bytes.data(), bytes.size()).Parse(table));
	CHECK(table.Language == CSF_CHINESE && table.LabelCount == 1 && table.Values.size() == 1);
	const auto &value = table.Values.at(std::string(96, 'k'));
	CHECK(value.Extra.size() == 5000 && value.Text == L"word one\ntwo\t" + std::wstring(10000, L'\x6c49'));
	CHECK(!CsfText::Reader(bytes.data(), bytes.size() - 1).Parse(table));
	CHECK(value.Extra.size() == 5000);
	bytes[35] = '\xff';
	CHECK(!CsfText::Reader(bytes.data(), bytes.size()).Parse(table));
}

void CheckStockStrings()
{
	unsigned size;
	int total = 0;
	while (std::fread(&size, sizeof(size), 1, stdin) == 1) {
		CHECK(size && size <= 16 * 1024 * 1024);
		std::vector<unsigned char> bytes(size);
		CHECK(std::fread(bytes.data(), 1, size, stdin) == size);
		CsfText::Table table;
		CHECK(CsfText::Reader(bytes.data(), bytes.size()).Parse(table));
		CHECK(table.LabelCount > 0 && !table.Values.empty());
		total += table.LabelCount;
	}
	CHECK(total > 0);
	std::printf("%d installed CSF labels read\n", total);
}

static void CheckLoopback()
{
	constexpr unsigned payload = MAX_SEND_FILE_PACKET_SIZE;
	static_assert(sizeof(RemoteFileTransferType) <= MAX_SERIAL_PACKET_SIZE);
	static_assert(sizeof(SerialPacketType) <= MAX_SERIAL_PACKET_SIZE);
	static_assert(sizeof(GlobalPacketType) <= MAX_IPX_PACKET_SIZE);
	DSurface image(160, 100);
	for (int y = 0; y < 100; ++y) {
		for (int x = 0; x < 160; ++x) {
			CHECK(image.Put_Pixel(Point2D(x,y), Pack_RGB32(x, y, x+y)));
		}
	}
	std::vector<unsigned char> data;
	CHECK(PreviewCodec::EncodeNetwork(image, data) && data.size() > payload);
	GlobalPacketType info{};
	info.Command = NET_FILE_INFO;
	CHECK(FileChunk::Describe(info.FileInfo, "Test/VeryLongMapFilename.yrm", data.size(), payload));
	char name[192];
	CHECK(FileChunk::ReadName(info.FileInfo, name, sizeof(name), DownloadKind::Scenario, payload));
	CHECK(std::strcmp(name, "VeryLongMapFilename.yrm") == 0);
	CHECK(!FileChunk::ReadName(info.FileInfo, name, 8, DownloadKind::Scenario, payload));
	CHECK(!FileChunk::ReadName(info.FileInfo, name, sizeof(name), DownloadKind::Preview, payload));
	CHECK(!FileChunk::IsName("../outside.map", 15, DownloadKind::Scenario));
	std::memset(info.FileInfo.Name, 'x', sizeof(info.FileInfo.Name));
	CHECK(!FileChunk::ReadName(info.FileInfo, name, sizeof(name), DownloadKind::Scenario, payload));
	CHECK(FileChunk::Describe(info.FileInfo, "Preview.bin", data.size(), payload));

	WSADATA wsa{};
	CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
	SOCKET host = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	SOCKET peer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	CHECK(host != INVALID_SOCKET && peer != INVALID_SOCKET);
	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	CHECK(bind(host, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
	CHECK(bind(peer, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
	int addrLen = sizeof(address);
	CHECK(getsockname(peer, reinterpret_cast<sockaddr *>(&address), &addrLen) == 0);
	DWORD timeout = 2000;
	CHECK(setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char *>(&timeout), sizeof(timeout)) == 0);

	CommBufferClass queue(2, 2, MAX_IPX_PACKET_SIZE, sizeof(sockaddr_in));
	CHECK(!queue.Get_Receive(-1) && !queue.Get_Send(2));
	CHECK(!queue.Queue_Send(&info, -1) && !queue.Queue_Receive(&info, MAX_IPX_PACKET_SIZE + 1));
	CHECK(!queue.Queue_Send(&info, sizeof(info), &address, sizeof(address) + 1));
	auto wire = [&](auto &sent, auto &received) {
		char scratch[MAX_IPX_PACKET_SIZE];
		const int size = sizeof(sent);
		CHECK(queue.Queue_Send(&sent, size, &address, sizeof(address)));
		int length = size - 1;
		CHECK(!queue.UnQueue_Send(scratch, &length, 0));
		length = sizeof(scratch);
		sockaddr_in dest{};
		int extra = sizeof(dest);
		CHECK(queue.UnQueue_Send(scratch, &length, 0, &dest, &extra));
		CHECK(length == size && sendto(host, scratch, length, 0, reinterpret_cast<sockaddr *>(&dest), extra) == size);
		length = recv(peer, scratch, sizeof(scratch), 0);
		CHECK(length == size && queue.Queue_Receive(scratch, length));
		length = size - 1;
		CHECK(!queue.UnQueue_Receive(&received, &length, 0));
		length = sizeof(received);
		CHECK(queue.UnQueue_Receive(&received, &length, 0) && length == size);
		CHECK(!queue.Num_Receive() && !queue.Num_Send());
	};
	GlobalPacketType control{};
	wire(info, control);
	CHECK(control.Command == NET_FILE_INFO && FileChunk::ReadName(control.FileInfo, name, sizeof(name), DownloadKind::Preview, payload));
	FileChunk::Receiver file(control.FileInfo.Length, payload);
	CHECK(!file.Data() && !file.Complete());
	RemoteFileTransferType packet{}, received{};
	packet.Command = (SerialCommandType)NET_FILE_CHUNK;
	const int blocks = (int(data.size()) + payload - 1) / payload;
	for (int i = blocks - 1; i >= 0; --i) {
		const unsigned offset = i * payload;
		packet.BlockNumber = static_cast<unsigned short>(i);
		packet.BlockLength = static_cast<unsigned short>((data.size() - offset) < payload ? data.size() - offset : payload);
		std::memcpy(packet.RawData, data.data() + offset, packet.BlockLength);
		wire(packet, received);
		CHECK(!file.Accept(received, offsetof(RemoteFileTransferType, RawData) + packet.BlockLength - 1));
		CHECK(file.Accept(received, sizeof(received)));
		received.RawData[0] ^= 1;
		CHECK(!file.Accept(received, sizeof(received)));
		if (i) CHECK(!file.Data() && !file.Complete());
	}
	CHECK(file.Complete() && file.Percent() == 100 && !std::memcmp(file.Data(), data.data(), data.size()));
	std::unique_ptr<DSurface> result(PreviewCodec::DecodeNetwork(file.Data(), control.FileInfo.Length));
	CHECK(result && result->Get_Width() == 80 && result->Get_Height() == 50);
	CHECK(result->Get_Pixel(Point2D(40, 25)) == image.Get_Pixel(Point2D(80, 50)));
	closesocket(host);
	closesocket(peer);
	WSACleanup();
	std::printf("Loopback passed, %d reversed UDP blocks, %u bytes, %u-byte control, %u-byte chunk\n",
		blocks, control.FileInfo.Length, unsigned(sizeof(control)), unsigned(sizeof(packet)));
}

void CheckTransfer()
{
	CheckCompressedStream();
	CheckIni();
	CheckStringTable();
	CheckLoopback();
}
