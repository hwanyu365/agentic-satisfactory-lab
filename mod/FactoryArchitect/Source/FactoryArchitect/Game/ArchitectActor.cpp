#include "ArchitectActor.h"

#include "AbstractInstanceManager.h"
#include "Buildables/FGBuildable.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGLightweightBuildableSubsystem.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace
{
constexpr double SiteTile = TileMeters * 100.0;
constexpr double AimRange = 10000.0;
constexpr double GroundSearch = 3000.0;
constexpr double FloorClearance = 40.0;
constexpr double MachineClearance = 10.0;
constexpr double FloorThickness = 100.0;
constexpr double DoorDistance = 200.0;
constexpr double PillarHeight = PillarMeters * 100.0;
constexpr double PillarInset = 200.0;
constexpr int32 PillarTiles = 2;
constexpr double SettleSeconds = 4.0;
constexpr double FloorScanMargin = 2000.0;
constexpr double FloorScanSeconds = 0.5;
// 맞닿은 건물의 벽은 경계에서 0.25 m 까지 넘어온다.
constexpr double EdgeInset = 30.0;
constexpr double BeltReach = 200.0;
constexpr double OpeningHeight = 330.0;
constexpr double SmallestRate = 0.001;
constexpr double ShortageCheckSeconds = 0.5;
const FKey OpenKey = EKeys::F7;

class FArchitectInput : public IInputProcessor
{
public:
	explicit FArchitectInput(AArchitectActor* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override { return Owner.IsValid() && Owner->HandleKey(Event.GetKey(), Event.IsRepeat()); }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override { return Owner.IsValid() && Owner->HandleMouse(Event.GetEffectingButton()); }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent& Event) override { return Owner.IsValid() && Owner->HandleMouse(Event.GetEffectingButton()); }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& Event, const FPointerEvent*) override { return Owner.IsValid() && Owner->HandleWheel(Event.GetWheelDelta()); }

private:
	TWeakObjectPtr<AArchitectActor> Owner;
};

const TCHAR* NameOf(Product Item)
{
	return Item == Product::IronPlate ? TEXT("철판") : Item == Product::IronRod ? TEXT("철 막대") : TEXT("나사");
}

bool IsBuilding(const AActor* Actor)
{
	return Actor != nullptr && (Actor->IsA<AFGBuildable>() || Actor->IsA<AAbstractInstanceManager>() || Actor->IsA<AFGLightweightBuildableSubsystem>());
}

std::vector<ItemAmount> PlentyOf(const FGameParts& Game)
{
	std::vector<ItemAmount> Items;
	for (int32 Index = 0; Index < Game.Items.Num(); ++Index)
	{
		Items.push_back({static_cast<ItemId>(Index), MAX_int32 / 2});
	}
	return Items;
}

bool HasFloor(const Plan& Chosen)
{
	return std::any_of(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& Item) { return Item.Kind == Part::Floor; });
}

double HeightOf(const Plan& Chosen) { return HasFloor(Chosen) ? Chosen.HeightMeters * 100.0 : SiteTile / 2.0; }

int32 AmountIn(const std::vector<ItemAmount>& Items, ItemId Id)
{
	int32 Amount = 0;
	for (const ItemAmount& Item : Items)
	{
		Amount += Item.Item == Id ? Item.Amount : 0;
	}
	return Amount;
}

}

Request AArchitectActor::Request{Product::IronPlate, 40.0, true};

AArchitectActor::AArchitectActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Lines = CreateDefaultSubobject<ULineBatchComponent>(TEXT("Lines"));
	SetRootComponent(Lines);
}

void AArchitectActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !FSlateApplication::IsInitialized())
	{
		return;
	}
	Input = MakeShared<FArchitectInput>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Input);
}

void AArchitectActor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Mode == EMode::Menu)
	{
		CloseMenu();
	}
	if (Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	}
	Input.Reset();
	if (Overlay.IsValid() && GetWorld()->GetGameViewport() != nullptr)
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::EndPlay(Reason);
}

APlayerController* AArchitectActor::GetController() const { return GetWorld()->GetFirstPlayerController(); }

AFGCharacterPlayer* AArchitectActor::GetCharacter() const
{
	const APlayerController* Controller = GetController();
	return Controller != nullptr ? Cast<AFGCharacterPlayer>(Controller->GetPawn()) : nullptr;
}

void AArchitectActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* Controller = GetController();
	if (!Input.IsValid() || Controller == nullptr || !Controller->IsLocalController())
	{
		return;
	}
	if (!Overlay.IsValid() && GetWorld()->GetGameViewport() != nullptr)
	{
		Overlay = MakeOverlay();
		GetWorld()->GetGameViewport()->AddViewportWidgetContent(Overlay.ToSharedRef(), 50);
	}
	if (Mode == EMode::Idle && Controller->WasInputKeyJustPressed(OpenKey) && !Controller->bShowMouseCursor)
	{
		OpenMenu();
	}
	if (Mode == EMode::Preview)
	{
		UpdatePreview();
	}
}

