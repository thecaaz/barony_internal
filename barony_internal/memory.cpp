#include "memory.h"
#include <psapi.h>
#include <vector>

namespace mem {

Module getModule(const wchar_t* name) {
    HMODULE handle = GetModuleHandleW(name);
    MODULEINFO info{};
    if (!handle || !GetModuleInformation(GetCurrentProcess(), handle, &info, sizeof(info)))
        return {};
    return { reinterpret_cast<uintptr_t>(info.lpBaseOfDll), info.SizeOfImage };
}

namespace {
// -1 marks a wildcard byte.
std::vector<int> parsePattern(const char* pattern) {
    std::vector<int> bytes;
    for (const char* p = pattern; *p;) {
        if (*p == ' ') { ++p; continue; }
        if (*p == '?') {
            bytes.push_back(-1);
            while (*p == '?') ++p;
            continue;
        }
        bytes.push_back(static_cast<int>(strtoul(p, const_cast<char**>(&p), 16)));
    }
    return bytes;
}
} // namespace

uintptr_t findPattern(const Module& mod, const char* pattern) {
    if (!mod) return 0;
    const std::vector<int> bytes = parsePattern(pattern);
    if (bytes.empty() || bytes.size() > mod.size) return 0;

    const auto* data = reinterpret_cast<const uint8_t*>(mod.base);
    const size_t last = mod.size - bytes.size();
    for (size_t i = 0; i <= last; ++i) {
        size_t j = 0;
        while (j < bytes.size() && (bytes[j] == -1 || data[i + j] == bytes[j])) ++j;
        if (j == bytes.size()) return mod.base + i;
    }
    return 0;
}

uintptr_t resolveRip(uintptr_t instr, int dispOffset, int instrLen) {
    if (!instr) return 0;
    const int32_t disp = *reinterpret_cast<const int32_t*>(instr + dispOffset);
    return instr + instrLen + disp;
}

} // namespace mem
