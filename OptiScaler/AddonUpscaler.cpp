#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonUpscaler.h"
#include "AddonCoreInit.h"
#include "AddonHandleCensus.h"
#include "AddonModuleWatch.h"
#include "AddonSettings.h"

#include "State.h"
#include "Util.h"
#include "Logger.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <d3d11.h>
#include <filesystem>
#include <psapi.h>
#include <string>

#include <inputs/NVNGX_DLSS.h>
#include <upscalers/IFeature.h>
#include <upscalers/dlssd/DLSSDFeature_Dx11On12.h>
#include <misc/DeferredRelease.h>
#include <with_dx12/with_dx12.h>
#include <with_dx12/dx11_with_dx12.h>
#include <proxies/FfxApi_Proxy.h>
#include <hooks/Amdxc64_Hooks.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <fstream>
#include <vector>
#include <proxies/Nvngx_Proxy.h>
#include <proxies/XeSS_Proxy.h>
#include <proxies/KernelBase_Proxy.h>
#include <proxies/Kernel32_Proxy.h>
#include <proxies/Ntdll_Proxy.h>
#include <proxies/Dxgi_Proxy.h>

// E1.11a. See AddonUpscaler.h. Everything here goes through the module's own NVSDK_NGX_D3D11_* functions (route D5, recommended).
namespace
{
constexpr uint64_t kStartPresent = 30;     // warm-up presents before the first cycle
constexpr unsigned kCycles = 100;
constexpr unsigned kWarmupCycles = 30; // measured: the process handle count was last seen changing at cycle 2, 5, 5, 10, 10 and 20 in six runs (one-time warm-up), flat afterwards
constexpr unsigned kRenderWidth = 320, kRenderHeight = 180; // C1 render size
constexpr unsigned kOutWidth = 640, kOutHeight = 360;       // C1 display size

enum class Phase
{
    Idle,
    Cycling,
    Done
};

AddonUpscaler::LogFn _log = nullptr;
bool _enabled = false;
bool _ngxStarted = false;
Phase _phase = Phase::Idle;
unsigned _cycle = 0;
unsigned _hooksBefore = 0;
DWORD _handlesInit = 0, _handlesCycle1 = 0, _handlesBefore = 0;
SIZE_T _privateBefore = 0;
std::chrono::steady_clock::time_point _t0;
unsigned _fsrCycles = 0;
bool _cycleFailed = false;
// E1.11c test modes: control = same cycles, sampling and duration without CreateFeature/ReleaseFeature;
// leak = one duplicated process handle every 10 cycles, never closed (the case must FAIL at runtime).
bool _control = false, _injectLeak = false;

DWORD HandleCount()
{
    DWORD count = 0;
    GetProcessHandleCount(GetCurrentProcess(), &count);
    return count;
}

// Minimum of a few samples 20 ms apart: another thread of the host (demo, ReShade, driver) can hold a transient handle.
DWORD StableHandleCount()
{
    DWORD best = HandleCount();
    for (int i = 0; i < 4; ++i)
    {
        Sleep(20);
        best = (std::min)(best, HandleCount());
    }
    return best;
}

SIZE_T PrivateBytes()
{
    PROCESS_MEMORY_COUNTERS_EX counters {};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)))
        return 0;
    return counters.PrivateUsage;
}

void (*_bridgeLog)(const char* format, ...) = nullptr;
bool _bridgeActive = false;
HMODULE _adoptedNgx = nullptr;
const char* _startFailure = "init_failed";
unsigned long _adoptedUnloads = 0;   // AddonModuleWatch::Unloads() at adoption
bool _ngxStale = false;              // the adopted _nvngx.dll is gone: never call into it, never adopt again
bool _bridgeDead = false;            // the bridge was abandoned: nothing of it is released or restarted
bool _bridgeUsesNgx = false;         // the running bridge holds an NGX D3D12 instance of the adopted module
bool _inFinish = false;              // test injection only
void (*_onAbandon)(const char* reason) = nullptr;

// Every abandonment of the bridge goes through here: whatever stays alive belongs to this module, which is therefore pinned.
void MarkBridgeDead(const char* reason)
{
    if (_bridgeDead)
        return;
    _bridgeDead = true;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&_onAbandon), &self);
    if (_onAbandon != nullptr)
        _onAbandon(reason);
}

// The adopted module was unloaded (with or without a reload). The NGX entry points are switched off so that no release path,
// OptiScaler's included, calls into it.
void DropHostNgx(const char* reason)
{
    if (_ngxStale)
        return;
    _ngxStale = true;
    NVNGXProxy::SetDx11Inited(false);
    NVNGXProxy::SetDx12Inited(false);
    if (_bridgeLog != nullptr)
        _bridgeLog("event=addon_upscale_ngx phase=stale reason=%s unloads=%lu calls=disabled", reason,
                   AddonModuleWatch::Unloads() - _adoptedUnloads);
}

// System functions a D3D12 bring-up could detour. Compared before the bridge and after a feature exists.
struct SystemExport
{
    const wchar_t* module;
    const char* function;
    uint64_t before;
};
SystemExport _systemExports[] = {
    { L"d3d12.dll", "D3D12CreateDevice", 0 },   { L"d3d12.dll", "D3D12SerializeRootSignature", 0 },
    { L"d3d12.dll", "D3D12SerializeVersionedRootSignature", 0 },
    { L"d3d12.dll", "D3D12GetInterface", 0 },   { L"dxgi.dll", "CreateDXGIFactory2" , 0 },
    { L"d3d11.dll", "D3D11CreateDevice", 0 },   { L"kernel32.dll", "LoadLibraryExW", 0 },
    { L"kernel32.dll", "GetProcAddress", 0 },
};

