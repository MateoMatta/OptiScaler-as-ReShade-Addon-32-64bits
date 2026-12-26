#pragma once

// E1.14f1: the game asked for exclusive fullscreen at a lower mode (or "Fill the screen" for a window of its own size): the
// monitor's mode stays, the window becomes borderless at the monitor's size and the game goes on seeing a window of its own
// size. For that window, and only while this is on:
// - what the game asks (GetClientRect, GetWindowRect, GetCursorPos, GetCursorInfo, GetMessagePos, SetCursorPos, ClipCursor,
//   GetClipCursor) is answered in its own pixels; only calls from the game's modules (not Windows', ReShade's or this add-on) are changed, so ReShade and
//   the add-on's menu keep real coordinates;
// - mouse messages and WM_SIZE reach the game's window procedure in its own pixels.
// Before the first time nothing is hooked; afterwards the hooks stay and pass straight through while this is off.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <windows.h>

namespace AddonNativeSRWindow
{
using LogFn = void (*)(const char* format, ...);

// Physical pixels, whatever the process' DPI awareness.
struct PhysicalPixels
{
    DPI_AWARENESS_CONTEXT previous;
    PhysicalPixels() : previous(SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {}
    ~PhysicalPixels() { SetThreadDpiAwarenessContext(previous); }
};

bool Active(HWND window);
// Saves style and rectangle, makes the window borderless over its monitor. gameW x gameH = the client the game sees.
bool Enter(HWND window, unsigned gameW, unsigned gameH, HMODULE reshade, LogFn log);
void SetGameSize(unsigned gameW, unsigned gameH);

// The client size the game sees while emulating.
SIZE GameSize();

// False when the window belongs to another thread that does not take messages now: nothing that sends one may be done.
bool Responds(HWND window);
// Where the image is in the window's client area (real pixels).
void SetDestination(HWND window, const RECT& destination);
// Gives the window its old style and rectangle back; the hooks stay, passive.
// quiet: none of the restore's messages reaches the game's window procedure (it is inside the swapchain's Release).
void Leave(bool quiet = false);
} // namespace AddonNativeSRWindow
#endif
