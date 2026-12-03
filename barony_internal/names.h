#pragma once
#include "pch.h"

// Monster display names, read from the game's own language file (lang/en.txt
// next to barony.exe), so they match whatever the game shows.
namespace names {

// Loads the language file. Returns false if it could not be read.
bool load();

// "Skeleton", "Rat", ... or "Monster #N" for unknown types.
const char* monster(int type);

// Skill name for proficiency index 0..15 ("Tinkering" ... "Alchemy").
const char* skill(int index);

} // namespace names
