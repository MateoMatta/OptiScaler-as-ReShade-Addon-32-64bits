#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonHandleCensus.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <tlhelp32.h>
#include <psapi.h>
#include <vector>
#include <winternl.h>

namespace
{
constexpr ULONG kProcessHandleInformation = 51;
constexpr LONG kLengthMismatch = static_cast<LONG>(0xC0000004);

struct HandleEntry
{
    HANDLE value;
    ULONG_PTR handleCount, pointerCount;
    ULONG access, typeIndex, attributes, reserved;
};
struct HandleSnapshot
{
    ULONG_PTR count, reserved;
    HandleEntry handles[1];
};
using QueryProcessFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
using QueryObjectFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
using QueryThreadFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);

AddonHandleCensus::LogFn _log = nullptr;
QueryProcessFn _queryProcess = nullptr;
QueryObjectFn _queryObject = nullptr;
QueryThreadFn _queryThread = nullptr;
std::map<ULONG, std::string> _typeNames;
std::map<HANDLE, ULONG> _handles; // value -> type index
std::set<DWORD> _threads;
std::set<HMODULE> _modules;
// Thread handle -> thread id and module of that thread's start address. The id is kept because a handle value can be closed and
// reused for another thread between two samples.
std::map<HANDLE, std::pair<DWORD, std::string>> _threadOwners;

std::string ModuleAt(const void* address)
{
    HMODULE module = nullptr;
    char path[MAX_PATH] {};
    char text[MAX_PATH + 24] {};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(address), &module) &&
        GetModuleFileNameA(module, path, MAX_PATH) != 0)
    {
        const char* name = strrchr(path, '\\');
        sprintf_s(text, "%s+0x%llX", name != nullptr ? name + 1 : path,
                  static_cast<unsigned long long>(static_cast<const char*>(address) - reinterpret_cast<const char*>(module)));
    }
    else
        sprintf_s(text, "unknown+0x%llX", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address)));
    for (char* p = text; *p != '\0'; ++p)
        if (*p == ' ')
            *p = '_';
    return text;
}

std::map<HANDLE, ULONG> Snapshot()
{
    std::map<HANDLE, ULONG> result;
    std::vector<uint8_t> buffer(1 << 16);
    for (;;)
    {
        ULONG needed = 0;
        const LONG status = _queryProcess(GetCurrentProcess(), kProcessHandleInformation, buffer.data(),
                                          static_cast<ULONG>(buffer.size()), &needed);
        if (status == kLengthMismatch && buffer.size() < (1u << 24))
        {
            buffer.resize(buffer.size() * 2);
            continue;
        }
        if (status < 0)
            return result;
        break;
    }
    const auto* snapshot = reinterpret_cast<const HandleSnapshot*>(buffer.data());
    for (ULONG_PTR i = 0; i < snapshot->count; ++i)
        result[snapshot->handles[i].value] = snapshot->handles[i].typeIndex;
    return result;
}

std::string TypeName(ULONG index, HANDLE sample)
{
    const auto found = _typeNames.find(index);
    if (found != _typeNames.end())
        return found->second;
    // The sample value may have been closed and reused between the snapshot and the query: the name is cached only if a second
    // snapshot still shows that value with this type index, otherwise another handle of the type is tried.
    for (int attempt = 0; attempt < 3 && sample != nullptr; ++attempt)
    {
        // ObjectTypeInformation (2) returns a UNICODE_STRING with the type name first; the object's own name is never asked for.
        std::vector<uint8_t> buffer(1024);
        ULONG needed = 0;
        const bool queried = _queryObject(sample, 2, buffer.data(), static_cast<ULONG>(buffer.size()), &needed) >= 0;
        const std::map<HANDLE, ULONG> again = Snapshot();
        const auto same = again.find(sample);
        if (queried && same != again.end() && same->second == index)
        {
            const auto* name = reinterpret_cast<const UNICODE_STRING*>(buffer.data());
            std::string text;
            for (USHORT i = 0; i < name->Length / sizeof(wchar_t); ++i)
                text += static_cast<char>(name->Buffer[i]);
            _typeNames[index] = text;
            return text;
        }
        sample = nullptr;
        for (const auto& [value, type] : again)
            if (type == index)
            {
                sample = value;
                break;
            }
    }
    return "type" + std::to_string(index);
}

