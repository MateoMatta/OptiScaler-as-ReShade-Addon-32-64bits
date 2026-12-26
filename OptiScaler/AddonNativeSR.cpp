#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonD3D11State.h"
#include "AddonNativeSR.h"
#include "AddonNativeSRWindow.h"
#include "AddonNgxObserver.h"
#include "AddonSettings.h"
#include "AddonSwapchainHook.h"
#include "AddonUpscaler.h"

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <set>
#include <vector>

#define A_CPU
#include <shaders/output_scaling/fsr1/ffx_fsr1.h>

#include <shaders/output_scaling/fsr1/FSR_EASU_Shader_Dx11.h>
#include <shaders/output_scaling/precompile/BCUS_Shader_Dx11.h>
#include <shaders/rcas/precompile/RCAS_Shader_Dx11.h>

namespace
{
using Microsoft::WRL::ComPtr;
using AddonSwapchainHook::kSlotCreateSwapChain;
using AddonSwapchainHook::kSlotCreateSwapChainForHwnd;

AddonNativeSR::LogFn _log = nullptr;
std::mutex _logMutex; // the wrapper can outlive the logger
template <typename... Args> void Log(const char* format, Args... args)
{
    std::lock_guard lock(_logMutex);
    if (_log != nullptr)
        _log(format, args...);
}
void LogForWindow(const char* format, ...)
{
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    Log("%s", text);
}

enum Filter
{
    Easu,
    Bicubic,
    Bilinear
};
const char* const kFilterNames[] = { "easu", "bicubic", "bilinear" };

std::atomic<bool> _requested = false; // read by the hooks, which can outlive a session
std::atomic<int> _selected = static_cast<int>(AddonNativeSR::Input::Auto);
std::atomic<int> _filter = Easu;
std::atomic<float> _sharpness = 0.25f;
std::atomic<bool> _stretch = false, _fill = false;
HMODULE _reshade = nullptr;

void** _vtable = nullptr;
using CreateSwapChainFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using CreateSwapChainForHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                             const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*,
                                                             IDXGISwapChain1**);
CreateSwapChainFn _createSwapChain = nullptr;
CreateSwapChainForHwndFn _createSwapChainForHwnd = nullptr;
bool _installed10 = false, _installed15 = false;
std::mutex _installMutex;
thread_local bool _building = false;

std::vector<IUnknown*> _devices; // live D3D11 devices ReShade told about; identities only
std::mutex _devicesMutex;
std::set<HWND> _flipWindows; // had our flip model swapchain: a later blt model one would show nothing
HWND _wrapped = nullptr;     // the window of the live wrapper (one at a time)
std::mutex _wrappedMutex;
bool _creating = false;         // a wrapper is being built (under _wrappedMutex)

// What the panels and the add-on's menu read about the live wrapper.
std::atomic<HWND> _shownWindow = nullptr;
std::atomic<int> _shownX = 0, _shownY = 0, _shownW = 0, _shownH = 0, _shownGameW = 0, _shownGameH = 0;
std::atomic<const char*> _shownState = "no_swapchain";
std::atomic<uint64_t> _presents = 0, _scaled = 0, _plain = 0, _failures = 0;

// Diagnostic capture of the picture the add-on puts in the real back buffer, before it is presented (so nothing another
// program draws on the screen is in it). Off unless OPTISCALER_ADDON_NATIVESR_CAPTURE="<folder>|<first>-<last>" is set at
// start (environment only, never a stored setting). The numbers are the frame numbers the game tags its back buffer with
// (kFrameTag private data: the demo's scene bench), or the present count when there is no tag. Each number is written once.
constexpr GUID kFrameTag = { 0x6d1f4a52, 0x0b3e, 0x4c8d, { 0x9a, 0x21, 0x5e, 0x07, 0xc4, 0x9b, 0x36, 0xf1 } };
constexpr uint64_t kCaptureLimit = 600; // frames: 8 MB each at 1080p
std::wstring _captureFolder;            // empty = off
uint64_t _captureFirst = 0, _captureLast = 0;

