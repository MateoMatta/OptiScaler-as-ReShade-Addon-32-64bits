#pragma once

// E1.14e1 (D5): the add-on's page in ReShade's overlay. It draws with ReShade's own ImGui (function table of version 19250,
// headers vendored in external\reshade_imgui_19250), never with OptiScaler's copy.
#if defined(OPTISCALER_RESHADE_ADDON)
struct HINSTANCE__;
namespace reshade::api
{
struct effect_runtime;
}

namespace AddonPanel
{
using LogFn = void (*)(const char* format, ...);

// Takes ReShade's ImGui function table. False = this ReShade does not offer 19250: register no overlay.
bool Initialize(HINSTANCE__* reshadeModule, LogFn log);
// reshade_overlay event, registered by AddonMenu while ReShade's overlay is open: is a text box of it being typed in?
void OverlayFrame(reshade::api::effect_runtime* runtime);
bool Typing();
// The overlay callback.
void Draw(reshade::api::effect_runtime* runtime);
// The add-on's area in ReShade's Add-ons tab: one status line and the same menu button.
void DrawSettings(reshade::api::effect_runtime* runtime);
} // namespace AddonPanel
#endif
