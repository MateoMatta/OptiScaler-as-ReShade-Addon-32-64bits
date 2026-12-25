#pragma once

// E1.14e1b: OptiScaler's own menu (menu\menu_common.cpp) inside the ReShade add-on. Opened and closed by the button of the
// ReShade tab, by the menu shortcut key (ShortcutKey, default Insert) and by the menu's Close button. Drawn in ReShade's
// reshade_present event (after ReShade's own overlay) on the back buffer of a D3D11 effect runtime, with OptiScaler's ImGui.
// Input comes from the effect runtime (ReShade already reads the window's messages) and is blocked for the game with
// block_input_next_frame: no OptiInput, no hooks, no window subclass. Nothing is created until the menu is first opened.
// This header is ImGui-free: AddonPanel.cpp (ReShade's ImGui) includes it too.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <windows.h>

#include <string>

namespace reshade::api
{
struct effect_runtime;
}

namespace AddonMenu
{
using LogFn = void (*)(const char* format, ...);

// Registers the events. Needs a registered add-on.
void Initialize(LogFn log);
// Unregisters and releases everything (add-on unload).
void Shutdown();
// Process exit (loader lock): held objects are forgotten, never released.
void AbandonAtExit();

// Why the menu cannot be opened on this runtime, or nullptr.
const char* Unavailable(reshade::api::effect_runtime* runtime);
// The button of the ReShade tab: the menu opens at this runtime's next reshade_present.
void RequestOpen(reshade::api::effect_runtime* runtime);

// "Insert: OptiScaler | Home: ReShade", with the keys as configured.
std::string KeyHint(reshade::api::effect_runtime* runtime);

// Used by menu_common.cpp while it draws.
// The key is ReShade's overlay key: the menu cannot use it.
bool IsReShadeKey(int vk);
// The footer: the two panel keys.
void DrawKeyHint();
// Declared test mode menu_mouse: logs where the last widget was drawn, when that changes.
void TestRect(const char* name);
// The same for the scroll position of the current window.
void TestScroll();
// The Save Settings button: writes what was changed in this menu into OptiScaler.ini, or says why it could not.
void SaveSettings();
// Declared test mode menu_save: true once after the harness asked to press Save Settings.
bool TakeTestSave();
// The notice of the keybind box: a conflict between the two keys, existing or just attempted.
void DrawKeyConflict(int shortcut);
void DrawUpscalerStatus();
void DrawUpscalerChoice();
// Shown once a widget asked for the upscaler to be rebuilt, which is withdrawn.
void DrawRestartHint();
void DrawNotice(const char* text);
// The mouse in an image of this size that fills the window (the magnifier that follows the cursor draws on the output image).
POINT MousePosition(float width, float height);
} // namespace AddonMenu
#endif
