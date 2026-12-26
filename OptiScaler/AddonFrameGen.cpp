#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonFrameGen.h"
#include "AddonCoreInit.h"
#include "AddonNgxRedirect.h"
#include "AddonSettings.h"
#include "AddonSwapchainHook.h"
#include "AddonUpscaler.h"

#include "Config.h"
#include "State.h"
#include "Util.h"

#include <d3d11.h>
#include <dxgi1_6.h>
#include <filesystem>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>

#include <hooks/Amdxc64_Hooks.h>
#include <hooks/DxgiFactory_Hooks.h>
#include <hooks/FG_Hooks.h>
#include <framegen/dlssg/DLSSG_Dx12.h>
#include <framegen/nvngx/Nvngx_FG.h>
#include <inputs/FG/Upscaler_Inputs_Dx11wDx12.h>
#include <proxies/Streamline_Proxy.h>
#include <proxies/D3D12_Proxy.h>
#include <proxies/Dxgi_Proxy.h>
#include <proxies/FfxApi_Proxy.h>
#include <proxies/Kernel32_Proxy.h>
#include <proxies/KernelBase_Proxy.h>
#include <proxies/Ntdll_Proxy.h>
#include <proxies/NVNGX_Proxy.h>
#include <with_dx12/dx11_with_dx12_sc.h>
#include <with_dx12/with_dx12.h>

namespace
{
using AddonSwapchainHook::HiddenWindow;
using AddonSwapchainHook::Install;
using AddonSwapchainHook::kSlotCreateSwapChain;
using AddonSwapchainHook::kSlotCreateSwapChainForHwnd;
using AddonSwapchainHook::Restore;

using CreateSwapChainFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using CreateSwapChainForHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                             const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*,
                                                             IDXGISwapChain1**);

AddonFrameGen::LogFn _log = nullptr;
std::atomic<bool> _requested = false; // read by the hooks, which can outlive a session (another hook chains to them)
FGOutput _output = FGOutput::NoFG;
const char* _outputName = "none";
FGNvngxReplacement _replacement = FGNvngxReplacement::None;
const char* _replacementName = "none";
std::string _customName; // the folder under OptiScaler\custom, for replacement=custom

void** _vtable = nullptr; // the patched factory vtable
CreateSwapChainFn _createSwapChain = nullptr;
CreateSwapChainForHwndFn _createSwapChainForHwnd = nullptr;
// True while our hook is in the slot's chain: patched by us, and either still on top or under another component's hook (which
// then calls it). Such a slot is never patched again: its "original" would lead back to us.
bool _installed10 = false;
bool _installed15 = false;
std::mutex _installMutex;
std::mutex _buildMutex; // one swapchain at a time is checked and built
// Windows that have had a frame generation (flip model) swapchain: DXGI shows nothing of a later blt model one on them.
std::set<HWND> _flipWindows;
std::mutex _flipWindowsMutex;
// Held shared by a present of the frame generation swapchain, exclusive while the upscaler's feature is deleted.
std::shared_mutex _featureLifetime;
thread_local unsigned _readDepth = 0;
std::atomic<uint64_t> _dispatched = 0, _dispatchFailed = 0, _copied = 0, _copyFailed = 0;
std::atomic<int> _offered = 0;       // FSR FG: the most generated frames its library asked for
std::atomic<bool> _maxLogged = false;
std::atomic<bool> _stoppedForNgx = false; // set on the thread that shuts NGX down, read on the render thread
// Identities of the live D3D11 devices (init_device to destroy_device); compared only, no reference held. A program can create
// another device between its game device and its swapchain, so every live one counts.
std::vector<IUnknown*> _devices;
std::mutex _devicesMutex;
bool _configured = false;
bool _pinned = false;
thread_local bool _building = false; // our own and the FG library's factory calls pass through

IUnknown* Identity(IUnknown* object)
{
    IUnknown* identity = nullptr;
    if (object == nullptr || FAILED(object->QueryInterface(IID_PPV_ARGS(&identity))))
        return nullptr;
    identity->Release();
    return identity;
}

bool IsKnownDevice(IUnknown* device)
{
    IUnknown* identity = Identity(device);
    std::lock_guard lock(_devicesMutex);
    return identity != nullptr && std::find(_devices.begin(), _devices.end(), identity) != _devices.end();
}

// A swapchain left without frame generation is said so: for another D3D11 device of which the add-on never heard, too.
bool Eligible(IUnknown* device, const char* other)
{
    if (IsKnownDevice(device))
    {
        if (other == nullptr)
            return true;
    }
    else
    {
        ID3D11Device* d3d11 = nullptr;
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(&d3d11))))
            return false; // a D3D12 command queue or another API: not this add-on's business
        d3d11->Release();
        other = "untracked_device";
    }
    _log("event=addon_fg phase=skip reason=%s", other);
    return false;
}

// Once, at the first swapchain that gets frame generation: what the proxy frontend's DllMain would have set up.
void Configure()
{
    if (_configured)
        return;
    _configured = true;

    AddonCoreInit::InitProxies();
    D3d12Proxy::Init();

    Config* config = Config::Instance();
    wchar_t modulePath[MAX_PATH] {};
    GetModuleFileNameW(dllModule, modulePath, MAX_PATH);
    config->MainDllPath.set_volatile_value((std::filesystem::path(modulePath).parent_path() / L"OptiScaler").wstring());
    config->FGInput.set_volatile_value(FGInput::Upscaler);
    config->FGOutput.set_volatile_value(_output);
    config->FGNvngxReplacement.set_volatile_value(_replacement); // its default is Nukems
    if (_replacement == FGNvngxReplacement::Custom)
        State::Instance().fgNvngxCustom = _customName;
    config->FGEnabled.set_volatile_value(true);
    config->FGHUDFix.set_volatile_value(false);
    config->FGDisableHUDFix.set_volatile_value(true);
    // true = no menu drawn from the upscaler evaluate (that path installs input hooks that outlive the add-on). The
    // overlay path of the FG swapchain is off in MenuOverlayDx::Present.
    config->OverlayMenu.set_volatile_value(true);
    // No input interception and no driver patches: nothing of that belongs to the add-on.
    config->EnableFfxInputs.set_volatile_value(false);
    config->EnableXeSSInputs.set_volatile_value(false);
    FfxApiProxy::skipFsr4Hooks = true;
    Amdxc64Hooks::disabled = true;
}

