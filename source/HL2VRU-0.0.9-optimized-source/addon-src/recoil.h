#pragma once

// Physical recoil kick for the local player's weapons (recoil.cpp).
//
// HL2VR removes the stock view punch in VR, so a shot currently has no visible
// effect on where the weapon points. This module adds an angular kick that is
// applied to the laser endpoint, i.e. to the ray the game fires along. The
// .357 uses the original HL2 ViewPunch impulse and damped-spring recovery;
// other weapons retain the shorter configurable kick.

void Recoil_Register();
void Recoil_Reset();

// Called right after the local player fired. pivot is the muzzle position in
// world space; the kick rotates the aim around it.
void Recoil_NotifyShot(int weaponId, const float pivot[3]);

// Which weapon the local player currently holds (tracked from the laser code so
// the shared player-tracer hook can tell which weapon fired).
void Recoil_SetCurrentWeapon(int weaponId);
int Recoil_CurrentWeapon();

// Rotates endpoint around the pivot recorded by the last shot. Returns true when
// the endpoint was modified.
bool Recoil_AdjustEndpoint(float endpoint[3]);

// Current kick in degrees (0/0 when idle) - used by diagnostics and the HUD.
void Recoil_CurrentAngles(float &pitchDeg, float &yawDeg);
