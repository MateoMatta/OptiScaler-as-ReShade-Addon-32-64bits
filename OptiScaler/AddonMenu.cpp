#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
// reshade.hpp before any ImGui header: with ImGui already included it would bind to ReShade's function table.
#include <reshade.hpp>

#include "AddonMenu.h"
#include "AddonCoreInit.h"
#include "AddonD3D11State.h"
#include "AddonFrameGen.h"
#include "AddonNativeSR.h"
#include "AddonPanel.h"
#include "AddonSettings.h"
#include "AddonUpscaleEval.h"
#include "AddonUpscaler.h"

#include "State.h"
#include "menu/menu_common.h"

#include <imgui/imgui.h>
#include <imgui/imgui_impl_dx11.h>

#include <atomic>
#include <chrono>
#include <share.h>
#include <string>
#include <utility>
#include <wrl/client.h>

namespace
{
using Microsoft::WRL::ComPtr;
using reshade::api::effect_runtime;

constexpr ULONGLONG kDebounceMs = 200;   // the same release can be seen by two runtimes of one window
constexpr ULONGLONG kOwnerStaleMs = 1000; // the owner stopped presenting: another runtime may take the menu

// Declared test mode, the negative control of "never both": ReShade's overlay does not close the menu or be closed by it.
bool NotExclusive()
{
    static const bool value = AddonUpscaler::TestInject("menu_no_exclusive");
    return value;
}

// ReShade's overlay key as configured: virtual key, and whether it needs Ctrl, Shift or Alt.
struct OverlayKey
{
    int vk = VK_HOME;
    bool ctrl = false, shift = false, alt = false;
    bool modified = false; // any of the three
};

AddonMenu::LogFn _log = nullptr;
bool _registered = false;

// Menu state. All of it is used from the present thread only.
// Only one panel at a time: none, ReShade's overlay or this menu; the open one owns mouse and keyboard.
effect_runtime* _owner = nullptr;
HWND _window = nullptr;
effect_runtime* _requested = nullptr;
bool _visible = false;
bool _broken = false; // an exception left ImGui in an unknown state: the menu stays off
bool _watchingOverlay = false; // the reshade_overlay event is registered
bool _used = false;            // the menu has been opened or refused: only then are panel lines logged
bool _waitRelease = false;     // a mouse button was down when it opened: the game must get its release first
bool _focused = true;
bool _keyConflictLogged = false;
OverlayKey _overlayKey;       // of the runtime that draws the menu
bool _conflictTried = false;  // ReShade's key was pressed while the menu key was being chosen
bool _pressIsReShades = false; // the menu key went down as ReShade's modifier combination: its release is not ours
unsigned _inputProcessing = 2; // ReShade's setting; only 2 keeps all input from the game whatever ReShade draws
ULONGLONG _lastToggle = 0;
ULONGLONG _lastDraw = 0;
effect_runtime* _overlayOpen[8] {}; // runtimes whose ReShade overlay is open
// Runtimes reset (a resize, a full screen change) with their overlay open: ReShade keeps it open and says nothing when it
// comes back. Only compared, never called: a pointer here may be gone.
struct KeptOverlay
{
    effect_runtime* runtime = nullptr;
    uint64_t swapchain = 0;
};
KeptOverlay _overlayKept[8];
reshade::api::swapchain* _swapchains[8] {}; // only the swapchain knows the colour space of a window

// Direct3D objects of the menu, all owned here.
ComPtr<ID3D11Device> _device;
ComPtr<ID3D11DeviceContext> _context;
ComPtr<ID3D11DeviceContext1> _context1;
ComPtr<ID3DDeviceContextState> _state;
ComPtr<ID3D11Texture2D> _intermediate; // only for a back buffer that cannot be a render target of the needed format
bool _backend = false;

// Input as last handed to ImGui.
bool _keys[256] {};
bool _buttons[5] {};
std::chrono::steady_clock::time_point _lastTime {};
std::atomic<float> _mouseX { 0 }, _mouseY { 0 }; // shares of the window's client area

// Per open menu.
unsigned long long _frames = 0;
unsigned long long _stateChanges = 0;
long long _drawMaxUs = 0; // longest menu draw: the most an evaluation on another thread can wait for it
bool _restartHint = false;
bool _errorLogged = false;
unsigned _inputAge = 1000; // frames since a key, button or wheel reached the menu
bool _toured = false;      // declared test modes menu_tour / menu_keybind: run once per process
unsigned long long _testFrame = 0;
bool _testChange = false, _testSave = false; // declared test mode menu_save

// Save Settings writes only what was changed in the menu: {section, key} -> {value before, value now}.
std::map<std::pair<std::string, std::string>, std::pair<std::string, std::string>> _changed;
std::string _saveNotice; // shown until the next save or the next opening
DXGI_FORMAT _format = DXGI_FORMAT_UNKNOWN;
unsigned _samples = 0, _width = 0, _height = 0;

bool Visible() { return _visible; }

reshade::api::color_space ColorSpaceOf(effect_runtime* runtime)
{
    for (reshade::api::swapchain* swapchain : _swapchains)
        if (swapchain != nullptr && swapchain->get_hwnd() == runtime->get_hwnd())
            return swapchain->get_color_space();
    return reshade::api::color_space::unknown;
}

void ForgetKeptOverlays(uint64_t swapchain)
{
    for (KeptOverlay& kept : _overlayKept)
        if (kept.swapchain == swapchain)
            kept = {};
}

void OnInitSwapchain(reshade::api::swapchain* swapchain, bool resize)
{
    if (!resize) // a new swapchain has its overlay closed, even at the address of an old one
        ForgetKeptOverlays(swapchain->get_native());
    for (reshade::api::swapchain* entry : _swapchains)
        if (entry == swapchain)
            return;
    for (reshade::api::swapchain*& entry : _swapchains)
        if (entry == nullptr)
        {
            entry = swapchain;
            return;
        }
}

void OnDestroySwapchain(reshade::api::swapchain* swapchain, bool resize)
{
    if (!resize) // gone for good
        ForgetKeptOverlays(swapchain->get_native());
    for (reshade::api::swapchain*& entry : _swapchains)
        if (entry == swapchain)
            entry = nullptr;
}

void ReleaseGpu()
{
    if (_backend)
    {
        ImGui_ImplDX11_Shutdown(false);
        _backend = false;
    }
    _intermediate.Reset();
    _state.Reset();
    _context1.Reset();
    _context.Reset();
    _device.Reset();
}

void LogCaptureEvent()
{
    if (const char* event = MenuCommon::AddonTakeCaptureEvent())
        _log("event=addon_menu state=key_capture_%s", event);
}

void Close(const char* reason)
{
    if (!_visible)
        return;
    _visible = false;
    MenuCommon::AddonSetVisible(false);
    LogCaptureEvent();
    _log("event=addon_menu state=closed reason=%s frames=%llu state_changes=%llu draw_us_max=%lld", reason, _frames,
         _stateChanges, _drawMaxUs);
}

bool AnyOverlayOpen()
{
    for (effect_runtime* open : _overlayOpen)
        if (open != nullptr)
            return true;
    return false;
}

bool OnOpenOverlay(effect_runtime* runtime, bool open, reshade::api::input_source source);

// Closes ReShade's overlay wherever it is open. ReShade raises reshade_open_overlay only in OTHER add-ons for a call made
// here, so the list is updated by hand. Another add-on can refuse; then this menu stays closed.
bool CloseReShadeOverlay()
{
    for (effect_runtime* open : _overlayOpen)
    {
        effect_runtime* const runtime = open;
        if (runtime != nullptr && runtime->open_overlay(false, reshade::api::input_source::keyboard))
            OnOpenOverlay(runtime, false, reshade::api::input_source::keyboard);
    }
    return !AnyOverlayOpen();
}

// Only while the overlay is open: with this event registered ReShade builds an ImGui frame on every present.
void WatchOverlay()
{
    const bool wanted = AnyOverlayOpen();
    if (wanted == _watchingOverlay)
        return;
    _watchingOverlay = wanted;
    if (wanted)
        reshade::register_event<reshade::addon_event::reshade_overlay>(AddonPanel::OverlayFrame);
    else
        reshade::unregister_event<reshade::addon_event::reshade_overlay>(AddonPanel::OverlayFrame);
}

OverlayKey ReadOverlayKey(effect_runtime* runtime)
{
    OverlayKey key;
    char value[64] {};
    size_t size = sizeof(value) - 1;
    if (runtime == nullptr || !reshade::get_config_value(runtime, "INPUT", "KeyOverlay", value, &size))
        return key;
    int parts[4] {};
    const char* at = value;
    for (int i = 0; i < 4 && at < value + size && *at != '\0'; ++i, at += strlen(at) + 1)
        parts[i] = atoi(at);
    key.vk = parts[0];
    key.ctrl = parts[1] != 0;
    key.shift = parts[2] != 0;
    key.alt = parts[3] != 0;
    key.modified = parts[1] != 0 || parts[2] != 0 || parts[3] != 0;
    return key;
}

// The menu key is also ReShade's overlay key (without modifiers): ReShade acts on the press, so the menu leaves the key to it
// and one press never does both.
bool KeyIsReShades(effect_runtime* runtime, int key)
{
    const OverlayKey overlay = ReadOverlayKey(runtime);
    return !overlay.modified && overlay.vk == key;
}

// The menu key went down as ReShade's key with its modifier: ReShade acts on this press, so the whole press is ReShade's,
// whatever is still held at the release. The test is ReShade's own (input::is_key_pressed).
bool PressIsReShades(effect_runtime* runtime, int key)
{
    const OverlayKey overlay = ReadOverlayKey(runtime);
    if (!overlay.modified || overlay.vk != key)
        return false;
    char value[8] {};
    size_t size = sizeof(value) - 1;
    const bool force = !reshade::get_config_value(runtime, "INPUT", "ForceShortcutModifiers", value, &size) || atoi(value) != 0;
    const auto matches = [&](bool wanted, int vk)
    {
        const bool down = runtime->is_key_down(vk);
        return force ? wanted == down : !wanted || down;
    };
    return matches(overlay.ctrl, VK_CONTROL) && matches(overlay.shift, VK_SHIFT) && matches(overlay.alt, VK_MENU);
}

unsigned ReadInputProcessing(effect_runtime* runtime)
{
    char value[8] {};
    size_t size = sizeof(value) - 1;
    return reshade::get_config_value(runtime, "INPUT", "InputProcessing", value, &size) ? static_cast<unsigned>(atoi(value))
                                                                                        : 2u;
}

std::string KeyName(int vk)
{
    if (vk >= VK_F1 && vk <= VK_F12)
        return "F" + std::to_string(vk - VK_F1 + 1);
    switch (vk)
    {
    case VK_INSERT: return "Insert";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    case VK_DELETE: return "Delete";
    case VK_PRIOR: return "Page Up";
    case VK_NEXT: return "Page Down";
    default: break;
    }
    char name[32] {};
    if (vk > 0 && GetKeyNameTextA(static_cast<LONG>(MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_VSC) << 16), name,
                                  sizeof(name)) > 0)
        return name;
    return vk > 0 ? "key " + std::to_string(vk) : "none";
}

