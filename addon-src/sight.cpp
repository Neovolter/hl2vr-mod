#include "common.h"
#include "sight.h"
#include <windows.h>
#include <intrin.h>
#include <math.h>
#include <string.h>
#include "icliententitylist.h"
#include "icliententity.h"
#include "client_class.h"
#include "basehandle.h"

static CBaseHandle HandleFromRawIndex(uint32_t index)
{
#ifdef HL2VRU_LEGACY_SDK
    // Source SDK 2013 SP exposes the raw-handle constructor instead of the
    // newer UnsafeFromIndex helper; the stored handle bits are identical.
    return CBaseHandle(static_cast<unsigned long>(index));
#else
    return CBaseHandle::UnsafeFromIndex(static_cast<int>(index));
#endif
}

static ConVar *s_cv[5][30];
static char s_cvNames[5][30][48];
static void(__thiscall *s_origLaserSet)(void *, const float *) = nullptr;
static void(__thiscall *s_origLaserBeam)(void *, const float *) = nullptr;
static uint8_t *s_laserSet = nullptr;
static uint8_t *s_laserSetCall1 = nullptr;
static uint8_t *s_laserSetCall2 = nullptr;
static uint8_t *s_laserBeamCall = nullptr;
static uint8_t *s_laserBeam = nullptr;
static void *s_visualLaser = nullptr;
static float s_visualEndpoint[3] = {};
static uint32_t s_visualLaserHandle = 0xffffffff;
static uint32_t s_visualOwnerHandle = 0xffffffff;
static uint32_t s_visualBeamHandle = 0xffffffff;
static uint32_t s_visualEndHandle = 0xffffffff;
static IClientEntity *s_visualOwner = nullptr;
static int s_visualId = -1;
static uint32_t s_logHandle = 0xffffffff;
static int s_logId = -1;
static float s_logRight = 0.0f, s_logUp = 0.0f;
static unsigned s_logCount = 0;
static unsigned s_beamLogSerial = 0;
#ifdef HL2VRU_DIAG
static unsigned s_beamProbeCount = 0;
static uint32_t s_beamDiagOwner = 0xffffffff;
static float s_beamDiagRight = 12345.0f, s_beamDiagUp = 12345.0f;
static ConCommand s_sightValuesCommand("hl2vru_sight_values", [](const CCommand &args) {
    int id = args.ArgC() > 1 ? atoi(args.Arg(1)) : 1;
    if (id < 0 || id >= 30) id = 1;
    ConVar *enable = Sight_Var(0, id);
    ConVar *rightVar = Sight_Var(1, id);
    ConVar *upVar = Sight_Var(2, id);
    ConVar *leftVar = Sight_Var(3, id);
    ConVar *higherVar = Sight_Var(4, id);
    float right = (rightVar ? rightVar->GetFloat() : 0.0f) - (leftVar ? leftVar->GetFloat() : 0.0f);
    float up = (upVar ? upVar->GetFloat() : 0.0f) + (higherVar ? higherVar->GetFloat() : 0.0f);
    LOG("sight values: id=%d enable=%d rightVar=%.3f upVar=%.3f leftVar=%.3f higherVar=%.3f calculatedRight=%.3f calculatedUp=%.3f\n",
        id, enable ? (int)enable->GetBool() : -1, rightVar ? rightVar->GetFloat() : 0.0f,
        upVar ? upVar->GetFloat() : 0.0f, leftVar ? leftVar->GetFloat() : 0.0f,
        higherVar ? higherVar->GetFloat() : 0.0f, right, up);
}, "Print the active sight cvars and calculated angles", FCVAR_NONE);
static uint32_t s_probeHandle = 0xffffffff;
static int s_probeId = -1;
static bool s_probeEnabled = false;
static unsigned s_probeCount = 0;
#endif

extern ConVar hl2vru_debug;
static int WeaponId(IClientEntity *entity);

static const char *SIG_LASER_SET =
    "55 8B EC 56 57 8B F1 E8 ?? ?? ?? ?? 8B 7D 08 F3";