bool AArchitectActor::Prepare()
{
	if (GetNetMode() != NM_Standalone)
	{
		Notice(TEXT("싱글플레이에서만 쓸 수 있습니다."));
		return false;
	}
	if (GetCharacter() == nullptr)
	{
		return false;
	}
	if (!bReady)
	{
		if (!LayoutMatches())
		{
			Notice(TEXT("게임 버전이 이 모드와 맞지 않아 쓸 수 없습니다."));
			return false;
		}
		if (!Game.Load(*GetWorld()))
		{
			Notice(TEXT("게임 부품을 불러오지 못해 쓸 수 없습니다."));
			return false;
		}
		KeepAlive.Reset();
		const auto Keep = [&](UClass* Class) { KeepAlive.AddUnique(Class); };
		for (const FPart& Part : Game.Parts)
		{
			if (Part.IsValid())
			{
				Keep(Part.Recipe);
				Keep(Part.Class);
			}
		}
		for (const TSubclassOf<UFGRecipe>& Recipe : Game.Recipes)
		{
			Keep(Recipe);
		}
		for (const TSubclassOf<UFGItemDescriptor>& Item : Game.Items)
		{
			Keep(Item);
		}
		bReady = true;
	}
	Replan();
	return true;
}

std::vector<ItemAmount> AArchitectActor::Owned() const
{
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || Character->GetInventory() == nullptr)
	{
		return {};
	}
	return Character->GetInventory()->GetNoBuildCost() ? PlentyOf(Game) : Game.Owned(*Character);
}

void AArchitectActor::Replan()
{
	Game.UpdateUnlocks(*GetWorld());
	FactoryArchitect::Request One = Request;
	One.PerMinute = SmallestRate;
	const PlanResult Single = MakePlan(One, Game.Catalog, {});
	if (const Plan* Line = std::get_if<Plan>(&Single))
	{
		LineRate = Line->MaxPerMinute;
	}
	Result = MakePlan(Request, Game.Catalog, Owned());
}

bool AArchitectActor::CanPlace() const { return std::holds_alternative<Plan>(Result); }

void AArchitectActor::OpenMenu()
{
	if (Mode == EMode::Preview)
	{
		StopPreview();
	}
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	APlayerController* Controller = GetController();
	if (Mode == EMode::Menu || Viewport == nullptr || Controller == nullptr || !Prepare())
	{
		return;
	}
	Menu = MakeMenu();
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 100);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Menu);
	Controller->FlushPressedKeys();
	Controller->SetInputMode(InputMode);
	Controller->SetShowMouseCursor(true);
	Mode = EMode::Menu;
}

void AArchitectActor::CloseMenu()
{
	if (Menu.IsValid() && GetWorld()->GetGameViewport() != nullptr)
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	Menu.Reset();
	if (APlayerController* Controller = GetController())
	{
		Controller->SetInputMode(FInputModeGameOnly());
		Controller->SetShowMouseCursor(false);
	}
	Mode = EMode::Idle;
}

void AArchitectActor::StartPreview()
{
	if (!CanPlace())
	{
		return;
	}
	CloseMenu();
	BaseYaw = FMath::GridSnap(GetController()->GetControlRotation().Yaw, 90.0);
	Turns = 0;
	bLocked = false;
	NextFloorScan = 0.0;
	NextShortageCheck = 0.0;
	Mode = EMode::Preview;
}

void AArchitectActor::StopPreview()
{
	Lines->Flush();
	Current = FSiteCheck();
	bAiming = false;
	bLocked = false;
	Mode = EMode::Idle;
}

bool AArchitectActor::HandleKey(const FKey& Key, bool bRepeat)
{
	if (Mode == EMode::Menu && !bRepeat && (Key == EKeys::Escape || Key == OpenKey))
	{
		CloseMenu();
		return true;
	}
	if (Mode != EMode::Preview || GetController()->bShowMouseCursor)
	{
		return false;
	}
	if (Key == EKeys::Up || Key == EKeys::Down)
	{
		NudgeBy(Key == EKeys::Up ? 1.0 : -1.0, 0.0);
		return true;
	}
	if (Key == EKeys::Left || Key == EKeys::Right)
	{
		NudgeBy(0.0, Key == EKeys::Right ? 1.0 : -1.0);
		return true;
	}
	if (Key == EKeys::LeftControl || Key == EKeys::RightControl)
	{
		return true;
	}
	if (Key != EKeys::Escape && Key != OpenKey && Key != EKeys::R && Key != EKeys::H)
	{
		return false;
	}
	if (bRepeat)
	{
		return true;
	}
	if (Key == EKeys::R)
	{
		Turn(1);
	}
	else if (Key == EKeys::H)
	{
		bLocked = !bLocked && Current.bHasSite;
	}
	else
	{
		StopPreview();
	}
	return true;
}

