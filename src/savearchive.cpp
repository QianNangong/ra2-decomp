// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#include "always.h"
#include "savearchive.h"
#include "savepath.h"
#include "savever.h"

#include <array>
#include <cstring>
#include <cwchar>
#include <new>
#ifdef RA2_GAME_TESTS
#include <cstdarg>
#include <cstdio>
void __cdecl DebugString(char const *format, ...);
#endif

namespace save {
#ifdef RA2_GAME_TESTS
namespace {
struct Origin {
	const char *stage = "";
	const char *type = "";
	const char *fields = "";
	const void *record = nullptr;
	const void *slot = nullptr;
	const void *target = nullptr;
	unsigned offset = 0;
};
Origin active;
std::vector<Origin> origins;
}
void Trace(const char *format, ...)
{
	char message[1024];
	va_list args;
	va_start(args, format);
	vsnprintf(message, sizeof(message), format, args);
	va_end(args);
	DebugString(message);
}
void TraceStage(const char *name)
{
	active = {};
	active.stage = name;
	Trace("SAVE stage %s\n", name);
}
void TraceRecord(const char *name, const void *record)
{
	active.type = name;
	active.record = record;
	active.slot = nullptr;
	active.fields = "";
}
void TraceField(const char *names, const void *slot)
{
	active.fields = names;
	active.slot = slot;
}
void TraceFailure(const char *where, HRESULT hr)
{
	Trace("SAVE failed at %s hr=%08lx stage=%s record=%s %p fields=%s slot=%p\n",
		where, hr, active.stage, active.type, active.record, active.fields, active.slot);
}
#endif
namespace {
static_assert(sizeof(unsigned) == 4 && sizeof(wchar_t) == 2, "Win32 stream widths");
constexpr unsigned MaxPayload = 512u * 1024 * 1024;
constexpr unsigned Definition = 0x80000000u;
constexpr unsigned DescriptionChars = 128;
constexpr unsigned PlayerChars = 64;
constexpr unsigned HeaderWords = 12;
constexpr unsigned EditionOffset = HeaderWords * 4 + 2 * (DescriptionChars + PlayerChars);
constexpr unsigned HeaderBytes = EditionOffset + 8; // edition, then header CRC
using Header = std::array<unsigned char, HeaderBytes>;

// Windows game ports store all scalars in little-endian byte order.
unsigned word(const unsigned char *source)
{
	unsigned value;
	memcpy(&value, source, sizeof(value));
	return value;
}

void setword(unsigned char *target, unsigned value)
{
	memcpy(target, &value, sizeof(value));
}

unsigned checksum(const void *data, size_t length, unsigned previous = 0)
{
	static constexpr auto table = [] {
		std::array<unsigned, 256> values{};
		for (unsigned i = 0; i != 256; ++i) {
			unsigned crc = i;
			for (int bit = 0; bit != 8; ++bit)
				crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
			values[i] = crc;
		}
		return values;
	}();
	const auto *bytes = static_cast<const unsigned char *>(data);
	unsigned value = ~previous;
	for (size_t i = 0; i != length; ++i)
		value = (value >> 8) ^ table[(value ^ bytes[i]) & 255];
	return ~value;
}

struct Handle {
	HANDLE value;
	explicit Handle(HANDLE h) : value(h) {}
	Handle(const Handle &) = delete;
	Handle &operator=(const Handle &) = delete;
	~Handle() { close(); }
	bool close()
	{
		if (value == INVALID_HANDLE_VALUE) return false;
		const HANDLE handle = value;
		value = INVALID_HANDLE_VALUE;
		return CloseHandle(handle) != FALSE;
	}
	bool write(const void *data, DWORD size) const
	{
		DWORD written = 0;
		return size == 0 || (WriteFile(value, data, size, &written, nullptr) && written == size);
	}
	bool read(void *data, DWORD size) const
	{
		DWORD received = 0;
		return size == 0 || (ReadFile(value, data, size, &received, nullptr) && received == size);
	}
};

bool filePath(const char *filename, wchar_t (&path)[MAX_PATH], bool writing)
{
	const Path local(filename);
	wchar_t wide[MAX_PATH];
	if (!local.Available(writing) ||
		!MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, local.c_str(), -1, wide, MAX_PATH)) return false;
	DWORD length = GetFullPathNameW(wide, MAX_PATH, path, nullptr);
	return length > 0 && length < MAX_PATH;
}

struct TempFile {
	wchar_t name[MAX_PATH]{};
	~TempFile() { if (*name) DeleteFileW(name); }
};

template<size_t N>
bool getText(const unsigned char *data, wchar_t (&text)[N])
{
	memcpy(text, data, sizeof(text));
	return text[N-1] == L'\0';
}

void setText(unsigned char *data, const wchar_t *text, unsigned capacity)
{
	const size_t count = wcsnlen(text, capacity - 1);
	memcpy(data, text, count * sizeof(wchar_t));
}
}

