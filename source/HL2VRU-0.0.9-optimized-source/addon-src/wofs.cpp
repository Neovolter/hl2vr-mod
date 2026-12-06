// HL2VRU weapon offset / weight table: hlvr_internal_wofs_{f,r,u,wm,wm2h,wmts}_<id>
// wm = relative mass (higher = heavier), wm2h = two-hand mass factor,
// wmts = turn resistance (higher = rotates more slowly).
#include "common.h"
#include <string.h>
#include <stdio.h>

static const char *s_names[30] = {
    nullptr, "weapon_357", "weapon_alyxgun", "weapon_annabelle", "weapon_ar2", "weapon_binoculars",
    "weapon_brickbat", "weapon_bugbait", "weapon_citizenpackage", "weapon_citizensuitcase", "weapon_crossbow",
    "weapon_crowbar", "weapon_cubemap", "weapon_extinguisher", "weapon_flaregun", "weapon_frag",
    "weapon_gauss", "weapon_hopwire", "weapon_irifle", "weapon_oldmanharpoon", "weapon_physcannon",
    "weapon_physgun", "weapon_pistol", "weapon_proto1", "weapon_rpg", "weapon_shotgun",
    "weapon_slam", "weapon_smg1", "weapon_sniperrifle", "weapon_stunstick" };

// Index: 0 unused, 1..29 match s_names. Light guns stay near stock; the SMG is
// clearly heavier; long guns / launchers are the heaviest but still comfortable.
static const float s_defaultMass[30] = {
    0, 1.00f, 1.40f, 1.50f, 2.80f, 1.00f, 1.10f, 1.10f, 1.00f, 1.40f,
    2.50f, 1.10f, 1.00f, 1.40f, 1.20f, 1.20f, 2.60f, 1.50f, 2.60f, 2.40f,
    2.70f, 2.40f, 1.00f, 2.60f, 3.00f, 2.60f, 1.30f, 1.60f, 2.60f, 1.10f
};
static const float s_defaultTwoHand[30] = {
    0, 1.00f, 1.00f, 1.00f, 0.90f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f,
    0.90f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 0.90f, 1.00f, 0.90f, 0.90f,
    0.90f, 0.90f, 1.00f, 0.90f, 0.85f, 0.90f, 1.00f, 1.05f, 0.90f, 1.00f
};
static const float s_defaultTurnRes[30] = {
    0, 1.00f, 1.30f, 1.30f, 1.90f, 1.00f, 1.00f, 1.00f, 1.00f, 1.10f,
    1.70f, 1.10f, 1.00f, 1.20f, 1.20f, 1.20f, 1.90f, 1.30f, 1.90f, 1.80f,
    2.00f, 1.90f, 1.00f, 1.90f, 2.30f, 1.80f, 1.20f, 1.30f, 1.90f, 1.10f
};

static ConVar *s_cv[6][30];
static char s_cvNames[6][30][40];

void Wofs_Register()
{
    static const char *pre[6] = { "f", "r", "u", "wm", "wm2h", "wmts" };
    for (int k = 0; k < 6; k++)
        for (int i = 0; i < 30; i++)
        {
            sprintf(s_cvNames[k][i], "hlvr_internal_wofs_%s_%d", pre[k], i);
            if (g_pCVar->FindVar(s_cvNames[k][i]))
            {
                s_cv[k][i] = g_pCVar->FindVar(s_cvNames[k][i]);
                continue;
            }
            char value[32];
            if (k < 3)
                strcpy_s(value, "0");
            else
                sprintf_s(value, "%.6f", k == 3 ? s_defaultMass[i] :
                    (k == 4 ? s_defaultTwoHand[i] : s_defaultTurnRes[i]));
            s_cv[k][i] = new ConVar(s_cvNames[k][i], value, FCVAR_NONE);
        }
}

int Wofs_IdFromClassname(const char *cls)
{
    if (!cls)
        return -1;
    if (!strncmp(cls, "hlvr_", 5))
        cls += 5;
    for (int i = 1; i < 30; i++)
        if (!strcmp(cls, s_names[i]))
            return i;
    return -1;
}

const char *Wofs_ClassName(int id)
{
    return id > 0 && id < 30 ? s_names[id] : "";
}

ConVar *Wofs_Var(int field, int id)
{
    return field >= 0 && field < 6 && id >= 0 && id < 30 ? s_cv[field][id] : nullptr;
}

WofsEntry Wofs_Get(int id)
{
    WofsEntry e = { 0, 0, 0, 1, 1, 1 };
    if (id <= 0 || id >= 30 || !s_cv[0][id])
        return e;
    e.f = s_cv[0][id]->GetFloat();
    e.r = s_cv[1][id]->GetFloat();
    e.u = s_cv[2][id]->GetFloat();
    e.wm = s_cv[3][id]->GetFloat();
    e.wm2h = s_cv[4][id]->GetFloat();
    e.wmts = s_cv[5][id]->GetFloat();
    return e;
}