bool Open(effect_runtime* runtime, const char* source)
{
    if (const char* reason = AddonMenu::Unavailable(runtime))
    {
        _log("event=addon_menu state=unavailable source=%s reason=%s", source, reason);
        return false;
    }
    _used = true;
    const bool replaced = AnyOverlayOpen();
    if (replaced && !NotExclusive() && !CloseReShadeOverlay())
    {
        _log("event=addon_menu state=unavailable source=%s reason=reshade_overlay_stays_open", source);
        return false;
    }
    const HWND window = static_cast<HWND>(runtime->get_hwnd());
    // The menu asks for the GPU, which needs the proxies; before the first DLSS call nothing else has set them up.
    AddonCoreInit::InitProxies();
    MenuCommon::AddonInit(window);
    _waitRelease = false;
    for (int button = 0; button < 5; ++button)
        _waitRelease = _waitRelease || runtime->is_mouse_button_down(button);
    _focused = true;
    _conflictTried = false;
    _overlayKey = ReadOverlayKey(runtime);
    _inputProcessing = ReadInputProcessing(runtime);
    MenuCommon::AddonSetVisible(true);
    _owner = runtime;
    _window = window;
    _visible = true;
    _frames = _stateChanges = 0;
    _drawMaxUs = 0;
    _restartHint = _errorLogged = false;
    _saveNotice.clear();
    _inputAge = 1000;
    _format = DXGI_FORMAT_UNKNOWN;
    _lastDraw = GetTickCount64();
    _lastTime = {};
    memset(_keys, 0, sizeof(_keys));
    memset(_buttons, 0, sizeof(_buttons));
    _log("event=addon_menu state=open source=%s replaced=%s runtime=%p window=%p", source, replaced ? "reshade_overlay" : "none",
         static_cast<void*>(runtime), static_cast<void*>(window));
    if (_inputProcessing != 2)
        _log("event=addon_menu state=input_processing value=%u note=game_may_get_input", _inputProcessing);
    return true;
}

