<#
.SYNOPSIS
  Hygiene gate for code files touched in a stage (tool 4 of the stage-harness skill). Read-only.

.DESCRIPTION
  For each checked file:
    - .ps1/.psm1: PowerShell parse errors == 0 (System.Management.Automation.Language.Parser)
    - code files (.ps1 .psm1 .cpp .h .hlsl .cfg, and .txt under an 'evidence' or 'tools' folder): zero non-ASCII bytes (> 0x7F)
    - CRLF only: no bare LF and no bare CR
  Always also checks that the archived V1 harness has SHA256 d3dfa8bd...58cd and that every file in archive\ARCHIVE_HASHES.txt (V2, TemporalDiagnostics-pre-E1.12.*) still matches.
  Output: one `HYGIENE_PROBLEM file=<path> kind=<...> detail=<...>` line per problem, then `HYGIENE_OK files=<n>` or
  `HYGIENE_FAIL files=<n> problems=<m>`. Exit 0 = clean, 1 = any problem.

.PARAMETER Path     Files (or folders, scanned recursively for code files) to check.
.PARAMETER Changed  Check every modified/untracked code file reported by `git status` in ROOT and in the DEMO submodule.

.EXAMPLE
  powershell -NoProfile -File Test-RepoHygiene.ps1 -Changed
.EXAMPLE
  powershell -NoProfile -File Test-RepoHygiene.ps1 -Path .\scripts\Get-RunSummary.ps1,.\references\known-events.txt
#>
[CmdletBinding()]
param(
    [string[]]$Path = @(),
    [switch]$Changed,
    [string]$Root = ''
)
$ErrorActionPreference = 'Stop'
$Path = @($Path | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if (-not $Root) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -Root.' }
    $Root = $d
}
$demo = Join-Path $Root 'external\Probe-Diagnostics-ngx_dlss_demo'
$v1Sha = 'd3dfa8bdbc7e5841157124006f196c9c65a60ef04135613a7c0edf5c58d558cd'
$codeExt = @('.ps1', '.psm1', '.cpp', '.h', '.hlsl', '.cfg')
$problems = New-Object System.Collections.ArrayList
function Add-Problem([string]$file, [string]$kind, [string]$detail) { [void]$problems.Add("HYGIENE_PROBLEM file=$file kind=$kind detail=$detail") }

function Test-IsCode([string]$full) {
    $ext = [System.IO.Path]::GetExtension($full).ToLowerInvariant()
    if ($codeExt -contains $ext) { return $true }
    if ($ext -eq '.txt' -and $full -match '[\\/](evidence|tools)[\\/]') { return $true }
    return $false
}