void AArchitectActor::Turn(int32 Quarters)
{
	Turns += Quarters;
	if (!bLocked)
	{
		return;
	}
	FSpot Next = Spot;
	Next.Pose = TurnInPlace(Spot.Pose, Quarters, SizeOfSite());
	MoveTo(Next);
}

void AArchitectActor::NudgeBy(double Forward, double Right)
{
	if (!Current.bHasSite)
	{
		return;
	}
	const double Step = FSlateApplication::Get().GetModifierKeys().IsShiftDown() ? TileMeters : 1.0;
	bLocked = true;
	FSpot Next = Spot;
	Next.Pose = Nudge(Spot.Pose, GetController()->GetControlRotation().Yaw, Forward * Step, Right * Step);
	Next.NearZ = Current.Site.GetLocation().Z;
	MoveTo(Next);
}

bool AArchitectActor::HandleMouse(const FKey& Button)
{
	if (Mode != EMode::Preview || GetController()->bShowMouseCursor)
	{
		return false;
	}
	if (Button == EKeys::LeftMouseButton)
	{
		BuildHere();
		return true;
	}
	if (Button == EKeys::RightMouseButton)
	{
		OpenMenu();
		return true;
	}
	return false;
}

bool AArchitectActor::HandleWheel(float Delta)
{
	if (Mode != EMode::Preview || GetController()->bShowMouseCursor || Delta == 0.0f)
	{
		return false;
	}
	Turn(Delta > 0.0f ? 1 : -1);
	return true;
}

AArchitectActor::ESurface AArchitectActor::Classify(const FHitResult& Hit) const
{
	const AActor* Actor = Hit.GetActor();
	const UPrimitiveComponent* Component = Hit.GetComponent();
	if (IsBuilding(Actor))
	{
		return ESurface::Building;
	}
	const bool bIgnored = (Actor != nullptr && Actor->IsA<APawn>()) || (Component != nullptr && Component->IsA<UInstancedStaticMeshComponent>());
	return bIgnored ? ESurface::Ignored : ESurface::Ground;
}

bool AArchitectActor::TraceSurface(const FVector& Start, const FVector& End, FVector& OutPoint, ESurface& OutSurface) const
{
	constexpr int32 MaxIgnored = 16;
	FCollisionQueryParams Params(FName(TEXT("ArchitectActor")), false, GetCharacter());
	for (int32 Attempt = 0; Attempt < MaxIgnored; ++Attempt)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
		{
			return false;
		}
		OutSurface = Classify(Hit);
		if (OutSurface != ESurface::Ignored)
		{
			OutPoint = Hit.ImpactPoint;
			return true;
		}
		Params.AddIgnoredComponent(Hit.GetComponent());
	}
	return false;
}

bool AArchitectActor::OverlapsBuilding(const FTransform& Site, const FBox& Local) const
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Site.TransformPosition(Local.GetCenter()), Site.GetRotation(), Objects, FCollisionShape::MakeBox(Local.GetExtent() - FVector(EdgeInset)), FCollisionQueryParams(FName(TEXT("ArchitectActor")), false));
	return Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap) {
		return IsBuilding(Overlap.GetActor());
	});
}

