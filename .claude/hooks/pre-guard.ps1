# PreToolUse guard: deleting inside harness-runs asks the user first; the archived harness files are never written.
# Creating and changing files in harness-runs is allowed (user, 2026-12-29). A subagent, or a session without prompts, is refused.
# 2026-12-29: looks at what a delete command would touch, not at any text that names harness-runs. Tests: test-pre-guard.ps1.
$ErrorActionPreference = 'Stop'
try { $payload = [Console]::In.ReadToEnd() | ConvertFrom-Json } catch { exit 0 }
$tool = [string]$payload.tool_name
$reason = $null
$ask = $false
$code = '(?i)(rmtree|os\.remove|os\.unlink|os\.rmdir|Directory\]::Delete|File\]::Delete)\s*\('

function Remove-WrittenText([string]$text) {
    # Text only written to a file by cat (heredoc) is data, not a command. A heredoc given to a shell is kept;
    # of one given to python or node only the lines that delete through code are kept.
    $out = New-Object Collections.Generic.List[string]
    $end = $null; $keep = $true; $script = $false
    foreach ($line in ($text -split "`r?`n")) {
        if ($end) {
            if ($line.Trim() -ceq $end) { $end = $null } elseif ($keep -and (-not $script -or $line -match $code)) { $out.Add($line) }
            continue
        }
        $out.Add($line)
        if ($line -match '<<-?\s*(["'']?)(\w+)\1') {
            $end = $Matches[2]; $quoted = [bool]$Matches[1]
            $script = $line -match '(?i)(^|[;&|]\s*)(python3?|py|node)(\.exe)?\s'
            $keep = -not ($quoted -and $line -match '(^|[;&]\s*|\bdo\s+)\s*cat\s*(>>?\s*("[^"]*"|\S+)\s*)?<<-?\s*["'']\w+["'']\s*(>>?\s*("[^"]*"|[^\s|;&]+))?\s*$')
        }
    }
    $out -join "`n"
}

function Test-DeletesEvidence([string]$cmd, [string]$cwd, [bool]$bash) {
    $mark = '(?i)harness-runs'
    $verb = '(?i)(^|[|({&]\s*|\b(do|then|else|sudo|command|time)\s+|\bxargs\b[^|]*?\s|-exec\s+|(-Command|-c)\s+["'']?\s*)(rm|rmdir|rd|del|erase|unlink|shred|truncate|Remove-Item|ri|Clear-Content)(\.exe)?(?=\s|$)'
    $text = Remove-WrittenText $cmd
    if ($text -notmatch $mark -and $cwd -notmatch $mark) { return $false }
    $inside = $cwd -match $mark
    # rd, ri, del and erase are not commands in bash, only names of variables or functions
    if ($bash -and $text -notmatch '(?i)\b(powershell|pwsh|cmd)\b') { $verb = $verb -replace 'rd\|del\|erase\|', '' -replace '\|ri\|', '|' }
    foreach ($n in 'rd', 'ri', 'del', 'erase') { if ($bash -and $text -match ('(?m)(^|[;&]\s*|function\s+)' + $n + '\s*\(\)\s*\{')) { $verb = $verb -replace ('\b' + $n + '\|'), '' } }
    $names = New-Object Collections.Generic.List[string]
    $safe = New-Object Collections.Generic.List[string]
    foreach ($part in ($text -split '&&|\|\||;|\n')) {
        $part = $part.Trim()
        $bad = $part -match $mark
        foreach ($n in $names) { if ($part -match ('\$\{?' + [regex]::Escape($n) + '\b')) { $bad = $true } }
        # variables that hold a path of harness-runs, also through a loop
        if ($bad -and $part -match '(?i)^(?:export\s+|local\s+)?\$?(\w+)\s*=') { $names.Add($Matches[1]) }
        elseif ($part -match '^(?:export\s+|local\s+)?\$?(\w+)\s*=\s*["'']?([A-Za-z]:[\\/]|/)\w') { $safe.Add($Matches[1]) }
        if ($bad -and $part -match '(?i)\b(?:for|foreach)\b\s*\(?\s*\$?(\w+)\s+in\b') { $names.Add($Matches[1]) }
        if ($bad -and $part -match '(?i)\bread\s+(?:-\w+\s+)*(\w+)') { $names.Add($Matches[1]) }
        if ($bad -and $part -match '\|') { $names.Add('_') }
        if ($part -match '(?i)^\(?\s*(cd|pushd|Set-Location|sl|Push-Location)\s+(.+)$') { $inside = $bad -or ($inside -and $Matches[2] -notmatch '^["'']?([A-Za-z]:|[/~$]|\.\.)') }
        $deletes = $part -match $verb -or $part -match $code -or ($part -match '(?i)\bfind\b' -and $part -match '\s-delete\b')
        if ($deletes -and $bad) { return $true }
        if ($deletes -and $inside) {
            $rest = $part -replace '(?i)^.*?\b(rm|rmdir|rd|del|erase|unlink|shred|truncate|Remove-Item|ri|Clear-Content)\b', ''
            $targets = @([regex]::Matches($rest, '"[^"]*"|''[^'']*''|\S+') | ForEach-Object { $_.Value.Trim('"', "'") } | Where-Object { $_ -notmatch '^-' })
            if (-not $targets.Count -or @($targets | Where-Object { $_ -notmatch '^([A-Za-z]:[\\/]|/)' -and -not ($_ -match '^\$\{?(\w+)(:\?)?\}?[\\/]' -and $safe.Contains($Matches[1]) -and $_ -notmatch '\.\.') }).Count) { return $true }
        }
    }
    $false
}