void CaptureSettings()
{
    wchar_t value[1024] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_NATIVESR_CAPTURE", value, 1024);
    _captureFolder.clear();
    if (size == 0)
        return;
    const std::wstring text = size < 1024 ? std::wstring(value) : std::wstring();
    const size_t bar = text.find(L'|');
    unsigned long long first = 0, last = 0;
    const std::wstring range = bar == std::wstring::npos ? std::wstring() : text.substr(bar + 1);
    int used = 0;
    // Digits and one dash only, the whole rest of the value: a sign or anything behind the range is refused.
    if (bar == std::wstring::npos || bar == 0 || range.find_first_not_of(L"0123456789-") != std::wstring::npos ||
        swscanf_s(range.c_str(), L"%llu-%llu%n", &first, &last, &used) != 2 || used != static_cast<int>(range.size()) ||
        first == 0 || last < first || last - first >= kCaptureLimit)
    {
        Log("event=addon_nativesr phase=capture_config result=refused reason=bad_value");
        return;
    }
    const std::wstring folder = text.substr(0, bar);
    CreateDirectoryW(folder.c_str(), nullptr); // one level; an existing folder is fine
    const DWORD attributes = GetFileAttributesW(folder.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
    {
        Log("event=addon_nativesr phase=capture_config result=refused reason=folder");
        return;
    }
    _captureFolder = folder;
    _captureFirst = first;
    _captureLast = last;
    Log("event=addon_nativesr phase=capture_config result=on first=%llu last=%llu", first, last);
}

// Declared test modes (OPTISCALER_ADDON_TEST_INJECT): nsr_fail_<step> makes that step fail, nsr_no_scale never scales,
// nsr_black leaves the picture out after a size change.
bool Fails(const char* step) { return AddonUpscaler::TestInject((std::string("nsr_fail_") + step).c_str()); }
bool Inject(const char* token) { return AddonUpscaler::TestInject(token); }

IUnknown* Identity(IUnknown* object)
{
    IUnknown* identity = nullptr;
    if (object == nullptr || FAILED(object->QueryInterface(IID_PPV_ARGS(&identity))))
        return nullptr;
    identity->Release();
    return identity;
}

// The formats a flip model swapchain takes. UNKNOWN = none.
DXGI_FORMAT PlainFormat(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

// The scaled picture is written by compute shaders: BGRA is shown as RGBA (the screen does not care).
DXGI_FORMAT ScaledFormat(DXGI_FORMAT plain)
{
    return plain == DXGI_FORMAT_B8G8R8A8_UNORM ? DXGI_FORMAT_R8G8B8A8_UNORM : plain;
}

UINT RealFlags(UINT flags)
{
    return flags & (DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
}
UINT HiddenFlags(UINT flags) { return flags & DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE; }

SIZE ClientSize(HWND window)
{
    AddonNativeSRWindow::PhysicalPixels physical;
    RECT client {};
    if (IsIconic(window) || !GetClientRect(window, &client))
        return { 0, 0 };
    return { client.right, client.bottom };
}

// The same as the calling thread sees it: what DXGI would use for a size of 0 given by the game.
SIZE SeenSize(HWND window)
{
    RECT client {};
    if (IsIconic(window) || !GetClientRect(window, &client))
        return { 0, 0 };
    return { client.right, client.bottom };
}

struct ScaleConstants
{
    int32_t srcWidth, srcHeight, dstWidth, dstHeight;
};
struct SharpenConstants
{
    float sharpness, contrast;
    int dynamic, displaySizeMV, debug, motionWidth, motionHeight;
    float motionSharpness, motionTextureScale, mvScaleX, mvScaleY, threshold, scaleLimit;
    int width, height;
};

// The wrapper the game (and ReShade) hold as their swapchain.
class NativeSwapChain final : public IDXGISwapChain4
{
  public:
    // desc: what the game asked for, with the size resolved. Takes its own references.
    NativeSwapChain(ID3D11Device* device, const DXGI_SWAP_CHAIN_DESC& desc, IDXGISwapChain* hidden, IDXGISwapChain4* real)
        : _device(device), _asked(desc), _hidden(hidden), _real(real)
    {
        device->GetImmediateContext(&_context);
        _realWidth = desc.BufferDesc.Width;
        _realHeight = desc.BufferDesc.Height;
        _realFormat = PlainFormat(desc.BufferDesc.Format);
    }

    bool Prepare()
    {
        _context.As(&_protect);
        return SUCCEEDED(_context.As(&_context1)) && !Fails("context_state") &&
               AddonD3D11State::CreateContextState(_device.Get(), &_state) && !Fails("shaders") && CreateShaders();
    }

    void Publish() { _published = true; }
    bool Tearing() const { return (_realFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) != 0; }

    // The game asked for exclusive fullscreen (at creation or later), or "Fill the screen".
    bool EnterEmulation(bool fullscreen)
    {
        const UINT gameW = fullscreen && _targetW != 0 ? _targetW : _asked.BufferDesc.Width;
        const UINT gameH = fullscreen && _targetH != 0 ? _targetH : _asked.BufferDesc.Height;
        // Both set before Enter: it sends WM_SIZE, and the game may answer with ResizeBuffers(0, 0) right there.
        if (fullscreen)
            _fullscreen = true;
        _emulating = true;
        // Active: the game may leave fullscreen again from inside the messages Enter sends.
        const bool entered = !Inject("nsr_no_resize_window") &&
                             AddonNativeSRWindow::Enter(_asked.OutputWindow, gameW, gameH, _reshade, &LogForWindow) &&
                             AddonNativeSRWindow::Active(_asked.OutputWindow);
        _emulating = entered;
        if (fullscreen)
        {
            Log("event=addon_nativesr phase=fullscreen state=on mode=%ux%u emulated=%u", _asked.BufferDesc.Width,
                _asked.BufferDesc.Height, entered ? 1u : 0u);
        }
        return entered;
    }

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override
    {
        if (out == nullptr)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDXGIObject) || riid == __uuidof(IDXGIDeviceSubObject) ||
            riid == __uuidof(IDXGISwapChain) || riid == __uuidof(IDXGISwapChain1) || riid == __uuidof(IDXGISwapChain2) ||
            riid == __uuidof(IDXGISwapChain3) || riid == __uuidof(IDXGISwapChain4))
        {
            AddRef();
            *out = static_cast<IDXGISwapChain4*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&_references); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = InterlockedDecrement(&_references);
        if (left == 0)
            delete this;
        return left;
    }

    // IDXGIObject, IDXGIDeviceSubObject
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID name, UINT size, const void* data) override
    {
        return _real->SetPrivateData(name, size, data);
    }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID name, const IUnknown* unknown) override
    {
        return _real->SetPrivateDataInterface(name, unknown);
    }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID name, UINT* size, void* data) override
    {
        return _real->GetPrivateData(name, size, data);
    }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID riid, void** out) override { return _real->GetParent(riid, out); }
    HRESULT STDMETHODCALLTYPE GetDevice(REFIID riid, void** out) override { return _device->QueryInterface(riid, out); }

    // IDXGISwapChain
    HRESULT STDMETHODCALLTYPE Present(UINT sync, UINT flags) override { return Show(sync, flags, nullptr); }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT buffer, REFIID riid, void** out) override
    {
        // DX11 writes buffer 0 only; the others of a flip model chain are read-only and are given as buffer 0 too.
        if (buffer >= std::max<UINT>(_asked.BufferCount, 1))
            return DXGI_ERROR_INVALID_CALL;
        return _hidden->GetBuffer(0, riid, out);
    }
    HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL fullscreen, IDXGIOutput*) override
    {
        if ((fullscreen != FALSE) == _fullscreen)
            return S_OK;
        if (fullscreen)
            EnterEmulation(true);
        else
        {
            _fullscreen = false;
            _emulating = false;
            AddonNativeSRWindow::Leave();
            Log("event=addon_nativesr phase=fullscreen state=off");
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL* fullscreen, IDXGIOutput** target) override
    {
        if (fullscreen != nullptr)
            *fullscreen = _fullscreen ? TRUE : FALSE;
        if (target != nullptr)
        {
            *target = nullptr;
            if (_fullscreen)
                _real->GetContainingOutput(target);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC* desc) override
    {
        if (desc == nullptr)
            return E_INVALIDARG;
        *desc = _asked;
        desc->Windowed = _fullscreen ? FALSE : TRUE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags) override
    {
        // 0 = the size of the client area as the game sees it.
        if (width == 0 || height == 0)
        {
            // While emulating, the client area the game sees is the one it last asked for, not the old buffers.
            const SIZE client = _emulating ? AddonNativeSRWindow::GameSize() : SeenSize(_asked.OutputWindow);
            if (width == 0)
                width = std::max<LONG>(client.cx, 8);
            if (height == 0)
                height = std::max<LONG>(client.cy, 8);
        }
        if (format == DXGI_FORMAT_UNKNOWN)
            format = _asked.BufferDesc.Format;
        if (count == 0)
            count = _asked.BufferCount;
        _inputSrv.Reset();
        _inputCopy.Reset();
        const HRESULT result = _hidden->ResizeBuffers(count, width, height, format, HiddenFlags(flags));
        if (FAILED(result))
        {
            Log("event=addon_nativesr phase=game_resize result=failed hr=0x%08X width=%u height=%u",
                static_cast<unsigned>(result), width, height);
            return result;
        }
        _asked.BufferCount = count;
        _asked.BufferDesc.Width = width;
        _asked.BufferDesc.Height = height;
        _asked.BufferDesc.Format = format;
        // DXGI cannot add or remove either flag on a living swapchain: both stay as the real one was made.
        _realFlagsWanted = (RealFlags(flags) & ~DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) |
                           (_realFlags & (DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT));
        _asked.Flags = flags;
        _targetW = _targetH = 0;
        _sourceW = _sourceH = 0;
        if (_emulating)
            AddonNativeSRWindow::SetGameSize(width, height);
        Log("event=addon_nativesr phase=game_resize width=%u height=%u format=%u buffers=%u flags=0x%X", width, height,
            static_cast<unsigned>(format), count, flags);
        return result;
    }
    HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC* mode) override
    {
        if (mode == nullptr)
            return E_INVALIDARG;
        if (_fullscreen || _emulating)
        {
            // DXGI would change the monitor's mode here; the window of the game gets that size in its eyes only.
            _asked.BufferDesc.RefreshRate = mode->RefreshRate;
            const SIZE seen = AddonNativeSRWindow::GameSize();
            if (_emulating && mode->Width != 0 && mode->Height != 0 &&
                (seen.cx != static_cast<LONG>(mode->Width) || seen.cy != static_cast<LONG>(mode->Height)))
            {
                AddonNativeSRWindow::SetGameSize(mode->Width, mode->Height);
                if (AddonNativeSRWindow::Responds(_asked.OutputWindow))
                    SendMessageW(_asked.OutputWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(mode->Width, mode->Height));
                else
                    Log("event=addon_nativesr phase=resize_target result=no_message reason=window_thread_busy");
            }
            Log("event=addon_nativesr phase=resize_target mode=%ux%u fullscreen=%u emulating=1", mode->Width, mode->Height,
                _fullscreen ? 1u : 0u);
            return S_OK;
        }
        Log("event=addon_nativesr phase=resize_target mode=%ux%u fullscreen=0", mode->Width, mode->Height);
        _targetW = mode->Width; // the size the game means to go fullscreen at, until it resizes its buffers
        _targetH = mode->Height;
        return _real->ResizeTarget(mode);
    }
    HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput** out) override { return _real->GetContainingOutput(out); }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS* stats) override
    {
        return _real->GetFrameStatistics(stats);
    }
    HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT* count) override { return _real->GetLastPresentCount(count); }

    // IDXGISwapChain1
    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_SWAP_CHAIN_DESC1* desc) override
    {
        if (desc == nullptr)
            return E_INVALIDARG;
        *desc = {};
        desc->Width = _asked.BufferDesc.Width;
        desc->Height = _asked.BufferDesc.Height;
        desc->Format = _asked.BufferDesc.Format;
        desc->SampleDesc = _asked.SampleDesc;
        desc->BufferUsage = _asked.BufferUsage;
        desc->BufferCount = _asked.BufferCount;
        desc->Scaling = DXGI_SCALING_STRETCH;
        desc->SwapEffect = _asked.SwapEffect;
        desc->AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        desc->Flags = _asked.Flags;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFullscreenDesc(DXGI_SWAP_CHAIN_FULLSCREEN_DESC* desc) override
    {
        if (desc == nullptr)
            return E_INVALIDARG;
        *desc = {};
        desc->RefreshRate = _asked.BufferDesc.RefreshRate;
        desc->ScanlineOrdering = _asked.BufferDesc.ScanlineOrdering;
        desc->Scaling = _asked.BufferDesc.Scaling;
        desc->Windowed = _fullscreen ? FALSE : TRUE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetHwnd(HWND* window) override
    {
        if (window == nullptr)
            return E_INVALIDARG;
        *window = _asked.OutputWindow;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCoreWindow(REFIID riid, void** out) override { return _real->GetCoreWindow(riid, out); }
    HRESULT STDMETHODCALLTYPE Present1(UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* parameters) override
    {
        return Show(sync, flags, parameters); // dirty and scroll rectangles do not survive the scaling
    }
    BOOL STDMETHODCALLTYPE IsTemporaryMonoSupported() override { return _real->IsTemporaryMonoSupported(); }
    HRESULT STDMETHODCALLTYPE GetRestrictToOutput(IDXGIOutput** out) override { return _real->GetRestrictToOutput(out); }
    HRESULT STDMETHODCALLTYPE SetBackgroundColor(const DXGI_RGBA* color) override { return _real->SetBackgroundColor(color); }
    HRESULT STDMETHODCALLTYPE GetBackgroundColor(DXGI_RGBA* color) override { return _real->GetBackgroundColor(color); }
    HRESULT STDMETHODCALLTYPE SetRotation(DXGI_MODE_ROTATION rotation) override { return _real->SetRotation(rotation); }
    HRESULT STDMETHODCALLTYPE GetRotation(DXGI_MODE_ROTATION* rotation) override { return _real->GetRotation(rotation); }

    // IDXGISwapChain2
    HRESULT STDMETHODCALLTYPE SetSourceSize(UINT width, UINT height) override
    {
        if (width == 0 || height == 0 || width > _asked.BufferDesc.Width || height > _asked.BufferDesc.Height)
            return DXGI_ERROR_INVALID_CALL;
        _sourceW = width;
        _sourceH = height;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSourceSize(UINT* width, UINT* height) override
    {
        if (width == nullptr || height == nullptr)
            return E_INVALIDARG;
        *width = _sourceW != 0 ? _sourceW : _asked.BufferDesc.Width;
        *height = _sourceH != 0 ? _sourceH : _asked.BufferDesc.Height;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT latency) override { return _real->SetMaximumFrameLatency(latency); }
    HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT* latency) override { return _real->GetMaximumFrameLatency(latency); }
    HANDLE STDMETHODCALLTYPE GetFrameLatencyWaitableObject() override { return _real->GetFrameLatencyWaitableObject(); }
    HRESULT STDMETHODCALLTYPE SetMatrixTransform(const DXGI_MATRIX_3X2_F*) override { return DXGI_ERROR_INVALID_CALL; }
    HRESULT STDMETHODCALLTYPE GetMatrixTransform(DXGI_MATRIX_3X2_F*) override { return DXGI_ERROR_INVALID_CALL; }

    // IDXGISwapChain3
    UINT STDMETHODCALLTYPE GetCurrentBackBufferIndex() override { return 0; }
    HRESULT STDMETHODCALLTYPE CheckColorSpaceSupport(DXGI_COLOR_SPACE_TYPE space, UINT* support) override
    {
        return _real->CheckColorSpaceSupport(space, support);
    }
    HRESULT STDMETHODCALLTYPE SetColorSpace1(DXGI_COLOR_SPACE_TYPE space) override
    {
        const HRESULT result = _real->SetColorSpace1(space);
        if (SUCCEEDED(result))
            _colorSpace = space;
        return result;
    }
    HRESULT STDMETHODCALLTYPE ResizeBuffers1(UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags,
                                             const UINT*, IUnknown* const*) override
    {
        return ResizeBuffers(count, width, height, format, flags); // node masks and queues are D3D12 only
    }

    // IDXGISwapChain4
    HRESULT STDMETHODCALLTYPE SetHDRMetaData(DXGI_HDR_METADATA_TYPE type, UINT size, void* data) override
    {
        return _real->SetHDRMetaData(type, size, data);
    }

  private:
    ~NativeSwapChain()
    {
        _emulating = false;
        // Quietly: the game is inside Release, and the pointer it holds (ReShade's, over this one) is already at zero.
        AddonNativeSRWindow::Leave(true);
        LeaveExclusive();
        // Asked too: after an Alt+Enter given back to DXGI, releasing without this ended in "released while fullscreen".
        BOOL hiddenExclusive = FALSE;
        if (SUCCEEDED(_hidden->GetFullscreenState(&hiddenExclusive, nullptr)) && hiddenExclusive)
            _hidden->SetFullscreenState(FALSE, nullptr);
        ReportTiming("swapchain_released");
        _inputSrv.Reset();
        _inputCopy.Reset();
        _real.Reset();
        _hidden.Reset();
        // A flip model swapchain goes only when the context lets go of it: the window is wanted again.
        _context->Flush();
        // Only a wrapper that was handed to the game owns the window; one that failed while being built is released
        // inside TryCreate, which already holds the mutex.
        if (_published)
        {
            std::lock_guard lock(_wrappedMutex);
            _wrapped = nullptr;
        }
        _shownWindow = nullptr;
        _shownState = "no_swapchain";
        Log("event=addon_nativesr phase=released window=0x%llX",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(_asked.OutputWindow)));
    }

    bool CreateShaders()
    {
        if (FAILED(_device->CreateComputeShader(fsr_easu_cso, sizeof(fsr_easu_cso), nullptr, &_easu)) ||
            FAILED(_device->CreateComputeShader(bcus_cso, sizeof(bcus_cso), nullptr, &_bicubic)) ||
            FAILED(_device->CreateComputeShader(rcas_cso, sizeof(rcas_cso), nullptr, &_rcas)))
            return false;
        D3D11_BUFFER_DESC buffer {};
        buffer.ByteWidth = 256;
        buffer.Usage = D3D11_USAGE_DYNAMIC;
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SAMPLER_DESC sampler {};
        sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(_device->CreateBuffer(&buffer, nullptr, &_constants)) ||
            FAILED(_device->CreateSamplerState(&sampler, &_sampler)))
            return false;
        D3D11_QUERY_DESC disjoint { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, stamp { D3D11_QUERY_TIMESTAMP, 0 };
        for (auto& timer : _timers)
            if (FAILED(_device->CreateQuery(&disjoint, &timer.disjoint)) ||
                FAILED(_device->CreateQuery(&stamp, &timer.begin)) || FAILED(_device->CreateQuery(&stamp, &timer.end)))
                return false;
        return true;
    }

    // Where the game's picture goes this present, and why.
    struct Layout
    {
        bool scale = false;
        const char* state = "native";
        UINT width = 0, height = 0; // real back buffer
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
        RECT dest {}; // of the picture, in the real back buffer
        int filter = Easu;
    };

    void Capture(const Layout& layout, ID3D11Texture2D* game, ID3D11Texture2D* back, bool scaleFailed)
    {
        uint64_t number = 0;
        UINT bytes = sizeof(number);
        const bool tagged = SUCCEEDED(game->GetPrivateData(kFrameTag, &bytes, &number)) && bytes == sizeof(number);
        if (!tagged)
            number = _presents;
        if (number < _captureFirst || number > _captureLast || !_captured.insert(number).second)
            return;
        D3D11_TEXTURE2D_DESC desc {};
        back->GetDesc(&desc);
        const bool four = desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM || desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM ||
                          desc.Format == DXGI_FORMAT_R10G10B10A2_UNORM;
        const bool usable = four && !Inject("nsr_fail_capture_format");
        desc.BindFlags = 0;
        desc.MiscFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        D3D11_MAPPED_SUBRESOURCE mapped {};
        // Why nothing was written; null = written. A picture whose scaling failed is not the add-on's picture.
        const char* reason = scaleFailed ? "scale" : !usable ? "format" : nullptr;
        if (reason == nullptr && FAILED(_device->CreateTexture2D(&desc, nullptr, &staging)))
            reason = "staging";
        if (reason == nullptr)
        {
            _context->CopyResource(staging.Get(), back);
            // Waits for the GPU: a capture run is not a timing run.
            if (FAILED(_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
                reason = "map";
            else
            {
                // Under another name until it is whole.
                const std::wstring path = _captureFolder + L"\\f" + std::to_wstring(number) + L".raw";
                const std::wstring part = path + L".part";
                bool written = false;
                FILE* file = nullptr;
                if (_wfopen_s(&file, part.c_str(), L"wb") == 0)
                {
                    written = true;
                    for (UINT y = 0; written && y < desc.Height; ++y)
                        written = !(Inject("nsr_fail_capture_write") && y == desc.Height / 2) &&
                                  fwrite(static_cast<const char*>(mapped.pData) + size_t(y) * mapped.RowPitch, 4,
                                         desc.Width, file) == desc.Width;
                    written = fclose(file) == 0 && written;
                }
                _context->Unmap(staging.Get(), 0);
                if (written)
                    written = MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
                if (!written)
                {
                    DeleteFileW(part.c_str());
                    reason = "write";
                }
            }
        }
        Log("event=addon_nativesr phase=capture result=%s frame=%llu tagged=%u present=%llu state=%s width=%u height=%u "
            "format=%u%s%s", reason == nullptr ? "ok" : "error", static_cast<unsigned long long>(number), tagged ? 1u : 0u,
            static_cast<unsigned long long>(_presents.load()), layout.state, desc.Width, desc.Height,
            static_cast<unsigned>(desc.Format), reason == nullptr ? "" : " reason=", reason == nullptr ? "" : reason);
    }

    bool GameUpscalerRuns()
    {
        const uint64_t count = AddonNgxObserver::EvaluateCount();
        if (count != _evaluates)
        {
            _evaluates = count;
            _quietPresents = 0;
            if (!_gameUpscaler && _selected == static_cast<int>(AddonNativeSR::Input::NativeSR))
                Log("event=addon_nativesr phase=game_upscaler winner=game action=not_scaling evaluates=%llu",
                    static_cast<unsigned long long>(count));
            _gameUpscaler = true;
        }
        else if (_gameUpscaler && ++_quietPresents > 60)
            _gameUpscaler = false;
        return _gameUpscaler;
    }

    Layout Decide(const SIZE& client)
    {
        Layout layout;
        const UINT gw = _sourceW != 0 ? _sourceW : _asked.BufferDesc.Width;
        const UINT gh = _sourceH != 0 ? _sourceH : _asked.BufferDesc.Height;
        layout.width = gw;
        layout.height = gh;
        layout.format = PlainFormat(_asked.BufferDesc.Format);
        layout.dest = { 0, 0, static_cast<LONG>(gw), static_cast<LONG>(gh) };
        const bool gameRuns = GameUpscalerRuns();
        if (_selected != static_cast<int>(AddonNativeSR::Input::NativeSR))
            layout.state = "input_off";
        else if (gameRuns)
            layout.state = "game_upscaler";
        else if (_failed)
            layout.state = "failed";
        else if (Inject("nsr_no_scale"))
            layout.state = "injected";
        else if (static_cast<LONG>(gw) == client.cx && static_cast<LONG>(gh) == client.cy)
            layout.state = "native";
        else
        {
            const double factor = std::min(double(client.cx) / gw, double(client.cy) / gh);
            if (factor <= 1.0)
                layout.state = "client_smaller";
            else
            {
                layout.scale = true;
                layout.state = "scaled";
                layout.width = client.cx;
                layout.height = client.cy;
                layout.format = ScaledFormat(layout.format);
                // In a window of its own size the picture fills the client area as Windows' own stretch does, so the game
                // finds the mouse where it expects it. Black bars only where the add-on converts the mouse.
                const bool fill = _stretch || !_emulating;
                const LONG w = fill ? client.cx : std::min<LONG>(client.cx, std::lround(gw * factor));
                const LONG h = fill ? client.cy : std::min<LONG>(client.cy, std::lround(gh * factor));
                const LONG x = (client.cx - w) / 2, y = (client.cy - h) / 2;
                layout.dest = { x, y, x + w, y + h };
                layout.filter = _filter;
                // EASU takes values as the eye sees them: scRGB and PQ pictures go through bicubic.
                if (layout.filter == Easu && (layout.format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
                                              _colorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020))
                    layout.filter = Bicubic;
            }
        }
        return layout;
    }

    // When the real swapchain refuses a new size, the layout becomes "the whole picture into the buffer there is".
    HRESULT Apply(Layout& layout, const SIZE& client)
    {
        const std::string wanted = std::to_string(layout.width) + "x" + std::to_string(layout.height) + "/" +
                                   std::to_string(layout.format) + "/" + std::to_string(_realFlagsWanted);
        const bool resize = layout.width != _realWidth || layout.height != _realHeight || layout.format != _realFormat ||
                            _realFlagsWanted != _realFlags;
        if (!resize)
            _refusedResize.clear(); // back at what the real swapchain already is
        if (resize && wanted != _refusedResize)
        {
            const HRESULT result =
                Inject("nsr_fail_resize") || (Inject("nsr_fail_resize_later") && _layouts > 0)
                    ? E_FAIL
                    : _real->ResizeBuffers(0, layout.width, layout.height, layout.format, _realFlagsWanted);
            if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET)
                return result;
            if (FAILED(result))
            {
                _refusedResize = wanted; // not asked again until something else is wanted
                ++_failures;
                Log("event=addon_nativesr phase=failed_later step=resize hr=0x%08X result=old_buffer",
                    static_cast<unsigned>(result));
            }
            else
            {
                _refusedResize.clear();
                _realWidth = layout.width;
                _realHeight = layout.height;
                _realFormat = layout.format;
                _realFlags = _realFlagsWanted;
                _blackFrames = Inject("nsr_black") && _layouts > 0 ? 1 << 30 : 0;
            }
        }
        if (!_refusedResize.empty())
        {
            const UINT gw = _sourceW != 0 ? _sourceW : _asked.BufferDesc.Width;
            const UINT gh = _sourceH != 0 ? _sourceH : _asked.BufferDesc.Height;
            layout.width = _realWidth;
            layout.height = _realHeight;
            layout.format = _realFormat;
            layout.dest = { 0, 0, static_cast<LONG>(_realWidth), static_cast<LONG>(_realHeight) };
            layout.scale = !_failed && (gw != _realWidth || gh != _realHeight);
            layout.filter = Bilinear;
        }
        const RECT shown = layout.scale ? layout.dest : RECT { 0, 0, client.cx, client.cy };
        _shownX = shown.left;
        _shownY = shown.top;
        _shownW = shown.right - shown.left;
        _shownH = shown.bottom - shown.top;
        _shownGameW = static_cast<int>(_asked.BufferDesc.Width);
        _shownGameH = static_cast<int>(_asked.BufferDesc.Height);
        _shownState = layout.state;
        _shownWindow = _asked.OutputWindow;
        AddonNativeSRWindow::SetDestination(_asked.OutputWindow, shown);
        const std::string key = std::string(layout.state) + std::to_string(layout.width) + "x" +
                                std::to_string(layout.height) + "/" + std::to_string(layout.filter) + "/" +
                                std::to_string(layout.dest.left) + "," + std::to_string(layout.dest.top) + "," +
                                std::to_string(layout.dest.right) + "," + std::to_string(layout.dest.bottom) + "/" +
                                std::to_string(_asked.BufferDesc.Width) + "x" + std::to_string(_asked.BufferDesc.Height);
        if (key != _layoutKey)
        {
            ReportTiming("layout_change");
            _layoutKey = key;
            ++_layouts;
            Log("event=addon_nativesr phase=layout state=%s game=%ux%u client=%ldx%ld output=%ux%u format=%u dest=%ld,%ld,%ld,%ld "
                "filter=%s sharpness=%.2f fullscreen=%u emulating=%u",
                layout.state, _asked.BufferDesc.Width, _asked.BufferDesc.Height, client.cx, client.cy, layout.width,
                layout.height, static_cast<unsigned>(layout.format), layout.dest.left, layout.dest.top, layout.dest.right,
                layout.dest.bottom, layout.scale ? kFilterNames[layout.filter] : "none", _sharpness.load(),
                _fullscreen ? 1u : 0u, _emulating ? 1u : 0u);
        }
        return S_OK;
    }

    bool CreateTexture(UINT width, UINT height, DXGI_FORMAT format, ComPtr<ID3D11Texture2D>& texture,
                       ComPtr<ID3D11ShaderResourceView>& srv, ComPtr<ID3D11UnorderedAccessView>& uav)
    {
        D3D11_TEXTURE2D_DESC desc {};
        if (texture)
        {
            texture->GetDesc(&desc);
            if (desc.Width == width && desc.Height == height && desc.Format == format)
                return true;
        }
        texture.Reset();
        srv.Reset();
        uav.Reset();
        desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        return SUCCEEDED(_device->CreateTexture2D(&desc, nullptr, &texture)) &&
               SUCCEEDED(_device->CreateShaderResourceView(texture.Get(), nullptr, &srv)) &&
               SUCCEEDED(_device->CreateUnorderedAccessView(texture.Get(), nullptr, &uav));
    }

    bool InputView(ID3D11Texture2D* game, ComPtr<ID3D11ShaderResourceView>& view)
    {
        D3D11_TEXTURE2D_DESC desc {};
        game->GetDesc(&desc);
        const DXGI_FORMAT format = PlainFormat(desc.Format);
        if (desc.Format == format && (desc.BindFlags & D3D11_BIND_SHADER_RESOURCE) != 0)
        {
            if (!_inputSrv && FAILED(_device->CreateShaderResourceView(game, nullptr, &_inputSrv)))
                return false;
        }
        else
        {
            // An sRGB buffer read through its own view would be linear: the filters want the stored values.
            if (!_inputCopy)
            {
                D3D11_TEXTURE2D_DESC own = desc;
                own.Format = format;
                own.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                own.Usage = D3D11_USAGE_DEFAULT;
                own.MiscFlags = 0;
                own.CPUAccessFlags = 0;
                _inputSrv.Reset();
                if (FAILED(_device->CreateTexture2D(&own, nullptr, &_inputCopy)) ||
                    FAILED(_device->CreateShaderResourceView(_inputCopy.Get(), nullptr, &_inputSrv)))
                    return false;
            }
            _context->CopyResource(_inputCopy.Get(), game);
        }
        view = _inputSrv;
        return true;
    }

    bool Constants(const void* data, size_t size)
    {
        D3D11_MAPPED_SUBRESOURCE mapped {};
        if (FAILED(_context->Map(_constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            return false;
        memset(mapped.pData, 0, 256);
        memcpy(mapped.pData, data, size);
        _context->Unmap(_constants.Get(), 0);
        return true;
    }

    void Run(ID3D11ComputeShader* shader, ID3D11ShaderResourceView* input, ID3D11UnorderedAccessView* output, UINT width,
             UINT height, UINT group)
    {
        ID3D11UnorderedAccessView* noUav = nullptr;
        ID3D11ShaderResourceView* noSrv = nullptr;
        _context->CSSetShader(shader, nullptr, 0);
        _context->CSSetConstantBuffers(0, 1, _constants.GetAddressOf());
        _context->CSSetSamplers(0, 1, _sampler.GetAddressOf());
        _context->CSSetShaderResources(0, 1, &input);
        _context->CSSetUnorderedAccessViews(0, 1, &output, nullptr);
        _context->Dispatch((width + group - 1) / group, (height + group - 1) / group, 1);
        _context->CSSetUnorderedAccessViews(0, 1, &noUav, nullptr);
        _context->CSSetShaderResources(0, 1, &noSrv);
    }

    // Game picture -> the real back buffer's destination rectangle. Runs inside the add-on's own context state.
    bool Scale(const Layout& layout, ID3D11Texture2D* game, ID3D11Texture2D* back)
    {
        static std::atomic<int> scaledSoFar = 0;
        if (Fails("present") && ++scaledSoFar > 100)
            return false;
        const UINT w = layout.dest.right - layout.dest.left, h = layout.dest.bottom - layout.dest.top;
        const UINT inW = _sourceW != 0 ? _sourceW : _asked.BufferDesc.Width;
        const UINT inH = _sourceH != 0 ? _sourceH : _asked.BufferDesc.Height;
        ComPtr<ID3D11ShaderResourceView> input;
        if (!InputView(game, input) || !CreateTexture(w, h, layout.format, _scaledTexture, _scaledSrv, _scaledUav))
            return false;
        if (layout.filter == Bicubic)
        {
            const ScaleConstants constants { static_cast<int>(inW), static_cast<int>(inH), static_cast<int>(w),
                                             static_cast<int>(h) };
            if (!Constants(&constants, sizeof(constants)))
                return false;
            Run(_bicubic.Get(), input.Get(), _scaledUav.Get(), w, h, 16);
        }
        else
        {
            UpscaleShaderConstants constants {};
            D3D11_TEXTURE2D_DESC desc {};
            game->GetDesc(&desc);
            FsrEasuCon(constants.const0, constants.const1, constants.const2, constants.const3, static_cast<float>(inW),
                       static_cast<float>(inH), static_cast<float>(desc.Width), static_cast<float>(desc.Height),
                       static_cast<float>(w), static_cast<float>(h));
            // Inside the radius the shader runs EASU, outside plain bilinear.
            constants.squaredRadius = layout.filter == Easu ? UINT32_MAX : 0;
            if (!Constants(&constants, sizeof(constants)))
                return false;
            Run(_easu.Get(), input.Get(), _scaledUav.Get(), w, h, 16);
        }
        ID3D11Texture2D* result = _scaledTexture.Get();
        const float sharpness = _sharpness;
        if (layout.filter != Bilinear && sharpness > 0.0f)
        {
            if (!CreateTexture(w, h, layout.format, _sharpTexture, _sharpSrv, _sharpUav))
                return false;
            SharpenConstants constants {};
            constants.sharpness = sharpness;
            constants.width = static_cast<int>(w);
            constants.height = static_cast<int>(h);
            if (!Constants(&constants, sizeof(constants)))
                return false;
            Run(_rcas.Get(), _scaledSrv.Get(), _sharpUav.Get(), w, h, 16);
            result = _sharpTexture.Get();
        }
        if (w != layout.width || h != layout.height)
        {
            // Black bars; a flip model buffer holds nothing from one present to the next.
            ComPtr<ID3D11RenderTargetView> target;
            if (FAILED(_device->CreateRenderTargetView(back, nullptr, &target)))
                return false;
            const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
            _context->ClearRenderTargetView(target.Get(), black);
        }
        _context->CopySubresourceRegion(back, 0, layout.dest.left, layout.dest.top, 0, result, 0, nullptr);
        return true;
    }

    // GPU time of the whole pass, read some presents later; never waited for.
    void CollectTiming()
    {
        for (auto& timer : _timers)
        {
            if (!timer.pending)
                continue;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint {};
            UINT64 begin = 0, end = 0;
            if (_context->GetData(timer.disjoint.Get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
                _context->GetData(timer.begin.Get(), &begin, sizeof(begin), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
                _context->GetData(timer.end.Get(), &end, sizeof(end), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
                continue;
            timer.pending = false;
            if (disjoint.Disjoint || disjoint.Frequency == 0)
                continue;
            const double us = double(end - begin) * 1e6 / double(disjoint.Frequency);
            _timeSum += us;
            _timeMax = std::max(_timeMax, us);
            if (++_timeCount >= 1000)
                ReportTiming("interval");
        }
    }

    void ReportTiming(const char* reason)
    {
        if (_timeCount != 0)
            Log("event=addon_nativesr phase=timing reason=%s samples=%u gpu_us_avg=%.1f gpu_us_max=%.1f", reason, _timeCount,
                _timeSum / _timeCount, _timeMax);
        _timeCount = 0;
        _timeSum = _timeMax = 0;
    }

    HRESULT Show(UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS*)
    {
        if ((flags & DXGI_PRESENT_TEST) != 0)
            return _real->Present(sync, flags);
        ++_presents;
        const HWND window = _asked.OutputWindow;
        // "Fill the screen": a window of the game's own size gets the emulation of fullscreen, and gives it back.
        if (!_fullscreen)
        {
            const bool wanted = _fill && _selected == static_cast<int>(AddonNativeSR::Input::NativeSR);
            if (!wanted || GetForegroundWindow() != window)
                _fillRefusedAt = 0;
            if (wanted && !_emulating && !IsIconic(window))
            {
                const SIZE client = ClientSize(window);
                const bool refusedLately = _fillRefusedAt != 0 && GetTickCount64() - _fillRefusedAt < 5000 &&
                                           client.cx == _fillRefusedSize.cx && client.cy == _fillRefusedSize.cy;
                if (!refusedLately && client.cx == static_cast<LONG>(_asked.BufferDesc.Width) &&
                    client.cy == static_cast<LONG>(_asked.BufferDesc.Height) && !EnterEmulation(false))
                {
                    _fillRefusedAt = GetTickCount64();
                    _fillRefusedSize = client;
                }
            }
            else if (!wanted && _emulating)
            {
                _emulating = false;
                AddonNativeSRWindow::Leave();
            }
        }
        const SIZE client = ClientSize(window);
        if (client.cx != _lastClient.cx || client.cy != _lastClient.cy)
        {
            _lastClient = client;
            LeaveExclusive();
        }
        if (client.cx > 0 && client.cy > 0)
        {
            const Lock lock(_protect.Get());
            Layout layout = Decide(client);
            HRESULT result = Apply(layout, client);
            if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET)
            {
                Fail("resize", result);
                return result;
            }
            {
                ComPtr<ID3D11Texture2D> game, back;
                result = _hidden->GetBuffer(0, IID_PPV_ARGS(&game));
                if (SUCCEEDED(result))
                    result = _real->GetBuffer(0, IID_PPV_ARGS(&back));
                bool scaleFailed = false;
                if (FAILED(result))
                    Fail("buffers", result);
                else if (_blackFrames > 0)
                    --_blackFrames; // test only
                else if (layout.scale)
                {
                    CollectTiming();
                    auto& timer = _timers[_timer];
                    const bool timed = !timer.pending;
                    if (timed)
                    {
                        _context->Begin(timer.disjoint.Get());
                        _context->End(timer.begin.Get());
                    }
                    bool ok;
                    {
                        AddonD3D11State::Scope scope(_context1.Get(), _state.Get());
                        ok = Scale(layout, game.Get(), back.Get());
                    }
                    if (timed)
                    {
                        _context->End(timer.end.Get());
                        _context->End(timer.disjoint.Get());
                        timer.pending = true;
                        _timer = (_timer + 1) % std::size(_timers);
                    }
                    if (ok)
                        ++_scaled;
                    else
                    {
                        scaleFailed = true;
                        Fail("scale", E_FAIL); // the next present takes the plain path
                    }
                }
                else
                {
                    D3D11_TEXTURE2D_DESC from {}, to {};
                    game->GetDesc(&from);
                    back->GetDesc(&to);
                    if (from.Width == to.Width && from.Height == to.Height)
                        _context->CopyResource(back.Get(), game.Get());
                    else // a source size smaller than the buffer
                    {
                        const D3D11_BOX box { 0, 0, 0, std::min(from.Width, to.Width), std::min(from.Height, to.Height), 1 };
                        _context->CopySubresourceRegion(back.Get(), 0, 0, 0, 0, game.Get(), 0, &box);
                    }
                    ++_plain;
                }
                if (!_captureFolder.empty() && SUCCEEDED(result))
                    Capture(layout, game.Get(), back.Get(), scaleFailed);
            }
        }
        return PresentReal(sync, flags);
    }

    // The add-on never makes the real swapchain exclusive: only DXGI's own Alt+Enter can, when the game gives the window
    // back to it (MakeWindowAssociation). Then presents with tearing fail and the release is not allowed.
    void LeaveExclusive()
    {
        BOOL exclusive = FALSE;
        if (FAILED(_real->GetFullscreenState(&exclusive, nullptr)) || !exclusive ||
            !AddonNativeSRWindow::Responds(_asked.OutputWindow))
            return;
        const HRESULT result = _real->SetFullscreenState(FALSE, nullptr);
        _tearingRefused = false;
        Log("event=addon_nativesr phase=exclusive_undone hr=0x%08X", static_cast<unsigned>(result));
    }

    // With tearing allowed, a present that does not wait for the screen says so: a flip model swapchain is otherwise held
    // at (buffers - 1) pictures per refresh, which the game's own blt or flip swapchain was not.
    HRESULT PresentReal(UINT sync, UINT flags)
    {
        if (sync != 0 || !Tearing() || _tearingRefused)
            return _real->Present(sync, flags);
        const HRESULT result = _real->Present(0, flags | DXGI_PRESENT_ALLOW_TEARING);
        if (result != DXGI_ERROR_INVALID_CALL)
            return result;
        _tearingRefused = true;
        Log("event=addon_nativesr phase=tearing result=refused hr=0x%08X action=present_without",
            static_cast<unsigned>(result));
        LeaveExclusive(); // if that is the reason, tearing comes back
        return _real->Present(0, flags & ~DXGI_PRESENT_ALLOW_TEARING);
    }

    // The game's multithread protection covers one call at a time: our block keeps the context for itself.
    class Lock
    {
      public:
        explicit Lock(ID3D11Multithread* protect)
            : _protect(protect != nullptr && protect->GetMultithreadProtected() ? protect : nullptr)
        {
            if (_protect != nullptr)
                _protect->Enter();
        }
        ~Lock()
        {
            if (_protect != nullptr)
                _protect->Leave();
        }
        Lock(const Lock&) = delete;
        Lock& operator=(const Lock&) = delete;

      private:
        ID3D11Multithread* _protect;
    };

    void Fail(const char* step, HRESULT code)
    {
        ++_failures;
        if (_failed)
            return;
        _failed = true;
        Log("event=addon_nativesr phase=failed_later step=%s hr=0x%08X result=plain_stretch", step, static_cast<unsigned>(code));
    }

    std::set<uint64_t> _captured; // frame numbers already written

    struct Timer
    {
        ComPtr<ID3D11Query> disjoint, begin, end;
        bool pending = false;
    };

    volatile ULONG _references = 1;
    ComPtr<ID3D11Device> _device;
    ComPtr<ID3D11DeviceContext> _context;
    ComPtr<ID3D11DeviceContext1> _context1;
    ComPtr<ID3DDeviceContextState> _state;
    DXGI_SWAP_CHAIN_DESC _asked {};
    ComPtr<IDXGISwapChain> _hidden;
    ComPtr<IDXGISwapChain4> _real;
    UINT _realWidth = 0, _realHeight = 0, _realFlags = 0, _realFlagsWanted = 0;
    UINT _targetW = 0, _targetH = 0;
    bool _tearingRefused = false;
    SIZE _lastClient {};
    ComPtr<ID3D11Multithread> _protect;
    DXGI_FORMAT _realFormat = DXGI_FORMAT_UNKNOWN;
    DXGI_COLOR_SPACE_TYPE _colorSpace = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    UINT _sourceW = 0, _sourceH = 0;
    bool _published = false;
    ULONGLONG _fillRefusedAt = 0; // "Fill the screen" refused then, for a client of this size
    SIZE _fillRefusedSize {};
    std::string _refusedResize; // what the real swapchain would not become
    bool _fullscreen = false, _emulating = false, _failed = false, _gameUpscaler = false;
    int _blackFrames = 0;
    unsigned _layouts = 0, _quietPresents = 0;
    uint64_t _evaluates = 0;
    std::string _layoutKey;
    ComPtr<ID3D11ComputeShader> _easu, _bicubic, _rcas;
    ComPtr<ID3D11Buffer> _constants;
    ComPtr<ID3D11SamplerState> _sampler;
    ComPtr<ID3D11Texture2D> _inputCopy, _scaledTexture, _sharpTexture;
    ComPtr<ID3D11ShaderResourceView> _inputSrv, _scaledSrv, _sharpSrv;
    ComPtr<ID3D11UnorderedAccessView> _scaledUav, _sharpUav;
    Timer _timers[4];
    size_t _timer = 0;
    unsigned _timeCount = 0;
    double _timeSum = 0, _timeMax = 0;

  public:
    void SetRealFlags(UINT flags) { _realFlags = _realFlagsWanted = flags; }
};

// Why this swapchain is left alone, or nullptr.
const char* SkipReason(const DXGI_SWAP_CHAIN_DESC& desc)
{
    const HWND window = desc.OutputWindow;
    if (window == nullptr || !IsWindow(window))
        return "no_window";
    const bool visible = IsWindowVisible(window) != FALSE;
    if (!visible && (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0)
        return "hidden_window";
    const SIZE client = ClientSize(window);
    if (!IsIconic(window) && (client.cx < 320 || client.cy < 200))
        return visible ? "small_window" : "hidden_window";
    if (desc.BufferDesc.Width < 64 || desc.BufferDesc.Height < 64)
        return "tiny";
    if ((desc.BufferUsage & DXGI_USAGE_RENDER_TARGET_OUTPUT) == 0)
        return "not_render_target";
    if (desc.SampleDesc.Count > 1)
        return "msaa";
    if (PlainFormat(desc.BufferDesc.Format) == DXGI_FORMAT_UNKNOWN)
        return "format";
    return nullptr;
}

// Returns the wrapper, or nullptr with step / code saying what failed; nothing is left behind.
IDXGISwapChain4* Build(IDXGIFactory* factory, ID3D11Device* device, const DXGI_SWAP_CHAIN_DESC& desc, const char*& step,
                       HRESULT& code)
{
    ComPtr<IDXGISwapChain> hidden, real;
    ComPtr<IDXGISwapChain4> real4;
    NativeSwapChain* wrapper = nullptr;
    try
    {
        step = "hidden_window";
        code = E_FAIL;
        const HWND window = Fails(step) ? nullptr : AddonSwapchainHook::HiddenWindow();
        if (window == nullptr)
            return nullptr;

        step = "hidden_swapchain";
        DXGI_SWAP_CHAIN_DESC own = desc;
        own.OutputWindow = window;
        own.Windowed = TRUE;
        own.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; // never presented; keeps every view a back buffer allows
        own.BufferCount = 1;
        own.BufferUsage |= DXGI_USAGE_SHADER_INPUT;
        own.Flags = HiddenFlags(desc.Flags);
        code = Fails(step) ? E_FAIL : _createSwapChain(factory, device, &own, &hidden);
        if (FAILED(code))
            return nullptr;

        step = "real_swapchain";
        DXGI_SWAP_CHAIN_DESC shown = desc;
        shown.Windowed = TRUE;
        shown.BufferDesc.Format = PlainFormat(desc.BufferDesc.Format);
        shown.BufferDesc.RefreshRate = {};
        shown.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        shown.BufferCount = std::max<UINT>(desc.BufferCount, 2);
        shown.SwapEffect =
            desc.SwapEffect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL || desc.SwapEffect == DXGI_SWAP_EFFECT_SEQUENTIAL
                ? DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL
                : DXGI_SWAP_EFFECT_FLIP_DISCARD;
        shown.Flags = RealFlags(desc.Flags);
        ComPtr<IDXGIFactory5> factory5;
        BOOL tearing = FALSE;
        if (SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory5))) &&
            SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof(tearing))) &&
            tearing && !Inject("nsr_no_tearing"))
            shown.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        code = Fails(step) ? E_FAIL : _createSwapChain(factory, device, &shown, &real);
        if (FAILED(code))
            return nullptr;
        {
            std::lock_guard lock(_wrappedMutex);
            _flipWindows.insert(desc.OutputWindow);
        }
        factory->MakeWindowAssociation(desc.OutputWindow, DXGI_MWA_NO_ALT_ENTER); // DXGI must not switch it to exclusive

        step = "swapchain4";
        code = Fails(step) ? E_FAIL : real.As(&real4);
        if (FAILED(code))
            return nullptr;

        step = "wrapper";
        code = E_FAIL;
        if (Fails("exception"))
            throw 1;
        if (Fails(step))
            return nullptr;
        wrapper = new NativeSwapChain(device, desc, hidden.Get(), real4.Get());
        wrapper->SetRealFlags(shown.Flags);
        step = "resources";
        if (!wrapper->Prepare())
        {
            wrapper->Release();
            return nullptr;
        }
        step = "none";
        code = S_OK;
        return wrapper;
    }
    catch (...)
    {
        code = E_UNEXPECTED;
        if (wrapper != nullptr)
            wrapper->Release();
        return nullptr;
    }
}

IDXGISwapChain4* TryCreate(IDXGIFactory* factory, IUnknown* device, DXGI_SWAP_CHAIN_DESC desc, const char* other)
{
    ComPtr<ID3D11Device> d3d11;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&d3d11))))
        return nullptr; // another API
    {
        std::lock_guard lock(_devicesMutex);
        if (std::find(_devices.begin(), _devices.end(), Identity(device)) == _devices.end())
            other = "untracked_device";
    }
    if (desc.OutputWindow != nullptr && (desc.BufferDesc.Width == 0 || desc.BufferDesc.Height == 0))
    {
        const SIZE client = SeenSize(desc.OutputWindow);
        if (desc.BufferDesc.Width == 0)
            desc.BufferDesc.Width = client.cx;
        if (desc.BufferDesc.Height == 0)
            desc.BufferDesc.Height = client.cy;
    }
    const char* skip = other != nullptr ? other : SkipReason(desc);
    std::unique_lock lock(_wrappedMutex);
    if (skip == nullptr && _creating)
        skip = "concurrent_creation";
    if (skip == nullptr && _wrapped != nullptr)
        skip = "already_wrapped";
    if (skip != nullptr)
    {
        Log("event=addon_nativesr phase=skip reason=%s width=%u height=%u", skip, desc.BufferDesc.Width,
            desc.BufferDesc.Height);
        return nullptr;
    }

    const char* step = "query_d3d11";
    HRESULT code = E_FAIL;
    _creating = true; // Build talks to the window: nothing is locked meanwhile
    lock.unlock();
    _building = true;
    IDXGISwapChain4* wrapper = Fails(step) ? nullptr : Build(factory, d3d11.Get(), desc, step, code);
    _building = false;
    lock.lock();
    _creating = false;
    if (wrapper == nullptr)
    {
        Log("event=addon_nativesr phase=failed step=%s hr=0x%08X result=normal_swapchain", step, static_cast<unsigned>(code));
        ComPtr<ID3D11DeviceContext> context;
        d3d11->GetImmediateContext(&context);
        context->Flush(); // a flip model swapchain released just now still holds the window
        return nullptr;
    }
    _wrapped = desc.OutputWindow;
    static_cast<NativeSwapChain*>(wrapper)->Publish();
    Log("event=addon_nativesr phase=created width=%u height=%u format=%u buffers=%u windowed=%u swap_effect=%u flags=0x%X "
        "window=0x%llX wrapper=0x%llX tearing=%u",
        desc.BufferDesc.Width, desc.BufferDesc.Height, static_cast<unsigned>(desc.BufferDesc.Format), desc.BufferCount,
        desc.Windowed ? 1u : 0u, static_cast<unsigned>(desc.SwapEffect), desc.Flags,
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(desc.OutputWindow)),
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(wrapper)),
        static_cast<NativeSwapChain*>(wrapper)->Tearing() ? 1u : 0u);
    lock.unlock();
    if (!desc.Windowed)
        static_cast<NativeSwapChain*>(wrapper)->EnterEmulation(true);
    return wrapper;
}

