param(
    [ValidateSet('looks', 'machines', 'rates', 'slow', 'costs', 'roads', 'rails', 'fork', 'station', 'signals', 'forksignals', 'play', 'first', 'ways', 'reload', 'bundle', 'nomod', 'mine', 'chain', 'reuse', 'pipe', 'dock', 'wire', 'facades', 'drive', 'yard', 'crossing', 'power', 'store', 'inside')]
    [string]$Scenario = 'looks',
    [int]$TimeoutMinutes = 35,
    [switch]$SkipBuild,
    [switch]$ParkShippedMod,
    [switch]$NoGpu,
    [string]$Photos = ''
)

$ErrorActionPreference = 'Stop'

function Get-LocalPath([string]$Key, [string]$Example) {
    $value = & git -C $PSScriptRoot config --get $Key
    if (-not $value) { throw "$Key is not set. Run: git config $Key $Example" }
    if (-not (Test-Path -LiteralPath $value)) { throw "$Key points to a missing path: $value" }
    (Resolve-Path -LiteralPath $value).Path
}

function Get-Game { @(Get-Process | Where-Object { $_.ProcessName -like 'FactoryGame*' }) }

function Get-CrashReporter { @(Get-Process | Where-Object { $_.ProcessName -like 'CrashReportClient*' -and $_.Path -like "$game\*" }) }

function Get-SaveHashes {
    Get-ChildItem -LiteralPath $saves -Recurse -File -Filter '*.sav' | Where-Object { $_.Name -notlike "$session*" } |
        Sort-Object FullName | ForEach-Object { "$((Get-FileHash -LiteralPath $_.FullName).Hash) $($_.FullName)" }
}

$session = 'fa_autotest'
$Out = Join-Path (Split-Path -Parent $PSScriptRoot) "build\game\$Scenario"
$game = Get-LocalPath 'satisfactory.game' 'D:/SteamLibrary/steamapps/common/Satisfactory'
$backups = Get-LocalPath 'satisfactory.backups' 'D:/Modding/save-backup'
$project = Get-LocalPath 'satisfactory.project' 'D:/path/to/SatisfactoryModLoader/FactoryGame.uproject'
$saved = Join-Path $env:LOCALAPPDATA 'FactoryGame\Saved'
$saves = Join-Path $saved 'SaveGames'
$results = Join-Path $saved 'FactoryArchitectCheck'
$installed = Join-Path $game 'FactoryGame\Mods\FactoryArchitectCheck'
$shipped = Join-Path $game 'FactoryGame\Mods\FactoryArchitect'
$log = Join-Path $saved 'Logs\FactoryGame.log'
$archive = Join-Path (Split-Path -Parent $project) 'Saved\ArchivedPlugins\FactoryArchitectCheck\FactoryArchitectCheck-Windows.zip'

if (Get-Game) { throw 'The game is running. Close it first.' }
if ($Scenario -eq 'nomod' -and -not $ParkShippedMod) { throw 'nomod moves the shipped mod out of the game folder. Ask the owner, then pass -ParkShippedMod.' }
if (-not (Get-Process steam -ErrorAction SilentlyContinue)) { throw 'Steam is not running.' }
if (-not $SkipBuild) {
    & "$PSScriptRoot\build-mod.ps1" -Mod FactoryArchitectCheck -Package
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    if (Get-Game) { throw 'The game was started during the build. Close it first.' }
}

$backup = Join-Path $backups (Get-Date -Format 'yyyyMMdd-HHmmss')
New-Item -ItemType Directory -Path $backup | Out-Null
Copy-Item -LiteralPath $saves -Destination $backup -Recurse
Write-Output "saves backed up to $backup"
$before = Get-SaveHashes
$parked = Join-Path $backup 'FactoryArchitect'
$reporters = @(Get-CrashReporter | ForEach-Object { $_.Id })

