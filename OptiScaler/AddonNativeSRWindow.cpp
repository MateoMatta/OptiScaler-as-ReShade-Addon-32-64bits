#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonNativeSRWindow.h"
#include "AddonUpscaler.h"

#include <detours/detours.h>

#include <algorithm>
#include <atomic>
#include <intrin.h>
#include <mutex>

namespace AddonNativeSRWindow
{
void Restore(HWND window, bool quiet = false); // unsubclasses and gives the window back what Enter saved
}

namespace
{
AddonNativeSRWindow::LogFn _log = nullptr;
std::atomic<HWND> _window { nullptr }; // the emulated window, nullptr = off
std::atomic<int> _gameW { 0 }, _gameH { 0 };
std::atomic<int> _x { 0 }, _y { 0 }, _w { 0 }, _h { 0 }; // destination of the image in the client area
std::atomic<int> _originX { 0 }, _originY { 0 };         // screen position of the client area (the monitor's corner)
std::atomic<int> _fullW { 0 }, _fullH { 0 };             // real client size
HMODULE _reshade = nullptr;

struct Saved
{
    LONG_PTR style = 0, exStyle = 0;
    RECT rect {};
    WINDOWPLACEMENT placement { sizeof(WINDOWPLACEMENT) };
    bool maximised = false;
    bool minimised = false;
} _saved;

HWND _subclassed = nullptr;
WNDPROC _previousProc = nullptr;
bool _unicode = true;
bool _hooked = false;
std::atomic<HWND> _quiet { nullptr }; // being given back inside Release: the game gets no message of it
HWND _owed = nullptr; // a window we could not give back yet because its thread did not take messages
UINT RestoreMessage()
{
    static const UINT message = RegisterWindowMessageW(L"OptiScalerNativeSRRestore");
    return message;
}

const char* _refused = nullptr; // the reason already logged, until an Enter works

void Refused(const char* reason)
{
    if (_refused != nullptr && strcmp(_refused, reason) == 0)
        return;
    _refused = reason;
    _log("event=addon_nativesr phase=emulate state=refused reason=%s", reason);
}

// Declared test modes: positions are not converted while the game still sees its own size (N3's provocation), and
// nothing is restored (N4's, nsr_no_restore).
bool NoMouse()
{
    static const bool value = AddonUpscaler::TestInject("nsr_no_mouse");
    return value;
}

auto _getClientRect = &::GetClientRect;
auto _getWindowRect = &::GetWindowRect;
auto _getCursorPos = &::GetCursorPos;
auto _setCursorPos = &::SetCursorPos;
auto _clipCursor = &::ClipCursor;
auto _getClipCursor = &::GetClipCursor;
auto _screenToClient = &::ScreenToClient;
auto _getCursorInfo = &::GetCursorInfo;
auto _getMessagePos = &::GetMessagePos;

// Is this caller part of the game? Not Windows, not ReShade, not this module.
bool FromGame(void* address)
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module))
        return true; // generated code (a managed or packed game)
    static std::atomic<uintptr_t> cache[32] {}; // module | 1 = the game's
    for (auto& entry : cache)
    {
        const uintptr_t value = entry.load(std::memory_order_relaxed);
        if ((value & ~uintptr_t(1)) == reinterpret_cast<uintptr_t>(module))
            return (value & 1) != 0;
    }
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&FromGame), &self);
    wchar_t path[MAX_PATH] {}, windows[MAX_PATH] {};
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    const UINT prefix = GetWindowsDirectoryW(windows, MAX_PATH);
    const bool game = module != self && module != _reshade &&
                      !(length > prefix && prefix != 0 && _wcsnicmp(path, windows, prefix) == 0);
    for (auto& entry : cache)
    {
        uintptr_t expected = 0;
        if (entry.compare_exchange_strong(expected, reinterpret_cast<uintptr_t>(module) | (game ? 1 : 0)))
            break;
    }
    return game;
}

int Scale(int value, int from, int to) { return from > 0 ? static_cast<int>(floor(double(value) * to / from)) : value; }

