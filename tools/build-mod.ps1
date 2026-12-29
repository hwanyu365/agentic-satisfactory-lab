param(
    [string]$Mod = 'FactoryArchitect',
    [switch]$Package
)

$ErrorActionPreference = 'Stop'

# 엔진 위치는 PC 마다 다르다 → 모든 워크트리가 공유하는 로컬 git 설정에서 읽는다.
function Get-LocalPath([string]$Key, [string]$Example) {
    $value = & git -C $PSScriptRoot config --get $Key
    if (-not $value) { throw "$Key is not set. Run: git config $Key $Example" }
    if (-not (Test-Path -LiteralPath $value)) { throw "$Key points to a missing path: $value" }
    (Resolve-Path -LiteralPath $value).Path
}

$engine = Get-LocalPath 'satisfactory.engine' 'D:/path/to/UnrealEngine-CSS'
$project = Get-LocalPath 'satisfactory.project' 'D:/path/to/SatisfactoryModLoader/FactoryGame.uproject'
$mods = Join-Path (Split-Path -Parent $project) 'Mods'

function Set-ModLink([string]$Name) {
    $source = Join-Path (Split-Path -Parent $PSScriptRoot) "mod\$Name"
    if (-not (Test-Path -LiteralPath (Join-Path $source "$Name.uplugin"))) { throw "Mod not found: $source" }

    $link = Join-Path $mods $Name
    $existing = Get-Item -LiteralPath $link -Force -ErrorAction SilentlyContinue
    if ($existing -and $existing.LinkType -ne 'Junction') { throw "Not a junction, left untouched: $link" }
    if (-not $existing -or $existing.Target -ne $source) {
        # 연결만 지운다. Remove-Item -Recurse 는 연결된 원본까지 지울 수 있다.
        if ($existing) { [IO.Directory]::Delete($link, $false) }
        New-Item -ItemType Junction -Path $link -Target $source | Out-Null
        # 언리얼 빌드는 연결된 폴더가 바뀐 것을 모르고 여기 남은 이전 파일 목록을 다시 쓴다.
        $stale = Join-Path $source 'Intermediate'
        if (Test-Path -LiteralPath $stale) { Remove-Item -LiteralPath $stale -Recurse -Force }
    }
    Write-Output "$link -> $source"
}

Set-ModLink $Mod
# 시험 모드는 배포용 모드의 소스를 함께 컴파일한다.
if ($Mod -eq 'FactoryArchitectCheck') { Set-ModLink 'FactoryArchitect' }
& "$PSScriptRoot\copy-play-sources.ps1"
# 언리얼 빌드는 연결된 모드를 모두 컴파일한다 → 다른 워크트리를 가리키는 연결이 섞이면 서로 맞지 않는 소스로 실패한다.
foreach ($other in Get-ChildItem -LiteralPath (Join-Path (Split-Path -Parent $PSScriptRoot) 'mod') -Directory) {
    $existing = Get-Item -LiteralPath (Join-Path $mods $other.Name) -Force -ErrorAction SilentlyContinue
    if ($existing -and $existing.LinkType -eq 'Junction') { Set-ModLink $other.Name }
}

$batch = Join-Path $engine 'Engine\Build\BatchFiles'
& "$batch\Build.bat" FactoryEditor Win64 Development "-project=$project" -waitmutex
if ($LASTEXITCODE -ne 0 -or -not $Package) { exit $LASTEXITCODE }
# 패키징은 에디터로 모드를 불러온다 → 에디터 빌드가 먼저 있어야 한다.
# 시험은 Steam 판 게임만 켠다. 대상을 주지 않으면 상점 두 곳의 모드를 모두 컴파일한다.
$targets = if ($Mod -eq 'FactoryArchitectCheck') { @('-target', '-Target=FactoryGameSteam') } else { @() }
& "$batch\RunUAT.bat" "-ScriptsForProject=$project" PackagePlugin "-project=$project" "-DLCName=$Mod" -build -clientconfig=Shipping -serverconfig=Shipping -platform=Win64 -nocompileeditor -installed -utf8output @targets
exit $LASTEXITCODE