HRESULT Archive::QueryInterface(REFIID iid, void **out)
{
	if (!out) return E_POINTER;
	*out = nullptr;
	if (iid != IID_IStream && iid != IID_ISequentialStream && iid != IID_IUnknown) return E_NOINTERFACE;
	*out = static_cast<IStream *>(this);
	AddRef();
	return S_OK;
}

HRESULT Archive::Stat(STATSTG *stat, DWORD)
{
	if (!stat) return E_POINTER;
	*stat = {};
	stat->type = STGTY_STREAM;
	stat->cbSize.QuadPart = content.size();
	return status;
}

HRESULT Archive::Fail(HRESULT error)
{
#ifdef RA2_GAME_TESTS
	if (SUCCEEDED(status)) TraceFailure("archive", error);
#endif
	if (SUCCEEDED(status)) status = FAILED(error) ? error : E_FAIL;
	return status;
}

HRESULT Archive::Read(void *data, ULONG bytes, ULONG *read)
{
	if (read) *read = 0;
	if (FAILED(status)) return status;
	if (!reading || (!data && bytes)) return Fail(E_INVALIDARG);
	if (bytes > content.size() - position) return Fail(STG_E_READFAULT);
	if (bytes) memcpy(data, content.data() + position, bytes);
	position += bytes;
	if (read) *read = bytes;
	return S_OK;
}

HRESULT Archive::Write(const void *data, ULONG bytes, ULONG *written)
{
	if (written) *written = 0;
	if (FAILED(status)) return status;
	if (reading || (!data && bytes)) return Fail(E_INVALIDARG);
	if (bytes > MaxPayload - content.size()) return Fail(STG_E_MEDIUMFULL);
	try {
		const auto *source = static_cast<const unsigned char *>(data);
		if (bytes) content.insert(content.end(), source, source + bytes);
	} catch (const std::bad_alloc &) {
		return Fail(E_OUTOFMEMORY);
	}
	if (written) *written = bytes;
	return S_OK;
}

HRESULT Archive::PutID(const void *target, bool definition)
{
	if (FAILED(status)) return status;
	unsigned id = 0;
	if (target) {
		try {
			auto inserted = numbers.emplace(target, unsigned(numbers.size() + 1));
			id = inserted.first->second;
#ifdef RA2_GAME_TESTS
			if (inserted.second) {
				if (id == 1) origins.clear();
				Origin origin = active;
				origin.target = target;
				origin.offset = unsigned(content.size());
				origins.push_back(origin);
			}
#endif
			if (id > MaxEntries) return Fail(STG_E_MEDIUMFULL);
			links.push_back(unsigned(content.size()) | (definition ? Definition : 0));
		} catch (const std::bad_alloc &) {
			return Fail(E_OUTOFMEMORY);
		}
	} else if (definition) {
		return Fail(E_INVALIDARG);
	}
	return Write(&id, sizeof(id), nullptr);
}

HRESULT Archive::GetID(unsigned &id, bool definition)
{
	id = 0;
	const auto offset = position;
	HRESULT hr = Read(&id, sizeof(id), nullptr);
	if (FAILED(hr)) return hr;
	if (!id) return definition ? Fail(STG_E_READFAULT) : S_OK;
	if (nextLink >= links.size() || links[nextLink++] != (offset | (definition ? Definition : 0)))
		return Fail(STG_E_READFAULT);
	return S_OK;
}

