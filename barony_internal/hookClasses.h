#pragma once
#include "hookFunctions.h"

class BaseHook {
public:
	virtual void Disable() = 0;
};

class DetourHook : public BaseHook {
public:
	DetourHook(void* functionAddress, void* hookFunctionAddress, uintptr_t* originalFunctionCallback) {
		this->functionAddress = functionAddress;
		this->hookFunctionAddress = hookFunctionAddress;
		*originalFunctionCallback = (uintptr_t)DetourFunction((PBYTE)functionAddress, (PBYTE)hookFunctionAddress);
	}

	void Disable() {
		DetourRemove((PBYTE)functionAddress, (PBYTE)hookFunctionAddress);
	}
private:
	void* functionAddress = nullptr;
	void* hookFunctionAddress = nullptr;
};

class AsmHook : public BaseHook {
public:
	AsmHook(void* functionAddress, void* hookFunctionAddress, BYTE* originalBytes, int len) {
		this->functionAddress = functionAddress;
		this->hookFunctionAddress = hookFunctionAddress;
		this->originalBytes = originalBytes;
		this->len = len;
		HookAsm(functionAddress, hookFunctionAddress, len);
	}

	void Disable() {
		PatchAsmMem(functionAddress, this->originalBytes, this->len);
	}
private:
	void* functionAddress = nullptr;
	void* hookFunctionAddress = nullptr;
	BYTE* originalBytes;
	int len = 0;
};