$code = 1
$savesKept = $false
try {
    foreach ($old in $installed, $results) { if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Recurse -Force } }
    Expand-Archive -LiteralPath $archive -DestinationPath $installed

    # 스팀을 거치지 않고 켜면 게임이 자기 번호를 환경변수에서 읽는다.
    $env:SteamAppId = '526870'
    $env:SteamGameId = '526870'
    $maps = '/Script/EngineSettings.GameMapsSettings'
    # -Multiprocess 는 게임이 사용자 설정을 저장하지 않게 한다.
    $display = if ($NoGpu) { '-nullrhi' } else { '-windowed' }
    $heartbeat = Join-Path $results 'heartbeat.txt'
    # 메뉴를 건너뛰고 새 세션을 연다. 세션 이름이 자동 저장의 파일 이름이 된다.
    # first 는 새로 시작한 플레이어와 같게 허브의 첫 단계도 끝내지 않는다.
    $onboarding = if ($Scenario -eq 'first') { '' } else { '?skipOnboarding' }
    $runs = @(, @($Scenario, "$onboarding`?sessionName=$session"))
    if ($Scenario -eq 'nomod') { $runs += @('', "?loadgame=${session}_reload"), @('nomod-reloaded', '') }
    if ($Scenario -eq 'mine') { $runs += , @('mine-reloaded', "?loadgame=${session}_reload") }
    if ($Scenario -eq 'pipe') { $runs += , @('pipe-reloaded', "?loadgame=${session}_reload") }
    if ($Scenario -eq 'bundle') { $runs += , @('bundle-reloaded', "?loadgame=${session}_reload") }
    if ($Scenario -eq 'reload') { $runs += , @('reloaded', "?loadgame=${session}_reload") }
    foreach ($run in $runs) {
        if ($run[0] -ne $Scenario -and -not (Get-ChildItem -LiteralPath $saves -Recurse -File -Filter "${session}_reload.sav")) { Write-Output 'FAIL nothing was saved'; break }
        if (Test-Path -LiteralPath $heartbeat) { Remove-Item -LiteralPath $heartbeat }
        $bare = -not $run[0]
        if ($bare) {
            Remove-Item -LiteralPath $installed -Recurse -Force
            if (Test-Path -LiteralPath $shipped) { Write-Output "the mod is parked at $parked"; Move-Item -LiteralPath $shipped -Destination $parked }
        }
        if ($run[0] -eq 'nomod-reloaded') {
            Expand-Archive -LiteralPath $archive -DestinationPath $installed
            $run[1] = "?loadgame=$($autosave.BaseName)"
        }
        $first = "-ini:Engine:[$maps]:GameDefaultMap=/Game/FactoryGame/Map/GameLevel01/Persistent_Level.Persistent_Level,[$maps]:LocalMapOptions=$($run[1])"
        # 값이 비면 게임이 다음 옵션을 값으로 읽는다.
        $chosen = @(if ($Photos) { "-ArchitectPhotos=$Photos" })
        Start-Process (Join-Path $game 'FactoryGameSteam.exe') (@('-NO_EOS_OVERLAY', '-Multiprocess', '-nosound', $display, '-ResX=1280', '-ResY=720', '-WinX=0', '-WinY=0', "-ArchitectCheck=$($run[0])", $first) + $chosen)
        $started = Get-Date
        while ($true) {
            Start-Sleep -Seconds 2
            $elapsed = ((Get-Date) - $started).TotalSeconds
            if (-not (Get-Game)) { if ($elapsed -gt 15) { break } else { continue } }
            if ($bare) {
                # 게임이 스스로 저장할 때까지 둔다. 아직 쓰는 중일 수 있어 잠시 더 기다린다.
                $autosave = Get-ChildItem -LiteralPath $saves -Recurse -File -Filter "${session}_autosave*.sav" | Where-Object { $_.LastWriteTime -gt $started } | Sort-Object LastWriteTime | Select-Object -Last 1
                if ($autosave -and ((Get-Date) - $autosave.LastWriteTime).TotalSeconds -gt 10) { break }
                if ($elapsed -gt 900) { Write-Output 'the game without mods saved nothing'; break }
                continue
            }
            $alive = if (Test-Path -LiteralPath $heartbeat) { (Get-Item -LiteralPath $heartbeat).LastWriteTime } else { $started.AddSeconds(60) }
            if (((Get-Date) - $alive).TotalSeconds -gt 60) { Write-Output "stalled after $([int]$elapsed) s"; break }
            if ($elapsed -gt $TimeoutMinutes * 60) { Write-Output "timed out after $TimeoutMinutes minutes"; break }
        }
        if ($bare) {
            Get-Game | Stop-Process -Force -ErrorAction SilentlyContinue
            Start-Sleep -Seconds 3
            if ((Get-Item -LiteralPath $log).LastWriteTime -lt $started) { Write-Output 'FAIL the game wrote no log'; break }
            $traces = @(Select-String -LiteralPath $log -Pattern '^\[.*LogFactoryArchitect|Mounting .*plugin FactoryArchitect').Count
            Write-Output "without mods for $([int]$elapsed) s, $traces lines from our mods, saved $($autosave.Name)"
            if (-not $autosave -or $traces) { Write-Output 'FAIL the game did not run without our mods'; break }
            continue
        }
        # 저장만 하고 끝나면 통과로 세지 않는다.
        if ($run[0] -eq $Scenario -and $runs.Count -gt 1) { Add-Content -LiteralPath (Join-Path $results 'result.txt') -Value 'waiting for the second start' -Encoding UTF8 }
        if (Get-Game) { break }
    }
}
finally {
    # 시작할 때 게임이 꺼져 있었으므로 남아 있는 것은 이 스크립트가 켠 것이다.
    Get-Game | Stop-Process -Force -ErrorAction SilentlyContinue
    # 화면 없는 시험에서 게임이 죽으면 오류 보고 프로그램이 창 없이 남아 사람이 닫을 수 없다.
    $left = @(Get-CrashReporter | Where-Object { $reporters -notcontains $_.Id })
    if ($left) { Write-Output "the game crashed. Stopping $($left.Count) crash reporter(s)"; $left | Stop-Process -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Seconds 2
    if (Test-Path -LiteralPath $installed) { Remove-Item -LiteralPath $installed -Recurse -Force }
    if (Test-Path -LiteralPath $parked) { Move-Item -LiteralPath $parked -Destination $shipped; Write-Output 'the mod is back' }
    # 게임이 꺼진 직후에는 다른 프로그램이 세이브를 읽고 있을 수 있다.
    for ($try = 0; $try -lt 15; $try++) {
        $mine = @(Get-ChildItem -LiteralPath $saves -Recurse -File -Filter "$session*.sav")
        if (-not $mine) { break }
        $mine | Remove-Item -Force -ErrorAction SilentlyContinue
        if ($mine | Where-Object { Test-Path -LiteralPath $_.FullName }) { Start-Sleep -Seconds 2 }
    }
    Get-ChildItem -LiteralPath $saves -Recurse -File -Filter "$session*.sav" | ForEach-Object { Write-Output "left behind: $($_.Name)" }
    if (Test-Path -LiteralPath $results) {
        if (Test-Path -LiteralPath $Out) { Remove-Item -LiteralPath $Out -Recurse -Force }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
        Move-Item -LiteralPath $results -Destination $Out
    }
    $savesKept = -not (Compare-Object @($before) @(Get-SaveHashes))
    if ($savesKept) { Write-Output 'saves unchanged' } else { Write-Output "FAIL saves changed. Restore from $backup" }
}

$report = Join-Path $Out 'result.txt'
if (Test-Path -LiteralPath $report) {
    Get-Content -LiteralPath $report -Encoding UTF8
    if ($savesKept -and (Get-Content -LiteralPath $report -Tail 1) -eq 'finished failures=0') { $code = 0 }
}
else { Write-Output 'no result. See FactoryGame.log' }
exit $code
