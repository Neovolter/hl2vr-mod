// HL2VRU add-on: server plugin entry point (loaded by the engine from <game>/addons/hl2vru.vdf)
#include "common.h"
#include "engine/iserverplugin.h"
#include <windows.h>

ICvar *cvar = nullptr;
ICvar *g_pCVar = nullptr;

static ConVar hl2vru_addon_version("hl2vru_addon_version", HL2VRU_ADDON_VERSION, FCVAR_NONE, "HL2VRU add-on version");

class CHL2VRUPlugin : public IServerPluginCallbacks
{
public:
    virtual bool Load(CreateInterfaceFn interfaceFactory, CreateInterfaceFn gameServerFactory);
    virtual void Unload();
    virtual void Pause() { Addon_Pause(); }
    virtual void UnPause() { Addon_UnPause(); }
    virtual const char *GetPluginDescription() { return "HL2VRU add-on " HL2VRU_ADDON_VERSION; }
    virtual void LevelInit(char const *pMapName) { Addon_LevelInit(pMapName); }
    virtual void ServerActivate(edict_t *pEdictList, int edictCount, int clientMax) {}
    virtual void GameFrame(bool simulating) { Addon_GameFrame(simulating); }
    virtual void LevelShutdown() { Menu_Hide(); }
    virtual void ClientActive(edict_t *pEntity) {}
    virtual void ClientDisconnect(edict_t *pEntity) {}
    virtual void ClientPutInServer(edict_t *pEntity, char const *playername) {}
    virtual void SetCommandClient(int index) {}
    virtual void ClientSettingsChanged(edict_t *pEdict) {}
    virtual PLUGIN_RESULT ClientConnect(bool *bAllowConnect, edict_t *pEntity, const char *pszName, const char *pszAddress, char *reject, int maxrejectlen) { return PLUGIN_CONTINUE; }
    virtual PLUGIN_RESULT ClientCommand(edict_t *pEntity, const CCommand &args) { return PLUGIN_CONTINUE; }
    virtual PLUGIN_RESULT NetworkIDValidated(const char *pszUserName, const char *pszNetworkID) { return PLUGIN_CONTINUE; }
    virtual void OnQueryCvarValueFinished(QueryCvarCookie_t iCookie, edict_t *pPlayerEntity, EQueryCvarValueStatus eStatus, const char *pCvarName, const char *pCvarValue) {}
    virtual void OnEdictAllocated(edict_t *edict) {}
    virtual void OnEdictFreed(const edict_t *edict) {}
};

static CHL2VRUPlugin g_Plugin;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CHL2VRUPlugin, IServerPluginCallbacks, INTERFACEVERSION_ISERVERPLUGINCALLBACKS, g_Plugin);

static bool g_bLoaded = false;

bool CHL2VRUPlugin::Load(CreateInterfaceFn interfaceFactory, CreateInterfaceFn gameServerFactory)
{
    if (g_bLoaded)
        return false;
    g_pCVar = cvar = (ICvar *)interfaceFactory(CVAR_INTERFACE_VERSION, nullptr);
    if (!g_pCVar)
    {
        Warning("[HL2VRU] could not get ICvar\n");
        return false;
    }
    ConVar_Register(0);
    g_bLoaded = true;
    if (Addon_Init(interfaceFactory, gameServerFactory))
        Msg("[HL2VRU] add-on %s loaded\n", HL2VRU_ADDON_VERSION);
    else
        Warning("[HL2VRU] add-on could not hook this game build - game continues unmodified\n");
    return true;
}

void CHL2VRUPlugin::Unload()
{
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&g_Plugin), &pinned))
    {
        Warning("[HL2VRU] module could not be retained; unloading blocked\n");
        for (;;) Sleep(INFINITE);
    }
    if (!Addon_Shutdown())
        Warning("[HL2VRU] hooks remain active after failed cleanup; add-on disabled\n");
    else
        Warning("[HL2VRU] add-on unloaded; DLL retained until game restart\n");
    // The DLL remains pinned, so registered ConVar objects stay valid for any
    // callback that raced with hook shutdown; remove their names from ICvar now.
    ConVar_Unregister();
}
