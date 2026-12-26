#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonNgxRedirect.h"

#include "AddonUpscaler.h"
#include "Util.h"

#include <framegen/nvngx/Nvngx_FG.h>
#include <proxies/NVNGX_Proxy.h>

#include <psapi.h>
#include <atomic>
#include <cstring>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <string>
#include <vector>

namespace
{
AddonNgxRedirect::LogFn _log = nullptr;
std::atomic<bool> _selected = false;

struct Patch
{
    HMODULE module;
    ULONG_PTR* slot;
    ULONG_PTR original;
    ULONG_PTR replacement;
};
std::vector<Patch> _patches;
std::shared_mutex _modulesMutex;
std::set<HMODULE> _redirected; // modules whose calls come to the functions below; kept after Restore
std::set<HMODULE> _held;       // those a reference is kept on (by Install)
// _modulesMutex is also taken under the loader lock (the load notification): nothing that holds it may load, free or look up
// a module, or log.
std::mutex _seenMutex;
std::set<std::string> _seen;
std::atomic<uint64_t> _libraryCalls = 0, _handleCalls = 0, _ngxCalls = 0, _otherCallers = 0;
std::atomic<uint64_t> _creates = 0, _evaluates = 0, _evaluateFailures = 0, _releases = 0;
std::atomic<unsigned> _maxIndex = 0;
std::atomic<bool> _providerInited = false;
std::atomic<bool> _providerStopped = false; // shut down by the program's NGX shutdown, to be started again
std::atomic<unsigned long long> _appId = 0;
std::atomic<const char*> _failure = nullptr;
std::atomic<uint64_t> _staleCalls = 0, _foreignCalls = 0;
bool _watched = false;       // the load notification was registered around slInit
unsigned _unresolvedTotal = 0;

// The name in the export directory: the same for a plugin Streamline loaded from the program's folder or from NVIDIA's OTA
// cache, where the file is called 1B0_E658700.dll.
const char* ExportName(HMODULE module)
{
    const auto* base = reinterpret_cast<const uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (nt->Signature != IMAGE_NT_SIGNATURE || directory.VirtualAddress == 0)
        return nullptr;
    const auto* exports = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + directory.VirtualAddress);
    return exports->Name != 0 ? reinterpret_cast<const char*>(base + exports->Name) : nullptr;
}

// The loaded sl.common.dll and sl.dlss_g.dll images, each with a reference the caller gives back.
std::vector<std::pair<HMODULE, bool>> StreamlineModules()
{
    std::vector<std::pair<HMODULE, bool>> found; // module, is sl.common
    std::vector<HMODULE> modules(1024);
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules.data(),
                               static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &bytes))
        return found;
    modules.resize(std::min<size_t>(modules.size(), bytes / sizeof(HMODULE)));
    for (HMODULE module : modules)
    {
        HMODULE held = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(module), &held))
            continue;
        const char* name = ExportName(held);
        const bool common = name != nullptr && _stricmp(name, "sl.common.dll") == 0;
        if (common || (name != nullptr && _stricmp(name, "sl.dlss_g.dll") == 0))
            found.emplace_back(held, common);
        else
            FreeLibrary(held);
    }
    return found;
}

std::string FileName(const char* path)
{
    if (path == nullptr)
        return {};
    const char* from = path;
    for (const char* c = path; *c != '\0'; ++c)
        if (*c == '\\' || *c == '/')
            from = c + 1;
    std::string name(from);
    for (char& c : name)
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    if (!name.empty() && name.find('.') == std::string::npos)
        name += ".dll";
    return name;
}

std::string Narrow(const wchar_t* text) { return text != nullptr ? wstring_to_string(std::wstring(text)) : std::string(); }

bool IsCore(const std::string& name) { return name == "_nvngx.dll" || name == "nvngx.dll"; }

