#include "common.h"
#include "sight.h"
#include <windows.h>
#include "eiface.h"
#include "edict.h"
#include "game/server/iplayerinfo.h"
#include "icliententitylist.h"
#include "icliententity.h"
#include "cdll_int.h"
#include <stdio.h>

// Older Source SDK 2013 SP headers call the 021 server interface simply
// INTERFACEVERSION_VENGINESERVER; newer HL2VR SDK headers expose the explicit
// VERSION_21 spelling. Both names identify the same interface string.
#ifndef INTERFACEVERSION_VENGINESERVER_VERSION_21
#define INTERFACEVERSION_VENGINESERVER_VERSION_21 INTERFACEVERSION_VENGINESERVER
#endif
#include <string.h>

GameAccess g_Game;
static volatile LONG s_paused = 0;
static volatile LONG s_disabled = 0;
static ModuleInfo s_client, s_server;

static IVEngineServer *Eng() { return (IVEngineServer *)g_Game.engineServer; }

// Reverse-engineered signatures and offsets are tied to a specific game build. Record
// fingerprints of the modules actually loaded so reports can identify when they changed.
static void LogModuleFingerprint(const char *name, const ModuleInfo &module)
{
    if (!module.base || module.size < sizeof(IMAGE_DOS_HEADER))
        return;

    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(module.base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        static_cast<uint64_t>(static_cast<uint32_t>(dos->e_lfanew)) + sizeof(IMAGE_NT_HEADERS32) > module.size)
        return;

    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(module.base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER32) ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        return;

    LOG("%s: TimeDateStamp=%08lX SizeOfImage=%08lX CheckSum=%08lX\n", name,
        (unsigned long)nt->FileHeader.TimeDateStamp,
        (unsigned long)nt->OptionalHeader.SizeOfImage,
        (unsigned long)nt->OptionalHeader.CheckSum);
}

static void LogGameBuild()
{
    IVEngineServer *engine = Eng();
    if (!engine)
        return;

    // Engine builds differ in where the build manifest lives: mods keep it in
    // the mod folder, a shipped game usually keeps it in the game root next to
    // the executable. Check both before reporting it missing.
    char gameDir[MAX_PATH] = {};
    engine->GetGameDir(gameDir, sizeof(gameDir));
    char root[MAX_PATH] = {};
    strncpy_s(root, gameDir, _TRUNCATE);
    if (char *slash = strrchr(root, '\\'))
        *slash = '\0';

    const char *folders[2] = { gameDir, root };
    char path[MAX_PATH + 32] = {};
    char found[MAX_PATH + 32] = {};
    FILE *file = nullptr;
    for (int i = 0; i < 2 && !file; ++i)
    {
        if (!folders[i][0])
            continue;
        if (_snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\steam.inf", folders[i]) < 0)
            continue;
        if (fopen_s(&file, path, "r") == 0 && file)
            strncpy_s(found, path, _TRUNCATE);
        else
            file = nullptr;
    }
    if (!file)
    {
        LOG("steam.inf not found in %s or %s\n", gameDir, root[0] ? root : "(game root)");
        return;
    }

    LOG("steam.inf file %s\n", found);
    char line[128];
    while (fgets(line, sizeof(line), file))
    {
        if (!_strnicmp(line, "PatchVersion=", 13) || !_strnicmp(line, "appID=", 6))
        {
            line[strcspn(line, "\r\n")] = '\0';
            LOG("steam.inf %s\n", line);
        }
    }
    fclose(file);
}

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
    Recoil_Register();

    if (!s_client.Load("client.dll") || !s_server.Load("server.dll"))
    {
        LOGW("client.dll/server.dll not found\n");
        InterlockedExchange(&s_disabled, 1);
        return false;
    }
    LogModuleFingerprint("client.dll", s_client);
    LogModuleFingerprint("server.dll", s_server);
    LogGameBuild();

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
        bool cleanupOk = Hook_RemoveAll();
        if (cleanupOk)
        {
            Aim_Reset();
            Sight_Reset();
            Fixes_Shutdown();
        }
        else
            LOGW("hook cleanup timed out; retaining detour state for safety\n");
        InterlockedExchange(&s_disabled, 1);
        return false;
    }
    if (!Hook_EnableAll())
    {
        LOGW("could not enable hooks\n");
        Menu_Shutdown();
        bool cleanupOk = Hook_RemoveAll();
        if (cleanupOk)
        {
            Aim_Reset();
            Sight_Reset();
            Fixes_Shutdown();
        }
        else
            LOGW("hook cleanup timed out; retaining detour state for safety\n");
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
    Menu_Shutdown();
    // Disable MinHook detours before resetting state they access. Trampolines are
    // retained because the DLL is pinned and failed cleanup can leave detours live.
    bool hooksRemoved = Hook_RemoveAll();
    Aim_Reset();
    Sight_Reset();
    Fixes_Shutdown(); // also restores the weapon-script parser vtable slots
    return hooksRemoved;
}

void Addon_Pause()
{
    InterlockedExchange(&s_paused, 1);
    Menu_Hide();
    Aim_Reset();
    Sight_Reset();
    Fixes_Reset();
    Pose_Reset();
    Recoil_Reset();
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
    Recoil_Reset();
    SvFeat_Reset();
}

void Addon_GameFrame(bool simulating)
{
    if (InterlockedCompareExchange(&s_disabled, 0, 0) != 0)
        return;
    Pose_BeginFrame();
    Menu_EarlyInit(g_Game.engineFactory);
    if (!Addon_IsPaused())
        Menu_Tick();
}
