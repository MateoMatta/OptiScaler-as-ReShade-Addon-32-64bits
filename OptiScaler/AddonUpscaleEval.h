#pragma once

// E1.11b: opt-in evaluation of the add-on's own native FSR 2.2 DX11 feature with the resources seen by the E1.8b NGX observer
// (add-on frontend only). Enabled only by OPTISCALER_ADDON_UPSCALE_EVAL=1, and only with the E1.10 core init
// (OPTISCALER_ADDON_CORE_INIT=1) and the observer (OPTISCALER_ADDON_NGX_OBSERVE=1); with the variable unset nothing is created,
// called or logged.
//
// Where: in the observer hook, AFTER the demo's original evaluate returned, once per demo evaluate, on the context the hook
// received. The add-on fills its OWN parameter block and writes to its OWN output texture, which is never presented and never
// bound to a demo resource. The D3D11 context state is NOT saved/restored here (that is E1.11c); sampled frames only record which
// state differs before/after (event=addon_upscale_state).
// Declared test mode: on evaluates 120, 240, 480, 960 and 1920 the output is pre-filled with a sentinel, then output, color and
// the demo's DLSS output are copied to staging and measured (event=addon_upscale). On evaluate 360 a second feature with uniform
// add-on inputs runs the constant-input control (event=addon_upscale_control).
// Lifetime: the feature is recreated when render size, output size or create flags change; on the first evaluate failure or
// backend-change request it is released and nothing else runs. No IFeature* is stored (the core can destroy it).
// Release: on ReShade destroy_swapchain (resize=false) / destroy_device, on the render thread while the device is alive.
#if defined(OPTISCALER_RESHADE_ADDON)
namespace AddonUpscaleEval
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable and registers the observer consumer. Returns true when enabled.
bool Initialize(LogFn log);

// Releases the features, textures and the NGX layer (no-op when nothing is held). reason is logged.
void OnDeviceGoingAway(const char* reason);

// Releases anything still held and logs the summary line. Safe to call when disabled.
void Shutdown();
} // namespace AddonUpscaleEval
#endif