uint64_t PrologueOf(const SystemExport& item)
{
    const HMODULE module = GetModuleHandleW(item.module);
    const void* address = module != nullptr ? reinterpret_cast<const void*>(GetProcAddress(module, item.function)) : nullptr;
    if (address == nullptr)
        return 0;
    uint64_t hash = 1469598103934665603ull;
    for (int i = 0; i < 32; ++i)
        hash = (hash ^ static_cast<const uint8_t*>(address)[i]) * 1099511628211ull;
    return hash;
}

void SnapshotSystemPrologues()
{
    for (auto& item : _systemExports)
        item.before = PrologueOf(item);
}

// Only functions that existed before count: a module loaded by the bridge has no earlier bytes to compare with.
unsigned ChangedSystemPrologues()
{
    unsigned changed = 0;
    for (const auto& item : _systemExports)
        changed += item.before != 0 && PrologueOf(item) != item.before ? 1u : 0u;
    return changed;
}

// A detour rewrites the first bytes of a function: compare every exported function of a vendor DLL in memory with its file.
void CountPatchedExports(HMODULE module, unsigned& checked, unsigned& patched)
{
    if (module == nullptr)
        return;
    wchar_t path[MAX_PATH] {};
    if (GetModuleFileNameW(module, path, MAX_PATH) == 0)
        return;
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const auto* base = reinterpret_cast<const uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (data.empty() || dir.VirtualAddress == 0)
        return;
    const auto* exports = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    const auto* functions = reinterpret_cast<const DWORD*>(base + exports->AddressOfFunctions);
    const auto* sections = IMAGE_FIRST_SECTION(nt);
    for (DWORD i = 0; i < exports->NumberOfFunctions; ++i)
    {
        const DWORD rva = functions[i];
        if (rva == 0 || (rva >= dir.VirtualAddress && rva < dir.VirtualAddress + dir.Size))
            continue;
        for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s)
        {
            const auto& section = sections[s];
            if ((section.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0 || rva < section.VirtualAddress ||
                rva + 16 > section.VirtualAddress + section.SizeOfRawData)
                continue;
            const size_t offset = static_cast<size_t>(section.PointerToRawData) + (rva - section.VirtualAddress);
            if (offset + 16 <= data.size())
            {
                ++checked;
                patched += std::memcmp(base + rva, data.data() + offset, 16) != 0 ? 1u : 0u;
            }
            break;
        }
    }
}

// GPU idle, then everything the bridge created goes: deferred objects, NGX on D3D12 (the host's D3D11 NGX is not touched),
// the shared fences, the queue and the device. The counts returned by Release() are logged.
void TeardownBridge()
{
    const AddonUpscaler::HostNgxScope ngxScope;
    const bool idle = AddonUpscaler::BridgeWaitIdle();
    // Two cases where the objects of the bridge must stay alive: the GPU may still be using them, or NGX D3D12 holds them and
    // its module is gone, so it can never be told to let go (releasing the device then crashed inside D3D12Core.dll).
    const bool ngxOrphaned = _ngxStale && _bridgeUsesNgx;
    if (!idle || ngxOrphaned)
    {
        _bridgeActive = false;
        const char* reason = !idle ? "wait_idle_failed" : "host_ngx_gone";
        MarkBridgeDead(reason);
        if (_bridgeLog != nullptr)
            _bridgeLog("event=addon_upscale_bridge phase=abandoned reason=%s device=kept restart=disabled", reason);
        return;
    }
    const size_t deferred = DeferredRelease::Flush();
    int ngxResult = 0;
    ID3D12Device* device = WithDx12::GetD3D12Device();
    if (NVNGXProxy::IsDx12Inited())
    {
        unsigned int remaining = 0;
        if (device != nullptr && NVNGXProxy::D3D12_Shutdown1() != nullptr)
            ngxResult = static_cast<int>(NVNGXProxy::D3D12_Shutdown1()(device, &remaining));
        NVNGXProxy::SetDx12Inited(false);
    }
    Dx11WithDx12::Shutdown();
    unsigned long deviceRefs = 0, queueRefs = 0;
    WithDx12::Shutdown(&deviceRefs, &queueRefs);
    _bridgeActive = false;
    if (_bridgeLog != nullptr)
        _bridgeLog("event=addon_upscale_bridge phase=release idle=%s deferred=%zu ngx_d3d12_shutdown=%d device_refs=%lu "
                   "queue_refs=%lu",
                   idle ? "ok" : "error", deferred, ngxResult, deviceRefs, queueRefs);
}

struct CycleResult
{
    bool ok = false;
    const char* reason = "none";
    bool backendMatch = false;
    bool featureInited = false;
    unsigned renderW = 0, renderH = 0, displayW = 0, displayH = 0;
    int createResult = 0;
};

// The create probe is FSR 2.2 (D3) unless a bridge backend is requested: then each cycle brings the whole bridge up, creates,
// evaluates once on uniform inputs (shared textures and fences exist only after an evaluate), releases and tears it down.
AddonUpscaler::BackendRequest ProbeRequest()
{
    const AddonUpscaler::BackendRequest& request = AddonUpscaler::Request();
    return request.bridge && request.error == nullptr ? request : AddonUpscaler::BackendRequest { Upscaler::FSR22 };
}

ID3D11Texture2D* _probeTextures[7] = {}; // color, depth, motion, output, diffuse, specular, normals

void ReleaseProbeTextures();

