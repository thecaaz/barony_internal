#pragma once
#include "pch.h"

namespace mem {

struct Module {
    uintptr_t base = 0;
    size_t size = 0;
    explicit operator bool() const { return base != 0; }
};

// Module loaded in this process (nullptr = the game executable).
Module getModule(const wchar_t* name = nullptr);

// IDA-style pattern, e.g. "48 8B 05 ?? ?? ?? ?? 48 85 C0". Returns 0 if not found.
uintptr_t findPattern(const Module& mod, const char* pattern);

// Target of a RIP-relative operand: the disp32 sits at instr + dispOffset,
// and the instruction is instrLen bytes long.
uintptr_t resolveRip(uintptr_t instr, int dispOffset, int instrLen);

} // namespace mem