AArchitectActor::FSiteCheck AArchitectActor::CheckSite(const FSpot& At)
{
	const Plan& Chosen = std::get<Plan>(Result);
	const double Depth = Chosen.DepthTiles * SiteTile;
	const double Width = Chosen.WidthTiles * SiteTile;
	FSiteCheck Check;
	Check.bHasSite = true;
	Check.Site = FTransform(FRotator(0.0, At.Pose.Yaw, 0.0), FVector(At.Pose.X * 100.0, At.Pose.Y * 100.0, At.NearZ));

	bool bBuildingBelow = false;
	const auto GroundAt = [&](double X, double Y, double& OutZ) {
		const FVector Point = Check.Site.TransformPosition(FVector(X, Y, 0.0));
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!TraceSurface(Point + FVector(0, 0, GroundSearch), Point - FVector(0, 0, GroundSearch), Hit, Surface))
		{
			return false;
		}
		bBuildingBelow |= Surface == ESurface::Building;
		OutZ = Hit.Z;
		return true;
	};

	constexpr double HalfTile = SiteTile / 2.0;
	TArray<FVector2D> Samples;
	const bool bHasPillars = HasFloor(Chosen) && Game.Catalog.Unlocked[static_cast<std::size_t>(Part::Pillar)];
	if (bHasPillars)
	{
		const auto Along = [](double Length) {
			TArray<double> Offsets;
			for (double Offset = PillarInset; Offset < Length - PillarInset; Offset += PillarTiles * SiteTile)
			{
				Offsets.Add(Offset);
			}
			Offsets.Add(Length - PillarInset);
			return Offsets;
		};
		for (const double X : Along(Depth))
		{
			Samples.AddUnique(FVector2D(X, PillarInset));
			Samples.AddUnique(FVector2D(X, Width - PillarInset));
		}
		for (const double Y : Along(Width))
		{
			Samples.AddUnique(FVector2D(PillarInset, Y));
			Samples.AddUnique(FVector2D(Depth - PillarInset, Y));
		}
	}
	const int32 PillarSpots = Samples.Num();
	for (int32 X = 0; X <= Chosen.DepthTiles * 2; ++X)
	{
		for (int32 Y = 0; Y <= Chosen.WidthTiles * 2; ++Y)
		{
			Samples.Add(FVector2D(FMath::Clamp(X * HalfTile, EdgeInset, Depth - EdgeInset), FMath::Clamp(Y * HalfTile, EdgeInset, Width - EdgeInset)));
		}
	}
	TArray<double> Grounds;
	for (const FVector2D& Sample : Samples)
	{
		double Z = 0.0;
		if (!GroundAt(Sample.X, Sample.Y, Z))
		{
			Check.Problem = TEXT("땅을 찾을 수 없습니다.");
			return Check;
		}
		Grounds.Add(Z);
	}
	const double Highest = FMath::Max(Grounds);
	const double Lowest = FMath::Min(Grounds);
	FVector Origin = Check.Site.GetLocation();
	const double Clearance = HasFloor(Chosen) ? FloorClearance : MachineClearance;
	Origin.Z = At.Top.Get(Highest + Clearance);
	Check.Site.SetLocation(Origin);

	const double Allowed = MaxDropMeters(HasFloor(Chosen), bHasPillars) * 100.0;
	const double Underside = bHasPillars ? FMath::Min(0.0, Lowest - Origin.Z) : 0.0;
	if (bBuildingBelow || OverlapsBuilding(Check.Site, FBox(FVector(0.0, 0.0, Underside), FVector(Depth, Width, HeightOf(Chosen)))))
	{
		Check.Problem = TEXT("다른 건물과 겹칩니다.");
	}
	else if (OverlapsBuilding(Check.Site, FBox(FVector(-BeltReach, 0.0, 0.0), FVector(0.0, Width, OpeningHeight))) || OverlapsBuilding(Check.Site, FBox(FVector(Depth, 0.0, 0.0), FVector(Depth + BeltReach, Width, OpeningHeight))))
	{
		Check.Problem = TEXT("앞이나 뒤가 막혀 벨트를 이을 수 없습니다. 옮기거나 방향을 돌려 보세요.");
	}
	else if (Highest > Origin.Z)
	{
		Check.Problem = TEXT("땅이 바닥보다 높습니다.");
	}
	else if (Origin.Z - Clearance - Lowest > Allowed)
	{
		Check.Problem = FString::Printf(TEXT("바닥과 땅의 높이 차가 %.1fm 입니다. %.0fm 까지 지을 수 있습니다."), (Origin.Z - Clearance - Lowest) / 100.0, Allowed / 100.0);
	}

	if (HasFloor(Chosen))
	{
		double Z = 0.0;
		const std::optional<double> Door = GroundAt(-DoorDistance, Width - HalfTile, Z) ? std::optional<double>(Z / 100.0) : std::nullopt;
		if (NeedsSteps(Origin.Z / 100.0, Door))
		{
			Check.Advice = Door ? FString::Printf(TEXT("입구 앞이 %.1fm 낮습니다. 계단이나 경사로가 필요합니다."), Origin.Z / 100.0 - *Door) : FString(TEXT("입구 앞에 땅이 없습니다. 계단이나 경사로가 필요합니다."));
		}
	}

	for (int32 Index = 0; Index < PillarSpots; ++Index)
	{
		const int32 Levels = PillarLevels((Origin.Z - FloorThickness - Grounds[Index]) / 100.0);
		for (int32 Level = 0; Level < Levels; ++Level)
		{
			Check.Pillars.Add(FVector(Samples[Index].X, Samples[Index].Y, -FloorThickness - (Level + 0.5) * PillarHeight));
		}
	}
	return Check;
}

SiteSize AArchitectActor::SizeOfSite() const
{
	const Plan& Chosen = std::get<Plan>(Result);
	return {Chosen.DepthTiles * TileMeters, Chosen.WidthTiles * TileMeters};
}

Plan AArchitectActor::ChosenPlan() const { return WithoutPlacements(std::get<Plan>(Result), Current.CoveredWalls); }

void AArchitectActor::MoveTo(const FSpot& Next)
{
	Spot = Next;
	Current = CheckSite(Spot);
	Current.CoveredWalls = CoveredWalls(*GetWorld(), Game, std::get<Plan>(Result), Current.Site);
}

