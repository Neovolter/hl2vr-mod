// Definitions for SDK tier2/tier3 globals and functions that the addon links against.
// The SDK tier2/tier3 sources are not part of the build tree, so these are supplied here.
// Interfaces are looked up by version string from the engine factory first, then from the
// game modules that are already loaded in-process.
#include "common.h"
#include "interface.h"
#include "filesystem.h"
#include "mathlib/mathlib.h"
#include "materialsystem/imaterialsystem.h"
#include "tier3/tier3.h"
#include "vgui/IInput.h"
#include "vgui/IPanel.h"
#include "vgui/ISurface.h"
#include "vgui/IVGui.h"
#include "vgui/ILocalize.h"
#include "vgui/IScheme.h"
#include "vgui/ISystem.h"
#include <math.h>
#include <windows.h>

vgui::ISurface *g_pVGuiSurface = nullptr;
vgui::IInput *g_pVGuiInput = nullptr;
vgui::IVGui *g_pVGui = nullptr;
vgui::IPanel *g_pVGuiPanel = nullptr;
vgui::ILocalize *g_pVGuiLocalize = nullptr;
vgui::ISchemeManager *g_pVGuiSchemeManager = nullptr;
vgui::ISystem *g_pVGuiSystem = nullptr;
IFileSystem *g_pFullFileSystem = nullptr;
// Never set: the addon does not enable stereo render-to-framebuffer panels, which is the only
// vgui_controls path that dereferences this (Panel::PaintTraverse).
IMaterialSystem *materials = nullptr;

static void *FindInterface(CreateInterfaceFn *factories, int count, const char *name)
{
    for (int i = 0; i < count; ++i)
    {
        if (factories[i])
        {
            if (void *p = factories[i](name, nullptr))
                return p;
        }
    }
    static const char *const modules[] = {"vgui2.dll", "vguimatsurface.dll", "FileSystem_Stdio.dll"};
    for (const char *module : modules)
    {
        HMODULE h = GetModuleHandleA(module);
        if (!h)
            continue;
        auto fn = (CreateInterfaceFn)GetProcAddress(h, "CreateInterface");
        if (fn)
        {
            if (void *p = fn(name, nullptr))
                return p;
        }
    }
    return nullptr;
}

void ConnectTier3Libraries(CreateInterfaceFn *pFactoryList, int nFactoryCount)
{
    g_pVGuiSurface = (vgui::ISurface *)FindInterface(pFactoryList, nFactoryCount, VGUI_SURFACE_INTERFACE_VERSION);
    g_pVGuiInput = (vgui::IInput *)FindInterface(pFactoryList, nFactoryCount, VGUI_INPUT_INTERFACE_VERSION);
    g_pVGui = (vgui::IVGui *)FindInterface(pFactoryList, nFactoryCount, VGUI_IVGUI_INTERFACE_VERSION);
    g_pVGuiPanel = (vgui::IPanel *)FindInterface(pFactoryList, nFactoryCount, VGUI_PANEL_INTERFACE_VERSION);
    g_pVGuiLocalize = (vgui::ILocalize *)FindInterface(pFactoryList, nFactoryCount, VGUI_LOCALIZE_INTERFACE_VERSION);
    g_pVGuiSchemeManager = (vgui::ISchemeManager *)FindInterface(pFactoryList, nFactoryCount, VGUI_SCHEME_INTERFACE_VERSION);
    g_pVGuiSystem = (vgui::ISystem *)FindInterface(pFactoryList, nFactoryCount, VGUI_SYSTEM_INTERFACE_VERSION);
    g_pFullFileSystem = (IFileSystem *)FindInterface(pFactoryList, nFactoryCount, FILESYSTEM_INTERFACE_VERSION);
}

void DisconnectTier3Libraries()
{
    g_pVGuiSurface = nullptr;
    g_pVGuiInput = nullptr;
    g_pVGui = nullptr;
    g_pVGuiPanel = nullptr;
    g_pVGuiLocalize = nullptr;
    g_pVGuiSchemeManager = nullptr;
    g_pVGuiSystem = nullptr;
    g_pFullFileSystem = nullptr;
}

// Valve mathlib formulas (Bias/Gain). mathlib.cpp is not in the checkout.
float Bias(float x, float biasAmt)
{
    return powf(x, logf(biasAmt) / logf(0.5f));
}

float Gain(float x, float biasAmt)
{
    if (x < 0.5f)
        return 0.5f * Bias(2.0f * x, 1.0f - biasAmt);
    return 1.0f - 0.5f * Bias(2.0f - 2.0f * x, 1.0f - biasAmt);
}

// HushAsserts() is absent from the game's tier0.dll. vgui_controls (Panel.cpp, CDragDropHelperPanel)
// imports it through a pointer; the default behaviour is "do not hush".
static bool HushAssertsStub()
{
    return false;
}
extern "C" bool (*_imp__HushAsserts)() = &HushAssertsStub;
