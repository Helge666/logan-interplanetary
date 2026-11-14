// SPDX-License-Identifier: BSD-3-Clause
// Minimal stand-in for MAME emu.h: only what the disassembler needs.
#pragma once
#include <cstdint>
#include <string>
#include <ostream>
#include "osdcomm.h"
#include "disasmintf.h"
#include "strformat.h"
using u8=osd::u8; using u16=osd::u16; using u32=osd::u32; using u64=osd::u64;
using s8=osd::s8; using s16=osd::s16; using s32=osd::s32; using s64=osd::s64;
using offs_t=u32;
using util::string_format;
