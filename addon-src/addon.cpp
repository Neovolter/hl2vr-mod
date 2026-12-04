#include "common.h"
#include "sight.h"
#include <windows.h>
#include "eiface.h"
#include "edict.h"
#include "game/server/iplayerinfo.h"
#include "icliententitylist.h"
#include "icliententity.h"
#include "cdll_int.h"

GameAccess g_Game;
static volatile LONG s_paused = 0;
static volatile LONG s_disabled = 0;
static ModuleInfo s_client, s_server;

static IVEngineServer *Eng() { return (IVEngineServer *)g_Game.engineServer; }

void *GetClientLocalPlayer()
{
    auto list = (IClientEntityList *)g_Game.clientEntityList;
    if (!list)
        return nullptr;
    IClientEntity *e = list->GetClientEntity(1);
    return e;
}

static edict_t *ServerPlayerEdict()
{
    if (!Eng())
        return nullptr;
    edict_t *ed = Eng()->PEntityOfEntIndex(1);
    if (!ed || ed->IsFree() || !ed->GetUnknown())
        return nullptr;
    return ed;
}

void *GetServerPlayer()
{
    edict_t *ed = ServerPlayerEdict();
    return ed ? (void *)ed->GetUnknown()->GetBaseEntity() : nullptr;
}

bool GetServerPlayerOrigin(float *out)
{
    edict_t *ed = ServerPlayerEdict();
    auto pim = (IPlayerInfoManager *)g_Game.playerInfoManager;
    if (!ed || !pim)
        return false;
    IPlayerInfo *pi = pim->GetPlayerInfo(ed);
    if (!pi)
        return false;
    Vector o = pi->GetAbsOrigin();
    out[0] = o.x; out[1] = o.y; out[2] = o.z;
    return true;
}

float GetServerFrameTime()
{
    auto g = (CGlobalVars *)g_Game.serverGlobals;
    return g ? g->frametime : 0.015f;
}

bool Addon_Init(CreateInterfaceFn engineFactory, CreateInterfaceFn serverFactory)
{
    InterlockedExchange(&s_disabled, 1);
    g_Game.engineFactory = engineFactory;
    g_Game.engineServer = engineFactory(INTERFACEVERSION_VENGINESERVER, nullptr);
    if (!g_Game.engineServer)
        g_Game.engineServer = engineFactory(INTERFACEVERSION_VENGINESERVER_VERSION_21, nullptr);
    g_Game.playerInfoManager = serverFactory(INTERFACEVERSION_PLAYERINFOMANAGER, nullptr);
    if (g_Game.playerInfoManager)
        g_Game.serverGlobals = ((IPlayerInfoManager *)g_Game.playerInfoManager)->GetGlobalVars();

    HMODULE hc = GetModuleHandleA("client.dll");
    if (hc)
    {
        auto ci = (CreateInterfaceFn)GetProcAddress(hc, "CreateInterface");
        if (ci)
            g_Game.clientEntityList = ci(VCLIENTENTITYLIST_INTERFACE_VERSION, nullptr);
    }
    LOG("interfaces: engine=%p playerinfo=%p globals=%p entlist=%p\n", g_Game.engineServer,
        g_Game.playerInfoManager, g_Game.serverGlobals, g_Game.clientEntityList);

    Wofs_Register();
    Sight_Register();

    if (!s_client.Load("client.dll") || !s_server.Load("server.dll"))
    {
        LOGW("client.dll/server.dll not found\n");
        InterlockedExchange(&s_disabled, 1);
        return false;
    }
    bool poseOk = Pose_Install(s_client, s_server);
    bool svFeatOk = SvFeat_Install(s_server, engineFactory);
    bool sightOk = Sight_Install(s_client, engineFactory);
    bool fixesOk = Fixes_Install(s_client, s_server);
    if (!fixesOk)
        LOGW("one or more revolver fixes are unavailable on this build\n");
#ifdef HL2VRU_DIAG
    if (!Aim_Install(s_client, engineFactory))
    {
        LOGW("aim diagnostics unavailable on this client build\n");
        sightOk = false;
    }
#endif
    if (!sightOk)
        LOGW("sight correction unavailable on this client build\n");
    if (!poseOk || !svFeatOk)
    {
        LOGW("required hooks were not installed - add-on disabled\n");
        Menu_Shutdown();
        Hook_RemoveAll();
        InterlockedExchange(&s_disabled, 1);
        return false;
    }
    if (!Hook_EnableAll())
    {
        LOGW("could not enable hooks\n");
        Menu_Shutdown();
        Hook_RemoveAll();
        InterlockedExchange(&s_disabled, 1);
        return false;
    }
    InterlockedExchange(&s_paused, 0);
    InterlockedExchange(&s_disabled, 0);
    if (Eng())
        Eng()->ServerCommand("exec hl2vru_wofs.cfg\n");
    return true;
}

bool Addon_Shutdown()
{
    InterlockedExchange(&s_paused, 1);
    InterlockedExchange(&s_disabled, 1);
    Aim_Reset();
    Sight_Reset();
    Fixes_Shutdown();
    Menu_Shutdown();
    return Hook_RemoveAll();
}

void Addon_Pause()
{
    InterlockedExchange(&s_paused, 1);
    Menu_Hide();
    Aim_Reset();
    Sight_Reset();
    Fixes_Reset();
    Pose_Reset();
}
void Addon_UnPause()
{
    if (!InterlockedCompareExchange(&s_disabled, 0, 0))
    {
        Aim_Reset();
        Sight_Reset();
        Fixes_Reset();
        Pose_Reset();
        InterlockedExchange(&s_paused, 0);
    }
}
bool Addon_IsPaused()
{
    return InterlockedCompareExchange(&s_paused, 0, 0) != 0 ||
           InterlockedCompareExchange(&s_disabled, 0, 0) != 0;
}

void Addon_LevelInit(const char *map)
{
    Menu_Hide();
    Aim_Reset();
    Sight_Reset();
    Fixes_Reset();
    Pose_Reset();
    SvFeat_Reset();
}

void Addon_GameFrame(bool simulating)
{
    Menu_EarlyInit(g_Game.engineFactory);
    if (!Addon_IsPaused())
        Menu_Tick();
}
