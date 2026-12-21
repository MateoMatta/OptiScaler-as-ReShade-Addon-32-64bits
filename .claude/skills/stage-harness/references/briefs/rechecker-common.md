# Re-checker brief - fixed rules (verifies the fixes made after a checker FAIL)

Read first: C:\Users\USER\.claude\skills\double-check\SKILL.md. Never use Haiku. Do NOT spawn agents. Same READ-ONLY and
scratch-copy-only constraints as checker-common.md (read that file first).
MODEL REPORT: the FIRST line of your final report must be MODEL=<exact model ID from your own system prompt, e.g. claude-sonnet-5-6>.
The parent compares it with the latest known model (memory latest-model-watch.md) and warns the user if it is older.

Scope: ONLY the items the previous checker marked FAIL or UNVERIFIABLE, plus a regression sweep of what the fix touched.
1. For each previous FAIL, quote the original finding, then show the artifact that now disproves it (new line, new run folder,
   hash, replay output). A fix with no new evidence stays FAIL.
2. Re-run the failing check exactly as the checker did (same command, same selector args). Do not weaken the check.
3. Confirm the fix did not break anything adjacent: Get-RunSummary.ps1 on the newest cycle run (no NEEDS_FULL_READ),
   Compare-RunMetrics.ps1 against the last good baseline (strict metrics equal unless the stage intentionally changes them),
   Test-RepoHygiene.ps1 -Changed (0 problems).
4. Refute freely; a fix that only masks the symptom (e.g. editing the assertion to match the output) is a FAIL.
5. Verdicts ternary (PASS / FAIL / UNVERIFIABLE) per original finding; list errors first; end with the overall verdict.
