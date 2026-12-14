#include "common.h"
#include "menu.h"
#include "sight.h"
#include "vgui_controls/EditablePanel.h"
#include "eiface.h"
#include "cdll_int.h"
#include "ienginevgui.h"

// Legacy Source SDK names VEngineVGui001 as its current interface.
#ifndef VENGINE_VGUI_VERSION_OLD
#define VENGINE_VGUI_VERSION_OLD VENGINE_VGUI_VERSION
#endif

#include "vgui/IVGui.h"
#include "vgui/IPanel.h"
#include "vgui/ISurface.h"
#include "vgui/IInput.h"
#include "vgui/IScheme.h"
#include "vgui_controls/Controls.h"
#include "vgui_controls/Panel.h"
#include "vgui_controls/Frame.h"
#include "vgui_controls/PropertyDialog.h"
#include "vgui_controls/PropertySheet.h"
#include "vgui_controls/PropertyPage.h"
#include "vgui_controls/Label.h"
#include "vgui_controls/Button.h"
#include "vgui_controls/CheckButton.h"
#include "vgui_controls/Slider.h"
#include "vgui_controls/ComboBox.h"
#include "vgui_controls/TextEntry.h"
#include "tier3/tier3.h"
#include <windows.h>
#include <string>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <float.h>

#undef GetClassName
#undef CreateFont
#undef PropertySheet

int g_nYou_Must_Add_Public_Vgui_Controls_Vgui_ControlsCpp_To_Your_Project = 0;

namespace
{
static IVEngineClient *s_engineClient = nullptr;
class Refreshable
{
public:
    virtual ~Refreshable() {}
    virtual void Refresh() = 0;
    virtual void FocusFirst() {}
};

static const Color kMenuText(235, 239, 245, 255);
static const Color kMenuAccent(255, 205, 92, 255);
static const Color kMenuBackground(45, 50, 60, 255);
static const Color kMenuControl(42, 46, 53, 255);
static const Color kMenuHover(58, 76, 99, 255);
static vgui::HFont s_menuFont = vgui::INVALID_FONT;
static vgui::HFont s_menuBoldFont = vgui::INVALID_FONT;
#ifdef HL2VRU_DIAG
static volatile LONG s_uiDumpRequested = 0;
static ConVar s_menuTestSkipSightPage("hl2vru_menu_test_skip_sight_page", "0", FCVAR_NONE);
static ConVar s_menuTestSkipSightSnapshot("hl2vru_menu_test_skip_sight_snapshot", "0", FCVAR_NONE);
#endif

static vgui::HFont MenuFont(bool bold)
{
    vgui::HFont &font = bold ? s_menuBoldFont : s_menuFont;
    if (font == vgui::INVALID_FONT)
    {
        font = vgui::surface()->CreateFont();
        if (!vgui::surface()->SetFontGlyphSet(font, "Tahoma", bold ? 22 : 19,
            bold ? 700 : 400, 0, 0, vgui::ISurface::FONTFLAG_ANTIALIAS, 32, 255))
            font = vgui::INVALID_FONT;
    }
    return font;
}

class MenuLabel : public vgui::Label
{
    DECLARE_CLASS_SIMPLE(MenuLabel, vgui::Label);
public:
    MenuLabel(vgui::Panel *parent, const char *name, const char *text,
        const Color &color = kMenuText)
        : BaseClass(parent, name, text), m_color(color)
    {
    }

    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        SetFgColor(m_color);
    }

private:
    Color m_color;
};

class MenuTextEntry : public vgui::TextEntry
{
    DECLARE_CLASS_SIMPLE(MenuTextEntry, vgui::TextEntry);
public:
    MenuTextEntry(vgui::Panel *parent, const char *name)
        : BaseClass(parent, name)
    {
    }

    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetFgColor(Color(20, 22, 26, 255));
        SetBgColor(Color(238, 241, 245, 255));
        SetFont(MenuFont(false));
    }
};

class MenuCheckButton : public vgui::CheckButton
{
    DECLARE_CLASS_SIMPLE(MenuCheckButton, vgui::CheckButton);
public:
    MenuCheckButton(vgui::Panel *parent, const char *name, const char *text)
        : BaseClass(parent, name, text)
    {
    }

    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetEnabled(true);
        SetAlpha(255);
        SetFgColor(kMenuText);
        SetDefaultColor(kMenuText, Color(0, 0, 0, 0));
        SetArmedColor(kMenuText, kMenuHover);
        SetDepressedColor(kMenuAccent, kMenuHover);
        SetBgColor(Color(0, 0, 0, 0));
        SetPaintBackgroundEnabled(false);
        SetFont(MenuFont(false));
    }
};

static void StyleLabel(vgui::Label *label, const Color &color = kMenuText, bool bold = false)
{
    label->SetPaintBackgroundEnabled(false);
    label->SetFgColor(color);
    vgui::HFont font = MenuFont(bold);
    label->SetFont(font);
}

static void StyleButton(vgui::Button *button)
{
    vgui::HFont font = MenuFont(false);
    if (font != vgui::INVALID_FONT)
        button->SetFont(font);
    button->SetFgColor(kMenuText);
    button->SetDefaultColor(kMenuText, kMenuControl);
    button->SetArmedColor(Color(255, 255, 255, 255), kMenuHover);
    button->SetDepressedColor(kMenuAccent, kMenuHover);
    button->SetButtonBorderEnabled(true);
}

template <class Control>
static void StyleInput(Control *control)
{
    vgui::HFont font = MenuFont(false);
    if (font != vgui::INVALID_FONT)
        control->SetFont(font);
}

class CvarCheck : public Refreshable
{
public:
    CvarCheck(vgui::CheckButton *button, const char *cvarName)
        : m_button(button), m_cvar(cvarName, false) {}

    void Refresh() override
    {
        m_button->SetSelected(m_cvar.IsValid() && m_cvar.GetBool());
    }

    void Apply()
    {
        if (m_cvar.IsValid())
            m_cvar.SetValue(m_button->IsSelected());
    }

    bool Matches(vgui::Panel *panel) const { return panel == m_button; }

private:
    vgui::CheckButton *m_button;
    ConVarRef m_cvar;
};

class CvarSlider : public Refreshable
{
public:
    CvarSlider(vgui::Slider *slider, const char *cvarName, int scale, vgui::Label *valueLabel)
        : m_slider(slider), m_cvar(cvarName, false), m_scale(scale), m_valueLabel(valueLabel) {}

    void Refresh() override
    {
        if (!m_cvar.IsValid())
            return;
        int minValue, maxValue;
        m_slider->GetRange(minValue, maxValue);
        float value = Clamp(m_cvar.GetFloat(), (float)minValue / m_scale, (float)maxValue / m_scale);
        m_slider->SetValue((int)floorf(value * m_scale + 0.5f), false);
        UpdateLabel(value);
    }

    void Apply()
    {
        if (!m_cvar.IsValid())
            return;
        float value = (float)m_slider->GetValue() / m_scale;
        m_cvar.SetValue(value);
        UpdateLabel(value);
    }

    bool Matches(vgui::Panel *panel) const { return panel == m_slider; }

private:
    void UpdateLabel(float value)
    {
        if (!m_valueLabel)
            return;
        char text[32];
        sprintf_s(text, "%.3f", value);
        m_valueLabel->SetText(text);
    }

    vgui::Slider *m_slider;
    ConVarRef m_cvar;
    int m_scale;
    vgui::Label *m_valueLabel;
};

class SettingsPage : public vgui::EditablePanel, public virtual vgui::IForceVirtualInheritancePanel, public Refreshable
{
    DECLARE_CLASS_SIMPLE(SettingsPage, EditablePanel);
public:
    SettingsPage(vgui::Panel *parent, const char *name, const char *title)
        : vgui::EditablePanel(parent, name)
    {
        m_title = new vgui::Label(this, "Title", title);
        StyleLabel(m_title, kMenuAccent, true);
        m_title->SetPos(0, 0);
        m_title->SetSize(500, 28);
        SetFgColor(kMenuText);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
    }

