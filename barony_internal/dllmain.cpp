// dllmain.cpp : Defines the entry point for the DLL application.
#include "pch.h"
#include "detours.h"
#include <iostream>
#pragma comment (lib,"detours.lib")

typedef void(__thiscall* hkSetHealth)(void* _this, int param1);
typedef int(__fastcall* hkResolvesEntityPointer)(void* param_1);

hkSetHealth oSetHealth = nullptr;
hkResolvesEntityPointer resolveEntityPointer = nullptr;

class Entity
{
public:
	char pad_0000[12]; //0x0000
	char Name[32]; //0x000C
	char pad_002C[96]; //0x002C
	char DeathNote[32]; //0x008C
	char pad_00AC[100]; //0x00AC
	int32_t Health; //0x0110
	int32_t MaxHealth; //0x0114
	char pad_0118[4]; //0x0118
	int32_t Mana; //0x011C
	int32_t MaxMana; //0x0120
	int32_t PotentialTeam; //0x0124
	char pad_0128[4]; //0x0128
	int32_t PotentialTeam2; //0x012C
	char pad_0130[12]; //0x0130
	int32_t Experience; //0x013C
	int32_t Level; //0x0140
	char pad_0144[4]; //0x0144
	int32_t Hunger; //0x0148
	char pad_014C[248]; //0x014C
	int32_t Tinkering; //0x0244
	int32_t Stealth; //0x0248
	int32_t Trading; //0x024C
	int32_t Appraise; //0x0250
	int32_t Swimming; //0x0254
	int32_t Leader; //0x0258
	int32_t Casting; //0x025C
	int32_t Magic; //0x0260
	int32_t Ranged; //0x0264
	int32_t Sword; //0x0268
	int32_t Mace; //0x026C
	int32_t Axe; //0x0270
	int32_t Polearm; //0x0274
	int32_t Shield; //0x0278
	int32_t Unarmed; //0x027C
	int32_t Alchemy; //0x0280
	char pad_0284[836]; //0x0284
};
Entity* localPlayer = NULL;

bool Hook(void* toHook, void* ourFunct, int len) {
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

DWORD jmpBackAddy;
void __declspec(naked) ourFunct() {
	__asm {
	code:
		cmp[ebx + 0x124], 0x2
			jne instakill
			jmp[jmpBackAddy]

			instakill :
			mov[ebx + 0x110], 0x0
			jmp[jmpBackAddy]
	}
}

void __fastcall setHealth(void* _this, void* edx, int newHealth) {
	auto entityTest = (Entity*)resolveEntityPointer(_this);
	if ((uintptr_t)localPlayer == (uintptr_t)entityTest)
		newHealth = localPlayer->MaxHealth;
	oSetHealth(_this, newHealth);
}

DWORD WINAPI HackThread(HMODULE hModule) {
	//Create Console
	AllocConsole();
	FILE* f;
	freopen_s(&f, "CONOUT$", "w", stdout);

	std::cout << "test\n";

	auto moduleBase = (uintptr_t)GetModuleHandle(NULL);

	auto hookLen = 6;
	auto hookAddress = moduleBase + 0x111F02;
	jmpBackAddy = hookAddress + hookLen;

	auto calcHealthAddy = moduleBase + 0x111e90;

	oSetHealth = (hkSetHealth)DetourFunction((PBYTE)calcHealthAddy, (PBYTE)setHealth);
	resolveEntityPointer = (hkResolvesEntityPointer)(moduleBase + 0x111DF0);

	bool godmode = false;

	while (!GetAsyncKeyState(VK_END) & 1) {
		localPlayer = *(Entity**)(moduleBase + 0x326994);

		if (GetAsyncKeyState(VK_F1) & 1) {
			std::cout << "YOU PRESSED F1 OMG\n";
		}

		if (GetAsyncKeyState(VK_F4) & 1) {
			godmode = !godmode;
			if (godmode) {

			}
			else {
				Hook((void*)hookAddress, ourFunct, hookLen);
			}
		}

		localPlayer->Health = localPlayer->MaxHealth;
		localPlayer->Mana = localPlayer->MaxMana;
		localPlayer->Hunger = 999;

		if (GetAsyncKeyState(VK_F2) & 1) {
			localPlayer->Alchemy = 100;
			localPlayer->Stealth = 100;
			localPlayer->Sword = 100;
			localPlayer->Appraise = 100;
			localPlayer->Axe = 100;
			localPlayer->Casting = 100;
			localPlayer->Leader = 100;
			localPlayer->Mace = 100;
			localPlayer->Magic = 100;
			localPlayer->Polearm = 100;
			localPlayer->Ranged = 100;
			localPlayer->Shield = 100;
			localPlayer->Swimming = 100;
			localPlayer->Tinkering = 100;
			localPlayer->Trading = 100;
			localPlayer->Unarmed = 100;
		}

		if (GetAsyncKeyState(VK_F3) & 1) {
			localPlayer->Experience = 100;
		}

		Sleep(10);
	}

	DetourRemove((PBYTE)oSetHealth, (PBYTE)setHealth);
	fclose(f);
	FreeConsole();
	FreeLibraryAndExitThread(hModule, 0);
	return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule,
	DWORD  ul_reason_for_call,
	LPVOID lpReserved
)
{
	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
		CloseHandle(CreateThread(nullptr, 0, (LPTHREAD_START_ROUTINE)HackThread, hModule, 0, nullptr));
	case DLL_THREAD_ATTACH:
	case DLL_THREAD_DETACH:
	case DLL_PROCESS_DETACH:
		break;
	}
	return TRUE;
}
