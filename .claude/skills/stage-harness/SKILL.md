---
name: stage-harness
description: Run and validate OptiScaler-as-ReShade-Addon stage work with the DX11 diagnostic harness (unified-dx11-harness.ps1 + V3). Use it whenever a stage or sub-stage (E1.x) needs a regression run, a run summary, a baseline comparison, a replay mutation test, a repo hygiene gate, or a decision about how to read harness-runs logs (script reads every line, hand reading of what stands out). Also use it when briefing a worker or checker agent for this project, so the fixed rules are not retyped.
---

# stage-harness

Project-level helper for the OptiScaler-as-ReShade-Addon harness workflow. It complements fable-mode (stages, delegation,
double-check) and does not modify it. ROOT = the repository root (the folder holding unified-dx11-harness.ps1); scripts find it
by walking up from their own location, so they work from this repo checkout wherever it lives. Skill dir = ROOT\.claude\skills\stage-harness\.

## Procedure

1. **Log reading is fixed** (user rule, 2026-12-22): `scripts/read_all_logs.py --brief --baseline <good run of the same case> <run>`
   reads every line; read by hand what it shows. Do not ask the old A/B question. Rules: `references/log-reading-modes.md`.
2. **Brief the agents** with the fixed rules instead of retyping them: `references/briefs/worker-common.md` (implementer),
   `checker-common.md` (read-only verifier), `rechecker-common.md` (verifies fixes after a FAIL). Add only the stage-specific part.
3. **Regression** (one harness at a time, 16 GB RAM): `scripts/Invoke-StageRegression.ps1` runs the cycle, the 7 selectors,
   optional reverse view, then the full suite, and writes `harness-runs\regression-<stamp>.md`.
4. **Summarize** each run with `scripts/Get-RunSummary.ps1` (reads every file of results\ in full; prints FILES_READ/BYTES_READ).
   Exit 0 = nothing to escalate. Exit 2 = `NEEDS_FULL_READ reason=...`.
5. **Escalation**: on NEEDS_FULL_READ (FAIL, ExitCode != 0, unclean logger_shutdown, missing trace_end, status=error, aa_fallback,
   harness-hang file, unknown event) run the reader with a reference and explain every finding, plus the lines that explain the FAIL.
   If an unknown event is intended, add it with `Update-KnownEvents.ps1`.
6. **Baseline check**: `scripts/Compare-RunMetrics.ps1 -Baseline <good run> -Candidate <new run>`; strict metrics must be equal
   unless the stage intentionally changes them (hashes of draw order are informational).
7. **Mutation tests** for any new assertion: `scripts/Invoke-ReplayMutation.ps1` on a scratch copy (control None must PASS, the
   mutation must FAIL for the right reason).
8. **Hygiene before reporting**: `scripts/Test-RepoHygiene.ps1 -Changed` (parse, ASCII, CRLF, V1 SHA256).
   Then `scripts/check_map_table.py --section "<title>" --date <yyyymmdd>`: compares the run tables of that map section with the logs.
   Exit 0 = MAP_TABLE_OK. Explain each issue; the checkers do not repeat what it checks, only its NOT_CHECKED lines and the prose.
9. **Update** `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` when evidence changes; never delete run folders or logs; no git commit/push.

## Order of a closing (user, 2026-12-23)

1. Worker: code + short runs, only the affected mutations (`Invoke-MutationSuite.ps1 -Only`). It stops before the freeze.
2. Main thread reviews the whole diff. A fix counts as closed only if a test provoked its failure; otherwise write "not tested".
   Then, still before the freeze (approved 2026-12-23):
   - one cold Sonnet reviewer, read-only, that tries to break the changed code (DLL unloaded, GPU lost, resolution change, out of
     memory, half-finished shutdown). It gets the code and the list of situations, never our conclusions. Every sub-stage with code changes.
   - detectors in separate runs: DirectX debug layer and Application Verifier, only for the test program, switched off afterwards.
     Short (only the changed routes) per sub-stage, complete when 1_A and 1_B close.
