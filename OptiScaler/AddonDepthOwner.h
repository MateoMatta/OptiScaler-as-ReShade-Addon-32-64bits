#pragma once

// E1.14-prep: opt-in "which draw wrote each pixel" of the original G-buffer pass (add-on frontend only), without RenderDoc.
// Enabled only by OPTISCALER_ADDON_DEPTH_OWNER=1; with the variable unset no event is registered and nothing is logged.
//
// Method (from DEPTH_OWNER of the demo's tools\HARNESS_EXTRACT_FOR_UNIQUE_TEST.ps1): depth and render target 0 are read back
// after every draw of the pass; the last draw that changed the 24 depth bits or the color of a pixel owns it. Color is needed
// for draws at exactly the same depth (LESS_EQUAL): they overwrite the pixel without changing its depth. Still blind to a draw
// with the same depth AND the same color. ReShade draw events fire BEFORE the draw, so the result of draw N is read at draw
// N+1, or when the render targets change / at present.
//
// Pass and frame: a "G-buffer pass" is the first draw with 4 render targets on a depth target that was cleared since the
// previous such pass. The demo renders exactly one per frame until frame 120 (its diagnostic replays come after the original
// pass of that frame), so the 120th one is the original pass of demo frame 120 (the frame of event=gbuffer_identity_row,
// which the demo trace labels frame=119). Passes are counted from add-on load; splash frames clear no G-buffer.
// The pass ends at the first change of render target count or depth target.
//
// Declared test mode: CopyResource to an own staging texture + Map READ on the immediate context. Binds nothing and changes no
// pipeline state; the callbacks return false (no draw or clear is skipped). The captured frame is slow.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <cstdint>
#include <reshade.hpp>

namespace AddonDepthOwner
{
// Printf-style event logger of the add-on (LogAddonEvent in dllmain.cpp).
using LogFn = void (*)(const char* format, ...);

// Reads the environment variable. Returns true when enabled; only then are the callbacks below to be registered.
bool Initialize(LogFn log);

void OnBindTargets(reshade::api::command_list* commandList, uint32_t count, const reshade::api::resource_view* rtvs,
                   reshade::api::resource_view dsv);
void OnBindViewports(reshade::api::command_list* commandList, uint32_t first, uint32_t count,
                     const reshade::api::viewport* viewports);
bool OnClearDepthStencil(reshade::api::command_list* commandList, reshade::api::resource_view dsv, const float* depth,
                         const uint8_t* stencil, uint32_t rectCount, const reshade::api::rect* rects);
bool OnDraw(reshade::api::command_list* commandList, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex,
            uint32_t firstInstance);
bool OnDrawIndexed(reshade::api::command_list* commandList, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex,
                   int32_t vertexOffset, uint32_t firstInstance);
bool OnDrawIndirect(reshade::api::command_list* commandList, reshade::api::indirect_command type, reshade::api::resource buffer,
                    uint64_t offset, uint32_t drawCount, uint32_t stride);
void OnPresent(reshade::api::command_queue* queue, reshade::api::swapchain* swapchain, const reshade::api::rect* source,
               const reshade::api::rect* dest, uint32_t dirtyCount, const reshade::api::rect* dirtyRects);

// Logs the summary line. Safe to call when disabled.
void Shutdown();
// Process exit: held objects are forgotten, never released.
void AbandonAtExit();
} // namespace AddonDepthOwner
#endif
