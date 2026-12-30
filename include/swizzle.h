/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "iswizzle.h"
#include <type_traits>
#include <vector>
#include "win.h"

class SwizzleManagerClass : public ISwizzle
{
	public:
		SwizzleManagerClass(void);
		~SwizzleManagerClass(void);

		virtual LONG STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID * ppvObject) override;
		virtual ULONG STDMETHODCALLTYPE AddRef(void) override { return(1); }
		virtual ULONG STDMETHODCALLTYPE Release(void) override { return(1); }

		virtual HRESULT STDMETHODCALLTYPE Reset(void) override;

		virtual HRESULT STDMETHODCALLTYPE Swizzle(void **pointer);
		virtual HRESULT STDMETHODCALLTYPE Fetch_Swizzle_ID(void *pointer, LONG *id) override;
		virtual HRESULT STDMETHODCALLTYPE Here_I_Am(LONG id, void *pointer) override;
		virtual HRESULT STDMETHODCALLTYPE Save_Interface(IStream *stream, IUnknown *pointer) override { return(E_NOTIMPL); }
		virtual HRESULT STDMETHODCALLTYPE Load_Interface(IStream *stream, CLSID *riid, void **pointer) { return(E_NOTIMPL); }
		virtual HRESULT STDMETHODCALLTYPE Get_Save_Size(int *size) override;

		void Discard(void);
		HRESULT Request(unsigned id, void *slot);
		HRESULT RegisterObject(unsigned id, IPersistStream *object);

		template<class T>
		HRESULT RequestObject(unsigned id, T **slot)
		{
			if constexpr (std::is_convertible_v<T *, const IPersistStream *>) {
				return RequestValidated(id, slot, [](IPersistStream *source) -> const void * {
					return dynamic_cast<const T *>(source);
				});
			} else {
				return Request(id, slot);
			}
		}

	private:
		using Resolve = const void *(*)(IPersistStream *);
		HRESULT RequestValidated(unsigned id, void *slot, Resolve resolve);
		struct Fixup {
			unsigned id;
			void *slot;
			Resolve resolve;
		};
		struct Binding {
			void *address = nullptr;
			IPersistStream *object = nullptr;
		};
		std::vector<Fixup> requests;
		std::vector<Binding> objects;
		HRESULT status = S_OK;
};

extern SwizzleManagerClass Swizzler;

template<class T>
inline void Swizzle_Pointer(T **ptr)
{
	Swizzler.Swizzle((void**)ptr);
}

template<class T>
inline void Swizzle_Here_I_Am(LONG id, T *ptr)
{
	Swizzler.Here_I_Am(id, (void*)ptr);
}
