#include "vmath.h"

static const float kPI = 3.14159265358979323846f;
static inline float D2R(float d) { return d * (kPI / 180.0f); }
static inline float R2D(float r) { return r * (180.0f / kPI); }

void AngleVectors(const float *ang, V3 *fwd, V3 *right, V3 *up)
{
    float sp = sinf(D2R(ang[0])), cp = cosf(D2R(ang[0]));
    float sy = sinf(D2R(ang[1])), cy = cosf(D2R(ang[1]));
    float sr = sinf(D2R(ang[2])), cr = cosf(D2R(ang[2]));
    if (fwd) *fwd = v3(cp * cy, cp * sy, -sp);
    if (right) *right = v3(-1 * sr * sp * cy + -1 * cr * -sy, -1 * sr * sp * sy + -1 * cr * cy, -1 * sr * cp);
    if (up) *up = v3(cr * sp * cy + -sr * -sy, cr * sp * sy + -sr * cy, cr * cp);
}

void VectorAngles(V3 f, float *ang)
{
    float yaw, pitch;
    if (f.y == 0 && f.x == 0)
    {
        yaw = 0;
        pitch = (f.z > 0) ? 270.0f : 90.0f;
    }
    else
    {
        yaw = atan2f(f.y, f.x) * 180.0f / kPI;
        if (yaw < 0) yaw += 360;
        float tmp = sqrtf(f.x * f.x + f.y * f.y);
        pitch = atan2f(-f.z, tmp) * 180.0f / kPI;
        if (pitch < 0) pitch += 360;
    }
    ang[0] = pitch; ang[1] = yaw; ang[2] = 0;
}

void AngleQuaternion(const float *a, Q4 &q)
{
    float sy = sinf(D2R(a[1]) * 0.5f), cy = cosf(D2R(a[1]) * 0.5f);
    float sp = sinf(D2R(a[0]) * 0.5f), cp = cosf(D2R(a[0]) * 0.5f);
    float sr = sinf(D2R(a[2]) * 0.5f), cr = cosf(D2R(a[2]) * 0.5f);
    float srXcp = sr * cp, crXsp = cr * sp;
    q.x = srXcp * cy - crXsp * sy;
    q.y = crXsp * cy + srXcp * sy;
    float crXcp = cr * cp, srXsp = sr * sp;
    q.z = crXcp * sy - srXsp * cy;
    q.w = crXcp * cy + srXsp * sy;
}

void QuaternionAngles(const Q4 &q, float *ang)
{
    float m00 = 1.0f - 2.0f * q.y * q.y - 2.0f * q.z * q.z;
    float m10 = 2.0f * q.x * q.y + 2.0f * q.w * q.z;
    float m20 = 2.0f * q.x * q.z - 2.0f * q.w * q.y;
    float m01 = 2.0f * q.x * q.y - 2.0f * q.w * q.z;
    float m11 = 1.0f - 2.0f * q.x * q.x - 2.0f * q.z * q.z;
    float m21 = 2.0f * q.y * q.z + 2.0f * q.w * q.x;
    float m22 = 1.0f - 2.0f * q.x * q.x - 2.0f * q.y * q.y;
    float xyDist = sqrtf(m00 * m00 + m10 * m10);
    if (xyDist > 0.001f)
    {
        ang[1] = R2D(atan2f(m10, m00));
        ang[0] = R2D(atan2f(-m20, xyDist));
        ang[2] = R2D(atan2f(m21, m22));
    }
    else
    {
        ang[1] = R2D(atan2f(-m01, m11));
        ang[0] = R2D(atan2f(-m20, xyDist));
        ang[2] = 0;
    }
}

static void QuaternionAlign(const Q4 &p, const Q4 &q, Q4 &qt)
{
    const float *pp = &p.x, *qq = &q.x;
    float a = 0, b = 0;
    for (int i = 0; i < 4; i++)
    {
        a += (pp[i] - qq[i]) * (pp[i] - qq[i]);
        b += (pp[i] + qq[i]) * (pp[i] + qq[i]);
    }
    float *o = &qt.x;
    if (a > b) for (int i = 0; i < 4; i++) o[i] = -qq[i];
    else for (int i = 0; i < 4; i++) o[i] = qq[i];
}

static void QuaternionSlerpNoAlign(const Q4 &p, const Q4 &q, float t, Q4 &qt)
{
    const float *pp = &p.x, *qq = &q.x;
    float *o = &qt.x;
    float cosom = pp[0] * qq[0] + pp[1] * qq[1] + pp[2] * qq[2] + pp[3] * qq[3];
    float sclp, sclq;
    if ((1.0f + cosom) > 0.000001f)
    {
        if ((1.0f - cosom) > 0.000001f)
        {
            float omega = acosf(cosom), sinom = sinf(omega);
            sclp = sinf((1.0f - t) * omega) / sinom;
            sclq = sinf(t * omega) / sinom;
        }
        else { sclp = 1.0f - t; sclq = t; }
        for (int i = 0; i < 4; i++) o[i] = sclp * pp[i] + sclq * qq[i];
    }
    else
    {
        o[0] = -qq[1]; o[1] = qq[0]; o[2] = -qq[3]; o[3] = qq[2];
        sclp = sinf((1.0f - t) * (0.5f * kPI));
        sclq = sinf(t * (0.5f * kPI));
        for (int i = 0; i < 3; i++) o[i] = sclp * pp[i] + sclq * o[i];
    }
}

void QuaternionSlerp(const Q4 &p, const Q4 &q, float t, Q4 &qt)
{
    Q4 q2;
    QuaternionAlign(p, q, q2);
    QuaternionSlerpNoAlign(p, q2, t, qt);
}

static void QuaternionMult(const Q4 &p, const Q4 &q, Q4 &qt)
{
    Q4 q2;
    QuaternionAlign(p, q, q2);
    qt.x = p.x * q2.w + p.y * q2.z - p.z * q2.y + p.w * q2.x;
    qt.y = -p.x * q2.z + p.y * q2.w + p.z * q2.x + p.w * q2.y;
    qt.z = p.x * q2.y - p.y * q2.x + p.z * q2.w + p.w * q2.z;
    qt.w = -p.x * q2.x - p.y * q2.y - p.z * q2.z + p.w * q2.w;
}

// HL2VRU: rotate 'from' towards 'to' by at most maxDeg degrees (QuaternionAngleDiff + slerp)
void QuaternionApproachDeg(const Q4 &from, const Q4 &to, float maxDeg, Q4 &out)
{
    Q4 inv = { -to.x, -to.y, -to.z, to.w }, diff;
    QuaternionMult(from, inv, diff);
    float s = sqrtf(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
    if (s > 1.0f) s = 1.0f;
    float angle = R2D(2.0f * asinf(s));
    if (angle == 0.0f) { out = from; return; }
    float t = maxDeg / angle;
    if (t > 1.0f) t = 1.0f;
    QuaternionSlerp(from, to, t, out);
}