// One line per function, name and calling module.
void Seen(const char* function, const std::string& name, void* returnAddress, const char* answer)
{
    const HMODULE caller = Util::GetCallerModule(returnAddress);
    const char* module = caller != nullptr ? ExportName(caller) : nullptr;
    const std::string key = std::string(function) + "|" + name + "|" + (module != nullptr ? module : "?") + "|" + answer;
    {
        std::lock_guard lock(_seenMutex);
        if (!_seen.insert(key).second)
            return;
    }
    _log("event=addon_fg phase=redirect_call function=%s name=%s caller=%s answer=%s", function, name.c_str(),
         module != nullptr ? module : "?", answer);
}

// This module in place of the NGX core, with the reference FreeLibrary will give back.
HMODULE Ours()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Ours), &self);
    return self;
}

bool Answered(const char* function, const std::string& name, DWORD flags, void* returnAddress)
{
    if (!IsCore(name) || (flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE |
                                   LOAD_LIBRARY_AS_IMAGE_RESOURCE | DONT_RESOLVE_DLL_REFERENCES)) != 0)
        return false;
    static const bool unanswered = AddonUpscaler::TestInject("fg_core_unanswered"); // test only: NVIDIA's core is used
    if (unanswered)
        return false;
    ++_libraryCalls;
    Seen(function, name, returnAddress, "addon");
    return true;
}

HMODULE WINAPI HookLoadLibraryA(LPCSTR path)
{
    return Answered("LoadLibraryA", FileName(path), 0, _ReturnAddress()) ? Ours() : LoadLibraryA(path);
}

HMODULE WINAPI HookLoadLibraryW(LPCWSTR path)
{
    return Answered("LoadLibraryW", FileName(Narrow(path).c_str()), 0, _ReturnAddress()) ? Ours() : LoadLibraryW(path);
}

HMODULE WINAPI HookLoadLibraryExA(LPCSTR path, HANDLE file, DWORD flags)
{
    return Answered("LoadLibraryExA", FileName(path), flags, _ReturnAddress()) ? Ours()
                                                                               : LoadLibraryExA(path, file, flags);
}

HMODULE WINAPI HookLoadLibraryExW(LPCWSTR path, HANDLE file, DWORD flags)
{
    return Answered("LoadLibraryExW", FileName(Narrow(path).c_str()), flags, _ReturnAddress())
               ? Ours()
               : LoadLibraryExW(path, file, flags);
}

bool AnsweredHandle(const char* function, const std::string& name, void* returnAddress)
{
    if (name == "nvngx_dlssg.dll")
    {
        ++_handleCalls;
        Seen(function, name, returnAddress, "addon");
        return true;
    }
    if (IsCore(name)) // not redirected; said, because a core found this way would not pass through the add-on
        Seen(function, name, returnAddress, "unchanged");
    return false;
}

HMODULE WINAPI HookGetModuleHandleA(LPCSTR name)
{
    return name != nullptr && AnsweredHandle("GetModuleHandleA", FileName(name), _ReturnAddress()) ? dllModule
                                                                                                  : GetModuleHandleA(name);
}

HMODULE WINAPI HookGetModuleHandleW(LPCWSTR name)
{
    return name != nullptr && AnsweredHandle("GetModuleHandleW", FileName(Narrow(name).c_str()), _ReturnAddress())
               ? dllModule
               : GetModuleHandleW(name);
}

struct Replacement
{
    const char* function;
    void* hook;
    bool commonOnly;
};
const Replacement kReplacements[] = {
    { "LoadLibraryA", reinterpret_cast<void*>(&HookLoadLibraryA), true },
    { "LoadLibraryW", reinterpret_cast<void*>(&HookLoadLibraryW), true },
    { "LoadLibraryExA", reinterpret_cast<void*>(&HookLoadLibraryExA), true },
    { "LoadLibraryExW", reinterpret_cast<void*>(&HookLoadLibraryExW), true },
    { "GetModuleHandleA", reinterpret_cast<void*>(&HookGetModuleHandleA), false },
    { "GetModuleHandleW", reinterpret_cast<void*>(&HookGetModuleHandleW), false },
};

bool Write(ULONG_PTR* slot, ULONG_PTR value)
{
    DWORD protection = 0;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection))
        return false;
    InterlockedExchangePointer(reinterpret_cast<PVOID volatile*>(slot), reinterpret_cast<PVOID>(value));
    VirtualProtect(slot, sizeof(*slot), protection, &protection);
    return true;
}

