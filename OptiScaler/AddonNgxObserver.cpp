#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonNgxObserver.h"

#include <d3d11.h>
#include <detours/detours.h>

// E1.8a. Hook point (verified, see STAGE1_RESOURCE_MAP): the demo links the NGX static loader (nvsdk_ngx_d.lib), which resolves
// NVSDK_NGX_D3D11_EvaluateFeature by name in the driver module _nvngx.dll (nvngx.dll as fallback) with GetProcAddress. The hook
// patches that exported entry (Detours inline hook), so it sees every call whether the caller cached the pointer or not.
// The four resources are read from the NVSDK_NGX_Parameter block with the keys the SDK helper stores (Color, Output, Depth,
// MotionVectors). Behavior is unchanged: the original is always called with the original arguments.
namespace
{
using EvaluateFn = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D11DeviceContext*, const NVSDK_NGX_Handle*, NVSDK_NGX_Parameter*,
                                                  PFN_NVSDK_NGX_ProgressCallback);

AddonNgxObserver::LogFn _log = nullptr;
const std::atomic<uint64_t>* _presents = nullptr;
std::atomic<bool> _enabled { false };
std::atomic<bool> _installed { false };
std::atomic<bool> _installFailed { false };
std::atomic<uint64_t> _evalCount { 0 };
std::atomic<uint64_t> _missingCount { 0 };
EvaluateFn _original = nullptr;

// Reads one resource pointer; the ID3D11Resource* overload first, then the void* overload (same order as the demo reader).
// Own function with no C++ objects so __try is allowed. A fault while reading a foreign parameter block is reported as missing.
bool ReadResource(NVSDK_NGX_Parameter* params, const char* key, uint64_t& out)
{
    out = 0;
    if (params == nullptr)
        return false;
    __try
    {
        ID3D11Resource* resource = nullptr;
        if (params->Get(key, &resource) == NVSDK_NGX_Result_Success)
        {
            out = reinterpret_cast<uint64_t>(resource);
            return true;
        }
        void* pointer = nullptr;
        if (params->Get(key, &pointer) == NVSDK_NGX_Result_Success)
        {
            out = reinterpret_cast<uint64_t>(pointer);
            return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

NVSDK_NGX_Result NVSDK_CONV hk_Evaluate(ID3D11DeviceContext* context, const NVSDK_NGX_Handle* handle,
                                        NVSDK_NGX_Parameter* params, PFN_NVSDK_NGX_ProgressCallback callback)
{
    if (_enabled.load(std::memory_order_relaxed) && _log != nullptr)
    {
        uint64_t color = 0, output = 0, depth = 0, motion = 0;
        const bool ok = ReadResource(params, NVSDK_NGX_Parameter_Color, color) &
                        ReadResource(params, NVSDK_NGX_Parameter_Output, output) &
                        ReadResource(params, NVSDK_NGX_Parameter_Depth, depth) &
                        ReadResource(params, NVSDK_NGX_Parameter_MotionVectors, motion);
        const uint64_t sequence = _evalCount.fetch_add(1, std::memory_order_relaxed) + 1;
        if (!ok)
            _missingCount.fetch_add(1, std::memory_order_relaxed);
        _log("event=addon_ngx_evaluate frame=%llu present=%llu color=0x%llX output=0x%llX depth=0x%llX mv=0x%llX status=%s",
             static_cast<unsigned long long>(sequence),
             static_cast<unsigned long long>(_presents ? _presents->load(std::memory_order_relaxed) : 0),
             static_cast<unsigned long long>(color), static_cast<unsigned long long>(output),
             static_cast<unsigned long long>(depth), static_cast<unsigned long long>(motion),
             ok ? "ok" : "missing");
    }
    return _original(context, handle, params, callback);
}
} // namespace

namespace AddonNgxObserver
{
bool Initialize(LogFn log, const std::atomic<uint64_t>* presentCounter)
{
    _log = log;
    _presents = presentCounter;
    _evalCount.store(0, std::memory_order_relaxed);
    _missingCount.store(0, std::memory_order_relaxed);
    _installFailed.store(false, std::memory_order_relaxed);
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_NGX_OBSERVE", value, _countof(value));
    const bool enabled = size == 1 && value[0] == L'1';
    _enabled.store(enabled, std::memory_order_relaxed);
    if (enabled && _log != nullptr)
        _log("event=addon_ngx_observe mode=enabled env=OPTISCALER_ADDON_NGX_OBSERVE");
    return enabled;
}

void TryInstall()
{
    if (!_enabled.load(std::memory_order_relaxed) || _installed.load(std::memory_order_relaxed) ||
        _installFailed.load(std::memory_order_relaxed))
        return;

    static const wchar_t* const modules[] = { L"_nvngx.dll", L"nvngx.dll" };
    HMODULE module = nullptr;
    const wchar_t* moduleName = nullptr;
    for (const wchar_t* name : modules)
    {
        module = GetModuleHandleW(name);
        if (module != nullptr)
        {
            moduleName = name;
            break;
        }
    }
    if (module == nullptr)
        return; // NGX not initialized yet: try again on the next callback

    auto* target = reinterpret_cast<EvaluateFn>(GetProcAddress(module, "NVSDK_NGX_D3D11_EvaluateFeature"));
    if (target == nullptr)
    {
        _installFailed.store(true, std::memory_order_relaxed);
        if (_log != nullptr)
            _log("event=addon_ngx_hook error=symbol_not_found module=%ls symbol=NVSDK_NGX_D3D11_EvaluateFeature", moduleName);
        return;
    }

    _original = target;
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    DetourAttach(&reinterpret_cast<PVOID&>(_original), reinterpret_cast<PVOID>(hk_Evaluate));
    const LONG result = DetourTransactionCommit();
    if (result != NO_ERROR)
    {
        _installFailed.store(true, std::memory_order_relaxed);
        if (_log != nullptr)
            _log("event=addon_ngx_hook error=detour_failed module=%ls detour_result=%ld", moduleName, static_cast<long>(result));
        return;
    }
    _installed.store(true, std::memory_order_relaxed);
    if (_log != nullptr)
        _log("event=addon_ngx_hook status=installed module=%ls symbol=NVSDK_NGX_D3D11_EvaluateFeature target=0x%llX present=%llu",
             moduleName, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(target)),
             static_cast<unsigned long long>(_presents ? _presents->load(std::memory_order_relaxed) : 0));
}

void Shutdown()
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    const bool wasInstalled = _installed.load(std::memory_order_relaxed);
    if (wasInstalled)
    {
        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        DetourDetach(&reinterpret_cast<PVOID&>(_original), reinterpret_cast<PVOID>(hk_Evaluate));
        const LONG result = DetourTransactionCommit();
        if (result == NO_ERROR)
            _installed.store(false, std::memory_order_relaxed);
        else if (_log != nullptr)
            _log("event=addon_ngx_hook error=detach_failed detour_result=%ld", static_cast<long>(result));
    }
    if (_log != nullptr)
        _log("event=addon_ngx_observe_summary evaluates=%llu missing=%llu hook_installed=%u",
             static_cast<unsigned long long>(_evalCount.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(_missingCount.load(std::memory_order_relaxed)),
             wasInstalled ? 1u : 0u);
    _enabled.store(false, std::memory_order_relaxed);
}
} // namespace AddonNgxObserver
#endif
