// Add-on-only fixes for the .357:
//   1) restore the revolver's view-punch data that the current HL2VR script reduced ~8x
//   2) start the local player's bullet tracer at the same muzzle attachment as the flash
// No original game/script files are edited; both fixes are in-memory hooks.
#include "common.h"
#include "fixes.h"
#include <windows.h>
#include <string.h>
#include <stdio.h>

static ConVar s_recoilRestore("hl2vru_recoil_restore", "1", FCVAR_ARCHIVE,
    "Restore the .357 recoil values used by HL2VRU 0.0.7");
static ConVar s_recoilMin("hl2vru_recoil_357_vmin", "50", FCVAR_ARCHIVE,
    "Restored .357 vertical recoil minimum");
static ConVar s_recoilMax("hl2vru_recoil_357_vmax", "60", FCVAR_ARCHIVE,
    "Restored .357 vertical recoil maximum");
static ConVar s_recoilDebug("hl2vru_recoil_debug", "0", FCVAR_NONE,
    "Log .357 recoil script parsing");
static ConVar s_tracerFix("hl2vru_tracer_fix", "1", FCVAR_ARCHIVE,
    "Align the local .357 tracer with the muzzle flash attachment");
static ConVar s_tracerDebug("hl2vru_tracer_debug", "0", FCVAR_NONE,
    "Log .357 muzzle/tracer origins");

// FileVRWeaponInfo_t layout in the current HL2VR/HL2VR episode builds.
enum { kVMin = 0x7e8, kVMax = 0x7ec };
enum { kScriptClass = 0, kScriptServer = 1 };

typedef void(__thiscall *ParseFn)(void *, void *, const char *);
typedef void(__fastcall *MuzzleFn)(void *, void *, int, int);
typedef bool(__cdecl *AttachOriginFn)(int, int, float *, float *);
typedef void(__cdecl *FxTracerFn)(float *, void *);

static ParseFn s_origParse[2] = { nullptr, nullptr };
static void **s_parseVtable[2] = { nullptr, nullptr };
static DWORD s_parseProtect[2] = { 0, 0 };
static AttachOriginFn s_attachOrigin = nullptr;
static FxTracerFn s_origFxTracer = nullptr;

// Player weapons whose muzzle flash starts a shot. Each one gets its own hook so
// the recoil kick knows which weapon fired.
struct MuzzleTarget
{
    const char *name;
    int weaponId;
};
static const MuzzleTarget s_muzzleTargets[] = {
    { "MuzzleFlash_357_Player", 1 },
    { "MuzzleFlash_Pistol_Player", 22 },
    { "MuzzleFlash_SMG1_Player", 27 },
    { "MuzzleFlash_Shotgun_Player", 25 },
    { "MuzzleFlash_Combine_Player", 4 },
};
enum { kMuzzleCount = sizeof(s_muzzleTargets) / sizeof(s_muzzleTargets[0]) };
static MuzzleFn s_origMuzzle[kMuzzleCount] = {};

// One-shot muzzle sample used to identify the matching local-player tracer.
static float s_muzzleOrigin[3] = { 0, 0, 0 };
static ULONGLONG s_muzzleTick = 0;
static int s_muzzleAttachment = -1;

// Diagnostic snapshot of the last revolver script parse (DIAG builds only).
static bool s_lastInfoValid = false;
static char s_lastInfoClass[64] = {};
static int s_lastInfoModule = -1;
static float s_lastInfoMinBefore = 0, s_lastInfoMinAfter = 0;
static float s_lastInfoMaxBefore = 0, s_lastInfoMaxAfter = 0;

static bool ContainsNoCase(const char *haystack, const char *needle)
{
    if (!haystack || !needle || !*needle)
        return false;
    size_t hn = strlen(haystack), nn = strlen(needle);
    for (size_t i = 0; i + nn <= hn; ++i)
        if (_strnicmp(haystack + i, needle, nn) == 0)
            return true;
    return false;
}