bool CreateProbeTextures(ID3D11DeviceContext* context)
{
    if (_probeTextures[0] != nullptr)
        return true;
    ID3D11Device* device = nullptr;
    context->GetDevice(&device);
    static constexpr DXGI_FORMAT formats[7] = { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32_FLOAT,
                                                DXGI_FORMAT_R16G16_FLOAT,       DXGI_FORMAT_R16G16B16A16_FLOAT,
                                                DXGI_FORMAT_R8G8B8A8_UNORM,     DXGI_FORMAT_R8G8B8A8_UNORM,
                                                DXGI_FORMAT_R16G16B16A16_FLOAT };
    bool ok = device != nullptr;
    for (int i = 0; ok && i < 7; ++i)
    {
        D3D11_TEXTURE2D_DESC desc {};
        desc.Width = i == 3 ? kOutWidth : kRenderWidth;
        desc.Height = i == 3 ? kOutHeight : kRenderHeight;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = formats[i];
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (i == 3 ? D3D11_BIND_UNORDERED_ACCESS : D3D11_BIND_RENDER_TARGET);
        ok = !(i == 3 && AddonUpscaler::TestInject("probe_partial")) &&
             SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &_probeTextures[i]));
    }
    if (device != nullptr)
        device->Release();
    if (!ok)
        ReleaseProbeTextures(); // never a half built set: the next call would take it for complete
    return ok;
}

void ReleaseProbeTextures()
{
    unsigned released = 0;
    for (auto& texture : _probeTextures)
    {
        if (texture != nullptr)
        {
            texture->Release();
            ++released;
        }
        texture = nullptr;
    }
    if (released != 0 && released != std::size(_probeTextures) && _bridgeLog != nullptr)
        _bridgeLog("event=addon_upscale_probe_textures result=error released=%u of=%zu", released, std::size(_probeTextures));
}

bool ProbeEvaluate(ID3D11DeviceContext* context, NVSDK_NGX_Handle* handle, NVSDK_NGX_Parameter* params)
{
    static float identity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    if (!CreateProbeTextures(context))
        return false;
    const auto resource = [](int i) { return static_cast<ID3D11Resource*>(_probeTextures[i]); };
    params->Set(NVSDK_NGX_Parameter_Color, resource(0));
    params->Set(NVSDK_NGX_Parameter_Depth, resource(1));
    params->Set(NVSDK_NGX_Parameter_MotionVectors, resource(2));
    params->Set(NVSDK_NGX_Parameter_Output, resource(3));
    params->Set("DLSS.Input.DiffuseAlbedo", resource(4));
    params->Set("DLSS.Input.SpecularAlbedo", resource(5));
    params->Set("GBuffer.Normals", resource(6));
    params->Set("WorldToViewMatrix", static_cast<void*>(identity));
    params->Set("ViewToClipMatrix", static_cast<void*>(identity));
    params->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, kRenderWidth);
    params->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, kRenderHeight);
    params->Set(NVSDK_NGX_Parameter_MV_Scale_X, 1.0f);
    params->Set(NVSDK_NGX_Parameter_MV_Scale_Y, 1.0f);
    params->Set(NVSDK_NGX_Parameter_Jitter_Offset_X, 0.0f);
    params->Set(NVSDK_NGX_Parameter_Jitter_Offset_Y, 0.0f);
    params->Set(NVSDK_NGX_Parameter_Reset, 1);
    unsigned id = 0;
    unsigned long long before = 0, after = 0;
    NVNGXDx11AddonLastUpscale(&id, &before);
    const NVSDK_NGX_Result result = NVSDK_NGX_D3D11_EvaluateFeature(context, handle, params, nullptr);
    return NVNGXDx11AddonLastUpscale(&id, &after) && result == NVSDK_NGX_Result_Success && after == before + 1 &&
           id == handle->Id;
}

