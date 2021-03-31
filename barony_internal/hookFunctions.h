#pragma once

#include "main.h"

bool HookAsm(void* toHook, void* ourFunct, int len);

void PatchAsmMem(void* toHook, BYTE* bytes, int len);