#include "main.h"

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

struct vec3d {
	double x, y, z;
};

struct vec3 {
	float x, y, z;
};

struct vec4 {
	float x, y, z, w;
};

typedef void(__thiscall* hkSetHealth)(void* _this, int param1);
typedef int(__fastcall* hkResolvesEntityPointer)(void* param_1);
typedef BOOL(__stdcall* hkSwapBuffers)(HDC hDc);