// Physical recoil kick for the local player's weapons.
//
// The HL2VR client removes the stock Source view punch, so a .357 shot is
// visually inert: the laser dot and the barrel do not move at all. Real
// hardware kicks, so the add-on applies a short angular impulse to the aim ray
// the moment the local player fires. The impulse decays over a few hundred
// milliseconds, which reads as a kick followed by the shooter settling back on
// target. The angles are configurable so heavy weapons can kick harder.

#include "common.h"
#include "recoil.h"
#include <windows.h>
#include <math.h>

static ConVar s_kickEnable("hl2vru_recoil_kick", "1", FCVAR_ARCHIVE,
    "Apply a physical recoil kick to the local player's aim when firing");
static ConVar s_kickPitch("hl2vru_recoil_kick_pitch", "4.5", FCVAR_ARCHIVE,
    "Recoil kick: upward muzzle rise in degrees (0..30)");
static ConVar s_kick357Pitch("hl2vru_recoil_357_pitch", "8", FCVAR_ARCHIVE,
    "357 recoil: original HL2 ViewPunch pitch impulse in degrees (0..30)");
static ConVar s_kick357Yaw("hl2vru_recoil_357_yaw", "2", FCVAR_ARCHIVE,
    "357 recoil: original HL2 ViewPunch random yaw range in degrees (0..30)");
static ConVar s_kickYaw("hl2vru_recoil_kick_yaw", "1.2", FCVAR_ARCHIVE,
    "Recoil kick: random horizontal spread in degrees (0..30)");
static ConVar s_kickMs("hl2vru_recoil_kick_ms", "260", FCVAR_ARCHIVE,
    "Recoil kick: recovery time in milliseconds (40..2000)");
static ConVar s_kickDebug("hl2vru_recoil_kick_debug", "0", FCVAR_NONE,
    "Log recoil kick events");

static const float kPi = 3.14159265358979323846f;

static SRWLOCK s_lock = SRWLOCK_INIT;
// Recoil state is read/written on the client game thread only (NotifyShot from
// the tracer hook, AdjustEndpoint from the laser hooks). No lock needed; do not
// call these from another thread.
static bool s_active = false;
static ULONGLONG s_startMs = 0;
static float s_pitchDeg = 0.0f;
static float s_yawDeg = 0.0f;
static float s_durationMs = 260.0f;
static bool s_original357 = false;
static float s_pivot[3] = { 0.0f, 0.0f, 0.0f };
static unsigned s_shots = 0;

void Recoil_Register()
{
    // ConVars register themselves; this keeps the module's lifetime explicit.
    s_shots = 0;
}

void Recoil_Reset()
{
    AcquireSRWLockExclusive(&s_lock);
    s_active = false;
    s_startMs = 0;
    s_pitchDeg = 0.0f;
    s_yawDeg = 0.0f;
    s_original357 = false;
    ReleaseSRWLockExclusive(&s_lock);
}

static float WeaponScale(int weaponId)
{
    switch (weaponId)
    {
    case 1:  return 1.0f;  // .357 - the strongest hand cannon
    case 25: return 1.3f;  // shotgun
    case 4:  return 0.40f; // AR2
    case 27: return 0.30f; // SMG1
    case 22: return 0.45f; // pistol
    default: return 0.50f;
    }
}

static int s_currentWeapon = 1;
static unsigned long long s_lastShotMs = 0;

void Recoil_SetCurrentWeapon(int weaponId)
{
    if (weaponId > 0 && weaponId < 30)
        s_currentWeapon = weaponId;
}

int Recoil_CurrentWeapon()
{
    return s_currentWeapon;
}

// One trigger pull can spawn several tracers (shotgun pellets) or fire several
// bullets per second (SMG). Ignore kicks that arrive inside the weapon's cycle.
static float ShotCooldownMs(int weaponId)
{
    switch (weaponId)
    {
    case 25: return 400.0f; // shotgun: 7 pellets in one shot
    case 1:  return 240.0f; // .357
    case 22: return 130.0f; // pistol
    case 27: return 70.0f;  // SMG1
    case 4:  return 80.0f;  // AR2
    default: return 90.0f;
    }
}

