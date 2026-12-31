# 배포용 모드의 조작 코드를 시험 모드 안에 다른 클래스 이름으로 옮긴다 → 두 모드에 같은 이름의 UCLASS 를 둘 수 없다.
$ErrorActionPreference = 'Stop'

$root = Join-Path (Split-Path -Parent $PSScriptRoot) 'mod'
$from = Join-Path $root 'FactoryArchitect\Source\FactoryArchitect\Game'
$to = Join-Path $root 'FactoryArchitectCheck\Source\FactoryArchitectCheck\Play'

# 하나라도 맞지 않으면 시험이 소유자의 설정을 건드리거나 조작을 넣지 못한다.
$required = @{
    'ArchitectActor.h'   = @(, @('private:', 'public:'))
    'ArchitectActor.cpp' = @(
        @('TEXT("FactoryArchitect/LastChoice.txt")', 'TEXT("FactoryArchitectCheck/LastChoice.txt")'),
        @('return SNew(SArchitectMenu, Theme.ToSharedRef(), MenuState(), Actions);', 'PlayInput::Actions() = Actions; return SNew(SArchitectMenu, Theme.ToSharedRef(), MenuState(), Actions);'),
        @('if (!LayoutMatches())', 'if (PlayInput::OtherGameVersion() || !LayoutMatches())'),
        @('FSlateApplication::Get().GetModifierKeys()', 'PlayInput::Keys()'),
        @('FSlateApplication::Get().RegisterInputPreProcessor(Input);', ''),
        @('= Build(*GetWorld(), Game, ', '= PlayInput::Build(*GetWorld(), Game, ')
    )
    'ArchitectRoad.cpp'  = @(
        @('= Build(*GetWorld(), Game, ', '= PlayInput::Build(*GetWorld(), Game, '),
        @('JoinFork(*GetWorld(), *RoadFork, Outcome)', 'PlayInput::JoinFork(*GetWorld(), *RoadFork, Outcome)')
    )
    'ArchitectMine.cpp'  = @(, @('= LinkMine(*GetWorld(), Game, ', '= PlayInput::LinkMine(*GetWorld(), Game, '))
    'ArchitectPipe.cpp'  = @(, @('= LinkPipe(*GetWorld(), Game, ', '= PlayInput::LinkPipe(*GetWorld(), Game, '))
    'ArchitectWire.cpp'  = @(, @('= LinkWire(*GetWorld(), Game, ', '= PlayInput::LinkWire(*GetWorld(), Game, '))
    'ArchitectPlan.cpp'  = @(, @('TEXT("FactoryArchitect/Plans")', 'TEXT("FactoryArchitectCheck/Plans")'))
    'ArchitectDock.cpp'  = @(, @('= Build(*GetWorld(), Game, ', '= PlayInput::Build(*GetWorld(), Game, '))
}

New-Item -ItemType Directory -Force -Path $to | Out-Null
foreach ($name in 'ArchitectActor.h', 'ArchitectActor.cpp', 'ArchitectRoad.cpp', 'ArchitectDock.cpp', 'ArchitectMine.cpp', 'ArchitectPipe.cpp', 'ArchitectWire.cpp', 'ArchitectPlan.cpp') {
    $text = [IO.File]::ReadAllText((Join-Path $from $name))
    foreach ($pair in $required[$name]) {
        if (-not $pair) { continue }
        if (-not $text.Contains($pair[0])) { throw "$name does not contain: $($pair[0])" }
        $text = $text.Replace($pair[0], $pair[1])
    }
    $text = $text.Replace('AArchitectActor', 'APlayActor').Replace('"ArchitectActor.', '"PlayActor.').Replace('"../', '"')
    foreach ($header in 'RailFork.h', 'FactorySpawner.h', 'MineFinder.h', 'PipeFinder.h', 'WholeDismantle.h', 'WireFinder.h') { $text = $text.Replace("`"$header`"", "`"Game/$header`"") }
    if ($name -eq 'ArchitectActor.h') { $text = $text.Replace('#include "CoreMinimal.h"', "#include `"Buildables/FGBuildable.h`"`r`n#include `"CoreMinimal.h`"") }
    if ($name -like '*.cpp') { $text = $text.Replace('#include "PlayActor.h"', "#include `"PlayActor.h`"`r`n#include `"../PlayInput.h`"") }
    $path = Join-Path $to $name.Replace('ArchitectActor', 'PlayActor')
    # 같은 내용을 다시 쓰면 매번 새로 컴파일한다.
    if (-not (Test-Path -LiteralPath $path) -or [IO.File]::ReadAllText($path) -cne $text) { [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($true))) }
}
