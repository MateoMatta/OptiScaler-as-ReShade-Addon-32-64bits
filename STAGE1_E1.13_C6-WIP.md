# E1.13 parte 2 (C6): encargo pendiente (Opus 5.6, 2026-12-22)

> **Historico (2026-12-22):** E1.13 esta cerrada. Lo vigente: `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`, "C6 cerrado". Despues de escribir este archivo el C++ cambio otra vez (dispositivo ajeno), asi que sus corridas y hashes son de un binario anterior.

Estado: **no empezado**. El worker Sonnet se detuvo por la pausa del usuario a los pocos minutos, antes de cambiar archivos o lanzar corridas (`git status` igual; sin carpetas `run-*` nuevas tras `run-20261222-003648`). Lanzar un worker Sonnet nuevo con el encargo literal de abajo; cambiar solo la ruta "Scratch" por la de la sesion nueva.

Al terminar E1.13, preguntar al usuario si se borra este archivo (y `STAGE1_E1.11c_WIP.md`).

## Encargo literal

```text
You are the implementer for E1.13 part 2: close exit criterion C6 ("lifecycle: resize, several swapchains, late resource, no leaks or duplicated events" repeated WITH C1-C4 active).

ROOT = C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits
DEMO = ROOT\external\Probe-Diagnostics-ngx_dlss_demo (separate git repo)
Scratch: C:\Users\USER\AppData\Local\Temp\claude\s\067129394582\scratchpad\c6 (create it)
Read first and obey: ROOT\CLAUDE.md, ROOT\.claude\skills\stage-harness\SKILL.md, its references\briefs\worker-common.md. Then the section "E1.13 - Cierre" of ROOT\STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md (C6 detail).
Both repos have uncommitted E1.13 work: keep it. Never commit or push. Never delete logs or run folders. Do not touch DEMO\archive or external\FidelityFX-SDK-V2. Do NOT edit any .md file: the parent does that; give the facts in your report.

## Known facts (verify, do not trust)
- resource-resize-dlss runs C1-C3 + evaluation but not C4 (HUD). resource-resize, multi-swapchain and late-addon-resource run under TAA, so the add-on observes 0 evaluates.
- The demo resizes at frames 120 and 240 (DemoMain.cpp ~861/867). HUD samples are only at frames 30/60/90/120 in the demo (TD_Hud.cpp:317) and in the add-on (OptiScaler\AddonHudResources.cpp:143). So the HUD handoff has never been checked after a resize.
- `-aamode` and `-diagnostic-hud` are plain demo arguments; case data is in DEMO\harness\cases.psd1; env in Harness.Case.Env.ps1; assertions in Harness.Assert.Hud.ps1 / Harness.Assert.NgxHud.ps1. Many assertion files key on the case name.

## Task
1. Add one opt-in harness selector (suggested -AddonLifecycleOnly, used with -AddonUpscaleActive or implying it) that runs three DLSS cases with C1-C4 and the evaluation all active: resize, multi-swapchain, late add-on resource. Default suite, existing selectors and their results must not change. Reuse the existing assertions of each original case; do not duplicate them or weaken them. If reusing the case name breaks an assertion that legitimately depends on TAA, use a new case name and say which assertion was adapted and why.
2. HUD sampling after the resize: extend the sampled frames in demo and add-on ONLY under an explicit opt-in (default behaviour and log output unchanged). There must be HUD samples in the original size, after the first resize and after the second one; the add-on must find the NEW tagged textures (pointers differ or size differs from before) and the harness must compare demo and add-on pointer by pointer, sizes and hud_pixels, for every sample.
3. No leaks / no duplicates, as assertions on log lines: features_created == releases; one core_init, one core_shutdown per add-on log; no duplicated addon_ngx_evaluate or addon_hud_resources for the same frame; for the resize case, tracked resource lifetime ends with remaining=0 if that event is available there. For handles, use what the add-on already logs (handles_before/after) and state exactly what it can and cannot prove; do not invent a leak claim.
4. Late add-on case: the add-on is loaded late. Establish from the logs what C1-C4 can observe before and after the load, and assert only what is true.
5. At least one negative control per case (for example: HUD tag skipped after resize via the existing no-tag switch, observer off) that FAILS for its own reason, plus mutations in references\mutations.json for each new assertion, with one control.
6. Small extra in the demo, separate and easy to revert: ReShade.log warns `ID3D11Device0/1 ... inconsistent (15)` at exit only in the HUD cases. Hypothesis: the file-global `hudState` (TD_Hud.cpp:44) keeps its handles until process exit, after the device is released. Release them at the proper place during demo shutdown and see whether the warning disappears in hud-resources and hud-observe. If it does not, revert that change and report.

If something turns out not to be possible (for example the demo cannot run DLSS with several swapchains), stop on that item, prove it with a log line, and go on with the others.

## Builds and runs
C++ changes, so rebuild add-on and demo (Release x64) and also check that the proxy build (/p:OptiScalerFrontend=Proxy) compiles WITHOUT leaving a proxy binary in place of the add-on; record the new SHA256 of the .addon64 and of the demo exe. Freeze everything, then with the final binaries, one harness at a time (free RAM above 3 GB before each suite):
- the new selector, twice; its negative controls;
- Invoke-StageRegression (cycle, selectors, full suite 18/18, shader-bindings on);
- selectors ngx-observe, hud-observe, core-init, upscale-create (-SecondsPerCase 120), upscale-eval;
- full suite with -AddonUpscaleActive, 18/18;
- all-target-bindings active with -AddonUpscaleStateSentinel (PASS) and with -AddonUpscaleStateNoRestore (FAIL);
- upscale-create with -AddonUpscaleCreateLeak (FAIL).
CPU-only checks (Get-RunSummary, Test-LogSchema, Compare-RunMetrics -Golden, mutations) may overlap each other but not a harness run. Update events schema / known events only for events you added. Do not refresh golden. Mutations: all groups whose baseline or assertion code you touched, plus the new ones; state which groups were not rerun. Test-RepoHygiene -Changed at the end.
Every child process non-interactive with a timeout; no long sleeps; leave no process running.

## Report
MODEL line first. What changed per file and why; table of runs (id, purpose, result, key line); how each of C1-C4 is shown active in each of the three cases (exact log lines); what is proven about leaks and what is not; result of item 6; deviations; anything still open. Do not claim a check you did not run. End with FINAL-COLD-CHECK: no.
```
