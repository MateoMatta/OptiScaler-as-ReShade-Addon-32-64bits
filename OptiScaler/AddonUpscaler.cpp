#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonUpscaler.h"
#include "AddonCoreInit.h"
#include "AddonHandleCensus.h"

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

struct CycleResult
{
    bool ok = false;
    const char* reason = "none";
    bool backendFsr22 = false;
    bool featureInited = false;
    unsigned renderW = 0, renderH = 0, displayW = 0, displayH = 0;
    int createResult = 0;
};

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

    State::Instance().currentFeature = nullptr;
    NVSDK_NGX_Handle* handle = nullptr;
    const NVSDK_NGX_Result created =
        NVSDK_NGX_D3D11_CreateFeature(context, NVSDK_NGX_Feature_SuperSampling, params, &handle);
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
        out.backendFsr22 = feature->GetUpscalerType() == Upscaler::FSR22;
        out.renderW = feature->RenderWidth();
        out.renderH = feature->RenderHeight();
        out.displayW = feature->DisplayWidth();
        out.displayH = feature->DisplayHeight();
        if (!out.backendFsr22)
            out.reason = "backend_not_fsr22";
        else if (outW == 0 || outH == 0)
            out.reason = "zero_output_size"; // the core's FSR 2.2 DX11 backend accepts 0x0 (observed); the add-on rejects it here
        else if (out.displayW != outW || out.displayH != outH || out.renderW != renderW || out.renderH != renderH ||
                 outW == 0 || outH == 0)
            out.reason = "size_mismatch";
        else
            out.ok = true;
    }

    if (handle != nullptr)
    {
        const unsigned handleId = handle->Id;
        NVSDK_NGX_D3D11_ReleaseFeature(handle);
        // A failed init leaves a backend change request behind (CreateFeature fallback path): this probe never uses it.
        State::Instance().changeBackend.erase(handleId);
        State::Instance().newBackend = Upscaler::Reset;
    }
    State::Instance().currentFeature = nullptr;
    NVSDK_NGX_D3D11_DestroyParameters(params);
    return out;
}

void Finish(ID3D11DeviceContext* context)
{
    const DWORD handlesAfter = StableHandleCount();
    const SIZE_T privateAfter = PrivateBytes();
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - _t0).count();

    // Negative control: output size 0x0 must be reported as an error, not crash.
    const CycleResult negative = RunCycle(context, kRenderWidth, kRenderHeight, 0, 0);
    _log("event=addon_upscale_create result=%s control=zero_output backend=fsr22 out=0x0 reason=%s create_result=%d core_feature_inited=%d",
         negative.ok ? "ok" : "error", negative.ok ? "unexpected_ok" : negative.reason, negative.createResult,
         negative.featureInited ? 1 : 0);

    if (_ngxStarted)
    {
        AddonUpscaler::StopNgxLayer();
        _ngxStarted = false;
    }
    const unsigned hooksAfter = AddonCoreInit::HooksChangedSinceBaseline();
    const bool ok = !_cycleFailed && _fsrCycles == kCycles && negative.ok == false;
    if (ok)
    {
        _log("event=addon_upscale_create result=ok backend=fsr22 cycles=%u handles_before=%lu handles_after=%lu hooks_installed=%u "
             "route=ngx_in_process render=%ux%u display=%ux%u warmup_cycles=%u handles_init=%lu handles_cycle1=%lu hooks_before=%u private_kb_before=%llu "
             "private_kb_after=%llu elapsed_ms=%lld",
             _fsrCycles, static_cast<unsigned long>(_handlesBefore), static_cast<unsigned long>(handlesAfter), hooksAfter,
             kRenderWidth, kRenderHeight, kOutWidth, kOutHeight, kWarmupCycles, static_cast<unsigned long>(_handlesInit),
             static_cast<unsigned long>(_handlesCycle1), _hooksBefore,
             static_cast<unsigned long long>(_privateBefore / 1024), static_cast<unsigned long long>(privateAfter / 1024),
             static_cast<long long>(elapsedMs));
    }
    else
    {
        _log("event=addon_upscale_create result=error backend=fsr22 cycles=%u handles_before=%lu handles_after=%lu hooks_installed=%u "
             "route=ngx_in_process reason=%s",
             _fsrCycles, static_cast<unsigned long>(_handlesBefore), static_cast<unsigned long>(handlesAfter), hooksAfter,
             _cycleFailed ? "cycle_failed" : (negative.ok ? "negative_control_passed_unexpectedly" : "cycle_count"));
    }
    _phase = Phase::Done;
}
} // namespace

