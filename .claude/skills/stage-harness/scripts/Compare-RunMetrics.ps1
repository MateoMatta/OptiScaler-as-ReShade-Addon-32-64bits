<#
.SYNOPSIS
  Compares the numeric/hash metrics of two harness runs (tool 5 of the stage-harness skill). Read-only.

.DESCRIPTION
  Parses <run>\harness-stdout.log of -Baseline and -Candidate (the V3 summary lines are the single source; they are
  derived from the full traces by V3 itself). Every `key=value` of the whitelisted line types becomes a metric whose id is
  <LINE>[case|layer|kind|frame].<key>.  Metrics: MV_SANITY (nonfinite/out_of_range/max_abs), JITTER_DELTA reasons,
  TRACE_INTEGRITY / PASS NGX counts per case, NGX_PARAM_READBACK, SCENE_ALPHA_TIE_* (per-layer baseline_same_primitive,
  tie_pixels ...), SCENE_ALPHA_LIMIT (limit), LIMIT_VS_CHANGED (limit, limit_visible, changed, intersection), SCENE_OPAQUE_CEILING,
  GBUFFER_IDENTITY counts, GBUFFER_IDENTITY_HASH (slot0_sha256, depth_stencil_sha256), IDENTITY_CROSSCHECK, FRAME1_MV, DLSS_EVAL_CONTRACT.

  STRICT metrics (a difference => exit 1): everything above except the informational set.
  INFORMATIONAL (reported, never fail): draw_order_hash / capture_hash / control_hash (draw submission order varies run to run),
  FRAME1_MV *max_abs (float), SCENE_SUBPIXEL / SCENE_JITTER lines (timing dependent counts,
  e.g. sign_x 388 vs 387 between identical builds), trace_end_lines, trace_io_errors, elapsed_ms, trace_max_frame, pacing,
  terminal/observed frame counters, pid, qpc, timestamps.
  Edit $informational below to move a metric between the two classes.

  Output: one line per differing metric (all with -ShowAll) then
  `COMPARE strict_equal=<n> strict_diff=<n> info_equal=<n> info_diff=<n> only_baseline=<n> only_candidate=<n>`; exit 1 if any
  strict metric differs or is present on one side only (or no metrics were parsed), else 0.

.EXAMPLE
  powershell -NoProfile -File Compare-RunMetrics.ps1 -Baseline run-20261221-035840 -Candidate run-20261221-040211
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Baseline,
    [Parameter(Mandatory)][string]$Candidate,
    [switch]$ShowAll,
    [string]$RunsRoot = ''
)
$ErrorActionPreference = 'Stop'
if (-not $RunsRoot) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -RunsRoot.' }
    $RunsRoot = Join-Path $d 'harness-runs'
}
function Resolve-Run([string]$r) {
    if (Test-Path -LiteralPath $r -PathType Container) { return (Resolve-Path -LiteralPath $r).Path }
    $p = Join-Path $RunsRoot $r
    if (Test-Path -LiteralPath $p -PathType Container) { return (Resolve-Path -LiteralPath $p).Path }
    throw "Run folder not found: $r"
}

$linePrefixes = @('MV_SANITY', 'JITTER_DELTA', 'JITTER_PROJECTION', 'TRACE_INTEGRITY', 'NGX_PARAM_READBACK', 'DLSS_EVAL_CONTRACT',
    'SCENE_ALPHA_TIE_CONTROL', 'SCENE_ALPHA_TIE_SUMMARY', 'SCENE_ALPHA_TIE_RUNS', 'SCENE_ALPHA_TIES', 'SCENE_ALPHA_LIMIT',
    'LIMIT_VS_CHANGED', 'SCENE_OPAQUE_CEILING', 'GBUFFER_IDENTITY_HASH', 'GBUFFER_IDENTITY', 'IDENTITY_CROSSCHECK',
    'IDENTITY_HASH_CONTROL', 'FRAME1_MV', 'SCENE_SUBPIXEL', 'SCENE_JITTER', 'PASS', 'HARNESS_SUMMARY')
$skipKeys = @('pid', 'qpc', 'event', 'path', 'file', 'timestamp')
$informational = @(
    '(^|\.)(draw_order_hash|capture_hash|control_hash|trace_end_lines|trace_io_errors|elapsed_ms|trace_max_frame|pacing)$',
    '^FRAME1_MV.*max_abs$', '^SCENE_SUBPIXEL', '^SCENE_JITTER',
    '^PASS\[case=[^\]]+\]\.taa$'  # sampled TAA frame count wobbles +/-1 with FastExit (E1.12 check: also between pre-refactor suites)
)
# Strict with tolerance: |baseline - candidate| <= value (deterministic scene floats; E1.3 relied on MV_SANITY max_abs equality).
$tolerance = @{ '^MV_SANITY.*\.max_abs$' = 1e-4 }
function Get-Tolerance([string]$metricId) { foreach ($rx in $tolerance.Keys) { if ($metricId -match $rx) { return [double]$tolerance[$rx] } } return $null }
$discriminators = @('case', 'layer', 'kind')