// XeFG takes the game's depth and motion vector flags when its swapchain is created, which is before the first DLSS evaluate
// tells them. The add-on keeps them in ReShade's configuration for the next start; OptiScaler.ini is only read, and a value
// written there by the user wins. Bit i of the masks = kXeFGFlags[i].
struct XeFGFlag
{
    const char* ini;
    const char* setting;
    CustomOptional<bool> Config::*value;
};
constexpr XeFGFlag kXeFGFlags[] = { { "DepthInverted", "XeFGDepthInverted", &Config::FGXeFGDepthInverted },
                                    { "JitteredMV", "XeFGJitteredMV", &Config::FGXeFGJitteredMV },
                                    { "HighResMV", "XeFGHighResMV", &Config::FGXeFGHighResMV } };
std::atomic<int> _xefgCreated = -1; // what the last XeFG swapchain was created with
std::atomic<int> _xefgUser = 0;     // the keys OptiScaler.ini does not leave on auto

void ApplyXeFGFlags()
{
    Config* config = Config::Instance();
    int created = 0, user = 0;
    for (int i = 0; i < static_cast<int>(std::size(kXeFGFlags)); ++i)
    {
        const auto& flag = kXeFGFlags[i];
        const std::string written = config->GetRawValue("XeFG", flag.ini).value_or("");
        const bool on = _stricmp(written.c_str(), "true") == 0;
        const std::string stored =
            AddonSettings::HarnessVariablesSet() ? std::string() : AddonSettings::Stored(flag.setting);
        if (on || _stricmp(written.c_str(), "false") == 0)
        {
            user |= 1 << i;
            (config->*flag.value).set_volatile_value(on); // the game's value replaced it in memory
        }
        else if (stored == "true" || stored == "false")
            (config->*flag.value).set_volatile_value(stored == "true");
        created |= (config->*flag.value).value_or_default() ? 1 << i : 0;
    }
    _xefgUser = user;
    _xefgCreated = created;
}

// Render thread, after an evaluate of the game image: stores the game's flags when they are not the stored ones, and says once
// per change what XeFG was created with.
void KeepXeFGFlags(IFeature* feature)
{
    if (feature == nullptr || AddonSettings::HarnessVariablesSet())
        return;
    const int game = (feature->DepthInverted() ? 1 : 0) | (feature->JitteredMV() ? 2 : 0) | (feature->LowResMV() ? 0 : 4);
    const int created = _xefgCreated;
    static int seenGame = -1, seenCreated = -1;
    if (game == seenGame && created == seenCreated)
        return;
    seenGame = game;
    seenCreated = created;
    bool differs = false;
    for (int i = 0; i < static_cast<int>(std::size(kXeFGFlags)); ++i)
        differs |= AddonSettings::Stored(kXeFGFlags[i].setting) != (game & 1 << i ? "true" : "false");
    LARGE_INTEGER from {}, to {}, frequency {};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&from);
    if (differs) // into ReShade's cache; it writes its file on its own
        for (int i = 0; i < static_cast<int>(std::size(kXeFGFlags)); ++i)
            AddonSettings::Store(kXeFGFlags[i].setting, game & 1 << i ? "true" : "false");
    QueryPerformanceCounter(&to);
    if (created < 0)
        return; // no XeFG swapchain yet: it will be created with what was just stored
    const int wrong = created ^ game;
    const int user = _xefgUser;
    _log("event=addon_fg phase=xefg_flags created_inverted=%d created_jittered=%d created_highres=%d game_inverted=%d "
         "game_jittered=%d game_highres=%d stored=%u store_us=%lld applies=%s",
         created & 1, created >> 1 & 1, created >> 2 & 1, game & 1, game >> 1 & 1, game >> 2 & 1, differs ? 1u : 0u,
         (to.QuadPart - from.QuadPart) * 1000000 / frequency.QuadPart,
         wrong == 0 ? "same" : (wrong & ~user) != 0 ? "next_start" : "user_ini");
}

void SetState(bool on)
{
    State::Instance().activeFgInput = on ? FGInput::Upscaler : FGInput::NoFG;
    State::Instance().activeFgOutput = on ? _output : FGOutput::NoFG;
    State::Instance().activeFgNvngx = on ? _replacement : FGNvngxReplacement::None;
    if (_replacement == FGNvngxReplacement::Custom)
        State::Instance().activeFgNvngxCustom = on ? _customName : std::string();
}

void Pin()
{
    if (_pinned)
        return;
    // Detours of the FG swapchain and threads of the FG libraries point into this module and can outlive the add-on.
    HMODULE self = nullptr;
    _pinned = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                 reinterpret_cast<LPCWSTR>(&Pin), &self) != FALSE;
    _log("event=addon_fg phase=pinned result=%s", _pinned ? "ok" : "error");
}