static const char *SIG_LASER_SET_CALL1 =
    "E8 ?? ?? ?? ?? 8B 96 D8 03 00 00 8D 8E D8 03 00";
static const char *SIG_LASER_SET_CALL2 =
    "E8 ?? ?? ?? ?? 8B 96 D4 03 00 00 8D 8E D4 03 00";
static const char *SIG_LASER_BEAM_CALL =
    "8D 45 AC 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 4D FC";

void Sight_Register()
{
    static const char *pre[5] = { "enable", "right", "up", "left", "higher" };
    for (int field = 0; field < 5; ++field)
        for (int id = 0; id < 30; ++id)
        {
            sprintf_s(s_cvNames[field][id], "hl2vru_sight_%s_%d", pre[field], id);
            s_cv[field][id] = g_pCVar->FindVar(s_cvNames[field][id]);
            if (!s_cv[field][id])
                s_cv[field][id] = new ConVar(s_cvNames[field][id], "0", FCVAR_NONE);
        }
}

ConVar *Sight_Var(int field, int id)
{
    return field >= 0 && field < 5 && id >= 0 && id < 30 ? s_cv[field][id] : nullptr;
}

void Sight_ClearVisualEndpoint()
{
    s_visualLaser = nullptr;
    s_visualLaserHandle = 0xffffffff;
    s_visualOwnerHandle = 0xffffffff;
    s_visualBeamHandle = 0xffffffff;
    s_visualEndHandle = 0xffffffff;
    s_visualOwner = nullptr;
    s_visualId = -1;
}

bool Sight_CopyVisualEndpoint(void *target, float *out, bool visibleBeam)
{
    uint32_t handle = visibleBeam ? s_visualBeamHandle : s_visualEndHandle;
    if (!visibleBeam && handle == 0xffffffff)
        return false;
    if (!s_visualLaser || !target || !out || handle == 0xffffffff ||
        s_visualLaserHandle == 0xffffffff || s_visualOwnerHandle == 0xffffffff || !g_Game.clientEntityList)
    {
        Sight_ClearVisualEndpoint();
        return false;
    }
 auto *list = (IClientEntityList *)g_Game.clientEntityList;
    IClientEntity *laser = list->GetClientEntityFromHandle(HandleFromRawIndex(s_visualLaserHandle));
    IClientEntity *owner = list->GetClientEntityFromHandle(HandleFromRawIndex(s_visualOwnerHandle));
    IClientEntity *expected = list->GetClientEntityFromHandle(HandleFromRawIndex(handle));
    if (laser != (IClientEntity *)s_visualLaser || owner != s_visualOwner ||
        WeaponId(owner) != s_visualId || expected != target)
    {
        Sight_ClearVisualEndpoint();
        return false;
    }
    uint32_t beamHandle = *(const uint32_t *)((const uint8_t *)s_visualLaser + 0x3d4);
    uint32_t endHandle = *(const uint32_t *)((const uint8_t *)s_visualLaser + 0x3d8);
    if (beamHandle != s_visualBeamHandle || endHandle != s_visualEndHandle)
    {
        Sight_ClearVisualEndpoint();
        return false;
    }
    out[0] = s_visualEndpoint[0];
    out[1] = s_visualEndpoint[1];
    out[2] = s_visualEndpoint[2];
    return true;
}

static bool s_sightWarned[30] = {};

void Sight_Reset()
{
    for (int i = 0; i < 30; ++i)
        s_sightWarned[i] = false;
    Sight_ClearVisualEndpoint();
    s_logHandle = 0xffffffff;
    s_logId = -1;
    s_logRight = s_logUp = 0.0f;
    s_logCount = 0;
    s_beamLogSerial = 0;
#ifdef HL2VRU_DIAG
    s_beamProbeCount = 0;
    s_probeHandle = 0xffffffff;
    s_probeId = -1;
    s_probeEnabled = false;
    s_probeCount = 0;
#endif
}

