# E1.13 part 2 (C6): progress at the pause (worker MODEL=claude-sonnet-5-6, 2026-12-22 about 01:30)

> **Historico (2026-12-22):** E1.13 esta cerrada. Lo vigente: `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`, "C6 cerrado". Despues de escribir este archivo el C++ cambio otra vez (dispositivo ajeno), asi que sus corridas y hashes son de un binario anterior.

Paused because the user is about to restart Claude Code. No commit, no push, no other .md edited.
ROOT = C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits
DEMO = ROOT\external\Probe-Diagnostics-ngx_dlss_demo
S    = C:\Users\USER\AppData\Local\Temp\claude\s\474725662138\scratchpad\c6  (scratch; may be lost)

## Final binaries (frozen; C++ unchanged since the runs listed as closing)

- ROOT\x64\Release\a\OptiScaler.addon64  SHA256 cf9e041ecd18f3f83d663dced7ac5d067157bedcfddb4232314cc05eedbaf5b7
- DEMO\build\ngx_dlss_demo\Release\ngx_dlss_demo.exe  SHA256 3db11ce0cb89a592d47836742189350760be66b6c18d87be756ad5c3b532e08a
- First add-on build (before the swapchain fix, only used by run-20261222-010707): 78db2d6eea26bd136772bdea19cb35898505e4d591e61bf17805e67f90908459

## Changes of this session and why

C++ add-on
- OptiScaler\dllmain.cpp: live D3D11 swapchains are tracked (map swapchain -> device, own SRWLOCK). The add-on upscale
  feature is released on a non-resize destroy_swapchain only when it was the device's LAST swapchain. Before, destroying
  any swapchain released it (defect proven by run-20261222-010707: addon_upscale_release at 01:07:44.623 while the
  primary swapchain lived, then a second addon_upscale_eval_create at frame=121).
- OptiScaler\AddonHudResources.cpp: opt-in OPTISCALER_ADDON_HUD_EXTRA_FRAMES=1 samples every 30th frame from 30 to 300
  (default 30..120 and default log text unchanged; with opt-in the line says rule=every_30_from_30_to_300).

Demo
- ngx_dlss_demo\TD_Hud.cpp: opt-in OPTISCALER_DEMO_HUD_EXTRA_FRAMES=1 (same frames); OPTISCALER_DEMO_HUD_NO_TAG=2 tags
  only the first texture pair (control "no tag after resize"); release_diagnostic_hud() (item 6).
- ngx_dlss_demo\TemporalDiagnostics.h: declares release_diagnostic_hud.
- ngx_dlss_demo\DemoMain.cpp: verify_multiple_swapchains / verify_late_addon_resource also called after the DLSS
  evaluate (both return unless their env var is set; before, they only ran in the TAA path); release_diagnostic_hud()
  before deviceManager->Shutdown().

Harness (DEMO)
- dx11-diagnostic-harness-V3.ps1: -AddonLifecycleOnly (implies -AddonUpscaleActive), -AddonHudNoTagAfterResize.
- harness\cases.psd1: the selector runs resource-resize-dlss (-aamode dlss -diagnostic-resize -diagnostic-hud),
  multi-swapchain and late-addon-resource (-aamode dlss -diagnostic-hud). Case names kept so their assertions apply.
- harness\Harness.Cases.ps1: new switch in the "only one targeted mode" list.
- harness\Harness.Case.Env.ps1: HUD observe + extra frames for the selector; NoTag / NoTagAfterResize;
  -AddonNgxObserveOff also applies to it; $lateDirectory is now set in replay too (needed by -ReplayDir).
- harness\Harness.Prelude.ps1: the two new env names are saved/restored.
- harness\Harness.Assert.Hud.ps1: Assert-AddonHudObserve also compares the size of every sample (applies to hud-observe
  too, stronger) and reports several hud_tag statuses; new Assert-AddonLifecycle (no duplicated evaluate, created ==
  releases, resource_lifetime_device_end remaining=0, one hud_tag per creation with expected sizes, every sample uses
  the latest tag, every creation sampled, samples after frame 120, late add-on log contents).
- harness\Harness.Assert.NgxHud.ps1: calls those for the selector.
- harness\Harness.Assert.Pipeline.ps1: ONLY under -AddonLifecycleOnly the "primary add-on observed the pre-registration
  creation" check matches size=32x32 format=28 and requires it to be the last lifetime event of that address before the
  demo marker (under DLSS the address is reused by add-on staging textures; the unadapted check failed in 010707).
- (The other uncommitted lines in Hud.ps1 and V3 are earlier E1.13 work.)

Tooling
- .claude\skills\stage-harness\references\mutations.json: baselines life-resize, life-multi, life-late (all
  run-20261222-010919) and 12 mutations life-*. NOT RUN YET.