// Caller holds _modulesMutex. Safe to repeat: a slot already pointing here is left alone. unresolved counts entries the
// loader had not filled yet (it would overwrite the patch; Install patches them again).
void PatchImports(HMODULE module, bool common, unsigned* unresolved)
{
    auto* base = reinterpret_cast<uint8_t*>(module);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
        base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (directory.VirtualAddress == 0)
        return;
    for (auto* imports = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
         imports->Name != 0; ++imports)
    {
        if (imports->OriginalFirstThunk == 0)
            continue;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + imports->OriginalFirstThunk);
        auto* addresses = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imports->FirstThunk);
        for (; names->u1.AddressOfData != 0; ++names, ++addresses)
        {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
                continue;
            const auto* byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            for (const auto& entry : kReplacements)
            {
                if ((entry.commonOnly && !common) || strcmp(byName->Name, entry.function) != 0)
                    continue;
                auto* slot = reinterpret_cast<ULONG_PTR*>(&addresses->u1.Function);
                const ULONG_PTR ours = reinterpret_cast<ULONG_PTR>(entry.hook);
                if (*slot == ours)
                    continue;
                if (unresolved != nullptr && *slot == names->u1.AddressOfData)
                    ++*unresolved;
                const Patch patch { module, slot, *slot, ours };
                if (!Write(slot, ours))
                    continue;
                auto known = std::find_if(_patches.begin(), _patches.end(),
                                          [slot](const Patch& p) { return p.slot == slot; });
                if (known != _patches.end())
                    *known = patch;
                else
                    _patches.push_back(patch);
            }
        }
    }
}

// Caller holds _modulesMutex.
unsigned Entries(HMODULE module)
{
    return static_cast<unsigned>(
        std::count_if(_patches.begin(), _patches.end(), [module](const Patch& p) { return p.module == module; }));
}

// Caller holds _modulesMutex. For a module that is gone or going: nothing is written.
void Forget(HMODULE module)
{
    std::erase_if(_patches, [module](const Patch& p) { return p.module == module; });
    _redirected.erase(module);
}

// What the notification saw, logged once it is unregistered. Written under _modulesMutex.
struct LoadRecord
{
    HMODULE module;
    bool common, unloaded;
    unsigned entries, unresolved;
};
LoadRecord _records[64] {};
unsigned _recordCount = 0;
void* _cookie = nullptr;

struct NotificationData // LDR_DLL_NOTIFICATION_DATA, the same layout for load and unload
{
    ULONG flags;
    const void* fullName;
    const void* baseName;
    PVOID base;
    ULONG size;
};
using NotificationFn = void(CALLBACK*)(ULONG reason, const NotificationData* data, PVOID context);
using RegisterFn = LONG(NTAPI*)(ULONG flags, NotificationFn callback, PVOID context, PVOID* cookie);
using UnregisterFn = LONG(NTAPI*)(PVOID cookie);

// Under the loader lock.
void Record(HMODULE module, bool common, bool unloaded, unsigned entries, unsigned unresolved)
{
    if (_recordCount < std::size(_records))
        _records[_recordCount] = { module, common, unloaded, entries, unresolved };
    ++_recordCount;
}

void CALLBACK OnModule(ULONG reason, const NotificationData* data, PVOID)
{
    const HMODULE module = static_cast<HMODULE>(data->base);
    if (reason == 2) // unloaded
    {
        std::unique_lock lock(_modulesMutex);
        if (_redirected.contains(module))
        {
            Record(module, false, true, Entries(module), 0);
            Forget(module);
        }
        return;
    }
    const char* name = ExportName(module);
    const bool common = name != nullptr && _stricmp(name, "sl.common.dll") == 0;
    if (reason != 1 || (!common && (name == nullptr || _stricmp(name, "sl.dlss_g.dll") != 0)))
        return;
    std::unique_lock lock(_modulesMutex);
    unsigned unresolved = 0;
    PatchImports(module, common, &unresolved);
    _redirected.insert(module);
    Record(module, common, false, Entries(module), unresolved);
}

