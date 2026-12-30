# Tests of pre-guard.ps1. It only asks the hook for its verdict; no command listed here is ever run.
param([string]$Hook = "$PSScriptRoot\pre-guard.ps1")
$ErrorActionPreference = 'Stop'
$root = 'C:\repo'
$cases = @(
    @(1, 'Bash', 'rm -rf harness-runs/run-1'),
    @(1, 'Bash', 'ls; rm "harness-runs/run-1/results/a.log"'),
    @(1, 'Bash', 'cd harness-runs && rm -r run-1'),
    @(1, 'Bash', 'cd harness-runs/run-1; ls; rm a.log'),
    @(1, 'Bash', 'D=harness-runs/run-1; rm -rf "${D:?}/results"'),
    @(1, 'Bash', 'A=harness-runs; B=$A/run-1; rm -rf $B'),
    @(1, 'Bash', 'for f in harness-runs/*; do rm $f; done'),
    @(1, 'Bash', 'find harness-runs -name "*.log" -delete'),
    @(1, 'Bash', 'find harness-runs -name x -exec rm {} +'),
    @(1, 'Bash', 'ls harness-runs/* | xargs rm -f'),
    @(1, 'Bash', "bash <<'E'`nrm -rf harness-runs/run-1`nE"),
    @(1, 'Bash', "python - <<'E'`nimport shutil`nshutil.rmtree('harness-runs/run-1')`nE"),
    @(1, 'Bash', "cat > n.txt <<'E'`ntext`nE`nrm -r harness-runs/run-1"),
    @(1, 'Bash', "cat <<'E' | bash`nrm -rf harness-runs/run-1`nE"),
    @(1, 'Bash', 'ls harness-runs | while read r; do rm -rf "$r"; done'),
    @(1, 'PowerShell', 'Remove-Item -Recurse .\harness-runs\run-1'),
    @(1, 'PowerShell', 'Get-ChildItem harness-runs | Remove-Item -Recurse'),
    @(1, 'PowerShell', 'Get-ChildItem harness-runs | ForEach-Object { $n = 1; Remove-Item $_.FullName }'),
    @(1, 'PowerShell', '$d = "C:\repo\harness-runs\run-1"; Remove-Item $d -Recurse'),
    @(1, 'PowerShell', 'foreach ($r in Get-ChildItem harness-runs) { Remove-Item $r }'),
    @(1, 'PowerShell', 'Set-Location harness-runs; Remove-Item run-1 -Recurse'),
    @(1, 'PowerShell', '[IO.Directory]::Delete("C:\repo\harness-runs\run-1", $true)'),
    @(1, 'PowerShell', 'powershell -Command "Remove-Item harness-runs\run-1"'),
    @(1, 'Bash', 'rm run-1/results/a.log', 'C:\repo\harness-runs'),
    @(1, 'Bash', 'rm archive/dx11-diagnostic-harness-V1.ps1'),
    @(0, 'Bash', "cat > brief.md <<'E'`nNever run rm on harness-runs`nrm is forbidden in harness-runs`nE`nrm -f f3/HOLD"),
    @(0, 'Bash', "cat > s.py <<'E'`nH='harness-runs'`nrd=1`ndel x`nE`npython s.py; rm -f tmp.txt"),
    @(0, 'Bash', 'ls harness-runs; rm -f f3/HOLD'),
    @(0, 'Bash', 'rm -f f3/HOLD && ls harness-runs/run-1'),
    @(0, 'Bash', 'grep -rn rm harness-runs/run-1/results'),
    @(0, 'Bash', 'cd harness-runs; ls; cd ../notes; rm tmp.txt'),
    @(0, 'Bash', 'cd harness-runs; python x.py; rm "C:/tmp/x.txt"'),
    @(0, 'Bash', 'git commit -m "docs: rm is blocked in harness-runs"'),
    @(0, 'PowerShell', 'Get-ChildItem harness-runs; Remove-Item C:\tmp\a.txt'),
    @(1, 'Bash', 'cd harness-runs; W=/c/tmp/w; rm -rf $W/../x'),
    @(1, 'Bash', 'cd harness-runs; W=run-1; rm -rf $W/results'),
    @(1, 'Bash', 'powershell -Command "ri harness-runs/run-1"'),
    @(1, 'Bash', "D=harness-runs`npython - <<'E'`nimport os`nos.remove('harness-runs/run-1/a.log')`nE"),
    @(0, 'Bash', "python - <<'E'`ns='cd harness-runs; rm -rf x'`nE"),
    @(0, 'Bash', 'cd harness-runs; W=/c/tmp/w; ls; rm -rf $W/a "${W:?}/b"'),
    @(0, 'Bash', 'cd harness-runs; rd(){ python r.py $1; }; rd run-1'),
    @(0, 'Bash', 'cd harness-runs; rd(){ python r.py $1; }; powershell -Command "ls"; rd run-1'),
    @(0, 'Bash', 'echo x > harness-runs/run-1/note.txt; sed -i s/a/b/ harness-runs/run-1/note.txt'),
    @(0, 'PowerShell', '$rd = "harness-runs"; Get-ChildItem $rd')
)
$list = @($cases | ForEach-Object { [pscustomobject]@{ Block = [bool]$_[0]; Tool = $_[1]; Cmd = $_[2]; Cwd = $(if ($_.Count -gt 3) { $_[3] } else { $root }) } })
$bad = 0
foreach ($c in $list) {
    $json = @{ tool_name = $c.Tool; cwd = $c.Cwd; tool_input = @{ command = $c.Cmd } } | ConvertTo-Json -Compress -Depth 4
    $answer = $json | powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $Hook
    $blocked = "$answer" -match '"(deny|ask)"'
    if ($blocked -ne $c.Block) { $bad++; "WRONG expected_block=$($c.Block) got=$blocked :: $($c.Cmd -replace "`n", ' | ')" }
}
# Who may be asked: the main session, not a subagent nor a session without prompts. The archived harness is refused to everybody.
$who = @(
    @('ask', 'rm harness-runs/run-1/a.log', @{ permission_mode = 'auto' }),
    @('ask', 'rm harness-runs/run-1/a.log', @{ permission_mode = 'default' }),
    @('deny', 'rm harness-runs/run-1/a.log', @{ permission_mode = 'auto'; agent_id = 'x1' }),
    @('deny', 'rm harness-runs/run-1/a.log', @{ permission_mode = 'bypassPermissions' }),
    @('deny', 'rm harness-runs/run-1/a.log; rm archive/dx11-diagnostic-harness-V1.ps1', @{ permission_mode = 'auto' })
)
foreach ($c in $who) {
    $data = @{ tool_name = 'Bash'; cwd = $root; tool_input = @{ command = $c[1] } } + $c[2]
    $answer = $data | ConvertTo-Json -Compress -Depth 4 | powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $Hook
    if ("$answer" -notmatch ('"permissionDecision":"' + $c[0] + '"')) { $bad++; "WRONG expected=$($c[0]) got=$answer :: $($c[1])" }
}
"PRE_GUARD_TEST cases=$($list.Count + $who.Count) wrong=$bad"
if ($bad) { exit 1 }
