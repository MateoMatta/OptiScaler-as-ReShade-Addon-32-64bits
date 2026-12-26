param(
    [string]$HarnessArgs = "-SceneJitterOnly -SceneCoverageCapture",
    [ValidateRange(8, 400)][int]$SecondsPerCase = 15, # above 120 only for the 100-cycle census of dlss_12 / dlssd_12
    [switch]$SkipOptiBuild,
    [switch]$SkipDemoBuild,
    [switch]$ContinueOnError,
    [switch]$FastExit,
    # Opt-in incremental build: hash the addon and demo sources; when the hash equals the stamp of the last SUCCESSFUL build
    # (harness-runs\build-stamp-addon.json / build-stamp-demo.json) that build is skipped and BUILD_SKIPPED_BY_HASH is logged.
    # Explicit -SkipOptiBuild / -SkipDemoBuild still win. Stamps are written after every successful build of U.
    [switch]$AutoSkipBuild,
    # E1.2 negative control, forwarded to V3 (-DiagnosticHideDlss): V3 sets OPTISCALER_DEMO_HIDE_DLSS=1 for the demo, which
    # then treats DLSS as unavailable (falls back to temporal AA) so V3 must FAIL every DLSS case. Nothing is removed from
    # bin\ or from the staged app folder: omitting nvngx_dlss.dll from the staged folder was tried and does NOT disable DLSS
    # (NGX is still found), see E1.2 report.
    [switch]$DiagnosticHideDlss,
    # E1.14a: folder whose tree is copied OVER the staged app folder (for example another nvngx_dlssd.dll next to the demo exe).
    # Name, version and SHA256 of every file are logged (STAGE_OVERLAY). The source and bin\ are never written.
    [string]$StageOverlay = '',
    # E1.1: watchdog. Default 90 min (a 17-case suite takes ~25 min). -TimeoutSeconds (>0) overrides it, for tests.
    [ValidateRange(1, 1440)][int]$TimeoutMinutes = 90,
    [ValidateRange(0, 86400)][int]$TimeoutSeconds = 0
)

$ErrorActionPreference = "Stop"
if ($StageOverlay -and -not (Test-Path -LiteralPath $StageOverlay -PathType Container)) { throw "StageOverlay folder not found: $StageOverlay" }

# --- RUTAS FIJAS DEL REPOSITORIO Y SUBMODULO ---
$OptiRepo        = $PSScriptRoot
$DemoRepo        = Join-Path $OptiRepo "external\Probe-Diagnostics-ngx_dlss_demo"
if (-not (Test-Path -LiteralPath $DemoRepo -PathType Container)) {
    throw "No se encontro el submodulo en: $DemoRepo. Ejecuta 'git submodule update --init --recursive'."
}

$MSBuildPath = "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
if (-not (Test-Path -LiteralPath $MSBuildPath -PathType Leaf)) {
    $MSBuildPath = "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
}
$CMakePath = "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path -LiteralPath $CMakePath -PathType Leaf)) {
    # Fallback: CMake instalado por winget (Kitware.CMake) o el que este en PATH
    $WingetCMake = Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA "Microsoft\WinGet\Packages\Kitware.CMake_*\*\bin\cmake.exe") -ErrorAction SilentlyContinue |
                   Sort-Object LastWriteTime -Descending | Select-Object -First 1
    $CMakePath = if ($WingetCMake) { $WingetCMake.FullName } else { "cmake" }
}

$OptiSln         = Join-Path $OptiRepo "OptiScaler.sln"
$DemoBuildDir    = Join-Path $DemoRepo "build"
$DemoSourceBin   = Join-Path $DemoRepo "bin\ngx_dlss_demo"
$ExistingHarness = Join-Path $DemoRepo "dx11-diagnostic-harness-V3.ps1"
if (-not (Test-Path -LiteralPath $ExistingHarness -PathType Leaf)) {
    throw "No se encontro el harness V3 en: $ExistingHarness"
}

