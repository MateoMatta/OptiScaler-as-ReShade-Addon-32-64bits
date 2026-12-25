#pragma once

// E1.11b: opt-in evaluation of the add-on's own native FSR 2.2 DX11 feature with the resources seen by the E1.8b NGX observer
// (add-on frontend only). Enabled only by OPTISCALER_ADDON_UPSCALE_EVAL=1, and only with the E1.10 core init
// (OPTISCALER_ADDON_CORE_INIT=1) and the observer (OPTISCALER_ADDON_NGX_OBSERVE=1); with the variable unset nothing is created,
// called or logged.
//
// Where: in the observer hook, AFTER the demo's original evaluate returned, once per demo evaluate, on the context the hook
// received. The add-on fills its OWN parameter block and writes to its OWN output texture, which is never presented and never
// bound to a demo resource.
// E1.11c: all of that work (creation, evaluate, readbacks, control, release on destroy_swapchain) runs in a private D3D11 context
// state (AddonD3D11State), so the caller's state is left as it was, also when the work fails or throws. Creation, sampled
// evaluates, control and release log event=addon_upscale_state (full fingerprint before/after). Test modes, all off by default:
// OPTISCALER_ADDON_UPSCALE_STATE_SENTINEL=1 (the probed sections are entered with add-on sentinels bound),
// OPTISCALER_ADDON_UPSCALE_STATE_NO_RESTORE=1 (negative control: no isolation),
// OPTISCALER_ADDON_UPSCALE_EVAL_INJECT=fail|throw (failure / exception on evaluate 240).
// Declared test mode: on evaluates 120, 240, 480, 960 and 1920 the output is pre-filled with a sentinel, then output, color and
// the demo's DLSS output are copied to staging and measured (event=addon_upscale). On evaluate 360 a second feature with uniform
// add-on inputs runs the constant-input control (event=addon_upscale_control).
// Lifetime: the feature is recreated when render size, output size or create flags change; on the first evaluate failure or
// backend-change request it is released and nothing else runs. No IFeature* is stored (the core can destroy it).
// Release: on ReShade destroy_swapchain (resize=false) / destroy_device, on the render thread while the device is alive.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <cstdint>
#include <string>

#include "AddonSettings.h"

namespace AddonUpscaleEval
{
// E1.14e1: what the panel shows. A copy taken under a lock.
struct Status
{
    bool active = false; // the evaluation chain was started
    bool paused = false; // the application has stopped evaluating its feature for now (menu, inventory, loading)
    bool following = false; // a feature of the application is being evaluated
    AddonSettings::Mode mode = AddonSettings::Mode::Unset;
    std::string actual = "none", version, module, lastError = "none";
    unsigned renderW = 0, renderH = 0, outW = 0, outH = 0;
    unsigned long long evaluates = 0, succeeded = 0, failures = 0, copies = 0;
};
Status GetStatus();
// E1.14e1b: runs draw with the add-on's live feature published in State (menu_common reads it), under the lock of the
// evaluation. A backend change the menu asks for is withdrawn (it would destroy the feature); returns true when it asked.
bool RunWithMenuFeature(void (*draw)(void*), void* argument);
// Every D3D11 present: notices that the application has stopped evaluating. Touches no D3D11 object.
void OnPresent();
// Live switch between off, observe and visible (the panel). No effect when the chain was not started.
void SetMode(AddonSettings::Mode mode);
bool IsEnabled();

// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable and registers the observer consumer. Returns true when enabled.
bool Initialize(LogFn log);

// True while the add-on's own context work runs on the calling thread (the "evaluation window"): bind events seen then are the
// add-on's, not the application's. CountWindowBind counts one such bind_render_targets event and returns its ordinal.
bool InWindow();
uint64_t CountWindowBind();

// Releases the features, textures and the NGX layer (no-op when nothing is held). reason is logged.
// nativeDevice = the ID3D11Device the event is about: nothing is released when the feature belongs to another device.
void OnDeviceGoingAway(const char* reason, void* nativeDevice);

// Releases anything still held and logs the summary line. Safe to call when disabled.
void Shutdown();

// Process exit (loader lock, other threads gone): held objects are forgotten, never released.
void AbandonAtExit();
} // namespace AddonUpscaleEval
#endif
