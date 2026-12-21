#pragma once

// E1.11a: opt-in creation and release of a native FSR 2.2 DX11 feature inside the add-on (add-on frontend only). NO evaluation.
// Enabled only by OPTISCALER_ADDON_UPSCALE_CREATE=1 and only when the E1.10 core init is active (OPTISCALER_ADDON_CORE_INIT=1);
// with the variable unset nothing is created, called or logged.
//
// Route (decision D5, recommended): in-process calls to this module's own NVSDK_NGX_D3D11_* entry points on the ReShade device:
// NVNGXDx11InputInit (Init under _skipInit: no nvngx.dll, no proxy path update), AllocateParameters, CreateFeature (super
// sampling, 320x180 render -> 640x360 output = the sizes of C1), ReleaseFeature, DestroyParameters, Shutdown. Volatile config
// overrides: DLSSEnabled=false, Dx11Upscaler=FSR22, OverlayMenu=true (no ImGui menu / input hooks). The *Proxy::Init resolvers
// (pointer resolution only) are called so IdentifyGpu::getPrimaryGpu works. See STAGE1_E1.10_CORE_INIT_INVENTORY.md.
// The work runs on the ReShade present callback (render thread, immediate context of the demo's device), one create/release
// cycle per present after a warm-up, 100 cycles, then one negative control (output size 0x0 must give result=error).
#if defined(OPTISCALER_RESHADE_ADDON)
#include <cstdint>

struct ID3D11Device;

namespace AddonUpscaler
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Shared with AddonUpscaleEval (E1.11b): proxy pointer resolution, volatile overrides (DLSSEnabled=false, Dx11Upscaler=FSR22,
// OverlayMenu=true) and NVNGXDx11InputInit on the given device. Returns the NVSDK_NGX_Result of the init as int.
int StartNgxLayer(ID3D11Device* device);

// Reads the environment variable. Returns true when enabled (the core init must be active).
bool Initialize(LogFn log);

// Called once per present with the native ID3D11Device* and the immediate ID3D11DeviceContext* (as integers).
void OnPresent(uint64_t nativeDevice, uint64_t nativeContext, uint64_t presentCounter);

// Reports an incomplete run (error line) and shuts the NGX layer down if it was started. Safe to call when disabled.
void Shutdown();
} // namespace AddonUpscaler
#endif