// Declared test mode menu_mouse. The harness cannot move the cursor, and ReShade takes the pointer position from the real
// cursor (MSG::pt), not from a posted message: the position alone comes from menu-mouse.txt beside the program ("x y",
// client pixels). Buttons and wheel come through ReShade as always.
bool TestMouse()
{
    static const bool value = AddonUpscaler::TestInject("menu_mouse");
    return value;
}

bool TestMousePosition(float& x, float& y)
{
    static const std::wstring path = []
    {
        wchar_t exe[1024] {};
        GetModuleFileNameW(nullptr, exe, _countof(exe));
        const std::wstring full(exe);
        return full.substr(0, full.find_last_of(L'\\') + 1) + L"menu-mouse.txt";
    }();
    static float lastX = -1.0f, lastY = -1.0f; // kept while the file is being rewritten
    FILE* file = _wfsopen(path.c_str(), L"r", _SH_DENYNO);
    if (file != nullptr)
    {
        float nx = 0, ny = 0;
        if (fscanf_s(file, "%f %f", &nx, &ny) == 2)
        {
            lastX = nx;
            lastY = ny;
        }
        fclose(file);
    }
    x = lastX;
    y = lastY;
    return true;
}

ImGuiKey KeyOf(int vk)
{
    if (vk >= 'A' && vk <= 'Z')
        return static_cast<ImGuiKey>(ImGuiKey_A + (vk - 'A'));
    if (vk >= '0' && vk <= '9')
        return static_cast<ImGuiKey>(ImGuiKey_0 + (vk - '0'));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        return static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (vk - VK_NUMPAD0));
    if (vk >= VK_F1 && vk <= VK_F12)
        return static_cast<ImGuiKey>(ImGuiKey_F1 + (vk - VK_F1));
    switch (vk)
    {
    case VK_TAB: return ImGuiKey_Tab;
    case VK_LEFT: return ImGuiKey_LeftArrow;
    case VK_RIGHT: return ImGuiKey_RightArrow;
    case VK_UP: return ImGuiKey_UpArrow;
    case VK_DOWN: return ImGuiKey_DownArrow;
    case VK_PRIOR: return ImGuiKey_PageUp;
    case VK_NEXT: return ImGuiKey_PageDown;
    case VK_HOME: return ImGuiKey_Home;
    case VK_END: return ImGuiKey_End;
    case VK_INSERT: return ImGuiKey_Insert;
    case VK_DELETE: return ImGuiKey_Delete;
    case VK_BACK: return ImGuiKey_Backspace;
    case VK_SPACE: return ImGuiKey_Space;
    case VK_RETURN: return ImGuiKey_Enter;
    case VK_ESCAPE: return ImGuiKey_Escape;
    case VK_OEM_MINUS: return ImGuiKey_Minus;
    case VK_OEM_PERIOD: return ImGuiKey_Period;
    case VK_OEM_COMMA: return ImGuiKey_Comma;
    case VK_DECIMAL: return ImGuiKey_KeypadDecimal;
    case VK_SUBTRACT: return ImGuiKey_KeypadSubtract;
    default: return ImGuiKey_None;
    }
}

void TypeCharacter(effect_runtime* runtime, int vk, ImGuiIO& io)
{
    if (vk < VK_SPACE || (runtime->is_key_down(VK_CONTROL) && !runtime->is_key_down(VK_MENU)))
        return;
    BYTE keyboard[256] {};
    for (const int modifier : { VK_SHIFT, VK_CONTROL, VK_MENU })
        if (runtime->is_key_down(modifier))
            keyboard[modifier] = 0x80;
    wchar_t text[8] {};
    // 4: the keyboard state of the thread (dead keys) is left as it is.
    const int count = ToUnicode(static_cast<UINT>(vk), MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC), keyboard, text,
                                static_cast<int>(_countof(text)), 4);
    for (int i = 0; i < count; ++i)
        if (text[i] >= 32 && text[i] != 127)
            io.AddInputCharacterUTF16(static_cast<ImWchar16>(text[i]));
}

