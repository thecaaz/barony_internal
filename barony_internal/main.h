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
#pragma comment (lib,"detours.lib")

struct vec3d {
	double x, y, z;
};

struct vec3 {
	float x, y, z;
};

struct vec4 {
	float x, y, z, w;
};