// One create/release cycle through the module's NGX entry points. Success means: CreateFeature returned success, the feature
// object exists, is inited, is the FSR 2.2 backend and reports exactly the requested sizes (CreateFeature itself returns
// success even when the backend failed to init and falls back later, so the object is inspected, not only the return code).
CycleResult RunCycle(ID3D11DeviceContext* context, unsigned renderW, unsigned renderH, unsigned outW, unsigned outH)
{
    CycleResult out;
    NVSDK_NGX_Parameter* params = nullptr;
    if (NVSDK_NGX_D3D11_AllocateParameters(&params) != NVSDK_NGX_Result_Success || params == nullptr)
    {
        out.reason = "allocate_parameters";
        return out;
    }
    params->Set(NVSDK_NGX_Parameter_Width, renderW);
    params->Set(NVSDK_NGX_Parameter_Height, renderH);
    params->Set(NVSDK_NGX_Parameter_OutWidth, outW);
    params->Set(NVSDK_NGX_Parameter_OutHeight, outH);
    params->Set(NVSDK_NGX_Parameter_PerfQualityValue, static_cast<int>(NVSDK_NGX_PerfQuality_Value_Balanced));
    params->Set(NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags,
                static_cast<int>(NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure));

    const AddonUpscaler::BackendRequest request = ProbeRequest();
    const bool rr = request.upscaler == Upscaler::DLSSD;
    if (rr)
    {
        params->Set("DLSS.Denoise.Mode", 1);
        params->Set("DLSS.Roughness.Mode", 1u);
        params->Set("DLSS.Use.HW.Depth", 1u);
    }

    State::Instance().currentFeature = nullptr;
    NVSDK_NGX_Handle* handle = nullptr;
    const NVSDK_NGX_Result created = NVSDK_NGX_D3D11_CreateFeature(
        context, rr ? NVSDK_NGX_Feature_RayReconstruction : NVSDK_NGX_Feature_SuperSampling, params, &handle);
    out.createResult = static_cast<int>(created);

    IFeature* feature = State::Instance().currentFeature;
    if (created != NVSDK_NGX_Result_Success)
        out.reason = "create_feature_failed";
    else if (handle == nullptr)
        out.reason = "no_handle";
    else if (feature == nullptr)
        out.reason = "feature_not_inited";
    else if (!feature->IsInited())
        out.reason = "feature_not_inited";
    else
    {
        out.featureInited = true;
        out.backendMatch = AddonUpscaler::BackendName(feature) == request.name;
        out.renderW = feature->RenderWidth();
        out.renderH = feature->RenderHeight();
        out.displayW = feature->DisplayWidth();
        out.displayH = feature->DisplayHeight();
        if (!out.backendMatch)
            out.reason = request.bridge ? "backend_mismatch" : "backend_not_fsr22";
        else if (outW == 0 || outH == 0)
            out.reason = "zero_output_size"; // the core's FSR 2.2 DX11 backend accepts 0x0 (observed); the add-on rejects it here
        else if (out.displayW != outW || out.displayH != outH || out.renderW != renderW || out.renderH != renderH ||
                 outW == 0 || outH == 0)
            out.reason = "size_mismatch";
        else if (request.bridge && !ProbeEvaluate(context, handle, params))
            out.reason = "evaluate_failed";
        else
            out.ok = true;
    }

    const AddonUpscaler::HostNgxScope ngxScope;
    if (handle != nullptr)
    {
        const unsigned handleId = handle->Id;
        if (AddonUpscaler::BridgeWaitIdle())
            NVSDK_NGX_D3D11_ReleaseFeature(handle);
        // A failed init leaves a backend change request behind (CreateFeature fallback path): this probe never uses it.
        State::Instance().changeBackend.erase(handleId);
        State::Instance().newBackend = Upscaler::Reset;
    }
    State::Instance().currentFeature = nullptr;
    if (ngxScope.Usable())
        NVSDK_NGX_D3D11_DestroyParameters(params);
    return out;
}

void Finish(ID3D11DeviceContext* context)
{
    const DWORD handlesAfter = StableHandleCount();
    const SIZE_T privateAfter = PrivateBytes();
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - _t0).count();

    // Negative control: output size 0x0 must be reported as an error, not crash.
    const auto finishBackend = ProbeRequest();
    bool started = true;
    if (finishBackend.bridge && !_bridgeActive)
    {
        Microsoft::WRL::ComPtr<ID3D11Device> finishDevice;
        context->GetDevice(&finishDevice);
        _inFinish = true;
        started = AddonUpscaler::StartNgxLayer(finishDevice.Get(), finishBackend) ==
                  static_cast<int>(NVSDK_NGX_Result_Success);
        _inFinish = false;
    }
    // Without a started layer the control would "pass" for the wrong reason: it is not run.
    CycleResult negative;
    negative.reason = "control_not_run_start_failed";
    if (started)
        negative = RunCycle(context, kRenderWidth, kRenderHeight, 0, 0);
    const char* name = ProbeRequest().name;
    _log("event=addon_upscale_create result=%s control=zero_output backend=%s out=0x0 reason=%s create_result=%d core_feature_inited=%d",
         negative.ok ? "ok" : "error", name, negative.ok ? "unexpected_ok" : negative.reason, negative.createResult,
         negative.featureInited ? 1 : 0);

    if (_ngxStarted)
    {
        AddonUpscaler::StopNgxLayer();
        _ngxStarted = false;
    }
    ReleaseProbeTextures();
    const unsigned hooksAfter = AddonCoreInit::HooksChangedSinceBaseline();
    const bool ok = !_cycleFailed && _fsrCycles == kCycles && started && negative.ok == false;
    if (ok)
    {
        _log("event=addon_upscale_create result=ok backend=%s cycles=%u handles_before=%lu handles_after=%lu hooks_installed=%u "
             "route=ngx_in_process render=%ux%u display=%ux%u warmup_cycles=%u handles_init=%lu handles_cycle1=%lu hooks_before=%u private_kb_before=%llu "
             "private_kb_after=%llu elapsed_ms=%lld",
             name, _fsrCycles, static_cast<unsigned long>(_handlesBefore), static_cast<unsigned long>(handlesAfter), hooksAfter,
             kRenderWidth, kRenderHeight, kOutWidth, kOutHeight, kWarmupCycles, static_cast<unsigned long>(_handlesInit),
             static_cast<unsigned long>(_handlesCycle1), _hooksBefore,
             static_cast<unsigned long long>(_privateBefore / 1024), static_cast<unsigned long long>(privateAfter / 1024),
             static_cast<long long>(elapsedMs));
    }
    else
    {
        _log("event=addon_upscale_create result=error backend=%s cycles=%u handles_before=%lu handles_after=%lu hooks_installed=%u "
             "route=ngx_in_process reason=%s",
             name, _fsrCycles, static_cast<unsigned long>(_handlesBefore), static_cast<unsigned long>(handlesAfter), hooksAfter,
             _cycleFailed ? "cycle_failed"
                          : (!started ? "control_not_run"
                                      : (negative.ok ? "negative_control_passed_unexpectedly" : "cycle_count")));
    }
    _phase = Phase::Done;
}
} // namespace