if ($tool -eq 'Bash' -or $tool -eq 'PowerShell') {
    $cmd = [string]$payload.tool_input.command
    if (Test-DeletesEvidence $cmd ([string]$payload.cwd) ($tool -eq 'Bash')) {
        $ask = -not $payload.agent_id -and [string]$payload.permission_mode -notin @('bypassPermissions', 'dontAsk')
        $reason = 'Project hook: this command deletes inside harness-runs. Only the user can approve it.'
    }
    if ($cmd -match '(?i)(archive[\\/]+dx11-diagnostic-harness-V2\.ps1|archive[\\/]+TemporalDiagnostics-pre-E1\.12\.|ARCHIVE_HASHES\.txt)' -and $cmd -match '(?i)(Set-Content|Add-Content|Out-File|>\s*\S*(V2\.ps1|E1\.12\.\w+|ARCHIVE_HASHES\.txt)|Remove-Item|\brm\b|\bmv\b|Move-Item|Rename-Item|\bri\b|\bdel\b|sed\s+-i|Copy-Item\s.*archive)') {
        $ask = $false
        $reason = 'Blocked by project hook: archived V2 harness / TemporalDiagnostics-pre-E1.12 / ARCHIVE_HASHES.txt must not be modified, moved or deleted.'
    }
    if ($cmd -match '(?i)dx11-diagnostic-harness-V1\.ps1' -and $cmd -match '(?i)(Set-Content|Add-Content|Out-File|>\s*\S*V1\.ps1|Remove-Item|\brm\b|\bmv\b|Move-Item|sed\s+-i)') {
        $ask = $false
        $reason = 'Blocked by project hook: archived V1 harness must not be modified, moved or deleted.'
    }
} elseif ($tool -in @('Edit','Write','MultiEdit','NotebookEdit')) {
    $f = [string]$payload.tool_input.file_path
    if ($f -match '(?i)archive[\\/]+(dx11-diagnostic-harness-V2\.ps1|TemporalDiagnostics-pre-E1\.12\..*|ARCHIVE_HASHES\.txt)$') {
        $ask = $false
        $reason = 'Blocked by project hook: archived V2 harness / TemporalDiagnostics-pre-E1.12 / ARCHIVE_HASHES.txt must not be modified.'
    }
    if ($f -match '(?i)archive[\\/]+dx11-diagnostic-harness-V1\.ps1$') {
        $ask = $false
        $reason = 'Blocked by project hook: archived V1 harness must not be modified.'
    }
}
if ($reason) {
    @{ hookSpecificOutput = @{ hookEventName = 'PreToolUse'; permissionDecision = $(if ($ask) { 'ask' } else { 'deny' }); permissionDecisionReason = $reason } } | ConvertTo-Json -Compress -Depth 4
}
exit 0