# --- Incremental build / hash cache (opt-in -AutoSkipBuild) ---
$BuildNotes = New-Object System.Collections.Generic.List[string]
function Get-SourcesHash([string[]]$Roots, [string[]]$Patterns, [string[]]$ExtraFiles) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $files = New-Object System.Collections.Generic.List[string]
    foreach ($r in $Roots) {
        if (-not (Test-Path -LiteralPath $r -PathType Container)) { continue }
        foreach ($f in (Get-ChildItem -LiteralPath $r -Recurse -File -Include $Patterns -ErrorAction SilentlyContinue)) {
            # generated per build (resource_build_*.h) and build output trees are not sources
            if ($f.Name -like 'resource_build_*.h' -or $f.FullName -match '\\(x64|Release|Debug|build|obj)\\') { continue }
            $files.Add($f.FullName)
        }
    }
    foreach ($f in $ExtraFiles) { if (Test-Path -LiteralPath $f -PathType Leaf) { $files.Add((Resolve-Path -LiteralPath $f).Path) } }
    $sorted = @($files | Sort-Object -Unique)
    $lines = New-Object System.Collections.Generic.List[string]
    foreach ($f in $sorted) {
        $h = [System.BitConverter]::ToString($sha.ComputeHash([System.IO.File]::ReadAllBytes($f))).Replace('-', '')
        $rel = if ($f.StartsWith($OptiRepo, [System.StringComparison]::OrdinalIgnoreCase)) { $f.Substring($OptiRepo.Length) } else { $f }
        $lines.Add("$rel|$h")
    }
    $all = [System.Text.Encoding]::ASCII.GetBytes(($lines -join "|"))
    return @{ Hash = [System.BitConverter]::ToString($sha.ComputeHash($all)).Replace('-', ''); Count = $sorted.Count }
}
$StampDir   = Join-Path $OptiRepo "harness-runs"
$AddonStamp = Join-Path $StampDir "build-stamp-addon.json"
$DemoStamp  = Join-Path $StampDir "build-stamp-demo.json"
function Test-StampMatch([string]$StampFile, [string]$Hash) {
    if (-not (Test-Path -LiteralPath $StampFile -PathType Leaf)) { return $false }
    try { $j = Get-Content -LiteralPath $StampFile -Raw | ConvertFrom-Json } catch { return $false }
    return ($j.hash -eq $Hash)
}
function Write-Stamp([string]$StampFile, [string]$Kind, $HashInfo) {
    if (-not $HashInfo) { return }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $StampFile) | Out-Null
    $json = "{`r`n  `"kind`": `"$Kind`",`r`n  `"hash`": `"$($HashInfo.Hash)`",`r`n  `"files`": $($HashInfo.Count),`r`n  `"built_at`": `"$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss')`"`r`n}`r`n"
    [System.IO.File]::WriteAllText($StampFile, $json, (New-Object System.Text.ASCIIEncoding))
}
$AddonHashInfo = $null; $DemoHashInfo = $null
$AddonExistsBuilt = [bool](Get-ChildItem -LiteralPath (Join-Path $OptiRepo "x64\Release") -Recurse -File -Filter "OptiScaler.addon64" -ErrorAction SilentlyContinue | Select-Object -First 1)
$DemoExeBuilt = Test-Path -LiteralPath (Join-Path $DemoBuildDir "ngx_dlss_demo\Release\ngx_dlss_demo.exe") -PathType Leaf
if (-not $SkipOptiBuild) {
    $AddonHashInfo = Get-SourcesHash -Roots @((Join-Path $OptiRepo "OptiScaler")) -Patterns @("*.cpp", "*.c", "*.h", "*.hpp", "*.def", "*.rc", "*.vcxproj", "*.props", "*.targets", "*.asm") -ExtraFiles @((Join-Path $OptiRepo "OptiScaler.sln"))
    if ($AutoSkipBuild -and $AddonExistsBuilt -and (Test-StampMatch $AddonStamp $AddonHashInfo.Hash)) {
        $SkipOptiBuild = [System.Management.Automation.SwitchParameter]::new($true)
        $BuildNotes.Add("BUILD_SKIPPED_BY_HASH kind=addon hash=$($AddonHashInfo.Hash) files=$($AddonHashInfo.Count) stamp=$AddonStamp")
        $AddonHashInfo = $null
    }
}
if (-not $SkipDemoBuild -and (Test-Path -LiteralPath $DemoBuildDir -PathType Container)) {
    $dn = Join-Path $DemoRepo "ngx_dlss_demo"; $dd = Join-Path $DemoRepo "donut"
    $DemoHashInfo = Get-SourcesHash -Roots @($dn, (Join-Path $dd "shaders"), (Join-Path $dd "include"), (Join-Path $dd "src")) -Patterns @("*.cpp", "*.h", "*.hpp", "*.hlsl", "*.hlsli", "*.cfg", "CMakeLists.txt", "*.cmake") -ExtraFiles @((Join-Path $DemoRepo "CMakeLists.txt"))
    if ($AutoSkipBuild -and $DemoExeBuilt -and (Test-StampMatch $DemoStamp $DemoHashInfo.Hash)) {
        $SkipDemoBuild = [System.Management.Automation.SwitchParameter]::new($true)
        $BuildNotes.Add("BUILD_SKIPPED_BY_HASH kind=demo hash=$($DemoHashInfo.Hash) files=$($DemoHashInfo.Count) stamp=$DemoStamp")
        $DemoHashInfo = $null
    }
}
foreach ($n in $BuildNotes) { Write-Host $n }

