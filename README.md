<div align="center">

  ![Logo](https://github.com/user-attachments/assets/c7dad5da-0b29-4710-8a57-b58e4e407abd)

</div>
<hr />
<br />
<div align="center">
  <a href="https://github.com/sponsors/cdozdil?frequency=one-time"><img src="images/gh-sponsor-red.png" /></a>
  <a href="https://buymeacoffee.com/nitec"><img src="images/bmac.png" /></a>
</div>
<br />

## Table of Contents

**1.** [**About**](#about)  
**2.** [**How it works?**](#how-it-works)  
**3.** [**Supported APIs and Upscalers**](#which-apis-and-upscalers-are-supported)  
**4.** [**Installation**](#installation)  
**5.** [**Known Issues**](#known-issues)  
**6.** [**Compilation and Credits**](#compilation)  
**7.** [**Wiki**](https://github.com/optiscaler/OptiScaler/wiki)

<br />
<div align="center">
  <a href="https://discord.gg/wEyd9w4hG5"><img src="https://img.shields.io/badge/OptiScaler-blue?style=for-the-badge&logo=discord&logoColor=white&logoSize=auto&color=5865F2" alt="Discord invite"></a>
  <a href="https://github.com/optiscaler/OptiScaler/releases/latest"><img src="https://img.shields.io/badge/Download-Stable-green?style=for-the-badge&logo=github&logoSize=auto" alt="Stable release"></a>
  <a href="https://github.com/optiscaler/OptiScaler/releases/tag/nightly"><img src="https://img.shields.io/badge/Download-Nightly-purple?style=for-the-badge&logo=github&logoSize=auto" alt="Nightly release"></a>
  <a href="https://github.com/optiscaler/OptiScaler/wiki"><img src="https://img.shields.io/badge/Documentation-blue?style=for-the-badge&logo=gitbook&logoColor=white&logoSize=auto" alt="Wiki"></a>
</div>
<div align="center">
  <a href="https://github.com/optiscaler/OptiScaler/releases"><img src="https://img.shields.io/github/downloads/optiscaler/optiscaler/total?style=for-the-badge&logo=gitextensions&logoSize=auto&label=Total" alt="Total DL"></a>
  <a href="https://github.com/optiscaler/OptiScaler/releases/latest"><img src="https://img.shields.io/github/downloads/optiscaler/optiscaler/latest/total?style=for-the-badge&logo=gitextensions&logoSize=auto&label=Stable&color=green&logoColor=white" alt="Stable DL"></a>
  <a href="https://github.com/optiscaler/OptiScaler/releases/tag/nightly"><img src="https://img.shields.io/github/downloads/optiscaler/OptiScaler/nightly/total?style=for-the-badge&logo=gitextensions&logoColor=white&logoSize=auto&label=Nightly&color=purple" alt="Nightly DL"></a>
  <a href="https://github.com/optiscaler/OptiScaler/stargazers"><img src="https://img.shields.io/github/stars/optiscaler/optiscaler?style=for-the-badge&logo=githubsponsors&logoColor=white&label=S.T.A.R.S." alt="Stars"></a>
</div>


## About

**OptiScaler** is a tool that lets you replace upscalers in games that ***already support DLSS2+ / FSR2+ / XeSS*** ($`^1`$), as well as manage ***frame generation*** in already mentioned games _(either by replacing existing FG options or enabling it in DX12 games through experimental ***OptiFG***)_. It also offers extensive customization options for all users, including those with Nvidia GPUs using DLSS.

> [!CAUTION]
> * We've been informed about some **FAKE websites** presenting themselves as OptiScaler team, so we would like to strongly highlight that we **DO NOT HAVE an official website!**  
> * We **DON'T have an official manager app**, so please be careful when downloading or using them! And please don't bother us to provide support for something which isn't even ours!
> * Only **LEGIT places** are this Github, our Discord server and Nitec's NexusMods page.  
> * OptiScaler is **FREE**, any kind of monetary requirements are scams!  

> [!TIP]
> _For example, if a game has DLSS only, OptiScaler can be used to replace DLSS with XeSS or FSR 3.1 (also works for FSR2-only games, like The Outer Worlds Spacer's Choice, albeit requires manually providing nvngx_dlss.dll)._

**Key aspects of OptiScaler:**
- Enables usage of XeSS, FSR2, FSR3, **FSR4**$`^2`$ (_officially, RDNA4 and RDNA3 dGPUs only_) and DLSS in (temporal) upscaler-enabled games
- Allows users to fine-tune their upscaling experience with a wide range of tweaks and enhancements (RCAS & MAS, Output Scaling, DLSS Presets, Ratio & DRS Overrides etc.)
- Since v0.7.0+, added ***experimental DX12*** frame generation support with possible HUDfix solution ([**OptiFG**](#optifg--hudfix-experimental-hud-ghosting-fix))
- Supports [**Fakenvapi**](#installation) integration - enables Reflex hooking and injecting _Anti-Lag 2_ (RDNA1+ only), _LatencyFlex_ (LFX) or _XeLL_ - _bundled since 0.9_  
- Since v0.7.7, added support for **Nukem's** FSR3-FG mod [**dlssg-to-fsr3**](#installation), only supports games with ***native DLSS-FG*** - _bundled since 0.9_
- Since v0.7.8, added **ASI plugin loading** support (_disabled_ by default (`LoadAsiPlugins=` in INI), loads from customisable folder, default `plugins`)
- New project - [**OptiPatcher**](https://github.com/optiscaler/OptiPatcher) - an ASI Plugin for OptiScaler for enabling DLSS and DLSSG inputs without spoofing in ***supported games***.
- Since v0.7.8, OptiScaler is now automatically applying certain game patches for a better out-of-the-box experience
- Since v0.9.0, separated FG Inputs and Outputs, added XeFG and FSR4-FG support, as well as bundled Fakenvapi and Nukem's FSR3-FG mod
- For a detailed list of all features, check [Features](Features.md)


> [!IMPORTANT]
> _**Always check the [Wiki Compatibility list](https://github.com/optiscaler/OptiScaler/wiki) for known game issues and workarounds.**_  
> Also please check the  [***OptiScaler known issues***](#known-issues) at the end regarding **RTSS** compatibility.  
> A separate [***FSR4 Compatibility list***](https://github.com/optiscaler/OptiScaler/wiki/FSR4-Compatibility-List) is available for community-sourced tested games.  
> ***[3]** For **not bundled** items, please check [Installation](#installation).*  

> [!NOTE]
> ### Upscaler notes
> <details>
>  <summary><b>Click for [1], [2] </b></summary>  
>  
> **[1]** For **Unreal Engine** games, only UE XeSS -> Opti XeSS/FSR4 work  
>  
> *Regarding **XeSS** inputs, since **Unreal Engine plugin** does not provide depth, replacing in-game XeSS breaks other upscalers (e.g. Redout 2 as a XeSS-only game), but you can still apply RCAS sharpening to XeSS to reduce blurry visuals.* 
>
> *Regarding **FSR inputs**, FSR 3.1 is the first version with a fully standardised, forward-looking API and should be fully supported. Since FSR2 and FSR3 support custom interfaces, game support will depend on the developers' implementation. With Unreal Engine games, you might need [ini tweaks](https://github.com/optiscaler/OptiScaler/wiki/Unreal-Engine-Tweaks) for FSR inputs.*  
>
> **[2]** *Regarding **FSR4**, please check [FSR4 Compatibility list](https://github.com/optiscaler/OptiScaler/wiki/FSR4-Compatibility-List) for known supported games and general info.*
> 
> </details>


## Official Discord Server: [OptiScaler](https://discord.gg/wEyd9w4hG5)

*This project is based on [PotatoOfDoom](https://github.com/PotatoOfDoom)'s excellent [CyberFSR2](https://github.com/PotatoOfDoom/CyberFSR2).*

## How it works?
* OptiScaler acts as a middleware, it intercepts upscaler calls from the game (_**Inputs**_) and redirects them to the chosen upscaling backend (_**Output**_), allowing user to replace one technology with another one. **Inputs -> OptiScaler -> Outputs**  
* _Or put more bluntly, **Input** is the upscaler used in game settings, and **Output** the one selected in Opti Overlay._
* _Same goes for FG options which are separated into **FG Input** and **FG Output**._

### Experimental ReShade add-on build

The experimental x64 target emits `OptiScaler.addon64` and registers with ReShade. This is a **DX11 diagnostic probe only**: it logs adapter LUID and ReShade swapchain metadata, the native DXGI swapchain description and `GetBuffer` result for each native buffer, and a sampled current back buffer at ReShade's `present` callback (before API presentation). A nonzero buffer returning `DXGI_ERROR_INVALID_CALL` is recorded as inaccessible, not as evidence of a game error; other failures remain explicit errors. At Debug level it also logs observed DX11 texture creation, resource/view destruction, texture view creation, and sampled render-target/depth bindings (the first 30 and every 300th binding). ReShade resource events may repeat and only cover events observed after registration; they are not an enumeration of every live resource. Handles are diagnostic identifiers, valid only during callbacks and potentially reused. A depth-stencil usage or texture format identifies a candidate, not valid depth or motion vectors. The probe reads metadata only: it does not copy pixels, validate contents, submit frames to upscalers, or alter the frame. Other APIs are identified but their resources are outside this stage.

For the first 30 and every 3000th DX11 binding, `bound_view` events resolve non-null color and depth views to their underlying resources during that callback and record both formats, dimensions, sample count, usage and view subresources. Join them to `bind_targets` by `sequence`; each includes the `device` and `command_list` identifying the observed context. The process-wide `present_counter` is only a rough ordering hint: multiple swapchains, deferred command lists and concurrent callbacks prevent it from proving that a binding belongs to a particular presented frame. Missing or dropped events, ReShade's sampling, creation before registration and handle reuse limit correlation. No candidate is automatically selected or identified as an upscaler input.

`bound_view_sample probe_us` measures CPU wall time for a detailed binding callback, including metadata lookups and log formatting/enqueueing, but not asynchronous log output or GPU time. It does not measure overhead on unsampled callbacks or total frame time.

The add-on reads `[Log]` from `OptiScaler.ini` beside the add-on. `LogToFile` defaults to true for this probe, `LogLevel=1` enables resource Debug events (`0` includes Debug), `LogToDebug` enables debugger output, and `LogToConsole` writes Info and higher to an existing standard output. It does not allocate a console. `SingleFile=false` uses a process ID and performance-counter suffix for each add-on load; collect all matching files from a run. `LogFileName=auto` uses `OptiScaler-ReShade.log` beside the add-on. A custom `LogFileName` uses its directory and stem with `-ReShade.log` appended, keeping it distinct from the proxy log; relative names are relative to the add-on directory. A dedicated worker writes batches from a bounded 4096-entry queue. Producers wait for its lock and, if the queue fills, for space rather than dropping events on contention or overflow. A slow or blocked sink can therefore stall rendering or shutdown; this mode prioritizes diagnostic completeness over frame pacing. Normal unload drains the queue and appends `event=logger_shutdown` with drop, write failure, queue wait, high-water and formatting/truncation counters. Failed writes, forced termination or callbacks racing with shutdown can still lose events; a clean summary is not a durability guarantee against a crash or power loss. Diagnostic logging still has overhead and is not a benchmark. The worker always uses one thread regardless of the proxy's `LogAsync` and `LogAsyncThreads` settings. The add-on does not support `LogToNGX`, `OpenConsole`, or `CreateDumps`; these are proxy facilities. Add-on events cannot replicate NGX or backend logs without actually running those paths.

Every 300 observed presents, `logger_progress` reports cumulative dropped Debug and Info/error events, queue waits, queue high-water mark and truncated messages so losses and backpressure are visible even if normal unload is not recorded. Counters are independently read and may temporarily differ from their sum while callbacks run. These statistics may be absent on forced termination or write failure.

For an explicitly bounded DX11 correlation experiment, set
`OPTISCALER_PROBE_DETAIL_START` to a positive decimal present counter before
launching. The probe records all observed render-target/depth bindings during
the next eight present-counter intervals, with QPC markers for bindings and
present callbacks; `LogLevel=0` or `1` is required. This is disabled by default,
can add substantial overhead and still does not observe every GPU resource
access. The process-wide present counter is not a universal frame ID: only
correlate intervals to a demo trace after verifying a single swapchain and
ordered callbacks, and never assume the same mapping for arbitrary games.

For an explicitly opt-in full-session experiment, set
`OPTISCALER_PROBE_ALL_TARGET_BINDINGS=1` before launching. Every observed DX11
render-target/depth callback is logged with its target slots, detailed non-null
views, and QPC marker; `addon_detach` reports the number of such callbacks.
This option requires `LogToFile=true` and `LogLevel=0` or `1`; invalid settings
prevent add-on initialization and report an error through Windows debug output
and, when available, the add-on file log.
It can generate very large logs and stall rendering. Verify callback sequences,
slot counts, and clean logger shutdown rather than assuming completeness. This
does not capture shader-resource, sampler, UAV or other binding classes, nor
events before registration, API calls not emitted by ReShade, or GPU execution.

Set `OPTISCALER_PROBE_SHADER_BINDINGS=1` to log observed DX11 ReShade
`push_descriptors` events for shader-resource and unordered-access views,
samplers and constant buffers.
Each callback records its shader-stage mask, layout, descriptor type, range,
command list and CPU QPC; each descriptor records its view and underlying
resource, including null slots. The `addon_detach` counter covers only the
selected SRV/UAV descriptor callback types; `shader_aux_callbacks` counts
sampler and constant-buffer callbacks separately. Sampler handles and buffer
ranges are recorded without reading their contents. File logging and `LogLevel=0` or
`1` are required. This is disabled by default and can create very large logs
and stall the application. It does not trace all other binding APIs, events
before registration, or GPU execution. Slots and
timestamps must be interpreted within the appropriate layout and command
list, not as a global frame or synchronization guarantee.

Set `OPTISCALER_PROBE_RESOURCE_LIFETIMES=1` to track observed DX11 texture
initialization and destruction events and correlate sampled target bindings.
This requires file logging and `LogLevel=0` or `1`. A missing initialization
remains `generation=0 status=unknown`. ReShade may emit repeated initialization
events for a handle; the probe reports duplicate live initializations as errors
rather than claiming an unambiguous resource lifetime.

The same opt-in records `swapchain_buffer_epoch` begin/end events around
observed swapchain initialization and destruction or resize callbacks.
`swapchain_buffer_observe` associates a sampled binding with a uniquely matching
active epoch, or reports ambiguity when multiple epochs match. Epochs are scoped
to the observed swapchain buffer slot, not proof of actual COM resource creation
or destruction; they do not establish GPU completion. They remain separate from
resource generations even when a handle matches. Missed callbacks, inaccessible
buffers and binding sampling limit coverage.

`tests/addon_swapchain_epochs_test.cpp` exercises the same epoch matching helper
used by the probe with synthetic handles: unknown resources, duplicate slots,
two devices, overlapping matches and reuse after removal. It does not create
real DXGI swapchains or establish behavior for resources created before add-on
registration. For example, compile with MSVC from a developer command prompt:
`cl /nologo /EHsc /std:c++17 /W4 /WX tests\addon_swapchain_epochs_test.cpp`,
then run the resulting executable.

`tests/addon_logger_stress.cpp` supplies a minimal mock ReShade host for the built add-on. Run it against a copy in an isolated directory with `LogToFile=true`, `LogLevel=0`, `SingleFile=true` and an absent `OptiScaler-ReShade.log`; it invokes 160,000 concurrent null-swapchain present callbacks. Check the log contains exactly 160,000 `event=present error=null_swapchain` lines and that the shutdown counters report zero drops, write failures and truncations. The optional `--pause-worker` argument suspends only the mock process's identified worker briefly to force the queue to fill; additionally verify `queue_high_water=4096` and `queue_waits>0`. Do not use this artificial suspension in a game or production process.

The add-on entry point is ReShade's add-on registration and callback API. `Source.def` continues to describe OptiScaler's proxy exports; those names are not an `NVSDK_NGX_*` add-on ABI, and this diagnostic does not call an NGX entry point. The `.addon64` target is not a functional replacement for the normal proxy DLL.

The proxy front end is built separately with `MSBuild OptiScaler.sln /p:Configuration=Release /p:Platform=x64 /p:OptiScalerFrontend=Proxy`; this selects the proxy `DllMain`, emits a `.dll`, and uses a separate intermediate directory. The default `Release|x64` build remains the ReShade `.addon64`.

When the proxy is active (not in pass-through mode), it writes its own `OptiScaler.log` beside the proxy DLL by default when `[Log] LogToFile=auto`; setting `LogToFile=false` explicitly disables it. The default log level is Trace (`LogLevel=0`). A configured `LogFileName` is respected. This is separate from the add-on's `OptiScaler-ReShade.log`.

The recommended end state is to keep both artifacts, but build them from separate frontends over a shared OptiScaler core: the existing proxy `.dll` keeps its proxy exports and startup path, while `.addon64` registers with ReShade and adapts ReShade resources and synchronization to the core. They must not be produced by copying or renaming the same binary. A 32-bit game would still need an x86 capture add-on and an x64 host; see the carrier design notes in [DLSS5-Reshade-AIO](../DLSS5-Reshade-AIO/README.md). Color alone is insufficient for most temporal upscalers; depth, motion vectors, jitter, exposure, reset state, and correct GPU synchronization must be supplied or explicitly handled as unavailable.

> [!NOTE]
> * Pressing **`Insert`** should open the Optiscaler **Overlay** in-game with all of the options (_`ShortcutKey=` can be changed in the INI file, or under **Keybinds** in the overlay_). 
> * Pressing **`Page Up`** shows the performance stats overlay in the top left, and can be cycled between different modes with **`Page Down`** (_keybinds customisable in the overlay_).  
> * If Opti overlay is instantly disappearing after trying Insert a few times, maybe try **`Alt + Insert`** ([reported workaround](https://github.com/optiscaler/OptiScaler/issues/484) for alternate keyboard layouts).

![inputs_and_outputs](https://github.com/user-attachments/assets/7ff37fd7-515f-488d-99ff-faa586e206fc)

## Which APIs and Upscalers are Supported?
Currently **OptiScaler** can be used with DirectX 11, DirectX 12 and Vulkan, but each API has different sets of supported upscalers.  
[**OptiFG**](#optifg--hudfix-experimental-hud-ghosting-fix) currently **only supports DX12** and is explained in a separate paragraph.

#### For DirectX 12
- XeSS (Default)
- FSR 2.1.2, 2.2.1
- FSR 3.X (and FSR 2.3.X)
- FSR 4.X (via FSR 3.X/4, _officially RDNA4 and RDNA3 dGPUs only_)
- DLSS

#### For DirectX 11
- FSR 2.2.1 (Default, native DX11)
- FSR 3.1.2 (unofficial port to native DX11)
- DLSS (native DX11)
- XeSS 2.X (native DX11, _Intel ARC only_)
- XeSS, FSR 2.1.2, 2.2.1, FSR 3.X w/Dx12 (_via D3D11on12_)$`^1`$
- FSR 4.X (via FSR 3.X/4 w/Dx12 interop, _officially RDNA4 and RDNA3 dGPUs only_)

> [!NOTE]
> <details>
>  <summary><b>Expand for [1]</b></summary>
>
> _**[1]** These implementations use a background DirectX12 device to be able to use DX12-only upscalers. There's a performance penalty up to 10-ish % for this method, but allows many more upscaler options. Also native DX11 implementation of FSR 2.2.1 is a backport from Unity renderer and has its own problems of which some were fixed by OptiScaler._
> </details>

#### For Vulkan
- FSR 4.X (via FSR 3.X/4 w/Dx12 interop, _officially RDNA4 and RDNA3 dGPUs only_)
- FSR2 2.1.2 (Default), 2.2.1
- FSR3 3.1 (and FSR2 2.3.2)
- DLSS
- XeSS 2.x

#### OptiFG + HUDfix (experimental HUD ghosting fix) 
**OptiFG** was added with **v0.7** and is **only supported in DX12**. 
It's an **experimental** way of adding FG to games without native Frame Generation, or can also be used as a last case scenario if the native FG is not working properly.  
* Currently supports FSR3-FG (requires HUDfix to avoid HUD ghosting), XeFG and FSR4-FG (ML model deals with the HUD, so may or may not require HUDfix).

For more information on OptiFG and how to use it, please check the Wiki page - [OptiFG](https://github.com/optiscaler/OptiScaler/wiki/OptiFG).


## Installation
> [!CAUTION]
> _**Warning**: **Do not use this mod with online games.** It may trigger anti-cheat software and cause bans!_

> [!IMPORTANT]
> **For installation steps, please check the [**Wiki**](https://github.com/optiscaler/OptiScaler/wiki)**  

## Configuration
Please check [this](Config.md) document for configuration parameters and explanations. If your GPU is not an Nvidia one, check [GPU spoofing options](Spoofing.md) *(Will be updated)*

## Known Issues

> [!NOTE]
> **For a list of known issues, please check the [**Wiki**](https://github.com/optiscaler/OptiScaler/wiki)**.
> 
> Also worth checking the [Compatibility List](https://github.com/optiscaler/OptiScaler/wiki/Compatibility-List) for possible game issues and their fixes.

## Compilation

### Requirements
* Visual Studio 2022

### Instructions
* Clone this repo with **all of its submodules**.
  `git clone --recursive https://github.com/MateoMatta/OptiScaler-as-ReShade-Addon-32-64bits.git`
  or, in an existing clone, `git submodule update --init --recursive`.
* Open the OptiScaler.sln with Visual Studio 2022.
* Build the project

The experimental `external/Donut` submodule is the public
[NVIDIA-RTX/Donut](https://github.com/NVIDIA-RTX/Donut) project by NVIDIA and
contributors, under the MIT license for the main project. Its nested
dependencies retain their own licenses. It is not currently integrated into
the add-on build and does not change the license of any separate NVIDIA sample.
Other third-party dependencies under `external/` retain their respective
licenses and notices. This fork is based on
[OptiScaler](https://github.com/optiscaler/OptiScaler) and is distributed under
the GPL-3.0 terms in [LICENSE](LICENSE), subject to third-party terms.

The experimental ReShade add-on is intended for single-player testing only.
Do not use it with multiplayer or anti-cheat systems; compatibility and
protection against bans are not guaranteed.

## Stage 1 status and sub-stages (2026-12-23)

| Sub-stage | Content | Status |
|---|---|---|
| E1.1 - E1.11c, E1.12 | Harness, probes, add-on observation, core init, native FSR 2.2 to an add-on-owned texture, D3D11 state isolation | closed |
| E1.13 | Stage closing: full suite, all selectors, lifecycle with the evaluation active, every log line read by script | closed |
| E1.14-prep | Harness V3 archived, log reader with less RAM, "which draw wrote each pixel" tool | closed |
| E1.14a | Part 1_A: native DX11 upscalers in the add-on | closed |
| E1.14b1 | Part 1_A: DX12 upscalers through the DX11->DX12 bridge | closed (4 variants still fail one image check) |
| E1.14e1 | Part 1_A, closes it: usable add-on (visible output, ReShade panel, upscaler choice) | closed (2026-12-24): harness, two real games and panel. Part 1_A is closed |
| E1.14b2 | Part 1_B: DX12 frame generation (FSR, XeSS and DLSS) in DX11 programs | closed (2026-12-25) in the demo, about twice the frames; off by default (`OPTISCALER_ADDON_FG`), no real game yet |
| E1.14c, d | Part 1_B: DX11->Vulkan bridge, hot switching | planned |
| E1.14e1b | Open the original OptiScaler menu from a button in the ReShade tab or with the Insert key (proposed by the user 2026-12-24, approved 2026-12-25; part 1_B, moved before E1.14c by the user) | closed (2026-12-25) in the demo; no real game yet |
| E1.14e2 | Part 1_B: frame generation in the usable add-on | planned |
| E1.14f | Part 1_B: 64-bit DX11 games without their own upscaler or frame generation (upscaling first, frame generation second, with our own depth and motion vectors) | approved 2026-12-25; in progress. f1 (NativeSR, spatial scaling in the game's own window) closed 2026-12-25 in the demo, no real game yet, approved by the user; scene bench of the demo (group 1) closed 2026-12-26; XeFG and FSR-FG at x4 with unofficial community libraries closed 2026-12-26 in the demo; f2 measured (first try did not beat f1); demo comparison and diagnostic round closed 2026-12-26; next: f3 (temporal upscaling), second try |
| E1.15 | Part 1_B, last sub-stage: x64 bridges so DX9, DX10, DX11, DX12 and Vulkan games work with the add-on, plus DX9-DX12 to Vulkan | planned |
| E1.16 | Part 1_B, finishing work: a short explanation on every option, screen modes of each game, full resolution mode | proposed |
| 1_C | After 1_B: move from our fixed ReShade 6.8.0 to official ReShade 6.9.1 or later and repeat the tests | approved, not started |

Part 1_A is the minimum deliverable (x64 add-on for DX11 games); part 1_B extends it, still with ReShade. x86 games are Stage 2; two bridge implementations without ReShade, planned first in a docs-only session: `STAGE2_HANDOFF-NEXT_STEPS.md`. "Planned" means nothing of it has been run. Plan: `ARCHITECTURE_PLAN.md` (section 6). Evidence and limits:
`STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`. Next steps: `STAGE1_HANDOFF-NEXT_STEPS.md`. Session chain, handoff prompts and the list of
documents to update when a sub-stage is added: `ARCHITECTURE_PLAN.md` (section 9).

## Own test tool to check which draw wrote each pixel (with real DLSS, without RenderDoc)

**What it does.** For one frame of the demo, the add-on records which draw call produced every pixel of the scene pass (the G-buffer), and a script compares that map with the one the demo makes by itself. It answers: "is the image that DLSS / OptiScaler receives really made of the objects we think?".

**How it works.** With `OPTISCALER_ADDON_DEPTH_OWNER=1` the add-on reads the depth and the first color target after every draw of that pass. The last draw that changed a pixel is its owner. Code: `OptiScaler/AddonDepthOwner.{h,cpp}`. Script: `external/Probe-Diagnostics-ngx_dlss_demo/tools/Test-AddonDepthOwner.ps1`. Without the variable nothing is registered and nothing is logged.

**How to use it** (build the add-on and the demo first; each run takes about 30-50 seconds and opens the demo window):
```powershell
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits\external\Probe-Diagnostics-ngx_dlss_demo\tools
powershell -NoProfile -ExecutionPolicy Bypass -File .\Test-AddonDepthOwner.ps1                                    # 320x180 render, 640x360 window
powershell -NoProfile -ExecutionPolicy Bypass -File .\Test-AddonDepthOwner.ps1 -ReverseView                       # same, opposite camera
powershell -NoProfile -ExecutionPolicy Bypass -File .\Test-AddonDepthOwner.ps1 -RenderSize 640x360                # 1280x720 window
powershell -NoProfile -ExecutionPolicy Bypass -File .\Test-AddonDepthOwner.ps1 -RunDir <run folder> -ShiftPixels 1  # negative control: must FAIL
```
It prints one line: `DEPTH_OWNER_ADDON compared=... equal=... mismatches=... verdict=PASS|FAIL`. PASS needs every pixel equal.

| | This tool | RenderDoc |
|---|---|---|
| Runs with real DLSS (NGX) | yes | no: NGX does not start under RenderDoc |
| Pixels checked | all of the frame, in one run | one by one (pixel history) or with its own replay script |
| Detail | the draw | the draw **and** the triangle, plus every rejected fragment |
| Independence | partial: the reference map comes from the demo | external tool |
| Works on any program | no: made for this demo's scene pass and frame 120 | yes |

**Limits.** Draws, not triangles. Two draws with exactly the same depth **and** the same color in a pixel cannot be told apart. Instanced draws are reported as a mismatch. Depth must be 24-bit and the first target 32-bit RGBA8, single sample. The captured frame is slow, so never use such a run to measure performance.

## Skills, plugins and tools (change log)

Every skill, plugin, hook or tool that is created or changed for this project is listed here, newest first (rule of 2026-12-23).

| Date | What | Change |
|---|---|---|
| 2026-12-30 | Test add-on `screenlie.addon64` (outside the repositories, `..\E1.14f-notes\f3\b5\screen`; guide `KIT.md`) | New (Sonnet 5.6, reviewed by Opus 5.6): opt-in (`SCREENLIE=WxH` or `screenlie.ini`), tells only the game that the screen is smaller, so that NativeSR has something to enlarge; never lets a D3D10/11/12 game change the real monitor mode through the paths it covers. GPL-3.0; uses Microsoft Detours (MIT) and the ReShade headers. SHA256 `2B13F95D...7867`. Third cold check PASS after two FAIL; no real game yet. Offline games only |
| 2026-12-30 | Hook `.claude\hooks\pre-guard.ps1` | Changed (Opus 5.6, rule of the user): a command that deletes inside harness-runs now asks the user instead of being refused; subagents and sessions without prompts are still refused. Creating and changing files there is allowed. Tests: 49 of 49; no false alarm left among the 25 real blocks of the past |
| 2026-12-30 | Python environment `E1.14f-notes\pyenv` (work notes, outside the repositories) | Created (Opus 5.6, allowed by the user) from PyPI: numpy 2.6.0, scikit-image 0.26.0, scipy 1.18.1, flip-evaluator 1.7, to measure pictures |
| 2026-12-29 | GitHub CLI `gh` 2.108.0 | Installed (asked by the user, for pull request status) with winget from https://github.com/cli/cli/releases/download/v2.108.0/gh_2.108.0_windows_amd64.msi; installer hash checked by winget, `gh.exe` signed by GitHub, Inc. (SHA256 `0F91A352...8CAB`) |
| 2026-12-29 | Hook `.claude\hooks\pre-guard.ps1`, new `test-pre-guard.ps1` | Changed (Opus 5.6, asked by the user): it judges what a delete command would touch, not any text that names harness-runs. Text written to a file is ignored; paths inside variables, loops, pipes, `find -delete`, `xargs rm` and code such as `rmtree` are now caught (the old version let them pass). Tests: 42 of 42; the old version failed 16 of the first 35 |
| 2026-12-29 | `optimize_runs.py` (skill `stage-harness`): notes mode, `--roots` | Changed (Sonnet 5.6, approved by the user): links identical files (hard links) and compresses finished dumps (LZX) in the work notes folders, with inventory, SHA256 check, pause files and resume. First use: C: free space 312 -> 640 GB, nothing deleted. Linked files share their contents: never edit one in place |
| 2026-12-29 | `stage_dlls.py` (outside the repositories, `..\E1.14f-notes\storage\stage-dlls`) | New (Sonnet 5.6): new tests link their DLLs from one store instead of copying them; warns when a test adds over 2 GB or C: falls below 200 GB |
| 2026-12-29 | Game probe v2 (outside the repositories, `..\E1.14f-notes\f3\gamevec`: `v2\vecprobe`, `v2\analyse`, `v2\matrix2.sh`, `bg3cam.py`, `mousecam.py`, `rawpng.py`) | New / changed (Opus 5.6, Sonnet 5.6): passive recorder and offline analyser that look for a game's depth, jitter, motion vectors and HUD, or abstain; keys and mouse to move the camera while recording |
| 2026-12-29 | Camera from constant buffers (outside the repositories, `..\E1.14f-notes\f3\b4\cam2`) | New (Sonnet 5.6, Opus 5.6): finds the game's camera matrix and turns it into motion vectors, or abstains |
| 2026-12-29 | Work tools outside the repositories (`..\E1.14f-notes`: `f3\b3\score3p.py`, `samecheck.py`, `nesh.py`, `f3\hud\hud.exe` and `d3dhud.exe`, `shot.ps1`) | New: parallel scoring of round B3 and its checks, HUD and crosshair prototype, small screen capture |
| 2026-12-25 | Skill `stage-harness`: `SKILL.md` (selector `-AddonMenuOnly`, `fg-live-*`, `fg-xefg-restart`, E1.14e1b closed), `references/events-schema.json` and `known-events.txt` (events `addon_menu`, `addon_menu_setting`, new `addon_fg` fields) | Changed (E1.14e1b, Sonnet 5.6 and Opus 5.6) |
| 2026-12-25 | Work tools outside the repositories (`..\E1.14e1b-notes`: `mutate.py`, `mutate-fixB.py`, `mutate-fixC.py`, `mutate-close.py`, `compose.ps1`) | New (E1.14e1b): replay mutations of the menu cases, repeated on the closing runs; `compose.ps1` builds half-drawn menu images for them |
| 2026-12-25 | Work tools outside the repositories (`..\E1.14e1b-notes\close`: `close.sh`, `post.sh`) | New (E1.14e1b closing, Opus 5.6): the single closing pass on frozen files, then log schema, golden metrics and log reading of all its runs |
| 2026-12-25 | Application Verifier for `ngx_dlss_demo_av.exe` | Switched off after the E1.14e1b checks; the feature stays installed |
| 2026-12-25 | Harness V3 `-AddonMenuOnly`: new cases `menu-ctrlkey`, `menu-reset`, `menu-inputproc`, `menu-mouse`; `menu-save` also provokes a save that cannot be written (demo repository: `harness/Harness.Menu.ps1`); `-AddonFrameGenOnly` `fg-live-dlssg` fails when DLSS-G offers less than x4 (`harness/Harness.FrameGen.ps1`) | Changed (E1.14e1b fix round D, Sonnet 5.6) |
| 2026-12-25 | Add-on test token `menu_mouse` of `OPTISCALER_ADDON_TEST_INJECT` (pointer position from `menu-mouse.txt` beside the program; logs widget rectangles and scroll position); add-on log lines `event=addon_menu state=widget`, `scroll`, `mouse_test`, `overlay_kept_over_reset`, `input_processing`; `settings_save result=failed` gains `notice=` | New (E1.14e1b fix round D, Sonnet 5.6) |
| 2026-12-25 | `unified-dx11-harness.ps1` `Copy-StageFile` (parent repository): a `_store` master is linked only if its SHA256 is right, else reported (`STORE_MASTER_BAD`), left there, and the next number used | Changed (E1.14e1b fix round D, Sonnet 5.6) |
| 2026-12-25 | Application Verifier on the test PC for `ngx_dlss_demo_av.exe` | Switched off after the fix round D run (brief of the main thread). Turn on again: `appverif -enable Heaps Handles Locks Memory TLS -for ngx_dlss_demo_av.exe` (administrator) |
| 2026-12-25 | Work tool outside the repositories (`..\E1.14e1b-notes\mutate-fixD.py`) | New: replay mutations of the fix round D checks |
| 2026-12-25 | Harness V3 `-AddonMenuOnly`: new cases `menu-nodlss`, `menu-latedlss`, `menu-keybind` and a four-zone image check (demo repository: `harness/Harness.Menu.ps1`) | Changed (E1.14e1b fix round A; Sonnet 5.6): no DLSS call at all with every tab visited; DLSS starting with the menu open; a pending key choice dropped when the tab changes. The single 0.03 'menu on screen' threshold is replaced by four parts of the 1600x900 picture (title, bottom bar, sidebar, body), so half a menu fails. |
| 2026-12-25 | Add-on test tokens `menu_tour`, `menu_keybind`, `menu_assume_focus` of `OPTISCALER_ADDON_TEST_INJECT`; demo value `dlss=N` of `OPTISCALER_DEMO_MENU_TEST`; add-on log lines `event=addon_menu state=tour`, `key_capture_*`, `settings_save` | New (E1.14e1b fix round A): the harness has no focus and cannot click. Off by default. |
| 2026-12-25 | Harness V3 `-AddonFrameGenOnly`: new case `fg-xefg-restart`; `menu-save` also checks that a Save with nothing changed neither writes nor creates the file; ReShade.ini keys `[OPTISCALER_ADDON]` `XeFGDepthInverted`, `XeFGJitteredMV`, `XeFGHighResMV` (written by the add-on); add-on log line `event=addon_fg phase=xefg_flags` | New / changed (E1.14e1b fix round C; Sonnet 5.6): XeFG is created with the game's depth and motion vector flags from the second start on; `OptiScaler.ini` is never written and a value written there wins. |
| 2026-12-25 | Harness V3 `-AddonFrameGenOnly`: cases `fg-live-dlssg`, `fg-live-xefg`, `fg-live-fsrfg`; `-AddonMenuOnly`: case `menu-save`; add-on test tokens `fg_live`, `fg_live_ignore`, `menu_save`, `ini_write_fail` of `OPTISCALER_ADDON_TEST_INJECT` (keys F13/F14, F17/F18 posted by the harness), harness variable `OPTISCALER_HARNESS_FG_INJECT`; add-on log lines `event=addon_fg phase=max` and `phase=test_count` | New (E1.14e1b fix round B; Sonnet 5.6): the frames generated per program frame change x2 / x4 / x2 in one running process, measured per phase with PresentMon; a generator with one generated frame is `ONLY_X2`, never `PASS`. `menu-save` checks what Save Settings writes. Tokens off by default. |
| 2026-12-25 | `unified-dx11-harness.ps1` staging, new `optimize_runs.py` (`stage-harness` skill) | Changed / new (asked by the user, Opus 5.6): DLLs and the add-on are hard links to `harness-runs/_store/<sha256>-<n>`, with a new master when NTFS reaches 1024 links (before, every run then copied about 370 MB). At the end of each run identical logs of `app` and `results` are linked and compressed (LZX), then checked by SHA256. No path is deleted; original dates are in `harness-runs/_optimize/inventory-*.tsv`. Editing a linked file edits all its copies. |
| 2026-12-25 | Harness V3 `-AddonMenuOnly` / `-AddonMenuCase` (demo repository: `dx11-diagnostic-harness-V3.ps1`, new `harness/Harness.Menu.ps1`) | New (E1.14e1b; proposed by the user, built by Sonnet 5.6): cases of OptiScaler's own menu inside the add-on. Keys are posted to the demo window, pictures taken with PrintWindow. |
| 2026-12-25 | Demo variable `OPTISCALER_DEMO_MENU_TEST` (`input=<file>`, `cursor=hidden` or `disabled`, `format=rgb10`, `rgba16f` or `bgra8`; `;` separated) | New (E1.14e1b): records the input the game receives, hides or captures the cursor, other back buffer formats. Off by default. |
| 2026-12-25 | Add-on test tokens `menu_state_check`, `menu_no_restore`, `menu_no_exclusive`, `menu_prior_request`, `menu_throw` of `OPTISCALER_ADDON_TEST_INJECT`; add-on log lines `event=addon_menu`, `addon_menu_setting` (only once the menu is used) | New (E1.14e1b): D3D11 state check around the menu, the two negative controls and two provoked failures (a rebuild request already pending; an exception while drawing). |
| 2026-12-25 | Harness V3: replay of `-AddonMenuOnly` cases (`Harness.Cases.ps1`), `Harness.Menu.ps1` log selection, lifecycle actions and image threshold | Changed (E1.14e1b, Sonnet 5.6): replay now works; only this run's logs are copied (reused process ids); the demo's `second` and `recreate_msaa` actions left out; "menu visible" threshold 0.10 -> 0.03 (measured). |
| 2026-12-25 | Work tools outside the repositories (`..\E1.14e1b-notes`: `run.ps1`, `go.sh`, `build.sh`, `drive.py`, `focus.py`, `waitidle.ps1`, `unifdef.py`, `capture.py`) | New (E1.14e1b). |
| 2026-12-25 | Add-on upscaler names `fsr21_vk`, `fsr22_vk`, `ffx_vk`, `xess_vk`, `dlss_vk`, `dlssd_vk` (`OPTISCALER_ADDON_UPSCALER`, ReShade panel) and test tokens `vk_wrong_luid`, `vk_import_fail`, `vk_submit_fail`, `vk_device_lost`, `vk_no_fence` of `OPTISCALER_ADDON_TEST_INJECT` (`OptiScaler/upscalers/IFeature_Dx11wVk.*`, `OptiScaler/with_vk/AddonVkDevice.*`) | New (E1.14c1; paused 2026-12-25, code kept outside the repository until that sub-stage closes): DX11 to Vulkan bridge for upscalers. |
| 2026-12-25 | Harness V3 `-AddonUpscaler <x>_vk` (demo repository: `dx11-diagnostic-harness-V3.ps1`, `harness/Harness.Assert.Hud.ps1`, `Harness.Assert.NgxHud.ps1`, `Harness.Case.Env.ps1`, `Harness.Cases.ps1`) | Changed (E1.14c1; paused 2026-12-25, code kept outside the repository until that sub-stage closes): the six Vulkan backends run in the selectors and with the checks of `*_12`. |
| 2026-12-25 | Work tools outside the repositories (`..\E1.14c-notes`: `run.ps1`, `go.sh`, `build.sh`, `h.sh`, `summ.sh`, `idle.py`, `peexp.py`) | New (E1.14c1; paused 2026-12-25, code kept outside the repository until that sub-stage closes). |
| 2026-12-24 | Harness V3 selector `-AddonFrameGenOnly` (demo repository: `harness/Harness.FrameGen.ps1`, `dx11-diagnostic-harness-V3.ps1`; `harness/Harness.Cases.ps1`; parent repository, `stage-harness` skill: 26 `fg-*` entries in `mutations.json`, event `addon_fg` in `events-schema.json` and `known-events.txt`, usage in `SKILL.md`) | New (E1.14b2). Five cases: no frame generation, FSR, XeSS and DLSS frame generation, and a declared failure. `-AddonFrameGenPresentMon <exe>` counts the presented frames from outside the add-on; without it the verdict is `PASS_LOG_ONLY`, not `PASS`. `-AddonFrameGenCase` picks cases. DLSS frame generation needs the Streamline files (`-StageOverlay` of `unified-dx11-harness.ps1`) and the window in front. It fails if a generated frame is missing or the debug-layer file is missing or unfinished |
| 2026-12-24 | Work tools outside the repositories (`..\E1.14b2-notes`: `run.ps1`, `go.sh`, `build.sh`, `pm.py`, `tl.py`, `capture.py`, `between.py`, `focus.py`, `altenter.py`, `avexport.ps1`, `close\*.sh`) | New (E1.14b2). One demo run per folder, PresentMon summaries, screen captures and Application Verifier exports. Not needed to build or use the project |
| 2026-12-24 | Demo test actions `OPTISCALER_DEMO_FG_TEST` and mode `shutdown_present`, debug-layer control `d3d12watch` (demo repository: `donut/src/app/dx11/DeviceManager_DX11.cpp`, `ngx_dlss_demo/DemoMain.cpp`, `NGXWrapper.cpp`, `DebugLayers.cpp`) | New (E1.14b2), off by default. They provoke resizes, minimising, fullscreen, several devices, windows and swapchains, another hook over ours, and NGX being shut down and started again while frames are generated. `d3d12watch` tells who resets a command allocator still in use |
| 2026-12-24 | Add-on test entry `OPTISCALER_ADDON_FG=fsrfg\|xefg\|dlssg` and `fg_*` tokens of `OPTISCALER_ADDON_TEST_INJECT` (parent repository: `OptiScaler/AddonFrameGen.*`) | New (E1.14b2), off by default. Turns on DX12 frame generation in a DX11 program until the panel offers it (E1.14e2); the tokens make one step of its creation fail |
| 2026-12-24 | Personal skill `matta-prove-it-loop` (`~/.claude/skills/matta-prove-it-loop/SKILL.md`, user folder, not in the repository) | New, approved by the user. The build, review, freeze, verify and close cycle of this project in general form, for any project. The user's general `CLAUDE.md` recommends it by default |
| 2026-12-24 | Skill `stage-harness` | Changed. `/code-review ultra` is no longer a closing step (user decision: the diff exceeded its size limit and the project's own tests are trusted) |
| 2026-12-24 | ReShade 6.8.0 with a fix of our own (parent repository: `app-archive/Opcion B - correccion Reshade/`, with the modified files, patch, instructions and `compilar.ps1`) | New, requested by the user. Unofficial build: it unregisters a D3D12 descriptor heap before deleting its proxy, so ReShade no longer reads freed memory. The demo on the test PC runs with it. To be replaced by official ReShade 6.9.1 or later in part 1_C (`STAGE1_PLAN_1C-RESHADE_6.9.1.md`) |
| 2026-12-24 | Harness V3 test modes `eval_pause` and `eval_pause_released` (demo repository: `ngx_dlss_demo/NGXWrapper.cpp`, `dx11-diagnostic-harness-V3.ps1`, `harness/Harness.Assert.Visible.ps1`; parent repository: `mutations.json` of the `stage-harness` skill) | Requested by the user. The demo presents frames for 1.5 s without evaluating DLSS, as games do while a menu is open. The add-on must log the pause and the return as `level=INFO`, leave no error in its status and show its image again. `eval_pause_released` also releases the DLSS feature meanwhile: that must not be reported as a pause. Nine mutations were added, 9 of 9 detected |
| 2026-12-24 | Harness V3 test modes `optimal_query` and `optimal_query_other` (demo repository: `ngx_dlss_demo/NGXWrapper.cpp`, `dx11-diagnostic-harness-V3.ps1`, `harness/Harness.Assert.Visible.ps1`; parent repository: `mutations.json` of the `stage-harness` skill) | New values of `-AddonVisibleDemo`. From evaluate 200 the demo asks NGX for the optimal render size with the same parameter block it evaluates with, as Sons Of The Forest does; that call overwrites the output size in the block. They provoke bug G1 (the add-on recreated the upscaler at the render size). The demo logs what the block held before and after (`ngx_dx11_optimal_query`) and the harness requires it. Ten mutations were added, 10 of 10 detected |
| 2026-12-24 | Harness V3 supersampled reference (demo repository: `ngx_dlss_demo/ReferenceImage.*`, `harness/Harness.Assert.Visible.ps1`) | New. `-AddonVisibleReference` renders the same frame with 64 samples per output pixel and checks that the upscaled image is closer to it than every trivial upscale; `-AddonVisibleReferenceInputs` only logs hashes of the upscaler inputs. Off by default. The older check against DLSS stays. At frame 1920 the demo camera is outside the scene (sky only), so every upscaler, DLSS included, fails there |
| 2026-12-24 | Harness V3 detectors (demo repository: `harness/Harness.Detectors.ps1`, `harness/Harness.Assert.Visible.ps1`, `ngx_dlss_demo/DebugLayers.*`) | New. `-DebugLayers` turns on the DirectX debug layers in the demo, `-AppVerifier` runs the renamed demo copy under Application Verifier, `-DebugControl` makes a deliberate mistake to prove each detector works. More demo test modes (`-AddonVisibleDemo`) and add-on test switches (`-AddonVisibleInject`), with new events and `vis-*` mutations. Cases that evaluate FSR 2.2 now ask for it by name, because the add-on default is FSR 3.1. Closing pass run on 2026-12-24 |
| 2026-12-23 | Windows "Graphics Tools" and Application Verifier (test PC, not in the repository) | Graphics Tools installed (`Tools.Graphics.DirectX~~~~0.0.1.0`). Application Verifier turned on only for the image name `ngx_dlss_demo_av.exe`, a renamed copy of the demo; the normal demo is not affected. Turn off: `appverif -disable * -for ngx_dlss_demo_av.exe` (administrator) |
| 2026-12-23 | Harness V3 (`dx11-diagnostic-harness-V3.ps1`, demo repository) | Changed. New case `-AddonVisibleOnly` (the add-on image reaches the DLSS output the demo uses) with its `-AddonVisible*` switches; new `vis-*` mutations. Closing pass run on 2026-12-24 |
| 2026-12-23 | Tool `check_map_table.py` (`.claude/skills/stage-harness/scripts/`) | New. Compares the run tables of the evidence map with the run logs: `python -I -X utf8 check_map_table.py --section "E1.14b1" --date 20261223` |
| 2026-12-23 | Tool `Test-RepoHygiene.ps1` (same folder) | Changed. The vendored ImGui 19250 headers (`external/reshade_imgui_19250/`) are checked by SHA256 instead of by line endings |
| 2026-12-23 | Skill `stage-harness` | Changed. New section "Order of a closing": review before the freeze, only affected mutations while developing, one closing pass, a cold reviewer and Windows/DirectX detectors before it, real games only at the middle and end of a stage |
| 2026-12-23 | Plugins `superpowers` and `ralph-loop` | Turned off for every project in the user settings (`~/.claude/settings.json`), and here also in the uncommitted `.claude/settings.local.json`. They were never used here. A new project asks four short questions first and turns one on only there, if it fits |
| 2026-12-25 | Harness `-AddonNativeSROnly` (`harness/Harness.NativeSR.ps1`), demo test settings `OPTISCALER_DEMO_SR_TEST` and `bbcycle=N` / `modefs@N` / `load=N` | New (E1.14f1, Sonnet 5.6). Cases of NativeSR: image, mouse, window given back, resolution changes, injected failures, with negative controls. Needs the window on screen; the click cases use the real mouse |
| 2026-12-25 | `-AddonNativeSROnly`: 13 cases more (`nsr-blt` `nsr-bgra` `nsr-srgb` `nsr-aspect` `nsr-modes` `nsr-release` `nsr-second` `nsr-mt` `nsr-poll` `nsr-alttab` `nsr-redevice` `nsr-altenter` `nsr-dlss`); demo `OPTISCALER_DEMO_SR_TEST` `swap=blt` `buffers=N` `format=bgra\|srgb` `mt`, actions `poll` `fscycle=N` `modeA` `modeB` `release_thread` `other_window` `redevice` `assoc0` `aaoff` | New (E1.14f1 fixes A, Sonnet 5.6). `nsr-alttab` and `nsr-altenter` send real keys; test inject `nsr_no_tearing` |
| 2026-12-25 | `-AddonNativeSROnly`: `nsr-moving`, `nsr-hud`; demo `stops=A/B/C` (scene held at those frames) and SR_TEST `hud=lines` (test HUD with text, icons and thin lines, drawn without the diagnostics) | New (E1.14f1 item A14, Sonnet 5.6). Picture against native with moving objects; HUD area measured apart, crops saved |
| 2026-12-25 | `-AddonNativeSROnly`: `nsr-wmsize` `nsr-moved` `nsr-noresize` `nsr-releasing` `nsr-otherchain` `nsr-minfull` `nsr-refused`; click checks also read `GetCursorInfo` and `GetMessagePos`; demo FG_TEST `wmresize` `movewin` `retarget` `waitflag` `release` `msaa4` `overlap` `minfull` `badhandle`; inject `nsr_fail_enter` `nsr_fail_resize` `nsr_fail_resize_later` | New (E1.14f1 fixes B, from the cold review, Sonnet 5.6). Each failed with the previous add-on before the fix, except `nsr-otherchain` (an accepted limit: only its log line is new) |
| 2026-12-25 | Skill `stage-harness`: `SKILL.md` (selector `-AddonNativeSROnly`, f1 closed), `references/events-schema.json` and `known-events.txt` (event `addon_nativesr`); work tools outside the repositories (`..\E1.14f-notes\close`: `close.sh`, `close-rest3.sh`, `post.sh`, `docs.py`, `docs2.py`, `compare.ps1`) | Changed / new (E1.14f1 closing, Opus 5.6): single closing pass on frozen files, general mutation suite with 3 jobs, log schema, golden metrics and log reading against the reference runs |
| 2026-12-25 | Tool `link_images.py` (skill `stage-harness`), called at the end of `unified-dx11-harness.ps1`; `optimize_runs.py` skips the new folder | New (asked by the user, built by Opus 5.6): album `harness-runs/_imagenes` with a hard link to every picture of the runs, named after the run and what it shows, plus the side by side comparisons saved in `E1.14f-notes/comparativas`; no extra disk space, nothing deleted |
| 2026-12-25 | Demo scene bench, group 1 (`ngx_dlss_demo/SceneBench.{h,cpp}`, variable `OPTISCALER_DEMO_SCENE_BENCH`), picture probe `OPTISCALER_DEMO_FRAME_PICTURE=<file.png>@N`, harness `-SceneBenchOnly` (`-SceneBenchCase`, `-SceneBenchReference`, `harness/Harness.SceneBench.ps1`, cases `bench-*`); work tools outside the repositories (`..\E1.14f-notes`: `bench-harness.ps1`, `bench-run.py`, `bench-view.py`, `bench-mutate.py`) | New (E1.14f scene bench, Sonnet 5.6): deterministic test scene with known motion vectors and regions for f2-f4, camera pan/turn in four directions (`pan|turn=h|v|d1|d2`, check B10), pictures described in `link_images.py`; after a cold review: tokens `resize=N`, `shadow=off`, strict values, checks tightened (local minimum, jitter, lights one by one, HUD masks, resize, bad values), off unless the variable is set; closed 2026-12-26 |
| 2026-12-26 | Work tool outside the repositories `..\E1.14f-notes\close-bench\post-part.sh` (`check`, `big`, `small`); `SKILL.md` of `stage-harness` (selector `-SceneBenchOnly`) | New / changed (asked by the user, Opus 5.6): the closing checks that only read runs (golden, schema, log reading) split into independent parts that run at the same time; the same checks as `post.sh` |
| 2026-12-26 | Third-party frame generation libraries, kept outside the repositories in `..\E1.14f-downloads` (`realdody-xefg-xmx` build-10, `dlssg-to-xefg-29`, `mfg-unlocker-1.8.1`, `dlss-enabler-4.8.11`) | Downloaded or copied, the first and the last now in use, the other two not run (asked by the user, Opus 5.6): to take XeFG and FSR-FG above x2; DLSS-G keeps its official library |
| 2026-12-26 | Add-on: `OPTISCALER_ADDON_FG=dlssg+arturs` and `dlssg+custom:<folder>` (new `AddonNgxRedirect.{h,cpp}`). Harness V3 `-AddonFrameGenOnly`: cases `fg-live-xefg-mfg`, `fg-live-fsrfg-mfg`, `fg-mfg-restart-*`, `fg-mfg-smoke-*`, `fg-mfg-foreign-fsrfg`, line `FG_NOT_STAGED`; test tokens `fg_provider_*`, `fg_no_redirect`, `fg_watch_*`, `fg_core_unanswered`; demo test mode `foreign_ngx`; the demo's debug layer log counts D3D12 errors per resource (`count_resource`, `resource_keys`); `references/events-schema.json` (`requested` of `addon_fg` is text) | New / changed (asked by the user, Sonnet 5.6 and Opus 5.6): XeFG and FSR-FG at x4 with unofficial, unsigned community libraries, which are never in the repositories; official cases unchanged |
| 2026-12-26 | Work tools outside the repositories: `..\E1.14f-notes\fg-mfg\phase2.ps1` (one frame generation test per call) and `..\E1.14f-notes\close-mfg\step.sh` (closing pass in short steps; runs the user's Mem Reduct between tests when RAM is low); `SKILL.md` of `stage-harness` | New / changed (Sonnet 5.6 and Opus 5.6; Mem Reduct allowed by the user) |
| 2026-12-26 | Harness V3 `-CompareOnly` (case `compare`, `-ComparePresentMon`, new `harness/Harness.Compare.ps1` and `Harness.CompareLib.ps1`); demo: `quality=<mode>` and `tearing` in `OPTISCALER_DEMO_SR_TEST`, `layers=` in `OPTISCALER_DEMO_SCENE_BENCH`; work tools outside the repositories `..\E1.14f-notes\compare-demo\` (`compare.ps1`, `summary.py`, `mutate.py`, `errmap.ps1`) | New (asked by the user, Sonnet 5.6 and Opus 5.6): NativeSR against native, Windows stretch, DLSS, FSR 3.1 and XeSS on the scene bench; off unless selected; closed 2026-12-26 |
| 2026-12-26 | Work tool outside the repositories `..\E1.14f-notes\free-ram.ps1` | New: when free RAM is below a limit (5000 MB by default) and no test is running, runs the user's Mem Reduct with the areas ticked there (all 8), waits until memory settles and reports before and after. Requested by the user; written by Opus 5.6. Checked: enough RAM, test running, and a real cleaning (4505 to 8352 MB free) |
| 2026-12-26 | Harness V3 `-DiagOnly` (`-DiagCase writes,capture`; new `harness/Harness.Diag.ps1`): what each scene bench effect writes, and NativeSR's own pictures. Add-on: `OPTISCALER_ADDON_NATIVESR_CAPTURE=<folder>\|<first>-<last>` (off by default, environment only) and test modes `nsr_fail_capture_format`, `nsr_fail_capture_write`. Demo: the scene bench tags its back buffer with the frame number; `sr_present_failed` line; no tearing in exclusive fullscreen. V3 now refuses `-DiagCase`, `-ComparePresentMon`, `-SceneBenchCase` and `-SceneBenchReference` without their mode | New, asked by the user (diagnostic round of E1.14f); Sonnet 5.6, reviewed by Opus 5.6 and a cold Sonnet 5.6 reviewer |
| 2026-12-26 | `SKILL.md` of `stage-harness` | Changed (Opus 5.6): notes on `-CompareOnly`, `-DiagOnly`, `free-ram.ps1` and how to split the NativeSR suite in parts |
| 2026-12-26 | `free-ram.ps1` (work tool, `..\E1.14f-notes`) | Changed (asked by the user, Opus 5.6): closes Mem Reduct's final message by itself. The message belongs to an administrator copy, so Windows refuses clicks and keys; the script stops only that new instance of Mem Reduct's own scheduled task, once the message shows. The copy in the taskbar is not touched. Prints `message_closed` and `left_open` |
| 2026-12-26 | Work tool outside the repositories `..\E1.14f-notes\f3\gamevec` (`vecprobe.addon64`, `analyse.exe`) | New (Sonnet 5.6, brief by Opus 5.6): passive ReShade add-on for D3D11 x64 that records a few frames on request, and an offline analyser that looks for the depth, motion vectors, jitter and picture before the HUD of a game, or abstains. Tested only in the demo: no wrong answer in 9 recordings and 8 provoked variants; no real game yet. Use: `README-USE.md` in that folder |

## HOW TO
**0. Install the `stage-harness` Claude Code skill (after cloning)**

The repository ships a project skill at `.claude/skills/stage-harness/` (harness run summaries, regression runner, replay mutations, repo hygiene, run-metric comparison, worker/checker brief templates and the log-reading policy). It is active automatically when Claude Code runs inside this repository. Once you have downloaded the repository, if you also want it available in your other projects, open Claude Code in the repository root and send Claude this prompt:

```text
Copy the project skill folder .claude/skills/stage-harness/ (including scripts/ and references/) from this repository into my user skills folder (%USERPROFILE%\.claude\skills\stage-harness\ on Windows, ~/.claude/skills/stage-harness/ elsewhere). Do not overwrite an existing copy without asking me first; if one exists, show me the differences. Keep files byte-identical (ASCII, CRLF). Afterwards list the copied files, verify their SHA256 hashes match the originals, and confirm the skill appears in the available skills list.
```

The project also ships two hooks in `.claude/settings.json` (`.claude/hooks/pre-guard.ps1` blocks deleting anything inside `harness-runs` and any change to the archived V1/V2 harnesses and the archived `TemporalDiagnostics-pre-E1.12.*` copies (hashes in `archive/ARCHIVE_HASHES.txt`); `.claude/hooks/post-hygiene.ps1` runs the hygiene check after edits to the project's own code files). Open `/hooks` once (or restart Claude Code) after cloning so they load.

----------------------------------

**- Claude Code sessions: start, resume and access them**

One session per Stage (Etapa). At the end of each session Claude writes `STAGE<n>_HANDOFF-NEXT_STEPS.md` in this repo and exports the conversation as `.md` to the Handover folder; the next session starts fresh from that handoff (cheaper than resuming a huge session). Local session transcripts live in `%USERPROFILE%\.claude\projects\C--Users-USER-Documents-Optiscaler-as-ReShade-Addon-OptiScaler-as-ReShade-Addon-32-64bits\<session-id>.jsonl` (kept 10 years: `cleanupPeriodDays: 3650` in `%USERPROFILE%\.claude\settings.json`). Archived sessions cost no tokens.

*a) Start a NEW session (recommended, e.g. a new Stage) with access to the extra folders*
```powershell
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits
claude --add-dir "$env:APPDATA\Code\User" --add-dir "$env:USERPROFILE\.copilot" --add-dir "G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade\Para Claude y-o la IA - Handover"
```
Then paste the start prompt Claude gave you at the end of the previous session (it tells Claude to read `CLAUDE.md`, its memory and the latest `STAGE*_HANDOFF-NEXT_STEPS.md`).

*b) Resume an existing session by its id (loads its whole context again: expensive for long sessions)*
```powershell
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits
claude --resume <session-id> --add-dir "$env:APPDATA\Code\User" --add-dir "$env:USERPROFILE\.copilot" --add-dir "G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade\Para Claude y-o la IA - Handover" --add-dir "C:\Program Files (x86)\Steam\steamapps\common" --add-dir "C:\Users\USER\Documents\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Configuraciones Resident Evil Requiem\6 - DLLs actualizados DLSS XESS FSR"
# example: claude --resume 988636ed-da76-446a-843b-8d935cce6d94 ...
# ........................ ef7e7b56-bb4e-40f2-ad28-a84d18ce9abc
# ....24/12/2026 02:17am.. 1b19b2e7-9528-4cd7-9b45-34add0e6557b | Escribir: "'recap: Estamos cerrando la parte 1_A (add-on DX11 utilizable): código revisado, listo para congelar y hacer las pruebas de cierre. Falta que decidas si FSR 2.2 se queda con su defecto documentado, sin recompilar la librería de AMD; detalles en STAGE1_HANDOFF-NEXT_STEPS.md. (turn off recaps in /config)'... sí, apruebo dejar FSR 2.2 documentada, congela y sigue; la primera opción. Lo de "Recompilar la librería" lo podemos intentar corregir a lo último de esta etapa."
# ......27/12/2026 04:10am.. cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits
# >> claude --resume 6b3df0b1-8e0e-4893-904b-b6840bce7316 --add-dir "$env:APPDATA\Code\User" --add-dir "$env:USERPROFILE\.copilot" --add-dir "G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade\Para Claude y-o la IA - Handover" --add-dir "C:\Program Files (x86)\Steam\steamapps\common" --add-dir "C:\Users\USER\Documents\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Configuraciones Resident Evil Requiem"
```

*c) Pick a session from a list, or continue the most recent one*
```powershell
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits
claude --resume     # interactive list of this folder's sessions
claude --continue   # reopens the most recent session in this folder
```
(Add the same `--add-dir ...` arguments as in a) if the session needs those folders.)

*d) View sessions on claude.ai (web / mobile app) with `autoUploadSessions`*
- `%USERPROFILE%\.claude\settings.json` contains `"autoUploadSessions": true`: local sessions are mirrored to your claude.ai account as **view-only** copies (no remote control). Open claude.ai/code (or the Claude mobile app, Code section) with the same account and pick the session. Applies to sessions started after the setting was added.
- To also *control* a running PC session from the web/phone, start it with `--remote-control` (or type `/remote-control` inside it); the PC must stay on. Check `claude --help` if the flag name differs.

*e) Read a past conversation without resuming it (no tokens)*
- Open the exported `.md` in the Handover folder: `G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade\Para Claude y-o la IA - Handover\Conversacion Claude Code - sesion <id> (<date>)\conversacion-claude-code-parte-NN.md` (also reachable from Google Drive on the phone).
- To work on it again, prefer a): start a new session and point Claude to the latest `STAGE*_HANDOFF-NEXT_STEPS.md` (or to a specific part of the exported `.md` if you need an old detail) instead of resuming the old session with b)/c).

**I. Push changes in the NGX DLSS Demo**

Each Stage uses one branch with the **same name in both repositories** (app and demo). Part 1_A: `1_Add-on_nativo_x64` (closed). Part 1_B: `1B_Add-on_x64_DX9-DX12_Vulkan`. Part 1_C: `1C_ReShade_6.9.1`. Stage 2: `2_Puente_IPC_x86-x64`. In a new Stage, replace the branch name in the commands below (see IV in the app README).

#General location from Optiscaler as ReShade Addon to access NGX DLSS Demo folder
```bash
cd external/Probe-Diagnostics-ngx_dlss_demo
git checkout 1B_Add-on_x64_DX9-DX12_Vulkan
git add .
git commit -m "Description_for_changes_in_the_demo"
git push origin 1B_Add-on_x64_DX9-DX12_Vulkan
```

#Particular location from Optiscaler as ReShade Addon to access NGX DLSS Demo folder
```bash
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits\external\Probe-Diagnostics-ngx_dlss_demo; git checkout 1B_Add-on_x64_DX9-DX12_Vulkan; git add .; git commit -m "Description_for_changes_in_the_demo"; git push origin 1B_Add-on_x64_DX9-DX12_Vulkan
```

----------------------------------

**II. Push changes in the Optiscaler as ReShade Addon app**

#General location to access Optiscaler as ReShade Addon
```bash
cd OptiScaler-as-ReShade-Addon-32-64bits
git checkout 1B_Add-on_x64_DX9-DX12_Vulkan
git add external/Probe-Diagnostics-ngx_dlss_demo
git add .
git commit -m "Description_for_changes_in_the_app"
git push origin 1B_Add-on_x64_DX9-DX12_Vulkan
```

#Particular location to access Optiscaler as ReShade Addon
```bash
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits; git checkout 1B_Add-on_x64_DX9-DX12_Vulkan; git add external/Probe-Diagnostics-ngx_dlss_demo; git add .; git commit -m "Description_for_changes_in_the_app"; git push origin 1B_Add-on_x64_DX9-DX12_Vulkan
```

----------------------------------

**III. Push changes in both NGX DLSS Demo & Optiscaler as ReShade Addon app at once**

#Particular git push for both demo and and app
```bash
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits\external\Probe-Diagnostics-ngx_dlss_demo; git checkout 1B_Add-on_x64_DX9-DX12_Vulkan; git add .; git commit -m "Description_for_changes_in_the_demo"; git push origin 1B_Add-on_x64_DX9-DX12_Vulkan; cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits; git checkout 1B_Add-on_x64_DX9-DX12_Vulkan; git add external/Probe-Diagnostics-ngx_dlss_demo; git add .; git commit -m "Description_for_changes_in_the_app"; git push origin 1B_Add-on_x64_DX9-DX12_Vulkan
```

----------------------------------

**IV. Start a new Stage: same branch name in both repositories**

Both repositories must be clean and pushed first (`git status` in each one). Example for Stage 2:
```powershell
cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits\external\Probe-Diagnostics-ngx_dlss_demo; git checkout 1B_Add-on_x64_DX9-DX12_Vulkan; git checkout -b 2_Puente_IPC_x86-x64; git push -u origin 2_Puente_IPC_x86-x64; cd C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits; git checkout 1B_Add-on_x64_DX9-DX12_Vulkan; git checkout -b 2_Puente_IPC_x86-x64; git push -u origin 2_Puente_IPC_x86-x64
```
Then update the branch name in I-III of both READMEs, in `.gitmodules` and in `CLAUDE.md`.


## Thanks
* @PotatoOfDoom for CyberFSR2
* @Artur for DLSS Enabler and helping me implement NVNGX api correctly
* @LukeFZ & @Nukem for their great mods and sharing their knowledge 
* @FakeMichau for continous support, testing and feature creep
* @QM for continous testing efforts and helping me to reach games
* @TheRazerMD for continous testing and support
* @Cryio, @krispy, @krisshietala, @Lordubuntu, @scz, @Veeqo for their hard work on (now outdated) [compatibility matrix](https://docs.google.com/spreadsheets/d/1qsvM0uRW-RgAYsOVprDWK2sjCqHnd_1teYAx00_TwUY)
* And the whole DLSS2FSR community for all their support

## Credit
This project uses [FreeType](https://gitlab.freedesktop.org/freetype/freetype) licensed under the [FTL](https://gitlab.freedesktop.org/freetype/freetype/-/blob/master/docs/FTL.TXT)

### ReShade add-on research references (non-commercial)
* **GITC-Uplift** ([ghostinthecamera/GITC-Uplift](https://github.com/ghostinthecamera/GITC-Uplift)): Copyright (c) 2026 Hussain Abdullah, MIT License (full text in `external/Probe-Diagnostics-ngx_dlss_demo/LICENSE.txt`). Three diagnostics in this fork are *inspired by* its ideas, with original code written for this project: tolerant `NVSDK_NGX_Parameter` readback with type fallbacks (`external/Probe-Diagnostics-ngx_dlss_demo/ngx_dlss_demo/NgxParamReader.h`, `event=ngx_param_readback`), motion-vector sanity limits (non-finite values and a ±2-canvas range, `event=mv_sanity`) and a reset-aware jitter-delta tracker (`event=jitter_delta`). No GITC-Uplift source file is copied or redistributed.

* **iMMERSE / MartysMods Launchpad** ([martymcmodding/iMMERSE](https://github.com/martymcmodding/iMMERSE)): Copyright (c) Pascal Gilcher, all rights reserved (proprietary license, no redistribution). Consulted only as a conceptual reference for how a ReShade effect derives optical-flow motion vectors and normals from the depth buffer. **No iMMERSE code, shader or asset is copied, modified or redistributed by this repository.**

These references are used for non-commercial research and interoperability analysis only. This notice is not legal advice; the respective licenses govern.

## Sponsors
<table>
 <tbody>
  <tr>
   <td align="center"><img alt="[SignPath]" src="https://avatars.githubusercontent.com/u/34448643" height="30"/></td>
   <td>Free code signing on Windows provided by <a href="https://signpath.io/">SignPath.io</a>, certificate by <a href="https://signpath.org/">SignPath Foundation</a></td>
  </tr>
 </tbody>
</table>
