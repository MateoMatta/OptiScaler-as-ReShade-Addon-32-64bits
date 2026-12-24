# Log reading (rule set by the user, 2026-12-22)

CURRENT RULE for every sub-stage, all Etapas. Do not ask the A/B question any more.
1. Every line of every log is processed, by script: from harness-runs run
   `python -I -X utf8 ..\.claude\skills\stage-harness\scripts\read_all_logs.py --brief --baseline <good run, same case> <run>`.
   Without a comparable good run, drop --baseline (more output). Without --brief it prints every line type.
2. Read by hand everything it prints, plus the exact lines that support each closing criterion or explain a FAIL.
3. Get-RunSummary.ps1 stays the first gate. NEEDS_FULL_READ = run step 1 with a baseline and explain every finding.
4. harness-stdout.log and unified-console.log sit in the run root, not in results\: the script does not read them. Read HARNESS_FAILURE
   and the case lines there.
5. Record it as "full mechanical read + manual read of what stands out", never as a full manual read.
Limits: an oddity with normal format, normal values and normal order is not visible; measured fields named *max_error*, *tolerance*,
*_control* are not flagged as suspicious (only as out-of-range against a baseline). Never delete logs; never use -Tail to judge a failure.

Everything below is HISTORY (policy of 2026-12-21, replaced).

# Log-reading modes (policy agreed with the user, 2026-12-21)

At the START of each Etapa (stage), before the first sub-stage, ask the user:

  "Para la lectura repetitiva de registros/reportes casi iguales de esta Etapa: (A) modo muestreado (lectura integral solo en la
   primera, la intermedia y la ultima sub-etapa; el resto con Get-RunSummary + tabla de Invoke-StageRegression) o (B) lectura
   integral manual en todas las sub-etapas con fable-mode en su ultima version (v6.6 a 2026-12-21; verifico mrtooher/fable-mode)?"

Do not assume the answer carries over between stages: ask again at every Etapa start.

## (B) full read
Original rule of ROOT\CLAUDE.md: read every log of every run in full (never -Tail), no summary tool as a substitute. Use the latest
fable-mode release. (The tools may still be used as an index, never as the evidence.)

## (A) sampled mode
- Full manual read of ALL logs (CLAUDE.md rule, WITHOUT Get-RunSummary) in three sub-stages of the Etapa: the FIRST, the MIDDLE and
  the LAST. Middle = position floor(n/2) counting the sub-stage list from 1 (integer division).
- Every other sub-stage: run Invoke-StageRegression.ps1 (it calls Get-RunSummary.ps1 on every run and writes
  harness-runs\regression-<stamp>.md) and consume that table plus Get-RunSummary output. The summary itself reads every byte of
  results\ (FILES_READ / BYTES_READ prove it); what is saved is the model reading tokens.
- ESCALATE to a full manual read of the affected run(s) on any `NEEDS_FULL_READ` (exit code 2): a FAIL, ExitCode != 0, unclean
  logger_shutdown, missing trace_end / write_failed != 0, status=error > 0, aa_fallback > 0, a harness-hang file, a baseline deviation
  reported by Compare-RunMetrics.ps1 (strict metric differs), or an UNKNOWN event (event name not in references\known-events.txt).
  After reading, decide whether the new event is intended; if so add it with Update-KnownEvents.ps1.

## Stage 1 sub-stage list and the middle position
Stage 1 has n = 17 positions (counted from 1):
 1 E1.1 | 2 E1.2 | 3 E1.3 | 4 E1.4 | 5 E1.5 | 6 E1.6 | 7 E1.7a | 8 E1.7b | 9 E1.8a | 10 E1.8b | 11 E1.9 | 12 E1.10 |
 13 E1.11a | 14 E1.11b | 15 E1.11c | 16 E1.12 | 17 E1.13
n/2 with integer division = 17/2 = 8 -> position 8 = **E1.7b**.
Full-manual-read sub-stages for Stage 1 in mode (A): E1.1, E1.7b, E1.13. (If the list is counted from 0 the middle would be E1.8a,
but the policy counts from 1, as agreed. If the list is ever re-split, recompute n and the middle.)
Sub-stages already done before this policy was adopted (E1.1..E1.5 and the E1.6 work so far) were read under the original rule.

## Extension of the list (user, 2026-12-21): E1.14 and E1.15
 18 E1.14-prep | 19 E1.14a | 20 E1.14b | 21 E1.14c | 22 E1.14d | 23 E1.15 (last; will be split)
- E1.14e (requested 2026-12-23 by the user): split the same day: e1 goes after E1.14b1, e2 (frame generation) after E1.14d; its scope is shown to the user before coding. Reading: CURRENT RULE above.
- The middle is NOT recomputed: E1.7b already had its turn under the 17-position list, and a new middle would fall on a closed stage.
- E1.13 keeps its full manual read (agreed explicitly). E1.14-prep..d: sampled + escalation. E1.15 is now the LAST position, so rule
  (A) asks for a full manual read there: confirm it with the user when its session starts.
- shader-bindings logging (733 MB) stays ON in every stage-closing suite. It may be off only in repeated E1.15 runs, and such a run
  is never closing evidence.
- "Full manual read" means line by line. Reading every distinct line template through a script is NOT the same: say which one was done.

## Complements, does not modify, fable-mode
This policy only decides how run logs are read; fable-mode / fable-sonnet / double-check files are not edited.
