# Shared helper (dot-source it): metric extraction + strict/informational/tolerance rules used by Compare-RunMetrics.ps1 and
# Update-GoldenMetrics.ps1. Moved verbatim out of Compare-RunMetrics.ps1 (same rules). Read-only.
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