std::set<DWORD> Threads()
{
    std::set<DWORD> result;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return result;
    THREADENTRY32 entry {};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry))
        if (entry.th32OwnerProcessID == GetCurrentProcessId())
            result.insert(entry.th32ThreadID);
    CloseHandle(snapshot);
    return result;
}

std::string ThreadStart(DWORD id)
{
    HANDLE thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, id);
    if (thread == nullptr)
        return "unopened";
    void* start = nullptr;
    const bool ok = _queryThread != nullptr && _queryThread(thread, 9 /* ThreadQuerySetWin32StartAddress */, &start,
                                                            sizeof(start), nullptr) >= 0;
    CloseHandle(thread);
    return ok ? ModuleAt(start) : "unqueried";
}

// "module:count,..." over the Thread handles of this snapshot: the only handle type whose owner can be proven per handle.
std::string ThreadOwners(const std::map<HANDLE, ULONG>& handles)
{
    std::map<std::string, unsigned> owners;
    std::map<HANDLE, std::pair<DWORD, std::string>> seen;
    for (const auto& [value, type] : handles)
    {
        if (TypeName(type, value) != "Thread")
            continue;
        const DWORD tid = GetThreadId(value);
        const auto cached = _threadOwners.find(value);
        std::string owner = cached != _threadOwners.end() && cached->second.first == tid ? cached->second.second : "";
        if (owner.empty() || owner == "unknown")
        {
            const std::string start = tid != 0 ? ThreadStart(tid) : "unknown";
            owner = start.substr(0, start.find('+'));
            if (owner == "unopened" || owner == "unqueried")
                owner = "unknown";
        }
        seen[value] = { tid, owner };
        ++owners[owner];
    }
    _threadOwners = seen;
    std::string text;
    for (const auto& [owner, count] : owners)
        text += (text.empty() ? "" : ",") + owner + ":" + std::to_string(count);
    return text.empty() ? "none" : text;
}

std::set<HMODULE> Modules()
{
    std::vector<HMODULE> modules(2048);
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &bytes))
        return {};
    const size_t count = (std::min)(modules.size(), static_cast<size_t>(bytes / sizeof(HMODULE)));
    return { modules.begin(), modules.begin() + count };
}

std::string TypeCounts(const std::map<HANDLE, ULONG>& handles)
{
    std::map<ULONG, std::pair<unsigned, HANDLE>> byType;
    for (const auto& [value, type] : handles)
    {
        auto& slot = byType[type];
        ++slot.first;
        slot.second = value;
    }
    std::map<std::string, unsigned> named;
    for (const auto& [type, slot] : byType)
        named[TypeName(type, slot.second)] += slot.first;
    std::string text;
    for (const auto& [type, count] : named)
    {
        std::string name = type;
        std::replace(name.begin(), name.end(), ' ', '_');
        text += (text.empty() ? "" : ",") + name + ":" + std::to_string(count);
    }
    return text;
}
// What each File handle pointed to when it was last seen: a handle that is gone can no longer be asked.
std::map<HANDLE, std::string> _fileNames;

// Only disk files are asked for their path: a name query on a synchronous pipe or device can block for ever.
std::string FileTarget(HANDLE value)
{
    const DWORD type = GetFileType(value);
    if (type != FILE_TYPE_DISK)
        return type == FILE_TYPE_PIPE ? "pipe" : (type == FILE_TYPE_CHAR ? "device" : "unknown");
    wchar_t path[1024] {};
    const DWORD length = GetFinalPathNameByHandleW(value, path, 1024, FILE_NAME_NORMALIZED);
    if (length == 0 || length >= 1024)
        return "disk";
    std::string text;
    for (DWORD i = 0; i < length; ++i)
        text += path[i] > 32 && path[i] < 127 ? static_cast<char>(path[i]) : '_';
    return text;
}

void RememberFiles(const std::map<HANDLE, ULONG>& handles)
{
    for (const auto& [value, type] : handles)
        if (TypeName(type, value) == "File")
            _fileNames[value] = FileTarget(value);
}
} // namespace