void Recoil_NotifyShot(int weaponId, const float pivot[3])
{
    if (!s_kickEnable.GetBool())
        return;

    const bool original357 = (weaponId == 1);
    float scale = WeaponScale(weaponId);
    float pitch = original357
        ? Clamp(s_kick357Pitch.GetFloat(), 0.0f, 30.0f)
        : Clamp(s_kickPitch.GetFloat(), 0.0f, 30.0f) * scale;
    float yaw = original357
        ? Clamp(s_kick357Yaw.GetFloat(), 0.0f, 30.0f)
        : Clamp(s_kickYaw.GetFloat(), 0.0f, 30.0f) * scale;
    float duration = original357
        ? 1200.0f
        : Clamp(s_kickMs.GetFloat(), 40.0f, 2000.0f);
    if (pitch <= 0.0f && yaw <= 0.0f)
        return;

    unsigned long long now = GetTickCount64();
    float cooldown = ShotCooldownMs(weaponId);
    if (s_lastShotMs && now >= s_lastShotMs && (float)(now - s_lastShotMs) < cooldown)
        return;
    s_lastShotMs = now;

    // A small random horizontal component keeps repeated shots from stacking on
    // exactly the same spot, the way a real revolver wanders between shots.
    float side = yaw > 0.0f ? (((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f) * yaw : 0.0f;

    AcquireSRWLockExclusive(&s_lock);
    s_pitchDeg = pitch;
    s_yawDeg = side;
    s_durationMs = duration;
    s_original357 = original357;
    if (pivot)
    {
        s_pivot[0] = pivot[0];
        s_pivot[1] = pivot[1];
        s_pivot[2] = pivot[2];
    }
    s_startMs = now;
    s_active = true;
    s_shots++;
    ReleaseSRWLockExclusive(&s_lock);

    if (s_kickDebug.GetBool())
        LOG("recoil kick: weapon=%d pitch=%.2f yaw=%.2f ms=%.0f original357=%d pivot=(%.2f %.2f %.2f) shot=%u\n",
            weaponId, pitch, side, duration, original357 ? 1 : 0,
            s_pivot[0], s_pivot[1], s_pivot[2], s_shots);
}

// Original HL2 applies the .357 kick as a ViewPunch impulse. Source then
// drives that impulse through its damped punch spring (spring 65, damping 9),
// rather than simply decaying an initial peak toward zero.
static float Original357Angle(float impulseDeg, float elapsedMs)
{
    constexpr float kSpring = 65.0f;
    constexpr float kDamping = 9.0f;
    const float omega = sqrtf(kSpring);
    const float zeta = kDamping / (2.0f * omega);
    const float dampedOmega = omega * sqrtf(fmaxf(0.0f, 1.0f - zeta * zeta));
    const float velocity = impulseDeg * 20.0f; // Source ViewPunch velocity impulse
    const float t = elapsedMs / 1000.0f;
    return (velocity / dampedOmega) * expf(-zeta * omega * t) * sinf(dampedOmega * t);
}

void Recoil_CurrentAngles(float &pitchDeg, float &yawDeg)
{
    pitchDeg = 0.0f;
    yawDeg = 0.0f;
    if (!s_active)
        return;

    unsigned long long elapsed = GetTickCount64() - s_startMs;
    float duration = s_durationMs > 1.0f ? s_durationMs : 1.0f;
    float u = (float)elapsed / duration;
    if (u >= 1.0f)
        return;

    if (s_original357)
    {
        pitchDeg = Original357Angle(s_pitchDeg, (float)elapsed);
        yawDeg = Original357Angle(s_yawDeg, (float)elapsed);
        return;
    }

    float k = (1.0f - u) * (1.0f - u); // fast rise on the shot, smooth settle
    pitchDeg = s_pitchDeg * k;
    yawDeg = s_yawDeg * k;
}

bool Recoil_AdjustEndpoint(float endpoint[3])
{
    if (!s_kickEnable.GetBool() || !s_active)
        return false;

    float pitchDeg = 0.0f, yawDeg = 0.0f;
    Recoil_CurrentAngles(pitchDeg, yawDeg);
    if (pitchDeg == 0.0f && yawDeg == 0.0f)
    {
        s_active = false;
        return false;
    }

    float pitch = pitchDeg * kPi / 180.0f;
    float yaw = yawDeg * kPi / 180.0f;
    if (pitch == 0.0f && yaw == 0.0f)
        return false;

    float dx = endpoint[0] - s_pivot[0];
    float dy = endpoint[1] - s_pivot[1];
    float dz = endpoint[2] - s_pivot[2];
    float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 0.01f)
        return false;

    float x = dx / len, y = dy / len, z = dz / len;

    // Pitch up along the direction's vertical plane. Source is Z-up, so the
    // "up" component of the direction is simply z.
    float dotUp = z;
    float ux = -x * dotUp;
    float uy = -y * dotUp;
    float uz = 1.0f - z * dotUp;
    float ulen = sqrtf(ux * ux + uy * uy + uz * uz);
    if (ulen > 1e-4f)
    {
        ux /= ulen; uy /= ulen; uz /= ulen;
    }
    else
    {
        ux = 1.0f; uy = 0.0f; uz = 0.0f; // looking straight up/down
    }

    float cp = cosf(pitch), sp = sinf(pitch);
    float nx = x * cp + ux * sp;
    float ny = y * cp + uy * sp;
    float nz = z * cp + uz * sp;

    float cy = cosf(yaw), sy = sinf(yaw);
    float fx = nx * cy - ny * sy;
    float fy = nx * sy + ny * cy;
    float fz = nz;

    endpoint[0] = s_pivot[0] + fx * len;
    endpoint[1] = s_pivot[1] + fy * len;
    endpoint[2] = s_pivot[2] + fz * len;
    return true;
}

CON_COMMAND(hl2vru_test_recoil_kick, "(testing) fire a synthetic recoil kick from the player's eye position")
{
    float origin[3];
    if (!GetServerPlayerOrigin(origin))
    {
        Msg("[HL2VRU] test_recoil_kick: no server player\n");
        return;
    }
    origin[2] += 64.0f; // eye height
    Recoil_NotifyShot(1, origin);
    float pitch = 0.0f, yaw = 0.0f;
    Recoil_CurrentAngles(pitch, yaw);
    Msg("[HL2VRU] test_recoil_kick: requested pitch=%.2f yaw=%.2f\n", pitch, yaw);
}
