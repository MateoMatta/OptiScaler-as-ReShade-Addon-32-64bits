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
.EXAMPLE
  powershell -NoProfile -File Compare-RunMetrics.ps1 -Golden -Candidate run-20261221-081933      # vs references\golden-metrics.json
  (-Golden: same strict / informational / tolerance rules; the profile (cycle|suite) is picked by case set or forced with -GoldenKey.
   -FrameCountTolerance 1 accepts the known +/-1 wobble of timed-window counts; default is exact. Regenerate the golden file ONLY on purpose with Update-GoldenMetrics.ps1.)
#>
[CmdletBinding()]
param(
    [string]$Baseline = '',
    [Parameter(Mandatory)][string]$Candidate,
    [switch]$Golden,            # compare against references\golden-metrics.json instead of a baseline run
    [string]$GoldenKey = '',    # which golden profile (cycle | suite); default: the one whose case set equals the candidate's
    [string]$GoldenFile = '',
    [ValidateRange(0, 5)][int]$FrameCountTolerance = 0,   # opt-in: frame/evaluation COUNTS (frames, ngx, ngx_evaluations, valid, negative_controls, reasons) may differ by +/-N (timed 15 s windows wobble by 1); default 0 = exact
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

. (Join-Path $PSScriptRoot '_RunMetrics.ps1')

if (-not $Golden -and -not $Baseline) { throw 'Give -Baseline <run> or -Golden.' }
$c = Get-Metrics (Resolve-Run $Candidate)
if ($Golden) {
    if (-not $GoldenFile) { $GoldenFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\golden-metrics.json' }
    if (-not (Test-Path -LiteralPath $GoldenFile)) { throw "golden-metrics.json missing: $GoldenFile (create it with Update-GoldenMetrics.ps1)" }
    $gj = [System.IO.File]::ReadAllText($GoldenFile) | ConvertFrom-Json
    $candCases = @($c.Keys | ForEach-Object { if ($_ -match '^PASS\[case=([^\]]+)\]') { $Matches[1] } } | Sort-Object -Unique)
    $pick = $null
    foreach ($pr in $gj.profiles.PSObject.Properties) {
        if ($GoldenKey) { if ($pr.Name -eq $GoldenKey) { $pick = $pr } }
        elseif ((@($pr.Value.cases | Sort-Object) -join ',') -eq ($candCases -join ',')) { $pick = $pr }
    }
    if (-not $pick) { Write-Output "COMPARE_ERROR no golden profile matches (candidate cases=$($candCases -join ',')); profiles=$(@($gj.profiles.PSObject.Properties.Name) -join ',')"; exit 1 }
    $b = [ordered]@{}
    foreach ($m in $pick.Value.metrics.PSObject.Properties) { $b[$m.Name] = [string]$m.Value }
    Write-Output "GOLDEN profile=$($pick.Name) source_run=$($pick.Value.source_run) metrics=$($b.Count)"
} else { $b = Get-Metrics (Resolve-Run $Baseline) }
if (-not $b.Count -or -not $c.Count) { Write-Output "COMPARE_ERROR no metrics parsed (baseline=$($b.Count) candidate=$($c.Count))"; exit 1 }

$strictEq = 0; $strictDiff = 0; $infoEq = 0; $infoDiff = 0; $onlyB = 0; $onlyC = 0
$rows = New-Object System.Collections.ArrayList
foreach ($k in $b.Keys) {
    $info = Test-Info $k
    if (-not $c.Contains($k)) { $onlyB++; if (-not $info) { $strictDiff++ }; [void]$rows.Add(("ONLY_BASELINE {0} {1} baseline={2}" -f $(if ($info) { 'info  ' } else { 'STRICT' }), $k, $b[$k])); continue }
    $eq = ($b[$k] -eq $c[$k])
    $tol = Get-Tolerance $k
    if (-not $eq -and $FrameCountTolerance -gt 0 -and $k -match '\.(frames|ngx|ngx_evaluations|valid|negative_controls|reasons)$') {
        $na = [regex]::Matches([string]$b[$k], '\d+'); $nb = [regex]::Matches([string]$c[$k], '\d+')
        if ($na.Count -eq $nb.Count -and ([regex]::Replace([string]$b[$k], '\d+', '#') -eq [regex]::Replace([string]$c[$k], '\d+', '#'))) {
            $eq = $true
            for ($ni = 0; $ni -lt $na.Count; $ni++) { if ([math]::Abs([int64]$na[$ni].Value - [int64]$nb[$ni].Value) -gt $FrameCountTolerance) { $eq = $false } }
        }
    }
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