static bool IsRevolverClass(const char *className)
{
    return ContainsNoCase(className, "357") || ContainsNoCase(className, "revolver") ||
           ContainsNoCase(className, "python");
}

static bool HasCallTo(uint8_t *fn, uint8_t *target, int scanBytes)
{
    if (!fn || !target)
        return false;
    for (int i = 0; i <= scanBytes - 5; ++i)
    {
        if (fn[i] != 0xE8)
            continue;
        uint8_t *callTarget = fn + i + 5 + *(int32_t *)(fn + i + 1);
        if (callTarget == target)
            return true;
    }
    return false;
}

static uint8_t *FindFunctionByString(const ModuleInfo &m, const char *text)
{
    uint8_t *str = FindString(m, text);
    if (!str)
        return nullptr;
    uint32_t va = (uint32_t)(uintptr_t)str;
    uint8_t *end = m.text + m.textSize;
    for (uint8_t *p = m.text; p + 5 < end; ++p)
    {
        if (*p != 0x68 || *(uint32_t *)(p + 1) != va)
            continue;
        for (int back = 1; back <= 0x100; ++back)
        {
            uint8_t *q = p - back;
            if (q >= m.text && q + 3 < end && q[0] == 0x55 && q[1] == 0x8B && q[2] == 0xEC)
                return q;
        }
    }
    return nullptr;
}

// The weapon-info constructor writes its vtable with "C7 06 <imm32>".
// Slot 0 of that vtable is the script parser we need to wrap.
static uint8_t *FindWeaponInfoParser(const ModuleInfo &m, void ***slot)
{
    static const char *sig =
        "56 8B F1 E8 ?? ?? ?? FF C7 06 ?? ?? ?? ?? C7 86 1C 08 00 00 00 00 00 00";
    uint8_t *ctor = FindUnique(m, sig);
    if (!ctor)
        return nullptr;
    uint32_t vtableVa = *(uint32_t *)(ctor + 10);
    uintptr_t vt = vtableVa;
    if (vt < (uintptr_t)m.base || vt + 4 > (uintptr_t)m.base + m.size)
        return nullptr;
    uint8_t *parser = *(uint8_t **)vt;
    if (!m.InText(parser))
        return nullptr;
    if (slot)
        *slot = (void **)vt;
    uint8_t *punch = FindString(m, "punchRanges");
    if (!punch || !FindPushImm(parser, 0x200, (uint32_t)(uintptr_t)punch))
        return nullptr;
#ifdef HL2VRU_DIAG
    LOG("weapon info: vt=%p parser=%p\n", (void *)vt, (void *)parser);
#endif
    return parser;
}

static void ApplyRecoilFix(void *info, const char *className, int module)
{
    if (!s_recoilRestore.GetBool() || !info)
        return;

    // The weapon class is enough: the workshop pack reuses the stock classes.
    // Reading model strings during parsing can touch fields that are not ready yet.
    if (!IsRevolverClass(className))
        return;

    float *vmin = (float *)((uint8_t *)info + kVMin);
    float *vmax = (float *)((uint8_t *)info + kVMax);
    float beforeMin = *vmin, beforeMax = *vmax;
    float wantMin = Clamp(s_recoilMin.GetFloat(), 0.0f, 1000.0f);
    float wantMax = Clamp(s_recoilMax.GetFloat(), 0.0f, 1000.0f);
    if (wantMax < wantMin)
        wantMax = wantMin;
    // Only raise weak values; a custom script with stronger recoil is preserved.
    if (*vmin < wantMin) *vmin = wantMin;
    if (*vmax < wantMax) *vmax = wantMax;
    s_lastInfoValid = true;
    s_lastInfoModule = module;
    if (className) { strncpy(s_lastInfoClass, className, sizeof(s_lastInfoClass) - 1); s_lastInfoClass[sizeof(s_lastInfoClass) - 1] = 0; }
    else s_lastInfoClass[0] = 0;
    s_lastInfoMinBefore = beforeMin; s_lastInfoMinAfter = *vmin;
    s_lastInfoMaxBefore = beforeMax; s_lastInfoMaxAfter = *vmax;

    if (s_recoilDebug.GetBool())
        LOG("recoil%s: class=%s vmin=%.2f->%.2f vmax=%.2f->%.2f\n",
            module == kScriptServer ? " (server)" : "", className ? className : "(null)",
            beforeMin, *vmin, beforeMax, *vmax);
}

