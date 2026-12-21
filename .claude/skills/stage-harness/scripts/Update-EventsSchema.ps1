<#
.SYNOPSIS
  Builds / extends references\events-schema.json, the single source of truth for harness events (name + key=value fields + types).

.DESCRIPTION
  Schema layout (one line per event):  "<event>": {"observed": true|false, "required": {"key":"type"}, "optional": {"key":"type"}}
  Types: int, float, hex, word (see _SchemaScanner.ps1; int is accepted by float and hex, everything by word, empty values by all).
    -FromSources  add every `event=<name>` found in the C++/header sources (DEMO\ngx_dlss_demo\*.cpp|*.h, ROOT\OptiScaler\dllmain.cpp,
                  AddonResourceSnapshot.h, AddonSwapchainEpochs.h). New events get their keys/types parsed from the printf format
                  literal (all optional, observed=false); events already in the schema only gain keys they do not have yet (optional).
    -FromRuns     learn fields from run folders (full read of results\ *.log|*.txt + run logs): a key is `required` when it is present
                  on EVERY observed line of the event; types widen to cover every observed value. Merge keeps old knowledge:
                  required only stays required if it is still present on every line of the new runs.
    -Rebuild      start from an empty schema instead of merging into the existing file.
  Never run it implicitly: a schema change is a decision (an unexpected event/field is what Test-LogSchema is meant to flag).

.EXAMPLE
  powershell -NoProfile -File Update-EventsSchema.ps1 -Rebuild -FromSources -FromRuns run-20261221-081933,run-20261221-082126