AArchitectActor::FSpot AArchitectActor::FindSpot(const FVector& Aim)
{
	const SiteSize Size = SizeOfSite();
	FSpot Found;
	Found.NearZ = Aim.Z;
	Found.Pose = PoseFromFront(Aim.X / 100.0, Aim.Y / 100.0, BaseYaw + Turns * 90.0, Size);
	if (FSlateApplication::Get().GetModifierKeys().IsControlDown())
	{
		Found.Pose = SnapToGrid(Found.Pose);
		Found.Snap = ESnap::Grid;
		return Found;
	}
	if (HasFloor(std::get<Plan>(Result)))
	{
		const double Now = GetWorld()->GetRealTimeSeconds();
		if (Now >= NextFloorScan || FVector::Dist(Aim, FloorsAt) > FloorScanMargin / 2.0)
		{
			NextFloorScan = Now + FloorScanSeconds;
			FloorsAt = Aim;
			Floors = NearbyFloors(*GetWorld(), Aim, FMath::Sqrt(FMath::Square(Size.Depth) + FMath::Square(Size.Width)) * 100.0 + FloorScanMargin);
		}
		if (const std::optional<FloorSnap> Snapped = SnapToFloors(Found.Pose, Aim.Z / 100.0, Size, Floors))
		{
			Found.Pose = Snapped->Pose;
			Found.Top = Snapped->Top * 100.0;
			Found.Snap = ESnap::Floor;
			return Found;
		}
	}
	Found.Pose = PoseFromFront(FMath::GridSnap(Aim.X, 100.0) / 100.0, FMath::GridSnap(Aim.Y, 100.0) / 100.0, Found.Pose.Yaw, Size);
	return Found;
}

void AArchitectActor::UpdatePreview()
{
	const APlayerController* Controller = GetController();
	if (GetCharacter() == nullptr)
	{
		StopPreview();
		return;
	}
	if (!bLocked)
	{
		FVector Eye;
		FRotator Look;
		Controller->GetPlayerViewPoint(Eye, Look);
		FVector Aim;
		ESurface Surface = ESurface::Ground;
		bAiming = TraceSurface(Eye, Eye + Look.Vector() * AimRange, Aim, Surface);
		if (!bAiming)
		{
			Current = FSiteCheck();
			Lines->Flush();
			return;
		}
		const FSpot Next = FindSpot(Aim);
		const bool bMoved = FMath::Abs(Next.Pose.X - Spot.Pose.X) + FMath::Abs(Next.Pose.Y - Spot.Pose.Y) > 0.001 || Next.Pose.Yaw != Spot.Pose.Yaw;
		if (!Current.bHasSite || bMoved || Next.Top != Spot.Top || FMath::Abs(Next.NearZ - Spot.NearZ) > 100.0)
		{
			MoveTo(Next);
		}
		Spot.Snap = Next.Snap;
	}
	if (GetWorld()->GetRealTimeSeconds() >= NextShortageCheck)
	{
		NextShortageCheck = GetWorld()->GetRealTimeSeconds() + ShortageCheckSeconds;
		if (!RefreshPreview())
		{
			return;
		}
	}
	DrawPreview();
}

// 재고와 해제 상태가 바뀌면 공장의 부품과 크기도 바뀌므로 자리까지 다시 검사한다.
bool AArchitectActor::RefreshPreview()
{
	Replan();
	if (!CanPlace())
	{
		StopPreview();
		Notice(DescribePlan());
		return false;
	}
	MoveTo(Spot);
	ShortageText = DescribeShortage();
	return true;
}

void AArchitectActor::DrawPreview()
{
	const Plan& Chosen = std::get<Plan>(Result);
	const FVector Size(Chosen.DepthTiles * SiteTile, Chosen.WidthTiles * SiteTile, HeightOf(Chosen));
	const FLinearColor Color = Current.Problem.IsEmpty() && ShortageText.IsEmpty() ? FLinearColor(0.1f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.05f, 0.05f);
	const FTransform& Site = Current.Site;
	constexpr float Life = 0.5f;
	constexpr float Thick = 12.0f;
	Lines->Flush();
	Lines->DrawBox(Site.TransformPosition(Size / 2.0), Size / 2.0, Site.GetRotation(), Color, Life, SDPG_World, Thick);
	for (int32 Tile = 1; Tile < Chosen.WidthTiles; ++Tile)
	{
		Lines->DrawLine(Site.TransformPosition(FVector(0, Tile * SiteTile, 0)), Site.TransformPosition(FVector(Size.X, Tile * SiteTile, 0)), Color, SDPG_World, Thick / 3, Life);
	}
	for (const Connection& Link : Chosen.Connections)
	{
		if (Link.Kind != Part::Belt || (Link.From.Placement && Link.To.Placement))
		{
			continue;
		}
		const bool bInlet = !Link.From.Placement;
		const Vector& End = bInlet ? Link.From.Position : Link.To.Position;
		const FVector Near(End.X * 100.0, End.Y * 100.0, End.Z * 100.0);
		const FVector Far = Near + FVector(bInlet ? -500.0 : 500.0, 0, 0);
		Lines->DrawDirectionalArrow(Site.TransformPosition(bInlet ? Far : Near), Site.TransformPosition(bInlet ? Near : Far), 120.0f, bInlet ? FLinearColor(1.0f, 0.5f, 0.0f) : FLinearColor::Green, Life, SDPG_World, Thick);
	}
	if (HasFloor(Chosen))
	{
		const double Left = Size.Y - SiteTile;
		const FVector Corners[] = {{0, Left, 0}, {0, Left, SiteTile}, {0, Size.Y, SiteTile}, {0, Size.Y, 0}};
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Lines->DrawLine(Site.TransformPosition(Corners[Index]), Site.TransformPosition(Corners[Index + 1]), FLinearColor::White, SDPG_World, Thick, Life);
		}
	}
	for (const FVector& Pillar : Current.Pillars)
	{
		Lines->DrawBox(Site.TransformPosition(Pillar), FVector(PillarInset, PillarInset, PillarHeight / 2.0), Site.GetRotation(), Color, Life, SDPG_World, Thick / 3);
	}
}