// Hands this frame's input of the runtime to ImGui. scale = back buffer pixels per client pixel.
void FeedInput(effect_runtime* runtime, ImGuiIO& io, float scaleX, float scaleY)
{
    uint32_t x = 0, y = 0;
    int16_t wheel = 0;
    runtime->get_mouse_cursor_position(&x, &y, &wheel);
    // E1.14f1: with NativeSR the menu is drawn at the game's size and shown scaled (black bars included).
    const auto toBuffer = [&](float& atX, float& atY)
    {
        if (!AddonNativeSR::MapClientToGame(_window, atX, atY))
        {
            atX *= scaleX;
            atY *= scaleY;
        }
    };
    float px = static_cast<float>(static_cast<int32_t>(x));
    float py = static_cast<float>(static_cast<int32_t>(y));
    toBuffer(px, py);
    if (TestMouse())
    {
        float testX = 0, testY = 0;
        TestMousePosition(testX, testY);
        toBuffer(testX, testY);
        if (runtime->is_mouse_button_pressed(0))
            _log("event=addon_menu state=mouse_test reshade=%.0f,%.0f used=%.0f,%.0f", px, py, testX, testY);
        px = testX;
        py = testY;
    }
    io.AddMousePosEvent(px, py); // hovering follows the pointer without focus too; nothing can be done with it

    // Without focus the menu takes no input. What is held then is only noted, so a key or button released elsewhere is not
    // pressed again when the window comes back.
    // Declared test mode (the harness posts keys and never takes the focus).
    static const bool assumeFocus = AddonUpscaler::TestInject("menu_assume_focus");
    const bool focused = assumeFocus || GetForegroundWindow() == GetAncestor(_window, GA_ROOT);
    if (focused != _focused)
    {
        _focused = focused;
        io.AddFocusEvent(focused);
        if (!focused)
            MenuCommon::AddonCancelCapture("cancelled reason=focus_lost");
    }
    if (!focused)
    {
        for (int button = 0; button < 5; ++button)
            _buttons[button] = runtime->is_mouse_button_down(button);
        for (int vk = VK_BACK; vk < 256; ++vk)
            _keys[vk] = runtime->is_key_down(vk);
        return;
    }

    if (wheel != 0)
    {
        io.AddMouseWheelEvent(0.0f, static_cast<float>(wheel));
        _inputAge = 0;
    }

    for (int button = 0; button < 5; ++button)
    {
        const bool down = runtime->is_mouse_button_down(button);
        if (down != _buttons[button] || runtime->is_mouse_button_released(button))
            _inputAge = 0;
        if (down != _buttons[button])
            io.AddMouseButtonEvent(button, down);
        else if (!down && runtime->is_mouse_button_released(button)) // pressed and released within one frame
        {
            io.AddMouseButtonEvent(button, true);
            io.AddMouseButtonEvent(button, false);
        }
        _buttons[button] = down;
    }

    io.AddKeyEvent(ImGuiMod_Ctrl, runtime->is_key_down(VK_CONTROL));
    io.AddKeyEvent(ImGuiMod_Shift, runtime->is_key_down(VK_SHIFT));
    io.AddKeyEvent(ImGuiMod_Alt, runtime->is_key_down(VK_MENU));
    for (int vk = VK_BACK; vk < 256; ++vk)
    {
        const bool down = runtime->is_key_down(vk);
        const bool released = runtime->is_key_released(vk);
        const bool tapped = !down && !_keys[vk] && released;
        const ImGuiKey key = KeyOf(vk);
        if (down != _keys[vk] && key != ImGuiKey_None)
            io.AddKeyEvent(key, down);
        if ((down && !_keys[vk]) || tapped)
        {
            if (tapped && key != ImGuiKey_None)
            {
                io.AddKeyEvent(key, true);
                io.AddKeyEvent(key, false);
            }
            TypeCharacter(runtime, vk, io);
        }
        if (released)
            MenuCommon::AddonKeyReleased(vk); // the keybind capture of the menu
        // The menu key only opens and closes the menu, it cannot change a setting.
        if ((released || down != _keys[vk]) && vk != Config::Instance()->ShortcutKey.value_or_default())
            _inputAge = 0;
        _keys[vk] = down;
    }
}

