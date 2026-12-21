# PreToolUse guard: never delete inside harness-runs; never write archived V1 harness.
$ErrorActionPreference = 'Stop'
try { $payload = [Console]::In.ReadToEnd() | ConvertFrom-Json } catch { exit 0 }
$tool = [string]$payload.tool_name
$reason = $null
if ($tool -eq 'Bash' -or $tool -eq 'PowerShell') {
    $cmd = [string]$payload.tool_input.command
    if ($cmd -match '(?i)harness-runs' -and $cmd -match '(?i)(^|[;&|(\n]\s*|\s-Command\s+["'']?)(rm|rmdir|rd|del|erase|Remove-Item|ri|Clear-Content)\b') {
        $reason = 'Blocked by project hook: deleting inside harness-runs is forbidden (CLAUDE.md: never delete logs / evidence).'
    }
    if ($cmd -match '(?i)(archive[\\/]+dx11-diagnostic-harness-V2\.ps1|archive[\\/]+TemporalDiagnostics-pre-E1\.12\.|ARCHIVE_HASHES\.txt)' -and $cmd -match '(?i)(Set-Content|Add-Content|Out-File|>\s*\S*(V2\.ps1|E1\.12\.\w+|ARCHIVE_HASHES\.txt)|Remove-Item|\brm\b|\bmv\b|Move-Item|Rename-Item|\bri\b|\bdel\b|sed\s+-i|Copy-Item\s.*archive)') {
        $reason = 'Blocked by project hook: archived V2 harness / TemporalDiagnostics-pre-E1.12 / ARCHIVE_HASHES.txt must not be modified, moved or deleted.'
    }
    if ($cmd -match '(?i)dx11-diagnostic-harness-V1\.ps1' -and $cmd -match '(?i)(Set-Content|Add-Content|Out-File|>\s*\S*V1\.ps1|Remove-Item|\brm\b|\bmv\b|Move-Item|sed\s+-i)') {
        $reason = 'Blocked by project hook: archived V1 harness must not be modified, moved or deleted.'
    }
} elseif ($tool -in @('Edit','Write','MultiEdit','NotebookEdit')) {
    $f = [string]$payload.tool_input.file_path
    if ($f -match '(?i)archive[\\/]+(dx11-diagnostic-harness-V2\.ps1|TemporalDiagnostics-pre-E1\.12\..*|ARCHIVE_HASHES\.txt)$') {
        $reason = 'Blocked by project hook: archived V2 harness / TemporalDiagnostics-pre-E1.12 / ARCHIVE_HASHES.txt must not be modified.'
    }
    if ($f -match '(?i)archive[\\/]+dx11-diagnostic-harness-V1\.ps1$') {
        $reason = 'Blocked by project hook: archived V1 harness must not be modified.'
    }
}
if ($reason) {
    @{ hookSpecificOutput = @{ hookEventName = 'PreToolUse'; permissionDecision = 'deny'; permissionDecisionReason = $reason } } | ConvertTo-Json -Compress -Depth 4
}
exit 0
