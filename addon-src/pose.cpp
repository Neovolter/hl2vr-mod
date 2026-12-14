// HL2VRU weapon pose features, re-implemented on top of the current HL2VR:
//   - Weapon Weight Simulation      (HL2VRU 0.0.7 client FUN_1022ca30/1022cf10, server FUN_10434650/10434b30)
//   - Virtual Stock + smooth 1H/2H transition + RPG two-handed grip (client FUN_1022bd80/1022c480)
//   - Per-weapon hand offsets (wofs)
// The original HL2VR pose function is still called to do the grip maths; we only change its inputs
// (aim direction / roll) and post-process its outputs exactly like HL2VRU did.
#include "common.h"
#include <windows.h>
#include <string.h>

// ---------------------------------------------------------------- cvars (same names/defaults as HL2VRU)
#define CVF (FCVAR_ARCHIVE)
static ConVar hlvr_weight_enabled("hlvr_weight_enabled", "1", CVF, "Enable weapon weight simulation");
static ConVar hlvr_weight_accmult("hlvr_weight_accmult", "150.0", CVF);
static ConVar hlvr_weight_blend_ang("hlvr_weight_blend_ang", "0.09", CVF);
static ConVar hlvr_weight_blend_pos("hlvr_weight_blend_pos", "0.16", CVF);
static ConVar hlvr_weight_boundaryradius("hlvr_weight_boundaryradius", "40.0", CVF);
static ConVar hlvr_weight_maxacc("hlvr_weight_maxacc", "50.0", CVF);
static ConVar hlvr_weight_maxvel("hlvr_weight_maxvel", "500.0", CVF);
static ConVar hlvr_weight_minvel("hlvr_weight_minvel", "0.0", CVF);
static ConVar hlvr_weight_mult("hlvr_weight_mult", "5.175", CVF);
static ConVar hlvr_weight_turn_speed("hlvr_weight_turn_speed", "130.0", CVF);
static ConVar hlvr_weight_veldampen("hlvr_weight_veldampen", "100.0", CVF);

static ConVar hlvr_virtualstock_strength("hlvr_virtualstock_strength", "0.85", CVF, "Virtual stock: blending strength (0 = off)");
static ConVar hlvr_virtualstock_offset_fwd("hlvr_virtualstock_offset_fwd", "-5.0", CVF);
static ConVar hlvr_virtualstock_offset_right("hlvr_virtualstock_offset_right", "2.0", CVF);
static ConVar hlvr_virtualstock_offset_up("hlvr_virtualstock_offset_up", "-6.0", CVF);
static ConVar hlvr_virtualstock_max_shoulder_dist("hlvr_virtualstock_max_shoulder_dist", "16.0", CVF);
static ConVar hlvr_virtualstock_lock_roll("hlvr_virtualstock_lock_roll", "0", CVF);

static ConVar hl2vru_pose_enable("hl2vru_pose_enable", "1", FCVAR_NONE, "Master switch for the HL2VRU weapon pose features");
ConVar hl2vru_debug("hl2vru_debug", "0", FCVAR_NONE, "Print HL2VRU add-on diagnostics");
static ConVar hl2vru_weapon_offsets("hl2vru_weapon_offsets", "1", CVF, "Apply HL2VRU per-weapon hand offsets");
static ConVar hl2vru_weight_realtime_dt("hl2vru_weight_realtime_dt", "1", CVF,
    "Client weapon pose: integrate weight and blends using measured frame time");

// ---------------------------------------------------------------- state
struct WeightState
{
    void *hand = nullptr;
    void *weapon = nullptr;
    float pos[3], vel[3], acc[3], ang[3];
    double lastTime = 0;
    bool valid = false;
};

