#pragma once
#include "scan.h"

// Add-on-only gameplay fixes: revolver recoil data and tracer origin.
bool Fixes_Install(const ModuleInfo &client, const ModuleInfo &server);
void Fixes_Shutdown();
void Fixes_Reset();
