#pragma once

// E1.14f1: what AddonFrameGen (E1.14b2) and AddonNativeSR share: patching the ORIGINAL DXGI factory's vtable slots (below
// ReShade) and the hidden window a DX11 swapchain of the game's size lives in. The two units never patch at the same time:
// with frame generation asked for, AddonNativeSR installs nothing.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <atomic>
#include <thread>

#include <misc/HiddenWindow.h>

namespace AddonSwapchainHook
{
constexpr size_t kSlotCreateSwapChain = 10;
constexpr size_t kSlotCreateSwapChainForHwnd = 15;

inline bool PatchSlot(void** slot, void* value)
{
    DWORD protection = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection))
        return false;
    InterlockedExchangePointer(slot, value);
    VirtualProtect(slot, sizeof(void*), protection, &protection);
    return true;
}

// The original is taken before the patch: another thread can be in the hook at once. installed = our hook is in the slot's
// chain; such a slot is never patched again, its "original" would lead back to us.
template <typename Fn> void Install(void** slot, void* hook, Fn& original, bool& installed)
{
    if (installed)
        return;
    void* current = *slot;
    if (current != hook)
    {
        original = reinterpret_cast<Fn>(current);
        installed = PatchSlot(slot, hook);
    }
}

// Only what is still on top is put back: under another component's hook ours stays (and stays counted as installed).
inline void Restore(void** slot, void* hook, void* original, bool& installed)
{
    if (installed && *slot == hook && PatchSlot(slot, original))
        installed = false;
}

// A window owned by a thread of ours (a window dies with the thread that created it). The caller has pinned the module and
// calls this from one thread at a time.
inline HWND HiddenWindow()
{
    static std::atomic<HWND> window = nullptr;
    if (window != nullptr && IsWindow(window))
        return window;
    window = nullptr;
    const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ready == nullptr)
        return nullptr;
    std::thread(
        [ready]
        {
            try
            {
                g_hiddenSwapchainWindow = nullptr;
                window = CreateHiddenSwapchainWindow();
            }
            catch (...)
            {
            }
            SetEvent(ready);
            MSG message;
            while (window != nullptr && GetMessageW(&message, nullptr, 0, 0) > 0)
                DispatchMessageW(&message);
        })
        .detach();
    // Not closed after a timeout: the thread may still signal it.
    if (WaitForSingleObject(ready, 5000) == WAIT_OBJECT_0)
        CloseHandle(ready);
    return window;
}
} // namespace AddonSwapchainHook
#endif
