# PostToolUse hook: hygiene check (parse/ASCII/CRLF/V1 SHA) on edited project code files.
# Surfaces only failures (decision=block feeds the reason back to Claude). Read-only.
$ErrorActionPreference = 'Stop'
try { $payload = [Console]::In.ReadToEnd() | ConvertFrom-Json } catch { exit 0 }
$f = $null
if ($payload.tool_input -and $payload.tool_input.file_path) { $f = [string]$payload.tool_input.file_path }
if (-not $f -and $payload.tool_response -and $payload.tool_response.filePath) { $f = [string]$payload.tool_response.filePath }
if (-not $f -or -not (Test-Path -LiteralPath $f)) { exit 0 }
if ($f -notmatch '\.(ps1|psm1|cpp|h|hlsl|cfg)$') { exit 0 }
# Only project-owned code (upstream OptiScaler/third-party files keep their own conventions).
if ($f -notmatch '(?i)(Probe-Diagnostics-ngx_dlss_demo|\\\.claude\\skills\\|\\\.claude\\hooks\\|unified-dx11-harness\.ps1)') { exit 0 }
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$tool = Join-Path $root '.claude\skills\stage-harness\scripts\Test-RepoHygiene.ps1'
if (-not (Test-Path -LiteralPath $tool)) { exit 0 }
$out = & powershell.exe -NoProfile -NonInteractive -InputFormat None -ExecutionPolicy Bypass -File $tool -Path $f 2>&1 | Out-String
if ($LASTEXITCODE -ne 0) {
    $msg = "HYGIENE hook failed for ${f}:`n" + $out.Trim()
    @{ decision = 'block'; reason = $msg } | ConvertTo-Json -Compress
}
exit 0
