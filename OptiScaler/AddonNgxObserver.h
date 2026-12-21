#pragma once

// E1.8a: opt-in observer of the real NGX DX11 evaluate entry (add-on frontend only).
// Enabled only by OPTISCALER_ADDON_NGX_OBSERVE=1; with the variable unset nothing is hooked and nothing is logged.
// E1.8b: logs the parameter values (addon_ngx_params). With OPTISCALER_ADDON_NGX_READBACK=1 as well (declared test mode) it also
// reads depth and MV content back on sampled frames (addon_depth_sanity / addon_mv_sanity); off by default.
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
