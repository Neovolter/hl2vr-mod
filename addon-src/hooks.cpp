#include "common.h"
#include "MinHook.h"

static bool s_init = false;
static volatile LONG s_active = 0;

void HookActivity::Enter()
{
    InterlockedIncrement(&s_active);
}

void HookActivity::Leave()
{
    InterlockedDecrement(&s_active);
}

static bool WaitForCallbacks()
{
    // Allow a detour entered just before MinHook disabled its target to register.
    ULONGLONG start = GetTickCount64();
    ULONGLONG quietSince = 0;
    while (GetTickCount64() - start < 2000)
    {
        if (InterlockedCompareExchange(&s_active, 0, 0) == 0)
        {
            if (!quietSince)
                quietSince = GetTickCount64();
            else if (GetTickCount64() - quietSince >= 100)
                return true;
        }
        else
        {
            quietSince = 0;
        }
        Sleep(1);
    }
    return false;
}

bool Hook_Create(void *target, void *detour, void **original, const char *name)
{
    if (!s_init)
    {
        if (MH_Initialize() != MH_OK)
        {
            LOGW("MinHook init failed\n");
            return false;
        }
        s_init = true;
    }
    MH_STATUS st = MH_CreateHook(target, detour, original);
    if (st != MH_OK)
    {
        LOGW("hook %s failed (%d)\n", name, (int)st);
        return false;
    }
    return true;
}

bool Hook_EnableAll()
{
    return s_init && MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
}

bool Hook_Remove(void *target)
{
    if (!s_init || !target)
        return true;
    MH_STATUS st = MH_RemoveHook(target);
    return st == MH_OK || st == MH_ERROR_NOT_CREATED;
}

bool Hook_RemoveAll()
{
    if (!s_init)
        return true;
    MH_STATUS disabled = MH_DisableHook(MH_ALL_HOOKS);
    if (disabled != MH_OK)
    {
        LOGW("hook cleanup could not disable hooks (%d)\n", (int)disabled);
        return false;
    }
    if (!WaitForCallbacks())
    {
        LOGW("hook cleanup timed out with callbacks still active\n");
        return false;
    }
    // A callback preempted before registration can still reach the pinned detour code.
    return true;
}
