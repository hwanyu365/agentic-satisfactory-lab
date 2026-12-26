param(
    [string]$Out = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\ui'),
    [switch]$NoGpu
)

$ErrorActionPreference = 'Stop'

& "$PSScriptRoot\build-mod.ps1" -Mod FactoryArchitect
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$PSScriptRoot\build-mod.ps1" -Mod FactoryArchitectPreview
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$engine = & git -C $PSScriptRoot config --get satisfactory.engine
$project = & git -C $PSScriptRoot config --get satisfactory.project
$renderer = if ($NoGpu) { '-warp' } else { '-d3d12' }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
& (Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') $project '-run=FactoryArchitectPreview.RenderScreens' "-Out=$Out" -AllowCommandletRendering $renderer -unattended -nosplash -nosound -stdout -FullStdOutLogOutput
exit $LASTEXITCODE
