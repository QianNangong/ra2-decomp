// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once
#include "runtime_options.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstddef>
#include <algorithm>
#include "visualc.h"

#define WWINLINE __forceinline
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define ARRAY_SIZE(a) int(sizeof(a) / sizeof((a)[0]))
#define size_of(type, member) sizeof(((type *)0)->member)
#define OFFSET_OF(type, member) offsetof(type, member)
using std::min;
using std::max;