3. Freeze, then ONE pass of closing runs, regression and the full mutation suite. Any later C++/harness edit reopens this step.
4. Map section, `check_map_table.py`, double-check, commit.
5. Real games: only at the middle and at the end of each stage or part (1_A, 1_B, Stage 2), never per sub-stage. Collect the
   problems, fix them with the demo, then run the games again at the end.
6. `/code-review ultra` is not part of a closing (user, 2026-12-24: the diff exceeds its size limit; the project's own tests are trusted).

## Sub-stages and lessons (2026-12-21)

- Current order: E1.13 (closed 2026-12-22) -> E1.14-prep (closed 2026-12-23) -> E1.14a (closed 2026-12-23) -> E1.14b1 (DX12 upscalers, closed 2026-12-23) -> E1.14e1 (usable add-on without FG, closes part 1_A) ->
  (E1.14e1b, the original OptiScaler menu opened from the ReShade tab or Insert: approved 2026-12-25, before E1.14c by user decision; closed 2026-12-25)
  part 1_B: E1.14b2 (DX12 FG, closed 2026-12-25), E1.14e1b -> E1.14f1 (NativeSR, closed 2026-12-25) -> scene bench of the demo (group 1 closed 2026-12-26) -> f2-f3 (upscaling in games without DLSS) -> NativeSR latency -> E1.14e2 (FG in the panel) -> f4 -> c -> d -> f5 -> E1.15 (x64 bridges per game API, last of
  Stage 1) -> Stage 2 (x86; its plan is renewed first in a docs-only session, STAGE2_HANDOFF-NEXT_STEPS.md). Checks and scope: ARCHITECTURE_PLAN.md section 6. DX9/DX10/DX12/Vulkan/FG are allowed only inside E1.14/E1.15.
- Add-on selectors that Invoke-StageRegression does NOT run (launch them apart, one at a time): -AddonNgxObserveOnly, -AddonHudObserveOnly,
  -AddonCoreInitOnly, -AddonUpscaleCreateOnly (needs -SecondsPerCase 120), -AddonUpscaleEvalOnly, -AddonVisibleOnly, -AddonFrameGenOnly, -AddonMenuOnly, -AddonNativeSROnly, and the suite with -AddonUpscaleActive.
- -AddonFrameGenOnly: give it -AddonFrameGenPresentMon <exe>; without PresentMon it only reaches PASS_LOG_ONLY, which is not a PASS.
  DLSS-G generates only while the demo window has the focus: leave the PC alone during the run.
  Its fg-live-* cases change the multiplier live (about 100 s each); ONLY_X2 (generator offers one frame) is counted apart, never PASS.
  fg-live-xefg-mfg, fg-live-fsrfg-mfg and fg-mfg-restart-* (x4 with UNOFFICIAL community DLLs) run only when -StageOverlay stages the library
  (..\E1.14f-notes\fg-mfg\overlay-realdody | overlay-fsrfg); otherwise FG_NOT_STAGED. fg-mfg-smoke-* and fg-mfg-foreign-fsrfg only by name.
  fg-xefg-restart starts XeFG three times (flags kept in ReShade.ini for the next start; a value in OptiScaler.ini wins); no PresentMon.
- -AddonNativeSROnly (40 cases, about 19 min) uses the real screen, mouse and keys: nobody may touch the PC, and no window or
  microphone bar of another program may cover the demo. -AddonNativeSRCase <a,b> splits it: keep nsr-ref and nsr-off in every part,
  other cases compare with their pictures.
- -SceneBenchOnly (41 cases, about 4 min, about 770 MB) runs the deterministic scene bench of the demo; -SceneBenchCase <a,b> picks cases,
  -SceneBenchReference <exe> is the older demo that check B1 compares with. True motion vectors and regions for f2-f4.
- -CompareOnly (case compare; -ComparePresentMon <exe>) puts NativeSR next to native, stretch, DLSS, FSR 3.1 and XeSS on one bench frame;
  full comparison: ..\E1.14f-notes\compare-demo\compare.ps1. For FPS above 240 the demo needs `tearing` in OPTISCALER_DEMO_SR_TEST.
- -DiagOnly (2 cases, about 6 min, about 670 MB; needs the screen): 'writes' measures what each bench effect writes in depth, motion and colour;
  'capture' checks NativeSR's own pictures (OPTISCALER_ADDON_NATIVESR_CAPTURE=<folder>|<first>-<last>, off by default). -DiagCase picks one.
- Low RAM between tests: ..\E1.14f-notes\free-ram.ps1 (Mem Reduct; it does nothing while a test runs).
- Slow closing steps that only read runs can go at the same time: ..\E1.14f-notes\close-bench\post-part.sh check | big | small.
- Closing pass in short steps, so that a stop loses one step only: ..\E1.14f-notes\close-mfg\step.sh <step> [<step>...]; it checks the freeze
  each time and runs the user's Mem Reduct between tests when less than 5 GB of RAM is free (OK of the user, 2026-12-26).
- Freeze the harness and C++ files before the closing runs; any later edit makes those runs stale evidence.
- Mutation suite: with 16 GB RAM use -Throttle 2 and groups (-Only). An all-target-bindings replay takes about 1 minute. The full
  single pass was once stopped by the system for low memory. An unknown id in -Only is an error.
- A kill counts any V3 failure: check that first_failure is the intended reason.
- Two switches inside -HarnessArgs ('-X -XOff') need the -Command form; with -File the second token is lost.
- OptiScaler falls back to FSR 2.2 when a backend cannot load, with only an on-screen notice: record the backend that really ran.
- Handle counts: NVIDIA driver threads (nvwgf2umx.dll) start at arbitrary times and add +1 Thread, +1 Semaphore, +1 Timer each. Judge leaks
  by object type and by growth steps, not by the process total.
- Host bind counts per present can be compared only in all-target-bindings; the other cases log a sample whose presents shift between runs.
- Planned, not done yet: one common light log format for every route (E1.15). Done in E1.14-prep: V3 loads logs with ReadAllLines
  (less RAM, still the whole file, not streaming). Done in E1.13: SHADER_BINDINGS_NOT_IN_RUN notice in the V3 summary, 17-thread cap per driver growth step.
- scripts/optimize_runs.py: saves disk space in harness-runs without deleting any path (hard links + LZX, checked by SHA256).
  unified-dx11-harness.ps1 calls `finish` for its own run. For old runs, with no harness running: inventory, link, verify,
  compress, verify. Linked files share contents: never edit evidence in place, copy it first.
- scripts/link_images.py: picture album harness-runs/_imagenes, one hard link per picture of run-*/results (no disk space), named
  run-<date>-<time>-<what it shows>. unified-dx11-harness.ps1 calls it for its own run; by hand for the rest, --check to verify.
  Never edit a picture there: it is the evidence file itself. For new cases add their Spanish text to CASES.
  Side by side comparisons for the user: save them in ..\E1.14f-notes\comparativas\ as run-<date>-<time>-comparacion-<what>.png; they are linked too.
- scripts/read_all_logs.py: reads every log line; --brief [--baseline run] prints only what stands out. Standard method since 2026-12-22
  (steps 1 and 5; references/log-reading-modes.md).

## Script usage (PowerShell 5.1; call with `powershell -NoProfile -ExecutionPolicy Bypass -File ...`)

```
scripts\Get-RunSummary.ps1 -RunDir run-20261221-040414[,run-...] | -Latest 3  [-NoKeyLines] [-Json | -AsObject]
scripts\Invoke-StageRegression.ps1 [-SkipBuild] [-ReverseView] [-StopOnFailure] [-DryRun]
scripts\Invoke-ReplayMutation.ps1 -RunDir <run> -Selector '-SceneJitterOnly -SceneCoverageCapture' `
    -Mutation None|DeleteLines|InsertBeforeTraceEnd|ReplaceText [-Pattern <regex>] [-Text <line>] [-Replacement <s>] [-Case <name>] [-Expect PASS|FAIL]
scripts\Test-RepoHygiene.ps1 -Changed | -Path <files or folders>
scripts\Compare-RunMetrics.ps1 -Baseline <run> -Candidate <run> [-ShowAll]
scripts\Update-KnownEvents.ps1 [-Rebuild] -RunDir <run>[,<run>]
```

Efficiency tooling (opt-in or read-only; no test semantics changed):

```
scripts\Test-LogSchema.ps1 -RunDir <run>[,<run>]            # every event= line vs references\events-schema.json -> SCHEMA_OK lines=N | SCHEMA_ISSUES (exit 2)
scripts\Update-EventsSchema.ps1 [-FromSources] [-FromRuns <run>,..] [-AddEvent <name>] [-Rebuild]   # edit the schema (a decision, never implicit)
scripts\Update-KnownEvents.ps1 [-FromSources] [-RunDir <run>]   # regenerates known-events.txt FROM the schema (Get-RunSummary unchanged)
scripts\Update-GoldenMetrics.ps1 -Cycle <run> -Suite <run>      # (re)creates references\golden-metrics.json, only on explicit call
scripts\Compare-RunMetrics.ps1 -Golden -Candidate <run> [-GoldenKey cycle|suite]   # same strict/info/tolerance rules vs the golden file
scripts\Invoke-MutationSuite.ps1 [-Only id,..] [-Serial]        # references\mutations.json: all mutations must FAIL, controls PASS -> MUTATION_SUITE killed=N/N
scripts\Invoke-ParallelSummary.ps1 -RunDir a,b,.. | -Latest N [-Serial]   # Get-RunSummary over many runs, runspaces, throttle 4
scripts\Invoke-StageRegression.ps1 -FailFast [-AutoSkipBuild]   # stop at the first step that is not OK; U hash-cache pass-through
scripts\Invoke-BisectSearch.ps1 -Good <c> -Bad <c> -Repo ROOT|DEMO -TestScript <ps1>   # git bisect run in a temp worktree; search only
unified-dx11-harness.ps1 -AutoSkipBuild   # skip addon/demo build when the source hash equals harness-runs\build-stamp-*.json (logs BUILD_SKIPPED_BY_HASH)
```

- `references/events-schema.json` is the single source of truth for events (names + key=value fields + types int/float/hex/word);
  `known-events.txt` is generated from it. After adding a new event to the C++ emit sites run `Update-EventsSchema.ps1 -FromSources`
  (and `-FromRuns <run>` so fields/types are learned from a real run), then `Update-KnownEvents.ps1`, then `Test-LogSchema.ps1`.
- `references/golden-metrics.json` (profiles `cycle` = run-20261221-081933, `suite` = run-20261221-082126): after a regression run, prefer
  `Compare-RunMetrics.ps1 -Golden -Candidate <run>` to a hand-picked baseline run; refresh with Update-GoldenMetrics.ps1 only when a stage
  intentionally changes the metrics.
- Case definitions of V3 are data: `DEMO\harness\cases.psd1` (base table + selector mapping), loaded by Harness.Cases.ps1.
- The mutation suite and the parallel summary are CPU-only (replay mode): never run two harness launches (demo/GPU) in parallel.
- Bisect: use `Invoke-BisectSearch.ps1` to find a culprit commit; it never reverts. Ask the user before any revert (CLAUDE.md).

`references/known-events.txt` is the allow-list for unknown-event detection (generated from events-schema.json; how it was built is in its header).
Each script has comment-based help (`Get-Help .\scripts\<name>.ps1 -Full`). The scripts only read run folders; the one writer into
harness-runs is Invoke-StageRegression (new `regression-<stamp>.md` file, outside the run folders). U (unified-dx11-harness.ps1)
also prints `BUILD_REUSE_WARNING` when `-SkipDemoBuild` would reuse a possibly stale demo build.
