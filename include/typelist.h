// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "random.h"
#include "vector.h"
#include "win.h"

#include <comdef.h>
#include "savefields.h"

template<typename T>
class TypeList : public DynamicVectorClass<T>
{
		typedef DynamicVectorClass<T> BASECLASS;

		using BASECLASS::ActiveCount;

	public:
		using BASECLASS::Count;
		using BASECLASS::Add;

		TypeList(void) {}
		TypeList(const NoInitClass & x) : BASECLASS(x) {}
		TypeList(const TypeList & that) : BASECLASS(that) {}

		bool Is_In_List(T const & object) const;

		T const Pick(int index) const;
		T const & Random_Pick(Random2Class & rand) const;

		void Load(IStream *stream)
		{
			this->Clear();
			int count = 0;
			if (FAILED(save::ReadCount(stream, count))) return;
			if (count && !this->Resize(count)) {
				save::Error(stream, E_OUTOFMEMORY);
				return;
			}
			for (int i = 0; i < count; ++i) {
				T object{};
				if (FAILED(save::Read(stream, object))) return;
				if (!Add(object)) {
					save::Error(stream, E_OUTOFMEMORY);
					return;
				}
			}
		}

		void Save(IStream *stream) const
		{
			if (FAILED(save::WriteCount(stream, Count()))) return;
			for (int i = 0; i < Count(); ++i) {
				if (FAILED(save::Write(stream, (*this)[i]))) return;
			}
		}

	private:
		int Unused1;
};

template<typename T>
inline bool TypeList<T>::Is_In_List(T const & object) const
{
	for (int index = 0; index < ActiveCount; index++) {
		if ((*this)[index] == object) {
			return(true);
		}
	}
	return(false);
}


template<typename T>
inline T const TypeList<T>::Pick(int index) const
{
	return(*this)[(unsigned)index % (unsigned)Count()];
}


template<typename T>
inline T const & TypeList<T>::Random_Pick(Random2Class & rand) const
{
	return(*this)[rand((unsigned)0, (unsigned)Count()-1)];
}
