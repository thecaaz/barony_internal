#pragma once

#include "main.h"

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