namespace
{
AddonUpscaler::BackendRequest ReadRequest()
{
    // Nothing configured (no variable, no setting): FSR 3.1 on D3D11. The E1.11a create probe stays FSR 2.2 (ProbeRequest).
    AddonUpscaler::BackendRequest request { Upscaler::FSR31 };
    request.name = "fsr31";
    wchar_t text[16] {};
    // E1.14e1: environment variable, else the setting of ReShade's config.
    std::wstring name = AddonSettings::Value(L"OPTISCALER_ADDON_UPSCALER");
    DWORD size = 0;
    if (!name.empty())
    {
        request.fromEnv = true;
        struct Choice
        {
            const char* name;
            Upscaler upscaler;
            bool bridge;
        };
        static constexpr Choice choices[] = {
            { "fsr22", Upscaler::FSR22, false },       { "fsr31", Upscaler::FSR31, false },
            { "dlss", Upscaler::DLSS, false },         { "dlssd", Upscaler::DLSSD, false },
            { "xess", Upscaler::XeSS, false },         { "fsr21_12", Upscaler::FSR21_on12, true },
            { "fsr22_12", Upscaler::FSR22_on12, true }, { "ffx_12", Upscaler::FFX_on12, true },
            { "xess_12", Upscaler::XeSS_on12, true },  { "dlss_12", Upscaler::DLSS_on12, true },
            { "dlssd_12", Upscaler::DLSSD, true },
        };
        request.error = "invalid_backend";
        for (const Choice& choice : choices)
            if (name == std::wstring(choice.name, choice.name + strlen(choice.name)))
            {
                request.upscaler = choice.upscaler;
                request.bridge = choice.bridge;
                request.name = choice.name;
                request.error = nullptr;
            }
    }
    name = AddonSettings::Value(L"OPTISCALER_ADDON_FFX_INDEX");
    // A stored FFX index means nothing for another backend (the variable stays strict, as before).
    if (!name.empty() && (request.upscaler == Upscaler::FFX_on12 ||
                          AddonSettings::FromEnvironment(L"OPTISCALER_ADDON_FFX_INDEX")))
    {
        if (name.size() == 1 && name[0] >= L'0' && name[0] <= L'9' && request.upscaler == Upscaler::FFX_on12)
            request.ffxIndex = name[0] - L'0';
        else
            request.error = "invalid_ffx_index";
    }
    name = AddonSettings::Value(L"OPTISCALER_ADDON_DLSS_PRESET");
    if (!name.empty())
    {
        if (name.size() == 1 && name[0] >= L'A' && name[0] <= L'O')
            request.preset = static_cast<unsigned>(name[0] - L'A') + 1; // NVSDK_NGX_DLSS_Hint_Render_Preset_A == 1
        else
            request.error = "invalid_preset";
    }
    request.dlssdDx11Force =
        GetEnvironmentVariableW(L"OPTISCALER_ADDON_DLSSD_DX11_FORCE", text, _countof(text)) == 1 && text[0] == L'1';
    return request;
}

std::filesystem::path ModuleFile(HMODULE module)
{
    wchar_t path[MAX_PATH] {};
    const DWORD length = module != nullptr ? GetModuleFileNameW(module, path, MAX_PATH) : 0;
    return length != 0 && length < MAX_PATH ? std::filesystem::path(path) : std::filesystem::path();
}
} // namespace

namespace AddonUpscaler
{
const BackendRequest& Request()
{
    static const BackendRequest request = ReadRequest();
    return request;
}

std::string BackendModule(Upscaler backend)
{
    std::string names;
    const auto add = [&names](const std::filesystem::path& file) {
        if (!file.empty())
            names += (names.empty() ? "" : "+") + wstring_to_string(file.filename().wstring());
    };
    if (backend == Upscaler::XeSS)
        add(ModuleFile(XeSSProxy::ModuleDx11()));
    else if (backend == Upscaler::XeSS_on12)
        add(ModuleFile(XeSSProxy::Module()));
    else if (backend == Upscaler::FFX_on12)
        add(ModuleFile(FfxApiProxy::Dx12Module_SR() != nullptr ? FfxApiProxy::Dx12Module_SR() : FfxApiProxy::Dx12Module()));
    else if (backend == Upscaler::DLSS || backend == Upscaler::DLSS_on12 || backend == Upscaler::DLSSD)
    {
        const bool superSampling = backend != Upscaler::DLSSD;
        // The snippet is loaded by the driver's NGX, not by us: every loaded module of that snippet is reported (an OTA
        // snippet lives under ...\NGX\models\<feature>\ with another file name).
        const wchar_t* file = superSampling ? L"nvngx_dlss.dll" : L"nvngx_dlssd.dll";
        const wchar_t* models = superSampling ? L"\\ngx\\models\\dlss\\" : L"\\ngx\\models\\dlssd\\";
        HMODULE modules[1024] {};
        DWORD bytes = 0;
        if (EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes))
        {
            const size_t count = (std::min)(static_cast<size_t>(bytes / sizeof(HMODULE)), static_cast<size_t>(_countof(modules)));
            for (size_t i = 0; i < count; ++i)
            {
                const std::filesystem::path path = ModuleFile(modules[i]);
                std::wstring lower = path.wstring();
                CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
                if (_wcsicmp(path.filename().c_str(), file) == 0 || lower.find(models) != std::wstring::npos)
                    add(path);
            }
        }
    }
    else
        add(ModuleFile(dllModule)); // FSR 2.x / FSR 3.1 native DX11: static libraries of the add-on
    return names.empty() ? "none" : names;
}

bool UsesHostNgx(const BackendRequest& backend)
{
    return backend.upscaler == Upscaler::DLSS || backend.upscaler == Upscaler::DLSS_on12 ||
           backend.upscaler == Upscaler::DLSSD;
}