- Not mine: changes in references\briefs\*.md and references\log-reading-modes.md (parent); DEMO\tools\
  HARNESS_EXTRACT_FOR_UNIQUE_TEST.ps1 and run-20261222-0055*..0058* (parent's D6 test, untouched).

## Runs (all launched with S\run.sh, text below; all with -SkipOptiBuild -SkipDemoBuild -ContinueOnError)

| id (run-20261222-) | HarnessArgs (+ extra) | purpose | result | key line |
|---|---|---|---|---|
| 010707 | -AddonLifecycleOnly | first run, OLD add-on 78db2d6e | 1/3 (STALE, defect evidence) | multi: 0 addon_upscale_eval_recreate lines for 2 creations; late: primary add-on did not observe pre-registration resource creation |
| 010919 | -AddonLifecycleOnly | closing 1 | 3/3 PASS | resize features_created=3 releases=3 hud 640x360:4,800x450:4,640x360:2; multi/late features 1/1; device_end_remaining=0 |
| 011103 | -AddonLifecycleOnly | closing 2 | 3/3 PASS | same facts |
| 011251 | + -AddonHudNoTag | control | 0/3 FAIL as intended | addon_hud_resources status=missing on frame 30, demo hud_tag status=skipped |
| 011356 | + -AddonHudNoTagAfterResize | control | resize FAIL, other 2 PASS | status=missing on frame 150, hud_tag status=tagged,skipped |
| 011525 | + -AddonNgxObserveOff | control | 0/3 FAIL | expected exactly one addon_upscale_eval_mode line, saw 0 (log has addon_upscale_eval_error reason=ngx_observer_not_enabled) |
| 011648..011831 | Invoke-StageRegression.ps1 -SkipBuild (cycle + 7 selectors, -FastExit) | regression | all PASS | regression-20261222-011648.md |
| 011840 | same, full suite (shader-bindings on) | regression | 18/18 PASS | HARNESS_SUMMARY passed=18 failed=0 |
| 012455 | -AddonNgxObserveOnly -FastExit | selector | PASS | paired=28 pointers_equal=4/4 |
| 012515 | -AddonHudObserveOnly -FastExit | selector | PASS | demo_samples=4 paired=4 |
| 012535 | -AddonCoreInitOnly | selector | PASS | hooks_installed=0 |
| 012555 | -AddonUpscaleEvalOnly | selector | PASS | evaluates=2688 failures=0 |
| 012626 | -AddonUpscaleCreateOnly + -SecondsPerCase 120 | selector | PASS | cycles=100 handles 941->941 |

Closing evidence with the final binaries and harness: 010919 to 012626. Stale: 010707. mutations.json was edited
between 011525 and 011648 (replay library only, no harness or C++ change).

Test-LogSchema on 010919 and 011103: SCHEMA_OK (201312 and 208094 lines). Other runs not checked yet.
Lifecycle logs: only summary/assertion lines and targeted greps were read; no full read yet (parent does the approved
method). New sub-stage runs need it.

## Item 6 (hudState release)

Works so far: no "ID3D11Device0 ... inconsistent" line in ReShade.log of 010919, 011103, hud-resources (011822) or
hud-observe (012515); before the change run-20261221-233954 had "(15)". The IDXGIAdapter0 "(2)" warning is unrelated
and present in every run. Keep the change. Not checked: every other ReShade.log of this session one by one.

## How C1-C4 are shown active (each lifecycle case, console lines in the run's unified output)

ADDON_NGX (hook/evaluate lines), ADDON_UPSCALE_EVAL (flags/sizes/MV sanity of observed inputs), ADDON_HUD_OBSERVE
(paired=10 pointers_equal=2/2), ADDON_LIFECYCLE. In the lifecycle cases the ngx-observe-only pairing assertions
(ADDON_NGX_OBSERVE pointers_equal=4/4 and addon_ngx_params/sanity equality with the demo) are NOT run (they are keyed
on case names ngx-observe / upscale-eval); C1-C3 are present in the add-on log and checked through the evaluation
assertions (pointers of addon_upscale vs addon_ngx_evaluate, jitter/mv_scale/reset vs addon_ngx_params). State this
in the report; not extended.
Late add-on copy: lives inside one frame (presents=0, evaluates=0, hud samples=0, features=0, one core_init and one
core_shutdown, ngx hook installed then summary evaluates=0). Nothing can be claimed about C1-C4 observation there.

## Leaks: what is and is not proven

Proven: created == releases per case; one add-on release at exit; tracked resources remaining=0 at device end; no
duplicated evaluate / HUD lines. Not proven: handle leaks (handles_before/after of the evaluation summary grow by 30 to
46 and are only reported; a single pair cannot separate driver growth from a leak). The 100-cycle census
(upscale-create) is the only handle rule.

## Remaining, in order

Run from ROOT with Git Bash. One harness at a time; check no qrenderdoc.exe / ngx_dlss_demo.exe first (run.sh does).
S is the scratch path above; if run.sh is gone, recreate it from the text below.

1. RUN_TIMEOUT=1800 bash "$S/run.sh" active_suite "-AddonUpscaleActive" -FastExit     (run in background; expect 18/18)
2. bash "$S/run.sh" atb_sentinel "-GBufferOnly -AddonUpscaleActive -AddonUpscaleStateSentinel"      (expect PASS)
3. bash "$S/run.sh" atb_norestore "-GBufferOnly -AddonUpscaleActive -AddonUpscaleStateNoRestore"    (expect FAIL)
4. bash "$S/run.sh" create_leak "-AddonUpscaleCreateOnly -AddonUpscaleCreateLeak" -SecondsPerCase 120  (expect FAIL)
5. Proxy build (writes x64\Release\a\OptiScaler.dll, leaves the .addon64; verify its SHA256 afterwards):
   MSYS_NO_PATHCONV=1 "/c/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/MSBuild/Current/Bin/MSBuild.exe" OptiScaler.sln /p:Configuration=Release /p:Platform=x64 /p:OptiScalerFrontend=Proxy /m /nr:false /v:minimal /nologo
6. CPU only (.claude\skills\stage-harness\scripts, powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File):
   Get-RunSummary.ps1 -RunDir <all closing runs>; Test-LogSchema.ps1 -RunDir <same>;
   Compare-RunMetrics.ps1 -Golden -Candidate run-20261222-011648 -GoldenKey cycle ; -Candidate run-20261222-011840 -GoldenKey suite
   (do not refresh golden).
7. Mutations (-Throttle 2): all 12 life-* ids plus the groups whose assertion code changed: every baseline that uses
   Harness.Assert.Hud.ps1 / NgxHud.ps1 (hud, ngxobs, hudobs, coreinit, upscale, upeval, upactive, atbstate, idle, ldr,
   and life-*); cycle also goes through NgxHud.ps1. Simplest: whole library:
   Invoke-MutationSuite.ps1 -Throttle 2        (long; run in background, or in groups with -Only id1,id2)
   Expect every mutation killed, each life-* for its own reason (check the first_failures file:
   life-release-missing and life-duplicate-evaluate are expected to be caught first by Assert-AddonUpscaleEval).
8. Test-RepoHygiene.ps1 -Changed  (was HYGIENE_OK files=13 before the Pipeline.ps1 and dllmain edits; rerun).
9. Parent: double-check, map, commit.

## Problems found and open points

- Fixed defect: upscale feature released on destruction of a secondary swapchain (above).
- Not verified: mutations, proxy build, -AddonUpscaleActive suite, state sentinel/norestore, create leak control,
  Golden comparison, schema/summary of most runs.
- The late-add-on pipeline check has a lifecycle-only adaptation (address reuse).
- The D3D11 device refcount warning fix has no dedicated negative control besides the older runs that show "(15)".

## Helper S\run.sh

```bash
#!/bin/bash
# usage: run.sh <label> <HarnessArgs> [extra U args...]  - one harness run, non-interactive, bounded
S=/c/Users/USER/AppData/Local/Temp/claude/s/474725662138/scratchpad/c6
cd /c/Users/USER/Documents/Optiscaler_as_ReShade_Addon/OptiScaler-as-ReShade-Addon-32-64bits || exit 2
label=$1; hargs=$2; shift 2
if tasklist | grep -qi -E "qrenderdoc|ngx_dlss_demo"; then echo BUSY; exit 3; fi
free=$(powershell -NoProfile -NonInteractive -Command "[math]::Floor((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory/1MB*10)" </dev/null | tr -d '\r')
[ "$free" -lt 30 ] && { echo LOW_RAM=$free; exit 4; }
timeout ${RUN_TIMEOUT:-590} powershell -NoProfile -NonInteractive -InputFormat None -ExecutionPolicy Bypass -File unified-dx11-harness.ps1 -HarnessArgs "$hargs" -SkipOptiBuild -SkipDemoBuild -ContinueOnError "$@" </dev/null > $S/$label.txt 2>&1
rc=$?
run=$(grep -m1 -oE "run-[0-9]{8}-[0-9]{6}" $S/$label.txt)
echo "$label rc=$rc $run"
echo "$label $run rc=$rc args=$hargs $*" >> $S/runs.txt
grep -E "^(ADDON_LIFECYCLE|ADDON_HUD|LATE|MULTISWAP|DLSS_GPU|HARNESS_SUMMARY|HARNESS_FAILURE)" $S/$label.txt | cut -c1-600
```