#>
[CmdletBinding()]
param(
    [switch]$FromSources,
    [string[]]$FromRuns = @(),
    [switch]$Rebuild,
    [string[]]$AddEvent = @(),   # add bare event names (observed=false, no fields), e.g. a name that exists only in an old run
    [string]$Root = '',
    [string]$SchemaFile = ''
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '_SchemaScanner.ps1')
$FromRuns = @($FromRuns | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if (-not $Root) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -Root.' }
    $Root = $d
}
if (-not $SchemaFile) { $SchemaFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\events-schema.json' }
$demo = Join-Path $Root 'external\Probe-Diagnostics-ngx_dlss_demo'

function Get-MaskOfType([string]$t) { switch ($t) { 'int' { 1 } 'float' { 3 } 'hex' { 4 } 'word' { 8 } default { 0 } } }
function Merge-Type([string]$a, [string]$b) {
    $m = (Get-MaskOfType $a) -bor (Get-MaskOfType $b)
    if ($a -eq 'hex' -and $b -eq 'float' -or $a -eq 'float' -and $b -eq 'hex') { return 'word' }
    return [StageHarness.SchemaScan]::TypeFromMask($m)
}

# ---- load existing -----------------------------------------------------------------------------------------------------
$ev = [ordered]@{}
if (-not $Rebuild -and (Test-Path -LiteralPath $SchemaFile)) {
    $j = [System.IO.File]::ReadAllText($SchemaFile) | ConvertFrom-Json
    foreach ($p in $j.events.PSObject.Properties) {
        $e = @{ observed = [bool]$p.Value.observed; req = [ordered]@{}; opt = [ordered]@{} }
        if ($p.Value.required) { foreach ($f in $p.Value.required.PSObject.Properties) { $e.req[$f.Name] = [string]$f.Value } }
        if ($p.Value.optional) { foreach ($f in $p.Value.optional.PSObject.Properties) { $e.opt[$f.Name] = [string]$f.Value } }
        $ev[$p.Name] = $e
    }
}
$addedSrc = 0; $addedRuns = 0; $keysAdded = 0

foreach ($n in @($AddEvent | ForEach-Object { $_ -split ',' } | Where-Object { $_ })) { if (-not $ev.Contains($n)) { $ev[$n] = @{ observed = $false; req = [ordered]@{}; opt = [ordered]@{} }; $addedSrc++ } }

# ---- sources -----------------------------------------------------------------------------------------------------------
function Get-FormatType([string]$v) {
    if ($v -match '^%[-+ #0-9.]*(?:hh|h|ll|l|z|j|t|I64)?[diu]$') { return 'int' }
    if ($v -match '^%[-+ #0-9.]*(?:hh|h|ll|l|z|j|t|I64)?[xX]$' -or $v -match '^0[xX]%[-+ #0-9.]*(?:hh|h|ll|l|z|j|t|I64)?[xX]$') { return 'hex' }
    if ($v -match '^%[-+ #0-9.]*[pP]$') { return 'hex' }
    if ($v -match '^%[-+ #0-9.]*[fFgGeE]$') { return 'float' }
    if ($v -match '%') { return 'word' }
    $c = [StageHarness.SchemaScan]::Classify($v)
    switch ($c) { 0 { return 'any' } 1 { return 'int' } 2 { return 'float' } 4 { return 'hex' } default { return 'word' } }
}
function Get-LiteralTail([string]$text, [int]$idx) {
    # $idx points inside a string literal; returns the literal text from $idx to its end, joined with following adjacent literals.
    $sb = New-Object System.Text.StringBuilder
    $i = $idx; $n = $text.Length
    while ($i -lt $n) {
        $c = $text[$i]
        if ($c -eq '\') { [void]$sb.Append(' '); $i += 2; continue }   # escape (\n, \") -> separator
        if ($c -eq '"') {
            $j = $i + 1
            while ($j -lt $n) {
                if ($text[$j] -match '\s') { $j++; continue }
                if ($text[$j] -eq '/' -and $j + 1 -lt $n -and $text[$j + 1] -eq '/') { while ($j -lt $n -and $text[$j] -ne "`n") { $j++ }; continue }
                break
            }
            if ($j -lt $n -and $text[$j] -eq '"') { [void]$sb.Append(' '); $i = $j + 1; continue }
            break
        }
        if ($c -eq "`n") { break }
        [void]$sb.Append($c); $i++
    }
    return $sb.ToString()
}
if ($FromSources) {
    $srcFiles = @()
    $srcFiles += Get-ChildItem -LiteralPath (Join-Path $demo 'ngx_dlss_demo') -File | Where-Object { $_.Extension -in '.cpp', '.h' }
    foreach ($p in @('OptiScaler\dllmain.cpp', 'OptiScaler\AddonResourceSnapshot.h', 'OptiScaler\AddonSwapchainEpochs.h')) {
        $f = Join-Path $Root $p; if (Test-Path -LiteralPath $f) { $srcFiles += Get-Item -LiteralPath $f }
    }
    $srcFields = @{}   # event -> ordered key -> type
    foreach ($f in $srcFiles) {
        $text = [System.IO.File]::ReadAllText($f.FullName)
        foreach ($m in [regex]::Matches($text, 'event=([A-Za-z0-9_]+)')) {
            $name = $m.Groups[1].Value
            if (-not $srcFields.ContainsKey($name)) { $srcFields[$name] = [ordered]@{} }
            $tail = Get-LiteralTail $text ($m.Index + $m.Length)
            foreach ($t in ($tail -split '\s+' | Where-Object { $_ })) {
                if ($t -match '^([A-Za-z_][A-Za-z0-9_]*)=(.*)$') {
                    $k = $Matches[1]; $ty = Get-FormatType $Matches[2]
                    if ($k -eq 'event') { continue }
                    if ($srcFields[$name].Contains($k)) { $srcFields[$name][$k] = Merge-Type $srcFields[$name][$k] $ty } else { $srcFields[$name][$k] = $ty }
                }
            }
        }
    }
    foreach ($name in $srcFields.Keys) {
        if (-not $ev.Contains($name)) { $ev[$name] = @{ observed = $false; req = [ordered]@{}; opt = [ordered]@{} }; $addedSrc++ }
        $e = $ev[$name]
        foreach ($k in $srcFields[$name].Keys) {
            if (-not $e.req.Contains($k) -and -not $e.opt.Contains($k)) { $e.opt[$k] = $srcFields[$name][$k]; if ($e.observed) { $keysAdded++ } }
            elseif ($e.opt.Contains($k) -and -not $e.observed) { $e.opt[$k] = Merge-Type $e.opt[$k] $srcFields[$name][$k] }
        }
    }
}

# ---- runs --------------------------------------------------------------------------------------------------------------
if ($FromRuns.Count) {
    $stats = New-Object 'System.Collections.Generic.Dictionary[string,StageHarness.EventStat]'
    foreach ($r in $FromRuns) {
        $run = if (Test-Path -LiteralPath $r -PathType Container) { $r } else { Join-Path (Join-Path $Root 'harness-runs') $r }
        if (-not (Test-Path -LiteralPath $run -PathType Container)) { throw "Run not found: $r" }
        $files = @(Get-ChildItem -LiteralPath (Join-Path $run 'results') -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in '.log', '.txt' }) +
                 @('harness-stdout.log', 'harness-stderr.log', 'unified-console.log' | ForEach-Object { Join-Path $run $_ } | Where-Object { Test-Path $_ } | ForEach-Object { Get-Item $_ })
        foreach ($f in $files) { [void][StageHarness.SchemaScan]::Learn($f.FullName, $stats) }
    }
    foreach ($kv in $stats.GetEnumerator()) {
        $name = $kv.Key; $es = $kv.Value
        $isNew = -not $ev.Contains($name)
        if ($isNew) { $ev[$name] = @{ observed = $true; req = [ordered]@{}; opt = [ordered]@{} }; $addedRuns++ }
        $e = $ev[$name]
        $wasObserved = $e.observed -and -not $isNew
        $newReq = [ordered]@{}; $newOpt = [ordered]@{}
        foreach ($k in ($es.Keys.Keys | Sort-Object)) {
            $ks = $es.Keys[$k]
            $ty = [StageHarness.SchemaScan]::TypeFromMask($ks.Mask)
            $old = $null
            if ($e.req.Contains($k)) { $old = $e.req[$k] } elseif ($e.opt.Contains($k)) { $old = $e.opt[$k] }
            if ($old) { $ty = Merge-Type $old $ty }
            $everyLine = ($ks.Count -eq $es.Count)
            $wasReq = $e.req.Contains($k)
            if ($wasObserved) { $isReq = $wasReq -and $everyLine } else { $isReq = $everyLine }
            if ($isReq) { $newReq[$k] = $ty } else { $newOpt[$k] = $ty }
        }
        # keys of the old schema not seen in the new runs: stay (a required key absent in all new lines of an event that did occur is demoted)
        foreach ($k in $e.req.Keys) { if (-not $newReq.Contains($k) -and -not $newOpt.Contains($k)) { $newOpt[$k] = $e.req[$k] } }
        foreach ($k in $e.opt.Keys) { if (-not $newReq.Contains($k) -and -not $newOpt.Contains($k)) { $newOpt[$k] = $e.opt[$k] } }
        $e.req = $newReq; $e.opt = $newOpt; $e.observed = $true
    }
}

# ---- write -------------------------------------------------------------------------------------------------------------
function Format-Fields($h) {
    if (-not $h.Count) { return '{}' }
    return '{' + ((@($h.Keys) | ForEach-Object { '"' + $_ + '":"' + $h[$_] + '"' }) -join ',') + '}'
}
$sb = New-Object System.Text.StringBuilder
[void]$sb.Append("{`r`n")
[void]$sb.Append('"version": 1,' + "`r`n")
[void]$sb.Append('"comment": "events-schema.json: single source of truth for harness events. Types: int, float, hex, word (int fits float/hex, any value fits word, empty values fit all). required = present on every observed line. Regenerate known-events.txt with Update-KnownEvents.ps1; extend with Update-EventsSchema.ps1 (-FromSources / -FromRuns). Validate logs with Test-LogSchema.ps1.",' + "`r`n")
[void]$sb.Append('"generated": "' + (Get-Date -Format 'yyyy-MM-dd HH:mm') + '",' + "`r`n")
[void]$sb.Append('"events": {' + "`r`n")
$names = @($ev.Keys | Sort-Object { $_ }  -CaseSensitive)
for ($i = 0; $i -lt $names.Count; $i++) {
    $n = $names[$i]; $e = $ev[$n]
    $line = ' "' + $n + '": {"observed":' + $(if ($e.observed) { 'true' } else { 'false' }) + ',"required":' + (Format-Fields $e.req) + ',"optional":' + (Format-Fields $e.opt) + '}'
    if ($i -lt $names.Count - 1) { $line += ',' }
    [void]$sb.Append($line + "`r`n")
}
[void]$sb.Append("}`r`n}`r`n")
[System.IO.File]::WriteAllText($SchemaFile, $sb.ToString(), (New-Object System.Text.ASCIIEncoding))
$null = [System.IO.File]::ReadAllText($SchemaFile) | ConvertFrom-Json   # must parse
$obs = @($ev.Values | Where-Object { $_.observed }).Count
Write-Output "EVENTS_SCHEMA file=$SchemaFile events=$($ev.Count) observed=$obs new_from_sources=$addedSrc new_from_runs=$addedRuns keys_added_to_observed_from_sources=$keysAdded"
