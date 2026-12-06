#pragma once
#include "scan.h"

void Sight_Register();
void Sight_Reset();
bool Sight_Install(const ModuleInfo &client, CreateInterfaceFn engineFactory);
ConVar *Sight_Var(int field, int id);
bool Sight_AdjustEndpoint(void *self, const float *endpoint, float *out, uintptr_t caller);
void Sight_ClearVisualEndpoint();
bool Sight_CopyVisualEndpoint(void *target, float *out, bool visibleBeam);
