// HL2VRU server-side features re-implemented on top of the current HL2VR:
//   - Grip-Holster mode  (HL2VRU 0.0.7 server CHL2_VRPlayer vfunc 404 override, FUN_1043de90 + FUN_10421480)
//   - Universal Melee    (HL2VRU 0.0.7 server FUN_10413160 swing detection + FUN_104145a0 hit logic)
// Uses the game's own helpers (damage info, melee force, trace attack, impact effects, haptics, sounds).
#include "common.h"
#include <windows.h>
#include <string.h>
#include "eiface.h"
#include "edict.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"
#include "engine/ICollideable.h"

// ---------------------------------------------------------------- cvars (HL2VRU names/defaults)
static ConVar hlvr_control_grip_holster_mode("hlvr_control_grip_holster_mode", "1", FCVAR_ARCHIVE,
    "Automatically holster weapons when the grip button is released");
static ConVar hlvr_allow_generic_melee("hlvr_allow_generic_melee", "1", FCVAR_ARCHIVE, "Enable universal melee attacks");
static ConVar sk_plr_dmg_melee_generic("sk_plr_dmg_melee_generic", "7.50", FCVAR_ARCHIVE, "Universal melee damage");
// Swing speed thresholds in game units/s (about 37 units = 1 m). HL2VRU used 200 / 340 / 200, which needs
// punches faster than ~5.5 m/s and made melee almost impossible to trigger in practice.
static ConVar hl2vru_melee_speed_hand("hl2vru_melee_speed_hand", "110", FCVAR_ARCHIVE, "Min empty-hand swing speed for melee (units/s)");
static ConVar hl2vru_melee_speed_weapon("hl2vru_melee_speed_weapon", "170", FCVAR_ARCHIVE, "Min weapon-tip swing speed for melee (units/s)");
static ConVar hl2vru_melee_speed_controller("hl2vru_melee_speed_controller", "100", FCVAR_ARCHIVE, "Min controller speed for melee (units/s)");
extern ConVar hl2vru_debug;
#ifdef HL2VRU_DIAG
static ConVar hl2vru_test_buttons("hl2vru_test_buttons", "-1", FCVAR_NONE, "(testing) override player button bits, -1 = real input");
static ConVar hl2vru_test_swing("hl2vru_test_swing", "0", FCVAR_NONE, "(testing) simulate hand swings with this amplitude");
#endif

// ---------------------------------------------------------------- game functions (server.dll)
typedef void *(__fastcall *Fn_Ptr0)(void *, void *);
typedef void(__fastcall *Fn_Void0)(void *, void *);
typedef void(__fastcall *Fn_Void1)(void *, void *, int);
typedef void(__fastcall *Fn_HandVel)(void *, void *, float *);
typedef void(__fastcall *Fn_EmitSound)(void *, void *, const char *, float, float *);
typedef void(__fastcall *Fn_Rumble)(void *, void *, int, int, int);
typedef void(__fastcall *Fn_Haptic)(void *, void *, int, int, int, int, float);
typedef void(__fastcall *Fn_GetAttach)(void *, void *, const char *, float *, float *, float *, float *);
typedef void(__fastcall *Fn_DmgCtor)(void *, void *, void *, void *, float, int, int);
typedef void(__cdecl *Fn_MeleeForce)(void *, const float *, const float *, float);
typedef void(__fastcall *Fn_DispatchTA)(void *, void *, void *, const float *, void *, void *);
typedef void(__cdecl *Fn_ApplyMD)();
typedef void(__cdecl *Fn_ImpactTrace)(void *, int, const char *, float);
typedef void(__cdecl *Fn_InsertSound)(int, const float *, int, float, void *, int, void *);
typedef bool(__fastcall *Fn_Equip)(void *, void *, void *, void *);
typedef void *(__fastcall *Fn_FindUse)(void *, void *, void *, unsigned *, float *);
typedef void(__fastcall *Fn_Player404)(void *, void *);

static struct
{
    Fn_Ptr0 handWeapon; Fn_Void0 handRelease; Fn_Void1 wpnSetHolstered; Fn_Void1 setActive;
    Fn_HandVel handVel; Fn_EmitSound emitSound; Fn_Rumble rumble; Fn_Haptic haptic; Fn_GetAttach getAttach;
    Fn_DmgCtor dmgCtor; Fn_MeleeForce meleeForce; Fn_Void0 adjustDmg; Fn_DispatchTA dispatchTA;
    Fn_ApplyMD applyMD; Fn_ImpactTrace impactTrace; Fn_InsertSound insertSound;
    Fn_Player404 orig404;
} G;

static IEngineTrace *s_trace = nullptr;
static IVEngineServer *s_eng = nullptr;
static bool s_meleeOk = false, s_gripOk = false, s_broken = false;

// offsets (identical in the 2026 HL2VR and HL2VR Episodes server builds; verified by the signatures above)
static const int OFF_HAND_INDEX = 0x34c;   // CVRPlayerHand: 0 = left, 1 = right
static const int OFF_HAND_USE = 0x340;     // CVRPlayerHand::m_hUseEntity
static const int OFF_HAND_HELD = 0x23f8;   // CVRPlayerHand::m_hHeldObject
static const int OFF_PICKUP_TARGET = 0x33c; // CVRPlayerPickupController::m_hPickedUpEntity
static const int OFF_HAND_BUSY = 0x370;    // CVRPlayerHand: interacting flag
static const int OFF_FOREGRIP_HAND = 0x468;
static const int OFF_FOREGRIP_OWNER = 0x46c;
static const int OFF_BUTTONS = 0xa70;      // CBasePlayer::m_nButtons (+4 pressed, +8 released)
static const int OFF_MYWEAPONS = 0x750;    // CBaseCombatCharacter::m_hMyWeapons[48]
static const int OFF_CLASSNAME = 0x5c;     // CBaseEntity::m_iClassname
static const int OFF_HEALTH = 0xe0;        // CBaseEntity::m_iHealth
static const int VT_EQUIP = 459, VT_FINDUSE = 461, VT_ISNPC = 70, VT_HOLSTER = 253, VT_USE = 97;

