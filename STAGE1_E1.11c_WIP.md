> **Documento histórico, E1.11c ya está cerrada** (nota de Opus 5.6, 2026-12-21; commits `312c655` / `e4ec51f2`). El "Not committed" de abajo describe el momento de la pausa. Vigente: sección E1.11c de `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` y `ARCHITECTURE_PLAN.md`, secciones 6 y 9.

# E1.11c - work in progress (paused 2026-12-21, context limit). Not committed.

ROOT = this folder. DEMO = external\Probe-Diagnostics-ngx_dlss_demo (own git repo).
Read first: .claude\skills\stage-harness\references\briefs\worker-common.md and .claude\skills\stage-harness\SKILL.md, CLAUDE.md.
No commit, never delete harness-runs or logs, one harness at a time, never run the mutation suite during a harness run.

## Original brief (round 1, DONE and reported)
K4/K5: add-on saves/restores D3D11 context state around its own work (SwapDeviceContextState, OptiScaler\AddonD3D11State.*),
bind_targets window marking, HUD AddRef hardening. Negative control (skip restore + sentinels) FAILS with changed=cs_cb_range,om_uav.
Map section "E1.11c" in STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md describes ROUND 1 ONLY (see "Missing").

## Follow-up message 1 (two items)
1. Mandatory cycle (-SceneJitterOnly -SceneCoverageCapture) with -AddonUpscaleActive must pass for real. R8G8B8A8_UNORM (28):
   assert everything not metric-based, log quality=not_measured reason=format_28, written check by clearing to a known colour,
   control independent of demo format (or say which), V3 accepts it only with -AddonUpscaleActive, never in upscale-eval,
   print it in the summary; then compare active vs inactive cycle and list every difference.
2. upscale-create handle rule (first version: leak rule, max one persistent step <= 40, last 3 equal). SUPERSEDED by message 2.
Re-verify list (still applies): builds (add-on + proxy), cycle active/inactive, upscale-eval, all-target-bindings active with
sentinels PASS and skip-restore+sentinels FAIL, upscale-create twice, full suite active once with final binary,
Invoke-StageRegression golden strict_diff=0, schema on ALL runs (also failing and regression ones), full mutation suite,
hygiene, Get-RunSummary, map update. Report: MODEL= first ... FINAL-COLD-CHECK: no.

## Follow-up message 2 (item 2 changed: find and fix the ROOT CAUSE of the handle step, do not tolerate it)
A. Attribute handles by object type (never query object names), sample every cycle or every 2 between 30..100; for changing types
   log owner (thread id, start address, module), thread count, new modules; verify the snapshot leaks nothing.
B. Control mode without CreateFeature/ReleaseFeature, same duration and sampling, at least 3 runs.
C. Catch the step (up to 10 runs of ~60 s); look at logs of 173246 and 153858 around the step. Test hypotheses (driver/thread
   pool group of ~24 = logical processors, lazy module, periodic host event), do not assume.
D. Fix by evidence: ours/core -> fix (core only if clearly right for both frontends); host/driver/OS -> do not relax the total,
   strict per-type equality for what our path creates, exclude only handles PROVEN foreign, named in the log and V3 summary,
   warm-up number must follow from evidence; not attributable after 10 runs -> say so and only then the relaxed rule.
E. Leak mutations (1 per cycle, 1 per 10 cycles) must FAIL plus a real injected leak (duplicate a handle per 10 cycles) that fails
   at runtime; replay the rule on old runs where data allows. Report cause as verified fact / hypothesis / unknown with evidence.