function Get-Metrics([string]$runPath) {
    $m = [ordered]@{}
    $f = Join-Path $runPath 'harness-stdout.log'
    if (-not (Test-Path -LiteralPath $f)) { throw "harness-stdout.log missing in $runPath" }
    $seen = @{}
    foreach ($line in [System.IO.File]::ReadAllLines($f)) {
        if ($line -notmatch '^([A-Z][A-Z0-9_]+)\b') { continue }
        $prefix = $Matches[1]
        if ($linePrefixes -notcontains $prefix) { continue }
        $pairs = [regex]::Matches($line, '\b([A-Za-z_][A-Za-z0-9_]*)=(\S+)')
        $kv = [ordered]@{}
        foreach ($p in $pairs) { if (-not $kv.Contains($p.Groups[1].Value)) { $kv[$p.Groups[1].Value] = $p.Groups[2].Value } }
        if ($prefix -eq 'PASS' -and $line -match '^PASS\s+(\S+)') { $kv['case'] = $Matches[1] }
        $id = $prefix
        foreach ($dk in $discriminators) { if ($kv.Contains($dk)) { $id += "[$dk=$($kv[$dk])]" } }
        if ($prefix -in 'SCENE_SUBPIXEL', 'SCENE_JITTER' -and $kv.Contains('frame')) { $id += "[frame=$($kv['frame'])]" }
        if ($seen.ContainsKey($id)) { $seen[$id]++; $id += "#$($seen[$id])" } else { $seen[$id] = 1 }
        foreach ($k in $kv.Keys) {
            if ($skipKeys -contains $k -or $discriminators -contains $k) { continue }
            if ($prefix -in 'SCENE_SUBPIXEL', 'SCENE_JITTER' -and $k -eq 'frame') { continue }
            $m["$id.$k"] = $kv[$k]
        }
    }
    return $m
}
function Test-Info([string]$metricId) { foreach ($rx in $informational) { if ($metricId -match $rx) { return $true } } return $false }

$b = Get-Metrics (Resolve-Run $Baseline)
$c = Get-Metrics (Resolve-Run $Candidate)
if (-not $b.Count -or -not $c.Count) { Write-Output "COMPARE_ERROR no metrics parsed (baseline=$($b.Count) candidate=$($c.Count))"; exit 1 }

$strictEq = 0; $strictDiff = 0; $infoEq = 0; $infoDiff = 0; $onlyB = 0; $onlyC = 0
$rows = New-Object System.Collections.ArrayList
foreach ($k in $b.Keys) {
    $info = Test-Info $k
    if (-not $c.Contains($k)) { $onlyB++; if (-not $info) { $strictDiff++ }; [void]$rows.Add(("ONLY_BASELINE {0} {1} baseline={2}" -f $(if ($info) { 'info  ' } else { 'STRICT' }), $k, $b[$k])); continue }
    $eq = ($b[$k] -eq $c[$k])
    $tol = Get-Tolerance $k
    if (-not $eq -and $null -ne $tol) { $bv = 0.0; $cv = 0.0; if ([double]::TryParse([string]$b[$k], [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$bv) -and [double]::TryParse([string]$c[$k], [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$cv)) { $eq = ([math]::Abs($bv - $cv) -le $tol) } }
    if ($info) { if ($eq) { $infoEq++ } else { $infoDiff++ } } else { if ($eq) { $strictEq++ } else { $strictDiff++ } }
    if (-not $eq -or $ShowAll) { [void]$rows.Add(("{0} {1} {2} baseline={3} candidate={4}" -f $(if ($eq) { 'EQUAL    ' } else { 'DIFFERENT' }), $(if ($info) { 'info  ' } else { 'STRICT' }), $k, $b[$k], $c[$k])) }
}
foreach ($k in $c.Keys) {
    if (-not $b.Contains($k)) { $onlyC++; $info = Test-Info $k; if (-not $info) { $strictDiff++ }; [void]$rows.Add(("ONLY_CANDIDATE {0} {1} candidate={2}" -f $(if ($info) { 'info  ' } else { 'STRICT' }), $k, $c[$k])) }
}
$rows | ForEach-Object { Write-Output $_ }
Write-Output ("COMPARE strict_equal={0} strict_diff={1} info_equal={2} info_diff={3} only_baseline={4} only_candidate={5}" -f $strictEq, $strictDiff, $infoEq, $infoDiff, $onlyB, $onlyC)
if ($strictDiff -gt 0) { exit 1 } else { exit 0 }
