#pragma once

// E1.14e1: the add-on's settings without the harness. They live in ReShade's configuration file (section OPTISCALER_ADDON, keys
// Mode, Upscaler, FfxIndex, DlssPreset, and XeFGDepthInverted / XeFGJitteredMV / XeFGHighResMV, which it writes itself). An environment variable always wins over its setting, and while the harness' variables
// OPTISCALER_ADDON_UPSCALE_EVAL / _CREATE are set the configuration is not read at all, so that test runs stay deterministic.
// With neither a setting nor a variable nothing changes.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <string>

namespace AddonSettings
{
enum class Mode
{
    Unset,   // no setting: the add-on behaves as without this feature
    Off,     // nothing is evaluated
    Observe, // evaluate into the add-on's own texture, never shown
    Visible, // and copy it into the application's DLSS output
};

// The upscalers the add-on accepts: the ReShade tab and OptiScaler's menu offer the same list. value "" = key left empty.
struct UpscalerChoice
{
    const char* value;
    const char* label;
};
inline constexpr UpscalerChoice kUpscalers[] = {
    { "", "Default (FSR 3.1, DX11)" },     { "fsr22", "FSR 2.2 (DX11)" },       { "fsr31", "FSR 3.1 (DX11)" },
    { "dlss", "DLSS (DX11)" },             { "xess", "XeSS (DX11, Intel)" },    { "fsr21_12", "FSR 2.1 (DX12 bridge)" },
    { "fsr22_12", "FSR 2.2 (DX12 bridge)" }, { "ffx_12", "FSR 2.3/3.x (DX12 bridge)" }, { "xess_12", "XeSS (DX12 bridge)" },
    { "dlss_12", "DLSS (DX12 bridge)" },   { "dlssd_12", "DLSS Ray Reconstruction (DX12 bridge)" },
};

// Reads the configuration. Needs a registered add-on (ReShade's config functions).
void Load();

// Environment variable of that name if set, else the setting that corresponds to it, else empty.
std::wstring Value(const wchar_t* environmentName);

// The mode that applies at start, from OPTISCALER_ADDON_MODE or the Mode setting.
Mode StartMode();
const char* ModeName(Mode mode);
bool ModeFromEnvironment();
bool HarnessVariablesSet();
bool FromEnvironment(const wchar_t* environmentName);

// Panel: the stored setting (empty when unset) and storing one.
std::string Stored(const char* key);
void Store(const char* key, const char* value);
} // namespace AddonSettings
#endif
