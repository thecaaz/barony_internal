#pragma once
#include "main.h"

typedef void(__thiscall* hkSetHealth)(void* _this, int param1);
typedef int(__fastcall* hkResolvesEntityPointer)(void* param_1);
typedef BOOL(__stdcall* hkSwapBuffers)(HDC hDc);
extern Entity* localPlayer;
extern EntityPosition* localPlayerPosition;

extern std::map<uintptr_t, Entity*> entityMap;
extern std::map<uintptr_t, EntityPosition*> entityPositionMap;
extern float viewMatrix[16];

hkSetHealth oSetHealth = nullptr;
hkResolvesEntityPointer oResolveEntityPointer = nullptr;
hkSwapBuffers oSwapBuffers = nullptr;

bool contextCreated = false;
HGLRC myContext;
HGLRC gameContext;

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
	glm::mat4 projection = glm::perspective(glm::radians(45.0f), faspect, fnear, fffar);

	//you can also use this one with infinite eye see distance but i dont like it
	//glm::mat4 projection = glm::infinitePerspective(45.f, faspect, fnear);

	glm::vec3 cameraAngle = { 0,0,0 };
	glm::vec3 cameraPosition = { 0,0,0 };

	cameraPosition.x = (float)(localPlayerPosition->PositionX);
	cameraPosition.y = (float)(localPlayerPosition->PositionY);
	cameraPosition.z = (float)(localPlayerPosition->PositionZ);

	cameraAngle.x = (float)localPlayerPosition->RotationY;
	cameraAngle.y = (float)localPlayerPosition->RotationX;
	cameraAngle.z = 0;

	glm::mat4 translate = glm::translate(glm::mat4(), cameraPosition); //make translation matrix

	glm::mat4 rotate_x = glm::rotate(glm::mat4(), cameraAngle.x, glm::vec3(1.0f, 0.0f, 0.0f)); //rotate around x
	glm::mat4 rotate_y = glm::rotate(glm::mat4(), cameraAngle.y, glm::vec3(0.0f, 1.0f, 0.0f)); //rotate around y
	glm::mat4 rotate_z = glm::rotate(glm::mat4(), cameraAngle.z, glm::vec3(0.0f, 0.0f, 1.0f)); //rotate around z

	glm::mat4 model = translate * rotate_z * rotate_y * rotate_x; //here will be stored the model matrix for camera, mult in this order!

	glm::mat4 view = glm::inverse(model); //unoptimalized for cpu but ez to implement in your hack

	glm::mat4 viewprojection = projection * view;

	const float* pSource = (const float*)glm::value_ptr(viewprojection);
	for (int i = 0; i < 16; ++i)
		viewMatrix[i] = pSource[i];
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