namespace
{
AddonUpscaler::BackendRequest ReadRequest()
{
    AddonUpscaler::BackendRequest request { Upscaler::FSR22 };
    wchar_t text[16] {};
    DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_UPSCALER", text, _countof(text));
    if (size != 0)
    {
        request.fromEnv = true;
        const std::wstring name = size < _countof(text) ? text : L"";
        if (name == L"fsr22")
            request.upscaler = Upscaler::FSR22;
        else if (name == L"fsr31")
            request.upscaler = Upscaler::FSR31;
        else if (name == L"dlss")
            request.upscaler = Upscaler::DLSS;
        else if (name == L"dlssd")
            request.upscaler = Upscaler::DLSSD;
        else if (name == L"xess")
            request.upscaler = Upscaler::XeSS;
        else
            request.error = "invalid_backend";
    }
    size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_DLSS_PRESET", text, _countof(text));
    if (size != 0)
    {
        if (size == 1 && text[0] >= L'A' && text[0] <= L'O')
            request.preset = static_cast<unsigned>(text[0] - L'A') + 1; // NVSDK_NGX_DLSS_Hint_Render_Preset_A == 1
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
    else if (backend == Upscaler::DLSS || backend == Upscaler::DLSSD)
    {
        // The snippet is loaded by the driver's NGX, not by us: every loaded module of that snippet is reported (an OTA
        // snippet lives under ...\NGX\models\<feature>\ with another file name).
        const wchar_t* file = backend == Upscaler::DLSS ? L"nvngx_dlss.dll" : L"nvngx_dlssd.dll";
        const wchar_t* models =
            backend == Upscaler::DLSS ? L"\\ngx\\models\\dlss\\" : L"\\ngx\\models\\dlssd\\";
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
        add(ModuleFile(dllModule)); // FSR 2.2 / FSR 3.1 native DX11: static libraries of the add-on
    return names.empty() ? "none" : names;
}

void StopNgxLayer()
{
    // NGX belongs to the host: with the flag set, NVSDK_NGX_D3D11_Shutdown would call the driver's shutdown.
    if (NVNGXProxy::IsDx11Inited())
        NVNGXProxy::SetDx11Inited(false);
    NVSDK_NGX_D3D11_Shutdown();
}

int StartNgxLayer(ID3D11Device* device, Upscaler backend)
{
    // Pointer resolution only (GetProcAddress); the proxy DllMain that normally runs them is not part of the add-on frontend.
    KernelBaseProxy::Init();
    NtdllProxy::Init();
    Kernel32Proxy::Init();
    DxgiProxy::Init();

    Config* config = Config::Instance();
    const bool ngx = backend == Upscaler::DLSS || backend == Upscaler::DLSSD;
    config->DLSSEnabled.set_volatile_value(ngx);
    config->Dx11Upscaler.set_volatile_value(backend == Upscaler::DLSSD ? Upscaler::FSR22 : backend);
    config->OverlayMenu.set_volatile_value(true);

    wchar_t modulePath[MAX_PATH] {};
    GetModuleFileNameW(dllModule, modulePath, MAX_PATH);
    const std::filesystem::path addonDir = std::filesystem::path(modulePath).parent_path();
    const std::wstring dataPath = addonDir.wstring();

    // Only the proxy's init sets these: the core throws on an empty MainDllPath, and without the snippet paths the provider
    // silently creates FSR 2.2 instead of DLSS / DLSSD.
    config->MainDllPath.set_volatile_value((addonDir / L"OptiScaler").wstring());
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

    if (ngx)
    {
        const HMODULE hostNgx = GetModuleHandleW(L"_nvngx.dll");
        if (hostNgx == nullptr)
            return static_cast<int>(NVSDK_NGX_Result_FAIL_NotInitialized);
        NVNGXProxy::InitNVNGX(hostNgx);
        NVNGXProxy::SetDx11Inited(true);
        if (backend == Upscaler::DLSS && Request().preset != 0)
        {
            config->RenderPresetOverride.set_volatile_value(true);
            config->RenderPresetForAll.set_volatile_value(Request().preset);
        }
    }

    const NVSDK_NGX_Result init = NVNGXDx11InputInit("OptiScalerAddon", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", dataPath.c_str(),
                                                     device, nullptr, NVSDK_NGX_Version_API);
    if (init != NVSDK_NGX_Result_Success && ngx)
        NVNGXProxy::SetDx11Inited(false);
    return static_cast<int>(init);
}

bool Initialize(LogFn log)
{
    _log = log;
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

        const int init = StartNgxLayer(device, Upscaler::FSR22); // the create probe is FSR 2.2 only
        _log("event=addon_upscale_route route=ngx_in_process init=NVNGXDx11InputInit init_result=%d dlss_enabled=0 upscaler=fsr22 "
             "overlay_menu=1 hooks_before=%u render=%ux%u display=%ux%u size_source=c1_constant",
             init, _hooksBefore, kRenderWidth, kRenderHeight, kOutWidth, kOutHeight);
        if (init != static_cast<int>(NVSDK_NGX_Result_Success))
        {
            _log("event=addon_upscale_create result=error backend=fsr22 reason=init_failed init_result=%d", init);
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
        result = RunCycle(context, kRenderWidth, kRenderHeight, kOutWidth, kOutHeight);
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
        _log("event=addon_upscale_create result=error backend=fsr22 reason=incomplete cycles=%u", _fsrCycles);
        _phase = Phase::Done;
    }
    else if (_phase == Phase::Idle)
    {
        _log("event=addon_upscale_create result=error backend=fsr22 reason=not_started");
        _phase = Phase::Done;
    }
    if (_ngxStarted)
    {
        StopNgxLayer();
        _ngxStarted = false;
    }
    _enabled = false;
}
} // namespace AddonUpscaler
#endif