typedef void(__fastcall *PoseFn)(void *hand, void *edx, void *weapon, float *org, float *ang, float *off, float *outPos, float *outAng);
typedef void(__fastcall *HandUpdCl)(void *, void *, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef void(__fastcall *HandUpdSv)(void *, void *, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef void *(__fastcall *VecOutFn)(void *, void *, float *out);
typedef float *(__fastcall *PtrFn)(void *, void *);
typedef const char *(__fastcall *ClassnameFn)(void *, void *);

struct Ctx
{
    const char *name;
    bool server;
    PoseFn orig = nullptr;
    int handIdxOff = 0, twoHOff = 0, twoHHandleOff = 0;
    void *hmdPosFn = nullptr, *hmdAngFn = nullptr;
    int hmdPosIdx = -2, hmdAngIdx = -2;
    void *curHand = nullptr;
    void *idWeapon = nullptr;
    const char *idClassname = nullptr;
    int id = -1;
    float twoHandBlend = 0, shoulderBlend = 0;
    float lastDir[3] = { 1, 0, 0 };
    WeightState st[4];
    SRWLOCK lock = SRWLOCK_INIT;
    bool broken = false;
    double lastDebug = 0;
};

int g_svHmdPosIdx = -1, g_svHmdAngIdx = -1;
void SvHands_Register(void *hand);

class PoseLock
{
    SRWLOCK *m_lock;
public:
    explicit PoseLock(SRWLOCK &lock) : m_lock(&lock) { AcquireSRWLockExclusive(m_lock); }
    ~PoseLock() { ReleaseSRWLockExclusive(m_lock); }
    PoseLock(const PoseLock &) = delete;
    PoseLock &operator=(const PoseLock &) = delete;
};

static Ctx s_cl = { "client", false };
static Ctx s_sv = { "server", true };
static HandUpdCl s_origHandCl = nullptr;
static HandUpdSv s_origHandSv = nullptr;
static ClassnameFn s_clGetClassname = nullptr;
static LARGE_INTEGER s_qpf;

// One QPC sample per frame. PoseImpl runs ~4x/frame (2 hands x client+server);
// calling QueryPerformanceCounter inside every call is a redundant OS call in
// the hottest path. Addon_GameFrame calls Pose_BeginFrame() once per frame;
// if it has not run yet (e.g. pose called before the first frame), fall back
// to a direct read so timing is never stale.
static double s_frameNow = 0.0;
static bool s_frameNowValid = false;

void Pose_BeginFrame()
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    s_frameNow = (double)c.QuadPart / (double)s_qpf.QuadPart;
    s_frameNowValid = true;
}

static double Now()
{
    if (s_frameNowValid)
        return s_frameNow;
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)s_qpf.QuadPart;
}

// Per-frame shoulder cache. The HMD pose is identical for the left and right
// hand within a frame, but Shoulder() was called once per hand (2x/frame),
// re-running both HMD vfuncs + AngleVectors + 3 cvar reads for the second hand.
static V3 s_shoulderCache[2][2];      // [ctx: 0=client,1=server][side: 0=left,1=right]
static bool s_shoulderValid[2][2] = {};
static double s_shoulderFrame = -1.0;

void Pose_Reset()
{
    Ctx *all[2] = { &s_cl, &s_sv };
    for (int i = 0; i < 2; i++)
    {
        PoseLock guard(all[i]->lock);
        for (int k = 0; k < 4; k++)
        {
            WeightState &s = all[i]->st[k];
            s.hand = nullptr;
            s.weapon = nullptr;
            s.valid = false;
            s.lastTime = 0;
        }
        all[i]->idWeapon = nullptr;
        all[i]->idClassname = nullptr;
        all[i]->id = -1;
        all[i]->twoHandBlend = all[i]->shoulderBlend = 0;
        all[i]->lastDir[0] = 1;
        all[i]->lastDir[1] = all[i]->lastDir[2] = 0;
    }
    s_shoulderFrame = -1.0;
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b)
            s_shoulderValid[a][b] = false;
}

// ---------------------------------------------------------------- helpers
static const char *WeaponClassname(Ctx &c, void *w)
{
    if (c.server)
        return *(const char **)((uint8_t *)w + 0x5c); // CBaseEntity::m_iClassname
    return s_clGetClassname ? s_clGetClassname(w, nullptr) : nullptr;
}