// Why this swapchain is left alone, or nullptr.
const char* SkipReason(HWND window, unsigned width, unsigned height, DXGI_USAGE usage, unsigned samples)
{
    if (window == nullptr || !IsWindow(window))
        return "no_window";
    if (width <= 1 || height <= 1)
        return "tiny";
    // A game's window can still be hidden when its swapchain is created (GLFW does that), so being hidden alone says nothing.
    // Helper and test windows are small or (hidden) tool windows. A minimised window has no client area to measure.
    const bool visible = IsWindowVisible(window) != FALSE;
    RECT client {};
    if (!visible && (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0)
        return "hidden_window";
    if (!IsIconic(window) && (!GetClientRect(window, &client) || client.right < 320 || client.bottom < 200))
        return visible ? "small_window" : "hidden_window";
    if ((usage & DXGI_USAGE_RENDER_TARGET_OUTPUT) == 0)
        return "not_render_target";
    if (samples > 1)
        return "msaa";
    return nullptr;
}

bool IsFlipWindow(HWND window)
{
    std::lock_guard lock(_flipWindowsMutex);
    return _flipWindows.contains(window);
}

// A blt model swapchain asked for a window that had a frame generation one is made flip model: true when the description was
// changed. Where flip model cannot take it (MSAA, sRGB formats) it stays and the log says the window may show nothing.
bool MakeFlipFallback(HWND window, DXGI_SWAP_EFFECT& effect, UINT& buffers, UINT& flags, DXGI_FORMAT format, UINT samples)
{
    if (effect != DXGI_SWAP_EFFECT_DISCARD && effect != DXGI_SWAP_EFFECT_SEQUENTIAL)
        return false;
    if (window == nullptr || !IsFlipWindow(window))
        return false;
    const bool flipFormat = format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_B8G8R8A8_UNORM ||
                            format == DXGI_FORMAT_R10G10B10A2_UNORM || format == DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (samples > 1 || !flipFormat)
    {
        _log("event=addon_fg phase=fallback result=blt_may_not_show reason=%s format=%u",
             samples > 1 ? "msaa" : "format", static_cast<unsigned>(format));
        return false;
    }
    effect = effect == DXGI_SWAP_EFFECT_DISCARD ? DXGI_SWAP_EFFECT_FLIP_DISCARD : DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    buffers = buffers < 2 ? 2 : buffers;
    flags &= ~DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
    _log("event=addon_fg phase=fallback result=flip_model reason=window_had_fg");
    return true;
}

// Test only (OPTISCALER_ADDON_TEST_INJECT): makes the named step of the creation fail.
bool Fails(const char* step) { return AddonUpscaler::TestInject((std::string("fg_fail_") + step).c_str()); }

// The frame generation swapchain exists but the application will not get it: take down what FGHooks::CreateSwapChain set up, in
// the order of Dx11wDx12SC::Release, so that the window is free for the normal swapchain.
void Rollback(IDXGISwapChain*& fg, IDXGISwapChain4*& fg4, HWND window)
{
    State& state = State::Instance();
    FGHooks::ClearDx12InteropPresentSC(fg);
    state.currentFGSwapchain = nullptr;
    state.currentSwapchain = nullptr;
    state.currentWrappedSwapchain = nullptr;
    state.currentRealSwapchain = nullptr;
    state.currentD3D11Device = nullptr;
    // Our references first (xefgSwapChainDestroy fails while one is alive).
    if (fg4 != nullptr)
        fg4->Release();
    fg->Release();
    fg4 = nullptr;
    fg = nullptr;
    if (auto feature = state.currentFG; feature != nullptr)
    {
        feature->Deactivate();
        feature->ReleaseSwapchain(window);
    }
}

// With a replacement: the library that will generate is the one asked for, and no other. Nvngx_FG falls back to whatever it
// finds when the selected one cannot be used; here that is a refusal. The line names the module whose evaluate is called.
bool CheckReplacement()
{
    if (AddonUpscaler::TestInject("fg_provider_wrong")) // test only: another library than the one asked for
        State::Instance().activeFgNvngx = FGNvngxReplacement::FFX;
    const auto [type, entry] = Nvngx_FG::providerIdentity();
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH] {};
    if (entry != nullptr &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(entry), &module))
        GetModuleFileNameW(module, path, MAX_PATH);
    const std::filesystem::path root(Config::Instance()->MainDllPath.value());
    std::error_code ec;
    const char* reason = nullptr;
    if (type == FGNvngxReplacement::None)
        reason = "provider_missing";
    else if (type != _replacement)
        reason = "provider_fallback";
    else if (path[0] == L'\0')
        reason = "no_evaluate";
    else if (type == FGNvngxReplacement::Custom
                 ? !std::filesystem::equivalent(std::filesystem::path(path).parent_path(),
                                                root / L"custom" / string_to_wstring(_customName) / L"dlssg", ec)
                 : !std::filesystem::equivalent(path, root / L"dlss-enabler-headless.dll", ec))
        reason = "provider_path";
    const char* missing = reason == nullptr ? Nvngx_FG::providerMissingExport() : nullptr;
    if (missing != nullptr)
        reason = "missing_export";
    else if (reason == nullptr && Nvngx_FG::providerReportedMaximum() <= 0)
        reason = "no_maximum";
    if (missing != nullptr)
        _log("event=addon_fg phase=provider result=refused reason=missing_export export=%s", missing);
    version_t version {};
    if (path[0] != L'\0')
        Util::GetFileVersion(path, &version);
    const char* real = type == FGNvngxReplacement::None     ? "none"
                       : type == FGNvngxReplacement::Custom ? "custom"
                       : type == FGNvngxReplacement::Arturs ? "arturs"
                       : type == FGNvngxReplacement::FFX    ? "ffx"
                       : type == FGNvngxReplacement::Nukems ? "nukems"
                                                            : "combo";
    static const bool one = AddonUpscaler::TestInject("fg_provider_max1"); // test only: a library that offers one frame
    const int offered = type == FGNvngxReplacement::None ? 0 : Nvngx_FG::getMaxFakeFramesCount();
    _log("event=addon_fg phase=provider requested=%s name=\"%s\" real=%s result=%s reason=%s max_frames=%d "
         "version=%u.%u.%u.%u path=\"%s\"",
         _replacementName, _customName.c_str(), real, reason == nullptr ? "ok" : "refused",
         reason == nullptr ? "none" : reason,
         one ? std::min(offered, 1) : offered, version.major, version.minor,
         version.patch, version.reserved, wstring_to_string(std::wstring(path)).c_str());
    return reason == nullptr;
}