DXGI_FORMAT ViewFormat(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_B8G8R8X8_TYPELESS:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
    case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

bool CreateGpu(ID3D11Device* device)
{
    _device = device;
    device->GetImmediateContext(&_context);
    if (FAILED(_context.As(&_context1)) || !AddonD3D11State::CreateContextState(device, &_state))
        return false;
    _backend = ImGui_ImplDX11_Init(device, _context.Get());
    return _backend;
}

// Declared test modes, for the harness: it has no focus and cannot click. menu_tour shows one tab after another;
// menu_keybind starts the choice of the menu key and then leaves its tab.
void RunTestModes()
{
    static const bool tour = AddonUpscaler::TestInject("menu_tour");
    static const bool keybind = AddonUpscaler::TestInject("menu_keybind");
    if (_toured || (!tour && !keybind))
        return;
    ++_testFrame;
    if (keybind)
    {
        if (_testFrame == 1)
            MenuCommon::AddonRequestTab("Menu");
        else if (_testFrame == 20)
            MenuCommon::AddonRequestCapture();
        else if (_testFrame == 120)
        {
            MenuCommon::AddonRequestTab("Upscaling");
            _toured = true;
            _log("event=addon_menu state=tour tab=Upscaling");
        }
        return;
    }
    // Quirks is left out: it is hidden while there are none to show.
    static constexpr const char* tabs[] = { "Custom",        "Upscaling", "Frame Gen", "Latency", "Textures",
                                            "Compatibility", "Menu",      "Status" };
    const size_t index = static_cast<size_t>(_testFrame / 30);
    if (_testFrame % 30 == 0 && index <= std::size(tabs))
    {
        if (index > 0) // what was on screen for the last 30 frames
            _log("event=addon_menu state=tour tab=%s", MenuCommon::AddonShownTab());
        if (index < std::size(tabs))
            MenuCommon::AddonRequestTab(tabs[index]);
        else
            _toured = true;
    }
}

// Colours of the menu follow what the back buffer holds. menu_common reads these from State.
void SetColorSpace(effect_runtime* runtime, DXGI_FORMAT format)
{
    State& state = State::Instance();
    OutputColorSpace output {};
    const reshade::api::color_space space = ColorSpaceOf(runtime);
    if (format == DXGI_FORMAT_R16G16B16A16_FLOAT)
    {
        output.transfer = ColorTransfer::Linear;
        output.primaries = ColorPrimaries::Rec709;
        output.valid = true;
    }
    else if (space == reshade::api::color_space::hdr10_pq)
    {
        output.transfer = ColorTransfer::PQ;
        output.primaries = ColorPrimaries::Rec2020;
        output.valid = true;
    }
    output.model = ColorModel::RGB;
    state.outputColorSpace = output;
    state.menuTargetSrgb = false;
}

const char* Draw(effect_runtime* runtime)
{
    ID3D11Device* device = reinterpret_cast<ID3D11Device*>(runtime->get_device()->get_native());
    if (_device.Get() != device)
    {
        ReleaseGpu();
        if (!CreateGpu(device))
            return "device_objects";
    }
    else if (!_backend && !CreateGpu(device))
        return "device_objects";

    const reshade::api::resource handle = runtime->get_current_back_buffer();
    ID3D11Resource* resource = reinterpret_cast<ID3D11Resource*>(handle.handle);
    ComPtr<ID3D11Texture2D> backBuffer;
    if (resource == nullptr || FAILED(resource->QueryInterface(IID_PPV_ARGS(&backBuffer))))
        return "no_back_buffer";
    D3D11_TEXTURE2D_DESC desc {};
    backBuffer->GetDesc(&desc);
    const DXGI_FORMAT viewFormat = ViewFormat(desc.Format);
    if (viewFormat == DXGI_FORMAT_UNKNOWN)
        return "format_not_supported";

    D3D11_RENDER_TARGET_VIEW_DESC view {};
    view.Format = viewFormat;
    view.ViewDimension = desc.SampleDesc.Count > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11RenderTargetView> target;
    bool copy = false;
    if (FAILED(device->CreateRenderTargetView(backBuffer.Get(), &view, &target)))
    {
        // A typed sRGB buffer takes no linear view: draw into our own copy of it.
        D3D11_TEXTURE2D_DESC own = desc;
        own.Format = viewFormat;
        own.BindFlags = D3D11_BIND_RENDER_TARGET;
        own.MiscFlags = 0;
        own.CPUAccessFlags = 0;
        own.Usage = D3D11_USAGE_DEFAULT;
        D3D11_TEXTURE2D_DESC current {};
        if (_intermediate)
            _intermediate->GetDesc(&current);
        if (!_intermediate || current.Width != own.Width || current.Height != own.Height || current.Format != own.Format ||
            current.SampleDesc.Count != own.SampleDesc.Count)
        {
            _intermediate.Reset();
            if (FAILED(device->CreateTexture2D(&own, nullptr, &_intermediate)))
                return "intermediate_texture";
        }
        if (FAILED(device->CreateRenderTargetView(_intermediate.Get(), &view, &target)))
            return "render_target_view";
        copy = true;
    }
    if (desc.Format != _format || desc.SampleDesc.Count != _samples || desc.Width != _width || desc.Height != _height)
    {
        _format = desc.Format;
        _samples = desc.SampleDesc.Count;
        _width = desc.Width;
        _height = desc.Height;
        _log("event=addon_menu state=target width=%u height=%u format=%u samples=%u copy=%u color_space=%u", _width, _height,
             static_cast<unsigned>(_format), _samples, copy ? 1u : 0u, static_cast<unsigned>(ColorSpaceOf(runtime)));
    }

    ImGuiIO& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = ImVec2(static_cast<float>(desc.Width), static_cast<float>(desc.Height));
    const auto now = std::chrono::steady_clock::now();
    const float seconds = std::chrono::duration<float>(now - _lastTime).count();
    io.DeltaTime = _lastTime.time_since_epoch().count() == 0 || seconds <= 0.0f || seconds > 0.25f ? 1.0f / 60.0f : seconds;
    _lastTime = now;
    RECT client {};
    GetClientRect(_window, &client);
    FeedInput(runtime, io, client.right > 0 ? static_cast<float>(desc.Width) / client.right : 1.0f,
              client.bottom > 0 ? static_cast<float>(desc.Height) / client.bottom : 1.0f);
    CURSORINFO cursor { sizeof(cursor) };
    // Our own cursor only when the system shows none (a game that hides it).
    io.MouseDrawCursor = !(GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING) != 0 && cursor.hCursor != nullptr);
    SetColorSpace(runtime, viewFormat);

    // Declared test modes: compare the game's D3D11 state around the menu; no_restore is the negative control.
    static const bool check = AddonUpscaler::TestInject("menu_state_check");
    static const bool noRestore = AddonUpscaler::TestInject("menu_no_restore");
    AddonD3D11State::Fingerprint before;
    if (check)
        before = AddonD3D11State::Capture(_context1.Get());
    {
        std::unique_ptr<AddonD3D11State::Scope> scope;
        if (!noRestore)
            scope = std::make_unique<AddonD3D11State::Scope>(_context1.Get(), _state.Get());
        if (copy)
            _context->CopyResource(_intermediate.Get(), backBuffer.Get());
        _context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        ImGui_ImplDX11_NewFrame();
        bool drawn = false;
        const auto started = std::chrono::steady_clock::now();
        const bool asked = AddonUpscaleEval::RunWithMenuFeature(
            [](void* out) {
                // What the settings hold before and after a draw that follows input: that is what the user changed. The
                // first two frames are left out, the menu fills in defaults and detects the GPU there.
                const bool interaction = _frames >= 2 && (_inputAge < 8 || ImGui::IsAnyItemActive());
                Config::AddonIniMap before;
                if (interaction)
                    before = Config::Instance()->AddonIniValues();
                if (MenuCommon::RenderMenu())
                {
                    MenuCommon::AddonEndFrame();
                    ImGui::Render();
                    *static_cast<bool*>(out) = true;
                }
                if (_testChange) // what a click on a checkbox of the menu does
                {
                    _testChange = false;
                    Config* config = Config::Instance();
                    config->OverrideSharpness = !config->OverrideSharpness.value_or_default();
                }
                if (interaction)
                    for (const auto& [name, value] : Config::Instance()->AddonIniValues())
                        if (before[name] != value)
                        {
                            const auto entry = _changed.try_emplace(name, before[name], value).first;
                            entry->second.second = value;
                        }
            },
            &drawn);
        ++_inputAge;
        _drawMaxUs = std::max<long long>(
            _drawMaxUs,
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count());
        if (asked && !_restartHint)
        {
            _restartHint = true;
            _log("event=addon_menu state=setting_deferred reason=backend_change_requested applies=next_start");
        }
        if (drawn)
        {
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            if (copy)
                _context->CopyResource(backBuffer.Get(), _intermediate.Get());
            ++_frames;
        }
    }
    LogCaptureEvent();
    RunTestModes();
    if (check)
    {
        const std::string difference = AddonD3D11State::Diff(before, AddonD3D11State::Capture(_context1.Get()));
        if (difference != "none" && _stateChanges++ == 0)
            _log("event=addon_menu state=d3d11_state_changed groups=%s", difference.c_str());
    }
    return nullptr;
}

// An exception left ImGui between NewFrame and Render: the context is destroyed with the objects, the menu stays off.
void Abandon(const char* what)
{
    _broken = true;
    _visible = false;
    _log("event=addon_menu state=error reason=exception what=%s", what);
    ReleaseGpu();
    MenuCommon::Shutdown();
    _log("event=addon_menu state=closed reason=exception frames=%llu state_changes=%llu draw_us_max=%lld", _frames,
         _stateChanges, _drawMaxUs);
}

