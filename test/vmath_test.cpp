// Standalone vmath parity test (Phase 2 / L1). No game, no VR.
// Build: cl /nologo /O2 /EHsc /std:c++17 vmath_test.cpp vmath.cpp /I... (see README in this folder)
#include "vmath.h"
#include <stdio.h>
#include <math.h>

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char *name, double detail = 0.0)
{
    if (ok) { g_pass++; printf("PASS %s\n", name); }
    else { g_fail++; printf("FAIL %s (detail=%.6f)\n", name, detail); }
}
static bool Near(float a, float b, float eps = 1e-4f) { return fabsf(a - b) <= eps; }
static bool NearV(V3 a, V3 b, float eps = 1e-4f) { return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps); }

int main()
{
    // Len/Dot/NormEps
    Check(Near(Len(v3(3, 4, 0)), 5.0f), "Len 3-4-5");
    Check(Near(Dot(v3(1, 2, 3), v3(4, 5, 6)), 32.0f), "Dot 1,2,3 . 4,5,6 = 32");
    {
        V3 n = NormEps(v3(0, 0, 5));
        Check(NearV(n, v3(0, 0, 1.0f), 1e-5f) && Near(Len(n), 1.0f, 1e-5f), "NormEps unit");
        V3 z = NormEps(v3(0, 0, 0));
        Check(Near(Len(z), 0.0f, 1e-3f) || fabsf(z.x + z.y + z.z) < 1e-3f, "NormEps zero -> ~zero");
    }
    // AngleVectors
    {
        float a0[3] = { 0, 0, 0 }; V3 f, r, u; AngleVectors(a0, &f, &r, &u);
        // Source convention (Z-up): fwd x up = right, so identity right is -Y.
        Check(NearV(f, v3(1, 0, 0)) && NearV(r, v3(0, -1, 0)) && NearV(u, v3(0, 0, 1)), "AngleVectors identity");
        float a90[3] = { 0, 90, 0 }; AngleVectors(a90, &f, &r, &u);
        Check(NearV(f, v3(0, 1, 0)) && NearV(r, v3(1, 0, 0)), "AngleVectors yaw90");
        float ap[3] = { 90, 0, 0 }; AngleVectors(ap, &f, &r, &u);
        Check(NearV(f, v3(0, 0, -1)), "AngleVectors pitch90 -> fwd down -Z");
        // orthonormality
        Check(Near(Dot(f, r), 0.0f) && Near(Dot(f, u), 0.0f) && Near(Dot(r, u), 0.0f), "AngleVectors orthogonal");
        Check(Near(Len(f), 1.0f) && Near(Len(r), 1.0f) && Near(Len(u), 1.0f), "AngleVectors unit");
    }
    // VectorAngles inverse
    {
        float a[3] = { 20, 135, 0 }; V3 f; AngleVectors(a, &f, nullptr, nullptr);
        float b[3]; VectorAngles(f, b);
        Check(Near(b[0], 20.0f, 1e-3f) && Near(b[1], 135.0f, 1e-3f) && Near(b[2], 0.0f, 1e-5f), "VectorAngles roundtrip pitch/yaw");
        float c[3]; VectorAngles(v3(1, 0, 0), c);
        Check(Near(c[0], 0.0f, 1e-4f) && Near(c[1], 0.0f, 1e-4f), "VectorAngles +X");
        VectorAngles(v3(0, 0, 1), c);
        Check(Near(c[0], 270.0f, 1e-4f), "VectorAngles +Z -> pitch 270");
    }
    // Quaternion roundtrip + slerp
    {
        float a[3] = { 10, 45, 5 }; Q4 q; AngleQuaternion(a, q);
        float qn = sqrtf(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
        Check(Near(qn, 1.0f), "AngleQuaternion unit");
        float b[3]; QuaternionAngles(q, b);
        // QuaternionAngles uses absolute yaw; compare via forward vectors instead (robust to wrap)
        V3 f1, f2; float a2[3]; StoreV(a2, v3(b[0], b[1], b[2]));
        AngleVectors(a, &f1, nullptr, nullptr); AngleVectors(a2, &f2, nullptr, nullptr);
        Check(NearV(f1, f2, 1e-3f), "Quaternion roundtrip forward matches");

        float c[3] = { 0, 90, 0 }; Q4 q2; AngleQuaternion(c, q2);
        Q4 mid; QuaternionSlerp(q, q2, 0.5f, mid);
        float m3[3]; QuaternionAngles(mid, m3);
        Check(m3[1] > 20.0f && m3[1] < 80.0f, "QuaternionSlerp midpoint yaw between");
        Q4 same; QuaternionSlerp(q, q, 0.5f, same);
        Check(Near(same.x, q.x) && Near(same.w, q.w), "QuaternionSlerp identical -> identical");
        Q4 app; QuaternionApproachDeg(q, q2, 0.0f, app);
        Check(Near(app.x, q.x) && Near(app.w, q.w), "QuaternionApproachDeg 0deg -> from");
        Q4 full; QuaternionApproachDeg(q, q2, 360.0f, full);
        V3 ff, fu; float fu3[3]; QuaternionAngles(full, fu3); AngleVectors(fu3, &ff, nullptr, nullptr);
        float c2[3] = { 0, 90, 0 }; AngleVectors(c2, &fu, nullptr, nullptr);
        Check(NearV(ff, fu, 1e-3f), "QuaternionApproachDeg full -> to");
    }
    printf("vmath_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