// Real client pixels -> the game's client pixels (inside the image; a point on a black bar goes to the nearest edge).
POINT ToGame(POINT p)
{
    const int gw = _gameW, gh = _gameH;
    if (NoMouse() || gw <= 0 || gh <= 0 || _w <= 0 || _h <= 0)
        return p;
    return { std::clamp(Scale(p.x - _x, _w, gw), 0, gw - 1), std::clamp(Scale(p.y - _y, _h, gh), 0, gh - 1) };
}

// The game's client pixels -> real client pixels (the middle of the game's pixel).
POINT ToReal(POINT p)
{
    const int gw = _gameW, gh = _gameH;
    if (NoMouse() || gw <= 0 || gh <= 0 || _w <= 0 || _h <= 0)
        return p;
    return { _x + static_cast<int>(floor((p.x + 0.5) * _w / gw)), _y + static_cast<int>(floor((p.y + 0.5) * _h / gh)) };
}

// Screen positions: the game believes its screen starts at the same corner and is as large as its own window.
bool ScreenToGame(POINT& p)
{
    const POINT client { p.x - _originX, p.y - _originY };
    if (client.x < 0 || client.y < 0 || client.x >= _fullW || client.y >= _fullH)
        return false; // another monitor
    const POINT game = ToGame(client);
    p = { _originX + game.x, _originY + game.y };
    return true;
}

POINT ScreenToRealScreen(POINT p)
{
    const POINT real = ToReal({ p.x - _originX, p.y - _originY });
    return { _originX + real.x, _originY + real.y };
}

BOOL WINAPI HookGetClientRect(HWND window, LPRECT rect)
{
    const BOOL result = _getClientRect(window, rect);
    if (result && window != nullptr && window == _window && FromGame(_ReturnAddress()))
        *rect = { 0, 0, _gameW, _gameH };
    return result;
}

BOOL WINAPI HookGetWindowRect(HWND window, LPRECT rect)
{
    const BOOL result = _getWindowRect(window, rect);
    if (result && window != nullptr && window == _window && FromGame(_ReturnAddress()))
        *rect = { _originX, _originY, _originX + _gameW, _originY + _gameH };
    return result;
}

// The conversions work in real pixels: while emulating, the calls below are made as a DPI aware thread makes them.
BOOL WINAPI HookGetCursorPos(LPPOINT point)
{
    if (_window == nullptr || !FromGame(_ReturnAddress()))
        return _getCursorPos(point);
    AddonNativeSRWindow::PhysicalPixels physical;
    const BOOL result = _getCursorPos(point);
    if (result)
        ScreenToGame(*point);
    return result;
}

BOOL WINAPI HookGetCursorInfo(PCURSORINFO info)
{
    if (_window == nullptr || !FromGame(_ReturnAddress()))
        return _getCursorInfo(info);
    AddonNativeSRWindow::PhysicalPixels physical;
    const BOOL result = _getCursorInfo(info);
    if (result)
        ScreenToGame(info->ptScreenPos);
    return result;
}

DWORD WINAPI HookGetMessagePos()
{
    const DWORD result = _getMessagePos();
    const HWND window = _window;
    if (window == nullptr || !FromGame(_ReturnAddress()))
        return result;
    POINT p { static_cast<short>(LOWORD(result)), static_cast<short>(HIWORD(result)) };
    LogicalToPhysicalPointForPerMonitorDPI(window, &p); // as the thread sees it -> real pixels
    return ScreenToGame(p) ? static_cast<DWORD>(MAKELONG(p.x, p.y)) : result;
}

BOOL WINAPI HookSetCursorPos(int x, int y)
{
    if (_window != nullptr && x >= _originX && y >= _originY && x < _originX + _gameW && y < _originY + _gameH &&
        FromGame(_ReturnAddress()))
    {
        const POINT real = ScreenToRealScreen({ x, y });
        AddonNativeSRWindow::PhysicalPixels physical;
        return _setCursorPos(real.x, real.y);
    }
    return _setCursorPos(x, y);
}

