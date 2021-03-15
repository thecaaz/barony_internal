// dllmain.cpp : Defines the entry point for the DLL application.
#include "main.h"
#include "sdk.h"
#include "hooks.h"

extern hkSetHealth oSetHealth;
extern  hkResolvesEntityPointer oResolveEntityPointer;
extern  hkSwapBuffers oSwapBuffers;
Entity* localPlayer = NULL;
EntityPosition* localPlayerPosition = NULL;
float viewMatrix[16] = { 0.0 };

std::map<uintptr_t, Entity*> entityMap;
std::map<uintptr_t, EntityPosition*> entityPositionMap;

DWORD WINAPI HackThread(HMODULE hModule) {
	//Create Console
	AllocConsole();
	FILE* f;
	freopen_s(&f, "CONOUT$", "w", stdout);

	std::cout << "test\n";

	auto test = findPattern(NULL, "\xD9?\x04\xD9?\x04\xD9?\x08\xD9?\x08\xD9?\x0C\xD9?\x0C\xD9?\x10\xD9?\x10\xD9?\x14\xD9?\x14\xD9?\x18\xD9?\x18\xD9?\x1C\xD9?\x1C\xD9?\x20\xD9?\x20\xD9?\x24\xD9?\x24\xD9?\x28\xD9?\x28\xD9?\x2C\xD9?\x2C\xD9?\x30\xD9?\x30\xD9?\x34\xD9?\x34\xD9?\x38\xD9?\x38\xD9?\x3C\xD9?\x3C");

	auto moduleBase = (uintptr_t)GetModuleHandle(NULL);

	auto localPlayerAddy = *(uintptr_t*)(findPattern(NULL, "\x0F\x84????\x8B\x80????\x8B\xB6????\x8B\x00\x8B\x56\x08\x83\xF8\x25\x7E\x03\x8D\x50\x9C") + 14);

	auto oSetHealthAddy = findPattern(NULL, "\x55\x8B\xEC\x51\x53\x56\x57\x8B\xF9\xE8????\x8B\xD8\x85\xDB");
	oSetHealth = (hkSetHealth)DetourFunction((PBYTE)oSetHealthAddy, (PBYTE)mySetHealth);

	oResolveEntityPointer = (hkResolvesEntityPointer)findPattern(NULL, "\x8B\x81????\x3D????\x75?\x83\x3D?????\x75?\x8B\x81");
	oResolveEntityPointer = (hkResolvesEntityPointer)DetourFunction((PBYTE)oResolveEntityPointer, (PBYTE)myResolvesEntityPointer);

	//auto wglSwapBuffersAddy = (uintptr_t)GetProcAddress(GetModuleHandle(L"opengl32.dll"), "wglSwapBuffers");
	//oSwapBuffers = (hkSwapBuffers)DetourFunction((PBYTE)wglSwapBuffersAddy, (PBYTE)mySwapBuffers);

	while (!GetAsyncKeyState(VK_END) & 1) {

		localPlayer = *(Entity**)(localPlayerAddy);

		uintptr_t xxx = *(uintptr_t*)(moduleBase + 0x326678);
		xxx = *(uintptr_t*)(xxx);
		localPlayerPosition = *(EntityPosition**)(xxx + 0xC);

		localPlayer->Mana = localPlayer->MaxMana;
		localPlayer->Hunger = 999;

		if (GetAsyncKeyState(VK_F1) & 1) {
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

		if (GetAsyncKeyState(VK_F2) & 1) {
			localPlayer->Experience = 100;
		}

		std::vector<uintptr_t> keysToRemove;
		auto count = 0;
		for (auto const& [key, val] : entityMap)
		{
			if (val->Health < 1) {
				keysToRemove.push_back(key);
			}
			else {
				count++;
			}
		}
		std::cout << "EntityMap Count: " << count << "\n";

		for (auto const& keyToRemove : keysToRemove) {
			entityMap.erase(keyToRemove);
			entityPositionMap.erase(keyToRemove);
		}

		if (GetAsyncKeyState(VK_F3) & 1) {
			auto count = 0;
			for (auto const& [key, val] : entityMap)
			{
				auto test = entityPositionMap[key];
				test->PositionX = localPlayerPosition->PositionX;
				test->PositionY = localPlayerPosition->PositionY;
				count++;
			}

		}

		Sleep(10);
	}

	DetourRemove((PBYTE)oSetHealth, (PBYTE)mySetHealth);
	DetourRemove((PBYTE)oResolveEntityPointer, (PBYTE)myResolvesEntityPointer);
	//DetourRemove((PBYTE)oSwapBuffers, (PBYTE)mySwapBuffers);

	Sleep(10);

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