static void *Player(Ctx &c) { return c.server ? GetServerPlayer() : GetClientLocalPlayer(); }

static int WeaponId(Ctx &c, void *weapon)
{
    const char *cls = WeaponClassname(c, weapon);
    if (c.idWeapon != weapon || c.idClassname != cls || !cls)
    {
        c.idWeapon = weapon;
        c.idClassname = cls;
        c.id = Wofs_IdFromClassname(cls);
    }
    return c.id;
}

// HL2VRU shoulder estimate: HMD pos + fwd*f + right*(+-r) + up*u
static bool Shoulder(Ctx &c, bool left, V3 &out)
{
    void *pl = Player(c);
    if (!pl || !c.hmdPosFn || !c.hmdAngFn)
        return false;
    void **vt = *(void ***)pl;
    if (c.hmdPosIdx == -2)
    {
        c.hmdPosIdx = VtableIndexOf(vt, c.hmdPosFn, 600);
        c.hmdAngIdx = VtableIndexOf(vt, c.hmdAngFn, 600);
        LOG("%s: HMD vfuncs at %d/%d\n", c.name, c.hmdPosIdx, c.hmdAngIdx);
        if (c.server) { g_svHmdPosIdx = c.hmdPosIdx; g_svHmdAngIdx = c.hmdAngIdx; }
    }
    if (c.hmdPosIdx < 0 || c.hmdAngIdx < 0 || vt[c.hmdPosIdx] != c.hmdPosFn || vt[c.hmdAngIdx] != c.hmdAngFn)
        return false;
    float pos[3];
    ((VecOutFn)c.hmdPosFn)(pl, nullptr, pos);
    const float *ang = ((PtrFn)c.hmdAngFn)(pl, nullptr);
    V3 f, r, u;
    AngleVectors(ang, &f, &r, &u);
    float rs = hlvr_virtualstock_offset_right.GetFloat();
    if (left) rs = -rs;
    out = LoadV(pos) + f * hlvr_virtualstock_offset_fwd.GetFloat() + r * rs + u * hlvr_virtualstock_offset_up.GetFloat();
    return true;
}

static bool ShoulderCached(Ctx &c, bool left, V3 &out, double now)
{
    const int ci = c.server ? 1 : 0;
    const int si = left ? 0 : 1;
    if (s_shoulderFrame != now || !s_shoulderValid[ci][si])
    {
        V3 fresh;
        if (!Shoulder(c, left, fresh))
        {
            s_shoulderValid[ci][si] = false;
            return false;
        }
        s_shoulderCache[ci][si] = fresh;
        s_shoulderValid[ci][si] = true;
        s_shoulderFrame = now;
    }
    out = s_shoulderCache[ci][si];
    return true;
}

void Pose_ResolveSvHmd()
{
    if (g_svHmdPosIdx >= 0 && g_svHmdAngIdx >= 0 &&
        s_sv.hmdPosIdx == g_svHmdPosIdx && s_sv.hmdAngIdx == g_svHmdAngIdx)
        return;
    AcquireSRWLockExclusive(&s_sv.lock);
    bool completed = false;
    __try
    {
        V3 dummy;
        if (g_svHmdPosIdx < 0 && s_sv.hmdPosIdx == -2)
            Shoulder(s_sv, false, dummy);
        completed = true;
    }
    __finally
    {
        if (!completed)
            s_sv.broken = true;
        ReleaseSRWLockExclusive(&s_sv.lock);
    }
}

// Stable scalar mass model.  Every axis uses the same time constant, so a weapon
// feels equally heavy when moved left, right, up, down, forward or back.  The lag
// is proportional to the speed of the hand, so slow aiming stays comfortable and
// fast swings show the weapon's inertia.
struct WeightParams
{
    float mass, tau, tauAng;
};

