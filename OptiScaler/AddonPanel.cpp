// No precompiled header: pch.h brings OptiScaler's ImGui users in scope, and this file must only see ImGui 19250.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <Windows.h>

#include <assert.h>
#include <float.h>
#include <new>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <string>

#include "AddonPanel.h"
#include "AddonSettings.h"
#include "AddonUpscaleEval.h"
#include "AddonUpscaler.h"

// The 19250 headers put their functions in namespace ImGui, the name OptiScaler's 19196 ImGui also uses: rename it for this
// file only, so that none of their symbols can meet. Only functions of that namespace are used here (no inline member of an
// ImGui type, whose layout may differ between the two versions). Checked with dumpbin /symbols on this object file.
#define ImGui ImGuiReShade
#define ImTextureID ImU64
#include "../external/reshade_imgui_19250/imgui.h"
#include <reshade_overlay.hpp>

namespace
{
namespace ui = ImGuiReShade;
AddonPanel::LogFn _log = nullptr;
bool _drawn = false;

struct Option
{
    const char* value; // what is stored in the configuration ("" = key left empty)
    const char* label;
};
constexpr Option kModes[] = { { "off", "Off" }, { "observe", "Observe (not shown)" }, { "visible", "Visible" } };
constexpr Option kUpscalers[] = {
    { "", "Default (FSR 3.1, DX11)" },     { "fsr22", "FSR 2.2 (DX11)" },       { "fsr31", "FSR 3.1 (DX11)" },
    { "dlss", "DLSS (DX11)" },             { "xess", "XeSS (DX11, Intel)" },    { "fsr21_12", "FSR 2.1 (DX12 bridge)" },
    { "fsr22_12", "FSR 2.2 (DX12 bridge)" }, { "ffx_12", "FSR 2.3/3.x (DX12 bridge)" }, { "xess_12", "XeSS (DX12 bridge)" },
    { "dlss_12", "DLSS (DX12 bridge)" },   { "dlssd_12", "DLSS Ray Reconstruction (DX12 bridge)" },
};
constexpr Option kFfx[] = { { "", "Default" }, { "0", "0" }, { "1", "1" }, { "2", "2" }, { "3", "3" }, { "4", "4" },
                            { "5", "5" },      { "6", "6" }, { "7", "7" }, { "8", "8" }, { "9", "9" } };
constexpr Option kPresets[] = { { "", "Default" }, { "A", "A" }, { "B", "B" }, { "C", "C" }, { "D", "D" }, { "E", "E" },
                                { "F", "F" },      { "G", "G" }, { "H", "H" }, { "I", "I" }, { "J", "J" }, { "K", "K" },
                                { "L", "L" },      { "M", "M" }, { "N", "N" }, { "O", "O" } };

// A combo over one stored setting. Returns the newly chosen option, or nullptr.
template <size_t N> const Option* Combo(const char* label, const std::string& current, const Option (&options)[N])
{
    const char* preview = current.c_str();
    for (const Option& option : options)
        if (current == option.value)
            preview = option.label;
    const Option* chosen = nullptr;
    if (ui::BeginCombo(label, preview))
    {
        for (const Option& option : options)
            if (ui::Selectable(option.label, current == option.value) && current != option.value)
                chosen = &option;
        ui::EndCombo();
    }
    return chosen;
}

template <size_t N>
bool Setting(const char* label, const char* key, const wchar_t* environment, const Option (&options)[N])
{
    if (AddonSettings::FromEnvironment(environment))
    {
        ui::Text("%s: fixed by the environment variable %ls", label, environment);
        return false;
    }
    if (const Option* chosen = Combo(label, AddonSettings::Stored(key), options))
    {
        AddonSettings::Store(key, chosen->value);
        if (_log != nullptr)
            _log("event=addon_panel_setting key=%s value=%s", key, chosen->value[0] != '\0' ? chosen->value : "default");
        return true;
    }
    return false;
}
} // namespace

namespace AddonPanel
{
bool Initialize(HINSTANCE__* reshadeModule, LogFn log)
{
    _log = log;
    using GetTable = const imgui_function_table* (*) (uint32_t);
    const auto get = reinterpret_cast<GetTable>(GetProcAddress(reshadeModule, "ReShadeGetImGuiFunctionTable"));
    const imgui_function_table* table = get != nullptr ? get(IMGUI_VERSION_NUM) : nullptr;
    imgui_function_table_instance() = table;
    _log("event=addon_panel imgui=%u available=%u", static_cast<unsigned>(IMGUI_VERSION_NUM), table != nullptr ? 1u : 0u);
    return table != nullptr;
}

void Draw(reshade::api::effect_runtime*)
{
    const AddonUpscaleEval::Status status = AddonUpscaleEval::GetStatus();
    const AddonUpscaler::BackendRequest& request = AddonUpscaler::Request();
    if (!_drawn)
    {
        _drawn = true;
        _log("event=addon_panel_draw active=%u requested=%s actual=%s", status.active ? 1u : 0u, request.name,
             status.actual.c_str());
    }

    ui::Text("Requested backend: %s", request.name);
    ui::Text("Running backend:   %s %s", status.actual.c_str(), status.version.c_str());
    ui::Text("Module:            %s", status.module.empty() ? "-" : status.module.c_str());
    ui::Text("Render -> output:  %ux%u -> %ux%u", status.renderW, status.renderH, status.outW, status.outH);
    ui::Text("Mode:              %s", status.active ? AddonSettings::ModeName(status.mode) : "not started");
    ui::Text("State:             %s", !status.active                                      ? "not started"
                                       : status.mode == AddonSettings::Mode::Off           ? "off"
                                       : status.paused                                     ? "paused: the game is not using DLSS now"
                                       : status.actual == "none" && status.lastError != "none" ? "stopped, see the last error"
                                       : status.following && status.actual != "none"       ? "running"
                                                                                           : "waiting for the game's DLSS");
    ui::Text("Evaluates:         %llu (ok %llu, shown %llu)", status.evaluates, status.succeeded, status.copies);
    ui::Text("Last error:        %s", request.error != nullptr ? request.error : status.lastError.c_str());
    ui::Separator();

    if (AddonSettings::HarnessVariablesSet())
    {
        ui::Text("Test variables are set: the settings are not used.");
        return;
    }
    if (Setting("Mode", "Mode", L"OPTISCALER_ADDON_MODE", kModes))
    {
        const std::string mode = AddonSettings::Stored("Mode");
        AddonUpscaleEval::SetMode(mode == "visible"   ? AddonSettings::Mode::Visible
                                  : mode == "observe" ? AddonSettings::Mode::Observe
                                                      : AddonSettings::Mode::Off);
    }
    Setting("Upscaler", "Upscaler", L"OPTISCALER_ADDON_UPSCALER", kUpscalers);
    const std::string upscaler = AddonSettings::Stored("Upscaler");
    if (upscaler == "ffx_12")
        Setting("FFX version index", "FfxIndex", L"OPTISCALER_ADDON_FFX_INDEX", kFfx);
    if (upscaler == "dlss" || upscaler == "dlss_12")
        Setting("DLSS preset", "DlssPreset", L"OPTISCALER_ADDON_DLSS_PRESET", kPresets);
    ui::TextWrapped("Upscaler, FFX version and DLSS preset apply the next time the game starts. Mode applies at once, unless "
                    "the game started with no mode or Off: then it applies on the next start.");
}
} // namespace AddonPanel
#endif
