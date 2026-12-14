#include "common.h"
#include "aim.h"
#include "sight.h"
#include <windows.h>
#include <intrin.h>
#include <math.h>
#include "engine/IEngineTrace.h"
#include "icliententitylist.h"
#include "icliententity.h"
#include "client_class.h"
#include "basehandle.h"

static CBaseHandle AimHandleFromRawIndex(uint32_t index)
{
#ifdef HL2VRU_LEGACY_SDK
    return CBaseHandle(static_cast<unsigned long>(index));
#else
    return CBaseHandle::UnsafeFromIndex(static_cast<int>(index));
#endif
}

#ifdef HL2VRU_DIAG

static ConVar hl2vru_aim_diag("hl2vru_aim_diag", "0", FCVAR_NONE,
    "Log same-frame HUD reticle and physical laser rays for alignment diagnosis");
static ConVar hl2vru_aim_align("hl2vru_aim_align", "0", FCVAR_NONE,
    "Align the HUD reticle trace to a validated same-frame laser endpoint");

typedef bool(__thiscall *OverrideFn)(void *, float *, float *);
typedef void(__cdecl *TraceLineFn)(const float *, const float *, unsigned int, void *, int, void *);
typedef void(__thiscall *EngineTraceFn)(void *, void *, unsigned int, void *, void *);
typedef void(__thiscall *LaserUpdateFn)(void *);
typedef void(__thiscall *LaserSetFn)(void *, const float *);
class AimDetours
{
public:
    static bool __thiscall Override(void *self, float *origin, float *direction);
    static void __thiscall LaserSet(void *self, const float *endpoint);
    static void __thiscall EngineTrace(void *self, void *ray, unsigned int mask, void *filter, void *trace);
    static void __thiscall LaserUpdate(void *self);
};

struct RaySample
{
    float start[3];
    float end[3];
    float fraction;
    double timeMs;
    unsigned long long serial;
};

static OverrideFn s_origOverride = nullptr;
static TraceLineFn s_origTraceLine = nullptr;
static EngineTraceFn s_origEngineTrace = nullptr;
static LaserUpdateFn s_origLaserUpdate = nullptr;
static LaserSetFn s_origLaserSet = nullptr;
static uint8_t *s_crosshairDraw = nullptr;
static uint8_t *s_crosshairTraceCall = nullptr;
static uint8_t *s_laserUpdate = nullptr;
static uint8_t *s_laserSet = nullptr;
static uint8_t *s_laserSetCall1 = nullptr;
static uint8_t *s_laserSetCall2 = nullptr;
static uintptr_t s_globalsPointer = 0;
static SRWLOCK s_lock = SRWLOCK_INIT;
static LARGE_INTEGER s_qpf;
static RaySample s_laser = {};
static RaySample s_reticle = {};
static float s_aimOrigin[3], s_aimDir[3];
static float s_inputOrigin[3], s_inputDir[3];
static float s_laserPersistent[3];
static float s_laserEndpoint[3];
static float s_laserRawEndpoint[3];
static double s_laserEndpointMs = 0;
static int s_laserEndpointFrame = -1;
static bool s_laserEndpointValid = false;
static double s_lastLogMs = 0;
static unsigned long long s_overrideSerial = 0;
static unsigned long long s_traceSerial = 0;
static unsigned long long s_laserEndpointSerial = 0;
static unsigned long long s_laserUpdateSerial = 0;
static unsigned long long s_laserTraceSerial = 0;
static unsigned s_traceLogCount = 0;
static unsigned s_updateLogCount = 0;
static unsigned s_setterLogCount = 0;
static unsigned s_setterEntryCount = 0;
static unsigned s_targetEntryCount = 0;
static unsigned s_alignCount = 0;
static void *s_laserObject = nullptr;
static uint32_t s_laserFollow = 0xffffffff, s_laserOrigin = 0xffffffff;
static uint32_t s_laserExtra = 0xffffffff, s_laserOther = 0xffffffff;
static int s_laserAttach = 0;
static uint32_t s_logLaserFollow = 0xffffffff, s_logLaserOrigin = 0xffffffff;
static int s_logLaserAttach = -1;

static double NowMs()
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)s_qpf.QuadPart;
}

