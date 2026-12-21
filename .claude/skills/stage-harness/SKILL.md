---
name: stage-harness
description: Run and validate OptiScaler-as-ReShade-Addon stage work with the DX11 diagnostic harness (unified-dx11-harness.ps1 + V3). Use it whenever a stage or sub-stage (E1.x) needs a regression run, a run summary, a baseline comparison, a replay mutation test, a repo hygiene gate, or a decision about how to read harness-runs logs (sampled vs full read). Also use it when briefing a worker or checker agent for this project, so the fixed rules are not retyped.
---

# stage-harness

Project-level helper for the OptiScaler-as-ReShade-Addon harness workflow. It complements fable-mode (stages, delegation,
double-check) and does not modify it. ROOT = the repository root (the folder holding unified-dx11-harness.ps1); scripts find it
by walking up from their own location, so they work from this repo checkout wherever it lives. Skill dir = ROOT\.claude\skills\stage-harness\.

## Procedure

1. **Stage start - ask the user once per Etapa**: log-reading mode (A) sampled vs (B) full read with the latest fable-mode.
   Wording and rules: `references/log-reading-modes.md`. Never assume the previous answer.
2. **Brief the agents** with the fixed rules instead of retyping them: `references/briefs/worker-common.md` (implementer),
   `checker-common.md` (read-only verifier), `rechecker-common.md` (verifies fixes after a FAIL). Add only the stage-specific part.
3. **Regression** (one harness at a time, 16 GB RAM): `scripts/Invoke-StageRegression.ps1` runs the cycle, the 7 selectors,
   optional reverse view, then the full suite, and writes `harness-runs\regression-<stamp>.md`.
4. **Summarize** each run with `scripts/Get-RunSummary.ps1` (reads every file of results\ in full; prints FILES_READ/BYTES_READ).
   Exit 0 = nothing to escalate. Exit 2 = `NEEDS_FULL_READ reason=...`.
5. **Escalation**: on NEEDS_FULL_READ (FAIL, ExitCode != 0, unclean logger_shutdown, missing trace_end, status=error, aa_fallback,
   harness-hang file, unknown event) read that run's logs in full by hand (CLAUDE.md rule). An unknown event is a trigger for a full
   read of that sub-stage; if it is intended, add it with `Update-KnownEvents.ps1`.
6. **Baseline check**: `scripts/Compare-RunMetrics.ps1 -Baseline <good run> -Candidate <new run>`; strict metrics must be equal
   unless the stage intentionally changes them (hashes of draw order are informational).
7. **Mutation tests** for any new assertion: `scripts/Invoke-ReplayMutation.ps1` on a scratch copy (control None must PASS, the
   mutation must FAIL for the right reason).
8. **Hygiene before reporting**: `scripts/Test-RepoHygiene.ps1 -Changed` (parse, ASCII, CRLF, V1 SHA256).
9. **Update** `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` when evidence changes; never delete run folders or logs; no git commit/push.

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

`references/known-events.txt` is the allow-list for unknown-event detection (how it was built is in its header).
Each script has comment-based help (`Get-Help .\scripts\<name>.ps1 -Full`). The scripts only read run folders; the one writer into
harness-runs is Invoke-StageRegression (new `regression-<stamp>.md` file, outside the run folders). U (unified-dx11-harness.ps1)
also prints `BUILD_REUSE_WARNING` when `-SkipDemoBuild` would reuse a possibly stale demo build.
