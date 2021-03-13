// dllmain.cpp : Defines the entry point for the DLL application.
#include "pch.h"
#include "detours.h"
#include <iostream>
#include <map>
#include <array>
#include <Psapi.h>
#include "patterns.h"
#include <vector>
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/detail/glm.cpp"
#include "glm/gtc/type_ptr.hpp"
#include "glDraw.h"
#pragma comment (lib,"detours.lib")

typedef void(__thiscall* hkSetHealth)(void* _this, int param1);
typedef int(__fastcall* hkResolvesEntityPointer)(void* param_1);
typedef BOOL(__stdcall* hkSwapBuffers)(HDC hDc);

hkSetHealth oSetHealth = nullptr;
hkResolvesEntityPointer oResolveEntityPointer = nullptr;
hkSwapBuffers oSwapBuffers = nullptr;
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
}; //Size: 0x05C8

class EntityPosition
{
public:
	char pad_0000[112]; //0x0000
	double PositionX; //0x0070
	double PositionY; //0x0078
	double PositionZ; //0x0080
	double RotationX; //0x0088
	double RotationY; //0x0090
	double RotationZ; //0x0098
	char pad_00A0[72]; //0x00A0
	double VelX; //0x00E8
	double VelY; //0x00F0
	double VelZ; //0x00F8
}; //Size: 0x0100
Entity* localPlayer = NULL;
EntityPosition* localPlayerPosition = NULL;

std::map<uintptr_t, Entity*> entityMap;
std::map<uintptr_t, EntityPosition*> entityPositionMap;
float viewMatrix[16] = { 0.0 };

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

struct vec3d {
	double x, y, z;
};

struct vec3 {
	float x, y, z;
};

struct vec4 {
	float x, y, z, w;
};

bool WorldToScreen(vec3 pos, vec3& screen, float matrix[16], int windowWidth, int windowHeight)
{
	//Matrix-vector Product, multiplying world(eye) coordinates by projection matrix = clipCoords
	vec4 clipCoords;
	clipCoords.x = pos.x * matrix[0] + pos.y * matrix[4] + pos.z * matrix[8] + matrix[12];
	clipCoords.y = pos.x * matrix[1] + pos.y * matrix[5] + pos.z * matrix[9] + matrix[13];
	clipCoords.z = pos.x * matrix[2] + pos.y * matrix[6] + pos.z * matrix[10] + matrix[14];
	clipCoords.w = pos.x * matrix[3] + pos.y * matrix[7] + pos.z * matrix[11] + matrix[15];

	if (clipCoords.w < 0.1f)
		return false;

	//perspective division, dividing by clip.W = Normalized Device Coordinates
	vec3 NDC;
	NDC.x = clipCoords.x / clipCoords.w;
	NDC.y = clipCoords.y / clipCoords.w;
	NDC.z = clipCoords.z / clipCoords.w;

	//Transform to window coordinates
	screen.x = (windowWidth / 2 * NDC.x) + (NDC.x + windowWidth / 2);
	screen.y = -(windowHeight / 2 * NDC.y) + (NDC.y + windowHeight / 2);
	return true;
}

void getViewMatrix() {
	if ((uintptr_t)localPlayerPosition == NULL) return;

	auto moduleBase = (uintptr_t)GetModuleHandle(NULL);

	float fnear = 0.1f; //nearest distance from which you can see
	float fffar = 100.f; //you cant see more
	float faspect = 1152.f / 864.f;
	float fov = 90.f;

	//the perspective matrix
	glm::mat4 projection = glm::perspective(fov, faspect, fnear, fffar);

	//you can also use this one with infinite eye see distance but i dont like it
	//glm::mat4 projection = glm::infinitePerspective(fov, faspect, fnear);

	glm::vec3 cameraAngle = { 0,0,0 };
	glm::vec3 cameraPosition = { 0,0,0 };

	cameraPosition.x = (float)*(double*)(moduleBase + 0x2E4FD8);
	cameraPosition.y = (float)*(double*)(moduleBase + 0x2E4FE0);
	cameraPosition.z = (float)*(double*)(moduleBase + 0x2E4FE8);

	auto anglex = (float)localPlayerPosition->RotationX;

	anglex = anglex / 3 - 1;

	cameraAngle.x = (float)localPlayerPosition->RotationX;
	cameraAngle.y = (float)localPlayerPosition->RotationY;
	cameraAngle.z = 0;

	glm::mat4 rotate_x = glm::rotate(glm::mat4(), cameraAngle.x, glm::vec3(1.0f, 0.0f, 0.0f)); //rotate around x
	glm::mat4 rotate_y = glm::rotate(glm::mat4(), cameraAngle.y, glm::vec3(0.0f, 1.0f, 0.0f)); //rotate around y
	glm::mat4 rotate_z = glm::rotate(glm::mat4(), cameraAngle.z, glm::vec3(0.0f, 0.0f, 1.0f)); //rotate around z

	glm::mat4 translate = glm::translate(glm::mat4(), cameraPosition); //make translation matrix

	glm::mat4 model = translate * rotate_z * rotate_y * rotate_x; //here will be stored the model matrix for camera, mult in this order!

	glm::mat4 view = glm::inverse(model); //unoptimalized for cpu but ez to implement in your hack

	glm::mat4 viewprojection = projection * view;

	const float* pSource = (const float*)glm::value_ptr(viewprojection);
	for (int i = 0; i < 16; ++i)
		viewMatrix[i] = pSource[i];
}

bool contextCreated = false;
HGLRC myContext;
HGLRC gameContext;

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

DWORD WINAPI HackThread(HMODULE hModule) {
	//Create Console
	AllocConsole();
	FILE* f;
	freopen_s(&f, "CONOUT$", "w", stdout);

	std::cout << "test\n";

	auto moduleBase = (uintptr_t)GetModuleHandle(NULL);

	auto localPlayerAddy = *(uintptr_t*)(findPattern(NULL, "\x0F\x84????\x8B\x80????\x8B\xB6????\x8B\x00\x8B\x56\x08\x83\xF8\x25\x7E\x03\x8D\x50\x9C") + 14);

	auto oSetHealthAddy = findPattern(NULL, "\x55\x8B\xEC\x51\x53\x56\x57\x8B\xF9\xE8????\x8B\xD8\x85\xDB");
	oSetHealth = (hkSetHealth)DetourFunction((PBYTE)oSetHealthAddy, (PBYTE)mySetHealth);

	oResolveEntityPointer = (hkResolvesEntityPointer)findPattern(NULL, "\x8B\x81????\x3D????\x75?\x83\x3D?????\x75?\x8B\x81");
	oResolveEntityPointer = (hkResolvesEntityPointer)DetourFunction((PBYTE)oResolveEntityPointer, (PBYTE)myResolvesEntityPointer);

	auto wglSwapBuffersAddy = (uintptr_t)GetProcAddress(GetModuleHandle(L"opengl32.dll"), "wglSwapBuffers");
	oSwapBuffers = (hkSwapBuffers)DetourFunction((PBYTE)wglSwapBuffersAddy, (PBYTE)mySwapBuffers);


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
	DetourRemove((PBYTE)oSwapBuffers, (PBYTE)mySwapBuffers);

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
