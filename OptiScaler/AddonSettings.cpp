#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include <reshade.hpp>

#include "AddonSettings.h"

#include <mutex>

namespace
{
constexpr const char* kSection = "OPTISCALER_ADDON";

struct Setting
{
    const char* key;
    const wchar_t* environment;
    std::string value;
};
Setting _settings[] = {
    { "Mode", L"OPTISCALER_ADDON_MODE", {} },
    { "Upscaler", L"OPTISCALER_ADDON_UPSCALER", {} },
    { "FfxIndex", L"OPTISCALER_ADDON_FFX_INDEX", {} },
    { "DlssPreset", L"OPTISCALER_ADDON_DLSS_PRESET", {} },
    // E1.14e1b: the game's flags XeFG needs at its creation, written by the add-on itself (no variable).
    { "XeFGDepthInverted", L"", {} },
    { "XeFGJitteredMV", L"", {} },
    { "XeFGHighResMV", L"", {} },
    // E1.14f1: "Upscaler Input" and the options of NativeSR.
    { "UpscalerInput", L"OPTISCALER_ADDON_UPSCALER_INPUT", {} },
    { "NativeSRFilter", L"OPTISCALER_ADDON_NATIVESR_FILTER", {} },
    { "NativeSRSharpness", L"OPTISCALER_ADDON_NATIVESR_SHARPNESS", {} },
    { "NativeSRAspect", L"OPTISCALER_ADDON_NATIVESR_ASPECT", {} },
    { "NativeSRFill", L"OPTISCALER_ADDON_NATIVESR_FILL", {} },
};
std::mutex _mutex; // the panel stores from the present thread


std::wstring Environment(const wchar_t* name)
{
    wchar_t text[64] {};
    const DWORD size = GetEnvironmentVariableW(name, text, _countof(text));
    if (size == 0)
        return {};
    return size < _countof(text) ? std::wstring(text) : std::wstring(L"?"); // too long: an invalid value, not "unset"
}
} // namespace

namespace AddonSettings
{
bool HarnessVariablesSet()
{
    return !Environment(L"OPTISCALER_ADDON_UPSCALE_EVAL").empty() || !Environment(L"OPTISCALER_ADDON_UPSCALE_CREATE").empty();
}

bool FromEnvironment(const wchar_t* environmentName) { return !Environment(environmentName).empty(); }

void Load()
{
    std::lock_guard lock(_mutex);
    for (Setting& setting : _settings)
    {
        char text[64] {};
        size_t size = sizeof(text) - 1;
        setting.value = reshade::get_config_value(nullptr, kSection, setting.key, text, &size) ? std::string(text) : std::string();
    }

}

std::wstring Value(const wchar_t* environmentName)
{
    const std::wstring environment = Environment(environmentName);
    if (!environment.empty() || HarnessVariablesSet())
        return environment;
    std::lock_guard lock(_mutex);
    for (const Setting& setting : _settings)
        if (std::wcscmp(setting.environment, environmentName) == 0)
            return std::wstring(setting.value.begin(), setting.value.end());
    return {};
}

Mode StartMode()
{
    const std::wstring text = Value(L"OPTISCALER_ADDON_MODE");
    if (text.empty())
        return Mode::Unset;
    if (_wcsicmp(text.c_str(), L"observe") == 0)
        return Mode::Observe;
    if (_wcsicmp(text.c_str(), L"visible") == 0)
        return Mode::Visible;
    return Mode::Off; // "off" and every unknown value
}

const char* ModeName(Mode mode)
{
    switch (mode)
    {
    case Mode::Off:
        return "off";
    case Mode::Observe:
        return "observe";
    case Mode::Visible:
        return "visible";
    default:
        return "unset";
    }
}

bool ModeFromEnvironment() { return FromEnvironment(L"OPTISCALER_ADDON_MODE"); }

std::string Stored(const char* key)
{
    std::lock_guard lock(_mutex);
    for (const Setting& setting : _settings)
        if (std::strcmp(setting.key, key) == 0)
            return setting.value;
    return {};
}

void Store(const char* key, const char* value)
{
    std::lock_guard lock(_mutex);
    for (Setting& setting : _settings)
        if (std::strcmp(setting.key, key) == 0)
        {
            setting.value = value;
            reshade::set_config_value(nullptr, kSection, key, value);
        }
}
} // namespace AddonSettings
#endif
