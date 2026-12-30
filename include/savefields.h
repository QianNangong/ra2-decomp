// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "savearchive.h"
#include <type_traits>
#include <typeinfo>

namespace save {

HRESULT TransferFields(IStream *stream, const std::type_info &type, void *object, bool reading);
HRESULT TransferFields(IStream *stream, const std::type_info &type, void *object, bool reading, bool stable);
HRESULT SaveObject(IStream *stream, IPersistStream *object);
HRESULT LoadObject(IStream *stream, REFIID iid, void **out, const std::type_info *expected = nullptr);
bool SaveLighting(IStream *stream);
bool LoadLighting(IStream *stream);

template<class T>
HRESULT Write(IStream *stream, const T &value)
{
	if constexpr (std::is_pointer_v<T>) {
		return WriteID(stream, value);
	} else if constexpr (std::is_same_v<T, bool>) {
		unsigned char bit = value ? 1 : 0;
		return stream->Write(&bit, 1, nullptr);
	} else if constexpr (std::is_enum_v<T>) {
		int number = static_cast<int>(value);
		return stream->Write(&number, sizeof(number), nullptr);
	} else if constexpr (std::is_arithmetic_v<T>) {
		return stream->Write(&value, sizeof(value), nullptr);
	} else if constexpr (std::is_array_v<T>) {
		for (auto &item : value) {
			HRESULT hr = Write(stream, item);
			if (FAILED(hr)) return hr;
		}
		return S_OK;
	} else {
		return TransferFields(stream, typeid(value), const_cast<T *>(&value), false);
	}
}

template<class T>
HRESULT Read(IStream *stream, T &value)
{
	if constexpr (std::is_pointer_v<T>) {
		// List elements may move while a vector grows. Register their final slots
		// with Swizzle_Pointer once all elements have been appended.
		unsigned id = 0;
		HRESULT hr = ReadID(stream, id);
		value = reinterpret_cast<T>(static_cast<uintptr_t>(id));
		return hr;
	} else if constexpr (std::is_same_v<T, bool>) {
		unsigned char bit = 0;
		if (stream->Read(&bit, 1, nullptr) != S_OK || bit > 1) return Error(stream);
		value = bit != 0;
		return S_OK;
	} else if constexpr (std::is_enum_v<T>) {
		int number = 0;
		if (stream->Read(&number, sizeof(number), nullptr) != S_OK) return Error(stream);
		value = static_cast<T>(number);
		return S_OK;
	} else if constexpr (std::is_arithmetic_v<T>) {
		return stream->Read(&value, sizeof(value), nullptr) == S_OK ? S_OK : Error(stream);
	} else if constexpr (std::is_array_v<T>) {
		for (auto &item : value) {
			HRESULT hr = Read(stream, item);
			if (FAILED(hr)) return hr;
		}
		return S_OK;
	} else {
		return TransferFields(stream, typeid(value), &value, true);
	}
}

template<typename T>
HRESULT WriteArray(IStream *stream, const T *data, int count)
{
	if (count < 0 || count > MaxEntries || (count && !data)) return Error(stream, E_INVALIDARG);
	for (int i = 0; i < count; ++i) {
		HRESULT hr = Write(stream, data[i]);
		if (FAILED(hr)) return hr;
	}
	return S_OK;
}

template<typename T>
HRESULT ReadArray(IStream *stream, T *data, int count)
{
	if (count < 0 || count > MaxEntries || (count && !data)) return Error(stream);
	for (int i = 0; i < count; ++i) {
		HRESULT hr = Read(stream, data[i]);
		if (FAILED(hr)) return hr;
	}
	return S_OK;
}
}