static void Copy3(float out[3], const float in[3])
{
    out[0] = in[0]; out[1] = in[1]; out[2] = in[2];
}

static int CurrentClientFrame()
{
    if (!s_globalsPointer)
        return -1;
    __try
    {
        auto *globals = *(uint8_t **)s_globalsPointer;
        return globals ? *(const int *)(globals + 4) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static IClientEntity *EntityFromHandle(uint32_t handle)
{
    if (!g_Game.clientEntityList)
        return nullptr;
    return ((IClientEntityList *)g_Game.clientEntityList)->GetClientEntityFromHandle(AimHandleFromRawIndex(handle));
}

static const char *EntityClassName(IClientEntity *entity)
{
    if (!entity)
        return "-";
    ClientClass *clientClass = entity->GetClientClass();
    return clientClass ? clientClass->GetName() : "-";
}

static bool LaserMatchesIgnore(void *ignore, uint32_t follow, uint32_t origin,
    uint32_t &ignoreHandle, const char *&ignoreName, const char *&followName, const char *&originName)
{
    ignoreName = followName = originName = "-";
    if (!ignore || !g_Game.clientEntityList)
        return false;
    CBaseHandle handle = ((IHandleEntity *)ignore)->GetRefEHandle();
    ignoreHandle = (uint32_t)handle.ToInt();
    auto *list = (IClientEntityList *)g_Game.clientEntityList;
    IClientEntity *ignoreEntity = list->GetClientEntityFromHandle(AimHandleFromRawIndex(ignoreHandle));
    IClientEntity *followEntity = list->GetClientEntityFromHandle(AimHandleFromRawIndex(follow));
    IClientEntity *originEntity = list->GetClientEntityFromHandle(AimHandleFromRawIndex(origin));
    ignoreName = EntityClassName(ignoreEntity);
    followName = EntityClassName(followEntity);
    originName = EntityClassName(originEntity);
    return (followEntity && (uint32_t)followEntity->GetRefEHandle().ToInt() == ignoreHandle) ||
        (originEntity && (uint32_t)originEntity->GetRefEHandle().ToInt() == ignoreHandle);
}

static bool SafeAttachment(IClientEntity *entity, int attachment, float *matrix, float *angles, void **target)
{
    typedef bool(__thiscall *AttachmentFn)(void *, int, float *, float *);
    auto *renderable = (uint8_t *)entity + 4;
    auto *fn = (AttachmentFn)(*(void ***)renderable)[37];
    if (target)
        *target = fn;
    __try
    {
        return fn(renderable, attachment, matrix, angles);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        LOG("laser attachment probe failed: entity=%p attachment=%d fn=%p code=0x%08x\n",
            entity, attachment, fn, GetExceptionCode());
        return false;
    }
}

static float RayAngle(const float a[3], const float b[3])
{
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    float lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (la < 1e-6f || lb < 1e-6f)
        return -1.0f;
    float d = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    d = d < -1.0f ? -1.0f : (d > 1.0f ? 1.0f : d);
    return acosf(d) * 57.2957795f;
}

static void CaptureTrace(RaySample &sample, const float *start, const float *end, const void *trace)
{
    Copy3(sample.start, start);
    Copy3(sample.end, (const float *)((const uint8_t *)trace + 12));
    sample.fraction = *(const float *)((const uint8_t *)trace + 44);
    sample.timeMs = NowMs();
    sample.serial = ++s_traceSerial;
}

bool AimDetours::Override(void *self, float *origin, float *direction)
{
    HookActivity::Enter();
    bool result = false;
    __try
    {
        Copy3(s_inputOrigin, origin);
        Copy3(s_inputDir, direction);
        result = s_origOverride(self, origin, direction);
        AcquireSRWLockExclusive(&s_lock);
        Copy3(s_aimOrigin, origin);
        Copy3(s_aimDir, direction);
        s_overrideSerial++;
        ReleaseSRWLockExclusive(&s_lock);
    }
    __finally
    {
        HookActivity::Leave();
    }
    return result;
}

void AimDetours::LaserSet(void *self, const float *endpoint)
{
    HookActivity::Enter();
    __try
    {
        uintptr_t caller = (uintptr_t)_ReturnAddress();
        unsigned entry = ++s_setterEntryCount;
        bool targetCaller = caller == (uintptr_t)s_laserSetCall1 + 5 || caller == (uintptr_t)s_laserSetCall2 + 5;
        unsigned targetEntry = targetCaller ? ++s_targetEntryCount : 0;
        if (entry <= 24 || (targetCaller && targetEntry <= 16))
            LOG("laser endpoint entry: caller=%p expected=%p secondary=%p self=%p endpoint=(%.4f %.4f %.4f)\n",
                (void *)caller, (void *)s_laserSetCall1, (void *)s_laserSetCall2, self,
                endpoint[0], endpoint[1], endpoint[2]);
        float adjusted[3];
        bool corrected = Sight_AdjustEndpoint(self, endpoint, adjusted, caller);
        if (!corrected && targetCaller && caller == (uintptr_t)s_laserSetCall2 + 5)
            corrected = Sight_CopyVisualEndpoint(self, adjusted, false);
        if (!corrected)
            Copy3(adjusted, endpoint);
        // Muzzle kick: rotate the dot (and therefore the shot) up for a moment.
        bool kicked = Recoil_AdjustEndpoint(adjusted);
        const float *actual = (corrected || kicked) ? adjusted : endpoint;
        s_origLaserSet(self, actual);
        if (!targetCaller)
            return;
        if (targetEntry <= 16)
            LOG("laser endpoint target: caller=%p self=%p corrected=%d raw=(%.4f %.4f %.4f) actual=(%.4f %.4f %.4f)\n",
                (void *)caller, self, (int)corrected,
                endpoint[0], endpoint[1], endpoint[2], actual[0], actual[1], actual[2]);
        int frame = CurrentClientFrame();
        AcquireSRWLockExclusive(&s_lock);
        Copy3(s_laserRawEndpoint, endpoint);
        Copy3(s_laserEndpoint, actual);
        s_laserObject = self;
        s_laserFollow = *(uint32_t *)((uint8_t *)self + 0x3c8);
        s_laserOrigin = *(uint32_t *)((uint8_t *)self + 0x3cc);
        s_laserExtra = *(uint32_t *)((uint8_t *)self + 0x3d8);
        s_laserOther = *(uint32_t *)((uint8_t *)self + 0x3d4);
        s_laserAttach = *(int *)((uint8_t *)self + 0x3d0);
        Copy3(s_laserPersistent, (const float *)((uint8_t *)self + 0x25c));
        s_laserEndpointFrame = frame;
        s_laserEndpointMs = NowMs();
        s_laserEndpointValid = true;
        unsigned long long serial = ++s_laserEndpointSerial;
        bool log = hl2vru_aim_diag.GetBool() && s_setterLogCount++ < 16;
        uint32_t follow = s_laserFollow, origin = s_laserOrigin;
        uint32_t extra = s_laserExtra, other = s_laserOther;
        int attach = s_laserAttach;
        float value[3];
        Copy3(value, actual);
        ReleaseSRWLockExclusive(&s_lock);
        if (log)
            LOG("laser endpoint: self=%p caller=%p frame=%d serial=%llu handles=%08x/%08x/%08x/%08x/%d value=(%.4f %.4f %.4f)\n",
                self, (void *)caller, frame, serial, follow, origin, extra, other, attach,
                value[0], value[1], value[2]);
    }
    __finally
    {
        HookActivity::Leave();
    }
}

static void __cdecl Det_TraceLine(const float *start, const float *end, unsigned int mask,
    void *ignore, int collisionGroup, void *trace)
{
    HookActivity::Enter();
    __try
    {
        uintptr_t caller = (uintptr_t)_ReturnAddress();
 if (caller != (uintptr_t)s_crosshairTraceCall + 5)
        {
            s_origTraceLine(start, end, mask, ignore, collisionGroup, trace);
            return;
        }

        float alignedEnd[3] = { 0, 0, 0 };
        uint32_t follow = 0xffffffff, origin = 0xffffffff, ignoreHandle = 0xffffffff;
        const char *ignoreName = "-", *followName = "-", *originName = "-";
        int endpointFrame = -1;
        unsigned long long endpointSerial = 0;
        double endpointMs = 0;
        bool candidate = false;
        int frame = CurrentClientFrame();
        if (hl2vru_aim_align.GetBool() && mask == 0x46004003 && frame >= 0)
        {
            AcquireSRWLockExclusive(&s_lock);
            if (s_laserEndpointValid && s_laserEndpointFrame == frame)
            {
                Copy3(alignedEnd, s_laserRawEndpoint);
                follow = s_laserFollow;
                origin = s_laserOrigin;
                endpointFrame = s_laserEndpointFrame;
                endpointSerial = s_laserEndpointSerial;
                endpointMs = s_laserEndpointMs;
                candidate = isfinite(alignedEnd[0]) && isfinite(alignedEnd[1]) && isfinite(alignedEnd[2]);
            }
            follow = s_laserFollow;
            origin = s_laserOrigin;
            ReleaseSRWLockExclusive(&s_lock);
        }
        bool matchesLaserEntity = LaserMatchesIgnore(ignore, follow, origin, ignoreHandle,
            ignoreName, followName, originName);
        bool applied = candidate && matchesLaserEntity;
        s_origTraceLine(start, applied ? alignedEnd : end, mask, ignore, collisionGroup, trace);

        AcquireSRWLockExclusive(&s_lock);
        CaptureTrace(s_reticle, start, end, trace);
        if (applied)
        {
            Copy3((float *)((uint8_t *)trace + 12), alignedEnd);
            *(float *)((uint8_t *)trace + 44) = 1.0f;
            s_alignCount++;
        }
        bool haveLaser = s_laser.serial != 0;
        float laserStart[3], laserEnd[3], reticleEnd[3], aimOrigin[3], aimDir[3], inputOrigin[3], inputDir[3], laserPersistent[3];
        Copy3(laserStart, s_laser.start); Copy3(laserEnd, s_laser.end); Copy3(reticleEnd, s_reticle.end);
        Copy3(aimOrigin, s_aimOrigin); Copy3(aimDir, s_aimDir);
        Copy3(inputOrigin, s_inputOrigin); Copy3(inputDir, s_inputDir);
        Copy3(laserPersistent, s_laserPersistent);
        uint32_t laserFollow = s_laserFollow, laserOrigin = s_laserOrigin;
        uint32_t laserExtra = s_laserExtra, laserOther = s_laserOther;
        int laserAttach = s_laserAttach;
        float reticleFraction = s_reticle.fraction, laserFraction = s_laser.fraction;
        double now = NowMs();
        double age = endpointSerial ? now - endpointMs : -1.0;
        unsigned long long serial = s_overrideSerial;
        unsigned long long laserUpdate = s_laserUpdateSerial;
        unsigned long long laserTrace = s_laserTraceSerial;
        unsigned long long alignCount = s_alignCount;
        bool log = hl2vru_aim_diag.GetBool() && now - s_lastLogMs >= 100.0;
        if (log)
            s_lastLogMs = now;
        ReleaseSRWLockExclusive(&s_lock);
        if (log)
        {
            float laserDir[3] = { laserEnd[0] - laserStart[0], laserEnd[1] - laserStart[1], laserEnd[2] - laserStart[2] };
            LOG("aim: call=%llu laser=%d endpoint=%llu/%d age=%.2fms align=%d/%llu ignore=%08x handles=%08x/%08x/%08x/%08x/%d classes=%s/%s/%s angle=%.3fdeg input=(%.4f %.4f %.4f) aim=(%.4f %.4f %.4f) laserDir=(%.4f %.4f %.4f) aimOrigin=(%.3f %.3f %.3f) laserStart=(%.3f %.3f %.3f) reticleEnd=(%.3f %.3f %.3f) alignedEnd=(%.3f %.3f %.3f) laserEnd=(%.3f %.3f %.3f) persistent=(%.3f %.3f %.3f) frac=%.4f/%.4f\n",
                serial, (int)haveLaser, endpointSerial, endpointFrame, age, (int)applied, alignCount, ignoreHandle,
                laserFollow, laserOrigin, laserExtra, laserOther, laserAttach,
                ignoreName, followName, originName, haveLaser ? RayAngle(aimDir, laserDir) : -1.0f,
                inputOrigin[0], inputOrigin[1], inputOrigin[2],
                inputDir[0], inputDir[1], inputDir[2],
                aimDir[0], aimDir[1], aimDir[2],
                laserDir[0], laserDir[1], laserDir[2],
                aimOrigin[0], aimOrigin[1], aimOrigin[2],
                laserStart[0], laserStart[1], laserStart[2],
                reticleEnd[0], reticleEnd[1], reticleEnd[2],
                alignedEnd[0], alignedEnd[1], alignedEnd[2],
                laserEnd[0], laserEnd[1], laserEnd[2],
                laserPersistent[0], laserPersistent[1], laserPersistent[2],
                reticleFraction, laserFraction);
            if (s_traceLogCount++ < 12)
                LOG("aim trace: caller=%p mask=%08x ignore=%p group=%d trace=%p start=(%.4f %.4f %.4f) end=(%.4f %.4f %.4f) hit=(%.4f %.4f %.4f) fraction=%.6f override=%llu laserUpdate=%llu laserTrace=%llu\n",
                    (void *)caller, mask, ignore, collisionGroup, trace,
                    start[0], start[1], start[2], end[0], end[1], end[2],
                    reticleEnd[0], reticleEnd[1], reticleEnd[2], reticleFraction,
                    serial, laserUpdate, laserTrace);
        }
    }
    __finally
    {
        HookActivity::Leave();
    }
}

void AimDetours::EngineTrace(void *self, void *ray, unsigned int mask,
    void *filter, void *trace)
{
    HookActivity::Enter();
    __try
    {
        s_origEngineTrace(self, ray, mask, filter, trace);
        uintptr_t caller = (uintptr_t)_ReturnAddress();
        if (s_laserUpdate && caller >= (uintptr_t)s_laserUpdate && caller < (uintptr_t)s_laserUpdate + 0x500)
        {
            const float *start = (const float *)ray;
            const float *delta = (const float *)((const uint8_t *)ray + 12);
            float rayEnd[3] = { start[0] + delta[0], start[1] + delta[1], start[2] + delta[2] };
            float adjusted[3];
            if (s_laserObject && Sight_AdjustEndpoint(s_laserObject, rayEnd, adjusted, 0))
            {
                Copy3((float *)((uint8_t *)trace + 12), adjusted);
                *(float *)((uint8_t *)trace + 44) = 1.0f;
                Copy3(rayEnd, adjusted);
            }
            AcquireSRWLockExclusive(&s_lock);
            CaptureTrace(s_laser, start, rayEnd, trace);
            s_laserTraceSerial = s_laserUpdateSerial + 1;
            float hit[3] = { s_laser.end[0], s_laser.end[1], s_laser.end[2] };
            float fraction = s_laser.fraction;
            unsigned long long updateSerial = s_laserUpdateSerial;
            ReleaseSRWLockExclusive(&s_lock);
            if (hl2vru_aim_diag.GetBool() && s_traceLogCount++ < 12)
                LOG("laser trace: caller=%p mask=%08x filter=%p trace=%p start=(%.4f %.4f %.4f) delta=(%.4f %.4f %.4f) hit=(%.4f %.4f %.4f) fraction=%.6f update=%llu\n",
                    (void *)caller, mask, filter, trace,
                    start[0], start[1], start[2], delta[0], delta[1], delta[2],
                    hit[0], hit[1], hit[2], fraction,
                    updateSerial);
        }
    }
    __finally
    {
        HookActivity::Leave();
    }
}

void AimDetours::LaserUpdate(void *self)
{
    HookActivity::Enter();
    __try
    {
        s_origLaserUpdate(self);
 {
 float *crossEnd = (float *)((uint8_t *)self + 0x25c);
 float fixed[3];
 bool crossFixed = Sight_AdjustEndpoint(self, crossEnd, fixed, 0);
 if (crossFixed)
 {
 crossEnd[0] = fixed[0];
 crossEnd[1] = fixed[1];
 crossEnd[2] = fixed[2];
 }
 }
        AcquireSRWLockExclusive(&s_lock);
        s_laserObject = self;
        s_laserFollow = *(uint32_t *)((uint8_t *)self + 0x3c8);
        s_laserOrigin = *(uint32_t *)((uint8_t *)self + 0x3cc);
        s_laserExtra = *(uint32_t *)((uint8_t *)self + 0x3d8);
        s_laserOther = *(uint32_t *)((uint8_t *)self + 0x3d4);
        s_laserAttach = *(int *)((uint8_t *)self + 0x3d0);
        Copy3(s_laserPersistent, (const float *)((const uint8_t *)self + 0x25c));
        s_laserUpdateSerial++;
        bool log = hl2vru_aim_diag.GetBool() &&
            (s_updateLogCount++ < 4 || s_laserFollow != s_logLaserFollow ||
                s_laserOrigin != s_logLaserOrigin || s_laserAttach != s_logLaserAttach);
        unsigned long long updateSerial = s_laserUpdateSerial;
        unsigned long long traceSerial = s_laserTraceSerial;
        uint32_t follow = s_laserFollow, origin = s_laserOrigin;
        uint32_t extra = s_laserExtra, other = s_laserOther;
        int attach = s_laserAttach;
        float persistent[3];
        Copy3(persistent, s_laserPersistent);
        ReleaseSRWLockExclusive(&s_lock);
        if (log)
        {
            s_logLaserFollow = follow;
            s_logLaserOrigin = origin;
            s_logLaserAttach = attach;
            auto *originEntity = EntityFromHandle(origin);
            auto *followEntity = EntityFromHandle(follow);
            LOG("laser update: self=%p follow=%08x origin=%08x extra=%08x other=%08x attach=%d endpoint=(%.4f %.4f %.4f) update=%llu trace=%llu\n",
                self, follow, origin, extra, other, attach, persistent[0], persistent[1], persistent[2],
                updateSerial, traceSerial);
            float muzzle[12] = {}, active[12] = {}, muzzleAngles[3] = {}, activeAngles[3] = {};
            void *muzzleFn = nullptr, *activeFn = nullptr;
            bool haveMuzzle = false, haveActive = false;
            if (originEntity)
            {
                haveMuzzle = SafeAttachment(originEntity, 0, muzzle, muzzleAngles, &muzzleFn);
                haveActive = SafeAttachment(originEntity, attach, active, activeAngles, &activeFn);
            }
            LOG("laser attachment: class=%s attach=%d have=%d/%d fn=%p/%p muzzle=(%.4f %.4f %.4f) active=(%.4f %.4f %.4f) delta=(%.4f %.4f %.4f) angles=(%.2f %.2f %.2f)/(%.2f %.2f %.2f)\n",
                EntityClassName(originEntity), attach, (int)haveMuzzle, (int)haveActive, muzzleFn, activeFn,
                muzzle[0], muzzle[1], muzzle[2], active[0], active[1], active[2],
                active[0] - muzzle[0], active[1] - muzzle[1], active[2] - muzzle[2],
                muzzleAngles[0], muzzleAngles[1], muzzleAngles[2],
                activeAngles[0], activeAngles[1], activeAngles[2]);
        }
    }
    __finally
    {
        HookActivity::Leave();
    }
}

static const char *SIG_OVERRIDE =
    "55 8B EC A1 ?? ?? ?? ?? 83 78 30 00 75 06 32 C0 5D C2 08 00 "
    "F3 0F 10 81 88 01 00 00 F3 0F 10 89 98 01 00 00 F3 0F 10 91 A8 01 00 00 "
    "8B 45 08 F3 0F 11 00 F3 0F 11 48 04 F3 0F 11 50 08 8B 45 0C "
    "F3 0F 10 81 7C 01 00 00 F3 0F 10 89 8C 01 00 00 F3 0F 10 91 9C 01 00 00 "
    "F3 0F 11 00 F3 0F 11 48 04 F3 0F 11 50 08 B0 01 5D C2 08 00";

static const char *SIG_CROSSHAIR_DRAW =
    "55 8B EC 81 EC BC 00 00 00 A1 ?? ?? ?? ?? 33 C5 89 45 FC 8B 45 0C 53 56 "
    "89 85 5C FF FF FF 8B 45 10 57 8B 7D 08 89 85 58 FF FF FF E8 ?? ?? ?? ?? "
    "8B 08 89 8D 7C FF FF FF 8B 48 04 8B 40 08 89 4D 80 89 45 84 E8 ?? ?? ?? ?? "
    "8D 95 60 FF FF FF 52";

static const char *SIG_LASER_UPDATE =
    "53 8B DC 83 EC 08 83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 "
    "8B EC 81 EC E8 00 00 00 A1 ?? ?? ?? ?? 33 C5 89 45 FC "
    "A1 ?? ?? ?? ?? 56 8B F1 57 8B 96 CC 03 00 00 83 FA FF "
    "0F 84 ?? ?? ?? ?? 8B CA C1 EA 0C 81 E1 FF 0F 00 00 "
    "03 C9 39 54 C8 08 0F 85 ?? ?? ?? ?? 83 7C C8 04 00 "
    "0F 84 ?? ?? ?? ?? 8B 96 CC 03 00 00 83 FA FF 74 19 "
    "8B CA C1 EA 0C 81 E1 FF 0F 00 00 03 C9 39 54 C8 08 75 06 "
    "8B 4C C8 04 EB 02 33 C9 8B 41 04 8D 95 20 FF FF FF "
    "83 C1 04 52 8D 95 44 FF FF FF 52 FF B6 D0 03 00 00";

static const char *SIG_LASER_SET =
    "55 8B EC 56 57 8B F1 E8 ?? ?? ?? ?? 8B 7D 08 F3";
static const char *SIG_LASER_SET_CALL1 =
    "E8 ?? ?? ?? ?? 8B 96 D8 03 00 00 8D 8E D8 03 00";
static const char *SIG_LASER_SET_CALL2 =
    "E8 ?? ?? ?? ?? 8B 96 D4 03 00 00 8D 8E D4 03 00";
static const char *SIG_CROSSHAIR_TRACE_CALL =
    "E8 ?? ?? ?? ?? 8D 45 94 C7 45 94 00 00 00 00 50";
static const char *SIG_GLOBALS_READ =
    "F3 0F 10 89 B8 01 00 00 0F 2F 0D ?? ?? ?? ?? 76 ?? "
    "A1 ?? ?? ?? ?? F3 0F 10 40 0C";

static bool RelativeCallReaches(uint8_t *call, uint8_t *target)
{
    return call && target && call[0] == 0xE8 &&
        call + 5 + *(const int32_t *)(call + 1) == target;
}

static uint8_t *FindCrosshairTrace(uint8_t *draw)
{
    for (int i = 0x120; i < 0x280; i++)
    {
        if (draw[i] != 0xE8)
            continue;
        uint8_t *target = draw + i + 5 + *(int32_t *)(draw + i + 1);
        if (!memcmp(target, "\x53\x8B\xDC\x83\xEC\x08\x83\xE4\xF0\x83\xC4\x04", 12))
            return target;
    }
    return nullptr;
}

static void *FindLaserEngineTrace(uint8_t *fn)
{
    for (int i = 0x180; i < 0x360; i++)
    {
        if (fn[i] != 0x8B || fn[i + 1] != 0x0D)
            continue;
        bool hasCall = false;
        for (int j = i + 6; j < i + 40; j++)
            if (fn[j] == 0xFF && fn[j + 1] == 0x50 && fn[j + 2] == 0x10)
                hasCall = true;
        if (!hasCall)
            continue;
        void *engine = *(void **)(fn + i + 2);
        if (!engine)
            continue;
        __try
        {
            return (*(void ***)engine)[4];
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }
    return nullptr;
}

void Aim_Reset()
{
    AcquireSRWLockExclusive(&s_lock);
    s_laser = {};
    s_reticle = {};
    s_inputOrigin[0] = s_inputOrigin[1] = s_inputOrigin[2] = 0.0f;
    s_inputDir[0] = s_inputDir[1] = s_inputDir[2] = 0.0f;
    s_aimOrigin[0] = s_aimOrigin[1] = s_aimOrigin[2] = 0.0f;
    s_aimDir[0] = s_aimDir[1] = s_aimDir[2] = 0.0f;
    s_laserPersistent[0] = s_laserPersistent[1] = s_laserPersistent[2] = 0.0f;
    s_laserEndpoint[0] = s_laserEndpoint[1] = s_laserEndpoint[2] = 0.0f;
    s_laserRawEndpoint[0] = s_laserRawEndpoint[1] = s_laserRawEndpoint[2] = 0.0f;
    s_laserEndpointMs = 0;
    s_laserEndpointFrame = -1;
    s_laserEndpointValid = false;
    s_laserObject = nullptr;
    s_laserFollow = s_laserOrigin = s_laserExtra = s_laserOther = 0xffffffff;
    s_laserAttach = 0;
    s_logLaserFollow = s_logLaserOrigin = 0xffffffff;
    s_logLaserAttach = -1;
    s_laserTraceSerial = 0;
    s_lastLogMs = 0;
    ReleaseSRWLockExclusive(&s_lock);
}

bool Aim_Install(const ModuleInfo &client, CreateInterfaceFn engineFactory)
{
    QueryPerformanceFrequency(&s_qpf);
    InitializeSRWLock(&s_lock);
    uint8_t *overrideFn = FindUnique(client, SIG_OVERRIDE);
    s_crosshairDraw = FindUnique(client, SIG_CROSSHAIR_DRAW);
    s_laserUpdate = FindUnique(client, SIG_LASER_UPDATE);
    s_laserSet = FindUnique(client, SIG_LASER_SET);
    s_laserSetCall1 = FindUnique(client, SIG_LASER_SET_CALL1);
    s_laserSetCall2 = FindUnique(client, SIG_LASER_SET_CALL2);
    s_crosshairTraceCall = FindUnique(client, SIG_CROSSHAIR_TRACE_CALL);
    uint8_t *globalsRead = FindUnique(client, SIG_GLOBALS_READ);
    uint8_t *traceLine = s_crosshairDraw ? FindCrosshairTrace(s_crosshairDraw) : nullptr;
       void *engineTrace = s_laserUpdate ? FindLaserEngineTrace(s_laserUpdate) : nullptr;
    if (!engineTrace && engineFactory)
    {
        auto *traceInterface = (IEngineTrace *)engineFactory(INTERFACEVERSION_ENGINETRACE_CLIENT, nullptr);
        if (traceInterface)
            engineTrace = (*(void ***)traceInterface)[4];
    }
    LOG("aim diagnostics: draw=%p override=%p trace=%p traceCall=%p laser=%p setter=%p setterCalls=%p/%p globals=%p engineTrace=%p\n",
        s_crosshairDraw, overrideFn, traceLine, s_crosshairTraceCall, s_laserUpdate, s_laserSet,
        s_laserSetCall1, s_laserSetCall2, globalsRead ? *(void **)(globalsRead + 18) : nullptr, engineTrace);
    if (!overrideFn || !s_crosshairDraw || !traceLine || !s_crosshairTraceCall ||
        !s_laserUpdate || !s_laserSet || !s_laserSetCall1 || !s_laserSetCall2 ||
        !globalsRead || !engineTrace)
        return false;
    if (!RelativeCallReaches(s_laserSetCall1, s_laserSet) ||
        !RelativeCallReaches(s_laserSetCall2, s_laserSet) ||
        !RelativeCallReaches(s_crosshairTraceCall, traceLine))
    {
        LOGW("aim diagnostics: verified call target mismatch\n");
        return false;
    }
    s_globalsPointer = *(const uintptr_t *)(globalsRead + 18);
    if (!s_globalsPointer)
        return false;
    bool a = Hook_Create(overrideFn, (void *)AimDetours::Override, (void **)&s_origOverride, "HUD aim override");
    bool b = Hook_Create(traceLine, (void *)Det_TraceLine, (void **)&s_origTraceLine, "HUD aim trace");
    bool c = Hook_Create(engineTrace, (void *)AimDetours::EngineTrace, (void **)&s_origEngineTrace, "laser trace");
    bool d = Hook_Create(s_laserUpdate, (void *)AimDetours::LaserUpdate, (void **)&s_origLaserUpdate, "laser update");
    bool e = Hook_Create(s_laserSet, (void *)AimDetours::LaserSet, (void **)&s_origLaserSet, "laser endpoint");
       return a && b && c && d && e;
}

#else

// Release builds: aim diagnostics are compiled out. Aim_Install is only called
// from addon.cpp under HL2VRU_DIAG; this no-op stub keeps release hook counts
// (and per-frame cost) at zero.
bool Aim_Install(const ModuleInfo &, CreateInterfaceFn) { return true; }
void Aim_Reset() {}

#endif