static void ParseDetour(int module, void *self, void *kv, const char *className)
{
#ifdef HL2VRU_DIAG
    static int s_calls[2] = { 0, 0 };
    if (s_calls[module]++ < 3)
        LOG("parse detour %d: self=%p kv=%p class=%s orig=%p\n",
            module, self, kv, className ? className : "(null)", (void *)s_origParse[module]);
#endif
    HookActivity::Enter();
    __try
    {
        if (s_origParse[module])
            s_origParse[module](self, kv, className);
        ApplyRecoilFix(self, className, module);
    }
    __finally
    {
        HookActivity::Leave();
    }
}

// MSVC only allows __thiscall on member functions, so the vtable entries point
// at static members of a tiny helper struct.
struct ParserDetours
{
    static void __thiscall Client(void *self, void *kv, const char *className)
    {
        ParseDetour(kScriptClass, self, kv, className);
    }
    static void __thiscall Server(void *self, void *kv, const char *className)
    {
        ParseDetour(kScriptServer, self, kv, className);
    }
};

static void MuzzleCommon(MuzzleFn orig, int weaponId, void *self, void *edx, int entity, int attachment)
{
    HookActivity::Enter();
    __try
    {
        if (orig)
            orig(self, edx, entity, attachment);

        if (!s_attachOrigin)
            return;

        float origin[3], angles[3];
        if (!s_attachOrigin(entity, attachment, origin, angles))
            return;

        // The .357 tracer fix matches the tracer to this muzzle sample; other
        // weapons keep the stock tracer.
        if (weaponId == 1)
        {
            s_muzzleOrigin[0] = origin[0];
            s_muzzleOrigin[1] = origin[1];
            s_muzzleOrigin[2] = origin[2];
            s_muzzleTick = GetTickCount64();
            s_muzzleAttachment = attachment;
        }

        // The shot just left the muzzle: kick the aim from here.
        // (The recoil kick itself is triggered from the player-tracer hook, which
        // is the one code path every player weapon goes through.)

        if (s_tracerDebug.GetBool())
            LOG("tracer: muzzle weapon=%d entity=%d attach=%d origin=%.2f %.2f %.2f\n",
                weaponId, entity, attachment, origin[0], origin[1], origin[2]);
    }
    __finally
    {
        HookActivity::Leave();
    }
}

static void __fastcall Muzzle0(void *self, void *edx, int entity, int attachment)
{ MuzzleCommon(s_origMuzzle[0], s_muzzleTargets[0].weaponId, self, edx, entity, attachment); }
static void __fastcall Muzzle1(void *self, void *edx, int entity, int attachment)
{ MuzzleCommon(s_origMuzzle[1], s_muzzleTargets[1].weaponId, self, edx, entity, attachment); }
static void __fastcall Muzzle2(void *self, void *edx, int entity, int attachment)
{ MuzzleCommon(s_origMuzzle[2], s_muzzleTargets[2].weaponId, self, edx, entity, attachment); }
static void __fastcall Muzzle3(void *self, void *edx, int entity, int attachment)
{ MuzzleCommon(s_origMuzzle[3], s_muzzleTargets[3].weaponId, self, edx, entity, attachment); }
static void __fastcall Muzzle4(void *self, void *edx, int entity, int attachment)
{ MuzzleCommon(s_origMuzzle[4], s_muzzleTargets[4].weaponId, self, edx, entity, attachment); }

