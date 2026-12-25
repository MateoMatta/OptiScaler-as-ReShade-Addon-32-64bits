#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonCoreInit.h"

#include "State.h"
#include "Util.h"
#include "Logger.h"

#include <proxies/Dxgi_Proxy.h>
#include <proxies/Kernel32_Proxy.h>
#include <proxies/KernelBase_Proxy.h>
#include <proxies/Ntdll_Proxy.h>

#include <mutex>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#include <spdlog/spdlog.h>

// E1.10. See AddonCoreInit.h and STAGE1_E1.10_CORE_INIT_INVENTORY.md.
namespace
{
AddonCoreInit::LogFn _log = nullptr;
bool _active = false;
bool _dllModuleReplaced = false;
HMODULE _module = nullptr;
HMODULE _previousDllModule = nullptr;

// Entry points that the proxy path (CheckWorkingMode, DxgiHooks, D3D11Hooks, LibraryLoadHooks, NtdllHooks, KernelHooks) patches with Detours.
struct HookProbe
{
    const wchar_t* module;
    const char* function;
};

const HookProbe kProbes[] = {
    { L"kernel32.dll", "LoadLibraryA" },       { L"kernel32.dll", "LoadLibraryW" },
    { L"kernel32.dll", "LoadLibraryExA" },     { L"kernel32.dll", "LoadLibraryExW" },
    { L"kernel32.dll", "GetModuleHandleA" },   { L"kernel32.dll", "GetModuleHandleW" },
    { L"kernel32.dll", "GetModuleHandleExA" }, { L"kernel32.dll", "GetModuleHandleExW" },
    { L"kernel32.dll", "GetProcAddress" },     { L"kernel32.dll", "FreeLibrary" },
    { L"kernelbase.dll", "LoadLibraryA" },     { L"kernelbase.dll", "LoadLibraryW" },
    { L"kernelbase.dll", "LoadLibraryExA" },   { L"kernelbase.dll", "LoadLibraryExW" },
    { L"kernelbase.dll", "GetModuleHandleA" }, { L"kernelbase.dll", "GetModuleHandleW" },
    { L"kernelbase.dll", "GetModuleHandleExA" }, { L"kernelbase.dll", "GetModuleHandleExW" },
    { L"kernelbase.dll", "GetProcAddress" },   { L"kernelbase.dll", "FreeLibrary" },
    { L"ntdll.dll", "LdrLoadDll" },            { L"ntdll.dll", "LdrUnloadDll" },
    { L"ntdll.dll", "RtlGetVersion" },         { L"dxgi.dll", "CreateDXGIFactory" },
    { L"dxgi.dll", "CreateDXGIFactory1" },     { L"dxgi.dll", "CreateDXGIFactory2" },
    { L"d3d11.dll", "D3D11CreateDevice" },     { L"d3d11.dll", "D3D11CreateDeviceAndSwapChain" },
    { L"d3d11.dll", "D3D11On12CreateDevice" },
};
constexpr size_t kProbeCount = sizeof(kProbes) / sizeof(kProbes[0]);
constexpr size_t kPrologueBytes = 32;

struct Snapshot
{
    std::vector<uint64_t> code; // one hash per probe, 0 = the API (module) is not loaded
    std::vector<uint64_t> iat;  // every pointer of the import address table of this module
    unsigned resolved = 0;
};

uint64_t Fnv1a(const uint8_t* data, size_t size)
{
    uint64_t hash = 1469598103934665603ull;
    for (size_t i = 0; i < size; ++i)
    {
        hash ^= data[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

// Own functions without C++ objects with destructors so __try is allowed (a protected/unreadable address must not crash the host).
uint64_t HashPrologue(const void* address)
{
    uint8_t bytes[kPrologueBytes] = {};
    __try
    {
        memcpy(bytes, address, sizeof(bytes));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 1;
    }
    return Fnv1a(bytes, sizeof(bytes));
}

void CollectIat(HMODULE module, std::vector<uint64_t>& out)
{
    const auto* base = reinterpret_cast<const uint8_t*>(module);
    __try
    {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE)
            return;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE)
            return;
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (dir.VirtualAddress == 0)
            return;
        const auto* descriptor = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
        for (; descriptor->Name != 0; ++descriptor)
        {
            const auto* thunk = reinterpret_cast<const uintptr_t*>(base + descriptor->FirstThunk);
            for (; *thunk != 0; ++thunk)
                out.push_back(static_cast<uint64_t>(*thunk));
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

Snapshot TakeSnapshot(HMODULE module)
{
    Snapshot snapshot;
    snapshot.code.reserve(kProbeCount);
    for (const auto& probe : kProbes)
    {
        uint64_t hash = 0;
        // GetModuleHandleW never loads a module: an API whose module is not in the process is simply not probed.
        if (HMODULE target = GetModuleHandleW(probe.module))
        {
            if (const void* address = reinterpret_cast<const void*>(GetProcAddress(target, probe.function)))
            {
                hash = HashPrologue(address);
                ++snapshot.resolved;
            }
        }
        snapshot.code.push_back(hash);
    }
    CollectIat(module, snapshot.iat);
    return snapshot;
}

unsigned CountChanged(const std::vector<uint64_t>& before, const std::vector<uint64_t>& after)
{
    unsigned changed = 0;
    const size_t common = (std::min)(before.size(), after.size());
    for (size_t i = 0; i < common; ++i)
        changed += before[i] != after[i] ? 1u : 0u;
    changed += static_cast<unsigned>((std::max)(before.size(), after.size()) - common);
    return changed;
}

Snapshot _before;
unsigned _hooksAtInit = 0;
} // namespace

namespace AddonCoreInit
{
bool Initialize(HMODULE module, LogFn log, bool requested, bool quiet)
{
    _log = log;
    _active = false;
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_CORE_INIT", value, _countof(value));
    if (size == 0 && !requested)
        return false;
    if (size != 0 && (size != 1 || value[0] != L'1'))
    {
        _log("event=core_init config=0 state=0 hooks_installed=0 error=invalid_env");
        return false;
    }

    try
    {
        _module = module;
        _before = TakeSnapshot(module);

        // dllModule is only assigned by the proxy DllMain (dllmain.cpp, #else branch); without it Util::DllPath() is the host exe and
        // Config would read OptiScaler.ini next to the exe.
        _previousDllModule = dllModule;
        dllModule = module;
        _dllModuleReplaced = true;

        std::wstring moduleFile(32768, L'\0');
        const DWORD length = GetModuleFileNameW(module, moduleFile.data(), static_cast<DWORD>(moduleFile.size()));
        if (length == 0 || length >= moduleFile.size())
            throw std::runtime_error("module path");
        moduleFile.resize(length);
        const std::filesystem::path directory = std::filesystem::path(moduleFile).parent_path();

        // --- State ---
        const auto stamp = std::chrono::steady_clock::now();
        State::Instance().startTime = stamp;
        const bool stateOk = State::Instance().startTime == stamp && !State::Instance().isShuttingDown;

        // --- Config (reads <addon dir>\OptiScaler.ini; no ini write path is called) ---
        Config* config = Config::Instance();
        bool configOk = config != nullptr;
        bool iniPresent = false;
        if (configOk)
        {
            std::error_code ec;
            iniPresent = std::filesystem::exists(directory / L"OptiScaler.ini", ec);
            std::error_code ec2;
            configOk = std::filesystem::equivalent(Util::DllPath().parent_path(), directory, ec2) && !ec2;
        }

        // --- Core logger (spdlog) -> <addon dir>\OptiScaler-Core_<pid>.log; no console, no thread pool, no NGX callback ---
        char coreLogName[64] {};
        sprintf_s(coreLogName, "OptiScaler-Core_%lu.log", GetCurrentProcessId());
        const std::filesystem::path coreLogPath = directory / coreLogName;
        if (configOk)
        {
            config->LogToFile.set_volatile_value(true);
            config->LogToConsole.set_volatile_value(false);
            config->LogToDebug.set_volatile_value(false);
            config->LogToNGX.set_volatile_value(false);
            config->OpenConsole.set_volatile_value(false);
            config->DebugWait.set_volatile_value(false);
            config->LogAsync.set_volatile_value(false);
            config->LogFileName.set_volatile_value(coreLogPath.wstring());
            if (quiet)
                config->LogLevel.set_volatile_value(static_cast<int>(spdlog::level::warn));
            PrepareLogger();
        }
        bool loggerOk = false;
        if (configOk && spdlog::default_logger() != nullptr)
        {
            spdlog::log(quiet ? spdlog::level::warn : spdlog::level::info,
                        "OptiScaler core initialised inside the ReShade add-on (E1.10): config, state and logger only, no hooks");
            spdlog::default_logger()->flush();
            WIN32_FILE_ATTRIBUTE_DATA attributes {};
            loggerOk = GetFileAttributesExW(coreLogPath.c_str(), GetFileExInfoStandard, &attributes) &&
                       (attributes.nFileSizeHigh != 0 || attributes.nFileSizeLow != 0);
        }

        // --- Measure the hooks: same probes and IAT, before vs after ---
        const Snapshot after = TakeSnapshot(module);
        const unsigned changedCode = CountChanged(_before.code, after.code);
        const unsigned changedIat = CountChanged(_before.iat, after.iat);
        _hooksAtInit = changedCode + changedIat;

        _active = configOk && stateOk && loggerOk;
        _log("event=core_init config=%u state=%u hooks_installed=%u logger=%u ini=%u probes=%u iat_entries=%u changed_prologues=%u changed_iat=%u core_log=%s",
             configOk ? 1u : 0u, stateOk ? 1u : 0u, _hooksAtInit, loggerOk ? 1u : 0u, iniPresent ? 1u : 0u, after.resolved,
             static_cast<unsigned>(after.iat.size()), changedCode, changedIat, coreLogName);
        if (!_active)
        {
            _log("event=core_init config=%u state=%u hooks_installed=%u error=init_incomplete", configOk ? 1u : 0u,
                 stateOk ? 1u : 0u, _hooksAtInit);
            Shutdown();
        }
        return _active;
    }
    catch (...)
    {
        _log("event=core_init config=0 state=0 hooks_installed=0 error=exception");
        if (_dllModuleReplaced)
        {
            dllModule = _previousDllModule;
            _dllModuleReplaced = false;
        }
        return false;
    }
}

bool IsActive() { return _active; }

void InitProxies()
{
    static std::once_flag once;
    std::call_once(once, [] {
        KernelBaseProxy::Init();
        NtdllProxy::Init();
        Kernel32Proxy::Init();
        DxgiProxy::Init();
    });
}

unsigned HooksChangedSinceBaseline()
{
    if (!_active)
        return 0;
    const Snapshot now = TakeSnapshot(_module);
    return CountChanged(_before.code, now.code) + CountChanged(_before.iat, now.iat);
}

void Shutdown()
{
    if (!_dllModuleReplaced && !_active)
        return;
    const Snapshot after = TakeSnapshot(_module);
    const unsigned changedCode = CountChanged(_before.code, after.code);
    const unsigned changedIat = CountChanged(_before.iat, after.iat);
    const bool wasActive = _active;
    _active = false;
    bool loggerClosed = false;
    if (spdlog::default_logger() != nullptr)
    {
        CloseLogger();
        loggerClosed = spdlog::default_logger() == nullptr;
    }
    if (_dllModuleReplaced)
    {
        dllModule = _previousDllModule;
        _dllModuleReplaced = false;
    }
    if (wasActive)
        _log("event=core_shutdown hooks_installed=%u changed_prologues=%u changed_iat=%u logger_closed=%u",
             changedCode + changedIat, changedCode, changedIat, loggerClosed ? 1u : 0u);
}
} // namespace AddonCoreInit
#endif