// Returns the wrapper, or nullptr with step / code saying what failed. Nothing is left behind on failure.
IDXGISwapChain4* BuildSwapChain(IDXGIFactory* factory, IUnknown* gameDevice, const DXGI_SWAP_CHAIN_DESC& desc,
                                const char*& step, HRESULT& code)
{
    ID3D11Device* device = nullptr;
    IDXGISwapChain* real = nullptr;
    IDXGISwapChain* fg = nullptr;
    IDXGISwapChain4* fg4 = nullptr;
    IDXGISwapChain4* wrapper = nullptr;

    try
    {
    do
    {
        if (_output == FGOutput::DLSSG)
            AddonUpscaler::LocateSnippets();
        step = "query_d3d11";
        code = Fails(step) ? E_FAIL : gameDevice->QueryInterface(IID_PPV_ARGS(&device));
        if (FAILED(code))
            break;

        Configure();
        if (_output == FGOutput::XeFG)
            ApplyXeFGFlags();
        SetState(true);
        Config::Instance()->FGEnabled.set_volatile_value(true);
        if (_replacement != FGNvngxReplacement::None && _output == FGOutput::DLSSG)
        {
            step = "replacement";
            code = E_FAIL;
            // fg_no_redirect (test only): the replacement is loaded but Streamline keeps NVIDIA's NGX, which generates
            if (!AddonUpscaler::TestInject("fg_no_redirect") && !AddonNgxRedirect::Select(_log))
                break;
            if (!CheckReplacement())
                break;
        }
        _stoppedForNgx = false;
        _maxLogged = false;

        step = "d3d12_device";
        code = E_FAIL;
        if (Fails(step) || !WithDx12::PrepareD3D12ForD3D11(device, D3D_FEATURE_LEVEL_11_0))
            break;

        step = "hidden_swapchain";
        if (AddonUpscaler::TestInject("fg_slow_build")) // test only: widens the window in which another thread creates one
            Sleep(500);
        Pin(); // the hidden window's procedure is in this module, and the window outlives a failed attempt
        const HWND hidden = HiddenWindow();
        DXGI_SWAP_CHAIN_DESC realDesc = desc;
        realDesc.OutputWindow = hidden;
        realDesc.Windowed = TRUE;
        DxgiFactoryHooks::ResolveInteropSize(desc.OutputWindow, realDesc.BufferDesc.Width, realDesc.BufferDesc.Height);
        code = Fails(step) || hidden == nullptr ? E_FAIL : _createSwapChain(factory, gameDevice, &realDesc, &real);
        if (FAILED(code) || real == nullptr)
            break;

        step = "dx12_desc";
        DXGI_SWAP_CHAIN_DESC fgDesc = desc;
        code = E_INVALIDARG;
        if (Fails(step) || !DxgiFactoryHooks::PrepareDx12InteropDesc(fgDesc, DxgiFactoryHooks::IsTearingSupported(factory)))
            break;

        step = "fg_swapchain";
        code = Fails(step) ? E_FAIL : FGHooks::CreateSwapChain(factory, WithDx12::GetD3D12CommandQueue(), &fgDesc, &fg);
        if (FAILED(code) || fg == nullptr)
            break;

        {
            std::lock_guard lock(_flipWindowsMutex);
            _flipWindows.insert(desc.OutputWindow);
        }

        step = "swapchain4";
        code = Fails(step) ? E_FAIL : fg->QueryInterface(IID_PPV_ARGS(&fg4));
        if (FAILED(code))
            break;

        // Streamline has started NGX by now: with a replacement, it must be the one Streamline got, or nobody generates.
        if (_replacement != FGNvngxReplacement::None && _output == FGOutput::DLSSG)
        {
            step = "replacement_verify";
            code = E_FAIL;
            if (const char* reason = AddonNgxRedirect::Unverified())
            {
                _log("event=addon_fg phase=replacement result=error reason=%s", reason);
                break;
            }
        }

        State& state = State::Instance();
        state.currentSwapchainDesc = fgDesc;
        state.currentRealSwapchain = real;
        state.currentFGSwapchain = fg4;
        state.currentD3D11Device = device;
        state.currentD3D12Device = WithDx12::GetD3D12Device();
        state.currentCommandQueue = WithDx12::GetD3D12CommandQueue();
        state.swapchainInteropApi = SwapchainInteropApi::Dx11wDx12;
        step = "wrapper";
        code = E_FAIL;
        static unsigned builds = 0; // test only: fg_fail_again fails every build after the first
        if (Fails(step) || (++builds > 1 && Fails("again")))
            break;
        if (Fails("exception"))
            throw 1;
        wrapper = new Dx11wDx12SC(real, fg4, device, desc.OutputWindow, desc.Flags);
        // Built now, not at the first present: a path that cannot be built must leave the application its normal swapchain,
        // not a window that stays blank behind S_OK.
        step = "interop";
        if (!static_cast<Dx11wDx12SC*>(wrapper)->PrepareInterop())
        {
            // Our references first (xefgSwapChainDestroy fails while one is alive); the wrapper's release takes all down.
            fg4->Release();
            fg->Release();
            fg4 = nullptr;
            fg = nullptr;
            wrapper->Release();
            wrapper = nullptr;
            code = E_FAIL;
            break;
        }
        state.currentSwapchain = wrapper;
        state.currentWrappedSwapchain = wrapper;
        step = "none";
        code = S_OK;
        DXGI_SWAP_CHAIN_DESC created {};
        fg4->GetDesc(&created);
        // The proxy's factory hooks record these; FGHooks::hkResizeBuffers holds XeFG to the last recorded flags, and with 0
        // here the program's first resize failed (ResizeBuffers1 E_INVALIDARG).
        state.SCLastFlags = created.Flags;
        state.SCAllowTearing = (created.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) != 0;
        _log("event=addon_fg phase=detours attached=%u left=%u result=attached", FGHooks::SwapchainDetours(),
             FGHooks::SwapchainDetours());
        _log("event=addon_fg phase=created output=%s width=%u height=%u format=%u buffers=%u windowed=%u flags=0x%X "
             "swapchain_flags=0x%X swapchain_buffers=%u device12=0x%llX queue=0x%llX wrapper=0x%llX fg=0x%llX",
             _outputName, fgDesc.BufferDesc.Width, fgDesc.BufferDesc.Height, static_cast<unsigned>(fgDesc.BufferDesc.Format),
             fgDesc.BufferCount, fgDesc.Windowed ? 1u : 0u, fgDesc.Flags, created.Flags, created.BufferCount,
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(state.currentD3D12Device)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(state.currentCommandQueue)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(wrapper)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(fg4)));
    } while (false);
    }
    catch (...)
    {
        code = E_UNEXPECTED;
    }

    if (wrapper == nullptr && fg != nullptr)
        Rollback(fg, fg4, desc.OutputWindow);
    // The wrapper holds its own references.
    if (real != nullptr)
        real->Release();
    if (fg4 != nullptr)
        fg4->Release();
    if (fg != nullptr)
        fg->Release();
    if (device != nullptr)
        device->Release();
    if (wrapper == nullptr)
    {
        SetState(false);
        State::Instance().swapchainInteropApi = SwapchainInteropApi::None;
    }
    return wrapper;
}