BOOL WINAPI HookClipCursor(const RECT* rect)
{
    if (rect != nullptr && _window != nullptr && rect->left >= _originX && rect->top >= _originY &&
        rect->right <= _originX + _gameW && rect->bottom <= _originY + _gameH && FromGame(_ReturnAddress()))
    {
        const POINT from = ScreenToRealScreen({ rect->left, rect->top });
        const POINT to = ScreenToRealScreen({ rect->right - 1, rect->bottom - 1 });
        const RECT real { from.x, from.y, to.x + 1, to.y + 1 };
        AddonNativeSRWindow::PhysicalPixels physical;
        return _clipCursor(&real);
    }
    return _clipCursor(rect);
}

BOOL WINAPI HookGetClipCursor(LPRECT rect)
{
    if (_window == nullptr || !FromGame(_ReturnAddress()))
        return _getClipCursor(rect);
    AddonNativeSRWindow::PhysicalPixels physical;
    const BOOL result = _getClipCursor(rect);
    if (result)
    {
        POINT from { rect->left, rect->top }, to { rect->right - 1, rect->bottom - 1 };
        if (ScreenToGame(from) && ScreenToGame(to))
            *rect = { from.x, from.y, to.x + 1, to.y + 1 };
    }
    return result;
}

// ReShade turns the cursor into client pixels and then stretches the client area onto the game's buffer, which knows nothing
// of black bars: its own panel gets the position that lands right after that stretch. Only for ReShade's calls.
BOOL WINAPI HookScreenToClient(HWND window, LPPOINT point)
{
    const BOOL result = _screenToClient(window, point);
    if (result && window != nullptr && window == _window && !NoMouse() && _w > 0 && _h > 0 && _reshade != nullptr)
    {
        HMODULE caller = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<LPCWSTR>(_ReturnAddress()), &caller) &&
            caller == _reshade)
        {
            point->x = std::clamp(Scale(point->x - _x, _w, _fullW), 0, std::max(_fullW.load() - 1, 0));
            point->y = std::clamp(Scale(point->y - _y, _h, _fullH), 0, std::max(_fullH.load() - 1, 0));
        }
    }
    return result;
}

