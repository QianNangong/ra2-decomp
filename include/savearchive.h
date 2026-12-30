// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "win.h"
#include <objidl.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

class SaveVersionInfo;

namespace save {

#ifdef RA2_GAME_TESTS
void Trace(const char *format, ...);
void TraceStage(const char *name);
void TraceRecord(const char *name, const void *record);
void TraceField(const char *names, const void *slot);
void TraceFailure(const char *where, HRESULT hr);
#endif

// The version describes fields on disk. Bump it when their meaning, order or width changes.
constexpr unsigned Version = 0x0200000c;
constexpr int MaxEntries = 1024 * 1024;

// All game serializers operate synchronously on one sequential stream. A failed
// operation poisons the stream even if its immediate caller ignores the result.
class Archive final : public IStream {
public:
	Archive() = default;
	Archive(const Archive &) = delete;
	Archive &operator=(const Archive &) = delete;

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override;
	ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
	ULONG STDMETHODCALLTYPE Release() override { return 1; }
	HRESULT STDMETHODCALLTYPE Read(void *data, ULONG bytes, ULONG *read) override;
	HRESULT STDMETHODCALLTYPE Write(const void *data, ULONG bytes, ULONG *written) override;
	HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER, DWORD, ULARGE_INTEGER *) override { return STG_E_INVALIDFUNCTION; }
	HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return STG_E_INVALIDFUNCTION; }
	HRESULT STDMETHODCALLTYPE CopyTo(IStream *, ULARGE_INTEGER, ULARGE_INTEGER *, ULARGE_INTEGER *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return status; }
	HRESULT STDMETHODCALLTYPE Revert() override { return STG_E_INVALIDFUNCTION; }
	HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return STG_E_INVALIDFUNCTION; }
	HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return STG_E_INVALIDFUNCTION; }
	HRESULT STDMETHODCALLTYPE Stat(STATSTG *stat, DWORD flags) override;
	HRESULT STDMETHODCALLTYPE Clone(IStream **) override { return E_NOTIMPL; }

	HRESULT Fail(HRESULT error);
	HRESULT Status() const { return status; }
	size_t Remaining() const { return reading ? content.size() - position : 0; }
	bool Finished() const;
	HRESULT PutID(const void *target, bool definition);
	HRESULT GetID(unsigned &id, bool definition);
	bool BeginRestore();
	bool Publish(const char *filename, SaveVersionInfo &info);
	bool Open(const char *filename, SaveVersionInfo &info);
	static bool Inspect(const char *filename, SaveVersionInfo &info);

private:
	bool OpenFile(const char *filename, SaveVersionInfo &info, bool headerOnly);
	bool ValidateLinks(unsigned objectCount) const;

	std::vector<unsigned char> content;
	std::vector<unsigned> links;
	std::unordered_map<const void *, unsigned> numbers;
	unsigned position = 0;
	unsigned nextLink = 0;
	bool reading = false;
	HRESULT status = S_OK;
};

HRESULT WriteID(IStream *stream, const void *target, bool definition = false);
HRESULT ReadID(IStream *stream, unsigned &id, bool definition = false);
HRESULT ReadCount(IStream *stream, int &count, int limit = MaxEntries);
HRESULT WriteCount(IStream *stream, int count, int limit = MaxEntries);
HRESULT Error(IStream *stream, HRESULT hr = STG_E_READFAULT);

} // namespace save
