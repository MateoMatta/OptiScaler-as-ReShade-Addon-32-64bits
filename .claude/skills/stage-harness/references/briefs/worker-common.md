# Worker brief - fixed rules (paste this file's path into every worker brief; only the stage-specific part changes)

Read first: C:\Users\USER\.claude\skills\fable-sonnet\SKILL.md from "## Core Loop (pass this to the subagent)" to the end and
follow it. Do NOT spawn agents. Do NOT run double-check (the parent does). Never use Haiku.
MODEL REPORT: the FIRST line of your final report must be MODEL=<exact model ID from your own system prompt, e.g. claude-sonnet-5-6>.
The parent compares it with the latest known model (memory latest-model-watch.md) and warns the user if it is older.

Paths: ROOT = C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\OptiScaler-as-ReShade-Addon-32-64bits ;
DEMO = ROOT\external\Probe-Diagnostics-ngx_dlss_demo ; U = ROOT\unified-dx11-harness.ps1 ; V3 = DEMO\dx11-diagnostic-harness-V3.ps1 ;
RUNS = ROOT\harness-runs ; TD = DEMO\ngx_dlss_demo\TemporalDiagnostics.cpp.

Fixed rules (apply to every stage):
1. Read and obey ROOT\CLAUDE.md. Never delete logs or run folders (RUNS\run-* is immutable evidence). Never touch the archived V1
   harness (SHA256 d3dfa8bdbc7e5841157124006f196c9c65a60ef04135613a7c0edf5c58d558cd). All new use goes through V3.
2. No git commit / push in ROOT or DEMO. Only the main thread commits+pushes, after a sub-stage is closed.
3. Scripts: PowerShell 5.1, ASCII only, CRLF line endings, 0 parse errors. `sed` may strip CRs: verify CRLF after any sed edit
   (Test-RepoHygiene.ps1 -Changed does it). Prefer Python/.NET byte-exact edits for CRLF files.
4. One harness at a time (16 GB RAM). Never launch two U / V3 runs in parallel. Long runs go to the background and are awaited.
5. New shaders must be registered in DonutShaders.cfg AND in the V3 preflight list: a missing .bin makes the demo open a modal dialog
   and the run hangs (the watchdog dumps harness-hang-*.txt).
6. Replay (-ReplayDir) is launched from powershell.exe directly (Invoke-ReplayMutation.ps1 does it), never through a bash pipe.
7. Logs: every line is processed, by script (no -Tail / head on a log to judge a failure). Use read_all_logs.py --brief --baseline
   <good run> <run>, read all it prints and explain it (rule: references\log-reading-modes.md). Needed for any NEEDS_FULL_READ.
8. Evidence discipline: distinguish verified fact, item under investigation, and evidence limitation (CLAUDE.md markers).
9. Update ROOT\STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md when new evidence or an evaluation changes it.
10. Return: file list, commands run, run folders produced, evidence per check, deviations. End the report with the line
    `FINAL-COLD-CHECK: no` unless the parent asked for a cold check, in which case `FINAL-COLD-CHECK: yes <verdict>`.

11. Scope: DX9/DX10/DX12/Vulkan/FG only when the brief is for E1.14 or E1.15. Downloads only there: official source, new folder outside the
    repo, record URL + version + SHA256 + Authenticode signature; never commit third-party binaries; never test online/anti-cheat games.
12. Freeze harness and C++ files before the closing runs. If you edit one afterwards, repeat the runs it affects.
13. State how each log was read: line by line, by line template through a script, or by search. They are not equivalent.
14. Memory: check free RAM before a suite; run the mutation suite with -Throttle 2 and in groups.
15. New limits or relaxed assertions go into the map in the same round, with the leak/defect shapes that still pass.

## No hung processes (mandatory, since 2026-12-21)
- Every PowerShell child: `powershell -NoProfile -NonInteractive -InputFormat None -ExecutionPolicy Bypass ...` with empty stdin.
- Every harness/replay call has a wall-clock timeout that kills only its own process tree; a timeout is HUNG = FAIL.
- Never busy-wait (`until ...; do :; done`) or sleep-poll; use background-task notifications or `timeout`.
- Never start long background `sleep N` timers as a wait fallback, and before your final report make sure no background shell
  or timer you started is still running (2026-12-21: leftover `sleep 580..1700` and one idle bash kept finished workers "alive" up to ~86 min).
- Deleting your own files: write the full path, or `"${VAR:?}/file"`; a bare `$VAR/...` is refused by a built-in safety check. If a command is blocked, do not leave the step out:
  correct its form and repeat it, or report it as not done. Never look for another way to delete what the project hook protects (harness-runs).