void OnReShadePresent(effect_runtime* runtime)
{
    if (_broken || !AddonCoreInit::IsActive())
    {
        if (_requested == runtime)
            _requested = nullptr;
        return;
    }
    try
    {
        const ULONGLONG now = GetTickCount64();
        if (Config::Instance()->MagnifierEnabled.value_or_default())
        {
            uint32_t x = 0, y = 0;
            runtime->get_mouse_cursor_position(&x, &y);
            RECT client {};
            if (GetClientRect(static_cast<HWND>(runtime->get_hwnd()), &client) && client.right > 0 && client.bottom > 0)
            {
                _mouseX = static_cast<float>(static_cast<int32_t>(x)) / client.right;
                _mouseY = static_cast<float>(static_cast<int32_t>(y)) / client.bottom;
            }
        }

        if (_requested == runtime)
        {
            _requested = nullptr;
            if (!Visible())
                Open(runtime, "button");
        }

        // Declared test modes, for the harness, on keys no keyboard of this PC has: menu_save = F13 changes an option of
        // the open menu, F14 presses Save Settings; fg_live = F17 asks frame generation for x4, F18 for x2.
        static const bool saveKeys = AddonUpscaler::TestInject("menu_save");
        static const bool liveKeys = AddonUpscaler::TestInject("fg_live");
        if (saveKeys && Visible() && runtime == _owner)
        {
            _testChange = _testChange || runtime->is_key_released(VK_F13);
            _testSave = _testSave || runtime->is_key_released(VK_F14);
        }
        if (liveKeys && (runtime->is_key_released(VK_F17) || runtime->is_key_released(VK_F18)))
            AddonFrameGen::TestSetFrames(runtime->is_key_released(VK_F17) ? 3 : 1);

        WatchOverlay();
        const int key = Config::Instance()->ShortcutKey.value_or_default();
        if (key > 0 && key < 256)
        {
            if (runtime->is_key_pressed(key))
                _pressIsReShades = PressIsReShades(runtime, key);
            else if (!runtime->is_key_down(key) && !runtime->is_key_released(key))
                _pressIsReShades = false;
        }
        if (key > 0 && key < 256 && runtime->is_key_released(key) && !_pressIsReShades && now - _lastToggle >= kDebounceMs &&
            !MenuCommon::AddonCapturingKey())
        {
            if (KeyIsReShades(runtime, key))
            {
                if (!_keyConflictLogged)
                {
                    _keyConflictLogged = true;
                    _used = true;
                    _log("event=addon_menu state=unavailable source=key reason=shortcut_is_reshade_overlay_key");
                }
            }
            else if (Visible() && (runtime == _owner || _owner == nullptr || now - _lastDraw > kOwnerStaleMs))
            {
                // Typing in a text box of the menu: the key belongs to the box.
                if (!ImGui::GetIO().WantTextInput)
                {
                    _lastToggle = now;
                    const bool here = runtime == _owner;
                    Close("key");
                    if (!here && _owner != nullptr && static_cast<HWND>(runtime->get_hwnd()) != _window)
                        Open(runtime, "key"); // the other window stopped presenting
                }
            }
            // Replaces ReShade's overlay, unless a text box of it is being typed in.
            else if (!Visible() && !(AnyOverlayOpen() && AddonPanel::Typing()))
            {
                // A runtime that cannot show the menu must not hold back the one that can.
                if (Open(runtime, "key"))
                    _lastToggle = now;
            }
        }

        if (Visible() && AnyOverlayOpen()) // never both; the open_overlay event should have closed this menu
        {
            _log("event=addon_menu state=both_open");
            Close("reshade_overlay");
        }
        if (!Visible())
            return;
        if (_owner == nullptr) // destroyed by a resize, or for good
        {
            if (static_cast<HWND>(runtime->get_hwnd()) == _window)
                _owner = runtime;
            else if (now - _lastDraw > kOwnerStaleMs)
                Close("runtime_lost");
        }
        if (!Visible() || runtime != _owner)
            return;
        if (runtime->get_device()->get_api() != reshade::api::device_api::d3d11)
            return Close("not_d3d11");
        _lastDraw = now;
        _overlayKey = ReadOverlayKey(runtime);
        bool held = false;
        for (int button = 0; button < 5 && _waitRelease; ++button)
            held = held || runtime->is_mouse_button_down(button);
        _waitRelease = held;
        if (!_waitRelease)
            runtime->block_input_next_frame();
        if (const char* error = Draw(runtime))
        {
            _log("event=addon_menu state=error reason=%s", error);
            Close("error");
        }
        else if (!MenuCommon::IsVisible())
        {
            _visible = false;
            MenuCommon::AddonSetVisible(false);
            LogCaptureEvent();
            _lastToggle = now;
            _log("event=addon_menu state=closed reason=close_button frames=%llu state_changes=%llu draw_us_max=%lld", _frames,
                 _stateChanges, _drawMaxUs);
        }
    }
    catch (const std::exception& error)
    {
        Abandon(error.what());
    }
    catch (...)
    {
        Abandon("unknown");
    }
}

void OnDestroyRuntime(effect_runtime* runtime)
{
    // Also sent on every resize, where ReShade keeps its overlay open: remembered until the runtime comes back.
    for (effect_runtime*& open : _overlayOpen)
        if (open == runtime)
        {
            open = nullptr;
            for (KeptOverlay& kept : _overlayKept)
                if (kept.runtime == nullptr || kept.runtime == runtime)
                {
                    kept = { runtime, runtime->get_native() };
                    break;
                }
        }
    if (_requested == runtime)
        _requested = nullptr;
    if (_owner == runtime)
    {
        // Also sent on every resize: every reference to the device and its back buffers goes now.
        ReleaseGpu();
        _owner = nullptr;
    }
}

void OnInitRuntime(effect_runtime* runtime)
{
    for (KeptOverlay& kept : _overlayKept)
        if (kept.runtime == runtime && kept.swapchain == runtime->get_native())
        {
            kept = {};
            for (effect_runtime*& entry : _overlayOpen)
                if (entry == nullptr)
                {
                    entry = runtime;
                    break;
                }
            if (Visible() && !NotExclusive())
                Close("reshade_overlay");
            if (_used)
                _log("event=addon_menu state=overlay_kept_over_reset menu=%u", Visible() ? 1u : 0u);
        }
}