// The real NGX core's export of the same signature; never this module.
template <typename Fn> Fn Core(const char* name)
{
    if (NVNGXProxy::NVNGXModule() == nullptr)
        NVNGXProxy::InitNVNGX();
    const HMODULE core = NVNGXProxy::NVNGXModule();
    Fn function = core != nullptr && core != dllModule ? reinterpret_cast<Fn>(GetProcAddress(core, name)) : nullptr;
    if (function == nullptr)
        Seen("GetProcAddress", name, _ReturnAddress(), "missing_in_core");
    return function;
}

bool IsProviderHandle(const NVSDK_NGX_Handle* handle)
{
    return handle != nullptr && handle->Id >= NVNGX_PROVIDER_ID_OFFSET;
}

void InitProvider(unsigned long long appId, const wchar_t* dataPath, ID3D12Device* device,
                  const NVSDK_NGX_FeatureCommonInfo* info, NVSDK_NGX_Version version)
{
    // fg_provider_init_fail (test only)
    const NVSDK_NGX_Result result = AddonUpscaler::TestInject("fg_provider_init_fail")
                                        ? NVSDK_NGX_Result_Fail
                                        : Nvngx_FG::D3D12_Init_Ext(appId, dataPath, device, version, info);
    _providerInited = result == NVSDK_NGX_Result_Success;
    _appId = appId;
    if (!_providerInited)
        _failure = "provider_init";
    _log("event=addon_fg phase=provider_init result=%s code=0x%08X", _providerInited ? "ok" : "error",
         static_cast<unsigned>(result));
}

void ForeignCall(const char* entry)
{
    if (++_foreignCalls <= 8)
        _log("event=addon_fg phase=foreign_ngx entry=%s answer=core_only provider=untouched", entry);
}

void WaitIdle(ID3D12Device* device, ID3D12CommandQueue* queue)
{
    ID3D12Fence* fence = nullptr;
    const HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    bool idle = false;
    if (device != nullptr && queue != nullptr && done != nullptr &&
        SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
        SUCCEEDED(queue->Signal(fence, 1)) && SUCCEEDED(fence->SetEventOnCompletion(1, done)))
        idle = WaitForSingleObject(done, 5000) == WAIT_OBJECT_0;
    if (!idle) // the fence and the event may still be signalled: left alone
    {
        _log("event=addon_fg phase=provider_wait_idle result=error");
        return;
    }
    fence->Release();
    CloseHandle(done);
}
} // namespace

