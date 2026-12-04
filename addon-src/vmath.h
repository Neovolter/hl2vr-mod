#pragma once
// Minimal Source-compatible math (ported from Source SDK 2013 mathlib conventions)
#include <math.h>

struct V3 { float x, y, z; };
struct Q4 { float x, y, z, w; };

static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 operator+(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 operator-(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 operator*(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float Len(V3 a) { return sqrtf(Dot(a, a)); }
// HL2VRU normalises with "rsqrt(len^2 + 1e-10)" - same result for non-degenerate vectors
static inline V3 NormEps(V3 a) { float l2 = Dot(a, a) + 1e-10f; return a * (1.0f / sqrtf(l2)); }
static inline V3 LoadV(const float *p) { return v3(p[0], p[1], p[2]); }
static inline void StoreV(float *p, V3 v) { p[0] = v.x; p[1] = v.y; p[2] = v.z; }
static inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void AngleVectors(const float *ang, V3 *fwd, V3 *right, V3 *up);
void VectorAngles(V3 fwd, float *ang); // roll = 0
void AngleQuaternion(const float *ang, Q4 &q);
void QuaternionAngles(const Q4 &q, float *ang);
void QuaternionSlerp(const Q4 &p, const Q4 &q, float t, Q4 &qt);
void QuaternionApproachDeg(const Q4 &from, const Q4 &to, float maxDeg, Q4 &out);