bool OnOpenOverlay(effect_runtime* runtime, bool open, reshade::api::input_source source)
{
    // ReShade's key pressed while a text box of the menu is typed in, or while the menu key is being chosen: the key belongs
    // to the menu, so ReShade's overlay is told not to open.
    if (open && Visible() && !NotExclusive() && source != reshade::api::input_source::gamepad &&
        runtime->is_key_pressed(_overlayKey.vk) && (MenuCommon::AddonCapturingKey() || ImGui::GetIO().WantTextInput))
    {
        _conflictTried = MenuCommon::AddonCapturingKey() && !_overlayKey.modified;
        _log("event=addon_menu state=reshade_key_kept_by_menu reason=%s",
             MenuCommon::AddonCapturingKey() ? "choosing_key" : "text_box");
        return true;
    }

    for (effect_runtime*& entry : _overlayOpen)
        if (entry == runtime)
            entry = nullptr;
    for (KeptOverlay& kept : _overlayKept)
        if (kept.runtime == runtime)
            kept = {};
    if (open)
    {
        for (effect_runtime*& entry : _overlayOpen)
            if (entry == nullptr)
            {
                entry = runtime;
                break;
            }
        // Only one panel at a time, whatever opened ReShade's (its key, a gamepad, another add-on).
        if (Visible() && !NotExclusive())
            Close("reshade_overlay");
    }
    if (_used)
        _log("event=addon_menu state=reshade_overlay open=%u menu=%u", open ? 1u : 0u, Visible() ? 1u : 0u);
    return false;
}
} // namespace

namespace AddonMenu
{
void Initialize(LogFn log)
{
    _log = log;
    reshade::register_event<reshade::addon_event::reshade_present>(OnReShadePresent);
    reshade::register_event<reshade::addon_event::init_swapchain>(OnInitSwapchain);
    reshade::register_event<reshade::addon_event::destroy_swapchain>(OnDestroySwapchain);
    reshade::register_event<reshade::addon_event::destroy_effect_runtime>(OnDestroyRuntime);
    reshade::register_event<reshade::addon_event::init_effect_runtime>(OnInitRuntime);
    reshade::register_event<reshade::addon_event::reshade_open_overlay>(OnOpenOverlay);
    _registered = true;
}

void Shutdown()
{
    if (!_registered)
        return;
    _registered = false;
    if (_watchingOverlay)
        reshade::unregister_event<reshade::addon_event::reshade_overlay>(AddonPanel::OverlayFrame);
    _watchingOverlay = false;
    reshade::unregister_event<reshade::addon_event::reshade_open_overlay>(OnOpenOverlay);
    reshade::unregister_event<reshade::addon_event::init_effect_runtime>(OnInitRuntime);
    reshade::unregister_event<reshade::addon_event::destroy_effect_runtime>(OnDestroyRuntime);
    reshade::unregister_event<reshade::addon_event::destroy_swapchain>(OnDestroySwapchain);
    reshade::unregister_event<reshade::addon_event::init_swapchain>(OnInitSwapchain);
    reshade::unregister_event<reshade::addon_event::reshade_present>(OnReShadePresent);
    Close("shutdown");
    ReleaseGpu();
    MenuCommon::Shutdown();
}

void AbandonAtExit()
{
    _backend = false;
    (void) _intermediate.Detach();
    (void) _state.Detach();
    (void) _context1.Detach();
    (void) _context.Detach();
    (void) _device.Detach();
}

const char* Unavailable(reshade::api::effect_runtime* runtime)
{
    if (!AddonCoreInit::IsActive())
        return "addon_not_started";
    if (_broken)
        return "menu_failed_earlier";
    if (runtime == nullptr || runtime->get_device()->get_api() != reshade::api::device_api::d3d11)
        return "needs_direct3d11";
    return nullptr;
}

void RequestOpen(reshade::api::effect_runtime* runtime) { _requested = runtime; }

std::string KeyHint(reshade::api::effect_runtime* runtime)
{
    const OverlayKey overlay = ReadOverlayKey(runtime);
    const int shortcut = AddonCoreInit::IsActive() ? Config::Instance()->ShortcutKey.value_or_default() : 0;
    const std::string reshadeName = (overlay.modified ? "modifier + " : "") + KeyName(overlay.vk);
    if (!AddonCoreInit::IsActive()) // the menu cannot open at all
        return reshadeName + ": ReShade";
    if (shortcut <= 0 || (!overlay.modified && shortcut == overlay.vk))
        return "OptiScaler: its button | " + reshadeName + ": ReShade";
    return KeyName(shortcut) + ": OptiScaler | " + reshadeName + ": ReShade";
}

bool IsReShadeKey(int vk) { return !_overlayKey.modified && vk == _overlayKey.vk; }

void DrawKeyHint()
{
    ImGui::SameLine();
    if (!_saveNotice.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.3f, 1.0f), "%s", _saveNotice.c_str());
    else if (_inputProcessing != 2)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.2f, 1.0f), "ReShade setting: game gets input");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("ReShade > Settings > Input processing is not \"Block all input when overlay is visible\":\n"
                              "the game may also get your keys and clicks while this menu is open.");
    }
    else
        ImGui::TextDisabled("%s", KeyHint(_owner).c_str());
}

void TestRect(const char* name)
{
    if (!TestMouse())
        return;
    static std::map<std::string, std::string> last;
    const ImVec2 from = ImGui::GetItemRectMin(), to = ImGui::GetItemRectMax();
    char value[96] {};
    sprintf_s(value, "rect=%.0f,%.0f,%.0f,%.0f visible=%u", from.x, from.y, to.x, to.y, ImGui::IsItemVisible() ? 1u : 0u);
    if (last[name] != value)
    {
        last[name] = value;
        _log("event=addon_menu state=widget name=%s %s", name, value);
    }
}

void TestScroll()
{
    if (!TestMouse())
        return;
    static std::string last;
    char value[48] {};
    sprintf_s(value, "y=%.0f max=%.0f", ImGui::GetScrollY(), ImGui::GetScrollMaxY());
    if (last != value)
    {
        last = value;
        _log("event=addon_menu state=scroll %s", value);
    }
}

bool TakeTestSave() { return std::exchange(_testSave, false); }

void SaveSettings()
{
    Config::AddonIniMap changes;
    const Config::AddonIniMap now = Config::Instance()->AddonIniValues();
    for (const auto& [name, values] : _changed)
        if (const auto at = now.find(name); at != now.end() && at->second != values.first)
            changes[name] = at->second;
    const unsigned long error = Config::Instance()->AddonSaveIni(changes);
    if (error == 0)
    {
        _saveNotice.clear();
        for (const auto& [name, value] : changes) // the file holds these now
            _changed[name].first = value;
        _log("event=addon_menu state=settings_save result=ok keys=%zu", changes.size());
    }
    else
    {
        _saveNotice = error == ERROR_FILE_READ_ONLY
                          ? "NOT saved: OptiScaler.ini is read-only"
                          : "NOT saved: cannot write (Windows error " + std::to_string(error) + ")";
        _log("event=addon_menu state=settings_save result=failed error=%lu keys=%zu notice=%s", error, changes.size(),
             error == ERROR_FILE_READ_ONLY ? "read_only" : "cannot_write");
    }
}

