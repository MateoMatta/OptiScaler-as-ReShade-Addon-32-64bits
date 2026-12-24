#pragma once

// E1.14e1: did a given DLL get unloaded since a point in time? A loader notification (ntdll!LdrRegisterDllNotification) counts the
// unloads of _nvngx.dll, so a host that unloads and reloads its NGX is caught even when the new image lands at the same base
// address. Chosen over holding a module reference: a reference would keep the old image (and its shut down state) alive and change
// what the host gets when it loads NGX again; the notification only observes. The callback runs under the loader lock, so it does
// nothing but compare the name and increment a counter. Header only, so that a small test program can include it.
#include <atomic>
#include <windows.h>

namespace AddonModuleWatch
{
struct UnicodeName
{
    USHORT length, maximum;
    PWSTR buffer;
};
struct NotificationData // same layout for loaded and unloaded
{
    ULONG flags;
    const UnicodeName* fullName;
    const UnicodeName* baseName;
    PVOID base;
    ULONG size;
};
using NotificationFn = void(CALLBACK*)(ULONG reason, const NotificationData* data, void* context);
using RegisterFn = LONG(NTAPI*)(ULONG flags, NotificationFn callback, void* context, void** cookie);
using UnregisterFn = LONG(NTAPI*)(void* cookie);

inline std::atomic<unsigned long> unloads { 0 };
inline void* cookie = nullptr;

inline void CALLBACK OnDllNotification(ULONG reason, const NotificationData* data, void*)
{
    constexpr ULONG kUnloaded = 2;
    static constexpr wchar_t kName[] = L"_nvngx.dll";
    if (reason != kUnloaded || data == nullptr || data->baseName == nullptr || data->baseName->buffer == nullptr)
        return;
    const size_t length = data->baseName->length / sizeof(wchar_t);
    if (length == _countof(kName) - 1 && _wcsnicmp(data->baseName->buffer, kName, length) == 0)
        ++unloads;
}

// True when the notification is registered (also if it already was).
inline bool Start()
{
    if (cookie != nullptr)
        return true;
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto add = ntdll != nullptr ? reinterpret_cast<RegisterFn>(GetProcAddress(ntdll, "LdrRegisterDllNotification")) : nullptr;
    if (add == nullptr || add(0, &OnDllNotification, nullptr, &cookie) != 0)
        cookie = nullptr;
    return cookie != nullptr;
}

// Must run before this module is unloaded.
inline void Stop()
{
    if (cookie == nullptr)
        return;
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto remove = ntdll != nullptr ? reinterpret_cast<UnregisterFn>(GetProcAddress(ntdll, "LdrUnregisterDllNotification")) : nullptr;
    if (remove != nullptr)
        remove(cookie);
    cookie = nullptr;
}

inline unsigned long Unloads() { return unloads.load(); }
} // namespace AddonModuleWatch
