// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "savefields.h"
#include "swizzle.h"

namespace save {
// Reserve the final storage before requesting fixups. A failed read leaves
// null slots in a live container, never object IDs disguised as pointers.
inline HRESULT ReadReferenceCount(IStream *stream, int &count, int limit = MaxEntries)
{
	HRESULT hr = ReadCount(stream, count, limit);
	if (FAILED(hr)) return hr;
	if (auto *archive = dynamic_cast<Archive *>(stream)) {
		if (unsigned(count) > archive->Remaining() / sizeof(unsigned)) return Error(stream);
	}
	return S_OK;
}

template<class T> HRESULT ReadReference(IStream *stream, T *&slot)
{
	slot = nullptr;
	unsigned id = 0;
	HRESULT hr = ReadID(stream, id);
	if (SUCCEEDED(hr)) hr = Swizzler.RequestObject(id, &slot);
	return FAILED(hr) ? Error(stream, hr) : S_OK;
}

template<class List> HRESULT ReadReferences(IStream *stream, List &list, int limit = MaxEntries)
{
	int count;
	HRESULT hr = ReadReferenceCount(stream, count, limit);
	if (FAILED(hr)) return hr;
	list.Clear();
	if (count && !list.Resize(count)) return Error(stream, E_OUTOFMEMORY);
	for (int i = 0; i < count; ++i) {
		if (!list.Add(nullptr)) return Error(stream, E_OUTOFMEMORY);
		hr = ReadReference(stream, list[i]);
		if (FAILED(hr)) return hr;
	}
	return S_OK;
}

// A record here has at least one object reference. Its owner can either
// store the record inline or own each heap-allocated node individually.
template<class List> HRESULT ReadRecords(IStream *stream, List &list, int limit = MaxEntries)
{
	using Item = std::remove_reference_t<decltype(list[0])>;
	using Node = std::remove_pointer_t<Item>;
	int count;
	HRESULT hr = ReadReferenceCount(stream, count, limit);
	if (FAILED(hr)) return hr;
	if constexpr (std::is_pointer_v<Item>) {
		for (int i = 0; i < list.Count(); ++i) delete list[i];
	}
	list.Clear();
	if (count && !list.Resize(count)) return Error(stream, E_OUTOFMEMORY);
	for (int i = 0; i < count; ++i) {
		if (!list.Add(Item{})) return Error(stream, E_OUTOFMEMORY);
		Node *node;
		if constexpr (std::is_pointer_v<Item>) {
			node = list[i] = new Node{};
		} else {
			node = &list[i];
		}
		hr = TransferFields(stream, typeid(Node), node, true, true);
		if (FAILED(hr)) return Error(stream, hr);
	}
	return S_OK;
}
}