    ~SettingsPage()
    {
        for (Refreshable *binding : m_bindings)
            delete binding;
    }

    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        SetFgColor(kMenuText);
    }

    void AddBool(const char *text, const char *cvarName, std::vector<Refreshable *> &refresh)
    {
        auto *control = new MenuCheckButton(this, cvarName, text);
        StyleButton(control);
        control->SetSelectedColor(kMenuAccent, kMenuHover);
        control->SetKeyBoardInputEnabled(true);
        control->SetMouseInputEnabled(true);
        control->SetTabPosition(m_nextTabPosition++);
        auto *binding = new CvarCheck(control, cvarName);
        binding->Refresh();
        control->AddActionSignalTarget(this);
        m_checks.push_back(binding);
        m_bindings.push_back(binding);
        m_rows.push_back({ control, RowButton });
        m_settings.push_back(cvarName);
        refresh.push_back(binding);
    }

    void AddSlider(const char *text, const char *cvarName, float minValue, float maxValue,
        float step, std::vector<Refreshable *> &refresh)
    {
        int row = (int)m_rows.size();
        char controlName[64];
        sprintf_s(controlName, "Label%d", row);
        auto *label = new vgui::Label(this, controlName, text);
        StyleLabel(label);
        m_rows.push_back({ label, RowLabel });

        sprintf_s(controlName, "ValueLabel%d", row);
        m_valueLabels.push_back(new vgui::Label(this, controlName, ""));
        StyleLabel(m_valueLabels.back(), kMenuAccent);
        m_rows.push_back({ m_valueLabels.back(), RowValueLabel });

        sprintf_s(controlName, "Slider%d", row);
        auto *slider = new vgui::Slider(this, controlName);
        slider->SetFgColor(kMenuText);
        slider->SetBgColor(kMenuControl);
        slider->SetKeyBoardInputEnabled(true);
        slider->SetMouseInputEnabled(true);
        slider->SetTabPosition(m_nextTabPosition++);
        int scale = Clamp((int)floorf(1.0f / step + 0.5f), 1, 1000);
        slider->SetRange((int)floorf(minValue * scale + 0.5f),
            (int)ceilf(maxValue * scale - 0.5f));
        slider->SetNumTicks(10);
        char left[32], right[32];
        sprintf_s(left, "%g", minValue);
        sprintf_s(right, "%g", maxValue);
        slider->SetTickCaptions(left, right);
        auto *binding = new CvarSlider(slider, cvarName, scale, m_valueLabels.back());
        binding->Refresh();
        slider->AddActionSignalTarget(this);
        m_sliders.push_back(binding);
        m_bindings.push_back(binding);
        m_rows.push_back({ slider, RowSlider });
        m_settings.push_back(cvarName);
        refresh.push_back(binding);
    }

    void AddInfo(const char *text)
    {
        m_info = new vgui::Label(this, "Info", text);
        StyleLabel(m_info, Color(185, 192, 203, 255));
        m_info->SetPos(0, 380);
        m_info->SetSize(760, 76);
        m_info->SetWrap(true);
    }

    void AddDefaultsButton()
    {
        m_defaults = new vgui::Button(this, "Defaults", "Load page defaults", this, "Defaults");
        StyleButton(m_defaults);
        m_defaults->SetKeyBoardInputEnabled(true);
        m_defaults->SetMouseInputEnabled(true);
        m_defaults->SetTabPosition(m_nextTabPosition++);
        m_defaults->SetPos(520, 0);
        m_defaults->SetSize(160, 26);
    }

    void Refresh() override
    {
        for (Refreshable *binding : m_bindings)
            binding->Refresh();
    }

    void FocusFirst() override
    {
        for (const Row &row : m_rows)
        {
            if (row.kind == RowButton || row.kind == RowSlider)
            {
                row.panel->RequestFocus();
                return;
            }
        }
    }

    MESSAGE_FUNC(OnResetData, "ResetData")
    {
        Refresh();
    }

    MESSAGE_FUNC_PARAMS(OnCheckChanged, "CheckButtonChecked", params)
    {
        vgui::Panel *panel = (vgui::Panel *)params->GetPtr("panel");
        for (CvarCheck *binding : m_checks)
            if (binding->Matches(panel))
                binding->Apply();
    }

    MESSAGE_FUNC_PARAMS(OnSliderMoved, "SliderMoved", params)
    {
        vgui::Panel *panel = (vgui::Panel *)params->GetPtr("panel");
        for (CvarSlider *binding : m_sliders)
            if (binding->Matches(panel))
                binding->Apply();
    }

    void OnCommand(const char *command) override
    {
        if (!strcmp(command, "Defaults"))
        {
            for (const char *name : m_settings)
                if (ConVar *value = g_pCVar->FindVar(name))
                    value->SetValue(value->GetDefault());
            Refresh();
        }
        else
            vgui::Panel::OnCommand(command);
    }

protected:
    void OnSizeChanged(int wide, int tall) override
    {
        vgui::Panel::OnSizeChanged(wide, tall);
    }

    void PerformLayout() override
    {
        vgui::Panel::PerformLayout();
        int y = 38;
        for (size_t i = 0; i < m_rows.size(); ++i)
        {
            const Row &row = m_rows[i];
            switch (row.kind)
            {
            case RowSlider:
                row.panel->SetPos(260, y);
                row.panel->SetSize(GetWide() - 360, 26);
                y += 32;
                break;
            case RowButton:
                row.panel->SetPos(0, y);
                row.panel->SetSize(GetWide(), 26);
                y += 32;
                break;
            case RowLabel:
                row.panel->SetPos(0, y + 2);
                row.panel->SetSize(250, 26);
                break;
            case RowValueLabel:
                row.panel->SetPos(GetWide() - 100, y + 2);
                row.panel->SetSize(100, 26);
                break;
            }
        }
        if (m_info)
            m_info->SetBounds(0, y + 8, max(1, GetWide() - 10), max(32, GetTall() - y - 16));
    }

private:
    enum RowKind { RowButton, RowSlider, RowLabel, RowValueLabel };
    struct Row { vgui::Panel *panel; RowKind kind; };
    vgui::Label *m_title = nullptr;
    vgui::Label *m_info = nullptr;
    vgui::Button *m_defaults = nullptr;
    std::vector<Row> m_rows;
    std::vector<vgui::Label *> m_valueLabels;
    std::vector<Refreshable *> m_bindings;
    std::vector<CvarCheck *> m_checks;
    std::vector<CvarSlider *> m_sliders;
    std::vector<const char *> m_settings;
    int m_nextTabPosition = 1;
};

class WeaponCycleButton : public vgui::Button
{
    DECLARE_CLASS_SIMPLE(WeaponCycleButton, vgui::Button);
public:
    WeaponCycleButton(vgui::Panel *parent, const char *name, int id)
        : BaseClass(parent, name, ""), m_id(id)
    {
        SetCommand("CycleWeapon");
        UpdateText();
    }

    int GetWeaponId() const { return m_id; }

    void SetWeaponId(int id)
    {
        if (id >= 1 && id < 30)
        {
            m_id = id;
            UpdateText();
        }
    }

    void OnCommand(const char *command) override
    {
        if (!stricmp(command, "CycleWeapon"))
        {
            int next = m_id + 1;
            if (next >= 30)
                next = 1;
            SetWeaponId(next);
            PostActionSignal(new KeyValues("WeaponChanged"));
            return;
        }
        BaseClass::OnCommand(command);
    }

private:
    void UpdateText()
    {
        const char *name = Wofs_ClassName(m_id);
        if (name && !strncmp(name, "weapon_", 7))
            name += 7;
        char text[96];
        sprintf_s(text, "Weapon: %s", name && *name ? name : "Unknown");
        SetText(text);
    }

    int m_id;
};

class WeaponOffsetPage : public vgui::EditablePanel, public virtual vgui::IForceVirtualInheritancePanel, public Refreshable
{
    DECLARE_CLASS_SIMPLE(WeaponOffsetPage, EditablePanel);
public:
    WeaponOffsetPage(vgui::Panel *parent)
        : vgui::EditablePanel(parent, "OffsetsPage")
    {
        m_title = new vgui::Label(this, "Title", "Per-weapon hand offsets and weight");
        StyleLabel(m_title, kMenuAccent, true);
        m_title->SetPos(0, 0);
        m_title->SetSize(680, 28);
        SetFgColor(kMenuText);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        m_weapon = new WeaponCycleButton(this, "Weapon", 1);
        StyleButton(m_weapon);
        m_weapon->SetKeyBoardInputEnabled(true);
        m_weapon->SetMouseInputEnabled(true);
        m_weapon->SetTabPosition(1);
        m_weapon->SetPos(0, 36);
        m_weapon->SetSize(260, 26);

        static const char *fieldNames[6] = { "Forward", "Right", "Up", "Mass", "Two-hand factor", "Turn resistance" };
        for (int field = 0; field < 6; ++field)
        {
            char name[32];
            sprintf_s(name, "FieldLabel%d", field);
            m_labels[field] = new vgui::Label(this, name, fieldNames[field]);
            StyleLabel(m_labels[field]);
            m_labels[field]->SetPos(0, 82 + field * 38);
            m_labels[field]->SetSize(210, 26);
            sprintf_s(name, "Field%d", field);
            m_fields[field] = new MenuTextEntry(this, name);
            StyleInput(m_fields[field]);
            m_fields[field]->SetFgColor(Color(20, 22, 26, 255));
            m_fields[field]->SetBgColor(Color(238, 241, 245, 255));
            m_fields[field]->SetKeyBoardInputEnabled(true);
            m_fields[field]->SetMouseInputEnabled(true);
            m_fields[field]->SetTabPosition(field + 2);
            m_fields[field]->SetPos(220, 78 + field * 38);
            m_fields[field]->SetSize(120, 28);
        }
        m_apply = new vgui::Button(this, "ApplyOffsets", "Apply weapon", this, "ApplyOffsets");
        StyleButton(m_apply);
        m_apply->SetKeyBoardInputEnabled(true);
        m_apply->SetMouseInputEnabled(true);
        m_apply->SetTabPosition(8);
        m_apply->SetPos(0, 324);
        m_apply->SetSize(140, 28);
        m_reload = new vgui::Button(this, "ReloadOffsets", "Reload values", this, "ReloadOffsets");
        StyleButton(m_reload);
        m_reload->SetKeyBoardInputEnabled(true);
        m_reload->SetMouseInputEnabled(true);
        m_reload->SetTabPosition(9);
        m_reload->SetPos(150, 324);
        m_reload->SetSize(140, 28);
        m_status = new vgui::Label(this, "OffsetStatus", "Values apply to the selected weapon only.");
        StyleLabel(m_status, Color(185, 192, 203, 255));
        m_status->SetPos(310, 326);
        m_status->SetSize(450, 26);
        Refresh();
    }

    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        SetFgColor(kMenuText);
    }

    void FocusFirst() override
    {
        m_weapon->RequestFocus();
    }

#ifdef HL2VRU_DIAG
    void LogStateForDiagnostics()
    {
        char values[6][64] = {};
        for (int field = 0; field < 6; ++field)
            m_fields[field]->GetText(values[field], sizeof(values[field]));
        LOG("offset page state: id=%d f=\"%s\" r=\"%s\" u=\"%s\" wm=\"%s\" wm2h=\"%s\" wmts=\"%s\"\n",
            m_weapon->GetWeaponId(), values[0], values[1], values[2], values[3], values[4], values[5]);
    }

    void SelectWeaponForDiagnostics(int id)
    {
        if (id >= 1 && id < 30)
            m_weapon->SetWeaponId(id);
        Refresh();
        m_weapon->RequestFocus();
    }

    void FocusFieldForDiagnostics(int field)
    {
        if (field >= 0 && field < 6)
            m_fields[field]->RequestFocus();
    }