bool Archive::Finished() const
{
	return reading && SUCCEEDED(status) && position == content.size() && nextLink == links.size();
}

// Validate forward references and cycles without constructing game objects.
bool Archive::ValidateLinks(unsigned objectCount) const
{
	if (objectCount > MaxEntries || objectCount > links.size()) return false;
	std::vector<bool> known(objectCount, false);
	unsigned previousEnd = 0;
	unsigned defined = 0;
	for (unsigned link : links) {
		unsigned offset = link & ~Definition;
		if (offset < previousEnd || offset + 4u > content.size()) return false;
		unsigned id = word(content.data() + offset);
		if (id == 0 || id > objectCount) return false;
		if (link & Definition) {
			if (known[id - 1]) {
#ifdef RA2_GAME_TESTS
				Trace("SAVE duplicate definition id=%u offset=%u\n", id, offset);
#endif
				return false;
			}
			known[id - 1] = true;
			++defined;
		}
		previousEnd = offset + 4;
	}
#ifdef RA2_GAME_TESTS
	if (defined != objectCount && !numbers.empty()) {
		Trace("SAVE missing %u of %u definitions\n", objectCount - defined, objectCount);
		unsigned reported = 0;
		for (unsigned i = 0; i < objectCount && i < origins.size() && reported < 64; ++i) {
			if (known[i]) continue;
			auto &o = origins[i];
			Trace("SAVE missing id=%u target=%p offset=%u stage=%s record=%s %p slot=+0x%x fields=%s\n",
				i + 1, o.target, o.offset, o.stage, o.type, o.record,
				uintptr_t(o.slot) - uintptr_t(o.record), o.fields);
			++reported;
		}
	}
#endif
	return defined == objectCount;
}

bool Archive::BeginRestore()
{
	if (reading || FAILED(status) || content.empty() || !ValidateLinks(unsigned(numbers.size()))) {
		Fail(STG_E_INVALIDHEADER);
		return false;
	}
	// A live game's rollback copy never touches disk. Drop all address keys
	// before the objects they identified are torn down.
	numbers.clear();
	reading = true;
	return true;
}