// A blt model swapchain for a window that had our flip model one would show nothing: true when made flip model.
bool MakeFlip(HWND window, DXGI_SWAP_EFFECT& effect, UINT& buffers, DXGI_FORMAT format, UINT samples)
{
    if ((effect != DXGI_SWAP_EFFECT_DISCARD && effect != DXGI_SWAP_EFFECT_SEQUENTIAL) || window == nullptr)
        return false;
    {
        std::lock_guard lock(_wrappedMutex);
        if (!_flipWindows.contains(window))
            return false;
        if (_wrapped == window)
        {
            // Windows gives a window one flip model swapchain, and a blt model one beside or after it shows nothing.
            Log("event=addon_nativesr phase=fallback result=blt_may_not_show reason=old_swapchain_still_alive format=%u",
                static_cast<unsigned>(format));
            return false;
        }
    }
    if (samples > 1 || PlainFormat(format) != format)
    {
        Log("event=addon_nativesr phase=fallback result=blt_may_not_show reason=%s format=%u",
            samples > 1 ? "msaa_has_no_flip_model" : "format_has_no_flip_model", static_cast<unsigned>(format));
        return false;
    }
    effect = effect == DXGI_SWAP_EFFECT_DISCARD ? DXGI_SWAP_EFFECT_FLIP_DISCARD : DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    buffers = std::max<UINT>(buffers, 2);
    Log("event=addon_nativesr phase=fallback result=flip_model reason=window_was_wrapped");
    return true;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChain(IDXGIFactory* self, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                              IDXGISwapChain** out)
{
    if (!_requested || _building || device == nullptr || desc == nullptr || out == nullptr)
        return _createSwapChain(self, device, desc, out);
    if (IDXGISwapChain4* wrapper = TryCreate(self, device, *desc, nullptr))
    {
        *out = wrapper;
        return S_OK;
    }
    DXGI_SWAP_CHAIN_DESC flip = *desc;
    if (MakeFlip(flip.OutputWindow, flip.SwapEffect, flip.BufferCount, flip.BufferDesc.Format, flip.SampleDesc.Count))
    {
        flip.Flags &= ~DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
        const HRESULT result = _createSwapChain(self, device, &flip, out);
        if (SUCCEEDED(result))
            return result;
    }
    return _createSwapChain(self, device, desc, out);
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForHwnd(IDXGIFactory2* self, IUnknown* device, HWND window,
                                                     const DXGI_SWAP_CHAIN_DESC1* desc,
                                                     const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
                                                     IDXGIOutput* output, IDXGISwapChain1** out)
{
    if (!_requested || _building || device == nullptr || desc == nullptr || out == nullptr)
        return _createSwapChainForHwnd(self, device, window, desc, fullscreen, output, out);
    // Stereo, alpha modes and a restricted output have no place in the wrapper. DXGI_SCALING_NONE shows the picture unscaled
    // by design: left alone as well.
    const char* other = desc->Stereo                             ? "stereo"
                        : output != nullptr                      ? "restricted_output"
                        : desc->Scaling != DXGI_SCALING_STRETCH ? "scaling"
                        : desc->AlphaMode != DXGI_ALPHA_MODE_UNSPECIFIED && desc->AlphaMode != DXGI_ALPHA_MODE_IGNORE
                            ? "alpha_mode"
                            : nullptr;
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
    if (IDXGISwapChain4* wrapper = TryCreate(self, device, legacy, other))
    {
        *out = wrapper;
        return S_OK;
    }
    DXGI_SWAP_CHAIN_DESC1 flip = *desc;
    if (MakeFlip(window, flip.SwapEffect, flip.BufferCount, flip.Format, flip.SampleDesc.Count))
    {
        flip.Flags &= ~DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
        const HRESULT result = _createSwapChainForHwnd(self, device, window, &flip, fullscreen, output, out);
        if (SUCCEEDED(result))
            return result;
    }
    return _createSwapChainForHwnd(self, device, window, desc, fullscreen, output, out);
}

std::string Setting(const wchar_t* environment)
{
    const std::wstring value = AddonSettings::Value(environment);
    return std::string(value.begin(), value.end());
}
} // namespace

namespace AddonNativeSR
{
Input Selected()
{
    const std::string value = Setting(L"OPTISCALER_ADDON_UPSCALER_INPUT");
    return _stricmp(value.c_str(), "NativeSR") == 0 ? Input::NativeSR
           : _stricmp(value.c_str(), "Game") == 0   ? Input::Game
                                                    : Input::Auto;
}

void Reload()
{
    _selected = static_cast<int>(Selected());
    const std::string filter = Setting(L"OPTISCALER_ADDON_NATIVESR_FILTER");
    _filter = _stricmp(filter.c_str(), "bilinear") == 0  ? Bilinear
              : _stricmp(filter.c_str(), "bicubic") == 0 ? Bicubic
                                                         : Easu;
    const std::string sharpness = Setting(L"OPTISCALER_ADDON_NATIVESR_SHARPNESS");
    _sharpness = sharpness.empty() ? 0.25f : std::clamp(static_cast<float>(atof(sharpness.c_str())), 0.0f, 1.0f);
    _stretch = _stricmp(Setting(L"OPTISCALER_ADDON_NATIVESR_ASPECT").c_str(), "stretch") == 0;
    _fill = Setting(L"OPTISCALER_ADDON_NATIVESR_FILL") == "1";
}

void Initialize(LogFn log, HMODULE reshade, bool frameGenerationRequested)
{
    _log = log;
    _reshade = reshade;
    _requested = false;
    Reload();
    const std::string value = Setting(L"OPTISCALER_ADDON_UPSCALER_INPUT");
    if (value.empty())
        return;
    if (Selected() != Input::NativeSR)
    {
        Log("event=addon_nativesr phase=config input=%s", kInputs[_selected].value);
        return;
    }
    if (frameGenerationRequested)
    {
        Log("event=addon_nativesr phase=config input=NativeSR result=refused reason=frame_generation_requested");
        return;
    }
    _requested = true;
    CaptureSettings();
    Log("event=addon_nativesr phase=config input=NativeSR result=on filter=%s sharpness=%.2f aspect=%s fill=%u",
        kFilterNames[_filter], _sharpness.load(), _stretch ? "stretch" : "keep", _fill ? 1u : 0u);
}

bool Started() { return _requested; }

std::string Status()
{
    if (!_requested)
        return Selected() == Input::NativeSR ? "NativeSR: applies the next time the game starts (not with frame generation)"
                                             : "";
    char text[160] {};
    sprintf_s(text, "NativeSR: %s, %dx%d -> %dx%d", _shownState.load(), _shownGameW.load(), _shownGameH.load(), _shownW.load(),
              _shownH.load());
    return text;
}

bool MapClientToGame(HWND window, float& x, float& y)
{
    // While fullscreen is emulated, ReShade's positions already carry the bars (AddonNativeSRWindow): the caller's own
    // proportion over the whole client area is then right.
    if (window == nullptr || window != _shownWindow || AddonNativeSRWindow::Active(window) || _shownW <= 0 || _shownH <= 0)
        return false;
    x = (x - _shownX) * _shownGameW / _shownW;
    y = (y - _shownY) * _shownGameH / _shownH;
    return true;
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
    std::lock_guard installLock(_installMutex);
    if (_installed10 && _installed15)
        return;
    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    ComPtr<IDXGIFactory2> factory2;
    HRESULT result = device->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
    if (SUCCEEDED(result))
        result = dxgiDevice->GetAdapter(&adapter);
    if (SUCCEEDED(result))
        result = adapter->GetParent(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(result))
    {
        void** vtable = *reinterpret_cast<void***>(factory.Get());
        if (_vtable == nullptr || _vtable == vtable) // one set of originals
        {
            _vtable = vtable;
            AddonSwapchainHook::Install(&vtable[kSlotCreateSwapChain], reinterpret_cast<void*>(&HookCreateSwapChain),
                                        _createSwapChain, _installed10);
            if (_installed10 && SUCCEEDED(factory.As(&factory2)) &&
                *reinterpret_cast<void***>(factory2.Get()) == vtable)
                AddonSwapchainHook::Install(&vtable[kSlotCreateSwapChainForHwnd],
                                            reinterpret_cast<void*>(&HookCreateSwapChainForHwnd), _createSwapChainForHwnd,
                                            _installed15);
        }
    }
    if (_installed10)
    {
        // The wrapper's table and the window procedure live in this module.
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           reinterpret_cast<LPCWSTR>(&Selected), &self);
    }
    Log("event=addon_nativesr phase=hook result=%s hr=0x%08X slot10=%u slot15=%u", _installed10 ? "ok" : "error",
        static_cast<unsigned>(result), _installed10 ? 1u : 0u, _installed15 ? 1u : 0u);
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
    {
        std::lock_guard lock(_logMutex);
        _log = nullptr;
        return;
    }
    bool restored = false;
    {
        std::lock_guard lock(_installMutex);
        if (_vtable != nullptr)
        {
            AddonSwapchainHook::Restore(&_vtable[kSlotCreateSwapChain], reinterpret_cast<void*>(&HookCreateSwapChain),
                                        reinterpret_cast<void*>(_createSwapChain), _installed10);
            AddonSwapchainHook::Restore(&_vtable[kSlotCreateSwapChainForHwnd],
                                        reinterpret_cast<void*>(&HookCreateSwapChainForHwnd),
                                        reinterpret_cast<void*>(_createSwapChainForHwnd), _installed15);
        }
        restored = !_installed10 && !_installed15;
        if (restored)
            _vtable = nullptr;
    }
    Log("event=addon_nativesr phase=unhooked result=%s", restored ? "ok" : "taken_over");
    // A swapchain the game still holds stays a wrapper: from now on it only stretches.
    _selected = static_cast<int>(Input::Auto);
    _requested = false;
    Log("event=addon_nativesr phase=summary presents=%llu scaled=%llu plain=%llu failures=%llu wrapper_alive=%u",
        static_cast<unsigned long long>(_presents.load()), static_cast<unsigned long long>(_scaled.load()),
        static_cast<unsigned long long>(_plain.load()), static_cast<unsigned long long>(_failures.load()),
        _wrapped != nullptr ? 1u : 0u);
    std::lock_guard lock(_logMutex);
    _log = nullptr;
}
} // namespace AddonNativeSR
#endif
