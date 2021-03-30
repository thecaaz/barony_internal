#pragma once
#include "main.h"

bool contextCreated = false;
HGLRC myContext;
HGLRC gameContext;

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

void __fastcall mySetHealth(void* _this, void* edx, int newHealth) {
	auto entityData = (Entity*)oResolveEntityPointer(_this);
	if ((uintptr_t)entityData == NULL)
	{
		oSetHealth(_this, newHealth);
		return;
	}
	if ((uintptr_t)localPlayer == (uintptr_t)entityData)
		newHealth = localPlayer->MaxHealth;
	else
		newHealth = 0;
	oSetHealth(_this, newHealth);
}

int __fastcall myResolvesEntityPointer(void* param_1) {
	auto ent = (Entity*)oResolveEntityPointer(param_1);
	if ((uintptr_t)localPlayer != (uintptr_t)ent && (uintptr_t)ent != NULL) {
		entityMap[(uintptr_t)param_1] = ent;
		entityPositionMap[(uintptr_t)param_1] = (EntityPosition*)param_1;
	}
	return (int)ent;
}

BOOL __stdcall mySwapBuffers(HDC hDc) {

	if ((uintptr_t)localPlayer == NULL)
		return oSwapBuffers(hDc);

	//Save the games context
	gameContext = wglGetCurrentContext();

	//Create our own context if it hasn't been created yet
	if (contextCreated == false)
	{
		contextCreated = true;
		//Create new context
		myContext = wglCreateContext(hDc);

		//Make thread use our context
		wglMakeCurrent(hDc, myContext);

		//Setup our context
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		glOrtho(0.000000, 1152.000000, 0.000000, 864.000000, -1, 1);
		glMatrixMode(GL_MODELVIEW);
		glLoadIdentity();
		glClearColor(0, 0, 0, 1.0);
	}

	//Make thread use our context
	wglMakeCurrent(hDc, myContext);

	//Draw something
	GL::DrawOutline(300, 300, 200, 200, 2.0f, rgb::red);

	getViewMatrix();
	vec3 screen = { 0,0,0 };
	for (auto const& [key, val] : entityMap)
	{
		auto position = entityPositionMap[key];

		if (WorldToScreen({ (float)position->PositionX,(float)position->PositionY,(float)position->PositionZ }, screen, viewMatrix, 1152, 864)) {
			GL::DrawOutline(screen.x, screen.y, 200, 200, 2.0f, rgb::red);
		}
	}

	//Make thread to use games context again
	wglMakeCurrent(hDc, gameContext);

	return oSwapBuffers(hDc);
}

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

void PatchMem(void* toHook, BYTE* bytes, int len) {
	DWORD curProtection;
	VirtualProtect(toHook, len, PAGE_EXECUTE_READWRITE, &curProtection);
	memcpy(toHook, bytes, len);
	VirtualProtect(toHook, len, curProtection, &curProtection);
}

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
		PatchMem(functionAddress, this->originalBytes, this->len);
	}
private:
	void* functionAddress = nullptr;
	void* hookFunctionAddress = nullptr;
	BYTE* originalBytes;
	int len = 0;
};