static void *s_muzzleThunk[kMuzzleCount] = {
    (void *)Muzzle0, (void *)Muzzle1, (void *)Muzzle2, (void *)Muzzle3, (void *)Muzzle4
};

static void __cdecl Det_FxPlayerTracer(float *start, void *event)
{
    HookActivity::Enter();
    __try
    {
        if (!s_origFxTracer)
            return;

        float before[3] = { start[0], start[1], start[2] };
        ULONGLONG now = GetTickCount64();
        bool fresh = s_muzzleTick && now >= s_muzzleTick && now - s_muzzleTick <= 250;
        int attach = event ? *(int *)((uint8_t *)event + 0x44) : -1;
        // The local-player tracer is nudged sideways before this call, so its
        // start is a few units from the real muzzle. Match by closeness instead
        // of the event's attachment number (the .357 event reports 0).
        float dx = before[0] - s_muzzleOrigin[0];
        float dy = before[1] - s_muzzleOrigin[1];
        float dz = before[2] - s_muzzleOrigin[2];
        bool isNear = dx * dx + dy * dy + dz * dz < 18.0f * 18.0f;
        bool match = fresh && isNear;

        // Every local bullet spawns exactly one player tracer, so this is the
        // reliable "a shot was fired" event for all weapons.
        Recoil_NotifyShot(Recoil_CurrentWeapon(), before);

        if (match && s_tracerFix.GetBool())
        {
            start[0] = s_muzzleOrigin[0];
            start[1] = s_muzzleOrigin[1];
            start[2] = s_muzzleOrigin[2];
        }

        if (s_tracerDebug.GetBool())
        {
            unsigned int flags = event ? *(unsigned char *)((uint8_t *)event + 0x30) : 0;
            LOG("tracer: event=%p attach=%d flags=%02x near=%d match=%d age=%llums "
                "start=%.2f %.2f %.2f muzzle=%.2f %.2f %.2f%s",
                event, attach, flags, (int)isNear, (int)match,
                s_muzzleTick ? (unsigned long long)(now - s_muzzleTick) : 0ull,
                before[0], before[1], before[2],
                s_muzzleOrigin[0], s_muzzleOrigin[1], s_muzzleOrigin[2],
                match && s_tracerFix.GetBool() ? " (corrected)" : "");
            Msg("\n");
        }

        s_origFxTracer(start, event);
        if (match)
            s_muzzleTick = 0; // one muzzle sample is one shot
    }
    __finally
    {
        HookActivity::Leave();
    }
}

#ifdef HL2VRU_DIAG
CON_COMMAND(hl2vru_test_recoil_info, "(testing) report the .357 recoil values the parser produced")
{
    if (!s_lastInfoValid)
    {
        Msg("[HL2VRU] recoil info: no revolver script parsed yet\n");
        return;
    }
    Msg("[HL2VRU] recoil info: class=%s module=%d vmin=%.2f->%.2f vmax=%.2f->%.2f\n",
        s_lastInfoClass, s_lastInfoModule,
        s_lastInfoMinBefore, s_lastInfoMinAfter, s_lastInfoMaxBefore, s_lastInfoMaxAfter);
}
#endif

void Fixes_Reset()
{
    s_muzzleTick = 0;
    s_muzzleAttachment = -1;
}

static bool PatchParseSlot(int module, void **vtable, void *detour)
{
    if (!vtable || !vtable[0])
        return false;
    DWORD oldProtect = 0;
    if (!VirtualProtect(vtable, sizeof(void *), PAGE_READWRITE, &oldProtect))
        return false;
    s_origParse[module] = (ParseFn)vtable[0];
    vtable[0] = detour;
    s_parseVtable[module] = vtable;
    s_parseProtect[module] = oldProtect;
    DWORD ignored = 0;
    VirtualProtect(vtable, sizeof(void *), oldProtect, &ignored);
    return true;
}