bool Archive::Publish(const char *filename, SaveVersionInfo &info)
{
	if (reading || FAILED(status) || content.empty() || !ValidateLinks(unsigned(numbers.size()))) {
		Fail(STG_E_INVALIDHEADER);
		return false;
	}
	const auto ioFailure = [this]() {
		const DWORD error = GetLastError();
		Fail(error ? HRESULT_FROM_WIN32(error) : STG_E_WRITEFAULT);
		return false;
	};

	Header header{};
	memcpy(header.data(), "RA2SAVE", 8);
	setword(&header[8], Version);
	setword(&header[12], unsigned(content.size()));
	setword(&header[16], unsigned(links.size()));
	setword(&header[20], unsigned(numbers.size()));
	const unsigned linkBytes = unsigned(links.size() * sizeof(unsigned));
	setword(&header[24], checksum(links.data(), linkBytes, checksum(content.data(), content.size())));
	setword(&header[28], info.Get_Game_Type());
	setword(&header[32], info.Get_Campaign_Number());
	setword(&header[36], info.Get_Scenario_Number());
	FILETIME time = info.Get_Last_Time();
	setword(&header[40], time.dwLowDateTime);
	setword(&header[44], time.dwHighDateTime);
	setText(&header[48], info.Get_Scenario_Description(), DescriptionChars);
	setText(&header[48 + 2 * DescriptionChars], info.Get_Player_House(), PlayerChars);
	setword(&header[EditionOffset], EditionID());
	setword(&header[HeaderBytes - 4], checksum(header.data(), HeaderBytes - 4));

	wchar_t path[MAX_PATH]{}, directory[MAX_PATH]{};
	if (!filePath(filename, path, true)) {
		Fail(STG_E_INVALIDNAME);
		return false;
	}
	wcscpy_s(directory, path);
	auto *slash = wcsrchr(directory, L'\\');
	if (!slash) {
		Fail(STG_E_INVALIDNAME);
		return false;
	}
	slash[1] = L'\0';
	TempFile temp;
	if (!GetTempFileNameW(directory, L"ra2", 0, temp.name)) {
		temp.name[0] = L'\0';
		return ioFailure();
	}
	Handle output(CreateFileW(temp.name, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING,
		FILE_ATTRIBUTE_NORMAL, nullptr));
	if (output.value == INVALID_HANDLE_VALUE ||
		!output.write(header.data(), HeaderBytes) ||
		!output.write(content.data(), DWORD(content.size())) ||
		!output.write(links.data(), linkBytes) ||
		!FlushFileBuffers(output.value) || !output.close()) return ioFailure();
	if (!MoveFileExW(temp.name, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return ioFailure();
	temp.name[0] = L'\0';
	return true;
}

bool Archive::OpenFile(const char *filename, SaveVersionInfo &info, bool headerOnly)
{
	wchar_t path[MAX_PATH]{};
	if (!filePath(filename, path, false) || !content.empty() || reading || FAILED(status)) return false;
	Handle input(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
		FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
	Header header{};
	LARGE_INTEGER size{};
	if (input.value == INVALID_HANDLE_VALUE || !GetFileSizeEx(input.value, &size) ||
		!input.read(header.data(), HeaderBytes) ||
		memcmp(header.data(), "RA2SAVE", 8) || word(&header[8]) != Version ||
		word(&header[EditionOffset]) != EditionID() ||
		checksum(header.data(), HeaderBytes - 4) != word(&header[HeaderBytes - 4])) return false;
	const unsigned bytes = word(&header[12]);
	const unsigned count = word(&header[16]);
	const unsigned objects = word(&header[20]);
	if (!bytes || bytes > MaxPayload || count > bytes / 4 || objects > MaxEntries || objects > count ||
		size.QuadPart != HeaderBytes + bytes + count * 4) return false;
	wchar_t description[DescriptionChars], player[PlayerChars];
	if (!getText(&header[48], description) || !getText(&header[48 + 2 * DescriptionChars], player)) return false;

	if (!headerOnly) {
		try {
			content.resize(bytes);
			links.resize(count);
			if (!input.read(content.data(), bytes) || !input.read(links.data(), count * 4) ||
				checksum(links.data(), count * 4, checksum(content.data(), bytes)) != word(&header[24]) ||
				!ValidateLinks(objects)) return false;
		} catch (const std::bad_alloc &) {
			return false;
		}
		reading = true;
	}

	info.Set_Internal_Version(Version);
	info.Set_Version(Version);
	info.Set_Game_Type(word(&header[28]));
	info.Set_Campaign_Number(word(&header[32]));
	info.Set_Scenario_Number(word(&header[36]));
	FILETIME time{word(&header[40]), word(&header[44])};
	info.Set_Last_Time(time);
	info.Set_Scenario_Description(description);
	info.Set_Player_House(player);
	return true;
}

bool Archive::Open(const char *filename, SaveVersionInfo &info)
{
	return OpenFile(filename, info, false);
}

bool Archive::Inspect(const char *filename, SaveVersionInfo &info)
{
	Archive reader;
	return reader.OpenFile(filename, info, true);
}

HRESULT WriteID(IStream *stream, const void *target, bool definition)
{
	auto *archive = dynamic_cast<Archive *>(stream);
	return archive ? archive->PutID(target, definition) : E_INVALIDARG;
}

HRESULT ReadID(IStream *stream, unsigned &id, bool definition)
{
	auto *archive = dynamic_cast<Archive *>(stream);
	return archive ? archive->GetID(id, definition) : E_INVALIDARG;
}

HRESULT Error(IStream *stream, HRESULT hr)
{
	auto *archive = dynamic_cast<Archive *>(stream);
	return archive ? archive->Fail(hr) : hr;
}

HRESULT ReadCount(IStream *stream, int &count, int limit)
{
	count = 0;
	if (!stream) return E_POINTER;
	int value = 0;
	if (stream->Read(&value, sizeof(value), nullptr) != S_OK || value < 0 || value > limit)
		return Error(stream);
	count = value;
	return S_OK;
}

HRESULT WriteCount(IStream *stream, int count, int limit)
{
	if (!stream) return E_POINTER;
	if (count < 0 || count > limit) return Error(stream, E_INVALIDARG);
	return stream->Write(&count, sizeof(count), nullptr);
}
}
