// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "savearchive.h"
#include "swizzle.h"

#include <cstring>
#include <typeinfo>

SwizzleManagerClass Swizzler;

SwizzleManagerClass::SwizzleManagerClass() = default;
SwizzleManagerClass::~SwizzleManagerClass() = default;

void SwizzleManagerClass::Discard()
{
	requests.clear();
	objects.clear();
	status = S_OK;
}

HRESULT STDMETHODCALLTYPE SwizzleManagerClass::Reset()
{
	// Check the complete graph before updating any destination.
	if (SUCCEEDED(status)) {
		for (const auto &request : requests) {
			if (request.id >= objects.size() || !objects[request.id].address) {
#ifdef RA2_GAME_TESTS
				save::Trace("SAVE unresolved id=%u slot=%p\n", request.id, request.slot);
#endif
				status = STG_E_READFAULT;
				break;
			}
			// A valid numeric ID can still identify an object of the wrong
			// class. Reject incompatible targets before committing *any* slot.
			const auto &binding = objects[request.id];
			if (request.resolve && request.resolve(binding.object) != binding.address) {
#ifdef RA2_GAME_TESTS
				save::Trace("SAVE incompatible id=%u slot=%p target=%p type=%s\n", request.id, request.slot,
					binding.address, binding.object ? typeid(*binding.object).name() : "unregistered");
#endif
				status = STG_E_READFAULT;
				break;
			}
		}
	}
	if (SUCCEEDED(status)) {
		for (const auto &request : requests) {
			void *target = objects[request.id].address;
			memcpy(request.slot, &target, sizeof(target));
		}
	}
	HRESULT result = status;
	Discard();
	return result;
}

HRESULT SwizzleManagerClass::Request(unsigned id, void *slot)
{
	return RequestValidated(id, slot, nullptr);
}

HRESULT SwizzleManagerClass::RequestValidated(unsigned id, void *slot, Resolve resolve)
{
	if (FAILED(status)) return status;
	if (!slot || id > save::MaxEntries) return status = STG_E_READFAULT;
	if (id) requests.push_back({id, slot, resolve});
	return S_OK;
}

HRESULT STDMETHODCALLTYPE SwizzleManagerClass::Swizzle(void **pointer)
{
	if (!pointer) return status = E_POINTER;
	uintptr_t id = reinterpret_cast<uintptr_t>(*pointer);
	*pointer = nullptr;
	return Request(static_cast<unsigned>(id), pointer);
}

HRESULT STDMETHODCALLTYPE SwizzleManagerClass::Here_I_Am(LONG id, void *pointer)
{
	if (FAILED(status)) return status;
	if (!pointer || id <= 0 || id > save::MaxEntries) return status = STG_E_READFAULT;
	if (objects.size() <= unsigned(id)) objects.resize(unsigned(id) + 1);
	if (objects[id].address) return status = STG_E_READFAULT;
	objects[id].address = pointer;
	return S_OK;
}

HRESULT SwizzleManagerClass::RegisterObject(unsigned id, IPersistStream *object)
{
	HRESULT result = Here_I_Am(id, object);
	if (SUCCEEDED(result)) objects[id].object = object;
	return result;
}

// FUNCTION: GAMEMD 0x006CF410
HRESULT STDMETHODCALLTYPE SwizzleManagerClass::Get_Save_Size(int *size)
{
	if (size == NULL) {
		return(E_POINTER);
	}

	*size = sizeof(int);
	return(S_OK);
}

// FUNCTION: GAMEMD 0x006CF430
LONG STDMETHODCALLTYPE SwizzleManagerClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	if (ppvObject == NULL) {
		return(E_POINTER);
	}

	if ( riid != IID_ISwizzle && riid != IID_IUnknown) {
		return(E_NOINTERFACE);
	}

	*ppvObject = reinterpret_cast<ISwizzle *>(this);

	reinterpret_cast<IUnknown *>(*ppvObject)->AddRef();
	return(S_OK);
}

HRESULT STDMETHODCALLTYPE SwizzleManagerClass::Fetch_Swizzle_ID(void *pointer, LONG *id)
{
	if (!pointer || !id) return E_POINTER;
	for (unsigned i = 1; i < objects.size(); ++i) {
		if (objects[i].address == pointer) {
			*id = static_cast<LONG>(i);
			return S_OK;
		}
	}
	return E_INVALIDARG;
}