std::string BackendName(IFeature* feature)
{
    if (feature == nullptr)
        return "none";
    if (feature->GetUpscalerType() == Upscaler::DLSSD && feature->IsWithDx12())
        return "dlssd_12";
    return UpscalerToCode(feature->GetUpscalerType());
}

void SetLog(void (*log)(const char* format, ...)) { _bridgeLog = log; }

const char* StartFailure() { return _startFailure; }

void LocateSnippets()
{
    wchar_t modulePath[MAX_PATH] {};
    GetModuleFileNameW(dllModule, modulePath, MAX_PATH);
    const std::filesystem::path addonDir = std::filesystem::path(modulePath).parent_path();
    const auto snippet = [&addonDir](const wchar_t* name, std::optional<std::wstring>& out) {
        for (const auto& folder : { Util::ExePath().parent_path(), addonDir / L"OptiScaler" })
        {
            std::error_code ec;
            if (std::filesystem::exists(folder / name, ec))
            {
                out = (folder / name).wstring();
                return;
            }
        }
    };
    snippet(L"nvngx_dlss.dll", State::Instance().NVNGX_DLSS_Path);
    snippet(L"nvngx_dlssd.dll", State::Instance().NVNGX_DLSSD_Path);
}

bool TestInject(const char* token)
{
    static const std::string list = []
    {
        char value[128] {};
        const DWORD size = GetEnvironmentVariableA("OPTISCALER_ADDON_TEST_INJECT", value, sizeof(value));
        return size != 0 && size < sizeof(value) ? "," + std::string(value) + "," : std::string();
    }();
    return !list.empty() && list.find("," + std::string(token) + ",") != std::string::npos;
}

HostNgxScope::HostNgxScope()
{
    if (_adoptedNgx == nullptr)
        return;
    HMODULE pin = nullptr;
    GetModuleHandleExW(0, L"_nvngx.dll", &pin); // counted reference, released by the destructor
    _pin = pin;
    if (!_ngxStale)
    {
        if (AddonModuleWatch::Unloads() != _adoptedUnloads)
            DropHostNgx("unloaded");
        else if (pin != _adoptedNgx)
            DropHostNgx("replaced");
        else if (TestInject("ngx_reload"))
            DropHostNgx("injected");
    }
    _usable = !_ngxStale;
}

HostNgxScope::~HostNgxScope()
{
    if (_pin != nullptr)
        FreeLibrary(static_cast<HMODULE>(_pin));
}

bool NoteHostNgxReloaded()
{
    if (_adoptedNgx == nullptr)
        return false;
    DropHostNgx("module_reloaded");
    return true;
}

bool BridgeDead() { return _bridgeDead; }
bool NgxStale() { return _ngxStale; }
void SetOnAbandon(void (*callback)(const char* reason)) { _onAbandon = callback; }

bool BridgeWaitIdle()
{
    if (_bridgeDead)
        return false;
    if (!_bridgeActive)
        return true;
    ID3D12Device* device = WithDx12::GetD3D12Device();
    ID3D12CommandQueue* queue = WithDx12::GetD3D12CommandQueue();
    if (device == nullptr || queue == nullptr)
        return true; // nothing was ever submitted
    bool idle = false;
    ID3D12Fence* fence = nullptr;
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (done != nullptr && SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
        SUCCEEDED(queue->Signal(fence, 1)) && SUCCEEDED(fence->SetEventOnCompletion(1, done)))
        idle = WaitForSingleObject(done, 5000) == WAIT_OBJECT_0;
    const bool injected = TestInject("wait_idle");
    // After a failed wait the fence and the event may still be signalled by the queue: they are left alone too.
    if (idle && fence != nullptr)
        fence->Release();
    if (idle && done != nullptr)
        CloseHandle(done);
    if (injected)
        idle = false;
    if (!idle)
    {
        if (_bridgeLog != nullptr)
            _bridgeLog("event=addon_upscale_bridge phase=wait_idle result=error reason=%s timeout_ms=5000",
                       injected ? "injected" : "timeout_or_failure");
        MarkBridgeDead("wait_idle_failed");
    }
    return idle;
}

void LogBridgeReady(ID3D11Device* device, unsigned long long frame)
{
    if (!_bridgeActive || _bridgeLog == nullptr)
        return;
    ID3D12Device* device12 = WithDx12::GetD3D12Device();
    unsigned adapterMatch = 0;
    IDXGIDevice* dxgi = nullptr;
    if (device != nullptr && device12 != nullptr && SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi))))
    {
        IDXGIAdapter* adapter = nullptr;
        DXGI_ADAPTER_DESC desc {};
        if (SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&desc)))
        {
            const LUID luid = device12->GetAdapterLuid();
            adapterMatch = desc.AdapterLuid.LowPart == luid.LowPart && desc.AdapterLuid.HighPart == luid.HighPart ? 1u : 0u;
        }
        if (adapter != nullptr)
            adapter->Release();
        dxgi->Release();
    }
    unsigned checked = 0, patched = 0;
    for (const HMODULE module : { XeSSProxy::Module(), FfxApiProxy::Dx12Module_SR(), FfxApiProxy::Dx12Module() })
        CountPatchedExports(module, checked, patched);
    _bridgeLog("event=addon_upscale_bridge phase=ready frame=%llu api=d3d12 device=0x%llX queue=0x%llX adapter_match=%u "
               "system_prologues_changed=%u vendor_exports=%u vendor_exports_patched=%u",
               frame, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(device12)),
               static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(WithDx12::GetD3D12CommandQueue())), adapterMatch,
               ChangedSystemPrologues(), checked, patched);
}

