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
struct NVSDK_NGX_Handle;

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

// E1.14f1: evaluates seen so far (NativeSR leaves the picture alone while the game's own upscaler runs).
uint64_t EvaluateCount();

// E1.11b: optional consumer called from the hook AFTER the original evaluate returned, with the same context and parameter block,
// the evaluate ordinal (= frame of addon_ngx_evaluate) and the original result. The original call is not altered.
using AfterEvaluateFn = void (*)(ID3D11DeviceContext* context, const NVSDK_NGX_Handle* handle, NVSDK_NGX_Parameter* params,
                                 uint64_t frame, int originalResult);
void SetAfterEvaluate(AfterEvaluateFn callback);

// E1.14e1 (D4): what the application asked for when it created a feature, taken from its parameter block at CreateFeature.
struct Creation
{
    unsigned id = 0;
    int feature = -1; // NVSDK_NGX_Feature
    bool hasFlags = false;
    int flags = 0;
    unsigned width = 0, height = 0, outWidth = 0, outHeight = 0; // 0 = not in the block
    int quality = -1;
};
// Set before the hooks are installed by a consumer that needs the application's creations: TryInstall then also detours
// NVSDK_NGX_D3D11_CreateFeature / ReleaseFeature of the same module. released() runs after the application released a handle.
using ReleasedFn = void (*)(const NVSDK_NGX_Handle* handle);
void TrackFeatures(ReleasedFn released);
// False when the handle was created before the hooks were installed (or is unknown).
bool FindCreation(const NVSDK_NGX_Handle* handle, Creation& creation);
// User mode: keep the hooks but do not log every evaluate and never read the inputs back.
void SetQuiet();
// Called when the hooked _nvngx.dll is gone. adopted = the add-on was calling into it: it is then not hooked again.
using ModuleReloadedFn = void (*)(bool adopted);
void SetModuleReloaded(ModuleReloadedFn callback);
// Settings driven start: enabled without the environment variable, and quiet.
void EnableForUser();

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