void AArchitectActor::BuildHere()
{
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !Current.bHasSite || !RefreshPreview() || !Current.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}

	const Plan Chosen = ChosenPlan();
	const std::vector<ItemAmount> Cost = TotalCost(Chosen, Game.Catalog, Current.Pillars.Num());
	std::vector<FloorTile> Before = NearbyFloors(*GetWorld(), Current.Site.GetLocation(), GroundSearch * 2.0);
	const FVector Corner = Current.Site.GetLocation() / 100.0;
	std::sort(Before.begin(), Before.end(), [&](const FloorTile& A, const FloorTile& B) { return FMath::Square(A.X - Corner.X) + FMath::Square(A.Y - Corner.Y) < FMath::Square(B.X - Corner.X) + FMath::Square(B.Y - Corner.Y); });
	for (std::size_t Index = 0; Index < FMath::Min<std::size_t>(Before.size(), 5); ++Index)
	{
		Step(FString::Printf(TEXT("floor before build x=%.3f y=%.3f top=%.3f yaw=%.2f"), Before[Index].X, Before[Index].Y, Before[Index].Top, Before[Index].Yaw));
	}
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Chosen, Current.Site, Current.Pillars);
	StopPreview();
	if (!Outcome.bSucceeded)
	{
		UndoBuild(Outcome);
		return;
	}
	Game.Consume(*Character, Cost);
	Notice(FString::Printf(TEXT("공장을 지었습니다.\n철광석 벨트(분당 %.0f개)와 전력(%.0f MW)을 연결해 주세요."), Chosen.OrePerMinute, Chosen.MaxMegawatts), 12.0f);
}

void AArchitectActor::UndoBuild(const FBuildOutcome& Outcome)
{
	Remove(*GetWorld(), Outcome.Built);
	Notice(TEXT("공장을 짓지 못해 모두 되돌렸습니다. 재료는 쓰지 않았습니다."));

	// 해체는 몇 초에 걸쳐 끝난다.
	FTimerHandle Timer;
	GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this, Built = Outcome.Built] {
		const int32 Remaining = CountRemaining(*GetWorld(), Built);
		if (Remaining > 0)
		{
			Notice(FString::Printf(TEXT("되돌리지 못한 건물이 %d개 남았습니다. 직접 해체해 주세요."), Remaining));
		}
	}), SettleSeconds, false);
}

void AArchitectActor::Notice(const FString& Text, float Seconds)
{
	Step(FString::Printf(TEXT("notice %s"), *Text));
	NoticeText = Text;
	NoticeUntil = GetWorld()->GetRealTimeSeconds() + Seconds;
}

void AArchitectActor::SetProduct(Product Item)
{
	Request.Item = Item;
	Replan();
	SetRate(LineRate * 2.0);
}

void AArchitectActor::SetRate(double Rate)
{
	Request.PerMinute = FMath::Clamp(Rate, 1.0, LineRate * MaxLines);
	Replan();
}