void Fixes_Shutdown()
{
    for (int i = 0; i < 2; ++i)
    {
        if (!s_parseVtable[i])
            continue;

        void **vtable = s_parseVtable[i];
        DWORD oldProtect = 0;
        if (!VirtualProtect(vtable, sizeof(void *), PAGE_READWRITE, &oldProtect))
        {
            LOGW("could not restore weapon script parser slot %d; parser detour remains active\n", i);
            continue; // Keep the original pointer for a still-installed detour.
        }

        vtable[0] = (void *)s_origParse[i];
        s_parseVtable[i] = nullptr;
        DWORD ignored = 0;
        if (!VirtualProtect(vtable, sizeof(void *), oldProtect, &ignored))
            LOGW("could not restore memory protection for weapon script parser slot %d\n", i);
        // Keep s_origParse: an in-flight parser detour may have entered just before
        // shutdown, and the retained pointer lets it safely reach the real parser.
    }

    // These are MinHook trampolines. The module is pinned and MinHook is not
    // uninitialized, so preserve them in case a detour remains active after cleanup.
    Fixes_Reset();
}

bool Fixes_Install(const ModuleInfo &client, const ModuleInfo &server)
{
    bool ok = true;

    void **clVtable = nullptr;
    uint8_t *clParser = FindWeaponInfoParser(client, &clVtable);
    if (clParser && PatchParseSlot(0, clVtable, (void *)&ParserDetours::Client))
        LOG("client revolver recoil hook OK\n");
    else
    {
        LOGW("client weapon script parser not recognised - revolver recoil fix unavailable\n");
        ok = false;
    }

    void **svVtable = nullptr;
    uint8_t *svParser = FindWeaponInfoParser(server, &svVtable);
    if (svParser && PatchParseSlot(1, svVtable, (void *)&ParserDetours::Server))
        LOG("server revolver recoil hook OK\n");
    else
    {
        LOGW("server weapon script parser not recognised - revolver recoil fix unavailable\n");
        ok = false;
    }

    static const char *sigAttachOrigin =
        "55 8B EC 8B 45 08 83 EC 18 83 F8 FF 0F 84 ?? ?? ?? ?? 83 7D 0C 01 7C ?? "
        "51 8B CC 89 01 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 85 C9 0F 84 ?? ?? ?? ?? "
        "8B 01 8D 55 E8 52 8D 55 F4 52 FF 75 0C FF 90 94 00 00 00";
    s_attachOrigin = (AttachOriginFn)FindUnique(client, sigAttachOrigin);
    uint8_t *fxTracer = FindFunctionByString(client, "FX_PlayerTracer");
    if (s_attachOrigin && fxTracer)
    {
        int hooked = 0;
        for (int i = 0; i < kMuzzleCount; ++i)
        {
            uint8_t *muzzle = FindFunctionByString(client, s_muzzleTargets[i].name);
            if (!muzzle)
            {
                LOG("muzzle hook: %s not present in this build\n", s_muzzleTargets[i].name);
                continue;
            }
            if (!HasCallTo(muzzle, (uint8_t *)s_attachOrigin, 0x1000))
            {
                LOGW("muzzle hook: %s does not use the muzzle attachment helper - skipped\n",
                     s_muzzleTargets[i].name);
                continue;
            }
            if (Hook_Create(muzzle, s_muzzleThunk[i], (void **)&s_origMuzzle[i],
                            s_muzzleTargets[i].name))
                hooked++;
            else
                LOGW("muzzle hook: could not hook %s\n", s_muzzleTargets[i].name);
        }
        bool h2 = Hook_Create(fxTracer, (void *)Det_FxPlayerTracer, (void **)&s_origFxTracer,
                              "player tracer");
        LOG("player muzzle hooks %d/%d, tracer hook %s\n", hooked, (int)kMuzzleCount,
            h2 ? "OK" : "FAILED");
        ok &= hooked > 0 && h2;
    }
    else
    {
        LOGW("muzzle/tracer code not recognised (attach=%p tracer=%p) - fixes unavailable\n",
             (void *)s_attachOrigin, (void *)fxTracer);
    }
    return ok;
}
