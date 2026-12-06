#pragma once
#define HL2VRU_ADDON_VERSION "0.0.9"

#include "tier1/convar.h"
#include "tier1/tier1.h"
#include "icvar.h"
#include "tier0/dbg.h"
#include "interface.h"
#include "scan.h"
#include "vmath.h"
#include "aim.h"
#include "menu.h"
#include "recoil.h"

// add-on lifecycle (addon.cpp)
bool Addon_Init(CreateInterfaceFn engineFactory, CreateInterfaceFn serverFactory);
bool Addon_Shutdown();
void Addon_Pause();
void Addon_UnPause();
bool Addon_IsPaused();
void Addon_LevelInit(const char *map);
void Addon_GameFrame(bool simulating);

// logging helpers
#define LOG(...) Msg("[HL2VRU] " __VA_ARGS__)
#define LOGW(...) Warning("[HL2VRU] " __VA_ARGS__)

// shared game access (addon.cpp)
struct GameAccess
{
    CreateInterfaceFn engineFactory = nullptr;
    // client
    void *clientEntityList = nullptr;          // IClientEntityList*
    // server
    void *engineServer = nullptr;              // IVEngineServer*
    void *playerInfoManager = nullptr;         // IPlayerInfoManager*
    void *serverGlobals = nullptr;             // CGlobalVars*
};
extern GameAccess g_Game;

void *GetClientLocalPlayer();                  // C_BaseVRPlayer* (entity index 1) or null
void *GetServerPlayer();                       // CBaseVRPlayer* (entity index 1) or null
bool GetServerPlayerOrigin(float *out);
float GetServerFrameTime();

// weapon pose features (pose.cpp)
bool Pose_Install(const ModuleInfo &client, const ModuleInfo &server);
void Pose_Reset();
void Pose_BeginFrame();

// grip-holster + universal melee (svfeat.cpp)
bool SvFeat_Install(const ModuleInfo &server, CreateInterfaceFn engineFactory);
void SvFeat_Reset();

// revolver recoil + tracer fixes (fixes.cpp)
bool Fixes_Install(const ModuleInfo &client, const ModuleInfo &server);
void Fixes_Shutdown();
void Fixes_Reset();

// weapon-offset table (wofs.cpp)
void Wofs_Register();
int Wofs_IdFromClassname(const char *cls);
struct WofsEntry { float f, r, u, wm, wm2h, wmts; };
WofsEntry Wofs_Get(int id);
const char *Wofs_ClassName(int id);
ConVar *Wofs_Var(int field, int id);

// hooking (hooks.cpp)
bool Hook_Create(void *target, void *detour, void **original, const char *name);
bool Hook_EnableAll();
bool Hook_RemoveAll();
bool Hook_Remove(void *target); // remove a created hook when rolling back a failed install

class HookActivity
{
public:
    static void Enter();
    static void Leave();
};