$files = New-Object System.Collections.Generic.List[string]
foreach ($p in $Path) {
    if (-not (Test-Path -LiteralPath $p)) { Add-Problem $p 'missing' 'path does not exist'; continue }
    $item = Get-Item -LiteralPath $p
    if ($item.PSIsContainer) { Get-ChildItem -LiteralPath $item.FullName -Recurse -File | Where-Object { Test-IsCode $_.FullName } | ForEach-Object { $files.Add($_.FullName) } }
    else { $files.Add($item.FullName) }   # explicit files are always checked (treated as code)
}
if ($Changed) {
    foreach ($repo in @($Root, $demo)) {
        if (-not (Test-Path -LiteralPath $repo)) { continue }
        $st = & git -C $repo status --porcelain -uall 2>$null
        foreach ($line in $st) {
            if ($line.Length -lt 4) { continue }
            $rel = $line.Substring(3).Trim('"'); if ($rel -match ' -> (.+)$') { $rel = $Matches[1] }
            if ($line.Substring(0, 2) -match 'D') { continue }
            $full = Join-Path $repo ($rel -replace '/', '\')
            if ((Test-Path -LiteralPath $full -PathType Leaf) -and (Test-IsCode $full)) { $files.Add($full) }
        }
    }
}
# Vendored files keep the author's bytes: their SHA256 is checked instead of ASCII / CRLF.
$vendored = Join-Path $Root 'external\reshade_imgui_19250'
$unique = @($files | Select-Object -Unique | Where-Object { -not $_.StartsWith($vendored + '\', [StringComparison]::OrdinalIgnoreCase) })
if (Test-Path -LiteralPath $vendored) {
    $listed = @(Get-Content -LiteralPath (Join-Path $vendored 'SOURCE_HASHES.txt') | Where-Object { $_ -match '^[0-9a-f]{64}  \S+$' })
    if ($listed.Count -ne 3) { Add-Problem $vendored 'vendored_list' "expected 3 hashes, found $($listed.Count)" }
    foreach ($ln in $listed) {
        $want, $name = $ln -split '  ', 2
        $vf = Join-Path $vendored $name
        if (-not (Test-Path -LiteralPath $vf)) { Add-Problem $vf 'vendored_missing' 'file not found'; continue }
        $got = (Get-FileHash -LiteralPath $vf -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($got -ne $want) { Add-Problem $vf 'vendored_sha256' "expected $want got $got" }
    }
}

foreach ($f in $unique) {
    $bytes = [System.IO.File]::ReadAllBytes($f)
    $nonAscii = 0; $bareLf = 0; $bareCr = 0
    for ($i = 0; $i -lt $bytes.Length; $i++) {
        $b = $bytes[$i]
        if ($b -gt 127) { $nonAscii++ }
        elseif ($b -eq 10) { if ($i -eq 0 -or $bytes[$i - 1] -ne 13) { $bareLf++ } }
        elseif ($b -eq 13) { if ($i + 1 -ge $bytes.Length -or $bytes[$i + 1] -ne 10) { $bareCr++ } }
    }
    if ($nonAscii) { Add-Problem $f 'non_ascii' "$nonAscii byte(s) > 0x7F" }
    if ($bareLf) { Add-Problem $f 'bare_lf' "$bareLf line(s) end with LF only (CRLF required)" }
    if ($bareCr) { Add-Problem $f 'bare_cr' "$bareCr bare CR" }
    $ext = [System.IO.Path]::GetExtension($f).ToLowerInvariant()
    if ($ext -in '.ps1', '.psm1') {
        $tokens = $null; $errs = $null
        [void][System.Management.Automation.Language.Parser]::ParseFile($f, [ref]$tokens, [ref]$errs)
        if ($errs -and $errs.Count) { Add-Problem $f 'parse_error' ("{0} error(s); first: line {1}: {2}" -f $errs.Count, $errs[0].Extent.StartLineNumber, $errs[0].Message) }
    }
}

$arch = Join-Path $demo 'archive'
$v1 = Join-Path $arch 'dx11-diagnostic-harness-V1.ps1'
if (-not (Test-Path -LiteralPath $v1)) { Add-Problem $v1 'v1_missing' 'archive V1 harness not found' }
else {
    $sha = (Get-FileHash -LiteralPath $v1 -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($sha -ne $v1Sha) { Add-Problem $v1 'v1_sha256' "expected $v1Sha got $sha" }
}
# E1.12: every file listed in archive\ARCHIVE_HASHES.txt must exist with the recorded SHA256
$hashFile = Join-Path $arch 'ARCHIVE_HASHES.txt'
if (-not (Test-Path -LiteralPath $hashFile)) { Add-Problem $hashFile 'archive_hashes_missing' 'ARCHIVE_HASHES.txt not found' }
else {
    foreach ($ln in (Get-Content -LiteralPath $hashFile)) {
        if ($ln -match '^\s*([0-9a-fA-F]{64})\s+(\S+)\s*$') {
            $af = Join-Path $arch $Matches[2]; $want = $Matches[1].ToLowerInvariant()
            if (-not (Test-Path -LiteralPath $af)) { Add-Problem $af 'archive_missing' 'archived file not found' }
            else {
                $got = (Get-FileHash -LiteralPath $af -Algorithm SHA256).Hash.ToLowerInvariant()
                if ($got -ne $want) { Add-Problem $af 'archive_sha256' "expected $want got $got" }
            }
        }
    }
}
$problems | ForEach-Object { Write-Output $_ }
if ($problems.Count) { Write-Output ("HYGIENE_FAIL files={0} problems={1}" -f $unique.Count, $problems.Count); exit 1 }
Write-Output ("HYGIENE_OK files={0}" -f $unique.Count); exit 0
