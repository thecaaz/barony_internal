#pragma once
#include "pch.h"
#include <string>
#include <vector>

// In-memory log, shown in the menu's Info tab. Thread safe.
namespace console {

void print(const char* fmt, ...);

// Copy of the current lines (oldest first).
std::vector<std::string> lines();

} // namespace console