// The emulated window's monitor may have changed, or its size: origin and size follow it.
void Follow(HWND window, bool cover)
{
    AddonNativeSRWindow::PhysicalPixels physical;
    MONITORINFO monitor { sizeof(monitor) };
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return;
    const RECT area = monitor.rcMonitor;
    const int w = area.right - area.left, h = area.bottom - area.top;
    if (area.left != _originX || area.top != _originY || w != _fullW || h != _fullH)
    {
        _originX = area.left;
        _originY = area.top;
        _fullW = w;
        _fullH = h;
        _log("event=addon_nativesr phase=emulate state=monitor_changed monitor=%dx%d origin=%ld,%ld", w, h, area.left,
             area.top);
    }
    if (cover) // a display change may move nothing by itself
        SetWindowPos(window, nullptr, area.left, area.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (window == _quiet)
        return _unicode ? DefWindowProcW(window, message, wParam, lParam) : DefWindowProcA(window, message, wParam, lParam);
    if (message == RestoreMessage() && message != 0)
    {
        if (_owed == window && _window == nullptr)
            AddonNativeSRWindow::Restore(window); // may put the previous procedure back
        return 0;
    }
    if (window == _window && message == WM_WINDOWPOSCHANGING && !IsIconic(window))
    {
        // The game, a shortcut or Windows moves or resizes it: it covers the monitor it was sent to, whole. Coordinates
        // are the ones this thread sees.
        WINDOWPOS& at = *reinterpret_cast<WINDOWPOS*>(lParam);
        RECT to {};
        if (_getWindowRect(window, &to))
        {
            const int x = (at.flags & SWP_NOMOVE) != 0 ? to.left : at.x;
            const int y = (at.flags & SWP_NOMOVE) != 0 ? to.top : at.y;
            const int w = (at.flags & SWP_NOSIZE) != 0 ? to.right - to.left : at.cx;
            const int h = (at.flags & SWP_NOSIZE) != 0 ? to.bottom - to.top : at.cy;
            to = { x, y, x + w, y + h };
            MONITORINFO monitor { sizeof(monitor) };
            if (x > -30000 && y > -30000 && GetMonitorInfoW(MonitorFromRect(&to, MONITOR_DEFAULTTONEAREST), &monitor))
            {
                at.x = monitor.rcMonitor.left;
                at.y = monitor.rcMonitor.top;
                at.cx = monitor.rcMonitor.right - monitor.rcMonitor.left;
                at.cy = monitor.rcMonitor.bottom - monitor.rcMonitor.top;
                at.flags &= ~(SWP_NOMOVE | SWP_NOSIZE);
            }
        }
    }
    if (window == _window && (message == WM_WINDOWPOSCHANGED || message == WM_DISPLAYCHANGE) && !IsIconic(window))
        Follow(window, message == WM_DISPLAYCHANGE);
    if (window == _window)
    {
        POINT at { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        // A program that is not DPI aware gets its positions scaled down by Windows: back to real pixels.
        RECT seen {};
        if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST && _getClientRect(window, &seen) && seen.right > 0 &&
            seen.bottom > 0 && (seen.right != _fullW || seen.bottom != _fullH))
        {
            if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL)
                at = { _originX + Scale(at.x - _originX, seen.right, _fullW),
                       _originY + Scale(at.y - _originY, seen.bottom, _fullH) };
            else
                at = { Scale(at.x, seen.right, _fullW), Scale(at.y, seen.bottom, _fullH) };
        }
        if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) // screen positions
        {
            POINT screen = at;
            if (ScreenToGame(screen))
                lParam = MAKELPARAM(screen.x, screen.y);
        }
        else if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST)
        {
            const POINT game = ToGame(at);
            lParam = MAKELPARAM(game.x, game.y);
        }
        else if (message == WM_SIZE && wParam != SIZE_MINIMIZED)
            lParam = MAKELPARAM(_gameW.load(), _gameH.load());
    }
    const WNDPROC previous = _previousProc;
    if (message == WM_NCDESTROY && window == _subclassed)
    {
        _subclassed = nullptr;
        _window = nullptr;
    }
    return _unicode ? CallWindowProcW(previous, window, message, wParam, lParam)
                    : CallWindowProcA(previous, window, message, wParam, lParam);
}

// Once, and never taken out again (the module is pinned): another thread may be inside a detoured function at any time.
// With no emulated window every hook passes straight through.
bool Hook()
{
    if (_hooked)
        return true;
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    const auto apply = [](auto& original, auto hook)
    { DetourAttach(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(hook)); };
    apply(_getClientRect, &HookGetClientRect);
    apply(_getWindowRect, &HookGetWindowRect);
    apply(_getCursorPos, &HookGetCursorPos);
    apply(_setCursorPos, &HookSetCursorPos);
    apply(_clipCursor, &HookClipCursor);
    apply(_getClipCursor, &HookGetClipCursor);
    apply(_screenToClient, &HookScreenToClient);
    apply(_getCursorInfo, &HookGetCursorInfo);
    apply(_getMessagePos, &HookGetMessagePos);
    if (DetourTransactionCommit() != NO_ERROR)
        return false;
    _hooked = true;
    return true;
}
} // namespace