IDXGISwapChain4* TryCreate(IDXGIFactory* factory, IUnknown* device, const DXGI_SWAP_CHAIN_DESC& desc)
{
    unsigned width = desc.BufferDesc.Width, height = desc.BufferDesc.Height;
    if (desc.OutputWindow != nullptr)
        DxgiFactoryHooks::ResolveInteropSize(desc.OutputWindow, width, height);
    const char* skip = SkipReason(desc.OutputWindow, width, height, desc.BufferUsage, desc.SampleDesc.Count);
    if (skip != nullptr)
    {
        _log("event=addon_fg phase=skip reason=%s width=%u height=%u", skip, width, height);
        return nullptr;
    }

    // Another thread is building one: this swapchain is left alone rather than waiting (the build sends messages to windows,
    // whose thread could be the one waiting).
    std::unique_lock lock(_buildMutex, std::try_to_lock);
    if (!lock.owns_lock() || State::Instance().currentFGSwapchain != nullptr)
    {
        _log("event=addon_fg phase=skip reason=%s width=%u height=%u",
             lock.owns_lock() ? "fg_swapchain_exists" : "concurrent_creation", width, height);
        return nullptr;
    }

    const char* step = "none";
    HRESULT code = S_OK;
    IDXGISwapChain4* wrapper = nullptr;
    _building = true;
    wrapper = BuildSwapChain(factory, device, desc, step, code);
    _building = false;
    if (wrapper == nullptr)
        _log("event=addon_fg phase=failed output=%s step=%s hr=0x%08X result=normal_swapchain", _outputName, step,
             static_cast<unsigned>(code));
    return wrapper;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChain(IDXGIFactory* self, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                              IDXGISwapChain** out)
{
    if (!_requested || _building || device == nullptr || desc == nullptr || out == nullptr)
        return _createSwapChain(self, device, desc, out);
    if (Eligible(device, nullptr))
    {
        if (IDXGISwapChain4* wrapper = TryCreate(self, device, *desc))
        {
            *out = wrapper;
            return S_OK;
        }
    }
    DXGI_SWAP_CHAIN_DESC flip = *desc;
    if (MakeFlipFallback(flip.OutputWindow, flip.SwapEffect, flip.BufferCount, flip.Flags, flip.BufferDesc.Format,
                         flip.SampleDesc.Count))
    {
        const HRESULT result = _createSwapChain(self, device, &flip, out);
        if (SUCCEEDED(result))
            return result;
        _log("event=addon_fg phase=fallback result=flip_refused hr=0x%08X", static_cast<unsigned>(result));
    }
    return _createSwapChain(self, device, desc, out);
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForHwnd(IDXGIFactory2* self, IUnknown* device, HWND window,
                                                     const DXGI_SWAP_CHAIN_DESC1* desc,
                                                     const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
                                                     IDXGIOutput* output, IDXGISwapChain1** out)
{
    // Stereo, scaling and alpha modes have no place in the legacy description: those swapchains stay as they are.
    if (!_requested || _building || device == nullptr || desc == nullptr || out == nullptr)
        return _createSwapChainForHwnd(self, device, window, desc, fullscreen, output, out);
    const char* other = desc->Stereo                             ? "stereo"
                        : output != nullptr                      ? "restricted_output"
                        : desc->Scaling != DXGI_SCALING_STRETCH ? "scaling"
                        : desc->AlphaMode != DXGI_ALPHA_MODE_UNSPECIFIED && desc->AlphaMode != DXGI_ALPHA_MODE_IGNORE
                            ? "alpha_mode"
                            : nullptr;
    if (Eligible(device, other))
    {
        DXGI_SWAP_CHAIN_DESC legacy {};
        legacy.BufferDesc.Width = desc->Width;
        legacy.BufferDesc.Height = desc->Height;
        legacy.BufferDesc.Format = desc->Format;
        if (fullscreen != nullptr)
        {
            legacy.BufferDesc.RefreshRate = fullscreen->RefreshRate;
            legacy.BufferDesc.ScanlineOrdering = fullscreen->ScanlineOrdering;
            legacy.BufferDesc.Scaling = fullscreen->Scaling;
        }
        legacy.SampleDesc = desc->SampleDesc;
        legacy.BufferUsage = desc->BufferUsage;
        legacy.BufferCount = desc->BufferCount;
        legacy.OutputWindow = window;
        legacy.Windowed = fullscreen == nullptr || fullscreen->Windowed;
        legacy.SwapEffect = desc->SwapEffect;
        legacy.Flags = desc->Flags;
        if (IDXGISwapChain4* wrapper = TryCreate(self, device, legacy))
        {
            *out = wrapper;
            return S_OK;
        }
    }
    DXGI_SWAP_CHAIN_DESC1 flip = *desc;
    if (MakeFlipFallback(window, flip.SwapEffect, flip.BufferCount, flip.Flags, flip.Format, flip.SampleDesc.Count))
    {
        const HRESULT result = _createSwapChainForHwnd(self, device, window, &flip, fullscreen, output, out);
        if (SUCCEEDED(result))
            return result;
        _log("event=addon_fg phase=fallback result=flip_refused hr=0x%08X", static_cast<unsigned>(result));
    }
    return _createSwapChainForHwnd(self, device, window, desc, fullscreen, output, out);
}

void Unhook()
{
    std::lock_guard lock(_installMutex); // Install is called with it held
    if (_vtable == nullptr)
        return;
    Restore(&_vtable[kSlotCreateSwapChain], reinterpret_cast<void*>(&HookCreateSwapChain),
            reinterpret_cast<void*>(_createSwapChain), _installed10);
    Restore(&_vtable[kSlotCreateSwapChainForHwnd], reinterpret_cast<void*>(&HookCreateSwapChainForHwnd),
            reinterpret_cast<void*>(_createSwapChainForHwnd), _installed15);
    const bool restored = !_installed10 && !_installed15;
    if (!restored)
        Pin();
    _log("event=addon_fg phase=unhooked result=%s", restored ? "ok" : "taken_over");
    if (restored)
        _vtable = nullptr;
}
} // namespace

namespace AddonFrameGen
{
bool Initialize(LogFn log)
{
    _log = log;
    _requested = false;
    _replacement = FGNvngxReplacement::None;
    _replacementName = "none";
    _customName.clear();
    // <output>[+<nvngx replacement>], the names of OptiScaler.ini (test entry, the panel is E1.14e2); dlssg+custom:<name>
    // takes the library in OptiScaler\custom\<name>\dlssg
    wchar_t value[64] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_FG", value, _countof(value));
    if (size == 0)
        return false;
    const struct { const wchar_t* key; FGOutput value; const char* name; } outputs[] = {
        { L"fsrfg", FGOutput::FSRFG, "fsrfg" },       { L"xefg", FGOutput::XeFG, "xefg" },
        { L"dlssg", FGOutput::DLSSG, "dlssg" },       { L"reprojection", FGOutput::Reprojection, "reprojection" },
        { L"flipmeter", FGOutput::FlipMeter, "flipmeter" } };
    const struct { const wchar_t* key; FGNvngxReplacement value; const char* name; } replacements[] = {
        { L"nukems", FGNvngxReplacement::Nukems, "nukems" }, { L"arturs", FGNvngxReplacement::Arturs, "arturs" },
        { L"ffx", FGNvngxReplacement::FFX, "ffx" },          { L"combo", FGNvngxReplacement::Combo, "combo" } };
    wchar_t* replacement = size < _countof(value) ? wcschr(value, L'+') : nullptr;
    if (replacement != nullptr)
        *replacement++ = L'\0';
    bool valid = false;
    for (const auto& output : outputs)
        if (size < _countof(value) && _wcsicmp(value, output.key) == 0)
            _output = output.value, _outputName = output.name, valid = true;
    if (replacement != nullptr)
    {
        bool found = false;
        for (const auto& entry : replacements)
            if (_wcsicmp(replacement, entry.key) == 0)
                _replacement = entry.value, _replacementName = entry.name, found = true;
        const wchar_t* name = _wcsnicmp(replacement, L"custom:", 7) == 0 ? replacement + 7 : nullptr;
        if (name != nullptr && *name != L'\0' && wcspbrk(name, L"\\/:.\"") == nullptr && _output == FGOutput::DLSSG)
        {
            _replacement = FGNvngxReplacement::Custom, _replacementName = "custom", found = true;
            _customName = wstring_to_string(std::wstring(name));
        }
        valid = valid && found && (_output == FGOutput::DLSSG || _output == FGOutput::FlipMeter);
    }
    if (!valid)
    {
        _log("event=addon_fg phase=config result=error reason=invalid_env");
        return false;
    }
    // Refused: reprojection warps the image without the HUD, which does not exist with the HUD fix off. It generated
    // nothing, removed a resource still in use by the GPU (D3D12 ERROR #921) and the program ended with 0x87D.
    if (_output == FGOutput::Reprojection)
    {
        _log("event=addon_fg phase=config result=error reason=reprojection_needs_hudless");
        return false;
    }
    // Under Streamline an nvngx_dlssg replacement gets NGX calls only when NGX itself is this module: for arturs and
    // custom that is done in the import tables of Streamline's two modules (AddonNgxRedirect). The others stay refused.
    if (_output == FGOutput::DLSSG && _replacement != FGNvngxReplacement::None &&
        _replacement != FGNvngxReplacement::Arturs && _replacement != FGNvngxReplacement::Custom)
    {
        _log("event=addon_fg phase=config result=error reason=replacement_needs_ngx_redirection replacement=%s",
             _replacementName);
        return false;
    }
    if (!AddonCoreInit::IsActive())
    {
        _log("event=addon_fg phase=config result=error reason=core_init_not_active");
        return false;
    }
    _requested = true;
    if (_replacement == FGNvngxReplacement::Custom)
        _log("event=addon_fg phase=config output=%s replacement=%s name=\"%s\"", _outputName, _replacementName,
             _customName.c_str());
    else
        _log("event=addon_fg phase=config output=%s replacement=%s", _outputName, _replacementName);
    return true;
}

bool IsRequested() { return _requested; }

FeatureReadScope::FeatureReadScope()
{
    if (_readDepth++ == 0) // a present can re-enter; a second shared lock behind a waiting writer would hang
        _featureLifetime.lock_shared();
}

FeatureReadScope::~FeatureReadScope()
{
    if (--_readDepth == 0)
        _featureLifetime.unlock_shared();
}

FeatureWriteScope::FeatureWriteScope() : _locked(_requested && _readDepth == 0)
{
    if (_locked)
        _featureLifetime.lock();
}

FeatureWriteScope::~FeatureWriteScope()
{
    if (_locked)
        _featureLifetime.unlock();
}

void CountCopy(bool ok)
{
    if (ok)
        ++_copied;
    else if (++_copyFailed == 1 && _requested)
        _log("event=addon_fg phase=copy_failed result=stale_image");
}

// The most generated frames per program frame the running generator offers, from its library; 0 while unknown.
static int MaxFrames()
{
    if (_output == FGOutput::FSRFG)
        return _offered;
    IFGFeature_Dx12* feature = State::Instance().currentFG;
    const int max = feature != nullptr ? feature->GetMaxInterpolationCount() : 0;
    static const bool one = AddonUpscaler::TestInject("fg_provider_max1"); // test only: a library that offers one frame
    return one && _replacement != FGNvngxReplacement::None ? std::min(max, 1) : max;
}

void CountDispatch(bool ok)
{
    ++(ok ? _dispatched : _dispatchFailed);
    if (_maxLogged || !ok)
        return;
    const int max = MaxFrames();
    if (max > 0 && !_maxLogged.exchange(true))
        _log("event=addon_fg phase=max output=%s max_frames=%d source=%s", _outputName, max,
             _output == FGOutput::FSRFG ? "library_dispatch_callback" : "library_query");
}

void CountOffered(unsigned generatedFrames)
{
    int seen = _offered;
    while (static_cast<int>(generatedFrames) > seen && !_offered.compare_exchange_weak(seen, generatedFrames))
    {
    }
}

void TestSetFrames(int frames)
{
    if (!_requested || State::Instance().currentFGSwapchain == nullptr)
        return;
    static const bool ignore = AddonUpscaler::TestInject("fg_live_ignore");
    const int max = MaxFrames();
    const int applied = std::clamp(frames, 1, std::max(max, 1));
    Config* config = Config::Instance();
    if (!ignore && _output == FGOutput::DLSSG)
        config->FGDLSSGInterpolationCount.set_volatile_value(applied);
    if (!ignore && _output == FGOutput::XeFG)
        config->FGXeFGInterpolationCount.set_volatile_value(applied);
    _log("event=addon_fg phase=test_count output=%s requested=%d applied=%d max_frames=%d", _outputName, frames, applied, max);
    if (_replacement != FGNvngxReplacement::None)
        AddonNgxRedirect::LogCount();
}

void OnEvaluated()
{
    if (_requested && _output == FGOutput::XeFG)
        KeepXeFGFlags(State::Instance().currentFeature);
    // A replacement that failed after the swapchain was built is switched off, not left on with nothing behind it.
    if (_replacement != FGNvngxReplacement::None && State::Instance().currentFGSwapchain != nullptr &&
        Config::Instance()->FGEnabled.value_or_default())
    {
        if (const char* reason = AddonNgxRedirect::Failure())
        {
            Config::Instance()->FGEnabled.set_volatile_value(false);
            State::Instance().fgChanged = true;
            _log("event=addon_fg phase=disabled reason=%s result=error", reason);
        }
    }
    if (!_stoppedForNgx)
        return;
    _stoppedForNgx = false;
    // The application's NGX shutdown also took down the D3D12 instance Streamline had started; Streamline starts NGX only
    // once, and the application starts only its D3D11 one again (DLSS-G then failed with NGX "not initialized").
    NVNGXProxy::InitNVNGX();
    ID3D12Device* device = WithDx12::GetD3D12Device();
    NVSDK_NGX_Result started = NVSDK_NGX_Result_Fail;
    if (NVNGXProxy::D3D12_Init_Ext() != nullptr && device != nullptr)
    {
        wchar_t modulePath[MAX_PATH] {};
        GetModuleFileNameW(dllModule, modulePath, MAX_PATH);
        const std::filesystem::path addonDir = std::filesystem::path(modulePath).parent_path();
        const std::wstring streamline = (addonDir / L"OptiScaler" / L"streamline").wstring();
        const std::wstring program = Util::ExePath().parent_path().wstring();
        const std::wstring data = (addonDir / L"OptiScaler").wstring();
        const wchar_t* paths[] = { streamline.c_str(), program.c_str() };
        NVSDK_NGX_FeatureCommonInfo info {};
        info.PathListInfo.Path = paths;
        info.PathListInfo.Length = static_cast<unsigned>(std::size(paths));
        // The application id the add-on gives Streamline (StreamlineProxy::InitStreamline).
        started = NVNGXProxy::D3D12_Init_Ext()(0x0F71CA1E, data.c_str(), device, NVSDK_NGX_Version_API, &info);
        if (_replacement != FGNvngxReplacement::None && started == NVSDK_NGX_Result_Success)
            AddonNgxRedirect::StartProvider(device, data.c_str(), &info);
    }
    if (_replacement != FGNvngxReplacement::None && AddonNgxRedirect::Failure() != nullptr)
        return;
    Config::Instance()->FGEnabled.set_volatile_value(true);
    State::Instance().fgChanged = true;
    _log("event=addon_fg phase=enabled reason=host_ngx_restarted ngx_d3d12=0x%08X", static_cast<unsigned>(started));
}

// DLSS-G's feature lives in the application's _nvngx: the application's NGX shutdown takes it down under Streamline, which then
// crashed in _nvngx when the swapchain was destroyed (minidump). It is given back first and stays off until the add-on's
// upscaler runs again, that is, until the application has started NGX again (OnEvaluated).
void OnHostNgxShutdown()
{
    if (!_requested || _output != FGOutput::DLSSG || State::Instance().currentFGSwapchain == nullptr)
        return;
    auto feature = dynamic_cast<DLSSG_Dx12*>(State::Instance().currentFG);
    if (feature == nullptr || !Config::Instance()->FGEnabled.value_or_default())
    {
        if (_replacement != FGNvngxReplacement::None &&
            AddonNgxRedirect::StopProvider(WithDx12::GetD3D12Device(), WithDx12::GetD3D12CommandQueue()))
            _stoppedForNgx = true;
        return;
    }
    FeatureWriteScope noPresent;
    Config::Instance()->FGEnabled.set_volatile_value(false);
    _stoppedForNgx = true;
    const int result = feature->ReleaseBeforeNgxShutdown();
    _log("event=addon_fg phase=disabled reason=host_ngx_shutdown free_result=%d", result);
    // After the feature is given back, while the device is still alive.
    if (_replacement != FGNvngxReplacement::None)
        AddonNgxRedirect::StopProvider(WithDx12::GetD3D12Device(), WithDx12::GetD3D12CommandQueue());
}

void OnInitDevice(void* nativeDevice)
{
    if (!_requested || nativeDevice == nullptr)
        return;
    ID3D11Device* device = static_cast<ID3D11Device*>(nativeDevice);
    {
        std::lock_guard lock(_devicesMutex);
        _devices.push_back(Identity(device));
    }
    // One installation at a time: two threads can create their first device at once.
    std::lock_guard installLock(_installMutex);
    if (_installed10 && _installed15)
        return;
    if (AddonUpscaler::TestInject("fg_slow_install")) // test only: widens the window between the check and the patch
        Sleep(500);

    IDXGIDevice* dxgiDevice = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory* factory = nullptr;
    IDXGIFactory2* factory2 = nullptr;
    HRESULT result = device->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
    if (SUCCEEDED(result))
        result = dxgiDevice->GetAdapter(&adapter);
    if (SUCCEEDED(result))
        result = adapter->GetParent(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(result))
    {
        void** vtable = *reinterpret_cast<void***>(factory);
        // A factory with another table than the hooked one is left alone: there is one set of originals.
        if (_vtable == nullptr || _vtable == vtable)
        {
            _vtable = vtable;
            Install(&vtable[kSlotCreateSwapChain], reinterpret_cast<void*>(&HookCreateSwapChain), _createSwapChain,
                    _installed10);
            // Slot 15 exists only in the table that IDXGIFactory2 points to; it has to be the same one.
            if (_installed10 && SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory2))) &&
                *reinterpret_cast<void***>(factory2) == vtable)
                Install(&vtable[kSlotCreateSwapChainForHwnd], reinterpret_cast<void*>(&HookCreateSwapChainForHwnd),
                        _createSwapChainForHwnd, _installed15);
        }
    }
    _log("event=addon_fg phase=hook result=%s hr=0x%08X slot10=%u slot15=%u device=0x%llX", _installed10 ? "ok" : "error",
         static_cast<unsigned>(result), _installed10 ? 1u : 0u, _installed15 ? 1u : 0u,
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(device)));
    if (factory2 != nullptr)
        factory2->Release();
    if (factory != nullptr)
        factory->Release();
    if (adapter != nullptr)
        adapter->Release();
    if (dxgiDevice != nullptr)
        dxgiDevice->Release();
}