#endif

    void Refresh() override
    {
        int id = m_weapon->GetWeaponId();
        for (int field = 0; field < 6; ++field)
        {
            ConVar *value = Wofs_Var(field, id);
            char text[40];
            if (value)
                sprintf_s(text, "%.6f", value->GetFloat());
            else
                sprintf_s(text, "-");
            m_fields[field]->SetText(text);
        }
    }

    MESSAGE_FUNC(OnWeaponChanged, "WeaponChanged")
    {
        Refresh();
    }

    MESSAGE_FUNC(OnApplyChanges, "ApplyChanges")
    {
        ApplyFields();
    }

    MESSAGE_FUNC(OnResetData, "ResetData")
    {
        Refresh();
    }

    void OnCommand(const char *command) override
    {
        if (!strcmp(command, "ApplyOffsets"))
            ApplyFields();
        else if (!strcmp(command, "ReloadOffsets"))
            Refresh();
        else
            vgui::Panel::OnCommand(command);
    }

protected:
    void OnSizeChanged(int wide, int tall) override
    {
        vgui::Panel::OnSizeChanged(wide, tall);
    }

private:
    static const char *DisplayName(int id)
    {
        const char *name = Wofs_ClassName(id);
        return name && !strncmp(name, "weapon_", 7) ? name + 7 : name;
    }

    void ApplyFields()
    {
        float values[6];
        for (int field = 0; field < 6; ++field)
        {
            char text[64];
            m_fields[field]->GetText(text, sizeof(text));
            char *end = nullptr;
            errno = 0;
            float value = (float)strtod(text, &end);
            while (end && (*end == ' ' || *end == '\t')) ++end;
            float minValue = field < 3 ? -20.0f : 0.0f;
            float maxValue = field < 3 ? 20.0f : 20.0f;
            if (errno || end == text || !end || *end || !isfinite(value) || value < minValue || value > maxValue)
            {
                m_status->SetText("Invalid value. Offsets: -20..20; mass and factors: 0..20.");
                return;
            }
            values[field] = value;
        }
        int id = m_weapon->GetWeaponId();
        for (int field = 0; field < 6; ++field)
            if (ConVar *value = Wofs_Var(field, id))
                value->SetValue(values[field]);
        m_status->SetText("Weapon values updated. Use Apply to save.");
        Refresh();
    }

    vgui::Label *m_title = nullptr;
    WeaponCycleButton *m_weapon = nullptr;
    vgui::Label *m_labels[6] = {};
    vgui::TextEntry *m_fields[6] = {};
    vgui::Button *m_apply = nullptr;
    vgui::Button *m_reload = nullptr;
    vgui::Label *m_status = nullptr;
};

class SightPage : public vgui::EditablePanel, public virtual vgui::IForceVirtualInheritancePanel, public Refreshable
{
    DECLARE_CLASS_SIMPLE(SightPage, EditablePanel);
public:
    SightPage(vgui::Panel *parent)
        : vgui::EditablePanel(parent, "SightPage")
    {
        m_title = new vgui::Label(this, "Title", "Physical sight / laser alignment");
        StyleLabel(m_title, kMenuAccent, true);
        m_title->SetPos(0, 0);
        m_title->SetSize(680, 28);
        SetFgColor(kMenuText);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);

        m_weapon = new WeaponCycleButton(this, "SightWeapon", 1);
        StyleButton(m_weapon);
        m_weapon->SetKeyBoardInputEnabled(true);
        m_weapon->SetMouseInputEnabled(true);
        m_weapon->SetTabPosition(1);
        m_weapon->SetPos(0, 36);
        m_weapon->SetSize(260, 26);

        m_enabled = new MenuCheckButton(this, "SightEnabled", "Enable correction for selected weapon");
        StyleButton(m_enabled);
        m_enabled->SetSelectedColor(kMenuAccent, kMenuHover);
        m_enabled->SetKeyBoardInputEnabled(true);
        m_enabled->SetMouseInputEnabled(true);
        m_enabled->SetTabPosition(2);
        m_enabled->SetPos(0, 78);
        m_enabled->SetSize(760, 28);
        m_enabled->AddActionSignalTarget(this);

        static const char *fieldNames[4] = {
            "Turn beam right (degrees, - = left)", "Raise beam (degrees, - = lower)",
            "Move beam left (degrees, 0 to 5)", "Move beam higher (degrees, 0 to 5)" };
        for (int field = 0; field < 4; ++field)
        {
            char name[32];
            sprintf_s(name, "SightLabel%d", field);
            m_labels[field] = new vgui::Label(this, name, fieldNames[field]);
            StyleLabel(m_labels[field]);
            m_labels[field]->SetPos(0, 122 + field * 38);
            m_labels[field]->SetSize(370, 26);
            sprintf_s(name, "SightField%d", field);
            m_fields[field] = new MenuTextEntry(this, name);
            StyleInput(m_fields[field]);
            m_fields[field]->SetFgColor(Color(20, 22, 26, 255));
            m_fields[field]->SetBgColor(Color(238, 241, 245, 255));
            m_fields[field]->SetKeyBoardInputEnabled(true);
            m_fields[field]->SetMouseInputEnabled(true);
            m_fields[field]->SetTabPosition(field + 3);
            m_fields[field]->SetPos(380, 118 + field * 38);
            m_fields[field]->SetSize(120, 28);
        }

        m_apply = new vgui::Button(this, "ApplySight", "Apply weapon", this, "ApplySight");
        StyleButton(m_apply);
        m_apply->SetKeyBoardInputEnabled(true);
        m_apply->SetMouseInputEnabled(true);
        m_apply->SetTabPosition(7);
        m_apply->SetPos(0, 274);
        m_apply->SetSize(140, 28);
        m_reset = new vgui::Button(this, "ResetSight", "Reset selected", this, "ResetSight");
        StyleButton(m_reset);
        m_reset->SetKeyBoardInputEnabled(true);
        m_reset->SetMouseInputEnabled(true);
        m_reset->SetTabPosition(8);
        m_reset->SetPos(150, 274);
        m_reset->SetSize(150, 28);

        m_info = new vgui::Label(this, "SightInfo",
            "Aligns the visible laser with the physical sight reticle.\n"
            "Only enable for the weapon model you actually use. Small steps (0.1 degree) are best.\n"
            "Visible laser only: firing and hit traces are unchanged.\n"
            "Reset before switching to vanilla weapons. All corrections start disabled at zero.");
        StyleLabel(m_info, Color(185, 192, 203, 255));
        m_info->SetPos(0, 312);
        m_info->SetSize(760, 88);

        m_status = new vgui::Label(this, "SightStatus", "Values apply to the selected weapon only.");
        StyleLabel(m_status, Color(185, 192, 203, 255));
        m_status->SetPos(0, 404);
        m_status->SetSize(760, 40);
        Refresh();
    }

protected:
    void OnSizeChanged(int wide, int tall) override
    {
        vgui::Panel::OnSizeChanged(wide, tall);
    }

public:
    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        SetFgColor(kMenuText);
    }

    void FocusFirst() override
    {
        m_weapon->RequestFocus();
    }

#ifdef HL2VRU_DIAG
    void LogStateForDiagnostics()
    {
        char right[64] = {};
        char up[64] = {};
        m_fields[0]->GetText(right, sizeof(right));
        m_fields[1]->GetText(up, sizeof(up));
        LOG("sight page state: id=%d enabled=%d editable=%d right=\"%s\" up=\"%s\"\n",
            m_weapon->GetWeaponId(), (int)m_enabled->IsSelected(),
            (int)m_fields[0]->IsEditable(), right, up);
    }

    void SelectWeaponForDiagnostics(int id)
    {
        if (id >= 1 && id < 30)
            m_weapon->SetWeaponId(id);
        Refresh();
        m_weapon->RequestFocus();
    }

    void FocusFieldForDiagnostics(int field)
    {
        if (field >= 0 && field < 4)
            m_fields[field]->RequestFocus();
    }
#endif

    void Refresh() override
    {
        int id = m_weapon->GetWeaponId();
        ConVar *enabled = Sight_Var(0, id);
        // SetSelected posts CheckButtonChecked even for programmatic refreshes.
        m_enabled->RemoveActionSignalTarget(this);
        m_enabled->SetSelected(enabled && enabled->GetBool());
        m_enabled->AddActionSignalTarget(this);
        for (int field = 0; field < 4; ++field)
        {
            ConVar *value = Sight_Var(field + 1, id);
            char text[40];
            if (value)
                sprintf_s(text, "%.6f", value->GetFloat());
            else
                sprintf_s(text, "-");
            m_fields[field]->SetText(text);
        }
    }

    MESSAGE_FUNC(OnWeaponChanged, "WeaponChanged")
    {
        Refresh();
    }

    MESSAGE_FUNC_PARAMS(OnCheckChanged, "CheckButtonChecked", params)
    {
        if ((vgui::Panel *)params->GetPtr("panel") == m_enabled)
            ApplyFields();
    }

    MESSAGE_FUNC(OnResetData, "ResetData")
    {
        Refresh();
    }

    void OnCommand(const char *command) override
    {
        if (!strcmp(command, "ApplySight"))
            ApplyFields();
        else if (!strcmp(command, "ResetSight"))
        {
            int id = m_weapon->GetWeaponId();
            for (int field = 0; field < 5; ++field)
                if (ConVar *value = Sight_Var(field, id))
                    value->SetValue(field == 0 ? 0 : 0.0f);
            m_status->SetText("Selected weapon reset. Use Apply to save.");
            Refresh();
        }
        else
            vgui::Panel::OnCommand(command);
    }