void DrawKeyConflict(int shortcut)
{
    if (!MenuCommon::AddonCapturingKey())
        _conflictTried = false; // a key was chosen or the choice was cancelled
    const bool set = IsReShadeKey(shortcut);
    if (!set && !_conflictTried)
        return;
    const std::string name = KeyName(_overlayKey.vk);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.2f, 1.0f));
    if (set)
        ImGui::TextWrapped("%s is ReShade's key: it opens ReShade, not this menu. Choose another, or use the button in ReShade.",
                           name.c_str());
    else
        ImGui::TextWrapped("%s is ReShade's key and cannot open this menu. Press another key.", name.c_str());
    ImGui::PopStyleColor();
}

void DrawNotice(const char* text)
{
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

void DrawUpscalerStatus()
{
    const AddonUpscaleEval::Status status = AddonUpscaleEval::GetStatus();
    const AddonUpscaler::BackendRequest& request = AddonUpscaler::Request();
    ImGui::TextWrapped("Add-on: %s, requested %s, running %s %s",
                       status.active ? AddonSettings::ModeName(status.mode) : "evaluation not started", request.name,
                       status.actual.c_str(), status.version.c_str());
    ImGui::TextWrapped("Last error: %s", request.error != nullptr ? request.error : status.lastError.c_str());
}

// E1.14f1: a combo over one stored setting of the add-on; true when it changed.
template <size_t N> static bool DrawNativeCombo(const char* label, const char* key, const wchar_t* environment,
                                                const AddonNativeSR::Choice (&choices)[N])
{
    const std::string stored = AddonSettings::Stored(key);
    const char* preview = choices[0].label;
    for (const auto& choice : choices)
        if (stored == choice.value)
            preview = choice.label;
    if (AddonSettings::FromEnvironment(environment))
    {
        ImGui::TextWrapped("%s is fixed by the environment variable %ls.", label, environment);
        return false;
    }
    bool changed = false;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.6f);
    if (ImGui::BeginCombo(label, preview))
    {
        for (const auto& choice : choices)
            if (ImGui::Selectable(choice.label, preview == choice.label) && preview != choice.label)
            {
                AddonSettings::Store(key, choice.value);
                AddonNativeSR::Reload();
                _log("event=addon_menu_setting key=%s value=%s applies=%s", key, choice.value[0] != '\0' ? choice.value : "default",
                     AddonNativeSR::Started() ? "now" : "next_start");
                changed = true;
            }
        ImGui::EndCombo();
    }
    TestRect(key);
    return changed;
}

void DrawUpscalerChoice()
{
    if (!AddonSettings::HarnessVariablesSet())
    {
        DrawNativeCombo("Upscaler Input", "UpscalerInput", L"OPTISCALER_ADDON_UPSCALER_INPUT", AddonNativeSR::kInputs);
        const AddonNativeSR::Input input = AddonNativeSR::Selected();
        if (input == AddonNativeSR::Input::NativeSR)
        {
            DrawNotice(AddonNativeSR::Status().c_str());
            DrawNativeCombo("Filter", "NativeSRFilter", L"OPTISCALER_ADDON_NATIVESR_FILTER", AddonNativeSR::kFilters);
            DrawNativeCombo("Sharpness", "NativeSRSharpness", L"OPTISCALER_ADDON_NATIVESR_SHARPNESS",
                            AddonNativeSR::kSharpness);
            DrawNativeCombo("Aspect ratio", "NativeSRAspect", L"OPTISCALER_ADDON_NATIVESR_ASPECT", AddonNativeSR::kAspects);
            DrawNativeCombo("Fill the screen", "NativeSRFill", L"OPTISCALER_ADDON_NATIVESR_FILL", AddonNativeSR::kFill);
            DrawNotice("Set a lower resolution in the game. The HUD and this menu are scaled with the picture.");
            return;
        }
        if (AddonNativeSR::Started())
            DrawNotice("NativeSR is off for now: the game's picture is shown as it is.");
        if (input == AddonNativeSR::Input::Game)
            DrawNotice("Please select DLSS as upscaler from game options and load a save game to enable Opti settings.");
        else if (AddonUpscaleEval::GetStatus().actual == "none")
            DrawNotice("No upscaler in this game? Select \"NativeSR (generated by OptiScaler)\" as Upscaler Input.");
    }
    const std::string stored = AddonSettings::Stored("Upscaler");
    const char* preview = stored.c_str();
    for (const auto& choice : AddonSettings::kUpscalers)
        if (stored == choice.value)
            preview = choice.label;

    if (AddonSettings::HarnessVariablesSet() || AddonSettings::FromEnvironment(L"OPTISCALER_ADDON_UPSCALER"))
    {
        DrawNotice("The upscaler is fixed by an environment variable.");
        return;
    }
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.6f);
    if (ImGui::BeginCombo("Upscaler##addon", preview))
    {
        for (const auto& choice : AddonSettings::kUpscalers)
            if (ImGui::Selectable(choice.label, stored == choice.value) && stored != choice.value)
            {
                AddonSettings::Store("Upscaler", choice.value);
                _log("event=addon_menu_setting key=Upscaler value=%s applies=next_start",
                     choice.value[0] != '\0' ? choice.value : "default");
            }
        ImGui::EndCombo();
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("Applies the next time the game starts. Running now: %s",
                       AddonUpscaleEval::GetStatus().actual.c_str());
    ImGui::PopStyleColor();
}

void DrawRestartHint()
{
    if (_restartHint) // on the line of the buttons: the menu's footer has a fixed height
    {
        ImGui::SameLine();
        ImGui::TextUnformatted("Save + restart to apply");
    }
}

POINT MousePosition(float width, float height)
{
    return POINT { static_cast<long>(_mouseX.load() * width), static_cast<long>(_mouseY.load() * height) };
}
} // namespace AddonMenu
#endif