FString AArchitectActor::DescribePlan() const
{
	if (const TooLarge* Limit = std::get_if<TooLarge>(&Result))
	{
		return FString::Printf(TEXT("너무 큽니다. 분당 %.0f개까지 지을 수 있습니다."), Limit->MaxPerMinute);
	}
	if (const Locked* Missing = std::get_if<Locked>(&Result))
	{
		return FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.NameOf(*Missing).ToString());
	}
	const Plan* Chosen = std::get_if<Plan>(&Result);
	if (Chosen == nullptr)
	{
		return TEXT("올바른 생산량을 넣어 주세요.");
	}
	int32 Smelters = 0;
	int32 Constructors = 0;
	for (const Placement& Item : Chosen->Placements)
	{
		Smelters += Item.Kind == Part::Smelter ? 1 : 0;
		Constructors += Item.Kind == Part::Constructor ? 1 : 0;
	}
	FString Text = FString::Printf(TEXT("제련기 %d대, 제작기 %d대\n최대 생산: 분당 %.1f개\n필요한 철광석: 분당 %.1f개\n최대 전력: %.0f MW\n크기: %.0fm × %.0fm\n\n필요 / 보유"), Smelters, Constructors, Chosen->MaxPerMinute, Chosen->OrePerMinute,
		Chosen->MaxMegawatts, Chosen->WidthTiles * TileMeters, Chosen->DepthTiles * TileMeters);
	const AFGCharacterPlayer* Character = GetCharacter();
	const std::vector<ItemAmount> Have = Character != nullptr ? Game.Owned(*Character) : std::vector<ItemAmount>();
	const bool bFree = Character != nullptr && Character->GetInventory() != nullptr && Character->GetInventory()->GetNoBuildCost();
	for (const ItemAmount& Cost : TotalCost(*Chosen, Game.Catalog, 0))
	{
		const int32 Amount = AmountIn(Have, Cost.Item);
		Text += FString::Printf(TEXT("\n%s  %d / %d%s"), *UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Cost.Item)]).ToString(), Cost.Amount, Amount, !bFree && Amount < Cost.Amount ? TEXT("  부족") : TEXT(""));
	}
	if (bFree)
	{
		Text += TEXT("\n\n건설 비용 없음이 켜져 있어 재료를 쓰지 않습니다.");
	}
	if (Chosen->WindowsReplaced)
	{
		Text += TEXT("\n\n창문 재료가 부족해 기본 벽으로 짓습니다.");
	}
	const auto NamesOf = [&](const std::vector<Part>& Kinds) {
		TArray<FString> Names;
		for (const Part Kind : Kinds)
		{
			Names.AddUnique(Game.PartOf(Kind).Name.ToString());
		}
		return FString::Join(Names, TEXT(", "));
	};
	if (!Chosen->Substituted.empty())
	{
		Text += FString::Printf(TEXT("\n\n해제하지 않아 %s 부품으로 대신하는 것: %s"), Styles().front().Name, *NamesOf(Chosen->Substituted));
	}
	if (!Chosen->Missing.empty())
	{
		Text += FString::Printf(TEXT("\n\n%s: %s"), HasFloor(*Chosen) ? TEXT("해제하지 않아 빠지는 건물 부품") : TEXT("건물 없이 설비만 짓습니다. 해제하지 않은 부품"), *NamesOf(Chosen->Missing));
	}
	return Text;
}

FString AArchitectActor::DescribeShortage() const
{
	FString Text;
	for (const ItemAmount& Item : Shortage(TotalCost(ChosenPlan(), Game.Catalog, Current.Pillars.Num()), Owned()))
	{
		Text += FString::Printf(TEXT("%s%s %d개"), Text.IsEmpty() ? TEXT("재료 부족: ") : TEXT(", "), *UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Item.Item)]).ToString(), Item.Amount);
	}
	return Text;
}

FString AArchitectActor::OverlayText() const
{
	FString Text;
	if (Mode == EMode::Preview)
	{
		Text = TEXT("왼쪽 클릭: 짓기   휠 또는 R: 회전   오른쪽 클릭: 선택 화면   Esc: 취소\n방향키: 1m 이동   Shift+방향키: 8m 이동   Ctrl: 전체 격자   H: 자리 고정");
		if (bLocked)
		{
			Text += TEXT("\n자리를 고정했습니다. H 를 누르면 풀립니다.");
		}
		else if (bAiming && Spot.Snap != ESnap::None)
		{
			Text += Spot.Snap == ESnap::Floor ? TEXT("\n기존 토대에 맞췄습니다.") : TEXT("\n전체 격자에 맞췄습니다.");
		}
		if (!bAiming)
		{
			Text += TEXT("\n땅을 바라봐 주세요.");
		}
		else if (!Current.Problem.IsEmpty())
		{
			Text += TEXT("\n") + Current.Problem;
		}
		else if (!ShortageText.IsEmpty())
		{
			Text += TEXT("\n") + ShortageText;
		}
		if (bAiming && Current.Problem.IsEmpty() && !Current.Advice.IsEmpty())
		{
			Text += TEXT("\n") + Current.Advice;
		}
	}
	if (GetWorld()->GetRealTimeSeconds() < NoticeUntil)
	{
		Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n")) + NoticeText;
	}
	return Text;
}

