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
#include <string>

struct ID3D11Device;
enum class Upscaler;

namespace AddonUpscaler
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// E1.14a: native DX11 backend of the E1.11b evaluation, OPTISCALER_ADDON_UPSCALER = fsr22 | fsr31 | dlss | dlssd | xess, and
// DLSS preset OPTISCALER_ADDON_DLSS_PRESET = A..O (0 = unset). Both are read once. error != nullptr: unknown value.
// dlssdDx11Force (OPTISCALER_ADDON_DLSSD_DX11_FORCE=1) lifts the refusal of dlssd on the native DX11 route.
struct BackendRequest
{
    Upscaler upscaler;
    bool fromEnv = false;
    unsigned preset = 0;
    bool dlssdDx11Force = false;
    const char* error = nullptr;
};
const BackendRequest& Request();

// Shared with AddonUpscaleEval (E1.11b): proxy pointer resolution, volatile overrides (DLSSEnabled, Dx11Upscaler, OverlayMenu=true,
// MainDllPath) and NVNGXDx11InputInit on the given device. DLSS / DLSSD adopt the host's already initialised NGX (_nvngx.dll),
// they never initialise or shut it down. Returns the NVSDK_NGX_Result of the init as int.
int StartNgxLayer(ID3D11Device* device, Upscaler backend);

// Undoes StartNgxLayer (hands NGX back to the host first). Features and parameters must be released before.
void StopNgxLayer();

// File name of the loaded module that implements the backend ("none" when it is not loaded). FSR 2.2 / 3.1 are linked into
// the add-on itself.
std::string BackendModule(Upscaler backend);

// Reads the environment variable. Returns true when enabled (the core init must be active).
bool Initialize(LogFn log);

// Called once per present with the native ID3D11Device* and the immediate ID3D11DeviceContext* (as integers).
void OnPresent(uint64_t nativeDevice, uint64_t nativeContext, uint64_t presentCounter);

// Reports an incomplete run (error line) and shuts the NGX layer down if it was started. Safe to call when disabled.
void Shutdown();
} // namespace AddonUpscaler
#endif
