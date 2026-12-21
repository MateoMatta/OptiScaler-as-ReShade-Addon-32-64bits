# SessionStart hook: reminds Claude to run the latest-model-watch check (user request 2026-12-21).
# Read-only: reads the memory file, prints JSON for Claude Code. Never fails the session.
$ErrorActionPreference = 'SilentlyContinue'
$mem = Join-Path $env:USERPROFILE '.claude\projects\C--Users-USER-Documents-Optiscaler-as-ReShade-Addon-OptiScaler-as-ReShade-Addon-32-64bits\memory\latest-model-watch.md'
$known = ''
if (Test-Path -LiteralPath $mem) {
    $known = (Get-Content -LiteralPath $mem -Encoding UTF8 | Where-Object { $_ -match '^- (Opus|Haiku|Sonnet|Fable)' }) -join ' | '
}
if (-not $known) { $known = '(memory file latest-model-watch.md not found)' }
$ctx = 'MODEL WATCH (project hook): before your first reply, compare the "most recent Claude models" IDs in the Environment section of the system prompt (and the Claude docs models page if reachable) with the last-known list: ' + $known + '. If any Opus/Sonnet/Haiku/Fable is newer, open the reply with a bold notice "Nuevo modelo disponible: ...", say which model the main thread runs on, suggest /model <new-id> if older, and update latest-model-watch.md. Spawn agents with the sonnet/opus aliases; never Haiku; Fable only with a new user OK.'
$out = @{
    hookSpecificOutput = @{
        hookEventName     = 'SessionStart'
        additionalContext = $ctx
    }
}
$out | ConvertTo-Json -Depth 4 -Compress
exit 0