static WeightParams WeightParamsFor(const WofsEntry &e, bool twoH)
{
    float strength = Clamp(hlvr_weight_mult.GetFloat() / 5.175f, 0.0f, 2.0f);
    float mass = Clamp(e.wm * strength, 0.25f, 8.0f);
    if (twoH)
        mass *= Clamp(e.wm2h, 0.25f, 2.0f);

    float posScale = Clamp(hlvr_weight_blend_pos.GetFloat() / 0.16f, 0.0f, 4.0f);
    float angScale = Clamp(hlvr_weight_blend_ang.GetFloat() / 0.09f, 0.0f, 4.0f);
    WeightParams p;
    p.mass = mass;
    p.tau = posScale <= 0.0f ? 0.0f : Clamp(0.025f * mass * posScale, 0.004f, 0.20f);
    p.tauAng = angScale <= 0.0f ? 0.0f : Clamp(0.030f * mass * Clamp(e.wmts, 0.25f, 3.0f) * angScale, 0.004f, 0.24f);
    return p;
}

static void WeightPhysics(const WeightParams &p, float dt, const float *target, const float *targetAng, WeightState &s)
{
    if (dt <= 0.0f)
        return;

    V3 cur = LoadV(s.pos);
    V3 d = LoadV(target) - cur;
    float dist = Len(d);
    // Only clamp truly abnormal jumps (teleports / level changes); normal swings
    // are never limited by this, so heaviness does not switch on at a threshold.
    if (dist > 96.0f)
    {
        StoreV(s.pos, LoadV(target) - NormEps(d) * 96.0f);
        StoreV(s.vel, v3(0, 0, 0));
    }
    else if (p.tau > 0.0f)
    {
        float alpha = 1.0f - expf(-dt / p.tau);
        StoreV(s.pos, cur + d * alpha);
        StoreV(s.vel, d * (alpha / dt));
    }
    else
    {
        StoreV(s.pos, LoadV(target));
        StoreV(s.vel, v3(0, 0, 0));
    }
    StoreV(s.acc, v3(0, 0, 0));

    if (p.tauAng > 0.0f)
    {
        Q4 q1, q2, q;
        AngleQuaternion(s.ang, q1);
        AngleQuaternion(targetAng, q2);
        QuaternionSlerp(q1, q2, 1.0f - expf(-dt / p.tauAng), q);
        QuaternionAngles(q, s.ang);
    }
    else
    {
        StoreV(s.ang, LoadV(targetAng));
    }
}

static WeightState &StateFor(Ctx &c, void *hand)
{
    for (auto &s : c.st)
        if (s.hand == hand) return s;
    for (auto &s : c.st)
        if (!s.hand) { s.hand = hand; s.valid = false; return s; }
    c.st[0].hand = hand; c.st[0].valid = false;
    return c.st[0];
}

// Apply the original .357 punch to the visible client-side weapon pose.
// Source pitch is positive downward, so a positive recoil pitch lowers the
// pitch value and raises the muzzle. The lag state is intentionally left
// untouched, so weight simulation does not smooth away the impulse.
static void Apply357PoseRecoil(Ctx &c, int id, float *outAng)
{
    if (c.server || id != 1 || Recoil_CurrentWeapon() != id)
        return;
    float pitch = 0.0f, yaw = 0.0f;
    Recoil_CurrentAngles(pitch, yaw);
    if (fabsf(pitch) < 0.001f && fabsf(yaw) < 0.001f)
        return;
    float ang[3];
    StoreV(ang, LoadV(outAng));
    ang[0] -= pitch;
    ang[1] += yaw;
    StoreV(outAng, LoadV(ang));
}