void StopNgxLayer()
{
    if (_bridgeActive)
        TeardownBridge();
    // NGX belongs to the host: with the flag set, NVSDK_NGX_D3D11_Shutdown would call the driver's shutdown.
    if (NVNGXProxy::IsDx11Inited())
        NVNGXProxy::SetDx11Inited(false);
    if (!_bridgeDead) // the core's shutdown also releases bridge objects
        NVSDK_NGX_D3D11_Shutdown();
}

int StartNgxLayerOnce(ID3D11Device* device, const BackendRequest& request);

int StartNgxLayer(ID3D11Device* device, const BackendRequest& request)
{
    _startFailure = "init_failed";
    if (request.bridge && _bridgeDead)
    {
        _startFailure = "bridge_abandoned";
        return static_cast<int>(NVSDK_NGX_Result_FAIL_NotInitialized);
    }
    const int result = StartNgxLayerOnce(device, request);
    if (result != static_cast<int>(NVSDK_NGX_Result_Success))
    {
        // A failed start leaves nothing behind.
        if (_bridgeActive)
            TeardownBridge();
        if (NVNGXProxy::IsDx11Inited())
            NVNGXProxy::SetDx11Inited(false);
    }
    return result;
}

int StartNgxLayerOnce(ID3D11Device* device, const BackendRequest& request)
{
    const Upscaler backend = request.upscaler;
    // Pointer resolution only (GetProcAddress); the proxy DllMain that normally runs them is not part of the add-on frontend.
    KernelBaseProxy::Init();
    NtdllProxy::Init();
    Kernel32Proxy::Init();
    DxgiProxy::Init();

    Config* config = Config::Instance();
    const bool ngx = UsesHostNgx(request);
    config->DLSSEnabled.set_volatile_value(ngx);
    config->Dx11Upscaler.set_volatile_value(backend == Upscaler::DLSSD ? Upscaler::FSR22 : backend);
    config->OverlayMenu.set_volatile_value(true);
    // A game preset may skip the first frames: that returns success without upscaling, which is a failure for the add-on.
    config->SkipFirstFrames.set_volatile_value(0);
    DLSSDFeatureDx11On12::Selected = backend == Upscaler::DLSSD && request.bridge;
    if (request.ffxIndex >= 0)
        config->FfxUpscalerIndex.set_volatile_value(request.ffxIndex);
    if (request.bridge)
    {
        // The DLL-export detours of the proxy frontend (input interception, FSR 4 patches) have no use here.
        config->EnableFfxInputs.set_volatile_value(false);
        config->EnableXeSSInputs.set_volatile_value(false);
        FfxApiProxy::skipFsr4Hooks = true;
        Amdxc64Hooks::disabled = true;
        // The add-on never passes a bias mask to its own feature. XeSS through the bridge treats that as a missing required
        // input (error line, then a backend change the add-on refuses), so the mask is switched off up front.
        if (backend == Upscaler::XeSS_on12)
            config->DisableReactiveMask.set_volatile_value(true);
        SnapshotSystemPrologues();
        _bridgeActive = true;
        _bridgeUsesNgx = ngx;
    }

    wchar_t modulePath[MAX_PATH] {};
    GetModuleFileNameW(dllModule, modulePath, MAX_PATH);
    const std::filesystem::path addonDir = std::filesystem::path(modulePath).parent_path();
    const std::wstring dataPath = addonDir.wstring();

    // Only the proxy's init sets these: the core throws on an empty MainDllPath, and without the snippet paths the provider
    // silently creates FSR 2.2 instead of DLSS / DLSSD.
    config->MainDllPath.set_volatile_value((addonDir / L"OptiScaler").wstring());
    LocateSnippets();

    if (ngx)
    {
        AddonModuleWatch::Start();
        const HMODULE hostNgx = GetModuleHandleW(L"_nvngx.dll");
        if (hostNgx == nullptr)
        {
            _startFailure = "host_ngx_missing";
            return static_cast<int>(NVSDK_NGX_Result_FAIL_NotInitialized);
        }
        // The function pointers are resolved once. A host that unloaded and reloaded its NGX would leave them dangling: refuse.
        if (_ngxStale || (_adoptedNgx != nullptr &&
                          (hostNgx != _adoptedNgx || AddonModuleWatch::Unloads() != _adoptedUnloads)))
        {
            _startFailure = "host_ngx_reloaded";
            return static_cast<int>(NVSDK_NGX_Result_FAIL_NotInitialized);
        }
        if (_adoptedNgx == nullptr)
            _adoptedUnloads = AddonModuleWatch::Unloads();
        _adoptedNgx = hostNgx;
        NVNGXProxy::InitNVNGX(hostNgx);
        if (!request.bridge)
            NVNGXProxy::SetDx11Inited(true);
        if ((backend == Upscaler::DLSS || backend == Upscaler::DLSS_on12) && Request().preset != 0)
        {
            config->RenderPresetOverride.set_volatile_value(true);
            config->RenderPresetForAll.set_volatile_value(Request().preset);
        }
    }

    // The bridge initialises NGX on D3D12 for real, and the runtime only accepts a GUID-like project id there.
    const char* projectId = request.bridge ? "6f1b7c2e-9a43-4d0b-8e57-2c5a1d9b4f60" : "OptiScalerAddon";
    if (TestInject("start_ngx_fail") || (_inFinish && TestInject("finish_start_fail")))
        return static_cast<int>(NVSDK_NGX_Result_FAIL_NotInitialized);
    const NVSDK_NGX_Result init = NVNGXDx11InputInit(projectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", dataPath.c_str(),
                                                     device, nullptr, NVSDK_NGX_Version_API);
    if (init != NVSDK_NGX_Result_Success && ngx)
        NVNGXProxy::SetDx11Inited(false);
    return static_cast<int>(init);
}