namespace AddonHandleCensus
{
void Start(LogFn log)
{
    _log = log;
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    _queryProcess = reinterpret_cast<QueryProcessFn>(GetProcAddress(ntdll, "NtQueryInformationProcess"));
    _queryObject = reinterpret_cast<QueryObjectFn>(GetProcAddress(ntdll, "NtQueryObject"));
    _queryThread = reinterpret_cast<QueryThreadFn>(GetProcAddress(ntdll, "NtQueryInformationThread"));
    if (_queryProcess == nullptr || _queryObject == nullptr)
    {
        _log = nullptr;
        log("event=addon_upscale_census_start result=error reason=no_ntdll_functions");
        return;
    }
    _handles = Snapshot();
    TypeCounts(_handles); // resolve type names before the self check
    DWORD before = 0, after = 0;
    GetProcessHandleCount(GetCurrentProcess(), &before);
    for (int i = 0; i < 50; ++i)
    {
        TypeCounts(Snapshot());
        _threadOwners.clear(); // forget the cache so every round opens and closes the threads again (ThreadStart)
        ThreadOwners(Snapshot());
        Threads();
        Modules();
    }
    GetProcessHandleCount(GetCurrentProcess(), &after);
    _handles = Snapshot();
    ThreadOwners(_handles);
    _threads = Threads();
    _modules = Modules();
    RememberFiles(_handles);
    _log("event=addon_upscale_census_start result=ok snapshots=50 handles_before=%lu handles_after=%lu",
         before, after);
}

void Sample(unsigned cycle)
{
    if (_log == nullptr)
        return;
    const std::map<HANDLE, ULONG> handles = Snapshot();
    const std::set<DWORD> threads = Threads();
    const std::set<HMODULE> modules = Modules();
    const auto previousThreads = _threadOwners; // ThreadOwners below replaces it
    _log("event=addon_upscale_census cycle=%u handles=%zu threads=%zu modules=%zu types=%s thread_owners=%s", cycle,
         handles.size(), threads.size(), modules.size(), TypeCounts(handles).c_str(), ThreadOwners(handles).c_str());
    // Same value and same type can still be another object: a Thread handle reused for another thread.
    const auto reused = [&previousThreads](HANDLE value)
    {
        const auto before = previousThreads.find(value);
        const auto now = _threadOwners.find(value);
        return before != previousThreads.end() && now != _threadOwners.end() && before->second.first != now->second.first;
    };
    for (const auto& [value, type] : handles)
    {
        const auto old = _handles.find(value);
        if (old != _handles.end() && old->second == type && !reused(value))
            continue;
        std::string name = TypeName(type, value);
        std::replace(name.begin(), name.end(), ' ', '_');
        // A thread handle says which thread it is: the module of that thread's start address owns it.
        const DWORD tid = name == "Thread" ? GetThreadId(value) : 0;
        _log("event=addon_upscale_census_new cycle=%u handle=0x%llX type=%s tid=%lu start=%s", cycle,
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(value)), name.c_str(), tid,
             tid != 0 ? ThreadStart(tid).c_str() : "none");
    }
    for (const auto& [value, type] : _handles)
    {
        const auto now = handles.find(value);
        if (now != handles.end() && now->second == type && !reused(value))
            continue;
        std::string name = _typeNames.count(type) != 0 ? _typeNames[type] : "unknown";
        std::replace(name.begin(), name.end(), ' ', '_');
        _log("event=addon_upscale_census_gone cycle=%u handle=0x%llX type=%s", cycle,
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(value)), name.c_str());
        if (name == "File")
            _log("event=addon_upscale_census_file cycle=%u handle=0x%llX target=%s", cycle,
                 static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(value)), _fileNames[value].c_str());
    }
    RememberFiles(handles);
    for (DWORD id : threads)
        if (_threads.count(id) == 0)
            _log("event=addon_upscale_census_thread cycle=%u tid=%lu start=%s", cycle, id, ThreadStart(id).c_str());
    for (HMODULE module : modules)
        if (_modules.count(module) == 0)
            _log("event=addon_upscale_census_module cycle=%u module=%s", cycle, ModuleAt(module).c_str());
    _handles = handles;
    _threads = threads;
    _modules = modules;
}
} // namespace AddonHandleCensus
#endif