TSharedRef<SWidget> AArchitectActor::MakeOverlay()
{
	const TWeakObjectPtr<AArchitectActor> Self(this);
	const auto Text = [Self] { return FText::FromString(Self.IsValid() ? Self->OverlayText() : FString()); };
	const auto Shown = [Self] { return Self.IsValid() && !Self->OverlayText().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; };
	return SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0, 120, 0, 0))
		.Visibility_Lambda(Shown)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f))
			.Padding(16)
			[
				SNew(STextBlock).Text_Lambda(Text).Font(FCoreStyle::GetDefaultFontStyle("Regular", 16)).Justification(ETextJustify::Center)
			]
		];
}

TSharedRef<SWidget> AArchitectActor::MakeMenu()
{
	const TWeakObjectPtr<AArchitectActor> Self(this);
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 14);
	const auto Button = [Font](const FString& Label, TFunction<void()> Action, TAttribute<bool> IsEnabled = true) {
		return SNew(SButton)
			.IsEnabled(IsEnabled)
			.ContentPadding(FMargin(14, 8))
			.OnClicked_Lambda([Action] {
				Action();
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(FText::FromString(Label)).Font(Font)
			];
	};
	const auto Call = [Self](void (AArchitectActor::*Method)()) {
		return [Self, Method] {
			if (Self.IsValid())
			{
				(Self.Get()->*Method)();
			}
		};
	};
	const auto Choose = [&](Product Item) {
		return Button(NameOf(Item), [Self, Item] {
			if (Self.IsValid())
			{
				Self->SetProduct(Item);
			}
		});
	};
	const auto ChangeRate = [&](const FString& Label, int32 Direction) {
		return Button(Label, [Self, Direction] {
			if (Self.IsValid())
			{
				// 줄 하나의 생산량에 맞춘 값으로 오르내린다.
				const double Current = Self->Request.PerMinute / Self->LineRate;
				Self->SetRate((Direction > 0 ? FMath::FloorToDouble(Current + 1e-6) + 1.0 : FMath::Max(1.0, FMath::CeilToDouble(Current - 1e-6) - 1.0)) * Self->LineRate);
			}
		});
	};

	const auto MakeDesignRow = [&](bool bStyle) {
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (std::size_t Index = 0; Index < (bStyle ? Styles().size() : Shapes().size()); ++Index)
		{
			Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(
				bStyle ? Styles()[Index].Name : Shapes()[Index].Name,
				[Self, bStyle, Index] {
					if (Self.IsValid())
					{
						(bStyle ? Self->Request.Style : Self->Request.Shape) = Index;
						Self->Replan();
					}
				},
				TAttribute<bool>::CreateLambda([Self, bStyle, Index] { return Self.IsValid() && Self->Request.WithBuilding && (bStyle ? Self->Request.Style : Self->Request.Shape) != Index; }))];
		}
		return Row;
	};

	return SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.94f))
			.Padding(28)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("공장 짓기"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Choose(Product::IronPlate)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Choose(Product::IronRod)]
					+ SHorizontalBox::Slot().AutoWidth()[Choose(Product::Screw)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
					[
						SNew(STextBlock).Font(Font).Text_Lambda([Self] { return FText::FromString(FString::Printf(TEXT("%s 분당"), NameOf(Self.IsValid() ? Self->Request.Item : Product::IronPlate))); })
					]
					+ SHorizontalBox::Slot().AutoWidth()[ChangeRate(TEXT("-"), -1)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
					[
						SNew(SBox).WidthOverride(120)
						[
							SNew(SSpinBox<float>)
							.Font(Font)
							.MinValue(1.0f)
							.MaxValue(TOptional<float>())
							.MinSliderValue(1.0f)
							.MaxSliderValue_Lambda([Self] { return TOptional<float>(Self.IsValid() ? static_cast<float>(Self->LineRate * MaxLines) : 1.0f); })
							.Value_Lambda([Self] { return Self.IsValid() ? static_cast<float>(Self->Request.PerMinute) : 0.0f; })
							.OnValueChanged_Lambda([Self](float Value) {
								if (Self.IsValid())
								{
									Self->Request.PerMinute = Value;
									Self->Replan();
								}
							})
						]
					]
					+ SHorizontalBox::Slot().AutoWidth()[ChangeRate(TEXT("+"), 1)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([Self] { return Self.IsValid() && Self->Request.WithBuilding ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([Self](ECheckBoxState State) {
						if (Self.IsValid())
						{
							Self->Request.WithBuilding = State == ECheckBoxState::Checked;
							Self->Replan();
						}
					})
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("건물도 짓기"))).Font(Font)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[MakeDesignRow(true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[MakeDesignRow(false)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
				[
					SNew(STextBlock).Font(Font).WrapTextAt(520.0f).Text_Lambda([Self] { return FText::FromString(Self.IsValid() ? Self->DescribePlan() : FString()); })
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("자리 잡기"), Call(&AArchitectActor::StartPreview), TAttribute<bool>::CreateLambda([Self] { return Self.IsValid() && Self->CanPlace(); }))]
					+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("닫기"), Call(&AArchitectActor::CloseMenu))]
				]
			]
		];
}