bool Initialize(LogFn log)
{
    _log = log;
    _bridgeLog = log;
    _enabled = false;
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_UPSCALE_CREATE", value, _countof(value));
    if (size == 0)
        return false;
    if (size != 1 || value[0] != L'1')
    {
        _log("event=addon_upscale_create result=error reason=invalid_env");
        return false;
    }
    if (!AddonCoreInit::IsActive())
    {
        _log("event=addon_upscale_create result=error reason=core_init_not_active");
        return false;
    }
    wchar_t mode[16] {};
    const DWORD modeSize = GetEnvironmentVariableW(L"OPTISCALER_ADDON_UPSCALE_CREATE_MODE", mode, _countof(mode));
    _control = modeSize != 0 && modeSize < _countof(mode) && wcscmp(mode, L"control") == 0;
    _injectLeak = modeSize != 0 && modeSize < _countof(mode) && wcscmp(mode, L"leak") == 0;
    _enabled = true;
    return true;
}

void OnPresent(uint64_t nativeDevice, uint64_t nativeContext, uint64_t presentCounter)
{
    if (!_enabled || _phase == Phase::Done || presentCounter < kStartPresent || nativeDevice == 0 || nativeContext == 0)
        return;

    auto* device = reinterpret_cast<ID3D11Device*>(nativeDevice);
    auto* context = reinterpret_cast<ID3D11DeviceContext*>(nativeContext);

    if (_phase == Phase::Idle)
    {
        _hooksBefore = AddonCoreInit::HooksChangedSinceBaseline();

        const BackendRequest probe = ProbeRequest();
        const int init = StartNgxLayer(device, probe);
        _log("event=addon_upscale_route route=ngx_in_process init=NVNGXDx11InputInit init_result=%d dlss_enabled=%u upscaler=%s "
             "overlay_menu=1 hooks_before=%u render=%ux%u display=%ux%u size_source=c1_constant",
             init, UsesHostNgx(probe) ? 1u : 0u, probe.name, _hooksBefore, kRenderWidth, kRenderHeight, kOutWidth, kOutHeight);
        if (init != static_cast<int>(NVSDK_NGX_Result_Success))
        {
            _log("event=addon_upscale_create result=error backend=%s reason=init_failed init_result=%d", probe.name, init);
            _phase = Phase::Done;
            return;
        }
        _ngxStarted = true;
        _handlesInit = HandleCount();
        _privateBefore = PrivateBytes();
        _t0 = std::chrono::steady_clock::now();
        _log("event=addon_upscale_census_mode mode=%s", _control ? "control" : (_injectLeak ? "leak" : "normal"));
        AddonHandleCensus::Start(_log);
        _phase = Phase::Cycling;
        return;
    }

    // One cycle per present keeps the window responsive (every release sleeps 500 ms inside the core).
    ++_cycle;
    CycleResult result;
    if (_control)
    {
        Sleep(500); // the core's release sleep, so the run lasts as long as the normal one
        result.ok = true;
    }
    else
    {
        const BackendRequest probe = ProbeRequest();
        // The bridge was torn down at the end of the previous cycle (the first one is still up from Idle).
        if (probe.bridge && !_bridgeActive && StartNgxLayer(device, probe) != static_cast<int>(NVSDK_NGX_Result_Success))
            result.reason = "init_failed";
        else
            result = RunCycle(context, kRenderWidth, kRenderHeight, kOutWidth, kOutHeight);
        if (probe.bridge)
        {
            if (result.ok && _cycle == 1)
                LogBridgeReady(device, presentCounter);
            // Also after the last cycle: every census sample has to see the same state. Finish() brings the bridge up again.
            if (!_cycleFailed && result.ok)
                TeardownBridge();
        }
    }
    if (_injectLeak && _cycle % 10 == 0)
    {
        HANDLE leaked = nullptr;
        DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &leaked, 0, FALSE, DUPLICATE_SAME_ACCESS);
    }
    if (result.ok)
        ++_fsrCycles;
    else
    {
        _cycleFailed = true;
        _log("event=addon_upscale_cycle result=error cycle=%u reason=%s create_result=%d", _cycle, result.reason, result.createResult);
    }
    if (_cycle == 1)
        _handlesCycle1 = HandleCount();
    if (_cycle == kWarmupCycles)
        _handlesBefore = StableHandleCount(); // steady-state baseline after the one-time warm-up
    if (_cycle == 1 || _cycle == 2 || _cycle == 5 || _cycle % 10 == 0)
        _log("event=addon_upscale_handles cycle=%u handles=%lu", _cycle, static_cast<unsigned long>(HandleCount()));
    AddonHandleCensus::Sample(_cycle);
    if (_cycle >= kCycles || _cycleFailed)
        Finish(context);
}

void Shutdown()
{
    if (!_enabled)
        return;
    if (_phase == Phase::Cycling)
    {
        _log("event=addon_upscale_create result=error backend=%s reason=incomplete cycles=%u", ProbeRequest().name, _fsrCycles);
        _phase = Phase::Done;
    }
    else if (_phase == Phase::Idle)
    {
        _log("event=addon_upscale_create result=error backend=%s reason=not_started", ProbeRequest().name);
        _phase = Phase::Done;
    }
    if (_ngxStarted)
    {
        StopNgxLayer();
        _ngxStarted = false;
    }
    ReleaseProbeTextures();
    _enabled = false;
}
} // namespace AddonUpscaler
#endif
