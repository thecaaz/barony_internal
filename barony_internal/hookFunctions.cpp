#include "hookFunctions.h"

bool HookAsm(void* toHook, void* ourFunct, int len) {
	if (len < 5)
		return false;

	DWORD curProtection;
	VirtualProtect(toHook, len, PAGE_EXECUTE_READWRITE, &curProtection);

	memset(toHook, 0x90, len);

	uintptr_t relativeAddress = ((uintptr_t)ourFunct - (uintptr_t)toHook) - 5;

	*(BYTE*)toHook = 0xE9;
	*(DWORD*)((DWORD)toHook + 1) = relativeAddress;

	DWORD temp;
	VirtualProtect(toHook, len, curProtection, &temp);
}

void PatchAsmMem(void* toHook, BYTE* bytes, int len) {
	DWORD curProtection;
	VirtualProtect(toHook, len, PAGE_EXECUTE_READWRITE, &curProtection);
	memcpy(toHook, bytes, len);
	VirtualProtect(toHook, len, curProtection, &curProtection);
}