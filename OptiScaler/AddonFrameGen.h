#pragma once

// E1.14b2: DX12 frame generation inside the ReShade add-on, for DX11 applications (add-on frontend only).
// Enabled only by OPTISCALER_ADDON_FG=<output>[+<nvngx replacement>] (OptiScaler.ini names; test entry), and only with the core init active. With the variable unset
// nothing is hooked, created or logged.
//
// How: in the add-on's init_device (D3D11), CreateSwapChain (slot 10) and CreateSwapChainForHwnd (slot 15) of the ORIGINAL DXGI
// factory's vtable are replaced. ReShade calls those from its own factory proxy with the original device, then wraps whatever comes
// back, so its effects and panel are drawn on the base frame, before frame generation. For the application's window the hook builds
// what the proxy frontend builds: a DX11 swapchain on a hidden window, a DX12 frame generation swapchain on the application's window
// and a Dx11wDx12SC that copies one into the other. Any failure returns the application's normal swapchain.
#if defined(OPTISCALER_RESHADE_ADDON)
namespace AddonFrameGen
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable. Returns true when frame generation was asked for and can be tried.
bool Initialize(LogFn log);
bool IsRequested();

// ReShade init_device of a D3D11 device; nativeDevice = its original ID3D11Device.
void OnInitDevice(void* nativeDevice);
// ReShade destroy_device of a D3D11 device.
void OnDestroyDevice(void* nativeDevice);

// The application is about to shut NGX down (called before it does).
void OnHostNgxShutdown();
// The add-on's upscaler ran for the game image (NGX is up).
void OnEvaluated();

// A present of the frame generation swapchain reads the upscaler's feature (State::currentFeature) inside a read scope; its
// deletion, on whatever thread, is inside a write scope. Write scopes do nothing while frame generation is off.
struct FeatureReadScope
{
    FeatureReadScope();
    ~FeatureReadScope();
    FeatureReadScope(const FeatureReadScope&) = delete;
};
struct FeatureWriteScope
{
    FeatureWriteScope();
    ~FeatureWriteScope();
    FeatureWriteScope(const FeatureWriteScope&) = delete;

  private:
    bool _locked;
};

// Counted for the summary line at shutdown: DX11 to DX12 copies of the frame, and calls of the frame generator.
void CountCopy(bool ok);
void CountDispatch(bool ok);
// FSR FG has no query for its maximum: what its library asks the dispatch callback to generate.
void CountOffered(unsigned generatedFrames);

// Declared test mode fg_live (no panel option until E1.14e2): frames generated per program frame from the next present on,
// at most what the generator offers. With fg_live_ignore nothing is changed (the harness' negative control).
void TestSetFrames(int frames);

// Restores the factory vtable and drops the frame generation input resources. Safe to call when disabled.
void Shutdown();
} // namespace AddonFrameGen
#endif