namespace AddonNativeSRWindow
{
bool Active(HWND window) { return window != nullptr && window == _window; }

bool Enter(HWND window, unsigned gameW, unsigned gameH, HMODULE reshade, LogFn log)
{
    _log = log;
    _reshade = reshade;
    if (_window != nullptr)
    {
        if (_window != window)
            return false;
        SetGameSize(gameW, gameH);
        return true;
    }
    if (_subclassed != nullptr && _subclassed != window && IsWindow(_subclassed))
    {
        // Our procedure had to stay under another one there, and it knows one window's previous procedure only.
        Refused("other_window_subclassed");
        return false;
    }
    if (!Responds(window))
    {
        Refused("window_thread_busy");
        return false;
    }
    if (AddonUpscaler::TestInject("nsr_fail_enter"))
    {
        Refused("injected");
        return false;
    }
    PhysicalPixels physical;
    MONITORINFO monitor { sizeof(monitor) };
    const bool owed = _owed == window; // still as we left it: what was saved then is what to give back
    _owed = nullptr;
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor))
        return false;
    if (!owed)
    {
        _saved.style = GetWindowLongPtrW(window, GWL_STYLE);
        _saved.exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
        _getWindowRect(window, &_saved.rect);
        _saved.maximised = IsZoomed(window) != FALSE;
        _saved.minimised = IsIconic(window) != FALSE; // its rectangle is then nowhere: the placement says where it goes
        GetWindowPlacement(window, &_saved.placement);
    }

    _unicode = IsWindowUnicode(window) != FALSE;
    if (_subclassed != window)
    {
        // Set before the procedure can run.
        _previousProc = reinterpret_cast<WNDPROC>(_unicode ? GetWindowLongPtrW(window, GWLP_WNDPROC)
                                                           : GetWindowLongPtrA(window, GWLP_WNDPROC));
        const LONG_PTR ours = reinterpret_cast<LONG_PTR>(&WindowProc);
        if (_previousProc == nullptr || (_unicode ? SetWindowLongPtrW(window, GWLP_WNDPROC, ours)
                                                  : SetWindowLongPtrA(window, GWLP_WNDPROC, ours)) == 0)
            return false;
        _subclassed = window;
    }

    const RECT area = monitor.rcMonitor;
    _originX = area.left;
    _originY = area.top;
    _fullW = area.right - area.left;
    _fullH = area.bottom - area.top;
    _x = 0;
    _y = 0;
    _w = _fullW.load();
    _h = _fullH.load();
    SetGameSize(gameW, gameH);
    _refused = nullptr;
    if (!Hook())
        return false;
    _window = window; // from here on WM_SIZE carries the game's size

    SetWindowLongPtrW(window, GWL_STYLE, (_saved.style & ~(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE | WS_MINIMIZE)) | WS_POPUP);
    SetWindowLongPtrW(window, GWL_EXSTYLE,
                      _saved.exStyle & ~(WS_EX_CLIENTEDGE | WS_EX_WINDOWEDGE | WS_EX_DLGMODALFRAME | WS_EX_STATICEDGE));
    SetWindowPos(window, HWND_TOP, area.left, area.top, _fullW, _fullH, SWP_FRAMECHANGED); // shown or hidden stays as the game has it
    _log("event=addon_nativesr phase=emulate state=on game=%ux%u monitor=%dx%d origin=%d,%d style_was=0x%llX "
         "exstyle_was=0x%llX rect_was=%ld,%ld,%ld,%ld convert=%u",
         gameW, gameH, _fullW.load(), _fullH.load(), _originX.load(), _originY.load(),
         static_cast<unsigned long long>(_saved.style), static_cast<unsigned long long>(_saved.exStyle), _saved.rect.left,
         _saved.rect.top, _saved.rect.right, _saved.rect.bottom, NoMouse() ? 0u : 1u);
    return true;
}

void SetGameSize(unsigned gameW, unsigned gameH)
{
    _gameW = static_cast<int>(gameW);
    _gameH = static_cast<int>(gameH);
}

SIZE GameSize() { return { _gameW, _gameH }; }

bool Responds(HWND window)
{
    if (!IsWindow(window))
        return false;
    if (GetWindowThreadProcessId(window, nullptr) == GetCurrentThreadId())
        return true;
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &result) != 0;
}

void SetDestination(HWND window, const RECT& destination)
{
    if (!Active(window))
        return;
    _x = destination.left;
    _y = destination.top;
    _w = destination.right - destination.left;
    _h = destination.bottom - destination.top;
}