// ---------------------------------------------------------------- entity helpers
static unsigned EHandleOf(void *ent)
{
    if (!ent) return 0xffffffff;
    const CBaseHandle &h = ((IHandleEntity *)ent)->GetRefEHandle();
    return h.ToInt();
}

static void *EntFromHandle(unsigned h)
{
    if (h == 0xffffffff || !s_eng) return nullptr;
    edict_t *ed = s_eng->PEntityOfEntIndex(h & 0xfff);
    if (!ed || ed->IsFree() || !ed->GetUnknown()) return nullptr;
    void *ent = ed->GetUnknown()->GetBaseEntity();
    return (ent && EHandleOf(ent) == h) ? ent : nullptr;
}

static const char *Classname(void *ent)
{
    const char *s = ent ? *(const char **)((uint8_t *)ent + OFF_CLASSNAME) : nullptr;
    return s ? s : "";
}

static bool ClassIs(void *ent, const char *name)
{
    const char *c = Classname(ent);
    if (!strncmp(c, "hlvr_", 5)) c += 5;
    return !strcmp(c, name);
}

static bool ClassStrIs(const char *c, const char *name)
{
    if (!c) return false;
    if (!strncmp(c, "hlvr_", 5)) c += 5;
    return !strcmp(c, name);
}

static bool WildMatch(const char *c, const char *pat) // "npc_zomb*"
{
    size_t n = strlen(pat);
    if (n && pat[n - 1] == '*') return !strncmp(c, pat, n - 1);
    return !strcmp(c, pat);
}

static V3 AbsOrigin(void *ent)
{
    ICollideable *col = ((IServerUnknown *)ent)->GetCollideable();
    const Vector &v = col->GetCollisionOrigin();
    return v3(v.x, v.y, v.z);
}

template <typename R, typename... A> static R VCall(void *obj, int idx, A... a)
{
    typedef R(__fastcall * F)(void *, void *, A...);
    return ((F)(*(void ***)obj)[idx])(obj, nullptr, a...);
}

extern int g_svHmdPosIdx, g_svHmdAngIdx;
// ---------------------------------------------------------------- per-hand state
struct HandState
{
    void *hand = nullptr;
    double seen = 0;
    // melee
    V3 lastRel; float lastTime = -1; float nextAttack = 0; float nextSwing = 0; float lastYaw = 0; void *lastMeleeWeapon = nullptr; float meleeWeaponChangedAt = -1;
    // grip-holster
    unsigned lastHolstered = 0xffffffff; char lastClass[64] = { 0 };
    // per-tick weapon classname pointer cache (engine-owned string, compared by pointer only)
    const char *lastWeaponClass = nullptr;
};
static HandState s_h[2];