// ---------------------------------------------------------------- main pose hook body
static void PoseImpl(Ctx &c, void *hand, void *w, float *org, float *ang, float *off, float *outPos, float *outAng)
{
    uint8_t *wb = (uint8_t *)w;
    int handIdx = *(int *)((uint8_t *)hand + c.handIdxOff);
    bool left = (handIdx == 0);
    bool twoHFlag = wb[c.twoHOff] != 0;
    bool twoH = twoHFlag && *(int *)(wb + c.twoHHandleOff) != 0;
    int id = WeaponId(c, w);
    WofsEntry e = Wofs_Get(id);

    WeightState &s = StateFor(c, hand);
    double now = Now();
    float dt = Clamp(GetServerFrameTime(), 0.0f, 0.1f);
    if (!c.server && hl2vru_weight_realtime_dt.GetBool() && s.valid && s.weapon == w && s.lastTime > 0.0)
        dt = Clamp((float)(now - s.lastTime), 0.0f, 0.1f);

    // ---- virtual stock / two-hand transition (HL2VRU lambda FUN_1022bd80 + FUN_1022c1b0)
    V3 shoulder;
    if (!ShoulderCached(c, left, shoulder, now))
        shoulder = LoadV(org);
    V3 fwd;
    AngleVectors(ang, &fwd, nullptr, nullptr);
    V3 fwdN = NormEps(fwd);
    float dt6 = dt * 6.0f;
    if (Len(shoulder - LoadV(org)) <= hlvr_virtualstock_max_shoulder_dist.GetFloat())
    {
        if (c.shoulderBlend < 1.0f && (c.shoulderBlend += dt6) > 1.0f) c.shoulderBlend = 1.0f;
    }
    else if (c.shoulderBlend > 0.0f && (c.shoulderBlend -= dt6) < 0.0f)
        c.shoulderBlend = 0.0f;

    V3 dir;
    if (!twoH)
    {
        if (c.twoHandBlend > 0.0f && (c.twoHandBlend -= dt6) < 0.0f) c.twoHandBlend = 0.0f;
        dir = fwdN + (LoadV(c.lastDir) - fwdN) * c.twoHandBlend;
    }
    else
    {
        if (c.twoHandBlend < 1.0f && (c.twoHandBlend += dt6) > 1.0f) c.twoHandBlend = 1.0f;
        V3 rpgOff = v3(0, 0, 0);
        if (id == 24) // weapon_rpg: secondary hand rests on top of the launcher, near the muzzle
        {
            V3 f, r, u;
            AngleVectors(ang, &f, &r, &u);
            rpgOff = f * -6.0f + r * 0.0f + u * 10.8f;
        }
        V3 d1 = NormEps(LoadV(off) - rpgOff - LoadV(org));
        V3 d2 = NormEps(LoadV(off) - rpgOff - shoulder);
        float k = hlvr_virtualstock_strength.GetFloat();
        V3 blended = d1 + (d2 - d1) * (k * c.shoulderBlend);
        dir = fwdN + (blended - fwdN) * c.twoHandBlend;
        StoreV(c.lastDir, dir);
    }
    V3 dirN = NormEps(dir);
    float dirAng[3];
    VectorAngles(dirN, dirAng);
    float roll = hlvr_virtualstock_lock_roll.GetBool() ? (1.0f - c.twoHandBlend) * ang[2] : ang[2];

    float angMod[3], offMod[3];
    if (twoH)
    {
        angMod[0] = ang[0]; angMod[1] = ang[1]; angMod[2] = roll;
        StoreV(offMod, LoadV(org) + dirN * 16.0f);
    }
    else
    {
        angMod[0] = dirAng[0]; angMod[1] = dirAng[1]; angMod[2] = roll;
        StoreV(offMod, LoadV(off));
    }
    c.orig(hand, nullptr, w, org, angMod, offMod, outPos, outAng);

    // ---- per-weapon hand offsets (HL2VRU FUN_1022c480 tail)
    if (hl2vru_weapon_offsets.GetBool() && id > 0)
    {
        V3 f, r, u;
        AngleVectors(outAng, &f, &r, &u);
        float rr = e.r, uu = e.u;
        if (left) { rr = -rr; uu = -uu; }
        StoreV(outPos, LoadV(outPos) + f * e.f + r * rr + u * uu);
    }

    // ---- weapon weight simulation
    // The lag state is kept relative to the player origin the game passed into this call (org), not in world
    // space. The target and the lag state therefore always move together: a jump, a step or any other body
    // movement moves the weapon with the camera. Previously the player origin was sampled separately
    // (GetAbsOrigin / server origin), so during a jump it could disagree with the origin the hand pose was
    // built from, pushing the weapon up and letting the lag pull it back.
    float rel[3];
    StoreV(rel, LoadV(outPos) - LoadV(org));
    if (!s.valid || s.weapon != w)
    {
        StoreV(s.pos, LoadV(rel));
        StoreV(s.vel, v3(0, 0, 0));
        StoreV(s.acc, v3(0, 0, 0));
        StoreV(s.ang, LoadV(outAng));
        s.weapon = w;
        s.valid = true;
    }
    s.lastTime = now;
    if (!hlvr_weight_enabled.GetBool())
    {
        StoreV(s.pos, LoadV(rel));
        StoreV(s.vel, v3(0, 0, 0));
        StoreV(s.acc, v3(0, 0, 0));
        StoreV(s.ang, LoadV(outAng));
        Apply357PoseRecoil(c, id, outAng);
        return;
    }
    WeightParams wp = WeightParamsFor(e, twoHFlag);
    WeightPhysics(wp, dt, rel, outAng, s);

#ifdef HL2VRU_DIAG
    const double debugInterval = 0.25;
#else
    const double debugInterval = 2.0;
#endif
    if (hl2vru_debug.GetBool() && now - c.lastDebug > debugInterval)
    {
        c.lastDebug = now;
        LOG("%s pose: weapon=%s id=%d hand=%d 2H=%d dt=%.4f lag=%.2f mass=%.2f tau=%.3f tauAng=%.3f sb=%.2f hb=%.2f\n", c.name,
            WeaponClassname(c, w), id, handIdx, (int)twoH, dt, Len(LoadV(rel) - LoadV(s.pos)), wp.mass, wp.tau, wp.tauAng,
            c.shoulderBlend, c.twoHandBlend);
    }
    StoreV(outPos, LoadV(org) + LoadV(s.pos));
    StoreV(outAng, LoadV(s.ang));
    Apply357PoseRecoil(c, id, outAng);
}

