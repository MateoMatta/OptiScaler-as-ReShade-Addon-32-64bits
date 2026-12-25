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
class IFeature;

namespace AddonUpscaler
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// E1.14a: native DX11 backend of the E1.11b evaluation, OPTISCALER_ADDON_UPSCALER = fsr22 | fsr31 | dlss | dlssd | xess, and
// DLSS preset OPTISCALER_ADDON_DLSS_PRESET = A..O (0 = unset). Both are read once. error != nullptr: unknown value.
// E1.14b: fsr21_12 | fsr22_12 | ffx_12 | xess_12 | dlss_12 | dlssd_12 run the backend on D3D12 through OptiScaler's D3D11 ->
// D3D12 bridge (bridge = true). OPTISCALER_ADDON_FFX_INDEX = 0..9 picks one of the versions the FFX DLL lists (ffx_12 only).
// dlssdDx11Force (OPTISCALER_ADDON_DLSSD_DX11_FORCE=1) lifts the refusal of dlssd on the native DX11 route.
struct BackendRequest
{
    Upscaler upscaler;
    bool bridge = false;
    const char* name = "fsr22"; // the requested value, compared with BackendName() of the live object
    int ffxIndex = -1;
    bool fromEnv = false;
    unsigned preset = 0;
    bool dlssdDx11Force = false;
    const char* error = nullptr;
};
const BackendRequest& Request();

// Shared with AddonUpscaleEval (E1.11b): proxy pointer resolution, volatile overrides (DLSSEnabled, Dx11Upscaler, OverlayMenu=true,
// MainDllPath) and NVNGXDx11InputInit on the given device. DLSS / DLSSD adopt the host's already initialised NGX (_nvngx.dll),
// they never initialise or shut down the host's D3D11 NGX. Returns the NVSDK_NGX_Result of the init as int; StartFailure() says
// why when the add-on itself refused.
int StartNgxLayer(ID3D11Device* device, const BackendRequest& backend);
const char* StartFailure();

// True for the backends that live inside the host's NGX (release them before the host shuts it down).
bool UsesHostNgx(const BackendRequest& backend);

// "none", or the code of the live object; a DLSS-RR feature on the bridge is "dlssd_12".
std::string BackendName(IFeature* feature);

// E1.14b, bridge only (no effect otherwise). WaitIdle: CPU wait (5 s timeout, logged) until the D3D12 queue has finished, call
// it before releasing a feature. LogBridgeReady: one line with the D3D12 objects and the hook measurements, after a creation.
bool BridgeWaitIdle();

// Where the DLSS snippets are (the program's folder, then OptiScaler\\). NGX keeps the search paths of its first start on a
// device, and with the DLSS-G output that start is Streamline's: the paths have to be known before the FG swapchain.
void LocateSnippets();

// E1.14e1. Declared test mode: true when OPTISCALER_ADDON_TEST_INJECT (comma separated) holds this token.
bool TestInject(const char* token);

// E1.14e1, adopted host NGX (DLSS / DLSSD). Hold one scope around every call that can end in _nvngx.dll after start (release of
// features and parameters, shutdown): it pins the module for the duration and says whether it is still the image that was adopted.
// When it is not (Usable() false), the NGX entry points are switched off: nothing calls into it and our parameter block must be
// forgotten, not destroyed.
class HostNgxScope
{
  public:
    HostNgxScope();
    ~HostNgxScope();
    bool Usable() const { return _usable; }
    HostNgxScope(const HostNgxScope&) = delete;
    HostNgxScope& operator=(const HostNgxScope&) = delete;

  private:
    void* _pin = nullptr;
    bool _usable = true;
};
// From AddonNgxObserver: the module that carried the hooks was unloaded.
// Returns true when NGX had been adopted: its entry points are then off for good.
bool NoteHostNgxReloaded();
// True once the DX11-DX12 bridge was abandoned: nothing of it may be used again.
bool BridgeDead();
// True once the adopted NGX module is gone: it is never adopted again.
bool NgxStale();
// Called once, at the moment of abandonment, with the reason.
void SetOnAbandon(void (*callback)(const char* reason));
void LogBridgeReady(ID3D11Device* device, unsigned long long frame);
void SetLog(void (*log)(const char* format, ...));

// Undoes StartNgxLayer (hands NGX back to the host first). Features and parameters must be released before. On the bridge it
// also finishes the GPU work, shuts down NGX on D3D12, and releases the fences, the queue and the device (one "release" line).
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
