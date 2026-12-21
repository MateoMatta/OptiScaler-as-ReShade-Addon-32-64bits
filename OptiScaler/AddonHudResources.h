#pragma once

// E1.9: opt-in locator of the demo's HUD-less copy and HUD opacity mask (add-on frontend only).
// Enabled only by OPTISCALER_ADDON_HUD_OBSERVE=1; with the variable unset nothing is tracked, read or logged.
//
// Hand-off mechanism (decision D6): the demo tags both textures with ID3D11Resource::SetPrivateData using a fixed project GUID.
// The identical GUID and payload are declared in the demo (external\Probe-Diagnostics-ngx_dlss_demo\ngx_dlss_demo\TD_Hud.cpp,
// kHudTagGuid / HudTagPayload); keep both sides identical:
//   GUID     {6F0D4C1A-7B2E-4A53-9C8D-1E5F2A3B4C6D}
//   payload  8 bytes = { uint32 version = 1, uint32 role }, role 1 = HUD-less copy, role 2 = HUD opacity mask
// The add-on finds the textures among the 2D textures it already sees through the ReShade init_resource / destroy_resource
// events and reads the tag back with GetPrivateData. On the sampled frames (30, 60, 90, 120 = the demo's hud_resources frames)
// it repeats the demo's change-in-HUD check from its own staging copies (declared test mode: CopyResource + Map READ + Unmap on
// the immediate context; binds nothing and changes no pipeline state).
#if defined(OPTISCALER_RESHADE_ADDON)
#include <cstdint>

namespace AddonHudResources
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable. Returns true when the locator is enabled.
bool Initialize(LogFn log);

// Called for every D3D11 2D texture the add-on sees created / destroyed (resource handle = native ID3D11Resource*).
void OnInitResource(uint64_t handle);
void OnDestroyResource(uint64_t handle);

// Called once per present with the immediate context (ID3D11DeviceContext*) and the current back buffer (ID3D11Resource*).
void OnPresent(uint64_t nativeContext, uint64_t nativeBackBuffer, uint64_t presentCounter);

// Logs the summary line. Safe to call when disabled.
void Shutdown();
} // namespace AddonHudResources
#endif
