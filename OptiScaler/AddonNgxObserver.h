#pragma once

// E1.8a: opt-in observer of the real NGX DX11 evaluate entry (add-on frontend only).
// Enabled only by OPTISCALER_ADDON_NGX_OBSERVE=1; with the variable unset nothing is hooked and nothing is logged.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <atomic>
#include <cstdint>

namespace AddonNgxObserver
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable. Returns true when the observer is enabled.
bool Initialize(LogFn log, const std::atomic<uint64_t>* presentCounter);

// Cheap when disabled or already installed. Installs the Detours hook once the NGX module is loaded.
void TryInstall();

// Removes the hook (if installed) and logs the summary line. Safe to call when disabled.
void Shutdown();
} // namespace AddonNgxObserver
#endif