# --- 1. COMPILACION DE OPTISCALER.ADDON64 (MSBuild Release|x64) ---
if (-not $SkipOptiBuild) {
    Write-Host "=== [1/4] COMPILANDO OPTISCALER.ADDON64 (MSBuild Release|x64) ===" -ForegroundColor Cyan
    & $MSBuildPath $OptiSln /p:Configuration=Release /p:Platform=x64 /m /nr:false /v:minimal /nologo
    if ($LASTEXITCODE -ne 0) {
        Write-Error "FALLO COMPILACION OPTISCALER.ADDON64 (ExitCode: $LASTEXITCODE)"
        exit 1
    }
    Write-Stamp $AddonStamp 'addon' $AddonHashInfo
}

# E1.1: busqueda acotada a x64\Release (y subcarpetas); no se recorre todo el repositorio.
$AddonSearchRoot = Join-Path $OptiRepo "x64\Release"
$AddonBuilt = $null
if (Test-Path -LiteralPath $AddonSearchRoot -PathType Container) {
    $AddonBuilt = Get-ChildItem -LiteralPath $AddonSearchRoot -Recurse -File -Filter "OptiScaler.addon64" -ErrorAction SilentlyContinue |
                  Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
if (-not $AddonBuilt) {
    Write-Error "No se encontro OptiScaler.addon64 compilado en $AddonSearchRoot (compila Release|x64 o quita -SkipOptiBuild)"
    exit 1
}

# --- 2. COMPILACION DE NGX_DLSS_DEMO Y DONUT_SHADERS (CMake x64) ---
if (-not $SkipDemoBuild -and (Test-Path -LiteralPath $DemoBuildDir -PathType Container)) {
    Write-Host "=== [2/4] COMPILANDO NGX_DLSS_DEMO Y DONUT_SHADERS ===" -ForegroundColor Cyan
    & $CMakePath --build $DemoBuildDir --config Release --target ngx_dlss_demo donut_shaders -- /m:4 /v:minimal
    if ($LASTEXITCODE -ne 0) {
        Write-Error "FALLO COMPILACION DEMO (ExitCode: $LASTEXITCODE)"
        exit 1
    }
    Write-Stamp $DemoStamp 'demo' $DemoHashInfo
}

# --- 3. STAGING AISLADO E INMUTABLE (CERO BORRADO DE LOGS NI CONFIGS) ---
$Timestamp   = Get-Date -Format "yyyyMMdd-HHmmss"
$RunRoot     = Join-Path $OptiRepo "harness-runs\run-$Timestamp"
$AppStageDir = Join-Path $RunRoot "app"
$ResultsDir  = Join-Path $RunRoot "results"
$DxbcStage   = Join-Path $RunRoot "donut\shaders\dxbc"

# E1.2 (0b): a run folder is never reused (same-second collision): fail instead of staging into it.
if (Test-Path -LiteralPath $RunRoot) {
    throw "RUN_FOLDER_EXISTS: $RunRoot already exists (same-second collision); refusing to reuse it. Re-run in a moment."
}
New-Item -ItemType Directory -Force -Path $AppStageDir, $DxbcStage | Out-Null
# E1.2 (0a): lines that used to be console-only are also appended to $RunRoot\unified-console.log.
$UnifiedLog = Join-Path $RunRoot "unified-console.log"
function Write-RunLine([string]$Line) {
    Write-Host $Line
    Add-Content -LiteralPath $UnifiedLog -Value $Line -Encoding ASCII
}
Write-RunLine "UNIFIED_START timestamp=$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss.fff') run_root=$RunRoot"
foreach ($n in $BuildNotes) { Write-RunLine $n }
Write-Host "=== [3/4] STAGING AISLADO EN: $RunRoot ===" -ForegroundColor Cyan

# E1.1 staging ligero. Copia los binarios base del demo, EXCEPTO los exe historicos con sufijo
# (ngx_dlss_demo_diagnostics-*.exe; siguen intactos en bin\). Los .dll > 1 MB y el addon se enlazan (hard link, mismo
# volumen): el run nunca los escribe. Todo lo demas (ini, exe, logs) es copia real. Nunca se copia ENCIMA de un
# enlace: las superposiciones posteriores borran el destino antes (Copy-StageFile).
# 2026-12-25: los enlaces salen de harness-runs\_store\<sha256>-<n>.ext, no de bin\. NTFS admite 1024 nombres por archivo:
# al llegar al tope se crea la copia maestra siguiente (antes se copiaba todo, ~370 MB por run).
$StageStoreDir = Join-Path (Split-Path -Parent $RunRoot) "_store"
$script:StageLinkedBytes = 0L
$script:StageCopiedBytes = 0L
$script:StageLinkedCount = 0
$script:StageCopiedCount = 0
$script:StageCheckedMasters = @{}
function Copy-StageFile([string]$Source, [string]$Destination, [switch]$AllowLink) {
    $len = (Get-Item -LiteralPath $Source).Length
    $link = $AllowLink -and $len -gt 1MB
    if ($link) { $hash = (Get-FileHash -LiteralPath $Source -Algorithm SHA256).Hash }
    if (Test-Path -LiteralPath $Destination -PathType Leaf) {
        # Same content already staged: keep it (its link may be mapped by a parallel run and then cannot be removed).
        if ($link -and (Get-Item -LiteralPath $Destination).Length -eq $len -and (Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash -eq $hash) { return }
        Remove-Item -LiteralPath $Destination -Force
    }
    if ($link) {
        $linkError = $null
        for ($n = 1; $n -le 50; $n++) {
            $master = Join-Path $StageStoreDir "$hash-$n$([IO.Path]::GetExtension($Source))"
            try {
                if (-not (Test-Path -LiteralPath $master -PathType Leaf)) {
                    New-Item -ItemType Directory -Force -Path $StageStoreDir | Out-Null
                    $part = "$master.$PID.tmp"
                    Copy-Item -LiteralPath $Source -Destination $part -ErrorAction Stop
                    try { [IO.File]::Move($part, $master) } catch { Remove-Item -LiteralPath $part -Force }   # a parallel run created it first
                }
                # Every link to a master shows its content: one that was written through any link would reach every later run.
                if (-not $script:StageCheckedMasters.ContainsKey($master)) {
                    if ((Get-Item -LiteralPath $master).Length -ne $len -or (Get-FileHash -LiteralPath $master -Algorithm SHA256).Hash -ne $hash) {
                        Write-Warning "STORE_MASTER_BAD $master does not hold the content of its name; left as it is, the next number is used"
                        $script:StageCheckedMasters[$master] = $false
                    }
                    else { $script:StageCheckedMasters[$master] = $true }
                }
                if (-not $script:StageCheckedMasters[$master]) { continue }
                New-Item -ItemType HardLink -Path $Destination -Target $master -ErrorAction Stop | Out-Null
                $script:StageLinkedBytes += $len; $script:StageLinkedCount++
                return
            } catch { $linkError = $_ }   # usually 1024 links reached: try the next master
        }
        Write-Warning "HardLink fallo para $Source, se copia: $linkError"
    }
    Copy-Item -LiteralPath $Source -Destination $Destination -Force
    $script:StageCopiedBytes += $len; $script:StageCopiedCount++
}
$SourceBinFull = (Resolve-Path -LiteralPath $DemoSourceBin).Path.TrimEnd("\")
Get-ChildItem -LiteralPath $SourceBinFull -Recurse -File | ForEach-Object {
    $rel = $_.FullName.Substring($SourceBinFull.Length + 1)
    if ($rel -notmatch "\\" -and $_.Name -like "ngx_dlss_demo_diagnostics-*.exe") { return }
    $dest = Join-Path $AppStageDir $rel
    $destDir = Split-Path -Parent $dest
    if (-not (Test-Path -LiteralPath $destDir -PathType Container)) { New-Item -ItemType Directory -Force -Path $destDir | Out-Null }
    Copy-StageFile -Source $_.FullName -Destination $dest -AllowLink:($_.Extension -eq ".dll")
}

# Desplegar el OptiScaler.addon64 recien compilado
Copy-StageFile -Source $AddonBuilt.FullName -Destination (Join-Path $AppStageDir "OptiScaler.addon64") -AllowLink
Write-Host "Desplegado addon: $($AddonBuilt.FullName)"

# Copiar shaders DXBC compilados (requeridos por -SceneCoverageCapture)
$SourceDxbc = Join-Path $DemoRepo "bin\donut\shaders\dxbc"
if (Test-Path -LiteralPath $SourceDxbc -PathType Container) {
    Copy-Item "$SourceDxbc\*.bin" $DxbcStage -Force
}

# Si existe el build CMake del demo, desplegar SU exe/DLLs y superponer SUS shaders DXBC
# (bin\ contiene binarios commiteados que pueden ser anteriores a las fuentes actuales).
# NOTA (E1.2 0c, cambiada el 2026-12-25): este overlay despliega TODOS los .exe/.dll del build, incluido nvngx_dlss.dll.
# Las DLL se enlazan desde _store (nunca desde bin\ ni desde el build), asi que nunca se escribe sobre bin\.
$BuiltDemoDir  = Join-Path $DemoBuildDir "ngx_dlss_demo\Release"
$BuiltDemoExe  = Join-Path $BuiltDemoDir "ngx_dlss_demo.exe"
$BuiltDxbc     = Join-Path $DemoBuildDir "donut\shaders\dxbc"
# Tool 7 (stage-harness skill): BUILD_REUSE_WARNING. With -SkipDemoBuild the exe staged below is whatever is already in
# $DemoBuildDir. Warning only (never a failure, behavior otherwise unchanged) when that exe may be STALE: some demo source
# (ngx_dlss_demo\*.cpp|*.h) or the committed bin\ngx_dlss_demo\ngx_dlss_demo.exe is newer than the built exe.
# The line is also appended to unified-console.log so Get-RunSummary / the run evidence keep it.
if ($SkipDemoBuild -and (Test-Path -LiteralPath $BuiltDemoExe -PathType Leaf)) {
    $BuiltStamp = (Get-Item -LiteralPath $BuiltDemoExe).LastWriteTime
    $StaleBy = $null
    $NewerSrc = Get-ChildItem -LiteralPath (Join-Path $DemoRepo "ngx_dlss_demo") -File -ErrorAction SilentlyContinue |
                Where-Object { $_.Extension -in @(".cpp", ".h") -and $_.LastWriteTime -gt $BuiltStamp } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($NewerSrc) { $StaleBy = "source_newer_than_built_exe file=$($NewerSrc.Name)" }
    $BinExe = Join-Path $DemoSourceBin "ngx_dlss_demo.exe"
    if (-not $StaleBy -and (Test-Path -LiteralPath $BinExe -PathType Leaf) -and (Get-Item -LiteralPath $BinExe).LastWriteTime -gt $BuiltStamp) { $StaleBy = "bin_exe_newer_than_built_exe" }
    if ($StaleBy) { Write-RunLine "BUILD_REUSE_WARNING -SkipDemoBuild reuses $BuiltDemoExe but $StaleBy; rebuild if the demo changed." }
}
$StagedExe = $null
if (Test-Path -LiteralPath $BuiltDemoExe -PathType Leaf) {
    Get-ChildItem -LiteralPath $BuiltDemoDir -File | Where-Object { $_.Extension -in @('.exe', '.dll') } |
        ForEach-Object { Copy-StageFile -Source $_.FullName -Destination (Join-Path $AppStageDir $_.Name) -AllowLink:($_.Extension -eq ".dll") }
    $StagedExe = Join-Path $AppStageDir "ngx_dlss_demo.exe"
    Write-Host "Desplegado demo compilado: $BuiltDemoExe ($((Get-FileHash -LiteralPath $BuiltDemoExe -Algorithm SHA256).Hash))"
    if (Test-Path -LiteralPath $BuiltDxbc -PathType Container) {
        Copy-Item "$BuiltDxbc\*.bin" $DxbcStage -Force
        Write-Host "Desplegados shaders DXBC compilados: $BuiltDxbc"
    }
}
if (-not $StagedExe) {
    $StagedExe = Join-Path $AppStageDir "ngx_dlss_demo_diagnostics.exe"
    if (-not (Test-Path -LiteralPath $StagedExe -PathType Leaf)) {
        $StagedExe = Join-Path $AppStageDir "ngx_dlss_demo.exe"
    }
    Write-Warning "No hay build CMake del demo en $DemoBuildDir; usando binario commiteado $StagedExe"
}

if ($StageOverlay) {
    $overlayRoot = (Resolve-Path -LiteralPath $StageOverlay).Path.TrimEnd("\")
    $overlayFiles = @(Get-ChildItem -LiteralPath $overlayRoot -Recurse -File)
    if ($overlayFiles.Count -eq 0) { throw "StageOverlay folder is empty: $overlayRoot" }
    foreach ($f in $overlayFiles) {
        $rel = $f.FullName.Substring($overlayRoot.Length + 1)
        $dest = Join-Path $AppStageDir $rel
        $destDir = Split-Path -Parent $dest
        if (-not (Test-Path -LiteralPath $destDir -PathType Container)) { New-Item -ItemType Directory -Force -Path $destDir | Out-Null }
        Copy-StageFile -Source $f.FullName -Destination $dest -AllowLink:($f.Extension -eq ".dll")   # removes the destination first: never writes through a hard link
        $version = [string]$f.VersionInfo.FileVersion
        if (-not $version) { $version = 'none' }
        Write-RunLine "STAGE_OVERLAY file=$rel version=$($version.Replace(' ', '')) sha256=$((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash) bytes=$($f.Length) source=$($f.FullName)"
    }
}

$StageLogical = (Get-ChildItem -LiteralPath $AppStageDir -Recurse -File | Measure-Object Length -Sum).Sum
if ($DiagnosticHideDlss) { Write-RunLine "DIAGNOSTIC_HIDE_DLSS forwarded to V3 (OPTISCALER_DEMO_HIDE_DLSS=1)" }
Write-RunLine ("STAGING_SIZE logical_mb={0:N1} linked_mb={1:N1} ({2} files) copied_mb={3:N1} ({4} files)" -f ($StageLogical / 1MB), ($script:StageLinkedBytes / 1MB), $script:StageLinkedCount, ($script:StageCopiedBytes / 1MB), $script:StageCopiedCount)

# --- 4. EJECUCION DE DX11-DIAGNOSTIC-harness-V3.PS1 ---
Write-Host "=== [4/4] EJECUTANDO DX11-DIAGNOSTIC-HARNESS ===" -ForegroundColor Cyan
$ArgumentList = @(
    "-NoProfile", "-NonInteractive", "-InputFormat", "None", "-ExecutionPolicy", "Bypass",
    "-File", "`"$ExistingHarness`"",
    "-Executable", "`"$StagedExe`"",
    "-MediaPath", "`"$(Join-Path $DemoRepo 'media')`"",
    "-OutputPath", "`"$ResultsDir`"",
    "-SecondsPerCase", $SecondsPerCase,
    "-ShaderPath", "`"$DxbcStage`""
)
$extraTokens = @()
if ($HarnessArgs) {
    $extraTokens = @($HarnessArgs.Split(" ", [System.StringSplitOptions]::RemoveEmptyEntries))
}
foreach ($forwarded in @(@{ Switch = $ContinueOnError; Token = '-ContinueOnError' }, @{ Switch = $FastExit; Token = '-FastExit' }, @{ Switch = $DiagnosticHideDlss; Token = '-DiagnosticHideDlss' })) {
    if ($forwarded.Switch -and ($extraTokens -notcontains $forwarded.Token)) { $extraTokens += $forwarded.Token }
}
$ArgumentList += $extraTokens

$harnessWatch = [System.Diagnostics.Stopwatch]::StartNew()
$HarnessStdout = Join-Path $RunRoot "harness-stdout.log"
$HarnessStderr = Join-Path $RunRoot "harness-stderr.log"
# stdin cerrado: archivo vacio como entrada redirigida (EOF inmediato). Sin -Wait: vigilante con limite.
$HarnessStdin = Join-Path $RunRoot "harness-stdin-empty.txt"
New-Item -ItemType File -Force -Path $HarnessStdin | Out-Null
$LimitMs = if ($TimeoutSeconds -gt 0) { [int64]$TimeoutSeconds * 1000 } else { [int64]$TimeoutMinutes * 60 * 1000 }
if ($LimitMs -gt [int]::MaxValue) { $LimitMs = [int]::MaxValue }
$proc = Start-Process -FilePath "powershell.exe" -ArgumentList $ArgumentList -PassThru -NoNewWindow `
    -RedirectStandardInput $HarnessStdin -RedirectStandardOutput $HarnessStdout -RedirectStandardError $HarnessStderr
$null = $proc.Handle   # cachea el handle para que ExitCode sea legible tras WaitForExit
$timedOut = -not $proc.WaitForExit([int]$LimitMs)
if ($timedOut) {
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $HangFile = Join-Path $RunRoot "harness-hang-$stamp.txt"
    $ResultsPhase = Join-Path $ResultsDir "harness-phase.log"
    # Arbol de procesos del hijo (solo descendientes por ParentProcessId, mas el propio hijo).
    $all = @(Get-CimInstance -ClassName Win32_Process)
    $treeIds = New-Object System.Collections.Generic.List[int]
    $treeIds.Add([int]$proc.Id)
    for ($i = 0; $i -lt $treeIds.Count; $i++) {
        foreach ($c in $all) { if ($c.ParentProcessId -eq $treeIds[$i] -and -not $treeIds.Contains([int]$c.ProcessId)) { $treeIds.Add([int]$c.ProcessId) } }
    }
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("HARNESS_HANG timestamp=$stamp limit_ms=$LimitMs child_pid=$($proc.Id) elapsed_s=$([math]::Round($harnessWatch.Elapsed.TotalSeconds, 1))")
    $lines.Add("FREE_MEMORY_MB=$([math]::Round((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1024))")
    $lines.Add("--- PROCESS TREE (pid ppid name cpu_s start cmdline) ---")
    foreach ($id in $treeIds) {
        $w = $all | Where-Object { $_.ProcessId -eq $id } | Select-Object -First 1
        $gp = Get-Process -Id $id -ErrorAction SilentlyContinue
        $cpu = if ($gp -and $null -ne $gp.CPU) { [math]::Round($gp.CPU, 2) } else { "n/a" }
        $st = if ($gp) { try { $gp.StartTime.ToString("o") } catch { "n/a" } } else { "n/a" }
        if ($w) { $lines.Add("$($w.ProcessId) $($w.ParentProcessId) $($w.Name) cpu=$cpu start=$st cmd=$($w.CommandLine)") }
    }
    $lines.Add("--- FILE SIZES ---")
    foreach ($p in @($HarnessStdout, $HarnessStderr, $ResultsPhase)) {
        $sz = if (Test-Path -LiteralPath $p -PathType Leaf) { (Get-Item -LiteralPath $p).Length } else { "missing" }
        $lines.Add("$p bytes=$sz")
    }
    $lines.Add("--- harness-phase.log (full) ---")
    if (Test-Path -LiteralPath $ResultsPhase -PathType Leaf) { foreach ($l in (Get-Content -LiteralPath $ResultsPhase)) { $lines.Add($l) } }
    else { $lines.Add("(harness-phase.log not present: V3 never reached its first executable line)") }
    Set-Content -LiteralPath $HangFile -Value $lines -Encoding ASCII
    # Matar SOLO el arbol del hijo (descendientes primero).
    for ($i = $treeIds.Count - 1; $i -ge 0; $i--) { Stop-Process -Id $treeIds[$i] -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Milliseconds 500
    Write-RunLine "HARNESS_TIMEOUT limit_ms=$LimitMs dump=$HangFile"
}
$harnessWatch.Stop()
$HarnessExit = if ($timedOut) { 124 } else { $proc.ExitCode }
# Salida integra del harness (sin truncar), preservada como evidencia en $RunRoot
foreach ($stream in @($HarnessStdout, $HarnessStderr)) {
    if (Test-Path -LiteralPath $stream -PathType Leaf) {
        Write-Host "--- $stream ---"
        Get-Content -LiteralPath $stream | ForEach-Object { Write-Host $_ }
    }
}
Write-RunLine "HARNESS_ELAPSED_SECONDS=$([math]::Round($harnessWatch.Elapsed.TotalSeconds, 1))"

Write-Host "`n=== EVIDENCIA COMPLETA PRESERVADA EN: $ResultsDir ===" -ForegroundColor Green
Write-RunLine "ExitCode: $HarnessExit"
Write-RunLine "UNIFIED_END timestamp=$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss.fff')"
Get-ChildItem -Path $ResultsDir -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object {
    Write-Host "ARCHIVO: $($_.FullName) ($($_.Length) bytes)"
}

# Disk space: link the identical logs of app\ and results\ and compress them (contents unchanged). Never changes the exit code.
try {
    $Optimizer = Join-Path $OptiRepo ".claude\skills\stage-harness\scripts\optimize_runs.py"
    & python -I -X utf8 $Optimizer finish --root (Split-Path -Parent $RunRoot) --runs (Split-Path -Leaf $RunRoot) --bin $SourceBinFull | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { Write-Warning "optimize_runs.py finish: exit $LASTEXITCODE" }
} catch { Write-Warning "optimize_runs.py finish: $_" }

# Picture album harness-runs\_imagenes: hard links to this run's pictures (user's request, 2026-12-25). Never changes the exit code.
try {
    $Album = Join-Path $OptiRepo ".claude\skills\stage-harness\scripts\link_images.py"
    & python -I -X utf8 $Album --root (Split-Path -Parent $RunRoot) --runs (Split-Path -Leaf $RunRoot) | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { Write-Warning "link_images.py: exit $LASTEXITCODE" }
} catch { Write-Warning "link_images.py: $_" }

exit $HarnessExit