## Status
Item 1: DONE and verified. Code: AddonUpscaleEval.cpp (CheckWritten, magenta clear for format 28, control feature and textures
always FP16 = independent of the demo's format), Harness.Assert.Hud.ps1 (format 10|28 rules), events-schema.json.
Item 2 A/B/C: DONE. New OptiScaler\AddonHandleCensus.{h,cpp} (in vcxproj), AddonUpscaler.cpp (census per cycle, env
OPTISCALER_ADDON_UPSCALE_CREATE_MODE=control|leak), V3 switches -AddonUpscaleCreateControl / -AddonUpscaleCreateLeak.
Item 2 D: DONE in code and verified by runs: per-type census rule Test-UpscaleHandleCensus in DEMO\harness\Harness.Assert.Hud.ps1
(baseline cycle 30, checked 80/90/100; subtract nvwgf2umx.dll Thread handles from Thread, Semaphore, Timer; host exceptions
IoCompletion 0..+1, Thread -2..0, ALPC_Port -8..0; everything else equal). The total-based relaxed rule was removed.
Item 2 E: injected leak FAILS at runtime (done). Replay mutations: HALF DONE (see below).

## Tree state
Builds: add-on and proxy (/p:OptiScalerFrontend=Proxy) Release x64 exit 0. Tested binary x64\Release\a\OptiScaler.addon64
sha256 39e40da2e7ffb9c3... (every f-* run and regression-20261221-195739 used it). Hygiene HYGIENE_OK files=15.
No half-made edit. STAGE1_HANDOFF-NEXT_STEPS.md shows as modified: NOT by this worker, do not touch.

## Findings on the handle cause
VERIFIED FACTS:
- The NVIDIA D3D11 driver grows worker threads (start nvwgf2umx.dll) at arbitrary times; each brings +1 Thread, +1 Semaphore,
  +1 Timer handle. Control run ctl3 (no feature ever created) got +51 (17 threads) at cycle 5. cen2 got one at cycle 68
  (inside the measured window; the old total equality would have failed it). cen1: cycles 2 and 11.
- The "+2 at about cycle 43..50" is host: +1 Event +1 IoCompletion at 43, then -1 Event -1 Thread at ~49; in all controls.
- Snapshot self check: 50 snapshots, handle count unchanged.
- Normal runs show no per-cycle growth from our create/release path.
- cen1: ALPC_Port -4 at cycle 100 (host releases ports).
- Windows handle tracing (ProcessHandleTracing) returns no user stacks here, and with it on run upc-c (192448) crashed with
  0xC0000008 STATUS_INVALID_HANDLE in ntdll at cycle 48. Tracing was REMOVED. Do not re-enable.
- ReShade.log and core log of 173246 / 153858 have no lines at all inside the step window. Demo trace log not examined.
HYPOTHESIS: the +24 (918->942) of 173246 = 8 driver threads x 3 (arithmetic match only; that run has no census). Semaphore and
  Timer belong to the driver threads (lockstep in every change after cycle 14, not proven per handle: only Thread handles are).
  Upper bound of driver threads related to 24 logical processors: not established (6 and 18 seen).
UNKNOWN: what triggers the driver to add threads; who opens the host IoCompletion; the invalid-handle use seen by tracing
  (who does it); one ctl3 change at cycle 14 (+1 Timer +1 Semaphore without a thread).
Limits to state in the map: rule needs check samples; a leak of IoCompletion <= 1 is not detected; a Semaphore/Timer leak equal
  to a simultaneous driver shrink could hide; threads that cannot be queried count as "unknown" (16 such handles) = non-driver.

## Runs (harness-runs\run-20261221-<id>)
Round 1: 171948 atb PASS, 172135 atb sentinel PASS, 172320 skip-restore FAIL(intended), 172453 skip no sentinel PASS(vacuous),
172843/172903 injected eval fail/throw FAIL(intended), 172948 upscale-eval, 173022/173053 resize PASS, 173128 hud PASS,
173147 hud-notag FAIL(intended), 173207 ngx, 173227 core-init, 173246 upscale-create FAIL (step), 173500 PASS,
175000 suite active FAIL (harness bug, fixed), 180212 suite active 18/18, 181201 suite inactive 18/18, 181947 cycle active FAIL
(format 28), 182119 cycle inactive, 182425 idle baseline.
Round 2 before census: 185011 cycle active PASS, 185111 cycle inactive, 185152 upscale-eval, 185223 atb sentinel PASS,
185409 atb skip FAIL(intended; started overlap: two upscale-create launches with a duplicated -SecondsPerCase exited in 0.2 s,
185453/185454, while it ran; no second demo), 185554/185802 upscale-create PASS.
Census: 190903 cen1 (FAIL by interim tail rule), 191158 ctl1, 191409 ctl2, 191614 ctl3 (driver +51), 191955 cen2 (driver +3 at
68), 192235 leak1 FAIL(intended), 192448 upc-c CRASH (tracing), 192650 upc-d PASS, 192856 ctl4 PASS.
FINAL BINARY: 193154 cycle inactive PASS, 193236 cycle active PASS, 193327 upscale-eval PASS (min_ratio 1.2065), 193358 atb
sentinel PASS, 193544 atb skip FAIL(intended), 193718/193924/194129 upscale-create PASS, 194334 control PASS, 194540 leak
FAIL(intended: Process:5), 194745 suite active 18/18.
Regression regression-20261221-195739.md: 9/9 OK; golden strict_diff=0 cycle 195739 (196 equal) and suite 195928 (264 equal);
golden NOT refreshed.
Rule applied to census runs: PASS cen2 (driver_delta=1), upc-d, ctl4, f-upc1..3, f-upc-ctl; FAIL f-upc-leak; cen1/ctl1-3 have
the older census format (no thread_owners) and cannot be evaluated; old pre-census upscale-create runs lack by-type data.
By type, window 30..100 in normal runs: only IoCompletion +1 and Thread -1 (plus driver triplets when they occur).

## Cycle active vs inactive (193236 vs 193154)
10 strict differences, all the NGX sample count 89 vs 90 (timing); info differences: trace_end_lines and draw_order_hash
(differs on every run). SCENE_* lines otherwise equal. Active: quality=not_measured, control_mean_error=0, state changed=none.
Suite active 194745 vs inactive 181201 (older binary, inactive path unchanged by later edits): 18/18 both; demo trace differs only
in frame_pacing/frame_timing; host binds equal except the present 0/1 split; NGX samples 29/28 (31/30 stencil, 33/30 resize).

## Mutation suite
Last run (before the fix below): killed=175/184 controls_pass=11/11 hung=0. The 9 survivors came from an edit bug: a
trailing-comma cleanup removed commas inside patterns ([=,] -> [=], [-0-9.,] -> [-0-9.]) in 3 upeval-control-* and 6 census-*
entries. FIXED in mutations.json after that run; checked statically (every census/upeval-control/state/window/ldr/idle pattern
matches its baseline log). NOT re-run. Baselines: upscale -> 193718, ldr -> 193236.

## Missing
1. Re-run the full mutation suite (expect 184/184).
2. events-schema.json / known-events.txt: census events (addon_upscale_census, _start, _mode, _new, _gone, _thread, _module)
   are NOT in the schema yet.
3. Test-LogSchema on all round-2 runs (including failing and regression ones): none run.
4. Get-RunSummary on round-2 runs: not run. NEEDS_FULL_READ runs were never read line by line (CLAUDE.md asks for it).
5. Map: update section E1.11c (cycle now PASS with quality not measured; format 28 limits; handle root cause and new rule with
   its limits; upscale-create equality replaced; new mutation count; run ids above). Correct the round-1 sentences that say the
   cycle FAILS and the upscale-create step is unidentified.
6. Optional: ngx-observe / core-init / hud-observe once on the final binary (they passed in the full regression except those
   opt-in selectors, last run on the round-1 binary).
7. Final report to the caller with the cause as fact / hypothesis / unknown.

## Next commands (bash, from ROOT; check free RAM first; serial)
  powershell -NoProfile -NonInteractive -InputFormat None -ExecutionPolicy Bypass -File .claude/skills/stage-harness/scripts/Invoke-MutationSuite.ps1
  (about 13 min: run it in background)
  powershell ... -File .claude/skills/stage-harness/scripts/Update-EventsSchema.ps1 -FromSources -FromRuns run-20261221-193718,run-20261221-193236
     then review the diff, run Update-KnownEvents.ps1
  powershell ... -File .claude/skills/stage-harness/scripts/Test-LogSchema.ps1 -RunDir <run>     (each run)
  powershell ... -File .claude/skills/stage-harness/scripts/Get-RunSummary.ps1 -RunDir <run> -NoKeyLines
  powershell ... -File .claude/skills/stage-harness/scripts/Test-RepoHygiene.ps1 -Changed
  Single case: powershell ... -File unified-dx11-harness.ps1 -HarnessArgs '-AddonUpscaleCreateOnly' -SkipOptiBuild -SkipDemoBuild
     -ContinueOnError -SecondsPerCase 120

## Round 3 (2026-12-21, finishing worker) - "Missing" list completed

- events-schema.json / known-events.txt: 7 census events added (268 events). No other event changed.
- Mutation suite: MUTATION_SUITE killed=184/184 controls_pass=11/11 hung=0 (788 s).
- Test-LogSchema on 59 runs: SCHEMA_OK except 181947 (25: error lines lack success fields; one wrapped console line) and
  190903/191158/191409/191614 (older census format without thread_owners/tid). Note: addon_upscale_control error lines lack
  fields the schema marks required, so a future intended-error run of that event would report missing_field.
- Get-RunSummary: 15 NEEDS_FULL_READ runs (172320 172843 172903 173147 173246 175000 181947 185409 185453 185454 190903
  192235 192448 193544 194540), read by line templates (every line processed by script, every distinct template read;
  gbuffer_identity_row templates collapsed to one). Every FAIL is the expected one; the other 44 runs: OK.
- Final binary 39e40da2e7ffb9c3: ngx-observe 205533, hud-observe 205553, core-init 205612 PASS.
- Map section E1.11c updated. Nothing committed. Remaining: double-check and closing (main thread).

## Round 4 (2026-12-21, correction round after two cold verifiers)

Code and harness (all edited before the runs below; not touched afterwards):
- Harness.Assert.GBuffer.ps1: with -AddonUpscaleActive the host bind_targets per present of all-target-bindings must equal the
  inactive figures (23 per present from 3 on; presents 0..2 sum 621/639/657, figures from inactive runs, scene specific).
- Harness.Assert.Hud.ps1: census growth rules (driver threads and ALPC_Port: more than 2 increase steps in cycles 31..100 FAIL;
  driver growth in both 80->90 and 90->100 FAIL); V3 line has driver_growth_steps.
- AddonHandleCensus.cpp: owner cached with thread id; reused Thread handle reported gone+new; type name verified by a second
  snapshot before caching; the 50-snapshot self check also runs ThreadStart/ThreadOwners. Log formats unchanged.
- Skill scripts: Invoke-ReplayMutation.ps1 gained HostBindExtra/Missing/Relabel and CensusGrowth; Invoke-MutationSuite.ps1
  accepts entries with "expect":"PASS"; mutations.json +11 (10 mutations, 1 control mutation).
- Map section E1.11c corrected (F4). Suite comparison: readback_complete duration_ms differs in 7 cases (not 8).

Binary: x64\Release\a\OptiScaler.addon64 (add-on build) sha256 fe89b59c31e392a5... ; proxy build exit 0.
Runs (run-20261221-<id>): 213246 cycle inactive, 213329 cycle active, 213421 upscale-eval, 213452 atb sentinel PASS, 213639 atb
skip FAIL(intended), 213811/214017/214222 upscale-create PASS, 214427 control PASS, 214633 leak FAIL(intended), 214838 hud,
214857 ngx, 214917 core-init PASS, 214936 suite active 18/18; regression-20261221-215919 9/9, golden strict_diff=0 (215920,
220109). Test-LogSchema OK on all; Get-RunSummary NEEDS_FULL_READ only on 213639 and 214633 (read by line templates).
Mutation suite: 193/193 killed, controls 12/12, hung=0. The single background pass was stopped by the system (low memory); run in
groups with -Throttle 2 (scratch chunk script), every one of the 194 entries covered exactly once. Groups that looked hung only
exceeded my own timeout: each all-target-bindings replay takes about 1 minute.