void OnDestroyDevice(void* nativeDevice)
{
    if (!_requested || nativeDevice == nullptr)
        return;
    IUnknown* identity = Identity(static_cast<ID3D11Device*>(nativeDevice));
    std::lock_guard lock(_devicesMutex);
    if (const auto found = std::find(_devices.begin(), _devices.end(), identity); found != _devices.end())
        _devices.erase(found);
}

void Shutdown()
{
    if (!_requested)
        return;
    Unhook();
    // Independent of what the generator reports: what was copied to it and what it was asked to do.
    _log("event=addon_fg phase=summary dispatched=%llu dispatch_failed=%llu copies=%llu copy_failures=%llu",
         static_cast<unsigned long long>(_dispatched.exchange(0)),
         static_cast<unsigned long long>(_dispatchFailed.exchange(0)),
         static_cast<unsigned long long>(_copied.exchange(0)), static_cast<unsigned long long>(_copyFailed.exchange(0)));
    // With the swapchain still alive the detours stay (the module is pinned); otherwise they are taken out.
    const unsigned attached = FGHooks::SwapchainDetours();
    const bool detach = State::Instance().currentFGSwapchain == nullptr && FGHooks::DetachSwapchainHooks();
    _log("event=addon_fg phase=detours attached=%u left=%u result=%s", attached, FGHooks::SwapchainDetours(),
         detach ? "detached" : "kept");
    if (_configured)
    {
        const bool alive = State::Instance().currentFGSwapchain != nullptr;
        if (!alive)
            UpscalerInputsDx11wDx12::Shutdown();
        AddonNgxRedirect::LogSummary();
        if (!alive)
            AddonNgxRedirect::Restore();
        _log("event=addon_fg phase=shutdown swapchain_alive=%u pinned=%u", alive ? 1u : 0u, _pinned ? 1u : 0u);
    }
    {
        std::lock_guard lock(_devicesMutex);
        _devices.clear();
    }
    _requested = false;
}
} // namespace AddonFrameGen
#endif
