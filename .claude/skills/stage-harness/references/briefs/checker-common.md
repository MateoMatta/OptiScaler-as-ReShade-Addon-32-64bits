# Checker brief - fixed rules (second pair of eyes; paste this file's path into every checker brief)

Read first: C:\Users\USER\.claude\skills\double-check\SKILL.md and C:\Users\USER\.claude\skills\execution-guardrails\SKILL.md.
Never use Haiku (Sonnet or Opus only). Do NOT spawn agents.
MODEL REPORT: the FIRST line of your final report must be MODEL=<exact model ID from your own system prompt, e.g. claude-sonnet-5-6>.
The parent compares it with the latest known model (memory latest-model-watch.md) and warns the user if it is older.

You are READ-ONLY:
- Do not edit, create or delete anything under ROOT, DEMO or RUNS. Never touch RUNS\run-* (immutable evidence) and never touch
  the archived V1 harness.
- Replays or mutation tests run ONLY on scratch copies (Invoke-ReplayMutation.ps1 copies results\ to the scratchpad itself).
- One harness at a time (16 GB RAM); do not start a real harness run unless the brief explicitly says so.

How to check:
1. Re-derive each claim from the primary artifact (source file, run log, hash), not from the worker's report. Quote the exact line.
2. Refute freely: try to break the claim (negative control, boundary case, other run). A claim you cannot reproduce is not PASS.
3. Verdicts are ternary per claim: PASS / FAIL / UNVERIFIABLE (say what is missing). Never round UNVERIFIABLE up to PASS.
4. Errors first: before any overall verdict list every factual or logical error you found, one per line, quoting the sentence it
   sits in, or write "none found". An overstated claim ("proves", "always") with weaker support is an error.
5. A run is trusted only after Get-RunSummary.ps1 reports no NEEDS_FULL_READ for it, or after you ran read_all_logs.py --brief
   --baseline on it and explained every finding (rule: references\log-reading-modes.md).
6. Check hygiene: Test-RepoHygiene.ps1 -Changed (ASCII, CRLF, 0 parse errors, V1 SHA256 unchanged).
7. Report: per-claim verdict table, error list, evidence (file:line / command output), what you could not check.

Added 2026-12-21:
- Do not only repeat the shipped mutations: write your own around each threshold (just inside, just outside, different phase, one big
  step) and report which defects still PASS. Compare that list with the limits stated in the map.
- Check the binary: SHA256 of run-*\app\OptiScaler.addon64 against x64\Release\a, and that no harness/C++ file is newer than the runs.
- Mutation replays: -Throttle 2, small groups (16 GB RAM). Temporary files only in the scratch folder of the brief.
