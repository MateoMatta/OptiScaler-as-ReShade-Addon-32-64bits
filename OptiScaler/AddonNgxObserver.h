#pragma once

// E1.8a: opt-in observer of the real NGX DX11 evaluate entry (add-on frontend only).
// Enabled only by OPTISCALER_ADDON_NGX_OBSERVE=1; with the variable unset nothing is hooked and nothing is logged.
// E1.8b: logs the parameter values (addon_ngx_params). With OPTISCALER_ADDON_NGX_READBACK=1 as well (declared test mode) it also
// reads depth and MV content back on sampled frames (addon_depth_sanity / addon_mv_sanity); off by default.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <atomic>
#include <cstdint>
#include <d3d11.h>

struct NVSDK_NGX_Parameter;

namespace AddonNgxObserver
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable. Returns true when the observer is enabled.
bool Initialize(LogFn log, const std::atomic<uint64_t>* presentCounter);

// Cheap when disabled or already installed. Installs the Detours hook once the NGX module is loaded.
void TryInstall();

// True while the observer is enabled.
bool IsEnabled();

// E1.11b: optional consumer called from the hook AFTER the original evaluate returned, with the same context and parameter block,
// the evaluate ordinal (= frame of addon_ngx_evaluate) and the original result. The original call is not altered.
using AfterEvaluateFn = void (*)(ID3D11DeviceContext* context, NVSDK_NGX_Parameter* params, uint64_t frame, int originalResult);
void SetAfterEvaluate(AfterEvaluateFn callback);

// E1.14a: set before the hooks are installed by a consumer that holds its own objects inside the HOST's NGX (add-on DLSS /
// DLSSD). TryInstall then also detours NVSDK_NGX_D3D11_Shutdown / Shutdown1 of the same module and calls it BEFORE the original,
// on the host's thread, while NGX is still alive.
using BeforeHostShutdownFn = void (*)();
void SetBeforeHostShutdown(BeforeHostShutdownFn callback);

// Readback helpers shared with AddonUpscaleEval. MapStaging: CopyResource to a new staging texture + Map READ (caller Unmaps).
float HalfToFloat(uint16_t value);
bool MapStaging(ID3D11DeviceContext* context, ID3D11Resource* resource, ID3D11Texture2D** staging, D3D11_TEXTURE2D_DESC& desc,
                D3D11_MAPPED_SUBRESOURCE& mapped, const char*& stage, HRESULT& hr);

// Removes the hook (if installed) and logs the summary line. Safe to call when disabled.
void Shutdown();
} // namespace AddonNgxObserver
#endif
