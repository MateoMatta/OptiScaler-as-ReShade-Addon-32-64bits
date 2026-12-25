#pragma once

// E1.10: opt-in minimal initialisation of the OptiScaler core inside the ReShade add-on (add-on frontend only).
// Enabled only by OPTISCALER_ADDON_CORE_INIT=1; with the variable unset nothing is created, read or logged.
//
// What it initialises (and nothing else): Config (singleton, reads OptiScaler.ini next to the .addon64), State (singleton) and the core
// logger (spdlog, PrepareLogger, file OptiScaler-Core_<pid>.log next to the .addon64). It does NOT call CheckWorkingMode, any
// *Hooks::Hook, any *Proxy::Init or load an original DLL (see STAGE1_E1.10_CORE_INIT_INVENTORY.md).
// "No hooks" is measured, not asserted: the first 32 bytes of ~20 API entry points the proxy would patch and every IAT entry of this module
// are hashed before and after the initialisation (and again at shutdown); hooks_installed = number of entries that changed.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <windows.h>

namespace AddonCoreInit
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable. Returns true when the core was initialised. requested = the settings ask for it (E1.14e1).
// quiet = log warnings and above only (settings driven start with no LogLevel in OptiScaler.ini).
bool Initialize(HMODULE module, LogFn log, bool requested = false, bool quiet = false);

// Resolves the pointers of the KernelBase, Ntdll, Kernel32 and Dxgi proxies (the proxy build does it in its DllMain). Safe to
// call from any thread at any time: the first caller does it and the others wait, because the Init functions themselves mark
// themselves done before their pointers are set. Needed before the upscaler, frame generation or the menu use them.
void InitProxies();

// True while the core init is active (Initialize returned true and Shutdown has not run).
bool IsActive();

// Number of hook-measurement entries (probed prologues + IAT) that differ from the snapshot taken before the core init, measured now.
unsigned HooksChangedSinceBaseline();

// Emits event=core_shutdown (hooks re-measured), closes the core logger. Safe to call when disabled.
void Shutdown();
} // namespace AddonCoreInit
#endif
