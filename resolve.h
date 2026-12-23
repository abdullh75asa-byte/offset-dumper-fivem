#pragma once
#include <cstdint>
#include <vector>

struct PedList
{
    uint64_t ifc = 0, arr = 0;
    int cnt = 0;
    uint32_t childOff = 0, listOff = 0, cntOff = 0;
    bool weak = false;
};

struct Cand
{
    uint32_t off = 0, cntOff = 0;
    uint64_t arr = 0;
    int cnt = 0, valid = 0;
    bool hasPed = false;
};

enum KeyId
{
    K_World, K_ReplayInterface, K_ViewPort, K_Camera, K_BlipList,
    K_PlayerAimingAt, K_bIsPlayerAiming, K_HandleBullet, K_ViewMatrix,
    K_PedInterfaceVt, K_PedInterfaceChild, K_PedList, K_PedListMax, K_ActiveCam,
    K_Position, K_Navigation, K_Health, K_MaxHealth, K_Armor, K_PlayerInfo,
    K_NetId, K_Name, K_FragInsNmGTA, K_WeaponManager, K_Vehicle, K_VehicleIface,
    K_Count
};

struct Dump
{
    uint64_t rva[K_Count] = {};
    bool     ok[K_Count] = {};
    float    pedPos[3] = {};
    int      verified = 0;
};

extern Dump g_dump;
extern const char* const kKeyName[K_Count];
extern const char* const kKeyNs[K_Count];
extern const bool kKeyIsFn[K_Count];

int  Density(uint64_t arr, int cnt);
bool ValidList(uint64_t arr, int cnt);
bool PedInList(uint64_t ped, uint64_t arr, int cnt);
void CollectCands(uint64_t ifc, std::vector<Cand>& out);
bool PickListForPed(uint64_t ifc, uint64_t ped, PedList& out, uint32_t childOff);
bool PredReplay(uint64_t g);
bool PredWorld(uint64_t g);
bool ValidPlayerInfo(uint64_t pi, uint32_t nameOff, uint32_t idOff, int* idOut);
bool VmOk(uint64_t vp, uint64_t mOff, const float* pedPos, bool soft);
bool FindVmOff(uint64_t vp, const float* pedPos, uint64_t& out);
bool CameraOk(uint64_t g, const float pedPos[3], uint32_t* camOff);
bool ValidBlipList(uint64_t g);

int RunDump(bool strict, int minVerified);
int RunVerify(const char* jsonPath);
int RunHeader(const char* jsonPath);
int RunProbe(uint64_t replayRva);