void SvHands_Register(void *hand)
{
    __try
    {
        int idx = *(int *)((uint8_t *)hand + OFF_HAND_INDEX);
        if (idx == 0 || idx == 1)
        {
            if (s_h[idx].hand != hand) { s_h[idx].lastTime = -1; s_h[idx].lastMeleeWeapon = nullptr; s_h[idx].meleeWeaponChangedAt = -1; }
            s_h[idx].hand = hand;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static float CurTime()
{
    auto g = (CGlobalVars *)g_Game.serverGlobals;
    return g ? g->curtime : 0.0f;
}

// ---------------------------------------------------------------- trace
class CSkipFilter : public ITraceFilter
{
public:
    void *skip[6] = { 0 };
    virtual bool ShouldHitEntity(IHandleEntity *ent, int mask)
    {
        for (void *s : skip) if (s && s == (void *)ent) return false;
        return true;
    }
    virtual TraceType_t GetTraceType() const { return TRACE_EVERYTHING; }
};

static void Trace(V3 a, V3 b, const V3 *mins, const V3 *maxs, CSkipFilter &f, trace_t &tr)
{
    Ray_t ray;
    if (mins)
        ray.Init(Vector(a.x, a.y, a.z), Vector(b.x, b.y, b.z), Vector(mins->x, mins->y, mins->z), Vector(maxs->x, maxs->y, maxs->z));
    else
        ray.Init(Vector(a.x, a.y, a.z), Vector(b.x, b.y, b.z));
    s_trace->TraceRay(ray, 0x600400b /*MASK_SHOT_HULL*/, &f, &tr);
}

// ---------------------------------------------------------------- universal melee (HL2VRU FUN_104145a0)
static bool MeleeHit(void *player, HandState &hs, void *weapon, V3 prevPoint, V3 point, V3 dir, float speed, float minSpeed, float cooldown, bool forceLog, const float *handVelocity = nullptr)
{
    CSkipFilter f;
    f.skip[0] = player; f.skip[1] = s_h[0].hand; f.skip[2] = s_h[1].hand; f.skip[3] = weapon;
    f.skip[4] = s_h[0].hand ? G.handWeapon(s_h[0].hand, nullptr) : nullptr;
    f.skip[5] = s_h[1].hand ? G.handWeapon(s_h[1].hand, nullptr) : nullptr;

    // HL2VRU traced only +-2 units around the current point, which misses most real swings (the hand moves
    // 4-10 units per tick and is stopped by the target's physics); sweep a fist-sized box along this tick's path.
    V3 start = prevPoint - dir * 2.0f, end = point + dir * 4.0f;
    static const V3 fistMins = v3(-2, -2, -2), fistMaxs = v3(2, 2, 2);
    trace_t tr;
    Trace(start, end, &fistMins, &fistMaxs, f, tr);
    if (tr.startsolid && tr.m_pEnt == nullptr) tr.fraction = 1.0f;
    float scale = Clamp((speed - minSpeed * 0.6f) / minSpeed, 0.175f, 1.5f);
    bool hit = tr.fraction < 1.0f;
    if (!hit)
    {
        static const V3 mins = v3(-16, -16, -16), maxs = v3(16, 16, 16);
        trace_t th;
        Trace(start, start + dir * 27.712f, &mins, &maxs, f, th);
        if (th.fraction < 1.0f && th.m_pEnt)
        {
            const char *c = Classname(th.m_pEnt);
            static const char *smallNpc[] = { "npc_manhack", "npc_cscanner", "npc_headcra*", "npc_ant*", "npc_zomb*", "npc_fastzombie" };
            for (const char *s : smallNpc)
                if (WildMatch(c, s)) { tr = th; hit = true; break; }
        }
    }
    void *swingSrc = weapon ? weapon : hs.hand;
    float now = CurTime();
    if (hit)
    {
        float endpos[3] = { tr.endpos.x, tr.endpos.y, tr.endpos.z };
        float d[3] = { dir.x, dir.y, dir.z };
        G.insertSound(0x10, endpos, 400, 0.2f, player, 0, nullptr);
        void *ent = tr.m_pEnt;
        int hpBefore = ent ? *(int *)((uint8_t *)ent + OFF_HEALTH) : 0;
        if (ent)
        {
            alignas(16) uint8_t info[0x80];
            memset(info, 0, sizeof(info));
            float dmg = sk_plr_dmg_melee_generic.GetFloat() * scale;
            G.dmgCtor(info, nullptr, player, player, dmg, 0x80 /*DMG_CLUB*/, 0);
            if (VCall<bool>(ent, VT_ISNPC))
                G.adjustDmg(info, nullptr);
            G.meleeForce(info, d, endpos, scale);
            G.dispatchTA(ent, nullptr, info, d, &tr, nullptr);
            G.applyMD();
        }
        G.impactTrace(&tr, 0x80, nullptr, Clamp(scale, 0.0f, 1.0f));
        G.rumble(hs.hand, nullptr, 9, 0, 4);
        G.haptic(hs.hand, nullptr, 0x12, 0x13, 0, 0, 1.0f);
        hs.nextAttack = now + cooldown;
        if (hl2vru_debug.GetBool() || forceLog)
            LOG("melee: hit %s hp %d -> %d (speed %.0f scale %.2f)\n", ent ? Classname(ent) : "world", hpBefore,
                ent ? *(int *)((uint8_t *)ent + OFF_HEALTH) : 0, speed, scale);
    }
    float localHv[3];
    if (!handVelocity)
    {
        G.handVel(hs.hand, nullptr, localHv);
        handVelocity = localHv;
    }
    if (Len(LoadV(handVelocity)) > 160.0f && hs.nextSwing <= now)
    {
        G.emitSound(swingSrc, nullptr, "Weapon_Crowbar.Single", 0.0f, nullptr);
        hs.nextSwing = now + cooldown;
    }
    return hit;
}

static float PlayerYaw(void *player)
{
    // CBaseVRPlayer HMD angles vfunc (shared with pose.cpp through the vtable index 132)
    typedef float *(__fastcall * F)(void *, void *);
    if (g_svHmdAngIdx < 0) return 0;
    return ((F)(*(void ***)player)[g_svHmdAngIdx])(player, nullptr)[1];
}

struct MeleeDiag { float maxSpeed = 0, maxCtrl = 0; int cooldown = 0, prop = 0, yaw = 0, ticks = 0; float next = 0; const char *what = ""; };
static MeleeDiag s_diag[2];

// Cached hlvr_weaponforegrip entity indices. RpgTwoHandTick used to scan all
// 2046 entity slots on every grip press; cache the (rare) foregrips at level
// init and re-resolve by index each use so no dangling pointers are kept.
static int s_foregripIdx[64];
static int s_foregripCount = 0;

static void RefreshForegrips()
{
    s_foregripCount = 0;
    if (!s_eng)
        return;
    for (int i = 2; i < 2048 && s_foregripCount < 64; ++i)
    {
        edict_t *ed = s_eng->PEntityOfEntIndex(i);
        if (!ed || ed->IsFree() || !ed->GetUnknown())
            continue;
        void *e = ed->GetUnknown()->GetBaseEntity();
        if (strcmp(Classname(e), "hlvr_weaponforegrip"))
            continue;
        s_foregripIdx[s_foregripCount++] = i;
    }
}
static void DiagFlush(int idx, float now)
{
    MeleeDiag &d = s_diag[idx];
    if (!hl2vru_debug.GetBool() || now < d.next) return;
    if (d.ticks)
        LOG("melee diag hand %d: %s ticks=%d maxSpeed=%.0f maxCtrlVel=%.0f cooldown=%d holdingProp=%d yawSkip=%d\n",
            idx, d.what, d.ticks, d.maxSpeed, d.maxCtrl, d.cooldown, d.prop, d.yaw);
    float nx = now + 1.0f;
    d = MeleeDiag();
    d.next = nx;
}

static void MeleeTick(void *player, int idx, HandState &hs, void *weapon)
{
    void *hand = hs.hand;
    float now = CurTime();
    MeleeDiag &dg = s_diag[idx];
    DiagFlush(idx, now);
    dg.ticks++;
    if (weapon != hs.lastMeleeWeapon)
    {
        hs.lastMeleeWeapon = weapon;
        hs.meleeWeaponChangedAt = now;
        hs.lastTime = -1;
    }
    const char *weaponClass = weapon ? Classname(weapon) : nullptr;
    if (weaponClass != hs.lastWeaponClass)
        hs.lastWeaponClass = weaponClass;
    if (now < hs.nextAttack) { hs.lastTime = -1; dg.cooldown++; return; }
    dg.what = weapon ? hs.lastWeaponClass : "empty hand";
    if (!weapon && EntFromHandle(*(unsigned *)((uint8_t *)hand + OFF_HAND_USE))) { hs.lastTime = -1; dg.prop++; return; } // holding a prop
    float minSpeed = hl2vru_melee_speed_hand.GetFloat(), cooldown = 0.2f;
    V3 point;
    if (weapon)
    {
        if (ClassStrIs(hs.lastWeaponClass, "weapon_crowbar") || ClassStrIs(hs.lastWeaponClass, "weapon_stunstick")) { hs.lastTime = -1; return; } // own melee
        minSpeed = hl2vru_melee_speed_weapon.GetFloat(); cooldown = 0.4f;
        float o[3] = { 0, 0, 0 };
        G.getAttach(weapon, nullptr, "muzzle", o, nullptr, nullptr, nullptr);
        point = (o[0] == 0 && o[1] == 0 && o[2] == 0) ? AbsOrigin(weapon) : LoadV(o);
    }
    else
        point = AbsOrigin(hand);
    float po[3];
    if (!GetServerPlayerOrigin(po)) return;
    float testAmp = 0.0f;
#ifdef HL2VRU_DIAG
    testAmp = hl2vru_test_swing.GetFloat();
    if (testAmp > 0) // testing: simulate the hand swinging back and forth along the view direction (3 Hz)
    {
        float a[3] = { 0, PlayerYaw(player), 0 };
        V3 f;
        AngleVectors(a, &f, nullptr, nullptr);
        point = point + f * (testAmp * sinf(now * 6.2831853f * 3.0f));
    }
#endif
    V3 rel = point - LoadV(po);
    float yaw = PlayerYaw(player);
    float dyaw = fabsf(yaw - hs.lastYaw);
    if (dyaw > 180.0f) dyaw = 360.0f - dyaw;
    hs.lastYaw = yaw;
    if (dyaw > 10.0f) dg.yaw++;
    // Weapon origins settle after equip; do not sweep the deployment jump.
    if (hs.lastTime < 0 || now - hs.lastTime > 0.2f || dyaw > 10.0f || now - hs.meleeWeaponChangedAt < 0.15f)
    {
        hs.lastRel = rel; hs.lastTime = now - 0.001f;
        return;
    }
    V3 delta = rel - hs.lastRel;
    float dt = now - hs.lastTime;
    hs.lastRel = rel; hs.lastTime = now;
    if (dt <= 0) return;
    float speed = Len(delta) / dt;
    if (speed > dg.maxSpeed) dg.maxSpeed = speed;
    float minCtrl = hl2vru_melee_speed_controller.GetFloat();

    // Controller velocity is only consulted when the positional speed already
    // exceeds the swing threshold, so skip the engine call in the common case.
    float hv[3] = { 0, 0, 0 };
    float ctrlSpeed = testAmp > 0 ? speed : 0.0f;
    if (speed > minSpeed)
    {
        if (testAmp <= 0)
            G.handVel(hand, nullptr, hv);
        ctrlSpeed = testAmp > 0 ? speed : Len(LoadV(hv));
        if (ctrlSpeed > dg.maxCtrl) dg.maxCtrl = ctrlSpeed;
        if (ctrlSpeed > minCtrl && hl2vru_debug.GetBool())
            LOG("melee: swing detected, hand %d speed %.0f (min %.0f)\n", idx, speed, minSpeed);
        if (ctrlSpeed > minCtrl)
            MeleeHit(player, hs, weapon, point - delta, point, NormEps(delta), speed, minSpeed, cooldown, false, testAmp > 0 ? nullptr : hv);
    }
}

// ---------------------------------------------------------------- grip-holster (HL2VRU FUN_1043de90)
static void *FindOwnedWeapon(void *player, HandState &hs)
{
    void *w = EntFromHandle(hs.lastHolstered);
    unsigned *my = (unsigned *)((uint8_t *)player + OFF_MYWEAPONS);
    for (int i = 0; i < 48; i++)
    {
        void *e = EntFromHandle(my[i]);
        if (!e) continue;
        if (w && e == w) return w;
        if (!w && hs.lastClass[0] && !strcmp(Classname(e), hs.lastClass)) return e;
    }
    return nullptr;
}

static void Holster(void *player, void *hand, void *weapon)
{
    G.handRelease(hand, nullptr);
    G.wpnSetHolstered(weapon, nullptr, 1);
    VCall<void>(weapon, VT_HOLSTER, (void *)nullptr);
    G.setActive(player, nullptr, 0);
}

static ConVar *s_toggleGrab = nullptr;

static void GripTick(void *player, int idx, HandState &hs, void *weapon)
{
    void *hand = hs.hand;
    int *b = (int *)((uint8_t *)player + OFF_BUTTONS);
    int buttons = b[0], pressed = b[1], released = b[2];
#ifdef HL2VRU_DIAG
    if (hl2vru_test_buttons.GetInt() != -1)
    {
        static int last[2] = { 0, 0 };
        buttons = hl2vru_test_buttons.GetInt();
        pressed = buttons & ~last[idx];
        released = last[idx] & ~buttons;
        last[idx] = buttons;
    }
#endif
#ifdef HL2VRU_DIAG
    {
        static int lastDump[2] = { -1, -1 };
        if (buttons != lastDump[idx])
        {
            LOG("buttons hand %d: now=%08x pressed=%08x released=%08x\n", idx, buttons, pressed, released);
            lastDump[idx] = buttons;
        }
    }
#endif
    int grip = idx == 0 ? 0x1000000 : 0x2000000;
    int m1 = idx == 0 ? 0x10000000 : 0x20000000;
    int m2 = idx == 0 ? 0x4000000 : 0x8000000;
    bool otherHeld = (buttons & m1) || (buttons & m2);
    bool gripPressedNew = (pressed & grip) && !otherHeld;
    bool gripNotHeld = !(buttons & grip) && !otherHeld;

    { const char *wc = weapon ? Classname(weapon) : nullptr; if (wc != hs.lastWeaponClass) hs.lastWeaponClass = wc; }
    if (!weapon)
    {
        if (!gripPressedNew || *((uint8_t *)hand + OFF_HAND_BUSY))
            return;
        void *use = EntFromHandle(*(unsigned *)((uint8_t *)hand + OFF_HAND_USE));
        // Pickup controllers wrap both loose weapons and physics props.
        if (use)
        {
            if (strcmp(Classname(use), "vrplayer_pickup")) return;
            void *picked = EntFromHandle(*(unsigned *)((uint8_t *)use + OFF_PICKUP_TARGET));
            const char *pickedClass = Classname(picked);
            if (!picked || (strncmp(pickedClass, "weapon_", 7) && strncmp(pickedClass, "hlvr_weapon_", 12)))
                return;
        }
        void *w = FindOwnedWeapon(player, hs);
        unsigned flags = 0;
        float pos[3] = { 0, 0, 0 };
        void *useTarget = VCall<void *>(player, VT_FINDUSE, hand, &flags, pos); // hand interactions take priority
        if (useTarget)
        {
            const char *targetClass = Classname(useTarget);
            bool targetWeapon = !strncmp(targetClass, "weapon_", 7) || !strncmp(targetClass, "hlvr_weapon_", 12);
            if (!w || !targetWeapon) return;
        }
        if (!w) return;
        if (!VCall<bool>(player, VT_EQUIP, hand, w)) return;
        G.emitSound(player, nullptr, "Player.WeaponSelectionMoveSlot", 0.0f, nullptr);
        if (hl2vru_debug.GetBool()) LOG("grip-holster: equipped %s in hand %d\n", Classname(w), idx);
    }
    else
    {
        bool release;
        if (s_toggleGrab && s_toggleGrab->GetBool())
            release = (pressed & grip) && !otherHeld && !(released & grip);
        else
            release = gripNotHeld;
        if (!release) return;
        hs.lastHolstered = EHandleOf(weapon);
        strncpy(hs.lastClass, Classname(weapon), sizeof(hs.lastClass) - 1);
        Holster(player, hand, weapon);
        G.emitSound(player, nullptr, "Player.WeaponSelectionClose", 0.0f, nullptr);
        if (hl2vru_debug.GetBool()) LOG("grip-holster: holstered %s from hand %d\n", hs.lastClass, idx);
    }
}

static void RpgTwoHandTick(void *player)
{
    if (!s_h[0].hand || !s_h[1].hand || !s_eng) return;
    void *left = s_h[0].hand, *right = s_h[1].hand;
    if (G.handWeapon(left, nullptr) || *(uint8_t *)((uint8_t *)left + OFF_HAND_BUSY) ||
        EntFromHandle(*(unsigned *)((uint8_t *)left + OFF_HAND_HELD))) return;
    void *use = EntFromHandle(*(unsigned *)((uint8_t *)left + OFF_HAND_USE));
    void *rpg = G.handWeapon(right, nullptr);
    if (!rpg || strcmp(Classname(rpg), "hlvr_weapon_rpg") || ((uint8_t *)rpg)[0x5d9]) return;
    int *b = (int *)((uint8_t *)player + OFF_BUTTONS);
    int buttons = b[0], pressed = b[1];
#ifdef HL2VRU_DIAG
    if (hl2vru_test_buttons.GetInt() != -1)
    {
        static int last = 0;
        buttons = hl2vru_test_buttons.GetInt();
        pressed = buttons & ~last;
        last = buttons;
    }
#endif
    if (!(pressed & 0x1000000) || ((buttons & 0x10000000) || (buttons & 0x4000000))) return;
    if (use)
    {
        if (hl2vru_debug.GetBool())
        {
            if (!strcmp(Classname(use), "vrplayer_pickup"))
            {
                void *picked = EntFromHandle(*(unsigned *)((uint8_t *)use + OFF_PICKUP_TARGET));
                LOG("RPG two-hand fallback blocked: use=%08x class=%s target=%08x targetClass=%s hand=%08x\n",
                    EHandleOf(use), Classname(use), EHandleOf(picked), Classname(picked), EHandleOf(left));
            }
            else
            {
                LOG("RPG two-hand fallback blocked: use=%08x class=%s hand=%08x\n",
                    EHandleOf(use), Classname(use), EHandleOf(left));
            }
        }
        return;
    }
    unsigned owner = EHandleOf(rpg);
    V3 handPos = AbsOrigin(left);
    // Foregrips spawn with the RPG (possibly after level init); populate lazily.
    if (s_foregripCount == 0)
        RefreshForegrips();
    void *grip = nullptr;
    float best = 12.0f;
    for (int n = 0; n < s_foregripCount; ++n)
    {
        edict_t *ed = s_eng->PEntityOfEntIndex(s_foregripIdx[n]);
        if (!ed || ed->IsFree() || !ed->GetUnknown())
            continue;
        void *e = ed->GetUnknown()->GetBaseEntity();
        if (strcmp(Classname(e), "hlvr_weaponforegrip") ||
            *(unsigned *)((uint8_t *)e + OFF_FOREGRIP_OWNER) != owner)
            continue;
        float d = Len(AbsOrigin(e) - handPos);
        if (d < best) { best = d; grip = e; }
    }
    if (!grip) return;
    unsigned gripHand = *(unsigned *)((uint8_t *)grip + OFF_FOREGRIP_HAND);
    if (gripHand != 0xffffffff && EntFromHandle(gripHand)) return;
    alignas(16) unsigned char emptyVariant[32] = {};
    VCall<void>(grip, VT_USE, left, player, emptyVariant, 3);
    if (hl2vru_debug.GetBool())
        LOG("RPG two-hand fallback: grip=%d distance=%.2f hand=%08x\n", (int)(EHandleOf(grip) & 0xfff), best, EHandleOf(left));
}

// ---------------------------------------------------------------- per-tick hook
void Pose_ResolveSvHmd();
static void TickSafe(void *player)
{
    __try
    {
        if (Addon_IsPaused()) return;
        Pose_ResolveSvHmd();
        if (s_gripOk) RpgTwoHandTick(player);
        for (int i = 0; i < 2; i++)
        {
            if (!s_h[i].hand) continue;
            // One hooked engine call per hand per tick instead of two.
            void *weapon = G.handWeapon(s_h[i].hand, nullptr);
            if (s_gripOk && hlvr_control_grip_holster_mode.GetBool()) GripTick(player, i, s_h[i], weapon);
            if (s_meleeOk && hlvr_allow_generic_melee.GetBool()) MeleeTick(player, i, s_h[i], weapon);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        s_broken = true;
        LOGW("melee/grip-holster crashed (0x%08x) - disabled, game continues with vanilla behaviour\n", GetExceptionCode());
    }
}

static void __fastcall Det_Player404(void *player, void *edx)
{
    HookActivity::Enter();
    __try
    {
        G.orig404(player, edx);
        if (!s_broken && player == GetServerPlayer())
            TickSafe(player);
    }
    __finally
    {
        HookActivity::Leave();
    }
}

void SvFeat_Reset()
{
    for (auto &h : s_h) { h.hand = nullptr; h.lastTime = -1; h.lastMeleeWeapon = nullptr; h.meleeWeaponChangedAt = -1; h.nextAttack = h.nextSwing = 0; h.lastHolstered = 0xffffffff; h.lastClass[0] = '\0'; h.lastWeaponClass = nullptr; }
    RefreshForegrips();
}

// ---------------------------------------------------------------- test command: synthetic punch straight ahead
#ifdef HL2VRU_DIAG
CON_COMMAND(hl2vru_test_melee, "(testing) simulate a fast swing with the right hand straight ahead: hl2vru_test_melee [distance] [classname]")
{
    if (Addon_IsPaused()) return;
    void *player = GetServerPlayer();
    if (!player || !s_h[1].hand || !s_meleeOk) { LOG("test_melee: not ready\n"); return; }
    typedef void *(__fastcall * VecOut)(void *, void *, float *);
    typedef float *(__fastcall * PtrF)(void *, void *);
    if (g_svHmdPosIdx < 0 || g_svHmdAngIdx < 0) { LOG("test_melee: no HMD\n"); return; }
    float eye[3];
    ((VecOut)(*(void ***)player)[g_svHmdPosIdx])(player, nullptr, eye);
    float *ang = ((PtrF)(*(void ***)player)[g_svHmdAngIdx])(player, nullptr);
    float a[3] = { 0, ang[1], 0 };
    V3 fwd;
    AngleVectors(a, &fwd, nullptr, nullptr);
    float dist = args.ArgC() > 1 ? (float)atof(args[1]) : 40.0f;
    V3 point = LoadV(eye) + fwd * dist - v3(0, 0, 10), dir = fwd;
    // aim at the closest NPC if there is one within 400 units
    float best = 400.0f;
    for (int i = 2; i < 2048 && s_eng; i++)
    {
        edict_t *ed = s_eng->PEntityOfEntIndex(i);
        if (!ed || ed->IsFree() || !ed->GetUnknown()) continue;
        void *e = ed->GetUnknown()->GetBaseEntity();
        if (!e || strncmp(Classname(e), "npc_", 4) || *(int *)((uint8_t *)e + OFF_HEALTH) <= 0) continue;
        if (args.ArgC() > 2 && strcmp(Classname(e), args.Arg(2))) continue;
        V3 o = AbsOrigin(e) + v3(0, 0, 36);
        float d = Len(o - LoadV(eye));
        if (d < best) { best = d; dir = NormEps(o - LoadV(eye)); point = o - dir * 8.0f; }
    }
    LOG("test_melee: target %s\n", best < 400.0f ? "closest NPC" : "none - punching straight ahead");
    s_h[1].nextAttack = 0;
    bool hit = MeleeHit(player, s_h[1], G.handWeapon(s_h[1].hand, nullptr), point - dir * 10.0f, point, dir, 600.0f, 200.0f, 0.2f, true);
    LOG("test_melee: %s\n", hit ? "HIT" : "miss");
}

CON_COMMAND(hl2vru_test_npc_front, "(testing) move the closest NPC in front of the player: hl2vru_test_npc_front <distance>")
{
    if (Addon_IsPaused()) return;
    void *player = GetServerPlayer();
    if (!player || g_svHmdPosIdx < 0 || g_svHmdAngIdx < 0 || !s_eng) { LOG("test_npc_front: not ready\n"); return; }
    typedef void *(__fastcall * VecOut)(void *, void *, float *);
    typedef float *(__fastcall * PtrF)(void *, void *);
    float eye[3], po[3];
    ((VecOut)(*(void ***)player)[g_svHmdPosIdx])(player, nullptr, eye);
    float yaw = ((PtrF)(*(void ***)player)[g_svHmdAngIdx])(player, nullptr)[1];
    if (!GetServerPlayerOrigin(po)) return;
    float a[3] = { 0, yaw, 0 };
    V3 fwd;
    AngleVectors(a, &fwd, nullptr, nullptr);
    float dist = args.ArgC() > 1 ? (float)atof(args[1]) : 40.0f;
    void *best = nullptr; float bd = 1e9f;
    for (int i = 2; i < 2048; i++)
    {
        edict_t *ed = s_eng->PEntityOfEntIndex(i);
        if (!ed || ed->IsFree() || !ed->GetUnknown()) continue;
        void *e = ed->GetUnknown()->GetBaseEntity();
        if (!e || strncmp(Classname(e), "npc_", 4) || *(int *)((uint8_t *)e + OFF_HEALTH) <= 0) continue;
        if ((args.ArgC() > 2 && strcmp(Classname(e), args[2])) || *(int *)((uint8_t *)e + OFF_HEALTH) <= 1) continue;
        float d = Len(AbsOrigin(e) - LoadV(po));
        if (d < bd) { bd = d; best = e; }
    }
    if (!best) { LOG("test_npc_front: no NPC\n"); return; }
    V3 target = v3(eye[0], eye[1], po[2]) + fwd * dist;
    float pos[3] = { target.x, target.y, target.z }, ang[3] = { 0, yaw + 180.0f, 0 }, vel[3] = { 0, 0, 0 };
    VCall<void>(best, 108 /*Teleport*/, (const float *)pos, (const float *)ang, (const float *)vel);
    LOG("test_npc_front: moved %s (hp %d) to %.0f units in front\n", Classname(best), *(int *)((uint8_t *)best + OFF_HEALTH), dist);
}
#endif

#ifdef HL2VRU_DIAG
CON_COMMAND(hl2vru_test_equip, "(testing) equip an inventory weapon into a hand: hl2vru_test_equip <class substring> [hand]")
{
    void *player = GetServerPlayer();
    if (!player || !s_h[0].hand || !s_h[1].hand)
    {
        LOG("test_equip: not ready\n");
        return;
    }
    if (args.ArgC() < 1 + 1)
    {
        LOG("usage: hl2vru_test_equip <class substring> [hand]\n");
        return;
    }
    const char *want = args.Arg(1);
    int idx = args.ArgC() > 2 ? atoi(args.Arg(2)) : 1;
    if (idx < 0 || idx > 1) idx = 1;
    unsigned *my = (unsigned *)((uint8_t *)player + OFF_MYWEAPONS);
    for (int i = 0; i < 48; i++)
    {
        void *e = EntFromHandle(my[i]);
        if (!e) continue;
        const char *cls = Classname(e);
        if (!cls || !strstr(cls, want)) continue;
        bool ok = VCall<bool>(player, VT_EQUIP, s_h[idx].hand, e);
        LOG("test_equip: %s -> hand %d ok=%d\n", cls, idx, (int)ok);
        return;
    }
    LOG("test_equip: no inventory weapon matching '%s'\n", want);
}

CON_COMMAND(hl2vru_test_grip_info, "(diagnostic) report hand and foregrip positions relative to the HMD")
{
    void *player = GetServerPlayer();
    if (!player || !s_h[0].hand || !s_h[1].hand || !s_eng ||
        g_svHmdPosIdx < 0 || g_svHmdAngIdx < 0)
    {
        LOG("grip info: not ready\n");
        return;
    }
    typedef void *(__fastcall * VecOut)(void *, void *, float *);
    typedef float *(__fastcall * PtrF)(void *, void *);
    float eye[3];
    ((VecOut)(*(void ***)player)[g_svHmdPosIdx])(player, nullptr, eye);
    float yaw = ((PtrF)(*(void ***)player)[g_svHmdAngIdx])(player, nullptr)[1];
    float angles[3] = { 0, yaw, 0 };
    V3 fwd, right;
    AngleVectors(angles, &fwd, &right, nullptr);
    constexpr float unitsPerMeter = 39.3701f;
    auto relative = [&](const V3 &p) {
        V3 d = (p - LoadV(eye)) * (1.0f / unitsPerMeter);
        return v3(Dot(d, right), d.z, -Dot(d, fwd));
    };
    void *weapon = G.handWeapon(s_h[1].hand, nullptr);
    unsigned owner = weapon ? EHandleOf(weapon) : 0xffffffff;
    for (int idx = 0; idx < 2; idx++)
    {
        void *hand = s_h[idx].hand;
        V3 hp = relative(AbsOrigin(hand));
        void *use = EntFromHandle(*(unsigned *)((uint8_t *)hand + OFF_HAND_USE));
        void *held = EntFromHandle(*(unsigned *)((uint8_t *)hand + OFF_HAND_HELD));
        LOG("grip info: hand %d rel %.3f %.3f %.3f use=%08x useClass=%s held=%08x heldClass=%s\n",
            idx, hp.x, hp.y, hp.z, EHandleOf(use), use ? Classname(use) : "-",
            EHandleOf(held), held ? Classname(held) : "-");
    }
    for (int i = 2; i < 2048; i++)
    {
        edict_t *ed = s_eng->PEntityOfEntIndex(i);
        if (!ed || ed->IsFree() || !ed->GetUnknown()) continue;
        void *e = ed->GetUnknown()->GetBaseEntity();
        if (!e) continue;
        const char *cls = Classname(e);
        if (!strncmp(cls, "weapon_", 7))
        {
            LOG("grip info: entity %d %s loose=1\n", i, cls);
            continue;
        }
        if (strcmp(cls, "hlvr_weaponforegrip") ||
            *(unsigned *)((uint8_t *)e + OFF_FOREGRIP_OWNER) != owner) continue;
        V3 gp = relative(AbsOrigin(e));
        LOG("grip info: foregrip %u center rel %.3f %.3f %.3f entity=%d %s\n",
            EHandleOf(e), gp.x, gp.y, gp.z, i, cls);
    }
}
#endif

// ---------------------------------------------------------------- install
static const char *SIG_SV_DMGCTOR = "55 8B EC D9 45 10 56 FF 75 18 8B F1 FF 75 14 51 D9 1C 24 68 ?? ?? ?? ??";
static const char *SIG_SV_MELEEFORCE = "55 8B EC 8B 45 10 83 EC 0C 8B 55 08 D9 00 D9 5A 0C D9 40 04 D9 5A 10 D9 40 08";
static const char *SIG_SV_ADJDMG = "55 8B EC 51 56 8B F1 F3 0F 10 46 30 F3 0F 11 46 38 8B 0D ?? ?? ?? ?? F3 0F 11 45 FC";
static const char *SIG_SV_DISPATCHTA = "55 8B EC 56 FF 75 08 8B F1 8B 06 8B 80 EC 00 00 00 FF D0 84 C0 74 16 FF 75 14";
static const char *SIG_SV_APPLYMD = "8B 15 ?? ?? ?? ?? 83 FA FF 74 7C A1 ?? ?? ?? ?? 8B CA 81 E1 FF 0F 00 00";
static const char *SIG_SV_IMPACTTRACE = "55 8B EC 8B 55 08 8B 4A 4C 85 C9 74 3D 8B 41 18 85 C0 74 36 8B 00 D1 E8";
static const char *SIG_SV_INSERTSOUND = "55 8B EC 8B 0D ?? ?? ?? ?? 85 C9 0F 84 ?? ?? ?? ?? 8B 45 1C 53 8B 5D 18";
static const char *SIG_SV_EMITSOUND = "55 8B EC 83 EC 70 53 57 8B F9 8B 0D ?? ?? ?? ?? 83 B9 0C 10 00 00 00 0F 95 C3 84 DB 74 16 6A 04 6A 00 68 ?? ?? ?? ?? 6A 00 68 ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 56 FF 15 ?? ?? ?? ?? 8B 75 08 8D 4D D8";
static const char *SIG_SV_HANDRUMBLE = "55 8B EC 83 EC 20 57 8B F9 8B 07 8B 80 04 01 00 00 FF D0 84 C0 0F 84 ?? ?? ?? ??";
static const char *SIG_SV_HANDHAPTIC = "55 8B EC 8B 91 44 03 00 00 83 FA FF 74 7C 8B C2 C1 EA 0C 25 FF 0F 00 00";
static const char *SIG_SV_GETATTACH = "55 8B EC 83 EC 44 A1 ?? ?? ?? ?? 33 C5 89 45 FC 8B 45 0C 53 8B 5D 18 56";
static const char *SIG_SV_HANDWEAPON = "8B 91 40 03 00 00 56 83 FA FF 0F 84 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 8B C2 25 FF 0F 00 00 C1 EA 0C 03 C0 39 54 C6 08 75 70";
static const char *SIG_SV_HANDVEL = "55 8B EC 8B 45 08 8B 91 14 24 00 00 89 10 8B 91 18 24 00 00 8B 89 1C 24 00 00";
static const char *SIG_SV_HANDRELEASE = "55 8B EC 81 EC E4 00 00 00 A1 ?? ?? ?? ?? 33 C5 89 45 FC 53 56 57 8B D9";
static const char *SIG_SV_WPNSETHOLST = "55 8B EC 83 EC 0C 53 8A 5D 08 56 57 8B F9 8D 4D 08 8A 87 D8 05 00 00 3A 01";
static const char *SIG_SV_SETACTIVE = "55 8B EC 53 8B D9 8B 93 10 08 00 00 8D 83 10 08 00 00 56 57 83 FA FF 74 2A";

bool SvFeat_Install(const ModuleInfo &server, CreateInterfaceFn engineFactory)
{
    s_eng = (IVEngineServer *)g_Game.engineServer;
    s_trace = (IEngineTrace *)engineFactory(INTERFACEVERSION_ENGINETRACE_SERVER, nullptr);
    s_toggleGrab = g_pCVar->FindVar("hlvr_toggle_grab");
#define FIND(field, type, sig) G.field = (type)FindUnique(server, sig); if (!G.field) { LOGW("server function not found: %s\n", #sig); }
    FIND(handWeapon, Fn_Ptr0, SIG_SV_HANDWEAPON);
    FIND(handRelease, Fn_Void0, SIG_SV_HANDRELEASE);
    FIND(wpnSetHolstered, Fn_Void1, SIG_SV_WPNSETHOLST);
    FIND(setActive, Fn_Void1, SIG_SV_SETACTIVE);
    FIND(handVel, Fn_HandVel, SIG_SV_HANDVEL);
    FIND(emitSound, Fn_EmitSound, SIG_SV_EMITSOUND);
    FIND(rumble, Fn_Rumble, SIG_SV_HANDRUMBLE);
    FIND(haptic, Fn_Haptic, SIG_SV_HANDHAPTIC);
    FIND(getAttach, Fn_GetAttach, SIG_SV_GETATTACH);
    FIND(dmgCtor, Fn_DmgCtor, SIG_SV_DMGCTOR);
    FIND(meleeForce, Fn_MeleeForce, SIG_SV_MELEEFORCE);
    FIND(adjustDmg, Fn_Void0, SIG_SV_ADJDMG);
    FIND(dispatchTA, Fn_DispatchTA, SIG_SV_DISPATCHTA);
    FIND(applyMD, Fn_ApplyMD, SIG_SV_APPLYMD);
    FIND(impactTrace, Fn_ImpactTrace, SIG_SV_IMPACTTRACE);
    FIND(insertSound, Fn_InsertSound, SIG_SV_INSERTSOUND);
#undef FIND
    void **vt = FindVtableRTTI(server, ".?AVCHL2_VRPlayer@@");
    void *f404 = vt ? vt[404] : nullptr;
    // sanity: "push esi; mov esi, ecx; call <base>" and the vtable must also hold the equip / find-use functions
    bool vtOk = f404 && !memcmp(f404, "\x56\x8B\xF1\xE8", 4) && server.InText(vt[VT_EQUIP]) && server.InText(vt[VT_FINDUSE]);
    s_gripOk = vtOk && s_trace && G.handWeapon && G.handRelease && G.wpnSetHolstered && G.setActive && G.emitSound;
    s_meleeOk = vtOk && s_trace && G.handWeapon && G.handVel && G.emitSound && G.rumble && G.haptic && G.getAttach &&
                G.dmgCtor && G.meleeForce && G.adjustDmg && G.dispatchTA && G.applyMD && G.impactTrace && G.insertSound;
    if (!vtOk || !Hook_Create(f404, (void *)Det_Player404, (void **)&G.orig404, "player tick"))
    {
        LOGW("player tick hook not available - grip-holster and melee off\n");
        s_gripOk = s_meleeOk = false;
        return false;
    }
    LOG("grip-holster %s, universal melee %s\n", s_gripOk ? "OK" : "unavailable", s_meleeOk ? "OK" : "unavailable");
    return s_gripOk && s_meleeOk;
}