void Leave(bool quiet)
{
    const HWND window = _window.exchange(nullptr); // messages of the restore carry real sizes
    if (window == nullptr)
        return;
    if (!Responds(window))
    {
        // Its thread is waiting for something (maybe for us): nothing that sends a message now. The hooks are passive
        // already, and our procedure gives the window back when that thread takes messages again.
        _owed = window;
        const bool posted = _subclassed == window && PostMessageW(window, RestoreMessage(), 0, 0);
        _log("event=addon_nativesr phase=emulate state=off restored=0 reason=window_thread_busy later=%u",
             posted ? 1u : 0u);
        return;
    }
    Restore(window, quiet);
}

// Sends messages to the window's thread.
void Restore(HWND window, bool quiet)
{
    _owed = nullptr;
    static const bool noRestore = AddonUpscaler::TestInject("nsr_no_restore");
    const auto unsubclass = [window]
    {
        if (_subclassed != window || !IsWindow(window))
            return;
        const LONG_PTR ours = reinterpret_cast<LONG_PTR>(&WindowProc);
        if ((_unicode ? GetWindowLongPtrW(window, GWLP_WNDPROC) : GetWindowLongPtrA(window, GWLP_WNDPROC)) == ours)
        {
            const LONG_PTR previous = reinterpret_cast<LONG_PTR>(_previousProc);
            _unicode ? SetWindowLongPtrW(window, GWLP_WNDPROC, previous) : SetWindowLongPtrA(window, GWLP_WNDPROC, previous);
            _subclassed = nullptr;
        } // else another procedure is above ours: ours stays and passes everything on
    };
    if (quiet)
        _quiet = window; // our procedure answers the messages of the restore by itself
    else
        unsubclass();
    unsigned same = 0;
    if (!noRestore && IsWindow(window))
    {
        PhysicalPixels physical;
        // Shown or hidden is the game's business, not part of what is given back.
        LONG_PTR kept = WS_VISIBLE;
        if (_saved.minimised || _saved.maximised)
            kept |= WS_MINIMIZE | WS_MAXIMIZE; // the placement below sets them
        const LONG_PTR style = (_saved.style & ~kept) | (GetWindowLongPtrW(window, GWL_STYLE) & kept);
        SetWindowLongPtrW(window, GWL_STYLE, style);
        SetWindowLongPtrW(window, GWL_EXSTYLE, _saved.exStyle);
        const bool placed = (_saved.minimised || _saved.maximised) && IsWindowVisible(window);
        if (placed)
        {
            // The restored position, and maximised again if it was; a window still minimised stays so.
            WINDOWPLACEMENT placement = _saved.placement;
            const bool maximise = _saved.maximised || (placement.flags & WPF_RESTORETOMAXIMIZED) != 0;
            placement.showCmd = IsIconic(window) ? SW_SHOWMINNOACTIVE : maximise ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
            SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
            SetWindowPlacement(window, &placement);
        }
        else
        {
            SetWindowPos(window, nullptr, _saved.rect.left, _saved.rect.top, _saved.rect.right - _saved.rect.left,
                         _saved.rect.bottom - _saved.rect.top, SWP_FRAMECHANGED | SWP_NOZORDER);
            if (_saved.maximised)
                ShowWindow(window, SW_MAXIMIZE);
        }
        RECT now {};
        ::GetWindowRect(window, &now);
        same = (placed && _saved.minimised) ||
               (EqualRect(&now, &_saved.rect) && (GetWindowLongPtrW(window, GWL_STYLE) | kept) == (style | kept) &&
                GetWindowLongPtrW(window, GWL_EXSTYLE) == _saved.exStyle);
        _log("event=addon_nativesr phase=emulate state=off rect=%ld,%ld,%ld,%ld style=0x%llX exstyle=0x%llX restored=%u",
             now.left, now.top, now.right, now.bottom,
             static_cast<unsigned long long>(GetWindowLongPtrW(window, GWL_STYLE)),
             static_cast<unsigned long long>(GetWindowLongPtrW(window, GWL_EXSTYLE)), same);
    }
    else
        _log("event=addon_nativesr phase=emulate state=off restored=0");
    if (quiet)
    {
        _quiet = nullptr;
        unsubclass();
    }
}
} // namespace AddonNativeSRWindow
#endif