static int WeaponIdFromClass(ClientClass *clientClass)
{
    const char *name = clientClass ? clientClass->GetName() : nullptr;
    if (!name || strncmp(name, "CHLVRWeapon", 11))
        return -1;
    const char *suffix = name + 11;
    for (int id = 1; id < 30; ++id)
    {
        const char *className = Wofs_ClassName(id);
        if (className && !strncmp(className, "weapon_", 7) && !stricmp(suffix, className + 7))
            return id;
    }
    return -1;
}

static int WeaponId(IClientEntity *entity)
{
    if (!entity)
        return -1;
    ClientClass *clientClass = entity->GetClientClass();
    if (!clientClass)
        return -1;

    // ClientClass instances are static module data; cache each class lookup per thread.
    static thread_local ClientClass *lastClass = nullptr;
    static thread_local int lastId = -1;
    if (clientClass != lastClass)
    {
        lastId = WeaponIdFromClass(clientClass);
        lastClass = clientClass;
    }
    return lastId;
}

static bool SafeAttachment(IClientEntity *entity, int attachment, float *origin, float *angles)
{
    typedef bool(__thiscall *AttachmentFn)(void *, int, float *, float *);
    auto *renderable = (uint8_t *)entity + 4;
    auto *fn = (AttachmentFn)(*(void ***)renderable)[37];
    __try
    {
        return fn(renderable, attachment, origin, angles);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// Shared by Sight_AdjustEndpoint and Sight_AdjustBeam. Both paths must apply
// the exact same rotation; duplicating the math risked divergence.
// Optional origin/angles/basis outputs let the endpoint path keep its exact
// debug log without re-deriving the basis.
static bool ComputeBeamCorrection(int id, IClientEntity *entity, int attachment,
                                  const float *endpoint, float *out,
                                  float *originOut, float *anglesOut,
                                  V3 *forwardOut, V3 *origFwdOut,
                                  V3 *origRightOut, V3 *origUpOut,
                                  float *rightOut, float *upOut)
{
    auto field = [id](int f, float lo, float hi) {
        ConVar *v = Sight_Var(f, id);
        float x = v ? v->GetFloat() : 0.0f;
        return isfinite(x) ? Clamp(x, lo, hi) : 0.0f;
    };
    float right = field(1, -5.0f, 5.0f) - field(3, 0.0f, 5.0f);
    float up = field(2, -5.0f, 5.0f) + field(4, 0.0f, 5.0f);
    if (fabsf(right) < 0.0001f && fabsf(up) < 0.0001f)
        return false;
    if (id >= 0 && id < 30 && !s_sightWarned[id])
    {
        s_sightWarned[id] = true;
        LOGW("sight: weapon id=%d has a deliberate laser offset (left/right %.2f deg, up %.2f deg); "
             "the beam no longer follows the barrel. Set hl2vru_sight_*_%d to 0 for a barrel-aligned beam\n",
             id, right, up, id);
    }
    float origin[3] = {}, angles[3] = {};
    if (!SafeAttachment(entity, attachment, origin, angles))
        return false;
    for (int i = 0; i < 3; ++i)
        if (!isfinite(origin[i]) || !isfinite(angles[i]))
            return false;
    V3 originalForward, originalRight, originalUp;
    AngleVectors(angles, &originalForward, &originalRight, &originalUp);
    const float degToRad = 3.14159265358979323846f / 180.0f;
    V3 rightAdjusted = NormEps(originalForward + originalRight * tanf(right * degToRad));
    V3 pitchUp = NormEps(originalUp - rightAdjusted * Dot(rightAdjusted, originalUp));
    V3 forward = NormEps(rightAdjusted + pitchUp * tanf(up * degToRad));
    V3 delta = LoadV(endpoint) - LoadV(origin);
    float length = Len(delta);
    if (!isfinite(length) || length < 0.001f)
        return false;
    V3 corrected = LoadV(origin) + forward * length;
    if (!isfinite(corrected.x) || !isfinite(corrected.y) || !isfinite(corrected.z))
        return false;
    StoreV(out, corrected);
    if (originOut) { originOut[0] = origin[0]; originOut[1] = origin[1]; originOut[2] = origin[2]; }
    if (anglesOut) { anglesOut[0] = angles[0]; anglesOut[1] = angles[1]; anglesOut[2] = angles[2]; }
    if (forwardOut) *forwardOut = forward;
    if (origFwdOut) *origFwdOut = originalForward;
    if (origRightOut) *origRightOut = originalRight;
    if (origUpOut) *origUpOut = originalUp;
    if (rightOut) *rightOut = right;
    if (upOut) *upOut = up;
    return true;
}

bool Sight_AdjustEndpoint(void *self, const float *endpoint, float *out, uintptr_t caller)
{
#ifdef HL2VRU_DIAG
 static int diagEntries = 0;
 if (diagEntries < 8)
 {
 ++diagEntries;
 LOG("sight adjust entry: self=%p caller=%p expected=%p paused=%d cv1=%d\n",
 self, (void *)caller, s_laserSetCall1 ? (void *)(s_laserSetCall1 + 5) : nullptr,
 (int)Addon_IsPaused(), s_cv[0][1] ? s_cv[0][1]->GetInt() : -1);
 }
#endif
    if (s_laserSetCall1 && caller == (uintptr_t)s_laserSetCall1 + 5)
        Sight_ClearVisualEndpoint();
    if (Addon_IsPaused() || !s_laserSetCall1 ||
        !self || !endpoint || !out)
        return false;
    __try
    {
        uint32_t handle = *(const uint32_t *)((const uint8_t *)self + 0x3cc);
        int attachment = *(const int *)((const uint8_t *)self + 0x3d0);
        if (handle == 0xffffffff || attachment < 1 || !g_Game.clientEntityList)
            return false;
        auto *list = (IClientEntityList *)g_Game.clientEntityList;
        IClientEntity *entity = list->GetClientEntityFromHandle(HandleFromRawIndex(handle));
        int id = WeaponId(entity);
        Recoil_SetCurrentWeapon(id);
        ConVar *enabled = Sight_Var(0, id);
#ifdef HL2VRU_DIAG
        bool probeEnabled = enabled && enabled->GetBool();
        if (hl2vru_debug.GetBool() && s_probeCount < 64 &&
            (handle != s_probeHandle || id != s_probeId || probeEnabled != s_probeEnabled))
        {
            s_probeHandle = handle;
            s_probeId = id;
            s_probeEnabled = probeEnabled;
            ++s_probeCount;
            ClientClass *clientClass = entity ? entity->GetClientClass() : nullptr;
            LOG("sight probe: caller=%p expected=%p self=%p handle=%08x attach=%d beam=%08x end=%08x entity=%p class=%s id=%d enabled=%d\n",
                (void *)caller, (void *)s_laserSetCall1, self, handle, attachment,
                *(const uint32_t *)((const uint8_t *)self + 0x3d4),
                *(const uint32_t *)((const uint8_t *)self + 0x3d8), entity,
                clientClass ? clientClass->GetName() : "-", id, (int)probeEnabled);
        }
#endif
        if (!enabled || !enabled->GetBool())
            return false;
        float origin[3] = {}, angles[3] = {};
        V3 forward, originalForward, originalRight, originalUp;
        float right = 0.0f, up = 0.0f;
        if (!ComputeBeamCorrection(id, entity, attachment, endpoint, out,
                                   origin, angles, &forward, &originalForward,
                                   &originalRight, &originalUp, &right, &up))
            return false;
        uint32_t laserHandle = (uint32_t)((IHandleEntity *)self)->GetRefEHandle().ToInt();
        uint32_t ownerHandle = (uint32_t)entity->GetRefEHandle().ToInt();
        IClientEntity *laser = list->GetClientEntityFromHandle(HandleFromRawIndex(laserHandle));
        if (ownerHandle != handle || laser != (IClientEntity *)self)
            return false;
        s_visualLaser = self;
        s_visualLaserHandle = laserHandle;
        s_visualOwnerHandle = ownerHandle;
        s_visualBeamHandle = *(const uint32_t *)((const uint8_t *)self + 0x3d4);
        s_visualEndHandle = *(const uint32_t *)((const uint8_t *)self + 0x3d8);
        s_visualOwner = entity;
        s_visualId = id;
        s_visualEndpoint[0] = out[0];
        s_visualEndpoint[1] = out[1];
        s_visualEndpoint[2] = out[2];
        if (hl2vru_debug.GetBool() && s_logCount < 64 &&
            (handle != s_logHandle || id != s_logId ||
             fabsf(right - s_logRight) > 0.0001f || fabsf(up - s_logUp) > 0.0001f))
        {
            s_logHandle = handle;
            s_logId = id;
            s_logRight = right;
            s_logUp = up;
            ++s_logCount;
#ifdef HL2VRU_DIAG
            s_beamProbeCount = 0;
#endif
            ClientClass *clientClass = entity->GetClientClass();
            V3 directionDelta = forward - NormEps(originalForward);
            float lateral = Dot(directionDelta, originalRight);
            float vertical = Dot(directionDelta, originalUp);
            LOG("sight correction: class=%s id=%d attach=%d angles=(%.3f %.3f %.3f) right=%.3f up=%.3f lateral=%.6f vertical=%.6f origin=(%.3f %.3f %.3f) input=(%.3f %.3f %.3f) output=(%.3f %.3f %.3f)\n",
                clientClass ? clientClass->GetName() : "-", id, attachment,
                angles[0], angles[1], angles[2], right, up, lateral, vertical,
                origin[0], origin[1], origin[2], endpoint[0], endpoint[1], endpoint[2],
                out[0], out[1], out[2]);
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

class SightDetours
{
public:
    static void __thiscall LaserSet(void *self, const float *endpoint);
    static void __thiscall LaserBeam(void *self, const float *endpoint);
};

void SightDetours::LaserSet(void *self, const float *endpoint)
{
    HookActivity::Enter();
    float adjusted[3];
    __try
    {
        uintptr_t caller = (uintptr_t)_ReturnAddress();
        bool corrected = Sight_AdjustEndpoint(self, endpoint, adjusted, caller);
        if (!corrected && s_laserSetCall2 && caller == (uintptr_t)s_laserSetCall2 + 5 &&
            Sight_CopyVisualEndpoint(self, adjusted, false))
            corrected = true;
        if (!corrected)
        {
            adjusted[0] = endpoint[0];
            adjusted[1] = endpoint[1];
            adjusted[2] = endpoint[2];
        }
        // Physical muzzle kick: the dot - and therefore the shot - rises for a
        // moment after firing, then settles back on target.
        bool kicked = Recoil_AdjustEndpoint(adjusted);
        s_origLaserSet(self, (corrected || kicked) ? adjusted : endpoint);
    }
    __finally
    {
        HookActivity::Leave();
    }
}

static bool Sight_AdjustBeam(void *beam, const float *endpoint, float *out)
{
 if (!beam || !endpoint || !out || !g_Game.clientEntityList || Addon_IsPaused())
 return false;
 __try
 {
 auto *list = (IClientEntityList *)g_Game.clientEntityList;
 uint32_t ownerHandle = *(const uint32_t *)((const uint8_t *)beam + 0x764);
 if (ownerHandle == 0 || ownerHandle == 0xffffffff)
 return false;
 IClientEntity *owner = list->GetClientEntityFromHandle(HandleFromRawIndex(ownerHandle));
 int id = WeaponId(owner);
 Recoil_SetCurrentWeapon(id);
 ConVar *enabled = Sight_Var(0, id);
 if (!enabled || !enabled->GetBool())
 return false;
 return ComputeBeamCorrection(id, owner, 1, endpoint, out,
                             nullptr, nullptr, nullptr, nullptr,
                             nullptr, nullptr, nullptr, nullptr);
 }
 __except (EXCEPTION_EXECUTE_HANDLER)
 {
 return false;
 }
}

void SightDetours::LaserBeam(void *self, const float *endpoint)
{
    HookActivity::Enter();
    const float *actual = endpoint;
    float adjusted[3];
    __try
    {
        uint32_t ownerBefore;
        memcpy(&ownerBefore, (const uint8_t *)self + 0x764, sizeof(ownerBefore));
        bool corrected = Sight_AdjustBeam(self, endpoint, adjusted);
        if (!corrected)
        {
            adjusted[0] = endpoint[0];
            adjusted[1] = endpoint[1];
            adjusted[2] = endpoint[2];
        }
        // Keep the drawn beam in step with the kicked dot.
        bool kicked = Recoil_AdjustEndpoint(adjusted);
        if (corrected || kicked)
            actual = adjusted;
        s_origLaserBeam(self, actual);

        // The original endpoint and owner are unchanged in the common case; reuse
        // the first correction and only re-evaluate if the owner changed mid-call.
        float post[3];
        const float *postValue = corrected ? adjusted : nullptr;
        uint32_t ownerAfter;
        memcpy(&ownerAfter, (const uint8_t *)self + 0x764, sizeof(ownerAfter));
        if (ownerAfter != ownerBefore)
        {
            postValue = Sight_AdjustBeam(self, endpoint, post) ? post : nullptr;
            if (postValue)
                Recoil_AdjustEndpoint(post);
        }
        if (postValue)
        {
            float *postA = (float *)((uint8_t *)self + 0x28c);
            float *postB = (float *)((uint8_t *)self + 0x334);
            for (int c = 0; c < 3; ++c)
            {
                postA[c] = postValue[c];
                postB[c] = postValue[c];
            }
        }
    }
    __finally
    {
        HookActivity::Leave();
    }
}

static bool RelativeCallReaches(uint8_t *call, uint8_t *target)
{
    return call && target && call[0] == 0xE8 &&
        call + 5 + *(const int32_t *)(call + 1) == target;
}

bool Sight_Install(const ModuleInfo &client, CreateInterfaceFn)
{
    s_laserSet = FindUnique(client, SIG_LASER_SET);
    s_laserSetCall1 = FindUnique(client, SIG_LASER_SET_CALL1);
    s_laserSetCall2 = FindUnique(client, SIG_LASER_SET_CALL2);
    uint8_t *beamCallSite = FindUnique(client, SIG_LASER_BEAM_CALL);
    s_laserBeamCall = beamCallSite ? beamCallSite + 11 : nullptr;
    s_laserBeam = s_laserBeamCall ? s_laserBeamCall + 5 + *(const int32_t *)(s_laserBeamCall + 1) : nullptr;
    if (!s_laserSet || !s_laserSetCall1 || !s_laserSetCall2 || !s_laserBeamCall || !s_laserBeam ||
        !RelativeCallReaches(s_laserSetCall1, s_laserSet) ||
        !RelativeCallReaches(s_laserSetCall2, s_laserSet) ||
        !RelativeCallReaches(s_laserBeamCall, s_laserBeam))
    {
        LOG("sight correction signatures unavailable on this client build\n");
        return false;
    }
    if (!Hook_Create(s_laserBeam, (void *)SightDetours::LaserBeam,
        (void **)&s_origLaserBeam, "laser sight beam correction"))
        return false;
#ifdef HL2VRU_DIAG
    LOG("sight correction beam hook OK: setter=%p callers=%p/%p beam=%p call=%p\n",
        s_laserSet, s_laserSetCall1, s_laserSetCall2, s_laserBeam, s_laserBeamCall);
    return true;
#else
    if (!Hook_Create(s_laserSet, (void *)SightDetours::LaserSet,
        (void **)&s_origLaserSet, "laser sight correction"))
    {
        if (!Hook_Remove(s_laserBeam))
            LOGW("could not roll back beam hook after setter hook failure\n");
        return false;
    }
    LOG("sight correction hook OK: setter=%p callers=%p/%p beam=%p call=%p\n",
        s_laserSet, s_laserSetCall1, s_laserSetCall2, s_laserBeam, s_laserBeamCall);
    return true;
#endif
}