private:
    static const char *DisplayName(int id)
    {
        const char *name = Wofs_ClassName(id);
        return name && !strncmp(name, "weapon_", 7) ? name + 7 : name;
    }

    void ApplyFields()
    {
        float values[4];
        for (int field = 0; field < 4; ++field)
        {
            char text[64];
            m_fields[field]->GetText(text, sizeof(text));
            char *end = nullptr;
            errno = 0;
            float value = (float)strtod(text, &end);
            while (end && (*end == ' ' || *end == '\t')) ++end;
            float low = field < 2 ? -5.0f : 0.0f;
            if (errno || end == text || !end || *end || !isfinite(value) || value < low || value > 5.0f)
            {
                m_status->SetText(field < 2 ? "Invalid value. Enter a finite angle from -5 to 5 degrees."
                                            : "Invalid value. Enter a finite angle from 0 to 5 degrees.");
                return;
            }
            values[field] = value;
        }
        int id = m_weapon->GetWeaponId();
        if (ConVar *enabled = Sight_Var(0, id))
            enabled->SetValue(m_enabled->IsSelected());
        for (int field = 0; field < 4; ++field)
            if (ConVar *value = Sight_Var(field + 1, id))
                value->SetValue(values[field]);
        m_status->SetText("Weapon values updated. Use Apply to save.");
        Refresh();
    }

    vgui::Label *m_title = nullptr;
    WeaponCycleButton *m_weapon = nullptr;
    vgui::CheckButton *m_enabled = nullptr;
    vgui::Label *m_labels[4] = {};
    vgui::TextEntry *m_fields[4] = {};
    vgui::Button *m_apply = nullptr;
    vgui::Button *m_reset = nullptr;
    vgui::Label *m_info = nullptr;
    vgui::Label *m_status = nullptr;
};

struct SavedValue
{
    std::string name;
    std::string value;
};

static const char *s_settingNames[] = {
    "hl2vru_pose_enable", "hl2vru_weapon_offsets", "hl2vru_debug",
    "hl2vru_recoil_restore", "hl2vru_tracer_fix",
    "hlvr_weight_enabled", "hlvr_weight_accmult", "hlvr_weight_blend_ang", "hlvr_weight_blend_pos",
    "hlvr_weight_boundaryradius", "hlvr_weight_maxacc", "hlvr_weight_maxvel", "hlvr_weight_minvel", "hlvr_weight_mult",
    "hlvr_weight_turn_speed", "hlvr_weight_veldampen", "hlvr_virtualstock_strength",
    "hlvr_virtualstock_offset_fwd", "hlvr_virtualstock_offset_right", "hlvr_virtualstock_offset_up",
    "hlvr_virtualstock_max_shoulder_dist", "hlvr_virtualstock_lock_roll", "hlvr_control_grip_holster_mode",
    "hlvr_allow_generic_melee", "sk_plr_dmg_melee_generic", "hl2vru_melee_speed_hand",
    "hl2vru_melee_speed_weapon", "hl2vru_melee_speed_controller",
    "hl2vru_recoil_357_vmin", "hl2vru_recoil_357_vmax", "hl2vru_recoil_357_pitch", "hl2vru_recoil_357_yaw",
    "hl2vru_weight_realtime_dt",
    "hl2vru_recoil_kick", "hl2vru_recoil_kick_pitch", "hl2vru_recoil_kick_yaw", "hl2vru_recoil_kick_ms"
};

static std::vector<SavedValue> CaptureValues()
{
    std::vector<SavedValue> values;
    for (const char *name : s_settingNames)
        if (ConVar *value = g_pCVar->FindVar(name))
            values.push_back({ name, value->GetString() });
    for (int field = 0; field < 6; ++field)
        for (int id = 0; id < 30; ++id)
            if (ConVar *value = Wofs_Var(field, id))
                values.push_back({ value->GetName(), value->GetString() });
#ifdef HL2VRU_DIAG
    if (!s_menuTestSkipSightSnapshot.GetBool())
#endif
    {
        for (int field = 0; field < 5; ++field)
            for (int id = 0; id < 30; ++id)
                if (ConVar *value = Sight_Var(field, id))
                    values.push_back({ value->GetName(), value->GetString() });
    }
    return values;
}

static void RestoreValues(const std::vector<SavedValue> &values)
{
    for (const SavedValue &saved : values)
        if (ConVar *value = g_pCVar->FindVar(saved.name.c_str()))
            value->SetValue(saved.value.c_str());
}

static bool ReadConfigFile(const char *path, std::string &content, bool &exists)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        DWORD error = GetLastError();
        exists = false;
        content.clear();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    exists = true;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024)
    {
        CloseHandle(file);
        return false;
    }
    content.resize((size_t)size.QuadPart);
    DWORD read = 0;
    bool ok = content.empty() ||
        ReadFile(file, &content[0], (DWORD)content.size(), &read, nullptr) != 0 && read == content.size();
    CloseHandle(file);
    return ok;
}

static std::string UpdateConfigContent(const char *path, const std::vector<SavedValue> &values,
    bool appendSettingsExec)
{
    std::string existing;
    bool exists = false;
    if (!ReadConfigFile(path, existing, exists))
        return std::string();
    std::string output;
    std::vector<bool> written(values.size(), false);
    size_t position = 0;
    while (position < existing.size())
    {
        size_t end = existing.find('\n', position);
        if (end == std::string::npos)
            end = existing.size();
        std::string line = existing.substr(position, end - position);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        position = end + 1;
        size_t first = line.find_first_not_of(" \t\r");
        std::string trimmed = first == std::string::npos ? std::string() : line.substr(first);
        if (trimmed == "// HL2VRU settings updated by the in-game menu." ||
            trimmed == "// HL2VRU settings generated by the in-game menu.")
            continue;
        if (first != std::string::npos && line.compare(first, 2, "//") != 0)
        {
            size_t tokenEnd = line.find_first_of(" \t\r", first);
            std::string token = line.substr(first, tokenEnd == std::string::npos ?
                std::string::npos : tokenEnd - first);
            bool removeSettingsExec = appendSettingsExec && token == "exec" &&
                line.find("hl2vru_settings.cfg") != std::string::npos;
            bool replaced = false;
            for (size_t i = 0; i < values.size(); ++i)
            {
                if (token != values[i].name)
                    continue;
                if (written[i])
                {
                    replaced = true;
                    break;
                }
                written[i] = true;
                output += values[i].name + " \"" + values[i].value + "\"";
                size_t comment = line.find("//");
                size_t semicolon = line.find(';');
                if (semicolon != std::string::npos && (comment == std::string::npos || semicolon < comment))
                    comment = semicolon;
                if (comment != std::string::npos)
                {
                    output += " ";
                    output += line.substr(comment);
                }
                output += '\n';
                replaced = true;
                break;
            }
            if (replaced || removeSettingsExec)
                continue;
        }
        output += line;
        output += '\n';
    }
    for (size_t i = 0; i < values.size(); ++i)
        if (!written[i])
            output += values[i].name + " \"" + values[i].value + "\"\n";
    if (appendSettingsExec)
        output += "exec hl2vru_settings.cfg\n";
    output.insert(0, exists ? "// HL2VRU settings updated by the in-game menu.\n" :
        "// HL2VRU settings generated by the in-game menu.\n");
    return output;
}

static bool WriteTempFile(const char *path, const std::string &content, std::string &tempPath,
    const char *suffix = ".hl2vru.tmp")
{
    tempPath = std::string(path) + suffix;
    HANDLE file = CreateFileA(tempPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    bool ok = WriteFile(file, content.data(), (DWORD)content.size(), &written, nullptr) &&
        written == content.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok)
        DeleteFileA(tempPath.c_str());
    return ok;
}

static bool ConfigPath(const char *filename, char *path, size_t pathSize)
{
    auto *engine = (IVEngineServer *)g_Game.engineServer;
    if (!engine)
        return false;
    char gameDir[512];
    engine->GetGameDir(gameDir, sizeof(gameDir));
    return sprintf_s(path, pathSize, "%s\\cfg\\%s", gameDir, filename) > 0;
}

