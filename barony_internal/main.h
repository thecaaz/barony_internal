#pragma once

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
#include "sdk.h"
#pragma comment (lib,"detours.lib")

hkSetHealth oSetHealth = nullptr;
hkResolvesEntityPointer oResolveEntityPointer = nullptr;
hkSwapBuffers oSwapBuffers = nullptr;

Entity* localPlayer = NULL;
EntityPosition* localPlayerPosition = NULL;
float viewMatrix[16] = { 0.0 };

std::map<uintptr_t, Entity*> entityMap;
std::map<uintptr_t, EntityPosition*> entityPositionMap;