static int SehFilter(Ctx &c, unsigned code)
{
    LOGW("%s pose feature crashed (0x%08x) - disabled, game continues with vanilla HL2VR behaviour\n", c.name, code);
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool PoseSafe(Ctx &c, void *hand, void *w, float *org, float *ang, float *off, float *outPos, float *outAng)
{
    __try
    {
        PoseImpl(c, hand, w, org, ang, off, outPos, outAng);
        return true;
    }
    __except (SehFilter(c, GetExceptionCode()))
    {
        c.broken = true;
        return false;
    }
}

static void DoPose(Ctx &c, void *hand, void *w, float *org, float *ang, float *off, float *outPos, float *outAng)
{
    AcquireSRWLockExclusive(&c.lock);
    __try
    {
        if (Addon_IsPaused() || c.broken || !hand || !w || !hl2vru_pose_enable.GetBool() || !PoseSafe(c, hand, w, org, ang, off, outPos, outAng))
            c.orig(hand, nullptr, w, org, ang, off, outPos, outAng);
    }
    __finally
    {
        ReleaseSRWLockExclusive(&c.lock);
    }
}

// ---------------------------------------------------------------- detours
static void __fastcall Det_PoseCl(void *ecx, void *edx, void *w, float *org, float *ang, float *off, float *outPos, float *outAng)
{
    HookActivity::Enter();
    __try
    {
        DoPose(s_cl, s_cl.curHand, w, org, ang, off, outPos, outAng);
    }
    __finally
    {
        HookActivity::Leave();
    }
}
static void __fastcall Det_PoseSv(void *ecx, void *edx, void *w, float *org, float *ang, float *off, float *outPos, float *outAng)
{
    HookActivity::Enter();
    __try
    {
        DoPose(s_sv, s_sv.curHand ? s_sv.curHand : ecx, w, org, ang, off, outPos, outAng);
    }
    __finally
    {
        HookActivity::Leave();
    }
}
static void __fastcall Det_HandCl(void *hand, void *edx, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e, DWORD f, DWORD g, DWORD h, DWORD i)
{
    HookActivity::Enter();
    void *prev = s_cl.curHand;
    s_cl.curHand = hand;
    __try
    {
        s_origHandCl(hand, edx, a, b, c, d, e, f, g, h, i);
    }
    __finally
    {
        s_cl.curHand = prev;
        HookActivity::Leave();
    }
}
static void __fastcall Det_HandSv(void *hand, void *edx, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e, DWORD f, DWORD g, DWORD h, DWORD i, DWORD j)
{
    HookActivity::Enter();
    void *prev = s_sv.curHand;
    s_sv.curHand = hand;
    __try
    {
        SvHands_Register(hand);
        s_origHandSv(hand, edx, a, b, c, d, e, f, g, h, i, j);
    }
    __finally
    {
        s_sv.curHand = prev;
        HookActivity::Leave();
    }
}

// ---------------------------------------------------------------- install
// signatures valid for HL2VR (hlvr) and HL2VR Episodes (episodicvr) builds of 2026
static const char *SIG_CL_HAND = "55 8B EC A1 ?? ?? ?? ?? 83 EC 44 8B 40 30 56 8B F1 83 F8 02 0F 84 ?? ?? ?? ?? 83 F8 01 0F 85 ?? ?? ?? ?? 8B 96 C8 03 00 00 83 FA FF 0F 84";
static const char *SIG_POSE = "55 8B EC 81 EC 98 01 00 00 A1 ?? ?? ?? ?? 33 C5 89 45 FC 8B 45 18 53 8B 5D 10 56 8B 75 08 89 85 74 FE FF FF 8B 45 1C 89 85 78 FE FF FF 8D 85 BC FE FF FF 57 8B 7D 0C 50 8D 86 ?? ?? 00 00 50 E8";
static const char *SIG_SV_HAND = "55 8B EC 83 EC 1C 53 56 57 8B F9 E8 ?? ?? ?? ?? 85 C0 75 0B 8B CF E8 ?? ?? ?? ?? 85 C0 74 09 F6 80 00 01 00 00 01 74 02 33 C0 8D 8F ?? ?? 00 00 50 E8 ?? ?? ?? ?? 8B CF E8 ?? ?? ?? ?? 8A 8F";
static const char *SIG_CL_HMDPOS = "55 8B EC 83 EC 5C 56 57 8B F9 8B 07 8B 40 28 FF D0 8B 0D ?? ?? ?? ?? 8B 10 89 55 E0 8B 50 04 89 55 E4 8B 40 08 89 45 E8 8B 01 8B 40 7C FF D0 8B CF";
static const char *SIG_CL_HMDANG = "56 57 8B F9 E8 ?? ?? ?? ?? 8D B7 ?? ?? 00 00 D9 00 D9 1E D9 40 04 D9 5E 04 D9 40 08 D9 5E 08 D9 87 ?? ?? 00 00 D9 9F ?? ?? 00 00 8B 8F";
static const char *SIG_SV_HMDPOS = "55 8B EC 83 EC 5C 56 8B F1 8B 86 00 01 00 00 C1 E8 0B A8 01 74 05 E8 ?? ?? ?? ?? 8B 86 ?? ?? 00 00 8B CE 89 45 E0 8B 86 ?? ?? 00 00 89 45 E4";
static const char *SIG_SV_HMDANG = "56 57 8B F9 E8 ?? ?? ?? ?? 8D B7 ?? ?? 00 00 8B CF D9 00 D9 1E D9 40 04 D9 5E 04 D9 40 08 D9 5E 08 8B 07 8B 80 ?? ?? 00 00 FF D0 84 C0 0F 84";
static const char *SIG_CL_CLASSNAME = "53 8B D9 C6 05 ?? ?? ?? ?? 00 8B 03 FF 50 3C 85 C0 74 2D 56 57 E8 ?? ?? ?? ?? 8B 13 8B F0 8B CB 8B 3E FF 52 3C 8B 48 08 51 8B CE FF 57 08 5F 5E";

static uint8_t *FindPose(const ModuleInfo &m, int expectGripOff)
{
    // the pose signature matches once per module (client 0x7F4 / server 0x5CC grip offset)
    int n = 0;
    uint8_t *p = FindUnique(m, SIG_POSE, &n);
    return p;
}

static bool ReadPoseOffsets(uint8_t *fn, Ctx &c)
{
    if (fn[0x47] != 0x80 || fn[0x48] != 0xBE || fn[0x50] != 0x83 || fn[0x51] != 0xBE)
        return false;
    c.twoHOff = *(int *)(fn + 0x49);
    c.twoHHandleOff = *(int *)(fn + 0x52);
    return c.twoHOff > 0 && c.twoHOff < 0x2000 && c.twoHHandleOff == c.twoHOff + 3;
}

bool Pose_Install(const ModuleInfo &client, const ModuleInfo &server)
{
    QueryPerformanceFrequency(&s_qpf);
    InitializeSRWLock(&s_cl.lock);
    InitializeSRWLock(&s_sv.lock);
    bool ok = true;

    // ---- client
    uint8_t *clHand = FindUnique(client, SIG_CL_HAND);
    uint8_t *clPose = FindPose(client, 0x7f4);
    s_clGetClassname = (ClassnameFn)FindUnique(client, SIG_CL_CLASSNAME);
    s_cl.hmdPosFn = FindUnique(client, SIG_CL_HMDPOS);
    s_cl.hmdAngFn = FindUnique(client, SIG_CL_HMDANG);
    s_cl.handIdxOff = 0x3c0;
    if (clHand && clPose && s_clGetClassname && ReadPoseOffsets(clPose, s_cl))
    {
        bool h1 = Hook_Create(clHand, (void *)Det_HandCl, (void **)&s_origHandCl, "client hand update");
        bool h2 = Hook_Create(clPose, (void *)Det_PoseCl, (void **)&s_cl.orig, "client weapon pose");
        LOG("client weapon pose hooks %s (2H flag +0x%x, HMD %s)\n", h1 && h2 ? "OK" : "FAILED", s_cl.twoHOff,
            s_cl.hmdPosFn && s_cl.hmdAngFn ? "ok" : "missing");
        ok &= h1 && h2;
    }
    else
    {
        LOGW("client weapon pose code not recognised (hand=%p pose=%p cls=%p) - feature off\n", clHand, clPose, s_clGetClassname);
        ok = false;
    }

    // ---- server
    uint8_t *svHand = FindUnique(server, SIG_SV_HAND);
    uint8_t *svPose = FindPose(server, 0x5cc);
    s_sv.hmdPosFn = FindUnique(server, SIG_SV_HMDPOS);
    s_sv.hmdAngFn = FindUnique(server, SIG_SV_HMDANG);
    s_sv.handIdxOff = 0x34c;
    if (svHand && svPose && ReadPoseOffsets(svPose, s_sv))
    {
        bool h1 = Hook_Create(svHand, (void *)Det_HandSv, (void **)&s_origHandSv, "server hand update");
        bool h2 = Hook_Create(svPose, (void *)Det_PoseSv, (void **)&s_sv.orig, "server weapon pose");
        LOG("server weapon pose hooks %s (2H flag +0x%x, HMD %s)\n", h1 && h2 ? "OK" : "FAILED", s_sv.twoHOff,
            s_sv.hmdPosFn && s_sv.hmdAngFn ? "ok" : "missing");
        ok &= h1 && h2;
    }
    else
    {
        LOGW("server weapon pose code not recognised (hand=%p pose=%p) - feature off\n", svHand, svPose);
        ok = false;
    }
    return ok;
}