static bool SaveValues()
{
    char settingsPath[600], offsetsPath[600];
    if (!ConfigPath("hl2vru_settings.cfg", settingsPath, sizeof(settingsPath)) ||
        !ConfigPath("hl2vru_wofs.cfg", offsetsPath, sizeof(offsetsPath)))
        return false;

    std::string oldSettings, oldOffsets;
    bool settingsExisted = false, offsetsExisted = false;
    if (!ReadConfigFile(settingsPath, oldSettings, settingsExisted) ||
        !ReadConfigFile(offsetsPath, oldOffsets, offsetsExisted))
        return false;

    std::vector<SavedValue> settingsValues;
    for (const char *name : s_settingNames)
        if (ConVar *value = g_pCVar->FindVar(name))
            settingsValues.push_back({ name, value->GetString() });
    for (int field = 0; field < 5; ++field)
        for (int id = 0; id < 30; ++id)
            if (ConVar *value = Sight_Var(field, id))
                settingsValues.push_back({ value->GetName(), value->GetString() });

    std::vector<SavedValue> offsetValues;
    for (int id = 29; id >= 0; --id)
        for (int field = 0; field < 6; ++field)
            if (ConVar *value = Wofs_Var(field, id))
            {
                char number[64];
                sprintf_s(number, "%.9g", value->GetFloat());
                offsetValues.push_back({ value->GetName(), number });
            }

    std::string settings = UpdateConfigContent(settingsPath, settingsValues, false);
    std::string offsets = UpdateConfigContent(offsetsPath, offsetValues, true);
    if (settings.empty() || offsets.empty())
        return false;

    std::string settingsTemp, offsetsTemp, settingsBackup;
    if (!WriteTempFile(settingsPath, settings, settingsTemp) ||
        !WriteTempFile(offsetsPath, offsets, offsetsTemp) ||
        (settingsExisted && !WriteTempFile(settingsPath, oldSettings, settingsBackup, ".hl2vru.rollback")))
    {
        DeleteFileA(settingsTemp.c_str());
        DeleteFileA(offsetsTemp.c_str());
        DeleteFileA(settingsBackup.c_str());
        return false;
    }

    if (!MoveFileExA(settingsTemp.c_str(), settingsPath,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileA(settingsTemp.c_str());
        DeleteFileA(offsetsTemp.c_str());
        DeleteFileA(settingsBackup.c_str());
        return false;
    }
    if (MoveFileExA(offsetsTemp.c_str(), offsetsPath,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileA(settingsBackup.c_str());
        return true;
    }

    DeleteFileA(offsetsTemp.c_str());
    if (settingsExisted)
    {
        if (!MoveFileExA(settingsBackup.c_str(), settingsPath,
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            LOGW("settings rollback failed; recovery copy remains at %s\n", settingsBackup.c_str());
    }
    else
        DeleteFileA(settingsPath);
    return false;
}

#ifdef HL2VRU_DIAG
static void LogMenuState();
#endif

class MenuDialog : public vgui::PropertyDialog, public virtual vgui::IForceVirtualInheritancePanel
{
    DECLARE_CLASS_SIMPLE(MenuDialog, PropertyDialog);
public:
    MenuDialog(vgui::Panel *parent)
        : vgui::PropertyDialog(parent, "HL2VRUMenu"), m_snapshot(CaptureValues())
    {
        SetScheme("ClientScheme");
        SetFgColor(kMenuText);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        SetTitle("HL2VRU Settings", true);
        SetTitleBarVisible(false);
        m_header = new MenuLabel(this, "MenuHeader", "HL2VRU Settings", kMenuAccent);
        StyleLabel(m_header, kMenuAccent, true);
        m_header->SetPaintBackgroundEnabled(true);
        m_header->SetBgColor(kMenuBackground);
        m_backdrop = new vgui::Panel(this, "MenuBackdrop");
        m_backdrop->SetPaintBackgroundEnabled(true);
        m_backdrop->SetBgColor(kMenuBackground);
        m_backdrop->SetZPos(-1000);
        m_backdrop->SetMouseInputEnabled(false);
        SetSize(840, 680);
        SetDeleteSelfOnClose(false);
        SetCloseButtonVisible(false);
        SetMinimizeButtonVisible(false);
        SetMaximizeButtonVisible(false);
        SetOKButtonVisible(false);
        SetApplyButtonText("Apply");
        SetCancelButtonText("Cancel");
        SetApplyButtonVisible(true);
        GetPropertySheet()->SetKBNavigationEnabled(true);
        GetPropertySheet()->SetBgColor(kMenuBackground);
        StyleButton(dynamic_cast<vgui::Button *>(FindChildByName("ApplyButton")));
        StyleButton(dynamic_cast<vgui::Button *>(FindChildByName("CancelButton")));

        auto *general = new SettingsPage(GetPropertySheet(), "GeneralPage", "General");
        general->AddBool("Enable HL2VRU pose features", "hl2vru_pose_enable", m_refresh);
        general->AddBool("Apply per-weapon hand offsets", "hl2vru_weapon_offsets", m_refresh);
        general->AddBool("Restore revolver recoil", "hl2vru_recoil_restore", m_refresh);
        general->AddBool("Physical recoil kick", "hl2vru_recoil_kick", m_refresh);
        general->AddSlider("Recoil kick strength (deg)", "hl2vru_recoil_kick_pitch", 0.0f, 15.0f, 0.1f, m_refresh);
        general->AddSlider("Revolver kick (deg)", "hl2vru_recoil_357_pitch", 0.0f, 15.0f, 0.1f, m_refresh);
        general->AddBool("Align revolver tracer", "hl2vru_tracer_fix", m_refresh);
        general->AddInfo("Open this menu from the main or pause menu, or with hl2vru_menu. Changes are live; Apply saves and closes.\nRevolver fixes take effect on the next shot / weapon pickup.\nCancel restores the values from when this menu was opened.");
        general->AddDefaultsButton();
        GetPropertySheet()->AddPage(general, "General");

        auto *weight = new SettingsPage(GetPropertySheet(), "WeightPage", "Weapon weight");
        weight->AddBool("Enable weight simulation", "hlvr_weight_enabled", m_refresh);
        weight->AddBool("Frame-rate independent client weight", "hl2vru_weight_realtime_dt", m_refresh);
        weight->AddSlider("Overall strength", "hlvr_weight_mult", 0.0f, 10.0f, 0.01f, m_refresh);
        weight->AddSlider("Positional inertia", "hlvr_weight_blend_pos", 0.0f, 1.0f, 0.01f, m_refresh);
        weight->AddSlider("Turning inertia", "hlvr_weight_blend_ang", 0.0f, 1.0f, 0.01f, m_refresh);
        weight->AddInfo("Per-weapon mass is set on the Weapon offsets page.\n1 = almost stock, 1.6 = SMG, 2.5-3 = heavy guns.");
        weight->AddDefaultsButton();
        GetPropertySheet()->AddPage(weight, "Weight");

        auto *stock = new SettingsPage(GetPropertySheet(), "StockPage", "Virtual stock");
        stock->AddSlider("Strength", "hlvr_virtualstock_strength", 0.0f, 1.0f, 0.01f, m_refresh);
        stock->AddSlider("Shoulder forward offset", "hlvr_virtualstock_offset_fwd", -20.0f, 20.0f, 0.1f, m_refresh);
        stock->AddSlider("Shoulder right offset", "hlvr_virtualstock_offset_right", -20.0f, 20.0f, 0.1f, m_refresh);
        stock->AddSlider("Shoulder up offset", "hlvr_virtualstock_offset_up", -20.0f, 20.0f, 0.1f, m_refresh);
        stock->AddSlider("Maximum shoulder distance", "hlvr_virtualstock_max_shoulder_dist", 0.0f, 64.0f, 0.1f, m_refresh);
        stock->AddBool("Lock wrist roll", "hlvr_virtualstock_lock_roll", m_refresh);
        stock->AddDefaultsButton();
        GetPropertySheet()->AddPage(stock, "Virtual Stock");

        auto *grip = new SettingsPage(GetPropertySheet(), "GripPage", "Grip and melee");
        grip->AddBool("Grip-holster weapons", "hlvr_control_grip_holster_mode", m_refresh);
        grip->AddBool("Universal melee", "hlvr_allow_generic_melee", m_refresh);
        grip->AddSlider("Melee damage", "sk_plr_dmg_melee_generic", 0.0f, 50.0f, 0.5f, m_refresh);
        grip->AddSlider("Empty-hand swing speed", "hl2vru_melee_speed_hand", 0.0f, 400.0f, 1.0f, m_refresh);
        grip->AddSlider("Weapon-tip swing speed", "hl2vru_melee_speed_weapon", 0.0f, 500.0f, 1.0f, m_refresh);
        grip->AddSlider("Controller swing speed", "hl2vru_melee_speed_controller", 0.0f, 400.0f, 1.0f, m_refresh);
        grip->AddInfo("Lower swing speeds make melee easier to trigger. Higher values require faster, more deliberate swings.");
        grip->AddDefaultsButton();
        GetPropertySheet()->AddPage(grip, "Grip / Melee");

#ifdef HL2VRU_DIAG
        if (!s_menuTestSkipSightPage.GetBool())
#endif
        {
            auto *sight = new SightPage(GetPropertySheet());
            m_refresh.push_back(sight);
            GetPropertySheet()->AddPage(sight, "Sight / Laser");
        }

        m_offsets = new WeaponOffsetPage(GetPropertySheet());
        m_refresh.push_back(m_offsets);
        GetPropertySheet()->AddPage(m_offsets, "Weapon Offsets");

        auto *diagnostics = new SettingsPage(GetPropertySheet(), "DiagnosticsPage", "Diagnostics");
        diagnostics->AddBool("Show add-on diagnostics", "hl2vru_debug", m_refresh);
        diagnostics->AddInfo("HL2VRU add-on version " HL2VRU_ADDON_VERSION "\nResetting pose state can clear a transient tracking interruption without restarting.");
        m_resetState = new vgui::Button(diagnostics, "ResetState", "Reset pose state", this, "ResetState");
        StyleButton(m_resetState);
        m_resetState->SetPos(0, 300);
        m_resetState->SetSize(180, 28);
        GetPropertySheet()->AddPage(diagnostics, "Diagnostics");

        m_status = new MenuLabel(this, "MenuStatus", "Changes are live. Apply saves and closes; Cancel restores this session.", Color(185, 192, 203, 255));
        StyleLabel(m_status, Color(185, 192, 203, 255));
        m_status->SetPaintBackgroundEnabled(true);
        m_status->SetBgColor(kMenuBackground);
        Refresh();
        EnableApplyButton(true);
    }

    void PerformLayout() override
    {
        // PropertyDialog::PerformLayout assumes the frame title bar is visible;
        // its hidden-title path leaves the client-area y coordinate uninitialized.
        // Lay out the frame, then place the sheet and Apply/Cancel controls explicitly.
        vgui::Frame::PerformLayout();
        if (vgui::Panel *button = FindChildByName("ApplyButton", true))
            button->SetBounds(GetWide() - 168, GetTall() - 100, 72, 24);
        if (vgui::Panel *button = FindChildByName("CancelButton", true))
            button->SetBounds(GetWide() - 88, GetTall() - 100, 72, 24);
        // The game can reshow PropertyDialog's default OK/Save button during layout.
        // Keep the settings UI limited to its explicit Apply and Cancel actions.
        if (vgui::Panel *button = FindChildByName("OKButton", true))
            button->SetVisible(false);
        if (vgui::Panel *button = FindChildByName("ApplyButton", true))
        {
            button->SetVisible(true);
            button->MoveToFront();
        }
        if (vgui::Panel *button = FindChildByName("CancelButton", true))
        {
            button->SetVisible(true);
            button->MoveToFront();
        }
        // Modern HL2VR exposes a tab-font setter; older SDKs retain the engine's tab font.
#ifndef HL2VRU_LEGACY_SDK
        if (vgui::HFont tabFont = MenuFont(false); tabFont != vgui::INVALID_FONT)
            GetPropertySheet()->SetTabFont(tabFont);
#endif
        int x = 0, y = 0, wide = GetWide(), tall = GetTall();
        if (m_backdrop)
            m_backdrop->SetBounds(0, 0, GetWide(), GetTall());
        if (m_header)
            m_header->SetBounds(x + 10, y + 3, wide - 20, 26);
        GetPropertySheet()->SetBounds(x, y + 32, wide, tall - 32 - 88);
        m_status->SetBounds(x + 10, y + tall - 56, wide - 20, 20);
    }

    void Refresh()
    {
        for (Refreshable *control : m_refresh)
            control->Refresh();
    }

    void SetStatus(const char *text)
    {
        if (m_status)
            m_status->SetText(text);
    }

#ifdef HL2VRU_DIAG
    void DispatchKeyForDiagnostics(vgui::KeyCode code)
    {
        OnKeyCodePressed(code);
    }

#endif

    void ApplySchemeSettings(vgui::IScheme *scheme) override
    {
        BaseClass::ApplySchemeSettings(scheme);
        SetBgColor(kMenuBackground);
        SetPaintBackgroundEnabled(true);
        SetAlpha(255);
        if (GetPropertySheet())
        {
            GetPropertySheet()->SetBgColor(kMenuBackground);
            GetPropertySheet()->SetPaintBackgroundEnabled(true);
        }
    }

protected:
    void Paint() override
    {
#ifdef HL2VRU_DIAG
        if (!m_paintLogged)
        {
            LOG("menu paint: observed\n");
            m_paintLogged = true;
        }
#endif
        vgui::PropertyDialog::Paint();
    }

#ifdef HL2VRU_DIAG
    void OnKeyCodePressed(vgui::KeyCode code) override
    {
        LOG("menu key pressed: code=%d\n", (int)code);
        switch (code)
        {
        case KEY_F1:
            if (vgui::Panel *page = FindChildByName("OffsetsPage", true))
            {
                GetPropertySheet()->SetActivePage(page);
                if (auto *offsets = dynamic_cast<WeaponOffsetPage *>(page))
                    offsets->SelectWeaponForDiagnostics(22);
            }
            return;
        case KEY_F2:
            if (vgui::Panel *page = FindChildByName("SightPage", true))
            {
                GetPropertySheet()->SetActivePage(page);
                if (auto *sight = dynamic_cast<SightPage *>(page))
                    sight->SelectWeaponForDiagnostics(22);
            }
            return;
        case KEY_F3:
            if (auto *sight = dynamic_cast<SightPage *>(GetActivePage()))
                sight->FocusFieldForDiagnostics(0);
            else if (auto *offsets = dynamic_cast<WeaponOffsetPage *>(GetActivePage()))
                offsets->FocusFieldForDiagnostics(0);
            return;
        case KEY_F4:
            if (auto *sight = dynamic_cast<SightPage *>(GetActivePage()))
                sight->FocusFieldForDiagnostics(1);
            else if (auto *offsets = dynamic_cast<WeaponOffsetPage *>(GetActivePage()))
                offsets->FocusFieldForDiagnostics(1);
            return;
        case KEY_F5:
            if (vgui::Panel *panel = FindChildByName("SightEnabled", true)) panel->RequestFocus();
            return;
        case KEY_F6:
            if (dynamic_cast<SightPage *>(GetActivePage()))
            {
                if (vgui::Panel *panel = FindChildByName("ApplySight", true)) panel->RequestFocus();
            }
            else if (vgui::Panel *panel = FindChildByName("ApplyOffsets", true))
                panel->RequestFocus();
            return;
        case KEY_F7:
            if (dynamic_cast<SightPage *>(GetActivePage()))
            {
                if (vgui::Panel *panel = FindChildByName("ResetSight", true)) panel->RequestFocus();
            }
            else if (vgui::Panel *panel = FindChildByName("ReloadOffsets", true))
                panel->RequestFocus();
            return;
        case KEY_F8:
        case KEY_F9:
            if (vgui::Panel *panel = FindChildByName("ApplyButton", true)) panel->RequestFocus();
            return;
        case KEY_F10:
            if (vgui::Panel *panel = FindChildByName("CancelButton", true)) panel->RequestFocus();
            return;
        case KEY_F11:
            if (auto *sight = dynamic_cast<SightPage *>(FindChildByName("SightPage", true)))
                sight->LogStateForDiagnostics();
            if (auto *offsets = dynamic_cast<WeaponOffsetPage *>(FindChildByName("OffsetsPage", true)))
                offsets->LogStateForDiagnostics();
            LogMenuState();
            return;
        case KEY_F12:
            ReleaseModalSurface();
            return;
        default:
            break;
        }
        vgui::PropertyDialog::OnKeyCodePressed(code);
    }
#endif

    bool OnOK(bool applyOnly) override
    {
        if (!SaveValues())
        {
            SetStatus("Save failed. Check write access to the game cfg folder.");
            return false;
        }
        m_saved = true;
        SetStatus("Settings saved.");
        if (!applyOnly)
            ReleaseModalSurface();
        return true;
    }

    bool CancelChanges()
    {
        RestoreValues(m_snapshot);
        Refresh();
        if (m_saved && !SaveValues())
        {
            SetStatus("Could not restore previous saved values. Check cfg write access.");
            return false;
        }
        m_saved = false;
        SetStatus("Changes cancelled.");
        return true;
    }

    void OnCancel() override
    {
        if (CancelChanges())
            ReleaseModalSurface();
    }

    void OnCommand(const char *command) override
    {
        if (!stricmp(command, "Cancel"))
        {
            if (CancelChanges())
            {
                ReleaseModalSurface();
                Close();
            }
        }
        else if (!stricmp(command, "Apply"))
        {
            if (OnOK(true))
            {
                ReleaseModalSurface();
                Close();
            }
        }
        else if (!strcmp(command, "ResetState"))
        {
            Pose_Reset();
            SvFeat_Reset();
            SetStatus("Pose state reset.");
        }
        else
            vgui::PropertyDialog::OnCommand(command);
    }

private:
    void ReleaseModalSurface()
    {
        if (vgui::input()->GetAppModalSurface() == GetVPanel())
            vgui::input()->ReleaseAppModalSurface();
    }

    std::vector<Refreshable *> m_refresh;
    std::vector<SavedValue> m_snapshot;
#ifdef HL2VRU_DIAG
    bool m_paintLogged = false;
#endif
    bool m_saved = false;
    WeaponOffsetPage *m_offsets = nullptr;
    vgui::Button *m_resetState = nullptr;
    vgui::Label *m_status = nullptr;
    vgui::Label *m_header = nullptr;
    vgui::Panel *m_backdrop = nullptr;
};

static void Menu_ToggleNow();



static volatile LONG s_openRequested = 0;
static volatile LONG s_pendingOptionsOpen = 0;
static vgui::VPANEL s_cachedOptions = 0;
static ULONGLONG s_pendingOptionsSince = 0;
static const ULONGLONG kPendingOptionsTimeoutMs = 5000;
#ifdef HL2VRU_DIAG
static volatile LONG s_stateRequested = 0;
#endif
static IEngineVGui *s_engineVgui = nullptr;
static MenuDialog *s_dialog = nullptr;
static bool s_vguiReady = false;
static class MenuShortcutButton *s_shortcut = nullptr;
#ifdef HL2VRU_DIAG
static vgui::PropertyPage *s_nativeTestPage = nullptr;
#endif
#ifdef HL2VRU_DIAG
static volatile LONG s_diagSequenceStage = 0;
static int s_diagSequenceFrames = 0;
#endif

static bool InitInterfaces(CreateInterfaceFn engineFactory);
static void Menu_ToggleNow();
static vgui::VPANEL FindPanelClass(vgui::VPANEL root, const char *wanted, int depth);
static vgui::VPANEL FindVisiblePanelClass(vgui::VPANEL root, const char *wanted, int depth);

class MenuShortcutButton : public vgui::Button
{
    DECLARE_CLASS_SIMPLE(MenuShortcutButton, vgui::Button);
public:
    MenuShortcutButton()
        : BaseClass(nullptr, "HL2VRUSettingsButton", "HL2VRU SETTINGS")
    {
        SetScheme("ClientScheme");
        SetPaintBackgroundEnabled(false);
        SetPaintBorderEnabled(false);
        SetButtonBorderEnabled(false);
        SetContentAlignment(vgui::Label::a_west);
        SetTextInset(0, 0);
        SetKeyBoardInputEnabled(false);
        SetMouseInputEnabled(true);
        SetVisible(false);
        vgui::ivgui()->AddTickSignal(GetVPanel(), 30);
    }

    void OnTick() override
    {
        if (InterlockedCompareExchange(&s_pendingOptionsOpen, 0, 0))
        {
            if (GetTickCount64() - s_pendingOptionsSince >= kPendingOptionsTimeoutMs)
            {
                InterlockedExchange(&s_pendingOptionsOpen, 0);
                s_cachedOptions = 0;
                LOG("main-menu settings: native options did not appear; open request dropped\n");
            }
            else if (s_engineVgui && !(s_dialog && s_dialog->IsVisible()))
            {
                if (!s_cachedOptions)
                {
                    vgui::VPANEL root = s_engineVgui->GetPanel(PANEL_ROOT);
                    s_cachedOptions = root ? FindVisiblePanelClass(root, "CVROptionsDialog", 0) : 0;
                }
                if (s_cachedOptions)
                {
                    InterlockedExchange(&s_pendingOptionsOpen, 0);
                    LOG("main-menu settings: native options visible, opening addon dialog\n");
                    Menu_ToggleNow();
                }
            }
        }
        if (!m_styled)
            ApplyStyle();
        UpdatePlacement();
    }

    void OnCommand(const char *command) override
    {
        if (!stricmp(command, "OpenHL2VRU"))
        {
            Menu_ToggleNow();
            return;
        }
        BaseClass::OnCommand(command);
    }

private:
    void ApplyStyle()
    {
        auto *scheme = vgui::scheme()->GetIScheme(vgui::scheme()->GetScheme("ClientScheme"));
        if (!scheme)
            return;
        vgui::HFont font = scheme->GetFont("MainMenuFont", true);
        if (font == vgui::INVALID_FONT)
            font = scheme->GetFont("MenuButton", true);
        if (font != vgui::INVALID_FONT)
            SetFont(font);
        Color text = scheme->GetColor("MainMenu.TextColor", kMenuText);
        Color armed = scheme->GetColor("MainMenu.ArmedTextColor", Color(255, 205, 92, 255));
        Color depressed = scheme->GetColor("MainMenu.DepressedTextColor", text);
        SetDefaultColor(text, Color(0, 0, 0, 0));
        SetArmedColor(armed, Color(0, 0, 0, 0));
        SetDepressedColor(depressed, Color(0, 0, 0, 0));
        m_styled = true;
    }

    void UpdatePlacement()
    {
        // The resource-driven menu entry is visible; this panel only supplies a
        // tick signal for the deferred open path and is never shown.
        if (IsVisible())
            SetVisible(false);
    }

    bool m_styled = false;
};
#ifdef HL2VRU_DIAG
static void LogUiRoots();
static void LogPanelTree(vgui::VPANEL panel, int depth);
static vgui::VPANEL FindPanelClass(vgui::VPANEL root, const char *wanted, int depth);
#endif

static void CommandOpen(const CCommand &)
{
    LOG("in-game menu requested\n");
    Menu_EarlyInit(g_Game.engineFactory);
    if (s_engineClient && !s_engineClient->IsInGame() && s_engineVgui && s_shortcut)
    {
        vgui::VPANEL root = s_engineVgui->GetPanel(PANEL_ROOT);
        vgui::VPANEL options = root ? FindVisiblePanelClass(root, "CVROptionsDialog", 0) : 0;
        if (!options)
        {
            s_engineClient->ClientCmd("ToggleVROptions");
            s_pendingOptionsSince = GetTickCount64();
            s_cachedOptions = 0;
            InterlockedExchange(&s_pendingOptionsOpen, 1);
            LOG("main-menu settings: opening native options first\n");
            return;
        }
    }
    Menu_ToggleNow();
}

static ConCommand s_menuCommand("hl2vru_menu", CommandOpen, "Open the HL2VRU settings menu", FCVAR_NONE);

static void CommandMenuInit(const CCommand &)
{
    Menu_EarlyInit(g_Game.engineFactory);
}
static ConCommand s_menuInitCommand("hl2vru_menu_init", CommandMenuInit, "Initialize the HL2VRU menu shortcut", FCVAR_NONE);

#ifdef HL2VRU_DIAG
static void CommandState(const CCommand &)
{
    InterlockedExchange(&s_stateRequested, 1);
}

static ConCommand s_menuStateCommand("hl2vru_menu_state", CommandState, "Log in-game menu panel state", FCVAR_NONE);

static void CommandUiDump(const CCommand &)
{
    InterlockedExchange(&s_uiDumpRequested, 1);
}
static ConCommand s_uiDumpCommand("hl2vru_ui_dump", CommandUiDump, "Log the GameUI panel tree", FCVAR_NONE);

static void CommandTestOptions(const CCommand &)
{
    if (!s_engineClient)
        return;
    s_engineClient->ClientCmd("ToggleVROptions");
    vgui::VPANEL root = s_engineVgui ? s_engineVgui->GetPanel(PANEL_GAMEUIDLL) : 0;
    vgui::VPANEL dlg = FindPanelClass(root, "CVROptionsDialog", 0);
    LOG("test options: dlg=%p root=%p\n", dlg, root);
    if (dlg)
        LogPanelTree(dlg, 0);
}
static ConCommand s_testOptionsCommand("hl2vru_test_options", CommandTestOptions, "Open and dump VR options", FCVAR_NONE);

static void CommandMenuTestPage(const CCommand &args)
{
    LOG("menu test page: enter dialog=%p args=%d name=%s\n", s_dialog, args.ArgC(), args.ArgC() >= 2 ? args.Arg(1) : "-");
    if (!s_dialog || args.ArgC() < 2)
        return;
    vgui::Panel *page = s_dialog->FindChildByName(args.Arg(1), true);
    LOG("menu test page: lookup page=%p\n", page);
    if (!page)
        return;
    s_dialog->GetPropertySheet()->SetActivePage(page);
    LOG("menu test page: active set\n");
    if (auto *refresh = dynamic_cast<Refreshable *>(page))
    {
        refresh->Refresh();
        LOG("menu test page: refreshed\n");
        refresh->FocusFirst();
        LOG("menu test page: focused\n");
    }
    else
        page->RequestFocus();
}

static void CommandMenuTestFocus(const CCommand &args)
{
    if (!s_dialog || args.ArgC() < 2)
        return;
    vgui::Panel *panel = s_dialog->FindChildByName(args.Arg(1), true);
    if (panel)
        panel->RequestFocus();
}

static void CommandMenuTestSightWeapon(const CCommand &args)
{
    if (!s_dialog || args.ArgC() < 2)
        return;
    auto *page = dynamic_cast<SightPage *>(s_dialog->FindChildByName("SightPage", true));
    if (page)
        page->SelectWeaponForDiagnostics(atoi(args.Arg(1)));
}

static void CommandMenuTestKey(const CCommand &args)
{
    if (!s_dialog || args.ArgC() < 2)
        return;
    int code = atoi(args.Arg(1));
    LOG("menu test key: dispatch code=%d dialog=%p modal=%p\n",
        code, s_dialog, vgui::input()->GetAppModalSurface());
    s_dialog->DispatchKeyForDiagnostics((vgui::KeyCode)code);
}

static ConCommand s_menuTestPageCommand("hl2vru_menu_test_page", CommandMenuTestPage,
    "Select a menu page for diagnostics", FCVAR_NONE);
static ConCommand s_menuTestFocusCommand("hl2vru_menu_test_focus", CommandMenuTestFocus,
    "Focus a named menu control for diagnostics", FCVAR_NONE);
static ConCommand s_menuTestSightWeaponCommand("hl2vru_menu_test_sight_weapon", CommandMenuTestSightWeapon,
    "Select a sight-page weapon for diagnostics", FCVAR_NONE);
static ConCommand s_menuTestKeyCommand("hl2vru_menu_test_key", CommandMenuTestKey,
    "Dispatch a VGUI key code for diagnostics", FCVAR_NONE);

static void CommandMenuTestSequence(const CCommand &)
{
    LOG("menu test sequence: requested\n");
    InterlockedExchange(&s_diagSequenceStage, 1);
    s_diagSequenceFrames = 180;
    Menu_RequestOpen();
}

static ConCommand s_menuTestSequenceCommand("hl2vru_menu_test_sequence", CommandMenuTestSequence,
    "Run an internal menu key sequence for diagnostics", FCVAR_NONE);
#endif

#ifdef HL2VRU_DIAG
static void LogPanelTree(vgui::VPANEL panel, int depth)
{
    if (!panel || depth > 7)
        return;
    int x = 0, y = 0, wide = 0, tall = 0;
    vgui::ipanel()->GetAbsPos(panel, x, y);
    vgui::ipanel()->GetSize(panel, wide, tall);
    LOG("%*spanel %p name='%s' class='%s' vis=%d fully=%d popup=%d enabled=%d mouse=%d z=%d pos=%d,%d size=%d,%d children=%d parent=%p\n",
        depth * 2, "", panel, vgui::ipanel()->GetName(panel),
        (vgui::ipanel()->GetClassName)(panel), (int)vgui::ipanel()->IsVisible(panel),
        (int)vgui::ipanel()->IsFullyVisible(panel), (int)vgui::ipanel()->IsPopup(panel),
        (int)vgui::ipanel()->IsEnabled(panel), (int)vgui::ipanel()->IsMouseInputEnabled(panel),
        vgui::ipanel()->GetZPos(panel), x, y, wide, tall,
        vgui::ipanel()->GetChildCount(panel), vgui::ipanel()->GetParent(panel));
    int count = vgui::ipanel()->GetChildCount(panel);
    for (int i = 0; i < count; ++i)
        LogPanelTree(vgui::ipanel()->GetChild(panel, i), depth + 1);
}

static void LogUiRoots()
{
    if (!s_engineVgui || !vgui::ipanel())
        return;
    static const struct { const char *name; VGuiPanel_t id; } roots[] = {
        { "ROOT", PANEL_ROOT },
        { "GAMEUIDLL", PANEL_GAMEUIDLL },
        { "CLIENTDLL", PANEL_CLIENTDLL },
        { "INGAMESCREENS", PANEL_INGAMESCREENS },
    };
    for (const auto &root : roots)
    {
        vgui::VPANEL panel = s_engineVgui->GetPanel(root.id);
        LOG("UI tree root %s panel=%p\n", root.name, panel);
        LogPanelTree(panel, 0);
    }
}

static void LogMenuState()
{
    if (!s_vguiReady || !s_dialog)
        return;
    vgui::VPANEL panel = s_dialog->GetVPanel();
    vgui::VPANEL parent = vgui::ipanel()->GetParent(panel);
    int x = 0, y = 0, wide = 0, tall = 0;
    int rootX = 0, rootY = 0, rootWide = 0, rootTall = 0;
    vgui::ipanel()->GetAbsPos(panel, x, y);
    vgui::ipanel()->GetSize(panel, wide, tall);
    vgui::ipanel()->GetAbsPos(parent, rootX, rootY);
    vgui::ipanel()->GetSize(parent, rootWide, rootTall);
    vgui::VPANEL focus = vgui::ipanel()->GetCurrentKeyFocus(panel);
    vgui::Panel *activePage = s_dialog->GetActivePage();
    LOG("menu state: panel=%p parent=%p children=%d visible=%d fully=%d popup=%d enabled=%d keyboard=%d mouse=%d z=%d pos=%d,%d size=%d,%d parentVisible=%d parentFully=%d parentPos=%d,%d parentSize=%d,%d modal=%p focus=%p/%s/%s active=%p/%s\n",
        panel, parent, vgui::ipanel()->GetChildCount(panel), (int)s_dialog->IsVisible(),
        (int)vgui::ipanel()->IsFullyVisible(panel), (int)vgui::ipanel()->IsPopup(panel),
        (int)vgui::ipanel()->IsEnabled(panel), (int)vgui::ipanel()->IsKeyBoardInputEnabled(panel),
        (int)vgui::ipanel()->IsMouseInputEnabled(panel), vgui::ipanel()->GetZPos(panel), x, y, wide, tall,
        (int)vgui::ipanel()->IsVisible(parent), (int)vgui::ipanel()->IsFullyVisible(parent),
        rootX, rootY, rootWide, rootTall, vgui::input()->GetAppModalSurface(), focus,
        focus ? vgui::ipanel()->GetName(focus) : "-", focus ? (vgui::ipanel()->GetClassName)(focus) : "-",
        activePage, activePage ? activePage->GetName() : "-");
}
#endif

static bool InitInterfaces(CreateInterfaceFn engineFactory)
{
    s_engineClient = (IVEngineClient *)engineFactory(VENGINE_CLIENT_INTERFACE_VERSION, nullptr);
#ifdef HL2VRU_LEGACY_SDK
    // The legacy headers only declare VEngineVGui001; try the newer game
    // interface first because its initial methods retain the same ABI.
    s_engineVgui = (IEngineVGui *)engineFactory("VEngineVGui002", nullptr);
    if (!s_engineVgui)
        s_engineVgui = (IEngineVGui *)engineFactory(VENGINE_VGUI_VERSION, nullptr);
#else
    s_engineVgui = (IEngineVGui *)engineFactory(VENGINE_VGUI_VERSION, nullptr);
    if (!s_engineVgui)
        s_engineVgui = (IEngineVGui *)engineFactory(VENGINE_VGUI_VERSION_OLD, nullptr);
#endif
    ConnectTier3Libraries(&engineFactory, 1);
    auto *ivgui = vgui::ivgui();
    auto *panel = vgui::ipanel();
    auto *surface = vgui::surface();
    auto *input = vgui::input();
    if (!s_engineClient || !s_engineVgui || !ivgui || !panel || !surface || !input)
    {
        LOGW("menu interfaces unavailable: client=%p enginevgui=%p ivgui=%p panel=%p surface=%p input=%p\n",
            s_engineClient, s_engineVgui, ivgui, panel, surface, input);
        DisconnectTier3Libraries();
        return false;
    }
    if (!vgui::VGui_InitInterfacesList("HL2VRU", &engineFactory, 1))
    {
        DisconnectTier3Libraries();
        return false;
    }
    s_vguiReady = vgui::ivgui() && vgui::ipanel() && vgui::surface() && vgui::input();
    if (!s_vguiReady)
        DisconnectTier3Libraries();
    return s_vguiReady;
}

static bool EnsureMenuInterfaces()
{
    return s_vguiReady || InitInterfaces(g_Game.engineFactory);
}

static vgui::VPANEL FindPanelClass(vgui::VPANEL root, const char *wanted, int depth)
{
    if (!root || depth > 6)
        return 0;
    const char *cls = (vgui::ipanel()->GetClassName)(root);
    if (cls && !stricmp(cls, wanted))
        return root;
    int count = vgui::ipanel()->GetChildCount(root);
    for (int i = 0; i < count; ++i)
    {
        vgui::VPANEL found = FindPanelClass(vgui::ipanel()->GetChild(root, i), wanted, depth + 1);
        if (found)
            return found;
    }
    return 0;
}

static vgui::VPANEL FindVisiblePanelClass(vgui::VPANEL root, const char *wanted, int depth)
{
    if (!root || depth > 8)
        return 0;
    const char *cls = (vgui::ipanel()->GetClassName)(root);
    if (cls && !stricmp(cls, wanted) && vgui::ipanel()->IsVisible(root) &&
        vgui::ipanel()->IsFullyVisible(root))
        return root;
    int count = vgui::ipanel()->GetChildCount(root);
    for (int i = 0; i < count; ++i)
    {
        vgui::VPANEL found = FindVisiblePanelClass(vgui::ipanel()->GetChild(root, i), wanted, depth + 1);
        if (found)
            return found;
    }
    return 0;
}

static void Menu_OpenNow()
{
    if (!EnsureMenuInterfaces())
    {
        LOGW("in-game menu interfaces unavailable\n");
        return;
    }
    if (s_dialog && s_dialog->IsVisible())
        return;
    if (s_dialog)
    {
        if (vgui::input()->GetAppModalSurface() == s_dialog->GetVPanel())
            vgui::input()->ReleaseAppModalSurface();
        delete s_dialog;
        s_dialog = nullptr;
    }
    const bool gameUiVisible = s_engineVgui->IsGameUIVisible();
    const bool inGame = s_engineClient && s_engineClient->IsInGame();
    vgui::VPANEL gameUiRoot = s_engineVgui->GetPanel(PANEL_GAMEUIDLL);
    vgui::VPANEL root = gameUiVisible ? gameUiRoot : s_engineVgui->GetPanel(PANEL_CLIENTDLL);
    if (!root)
        root = gameUiRoot;
    if (!root)
        root = s_engineVgui->GetPanel(PANEL_ROOT);
    if (!root)
    {
        LOGW("in-game menu parent panel unavailable\n");
        return;
    }
    s_dialog = new MenuDialog(nullptr);
    vgui::ipanel()->SetPopup(s_dialog->GetVPanel(), false);
    vgui::ipanel()->SetParent(s_dialog->GetVPanel(), root);
    s_dialog->SetZPos(1000);
    s_dialog->SetPos(220, 20);
    s_dialog->SetVisible(true);
    s_dialog->Activate();
    vgui::ipanel()->MoveToFront(s_dialog->GetVPanel());
    vgui::surface()->Invalidate(s_dialog->GetVPanel());
    if (auto *page = dynamic_cast<Refreshable *>(s_dialog->GetActivePage()))
        page->FocusFirst();
    else
        s_dialog->GetActivePage()->RequestFocus();
    vgui::input()->SetAppModalSurface(s_dialog->GetVPanel());

    LOG("in-game menu opened (gameui=%d inGame=%d root=%p)\n", (int)gameUiVisible, (int)inGame, root);
#ifdef HL2VRU_DIAG
    LogMenuState();
#endif
}

static void Menu_ToggleNow()
{
    if (s_dialog && s_dialog->IsVisible())
    {
        Menu_Hide();
        return;
    }
    Menu_OpenNow();
}
}

void Menu_EarlyInit(CreateInterfaceFn engineFactory)
{
    if (s_shortcut)
        return;

    static ULONGLONG nextAttempt = 0;
    static bool deferralLogged = false;
    const ULONGLONG now = GetTickCount64();
    if (now < nextAttempt)
        return;

    if ((!s_vguiReady && !InitInterfaces(engineFactory)) || !s_engineVgui || !vgui::ipanel())
    {
        nextAttempt = now + 1000;
        if (!deferralLogged)
        {
            LOG("menu shortcut deferred: vgui is not ready (retrying once per second)\n");
            deferralLogged = true;
        }
        return;
    }

    vgui::VPANEL root = s_engineVgui->GetPanel(PANEL_GAMEUIDLL);
    if (!root)
        root = s_engineVgui->GetPanel(PANEL_ROOT);
    if (!root)
    {
        nextAttempt = now + 1000;
        if (!deferralLogged)
        {
            LOG("menu shortcut deferred: parent panel is not ready (retrying once per second)\n");
            deferralLogged = true;
        }
        return;
    }

    s_shortcut = new MenuShortcutButton();
    vgui::ipanel()->SetParent(s_shortcut->GetVPanel(), root);
    s_shortcut->SetVisible(false);
    nextAttempt = 0;
    deferralLogged = false;
    LOG("menu shortcut initialized root=%p\n", root);
}

void Menu_RequestOpen()
{
    InterlockedExchange(&s_openRequested, 1);
}

void Menu_Tick()
{
#ifdef HL2VRU_DIAG
    if (InterlockedCompareExchange(&s_diagSequenceStage, 0, 0) && s_dialog && s_dialog->IsVisible())
    {
        if (--s_diagSequenceFrames <= 0)
        {
            LONG stage = InterlockedExchange(&s_diagSequenceStage, 0);
            if (stage == 1)
            {
                LOG("menu test sequence: select sight\n");
                s_dialog->DispatchKeyForDiagnostics(KEY_F2);
                InterlockedExchange(&s_diagSequenceStage, 2);
                s_diagSequenceFrames = 30;
            }
            else if (stage == 2)
            {
                LOG("menu test sequence: log state\n");
                LogMenuState();
                InterlockedExchange(&s_diagSequenceStage, 3);
                s_diagSequenceFrames = 120;
            }
            else if (stage == 3)
            {
                LOG("menu test sequence: release modal\n");
                s_dialog->DispatchKeyForDiagnostics(KEY_F12);
                LogMenuState();
            }
        }
    }
#endif
#ifdef HL2VRU_DIAG
    if (InterlockedExchange(&s_stateRequested, 0))
        LogMenuState();
    if (InterlockedExchange(&s_uiDumpRequested, 0))
        LogUiRoots();
#endif
    if (InterlockedExchange(&s_openRequested, 0))
        Menu_ToggleNow();
}

void Menu_Hide()
{
    InterlockedExchange(&s_openRequested, 0);
    if (!s_dialog)
        return;
    if (s_vguiReady && vgui::input()->GetAppModalSurface() == s_dialog->GetVPanel())
        vgui::input()->ReleaseAppModalSurface();
    s_dialog->SetVisible(false);
}

void Menu_Shutdown()
{
    InterlockedExchange(&s_openRequested, 0);
    InterlockedExchange(&s_pendingOptionsOpen, 0);
    s_pendingOptionsSince = 0;
    s_cachedOptions = 0;
    if (s_shortcut)
    {
        if (vgui::ivgui())
            vgui::ivgui()->RemoveTickSignal(s_shortcut->GetVPanel());
        delete s_shortcut;
        s_shortcut = nullptr;
    }
#ifdef HL2VRU_DIAG
    InterlockedExchange(&s_stateRequested, 0);
#endif
#ifdef HL2VRU_DIAG
    InterlockedExchange(&s_diagSequenceStage, 0);
    s_diagSequenceFrames = 0;
#endif
    if (s_dialog)
    {
        if (s_vguiReady && vgui::input()->GetAppModalSurface() == s_dialog->GetVPanel())
            vgui::input()->ReleaseAppModalSurface();
        delete s_dialog;
        s_dialog = nullptr;
    }
    if (s_vguiReady)
        DisconnectTier3Libraries();
    s_vguiReady = false;
    s_engineClient = nullptr;
    s_engineVgui = nullptr;
}