namespace AddonNgxRedirect
{
bool Select(LogFn log)
{
    _log = log;
    if (_selected)
        return true;
    const auto present = StreamlineModules();
    for (const auto& [module, common] : present)
        FreeLibrary(module);
    if (!present.empty())
    {
        _log("event=addon_fg phase=redirect result=refused reason=streamline_already_loaded modules=%zu", present.size());
        return false;
    }
    _selected = true;
    return true;
}

bool IsSelected() { return _selected; }

LoadWatch::LoadWatch()
{
    if (!_selected)
        return;
    // The real core is loaded now, so that no call answered during slInit has to load it.
    NVNGXProxy::InitNVNGX();
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto add = reinterpret_cast<RegisterFn>(GetProcAddress(ntdll, "LdrRegisterDllNotification"));
    // fg_watch_off (test only): as if the notification could not be registered
    const LONG status = add != nullptr && !AddonUpscaler::TestInject("fg_watch_off") ? add(0, &OnModule, nullptr, &_cookie) : -1;
    _watched = status == 0;
    // The modules already loaded (the add-on loaded its own sl.common); no notification comes for them.
    const auto loaded = StreamlineModules();
    {
        std::unique_lock lock(_modulesMutex);
        for (const auto& [module, common] : loaded)
        {
            PatchImports(module, common, nullptr);
            _redirected.insert(module);
        }
    }
    for (const auto& [module, common] : loaded)
        FreeLibrary(module);
    _log("event=addon_fg phase=redirect_watch status=0x%08X loaded=%zu", static_cast<unsigned>(status), loaded.size());
}

LoadWatch::~LoadWatch()
{
    if (_cookie == nullptr)
        return;
    const auto remove = reinterpret_cast<UnregisterFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrUnregisterDllNotification"));
    if (remove != nullptr)
        remove(_cookie);
    _cookie = nullptr;
    if (AddonUpscaler::TestInject("fg_watch_unresolved")) // test only: an import table the loader had not filled
        ++_unresolvedTotal;
    for (unsigned i = 0; i < std::min<unsigned>(_recordCount, std::size(_records)); ++i)
    {
        const LoadRecord& record = _records[i];
        _unresolvedTotal += record.unresolved;
        _log("event=addon_fg phase=redirect_load action=%s module=%p common=%u entries=%u unresolved=%u",
             record.unloaded ? "unloaded" : "loaded", record.module, record.common ? 1u : 0u, record.entries,
             record.unresolved);
    }
    _log("event=addon_fg phase=redirect_watch_end records=%u", _recordCount);
    _recordCount = 0;
}

bool Install()
{
    if (!_selected)
        return true;
    const auto found = StreamlineModules(); // each with a reference
    std::vector<std::pair<HMODULE, unsigned>> kept;
    std::vector<HMODULE> extra;
    bool common = false;
    size_t patched = 0;
    {
        std::unique_lock lock(_modulesMutex);
        const std::set<HMODULE> before = _redirected;
        for (HMODULE module : before)
            if (!_held.contains(module) &&
                std::none_of(found.begin(), found.end(), [module](const auto& f) { return f.first == module; }))
                Forget(module);
        for (const auto& [module, isCommon] : found)
        {
            PatchImports(module, isCommon, nullptr);
            _redirected.insert(module);
            if (!_held.insert(module).second)
                extra.push_back(module);
            const unsigned entries = Entries(module);
            kept.emplace_back(module, entries);
            common |= isCommon && entries != 0;
        }
        patched = _patches.size();
    }
    for (const auto& [module, entries] : kept)
    {
        wchar_t path[MAX_PATH] {};
        GetModuleFileNameW(module, path, MAX_PATH);
        _log("event=addon_fg phase=redirect_patched module=%s entries=%u path=\"%s\"", ExportName(module), entries,
             Narrow(path).c_str());
    }
    for (HMODULE module : extra)
        FreeLibrary(module);
    _log("event=addon_fg phase=redirect result=%s patched=%zu", common ? "ok" : "error", patched);
    return common;
}

void Restore()
{
    if (!_selected)
        return;
    std::unique_lock lock(_modulesMutex);
    size_t restored = 0;
    for (const auto& patch : _patches)
        if (*patch.slot == patch.replacement && Write(patch.slot, patch.original))
            ++restored;
    _log("event=addon_fg phase=redirect_restored patched=%zu restored=%zu", _patches.size(), restored);
    // The references taken on the modules are kept: an unloaded image could give its address to another one.
    _patches.clear();
}

void LogSummary()
{
    if (!_selected)
        return;
    _log("event=addon_fg phase=provider_summary creates=%llu evaluates=%llu evaluate_failures=%llu releases=%llu "
         "stale_calls=%llu foreign_calls=%llu",
         _creates.load(), _evaluates.load(), _evaluateFailures.load(), _releases.load(), _staleCalls.load(),
         _foreignCalls.load());
    _log("event=addon_fg phase=redirect_summary library_calls=%llu handle_calls=%llu ngx_calls=%llu other_callers=%llu",
         _libraryCalls.load(), _handleCalls.load(), _ngxCalls.load(), _otherCallers.load());
}

void LogCount()
{
    if (_selected)
        _log("event=addon_fg phase=provider_count evaluates=%llu failures=%llu max_index=%u", _evaluates.load(),
             _evaluateFailures.load(), _maxIndex.exchange(0));
}

Caller Route(void* returnAddress)
{
    if (!_selected)
        return Caller::Own;
    if (IsRedirected(returnAddress))
        return Caller::Streamline;
    return Util::GetCallerModule(returnAddress) == dllModule ? Caller::Own : Caller::Foreign;
}

const char* Unverified()
{
    if (!_selected)
        return "not_redirected";
    if (!_watched)
        return "watch_not_registered";
    if (_unresolvedTotal != 0)
        return "imports_unresolved";
    if (_libraryCalls == 0)
        return "core_not_asked";
    if (_failure.load() != nullptr)
        return _failure.load();
    return _providerInited ? nullptr : "provider_not_inited";
}

const char* Failure() { return _failure; }

bool StopProvider(ID3D12Device* device, ID3D12CommandQueue* queue)
{
    if (!_providerInited.exchange(false))
        return false;
    WaitIdle(device, queue);
    const NVSDK_NGX_Result result = Nvngx_FG::D3D12_Shutdown1(device);
    _providerStopped = true;
    _log("event=addon_fg phase=provider_shutdown reason=host_ngx_shutdown result=0x%08X evaluates=%llu releases=%llu",
         static_cast<unsigned>(result), _evaluates.load(), _releases.load());
    return true;
}

void StartProvider(ID3D12Device* device, const wchar_t* dataPath, const NVSDK_NGX_FeatureCommonInfo* info)
{
    if (!_providerStopped.exchange(false) || device == nullptr)
        return;
    _log("event=addon_fg phase=provider_restart evaluates_before=%llu", _evaluates.load());
    InitProvider(_appId, dataPath, device, info, NVSDK_NGX_Version_API);
}

bool IsRedirected(void* returnAddress)
{
    if (!_selected)
        return false;
    const HMODULE caller = Util::GetCallerModule(returnAddress);
    {
        std::shared_lock lock(_modulesMutex);
        if (_redirected.contains(caller))
        {
            ++_ngxCalls;
            return true;
        }
    }
    if (caller != dllModule && ++_otherCallers == 1)
        Seen("NVSDK_NGX_D3D12", "export", returnAddress, "not_redirected");
    return false;
}

NVSDK_NGX_Result D3D12_Init(unsigned long long appId, const wchar_t* dataPath, ID3D12Device* device,
                            const NVSDK_NGX_FeatureCommonInfo* info, NVSDK_NGX_Version version,
                            bool forProvider)
{
    const auto core = Core<PFN_D3D12_Init>("NVSDK_NGX_D3D12_Init");
    const NVSDK_NGX_Result result = core != nullptr ? core(appId, dataPath, device, info, version) : NVSDK_NGX_Result_Fail;
    _log("event=addon_fg phase=ngx_init entry=Init result=0x%08X", static_cast<unsigned>(result));
    if (!forProvider)
        ForeignCall("Init");
    else if (result == NVSDK_NGX_Result_Success)
        InitProvider(appId, dataPath, device, info, version);
    return result;
}

NVSDK_NGX_Result D3D12_Init_Ext(unsigned long long appId, const wchar_t* dataPath, ID3D12Device* device,
                                NVSDK_NGX_Version version, const NVSDK_NGX_FeatureCommonInfo* info, bool forProvider)
{
    const auto core = Core<PFN_D3D12_Init_Ext>("NVSDK_NGX_D3D12_Init_Ext");
    const NVSDK_NGX_Result result = core != nullptr ? core(appId, dataPath, device, version, info) : NVSDK_NGX_Result_Fail;
    _log("event=addon_fg phase=ngx_init entry=Init_Ext result=0x%08X", static_cast<unsigned>(result));
    if (!forProvider)
        ForeignCall("Init_Ext");
    else if (result == NVSDK_NGX_Result_Success)
        InitProvider(appId, dataPath, device, info, version);
    return result;
}

NVSDK_NGX_Result D3D12_Init_ProjectID(const char* projectId, NVSDK_NGX_EngineType engine, const char* engineVersion,
                                      const wchar_t* dataPath, ID3D12Device* device, NVSDK_NGX_Version version,
                                      const NVSDK_NGX_FeatureCommonInfo* info, bool forProvider)
{
    const auto core = Core<PFN_D3D12_Init_ProjectID>("NVSDK_NGX_D3D12_Init_ProjectID");
    const NVSDK_NGX_Result result =
        core != nullptr ? core(projectId, engine, engineVersion, dataPath, device, version, info) : NVSDK_NGX_Result_Fail;
    _log("event=addon_fg phase=ngx_init entry=Init_ProjectID result=0x%08X", static_cast<unsigned>(result));
    if (!forProvider)
        ForeignCall("Init_ProjectID");
    else if (result == NVSDK_NGX_Result_Success) // the application id the proxy gives a provider for a project id
        InitProvider(0x1337, dataPath, device, info, version);
    return result;
}

NVSDK_NGX_Result D3D12_Shutdown(bool forProvider)
{
    if (!forProvider)
        ForeignCall("Shutdown");
    else if (_providerInited.exchange(false))
        Nvngx_FG::D3D12_Shutdown();
    const auto core = Core<PFN_D3D12_Shutdown>("NVSDK_NGX_D3D12_Shutdown");
    return core != nullptr ? core() : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_Shutdown1(ID3D12Device* device, bool forProvider)
{
    if (!forProvider)
        ForeignCall("Shutdown1");
    else if (_providerInited.exchange(false))
        Nvngx_FG::D3D12_Shutdown1(device);
    // The runtime's Shutdown1 also writes the number of users left.
    unsigned remaining = 0;
    const auto core = Core<PFN_Nvngx_D3D12_Shutdown1>("NVSDK_NGX_D3D12_Shutdown1");
    return core != nullptr ? core(device, &remaining) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_GetParameters(NVSDK_NGX_Parameter** out)
{
    const auto core = Core<PFN_D3D12_GetParameters>("NVSDK_NGX_D3D12_GetParameters");
    const NVSDK_NGX_Result result = core != nullptr ? core(out) : NVSDK_NGX_Result_Fail;
    if (result == NVSDK_NGX_Result_Success)
        Nvngx_FG::D3D12_PopulateParameters_Impl(*out);
    return result;
}

NVSDK_NGX_Result D3D12_GetCapabilityParameters(NVSDK_NGX_Parameter** out)
{
    const auto core =
        Core<PFN_D3D12_GetCapabilityParameters>("NVSDK_NGX_D3D12_GetCapabilityParameters");
    const NVSDK_NGX_Result result = core != nullptr ? core(out) : NVSDK_NGX_Result_Fail;
    if (result == NVSDK_NGX_Result_Success) // the provider's maximum and callbacks over the real snippet's
        Nvngx_FG::D3D12_PopulateParameters_Impl(*out);
    return result;
}

NVSDK_NGX_Result D3D12_AllocateParameters(NVSDK_NGX_Parameter** out)
{
    const auto core = Core<PFN_D3D12_AllocateParameters>("NVSDK_NGX_D3D12_AllocateParameters");
    return core != nullptr ? core(out) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_PopulateParameters_Impl(NVSDK_NGX_Parameter* parameters)
{
    const auto core = Core<PFN_D3D12_PopulateParameters_Impl>("NVSDK_NGX_D3D12_PopulateParameters_Impl");
    const NVSDK_NGX_Result result = core != nullptr ? core(parameters) : NVSDK_NGX_Result_Fail;
    if (result == NVSDK_NGX_Result_Success)
        Nvngx_FG::D3D12_PopulateParameters_Impl(parameters);
    return result;
}

NVSDK_NGX_Result D3D12_DestroyParameters(NVSDK_NGX_Parameter* parameters)
{
    const auto core = Core<PFN_D3D12_DestroyParameters>("NVSDK_NGX_D3D12_DestroyParameters");
    return core != nullptr ? core(parameters) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_GetScratchBufferSize(NVSDK_NGX_Feature feature, const NVSDK_NGX_Parameter* parameters, size_t* size)
{
    if (feature == NVSDK_NGX_Feature_FrameGeneration)
        return Nvngx_FG::D3D12_GetScratchBufferSize(feature, parameters, size);
    const auto core = Core<PFN_D3D12_GetScratchBufferSize>("NVSDK_NGX_D3D12_GetScratchBufferSize");
    return core != nullptr ? core(feature, parameters, size) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_CreateFeature(ID3D12GraphicsCommandList* list, NVSDK_NGX_Feature feature,
                                     NVSDK_NGX_Parameter* parameters, NVSDK_NGX_Handle** handle)
{
    if (feature == NVSDK_NGX_Feature_FrameGeneration) // never the real snippet, also when the provider fails
    {
        if (!_providerInited)
        {
            ++_staleCalls;
            return NVSDK_NGX_Result_Fail;
        }
        // fg_provider_create_fail (test only)
        const NVSDK_NGX_Result result = AddonUpscaler::TestInject("fg_provider_create_fail")
                                            ? NVSDK_NGX_Result_Fail
                                            : Nvngx_FG::D3D12_CreateFeature(list, feature, parameters, handle);
        if (result == NVSDK_NGX_Result_Success)
            ++_creates;
        else
            _failure = "provider_create";
        _log("event=addon_fg phase=provider_create result=0x%08X", static_cast<unsigned>(result));
        return result;
    }
    const auto core = Core<PFN_D3D12_CreateFeature>("NVSDK_NGX_D3D12_CreateFeature");
    return core != nullptr ? core(list, feature, parameters, handle) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_ReleaseFeature(NVSDK_NGX_Handle* handle)
{
    if (IsProviderHandle(handle))
    {
        if (!_providerInited) // the provider was shut down and dropped its features with it
        {
            ++_staleCalls;
            return NVSDK_NGX_Result_Success;
        }
        ++_releases;
        return Nvngx_FG::D3D12_ReleaseFeature(handle);
    }
    const auto core = Core<PFN_D3D12_ReleaseFeature>("NVSDK_NGX_D3D12_ReleaseFeature");
    return core != nullptr ? core(handle) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_GetFeatureRequirements(IDXGIAdapter* adapter, const NVSDK_NGX_FeatureDiscoveryInfo* discovery,
                                              NVSDK_NGX_FeatureRequirement* supported)
{
    const auto core =
        Core<PFN_D3D12_GetFeatureRequirements>("NVSDK_NGX_D3D12_GetFeatureRequirements");
    return core != nullptr ? core(adapter, discovery, supported) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result D3D12_EvaluateFeature(ID3D12GraphicsCommandList* list, const NVSDK_NGX_Handle* handle,
                                       NVSDK_NGX_Parameter* parameters, PFN_NVSDK_NGX_ProgressCallback callback)
{
    if (IsProviderHandle(handle))
    {
        if (!_providerInited)
        {
            ++_staleCalls;
            return NVSDK_NGX_Result_Fail;
        }
        unsigned index = 1;
        if (parameters != nullptr)
            parameters->Get("DLSSG.MultiFrameIndex", &index);
        const NVSDK_NGX_Result result = Nvngx_FG::D3D12_EvaluateFeature(list, handle, parameters, callback);
        if (result != NVSDK_NGX_Result_Success)
        {
            if (++_evaluateFailures == 1)
                _log("event=addon_fg phase=provider_evaluate_failed result=0x%08X", static_cast<unsigned>(result));
            return result;
        }
        ++_evaluates;
        unsigned seen = _maxIndex;
        while (index > seen && !_maxIndex.compare_exchange_weak(seen, index))
        {
        }
        return result;
    }
    const auto core = Core<PFN_D3D12_EvaluateFeature>("NVSDK_NGX_D3D12_EvaluateFeature");
    return core != nullptr ? core(list, handle, parameters, callback) : NVSDK_NGX_Result_Fail;
}

NVSDK_NGX_Result UpdateFeature(const NVSDK_NGX_Application_Identifier* application, NVSDK_NGX_Feature feature)
{
    const auto core = Core<PFN_UpdateFeature>("NVSDK_NGX_UpdateFeature");
    return core != nullptr ? core(application, feature) : NVSDK_NGX_Result_Fail;
}
} // namespace AddonNgxRedirect
#endif
