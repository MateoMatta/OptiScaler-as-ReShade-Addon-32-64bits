# Builds the fixed ReShade 6.8.0 (64-bit, full add-on support). Run it from any folder:
#   powershell -NoProfile -ExecutionPolicy Bypass -File compilar.ps1 -Destino C:\ruta\reshade-fork
# Needs git, Python 3 and Visual Studio 2017 or newer (or Build Tools) with C++. It writes only inside -Destino.
param([Parameter(Mandatory = $true)][string]$Destino)
$ErrorActionPreference = 'Stop'
function Invoke-Checked([string]$What, [scriptblock]$Block) { & $Block; if ($LASTEXITCODE -ne 0) { throw "$What failed ($LASTEXITCODE)" } }
if (Test-Path -LiteralPath $Destino) { throw "Destino already exists: $Destino" }
$patch = Join-Path $PSScriptRoot 'reshade-6.8.0-descriptor-heap.patch'
Invoke-Checked 'clone' { git -c advice.detachedHead=false clone -q --recurse-submodules --shallow-submodules --branch v6.8.0 -c core.autocrlf=false https://github.com/crosire/reshade $Destino }
Invoke-Checked 'patch' { git -C $Destino apply $patch }
# The glad dependency generates code with Python and needs Jinja2: a private environment keeps the user's Python untouched.
$venv = Join-Path $Destino '.venv-build'
Invoke-Checked 'venv' { python -m venv $venv }
Invoke-Checked 'pip' { & "$venv\Scripts\python.exe" -m pip install -q 'Jinja2>=2.7,<4.0' }
$env:PATH = "$venv\Scripts;$env:PATH"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -products * -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found' }
Push-Location $Destino
try { Invoke-Checked 'build' { & $msbuild ReShade.sln /t:ReShade /p:Configuration=Release '/p:Platform=64-bit' /m:4 /nr:false /nologo /v:m } }
finally { Pop-Location }
Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $Destino 'bin\x64\Release\ReShade64.dll') | Format-List Path, Hash
