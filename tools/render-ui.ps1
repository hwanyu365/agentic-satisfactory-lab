param(
    [string]$Out = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\ui'),
    # 이름에 이 글자가 든 화면만 그린다. 쉼표로 여럿을 적는다.
    [string]$Only = '',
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
$names = if ($Only) { @("-Only=$Only") } else { @() }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
& (Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') $project '-run=FactoryArchitectPreview.RenderScreens' "-Out=$Out" @names -AllowCommandletRendering $renderer -unattended -nosplash -nosound -stdout -FullStdOutLogOutput
exit $LASTEXITCODE
