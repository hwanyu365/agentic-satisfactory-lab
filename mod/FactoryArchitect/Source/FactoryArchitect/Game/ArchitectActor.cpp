#include "ArchitectActor.h"

#include "../Core/Entrance.h"
#include "../Core/Facade.h"
#include "../Core/RawSupply.h"
#include "../Core/SavedChoice.h"
#include "../Core/StackLayout.h"
#include "Async/Async.h"
#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "Buildables/FGBuildable.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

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
constexpr double PillarInset = PillarInsetMeters * 100.0;
constexpr double SettleSeconds = 4.0;
constexpr double FloorScanMargin = 3000.0;
constexpr double FloorScanSeconds = 0.5;
// 맞닿은 건물의 벽은 경계에서 0.25 m 까지 넘어온다.
constexpr double EdgeInset = 30.0;
// 맞닿은 건물의 처마는 경계에서 0.5 m 안쪽까지 넘어온다.
constexpr double EavesInset = 50.0;
constexpr double BeltReach = 200.0;
constexpr double OpeningHeight = 330.0;
constexpr double PierReach = 100.0;
constexpr double CanopyReach = 400.0;
constexpr double CanopyBottom = 700.0;
constexpr double CanopyTop = 900.0;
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

std::vector<ItemAmount> PlentyOf(const FGameParts& Game)
{
	std::vector<ItemAmount> Items;
	for (int32 Index = 0; Index < Game.Items.Num(); ++Index)
	{
		Items.push_back({static_cast<ItemId>(Index), MAX_int32 / 2});
	}
	return Items;
}

const TCHAR* NameOf(Decor Kind)
{
	switch (Kind)
	{
	case Decor::Piers: return TEXT("앞뒤 기둥");
	case Decor::Canopy: return TEXT("입구 지붕");
	case Decor::Sign: return TEXT("품목 간판");
	case Decor::Spires: return TEXT("첨탑");
	case Decor::Facade: return TEXT("외벽");
	case Decor::Floodlights: return TEXT("외벽 조명");
	case Decor::AisleFloor: return TEXT("통로 바닥");
	case Decor::AisleRails: return TEXT("난간");
	case Decor::Gallery: return TEXT("2층 통로");
	case Decor::Gate: return TEXT("자동문");
	case Decor::Containers: return TEXT("컨테이너");
	case Decor::PortSigns: return TEXT("입출구 간판");
	default: return TEXT("천장 조명");
	}
}

std::vector<Part> DecorParts(Decor Kind)
{
	switch (Kind)
	{
	case Decor::Piers: return {Part::Pier};
	case Decor::Canopy: return {Part::Canopy};
	case Decor::Sign: return {Part::Sign};
	case Decor::Spires: return {Part::Spire};
	case Decor::Facade: return {Part::Brace};
	case Decor::Floodlights: return {Part::Floodlight, Part::WallOutlet};
	case Decor::AisleFloor: return {Part::AisleFloor};
	case Decor::AisleRails: return {Part::AisleRail};
	case Decor::Gallery: return {Part::Catwalk, Part::CatwalkTurn, Part::CatwalkStairs, Part::AisleRail};
	case Decor::Gate: return {Part::Gate};
	case Decor::Containers: return {Part::Container, Part::ForecourtFloor};
	case Decor::PortSigns: return {Part::InletSign, Part::OutletSign};
	default: return {Part::CeilingLight};
	}
}

bool Has(const Plan& Chosen, Decor Kind)
{
	return std::any_of(Chosen.Decorations.begin(), Chosen.Decorations.end(), [&](const DecorResult& One) { return One.Kind == Kind && One.State == DecorState::Placed; });
}

// 빠지는 장식이 없으면 비어 있다.
FString DroppedDecor(const FGameParts& Game, const Plan& Chosen, DecorState Why)
{
	TArray<FString> Names;
	TArray<TSubclassOf<UFGRecipe>> Recipes;
	for (const DecorResult& One : Chosen.Decorations)
	{
		if (One.State == Why)
		{
			Names.Add(NameOf(One.Kind));
			for (const Part Kind : DecorParts(One.Kind))
			{
				if (!Game.Catalog.Unlocked[SlotOf(0, Kind)])
				{
					Recipes.AddUnique(Game.PartOf(Kind).Recipe);
				}
			}
		}
	}
	const TCHAR* Reason = Why == DecorState::Locked ? TEXT("해제하지 않아") : Why == DecorState::Short ? TEXT("재료가 부족해") : TEXT("자리가 막혀");
	return Names.IsEmpty() ? FString() : FString::Printf(TEXT("%s 빠지는 장식: %s%s"), Reason, *FString::Join(Names, TEXT(", ")), Why == DecorState::Locked ? *Game.Guide.Hint(Recipes) : TEXT(""));
}

FString Duration(int32 Minutes)
{
	const int32 Hours = Minutes / 60;
	const int32 Rest = Minutes % 60;
	return Hours == 0 ? FString::Printf(TEXT("%d분"), Rest) : Rest == 0 ? FString::Printf(TEXT("%d시간"), Hours) : FString::Printf(TEXT("%d시간 %d분"), Hours, Rest);
}

const TCHAR* UnitOf(bool bFluid) { return bFluid ? TEXT(" m³") : TEXT("개"); }

FString AmountText(Product Item, double PerMinute) { return Stores(Item) ? Tidy(PerMinute) + TEXT("줄") : MakesPower(Item) ? Tidy(PerMinute) + TEXT(" MW") : FString::Printf(TEXT("분당 %s%s"), *Tidy(PerMinute), UnitOf(MakesFluid(Item))); }

struct FRawNeed
{
	TSubclassOf<UFGItemDescriptor> Item;
	FString Name;
	double PerMinute = 0.0;
	// 유체면 파이프의 수다.
	int32 Belts = 0;
	bool bFluid = false;
};

// 제작기는 이 발전소의 전기로 돈다 → 모두 멈춘 뒤에는 스스로 다시 돌지 못한다.
FString FirstFuelAdvice() { return TEXT("처음 켤 때와 연료가 떨어졌을 때는 연소기마다 이파리 100개나 나무 15개를 직접 넣어 주세요. 그 전기로 제작기가 돌아 연료를 이어 만듭니다."); }

// 한 줄의 입구마다 하나씩 왼쪽부터.
TArray<FRawNeed> InletNeeds(const FGameParts& Game, const Plan& Chosen)
{
	const OutsideBelts Belts = OutsideBeltsOf(Chosen);
	const int32 Fluids = static_cast<int32>(std::count_if(Chosen.Raws.begin(), Chosen.Raws.end(), [](const RawFlow& Raw) { return IsFluid(Raw); }));
	TArray<FRawNeed> Needs;
	for (const RawFlow& Raw : Chosen.Raws)
	{
		const TSubclassOf<UFGItemDescriptor> Item = Game.InputOf(Raw.Recipe, Raw.Input);
		const bool bFluid = IsFluid(Raw);
		Needs.Add({Item, UFGItemDescriptor::GetItemName(Item).ToString(), Raw.PerMinute, bFluid ? Belts.Water / Fluids : Belts.Ore, bFluid});
	}
	return Needs;
}

TArray<FRawNeed> RawNeeds(const FGameParts& Game, const Plan& Chosen)
{
	TArray<FRawNeed> Needs;
	for (const FRawNeed& Inlet : InletNeeds(Game, Chosen))
	{
		if (FRawNeed* Same = Needs.FindByPredicate([&](const FRawNeed& Need) { return Need.Item == Inlet.Item; }))
		{
			Same->PerMinute += Inlet.PerMinute;
			Same->Belts += Inlet.Belts;
			continue;
		}
		Needs.Add(Inlet);
	}
	return Needs;
}

// 광맥이나 유정에서 얻거나 만들 수 없으면 비어 있다.
std::optional<Product> MakerOf(const FGameParts& Game, const FRawNeed& Raw)
{
	const int32 Id = Game.Items.IndexOfByKey(Raw.Item);
	if (Raw.PerMinute <= 0.0 || Id == INDEX_NONE || Game.Catalog.Sources[static_cast<std::size_t>(Id)] != ItemSource::Crafted)
	{
		return std::nullopt;
	}
	for (std::size_t Index = 0; Index < ProductCount; ++Index)
	{
		const Product Item = static_cast<Product>(Index);
		if (!MakesPower(Item) && Game.ProductOf(Item) == Raw.Item)
		{
			return Item;
		}
	}
	return std::nullopt;
}

// 재료마다 벨트의 수가 같으면 0 이다.
int32 UnevenBeltsOf(const TArray<FRawNeed>& Raws)
{
	int32 Total = 0;
	bool bEven = true;
	for (const FRawNeed& Raw : Raws)
	{
		Total += Raw.Belts;
		bEven &= Raw.Belts == Raws[0].Belts;
	}
	return bEven ? 0 : Total;
}

double TotalOf(const TArray<FRawNeed>& Raws)
{
	double Total = 0.0;
	for (const FRawNeed& Raw : Raws)
	{
		Total += Raw.PerMinute;
	}
	return Total;
}

TArray<FRawNeed> OnlyOf(const TArray<FRawNeed>& Raws, bool bFluid) { return Raws.FilterByPredicate([&](const FRawNeed& Raw) { return Raw.bFluid == bFluid; }); }

FString AmountOf(const FRawNeed& Raw) { return Tidy(Raw.PerMinute) + UnitOf(Raw.bFluid); }

FString NamesOf(const TArray<FRawNeed>& Raws)
{
	TArray<FString> Names;
	for (const FRawNeed& Raw : Raws)
	{
		Names.Add(FString::Printf(TEXT("%s(분당 %s)"), *Raw.Name, *AmountOf(Raw)));
	}
	return FString::Join(Names, TEXT(", "));
}

FString PipedOrder(const TArray<FRawNeed>& Inlets)
{
	const TArray<FRawNeed> Solids = OnlyOf(Inlets, false);
	const TArray<FRawNeed> Fluids = OnlyOf(Inlets, true);
	const TCHAR* Order = Solids.Num() > 1 || Fluids.Num() > 1 ? TEXT("앞에서 볼 때 왼쪽부터 순서대로 번갈아 이어 주세요. ") : TEXT("");
	const FString Belts = Solids.IsEmpty() ? FString() : FString::Printf(TEXT("벨트: %s. "), *NamesOf(Solids));
	return FString::Printf(TEXT("%s%s파이프: %s."), Order, *Belts, *NamesOf(Fluids));
}

// 함께 나오는 것이 없으면 비어 있다.
FString ByproductAdvice(const FGameParts& Game, const Request& Wanted, const Plan& Chosen)
{
	if (!FactsOf(RecipeOf(Wanted)).GivesByproduct)
	{
		return FString();
	}
	const bool bSolid = MakesFluid(Wanted.Item);
	const OutsideBelts Belts = OutsideBeltsOf(Chosen);
	return FString::Printf(TEXT("뒤쪽 %s %d개로 %s(분당 %s%s)도 나옵니다. 빼내지 않으면 기계가 멈춥니다."), bSolid ? TEXT("벨트") : TEXT("파이프"), bSolid ? Belts.Product : Belts.FluidOut, *UFGItemDescriptor::GetItemName(Game.ByproductOf(Wanted)).ToString(), *Tidy(Chosen.ByproductPerMinute), UnitOf(!bSolid));
}

FString NuclearAdvice(const FGameParts& Game, const Request& Wanted, const Plan& Chosen)
{
	const TSubclassOf<UFGItemDescriptor> Waste = Game.WasteOf(Wanted);
	TArray<FString> Hot;
	for (const TSubclassOf<UFGItemDescriptor>& Item : {Game.RawsOf(Wanted)[0], Waste})
	{
		if (Item && UFGItemDescriptor::GetRadioactiveDecay(Item) > 0.0f)
		{
			Hot.Add(UFGItemDescriptor::GetItemName(Item).ToString());
		}
	}
	const FString Out = Waste ? FString::Printf(TEXT("건물 앞의 오른쪽 벨트로 %s(분당 %s개)이 나옵니다. 빼내지 않으면 발전이 멈춥니다."), *UFGItemDescriptor::GetItemName(Waste).ToString(), *Tidy(Chosen.WastePerMinute)) : FString(TEXT("폐기물은 나오지 않습니다."));
	return Out + (Hot.IsEmpty() ? FString() : FString::Printf(TEXT(" 방사능 주의: %s."), *FString::Join(Hot, TEXT(", "))));
}

// 입구가 셋 이상이면 화면의 칸에 입구마다의 양이 나오지 않아 여기에 함께 적는다.
FString InletOrder(const TArray<FRawNeed>& Inlets, int32 Storeys)
{
	TArray<FString> Names;
	for (const FRawNeed& Raw : Inlets)
	{
		FString Name = Storeys > 1 ? FString::Printf(TEXT("%s %d개"), *Raw.Name, Storeys) : Raw.Name;
		Names.Add(Inlets.Num() > 2 ? FString::Printf(TEXT("%s(분당 %s개)"), *Name, *Tidy(Raw.PerMinute)) : Name);
	}
	const FString Joined = FString::Join(Names, TEXT(", "));
	return Storeys > 1 ? FString::Printf(TEXT("앞에서 볼 때 왼쪽부터 %s씩 번갈아 이어 주세요."), *Joined) : FString::Printf(TEXT("앞에서 볼 때 왼쪽부터 %s 순서로 번갈아 이어 주세요."), *Joined);
}

// 입구마다 받는 양이 달라 모두 적는다.
FString InsideOrder(const TArray<FRawNeed>& Inlets)
{
	TArray<FString> Names;
	for (int32 Index = 0; Index < Inlets.Num(); ++Index)
	{
		const bool bSame = Index > 0 && Inlets[Index].Item == Inlets[Index - 1].Item;
		Names.Add(bSame ? Tidy(Inlets[Index].PerMinute) : FString::Printf(TEXT("%s %s"), *Inlets[Index].Name, *Tidy(Inlets[Index].PerMinute)));
	}
	return FString::Printf(TEXT("앞에서 볼 때 왼쪽부터 입구마다 분당 %s개를 이어 주세요."), *FString::Join(Names, TEXT(", ")));
}

bool HasFloor(const Plan& Chosen)
{
	return std::any_of(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& Item) { return Item.Kind == Part::Floor && Item.Position.Z == 0.0; });
}

double HeightOf(const Plan& Chosen) { return OccupiedHeightMeters(Chosen) * 100.0; }

int32 AmountIn(const std::vector<ItemAmount>& Items, ItemId Id)
{
	int32 Amount = 0;
	for (const ItemAmount& Item : Items)
	{
		Amount += Item.Item == Id ? Item.Amount : 0;
	}
	return Amount;
}

FString ChoicePath() { return FPaths::ProjectSavedDir() / TEXT("FactoryArchitect/LastChoice.txt"); }

FString& SavedChoiceText()
{
	static FString Text;
	return Text;
}

void LoadChoice(Request& Into)
{
	static bool bLoaded = false;
	if (bLoaded)
	{
		return;
	}
	bLoaded = true;
	FString Text;
	if (IFileManager::Get().FileExists(*ChoicePath()) && FFileHelper::LoadFileToString(Text, *ChoicePath()))
	{
		SavedChoiceText() = Text;
		Into = ReadChoice(TCHAR_TO_UTF8(*Text), Into);
	}
}

void SaveChoice(const Request& From)
{
	const FString Text = UTF8_TO_TCHAR(WriteChoice(From).c_str());
	if (Text == SavedChoiceText())
	{
		return;
	}
	if (FFileHelper::SaveStringToFile(Text, *ChoicePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		SavedChoiceText() = Text;
	}
	else
	{
		UE_LOG(LogFactoryArchitect, Warning, TEXT("could not save the last choice to %s"), *ChoicePath());
	}
}

}

Request AArchitectActor::Request{Product::IronPlate, 40.0, true};
RoadRequest AArchitectActor::Road;
RailRequest AArchitectActor::Rail;
DockRequest AArchitectActor::Dock;
EMenuPage AArchitectActor::Page = EMenuPage::Factory;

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
	LoadChoice(Request);
	Theme = MakeShared<FTheme>();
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
	if (Hud.IsValid() && GetWorld()->GetGameViewport() != nullptr)
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Hud.Reset();
	Theme.Reset();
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
	if (!Hud.IsValid() && GetWorld()->GetGameViewport() != nullptr)
	{
		Hud = SNew(SArchitectHud, Theme.ToSharedRef());
		GetWorld()->GetGameViewport()->AddViewportWidgetContent(Hud.ToSharedRef(), 50);
	}
	if (Mode == EMode::Idle && Controller->WasInputKeyJustPressed(OpenKey) && !Controller->bShowMouseCursor)
	{
		OpenMenu();
	}
	if (AFGCharacterPlayer* Character = GetCharacter())
	{
		switch (Dismantling.Tick(*Character, GetWorld()->GetRealTimeSeconds()))
		{
		case FWholeDismantle::EResult::Ready: Notify(NoticeKind::Success, TEXT("건물을 통째로 해체합니다"), TEXT("해체할 건물을 가리키고 왼쪽 버튼을 길게 눌러 주세요. 해체 도구를 넣으면 끝납니다.")); break;
		case FWholeDismantle::EResult::Failed: Notify(NoticeKind::Warning, TEXT("해체 도구를 꺼내지 못했습니다"), TEXT("걷거나 서 있을 때 다시 눌러 주세요.")); break;
		default: break;
		}
	}
	if (Mode == EMode::Menu && bFinding && (!Finding.IsValid() || Finding.IsReady()))
	{
		RefreshMenu();
	}
	if (Mode == EMode::Preview)
	{
		UpdatePreview();
	}
	if (Mode == EMode::Road)
	{
		UpdateRoad();
	}
	if (Hud.IsValid())
	{
		const double Now = GetWorld()->GetRealTimeSeconds();
		Notices.Advance(Now);
		Hud->Show(HudState());
		Hud->ShowNotices(Notices.Visible(), Now);
	}
}

bool AArchitectActor::Prepare()
{
	if (GetNetMode() != NM_Standalone)
	{
		Notify(NoticeKind::Warning, TEXT("싱글플레이에서만 쓸 수 있습니다"));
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
			Notify(NoticeKind::Error, TEXT("공장 짓기를 쓸 수 없습니다"), TEXT("게임 버전이 이 모드와 맞지 않습니다. 모드를 새 버전으로 바꿔 주세요."));
			return false;
		}
		if (!Game.Load(*GetWorld()))
		{
			Notify(NoticeKind::Error, TEXT("공장 짓기를 쓸 수 없습니다"), TEXT("게임 부품을 불러오지 못했습니다. 모드를 새 버전으로 바꿔 주세요."));
			return false;
		}
		KeepAlive.Reset();
		const auto Keep = [&](UObject* Object) { KeepAlive.AddUnique(Object); };
		for (const FPart& Part : Game.Parts)
		{
			if (Part.IsValid())
			{
				Keep(Part.Recipe);
				Keep(Part.Class);
			}
		}
		for (const FFasterBelt& Faster : Game.FasterBelts)
		{
			for (const FPart& Part : {Faster.Belt, Faster.Lift})
			{
				Keep(Part.Recipe);
				Keep(Part.Class);
			}
		}
		for (const FPart& Miner : Game.Miners)
		{
			Keep(Miner.Recipe);
			Keep(Miner.Class);
		}
		for (const FPart& Pole : {Game.BeltPole, Game.PipePole})
		{
			if (Pole.IsValid())
			{
				Keep(Pole.Recipe);
				Keep(Pole.Class);
			}
		}
		if (Game.PlatformTrack.IsValid())
		{
			Keep(Game.PlatformTrack.Recipe);
			Keep(Game.PlatformTrack.Class);
		}
		for (const TSubclassOf<UFGRecipe>& Recipe : Game.Recipes)
		{
			Keep(Recipe);
		}
		for (const TSubclassOf<UFGItemDescriptor>& Item : Game.Items)
		{
			Keep(Item);
			Keep(UFGItemDescriptor::GetSmallIcon(Item));
		}
		for (const TSubclassOf<UFGItemDescriptor>& Item : Game.Used)
		{
			Keep(Item);
		}
		for (const TSubclassOf<UFGItemDescriptor>& Item : Game.Made)
		{
			if (!Item)
			{
				continue;
			}
			Keep(Item);
			Keep(UFGItemDescriptor::GetSmallIcon(Item));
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
	if (const std::size_t Picked = Request.Recipes.size(); Picked > 0)
	{
		DropLockedRecipes(Request, Game.Catalog);
		if (Request.Recipes.size() < Picked)
		{
			LimitRate();
		}
	}
	LineRate = LineRateOf(Request, Game.Catalog).value_or(LineRate);
	bFinding = Mode != EMode::Preview && !KnowsLayout();
	Result = bFinding ? PlanResult(InvalidRate{}) : MakePlan(Request, Game.Catalog, Owned());
}

bool AArchitectActor::KnowsLayout()
{
	if (!BuildsInside(Request) || !(Request.PerMinute > 0.0) || IsStackKnown(Request, Game.Catalog))
	{
		return true;
	}
	if (!Finding.IsValid())
	{
		Finding = Async(EAsyncExecution::ThreadPool, [Wanted = Request, Catalog = Game.Catalog] { PickStack(Wanted, Catalog); });
	}
	// 대부분은 이 안에 끝난다 → 화면이 찾는 중으로 바뀌었다 돌아오지 않는다.
	constexpr double PatientMilliseconds = 80.0;
	if (!Finding.WaitFor(FTimespan::FromMilliseconds(PatientMilliseconds)))
	{
		return false;
	}
	Finding.Reset();
	return IsStackKnown(Request, Game.Catalog);
}

bool AArchitectActor::CanPlace() const { return std::holds_alternative<Plan>(Result); }

void AArchitectActor::OpenMenu()
{
	if (Mode == EMode::Preview || Mode == EMode::Road)
	{
		StopPreview();
	}
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	APlayerController* Controller = GetController();
	if (Mode == EMode::Menu || Viewport == nullptr || Controller == nullptr || !Prepare())
	{
		return;
	}
	LoadSupply(SessionName());
	SuppliedFor.clear();
	if (OnPlan())
	{
		RefreshSupply();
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
	SaveChoice(Request);
	SaveSupply();
	if (APlayerController* Controller = GetController())
	{
		Controller->SetInputMode(FInputModeGameOnly());
		Controller->SetShowMouseCursor(false);
	}
	Mode = EMode::Idle;
}

void AArchitectActor::StartDismantle()
{
	CloseMenu();
	Dismantling.Start(GetWorld()->GetRealTimeSeconds());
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
	RoadCheck = FRoadCheck();
	RoadStart.Reset();
	RoadJoin.Reset();
	RoadFork.Reset();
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
	if (Mode == EMode::Road && !GetController()->bShowMouseCursor)
	{
		if (Key == EKeys::R && !bRepeat)
		{
			bRoadOtherWay = !bRoadOtherWay;
			RoadCheck.bPlanned = false;
		}
		else if ((Key == EKeys::Escape || Key == OpenKey) && !bRepeat)
		{
			StopPreview();
		}
		return Key == EKeys::R || Key == EKeys::Escape || Key == OpenKey || Key == EKeys::LeftControl || Key == EKeys::RightControl;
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
	if (Key == EKeys::PageUp || Key == EKeys::PageDown)
	{
		RaiseBy(Key == EKeys::PageUp ? 1.0 : -1.0);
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
	const double Forecourt = std::get<Plan>(Result).ForecourtMeters;
	Next.Pose = MoveAhead(TurnInPlace(MoveAhead(Spot.Pose, -Forecourt), Quarters, SizeOfSite()), Forecourt);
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
	Next.NearZ = Current.Ground.Get(Spot.NearZ);
	MoveTo(Next);
}

void AArchitectActor::RaiseBy(double Up)
{
	if (!Current.bHasSite || !Current.Ground)
	{
		return;
	}
	const double Step = FSlateApplication::Get().GetModifierKeys().IsShiftDown() ? WallMeters : 1.0;
	bLocked = true;
	FSpot Next = Spot;
	Next.Height = Raise(Spot.Height, Current.Site.GetLocation().Z / 100.0, Up * Step);
	MoveTo(Next);
}

bool AArchitectActor::HandleMouse(const FKey& Button)
{
	if (Mode == EMode::Road && !GetController()->bShowMouseCursor && (Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton))
	{
		if (Button == EKeys::LeftMouseButton)
		{
			ClickRoad();
		}
		else
		{
			BackFromRoad();
		}
		return true;
	}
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

bool AArchitectActor::TraceSurface(const FVector& Start, const FVector& End, FVector& OutPoint, ESurface& OutSurface, bool bThroughBuildings, FBlocker* OutBlocker) const
{
	constexpr int32 MaxIgnored = 32;
	FCollisionQueryParams Params(FName(TEXT("ArchitectActor")), false, GetCharacter());
	for (int32 Attempt = 0; Attempt < MaxIgnored; ++Attempt)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
		{
			return false;
		}
		OutSurface = Classify(Hit);
		if (OutSurface != ESurface::Ignored && !(bThroughBuildings && OutSurface == ESurface::Building))
		{
			OutPoint = Hit.ImpactPoint;
			if (OutBlocker != nullptr && OutSurface == ESurface::Building)
			{
				*OutBlocker = BlockerOf(Hit);
			}
			return true;
		}
		Params.AddIgnoredComponent(Hit.GetComponent());
	}
	return false;
}

void AArchitectActor::ScanFloors(const FVector& At)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now >= NextFloorScan || FVector::Dist(At, FloorsAt) > FloorScanMargin / 2.0)
	{
		const SiteSize Size = SizeOfSite();
		NextFloorScan = Now + FloorScanSeconds;
		FloorsAt = At;
		Floors = NearbyFloors(*GetWorld(), At, FMath::Sqrt(FMath::Square(Size.Depth) + FMath::Square(Size.Width)) * 100.0 + FloorScanMargin);
	}
}

bool AArchitectActor::IsOnFloor(const FSiteCheck& Check, const FVector& Point)
{
	// 토대의 모서리가 깎여 있어, 이음새로 내려간 선은 토대 아래에 닿는다.
	return !Check.Standing.empty() && Point.Z / 100.0 <= Check.Standing.front().Top + JoinTolerance && IsCovered(Check.Standing, Point.X / 100.0, Point.Y / 100.0);
}

TOptional<FBlocker> AArchitectActor::UnderfootBlocker(const FSiteCheck& Check, const FVector2D& Low, const FVector2D& High, double Bottom) const
{
	const FVector Corner = Check.Site.GetLocation() / 100.0;
	const std::vector<LocalFloor> Covered = LocalFloors({Corner.X, Corner.Y, Check.Site.Rotator().Yaw}, Check.Standing);
	const auto HasTile = [&](int32 X, int32 Y) { return std::any_of(Covered.begin(), Covered.end(), [&](const LocalFloor& One) { return One.X == X && One.Y == Y; }); };
	const int32 FromY = FMath::FloorToInt(Low.Y / SiteTile);
	const int32 ToY = FMath::CeilToInt(High.Y / SiteTile);
	for (int32 X = FMath::FloorToInt(Low.X / SiteTile); X < FMath::CeilToInt(High.X / SiteTile); ++X)
	{
		for (int32 Y = FromY; Y < ToY; ++Y)
		{
			if (HasTile(X, Y))
			{
				continue;
			}
			// 상자를 줄여서 보므로 이어진 빈 칸까지 늘려 그 사이에 틈을 남기지 않는다.
			const double Behind = X * SiteTile + SiteTile < High.X && !HasTile(X + 1, Y) ? EdgeInset * 2.0 : 0.0;
			const double Beside = Y + 1 < ToY && !HasTile(X, Y + 1) ? EdgeInset * 2.0 : 0.0;
			const auto Find = [&](double MoreX, double MoreY) { return FindBlocker(*GetWorld(), Check.Site, FBox(FVector(X * SiteTile, Y * SiteTile, Bottom), FVector((X + 1) * SiteTile + MoreX, (Y + 1) * SiteTile + MoreY, 0.0))); };
			TOptional<FBlocker> Found = Find(Behind, 0.0);
			if (!Found && Beside > 0.0)
			{
				Found = Find(0.0, Beside);
			}
			if (Found)
			{
				return Found;
			}
		}
	}
	return {};
}

bool AArchitectActor::IsYardBlocked(const FSiteCheck& Check, const Plan& Chosen) const
{
	const FTransform& Site = Check.Site;
	constexpr double Deepest = 400.0;
	const double Width = Chosen.WidthTiles * SiteTile;
	const ContainerSpace Space = ContainerSpaceOf(Chosen);
	const FVector Low(-ContainerStackMeters * 100.0, Width, 0.0);
	const FVector High(Space.Back * 100.0, Width + Space.Across * 100.0, Space.High * 100.0);
	const bool bStands = !Check.Standing.empty();
	if (OverlapsBuilding(*GetWorld(), Site, FBox(Low - FVector(0.0, 0.0, bStands ? 0.0 : FloorThickness), High)) || (bStands && UnderfootBlocker(Check, FVector2D(Low), FVector2D(High), -FloorThickness)))
	{
		return true;
	}
	// 토대 한 칸보다 넓은 틈을 남기지 않는다.
	const int32 Rows = FMath::CeilToInt((High.X - Low.X) / SiteTile);
	const int32 Across = FMath::Max(2, FMath::CeilToInt((High.Y - Low.Y) / SiteTile));
	for (int32 Row = 0; Row <= Rows; ++Row)
	{
		for (int32 Line = 0; Line <= Across; ++Line)
		{
			const FVector Point = Site.TransformPosition(FVector(FMath::Lerp(Low.X + EavesInset, High.X - EavesInset, static_cast<double>(Row) / Rows), FMath::Lerp(Low.Y + EavesInset, High.Y - EavesInset, static_cast<double>(Line) / Across), 0.0));
			FVector Hit;
			ESurface Surface = ESurface::Ground;
			if (TraceSurface(Point + FVector(0, 0, GroundSearch), Point, Hit, Surface, true) && Hit.Z > Point.Z && !IsOnFloor(Check, Hit))
			{
				return true;
			}
			const bool bFound = TraceSurface(Point + FVector(0, 0, High.Z + FloorThickness), Point - FVector(0, 0, GroundSearch), Hit, Surface);
			if (bFound && IsOnFloor(Check, Hit))
			{
				continue;
			}
			if (!bFound || Hit.Z > Point.Z || Hit.Z < Point.Z - FloorThickness - Deepest)
			{
				return true;
			}
		}
	}
	return false;
}

AArchitectActor::FSiteCheck AArchitectActor::CheckSite(const FSpot& At)
{
	const Plan& Chosen = std::get<Plan>(Result);
	const double Depth = Chosen.DepthTiles * SiteTile;
	const double Width = Chosen.WidthTiles * SiteTile;
	const double Front = -Chosen.ForecourtMeters * 100.0;
	FSiteCheck Check;
	Check.bHasSite = true;
	Check.Site = FTransform(FRotator(0.0, At.Pose.Yaw, 0.0), FVector(At.Pose.X * 100.0, At.Pose.Y * 100.0, At.NearZ));
	if (At.Height.Fixed)
	{
		ScanFloors(Check.Site.TransformPosition(FVector(Front, Width / 2.0, 0.0)));
		std::copy_if(Floors.begin(), Floors.end(), std::back_inserter(Check.Standing), [&](const FloorTile& One) { return FMath::Abs(One.Top - *At.Height.Fixed) <= JoinTolerance && (!HasFloor(Chosen) || !LocalFloors(At.Pose, {One}).empty()); });
	}

	const auto SurfaceAt = [&](double X, double Y, bool bThroughBuildings, double& OutZ) {
		const FVector Point = Check.Site.TransformPosition(FVector(X, Y, 0.0));
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!TraceSurface(Point + FVector(0, 0, GroundSearch), Point - FVector(0, 0, GroundSearch), Hit, Surface, bThroughBuildings))
		{
			return false;
		}
		// 잰 높이의 작은 오차로 땅이 바닥보다 높다고 보지 않는다.
		OutZ = IsOnFloor(Check, Hit) ? *At.Height.Fixed * 100.0 : Hit.Z;
		return true;
	};
	const auto IsOverFloor = [&](const FVector& Point) { return !Check.Standing.empty() && IsCovered(Check.Standing, Point.X / 100.0, Point.Y / 100.0); };
	// 위를 지나는 건물이 바닥의 높이를 끌어올리지 않게 땅만 잰다.
	const auto GroundAt = [&](double X, double Y, double& OutZ) {
		if (SurfaceAt(X, Y, true, OutZ) || SurfaceAt(X, Y, false, OutZ))
		{
			return true;
		}
		if (IsOverFloor(Check.Site.TransformPosition(FVector(X, Y, 0.0))))
		{
			OutZ = *At.Height.Fixed * 100.0;
			return true;
		}
		return false;
	};

	constexpr double HalfTile = SiteTile / 2.0;
	TArray<FVector2D> Samples;
	const bool bHasPillars = HasFloor(Chosen) && Game.Catalog.Unlocked[static_cast<std::size_t>(Part::Pillar)];
	if (bHasPillars)
	{
		for (const double Offset : PillarOffsets(Chosen.DepthTiles * TileMeters + Chosen.ForecourtMeters))
		{
			const double X = Front + Offset * 100.0;
			Samples.AddUnique(FVector2D(X, PillarInset));
			Samples.AddUnique(FVector2D(X, Width - PillarInset));
		}
		for (const double Offset : PillarOffsets(Chosen.WidthTiles * TileMeters))
		{
			const double Y = Offset * 100.0;
			Samples.AddUnique(FVector2D(Front + PillarInset, Y));
			Samples.AddUnique(FVector2D(Depth - PillarInset, Y));
		}
	}
	const int32 PillarSpots = Samples.Num();
	for (int32 X = FMath::RoundToInt32(Front / HalfTile); X <= Chosen.DepthTiles * 2; ++X)
	{
		for (int32 Y = 0; Y <= Chosen.WidthTiles * 2; ++Y)
		{
			Samples.Add(FVector2D(FMath::Clamp(X * HalfTile, Front + EavesInset, Depth - EavesInset), FMath::Clamp(Y * HalfTile, EavesInset, Width - EavesInset)));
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
	Origin.Z = At.Height.Fixed ? *At.Height.Fixed * 100.0 : Highest + Clearance;
	Check.Ground = Highest;
	Check.Site.SetLocation(Origin);

	// 겹침 검사는 상자를 EdgeInset 만큼 줄여서 본다.
	constexpr double Eaves = EavesInset - EdgeInset;
	const double Allowed = MaxDropMeters(HasFloor(Chosen), bHasPillars) * 100.0;
	const double Underside = bHasPillars ? FMath::Min(0.0, Lowest - Origin.Z) : 0.0;
	const bool bStands = !Check.Standing.empty();
	const double Bottom = bStands ? 0.0 : Underside;
	// 플레이어에게서 먼 벨트는 충돌 검사에 닿지 않는다 → 벨트의 자리로도 견준다.
	const auto Blocks = [&](const FBox& Box) {
		const TOptional<FBlocker> Found = FindBlocker(*GetWorld(), Check.Site, Box);
		return Found ? Found : FindBeltBlocker(*GetWorld(), Check.Site, Box);
	};
	const TCHAR* Where = TEXT("본체");
	Check.Blocker = Blocks(FBox(FVector(Eaves, Eaves, Bottom), FVector(Depth - Eaves, Width - Eaves, HeightOf(Chosen))));
	if (!Check.Blocker && Front < 0.0)
	{
		Where = TEXT("앞마당");
		Check.Blocker = Blocks(FBox(FVector(Front + Eaves, Eaves, Bottom), FVector(Eaves, Width - Eaves, OpeningHeight)));
	}
	if (!Check.Blocker && bStands && Underside < 0.0)
	{
		Where = TEXT("바닥 아래");
		Check.Blocker = UnderfootBlocker(Check, FVector2D(Front, 0.0), FVector2D(Depth, Width), Underside);
	}
	// 겹침 검사는 상자를 줄여서 보므로, 바닥에 닿을 만큼 낮은 건물은 위에서 내려다보며 찾는다.
	for (int32 Index = 0; !Check.Blocker && Index < Samples.Num(); ++Index)
	{
		const FVector Point = Check.Site.TransformPosition(FVector(Samples[Index].X, Samples[Index].Y, 0.0));
		const double Low = IsOverFloor(Point) ? Origin.Z + JoinTolerance * 100.0 : Grounds[Index] - MachineClearance;
		const double High = Origin.Z + (Samples[Index].X < 0.0 ? OpeningHeight : HeightOf(Chosen));
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		FBlocker Found;
		if (Low < High && TraceSurface(FVector(Point.X, Point.Y, High), FVector(Point.X, Point.Y, Low), Hit, Surface, false, &Found) && Surface == ESurface::Building)
		{
			Where = Samples[Index].X < 0.0 ? TEXT("앞마당") : TEXT("본체");
			Check.Blocker = Found;
		}
	}
	if (Check.Blocker)
	{
		Where = Check.Blocker->Bounds.IsValid && Check.Blocker->Bounds.Max.Z <= Origin.Z + JoinTolerance * 100.0 ? TEXT("바닥 아래") : Where;
		Check.Problem = FString::Printf(TEXT("다른 건물과 겹칩니다: %s (%s)."), *Check.Blocker->Name, Where) + (Check.Blocker->bFoundation && HasFloor(Chosen) ? TEXT(" 토대는 칸, 방향, 높이가 공장과 맞아야 합니다.") : TEXT(""));
	}
	else if (Highest > Origin.Z)
	{
		Check.Problem = TEXT("땅이 바닥보다 높습니다.");
	}
	else if (Origin.Z - Clearance - Lowest > Allowed)
	{
		Check.Problem = FString::Printf(TEXT("바닥과 땅의 높이 차가 %.1fm 입니다. %.0fm 까지 지을 수 있습니다."), (Origin.Z - Clearance - Lowest) / 100.0, Allowed / 100.0) + (HasFloor(Chosen) ? TEXT("") : TEXT(" 토대를 깔고 그 위를 가리키거나 건물이나 토대를 포함해 보세요."));
	}

	const auto IsStripBlocked = [&](double FromX, double ToX) {
		return OverlapsBuilding(*GetWorld(), Check.Site, FBox(FVector(FromX, Eaves, 0.0), FVector(ToX, Width - Eaves, HeightOf(Chosen))));
	};
	const bool bFrontBlocked = IsStripBlocked(-PierReach - EdgeInset, 0.0);
	if (bFrontBlocked || IsStripBlocked(Depth, Depth + PierReach + EdgeInset))
	{
		Check.BlockedDecor.push_back(Decor::Piers);
	}
	if (bFrontBlocked)
	{
		Check.BlockedDecor.push_back(Decor::Sign);
	}
	const double FacadeReach = Facades()[Request.Facade].Reach * 100.0;
	const auto AreSidesBlocked = [&](double Reach, double FromZ) {
		const auto IsBlocked = [&](double FromY, double ToY) { return OverlapsBuilding(*GetWorld(), Check.Site, FBox(FVector(0.0, FromY, FromZ), FVector(Depth, ToY, HeightOf(Chosen)))); };
		return IsBlocked(-Reach - EdgeInset, 0.0) || IsBlocked(Width, Width + Reach + EdgeInset);
	};
	if (FacadeReach > 0.0 && AreSidesBlocked(FacadeReach, 0.0))
	{
		Check.BlockedDecor.push_back(Decor::Facade);
	}
	if (Facades()[Request.Facade].HasLights && AreSidesBlocked(FloodlightReach * 100.0, (EavesOf(Chosen) - FloodlightDrop) * 100.0))
	{
		Check.BlockedDecor.push_back(Decor::Floodlights);
	}
	const double CanopyLeft = CanopyY(static_cast<std::size_t>(FMath::RoundToInt(Width / SiteTile))) * 100.0 - SiteTile / 2.0;
	if (OverlapsBuilding(*GetWorld(), Check.Site, FBox(FVector(-CanopyReach - EdgeInset, CanopyLeft, CanopyBottom), FVector(0.0, CanopyLeft + SiteTile, CanopyTop))))
	{
		Check.BlockedDecor.push_back(Decor::Canopy);
	}
	if (Front < 0.0 && IsYardBlocked(Check, Chosen))
	{
		Check.BlockedDecor.push_back(Decor::Containers);
	}

	TArray<FString> Advice;
	for (const bool bFront : {true, false})
	{
		TArray<FString> Names;
		for (const Connection& Link : Chosen.Connections)
		{
			const Vector& End = Link.From.Placement ? Link.To.Position : Link.From.Position;
			if ((Link.Kind != Part::Belt && Link.Kind != Part::Pipe) || (Link.From.Placement && Link.To.Placement) || (End.X < 0.0) != bFront)
			{
				continue;
			}
			const double Near = bFront ? Front - BeltReach : Depth;
			const FVector Middle(Near + BeltReach / 2.0, End.Y * 100.0, End.Z * 100.0);
			if (const TOptional<FBlocker> Found = Blocks(FBox::BuildAABB(Middle, FVector(BeltReach / 2.0))))
			{
				Names.AddUnique(Found->Name);
			}
		}
		if (!Names.IsEmpty())
		{
			Advice.Add(FString::Printf(TEXT("%s쪽 이을 자리에 걸린 것이 있습니다: %s"), bFront ? TEXT("앞") : TEXT("뒤"), *FString::Join(Names, TEXT(", "))));
		}
	}
	if (HasFloor(Chosen) && Request.WithBuilding)
	{
		double Z = 0.0;
		const std::optional<double> Door = SurfaceAt(Front - DoorDistance, Width - HalfTile, false, Z) ? std::optional<double>(Z / 100.0) : std::nullopt;
		if (NeedsSteps(Origin.Z / 100.0, Door))
		{
			Advice.Add(Door ? FString::Printf(TEXT("입구 앞이 %.1fm 낮습니다. 계단이나 경사로가 필요합니다."), Origin.Z / 100.0 - *Door) : FString(TEXT("입구 앞에 땅이 없습니다. 계단이나 경사로가 필요합니다.")));
		}
	}
	Check.Advice = FString::Join(Advice, TEXT("\n"));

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
	return {Chosen.DepthTiles * TileMeters + Chosen.ForecourtMeters, Chosen.WidthTiles * TileMeters};
}

Plan AArchitectActor::ChosenPlan() const
{
	std::vector<std::size_t> Covered = Current.CoveredWalls;
	Covered.insert(Covered.end(), Current.CoveredFloors.begin(), Current.CoveredFloors.end());
	const Plan Decorated = Decorate(WithoutPlacements(std::get<Plan>(Result), Covered), Request, Game.Catalog, Owned(), Current.Pillars.Num(), Current.BlockedDecor);
	return WithoutPlacements(Decorated, FloorsCoveredIn(Decorated));
}

std::vector<std::size_t> AArchitectActor::FloorsCoveredIn(const Plan& Chosen) const
{
	return Current.Standing.empty() ? std::vector<std::size_t>() : CoveredFloors(Chosen, LocalFloors(Spot.Pose, Current.Standing), *Spot.Height.Fixed);
}

void AArchitectActor::MoveTo(const FSpot& Next)
{
	Spot = Next;
	const FString Before = Current.Blocker ? Current.Blocker->Detail : FString();
	Current = CheckSite(Spot);
	if (Current.Blocker && Current.Blocker->Detail != Before)
	{
		Step(TEXT("site blocked by ") + Current.Blocker->Detail);
	}
	Current.CoveredWalls = CoveredWalls(*GetWorld(), Game, std::get<Plan>(Result), Current.Site);
	Current.CoveredFloors = FloorsCoveredIn(std::get<Plan>(Result));
}

AArchitectActor::FSpot AArchitectActor::FindSpot(const FVector& Aim)
{
	const SiteSize Size = SizeOfSite();
	const double Forecourt = std::get<Plan>(Result).ForecourtMeters;
	FSpot Found;
	Found.NearZ = Aim.Z;
	Found.Pose = PoseFromFront(Aim.X / 100.0, Aim.Y / 100.0, BaseYaw + Turns * 90.0, Size);
	ScanFloors(Aim);
	const std::optional<FloorSnap> Under = StandOnFloor(Found.Pose, Size, Floors, {Aim.X / 100.0, Aim.Y / 100.0, Aim.Z / 100.0});
	if (FSlateApplication::Get().GetModifierKeys().IsControlDown())
	{
		Found.Pose = MoveAhead(SnapToGrid(Found.Pose), Forecourt);
		Found.Height.Fixed = Under ? std::optional<double>(Under->Top) : std::nullopt;
		Found.Snap = ESnap::Grid;
		return Found;
	}
	if (HasFloor(std::get<Plan>(Result)))
	{
		if (const std::optional<FloorSnap> Snapped = SnapToFloors(Found.Pose, Aim.Z / 100.0, Size, Floors))
		{
			Found.Pose = MoveAhead(Snapped->Pose, Forecourt);
			Found.Height.Fixed = Snapped->Top;
			Found.Snap = ESnap::Floor;
			return Found;
		}
	}
	if (Under)
	{
		Found.Pose = MoveAhead(Under->Pose, Forecourt);
		Found.Height.Fixed = Under->Top;
		Found.Snap = ESnap::Floor;
		return Found;
	}
	Found.Pose = MoveAhead(PoseFromFront(FMath::GridSnap(Aim.X, 100.0) / 100.0, FMath::GridSnap(Aim.Y, 100.0) / 100.0, Found.Pose.Yaw, Size), Forecourt);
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
		if (!Current.bHasSite || bMoved || Next.Height.Fixed != Spot.Height.Fixed || FMath::Abs(Next.NearZ - Spot.NearZ) > 100.0)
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
	NextFloorScan = 0.0;
	if (!CanPlace())
	{
		StopPreview();
		Notify(NoticeKind::Warning, TEXT("미리보기를 닫았습니다"), WhyBlocked());
		return false;
	}
	MoveTo(Spot);
	const Plan Chosen = ChosenPlan();
	ShortageText = DescribeShortage(Chosen);
	TArray<FString> Dropped = {DroppedDecor(Game, Chosen, DecorState::Short), DroppedDecor(Game, Chosen, DecorState::Blocked)};
	Dropped.RemoveAll([](const FString& Line) { return Line.IsEmpty(); });
	DecorText = FString::Join(Dropped, TEXT("\n"));
	bHasCanopy = Has(Chosen, Decor::Canopy);
	bHasContainers = Has(Chosen, Decor::Containers);
	FacadeBeams = Chosen.Beams;
	std::erase_if(FacadeBeams, [](const BeamLine& Beam) { return Beam.Kind == Part::YellowLine; });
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
		// 폐기물은 앞벽으로 나간다.
		const FVector Far = Near + FVector(End.X < 0.0 ? -500.0 : 500.0, 0, 0);
		Lines->DrawDirectionalArrow(Site.TransformPosition(bInlet ? Far : Near), Site.TransformPosition(bInlet ? Near : Far), 120.0f, bInlet ? FLinearColor(1.0f, 0.5f, 0.0f) : FLinearColor::Green, Life, SDPG_World, Thick);
	}
	if (HasFloor(Chosen) && Request.WithBuilding)
	{
		const double Left = Size.Y - SiteTile;
		const FVector Corners[] = {{0, Left, 0}, {0, Left, SiteTile}, {0, Size.Y, SiteTile}, {0, Size.Y, 0}};
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Lines->DrawLine(Site.TransformPosition(Corners[Index]), Site.TransformPosition(Corners[Index + 1]), FLinearColor::White, SDPG_World, Thick, Life);
		}
	}
	if (Current.Blocker && Current.Blocker->Bounds.IsValid)
	{
		constexpr double Around = 10.0;
		Lines->DrawBox(Current.Blocker->Bounds.GetCenter(), Current.Blocker->Bounds.GetExtent() + FVector(Around), FQuat::Identity, FLinearColor::Yellow, Life, SDPG_World, Thick);
	}
	const std::vector<Decor>& Blocked = Current.BlockedDecor;
	if (bHasCanopy && std::find(Blocked.begin(), Blocked.end(), Decor::Canopy) == Blocked.end())
	{
		const FVector Center(-CanopyReach / 2.0, CanopyY(static_cast<std::size_t>(FMath::RoundToInt(Size.Y / SiteTile))) * 100.0, (CanopyBottom + CanopyTop) / 2.0);
		Lines->DrawBox(Site.TransformPosition(Center), FVector(CanopyReach / 2.0, SiteTile / 2.0, 25.0), Site.GetRotation(), Color, Life, SDPG_World, Thick / 3);
	}
	const auto Outline = [&](const FVector& Low, const FVector& High) { Lines->DrawBox(Site.TransformPosition((Low + High) / 2.0), (High - Low) / 2.0, Site.GetRotation(), Color, Life, SDPG_World, Thick / 3); };
	if (Chosen.ForecourtMeters > 0.0)
	{
		Outline(FVector(-Chosen.ForecourtMeters * 100.0, 0.0, -FloorThickness), FVector(0.0, Size.Y, 0.0));
	}
	if (bHasContainers && std::find(Blocked.begin(), Blocked.end(), Decor::Containers) == Blocked.end())
	{
		const ContainerSpace Space = ContainerSpaceOf(Chosen);
		Outline(FVector(-ContainerStackMeters * 100.0, Size.Y, 0.0), FVector(Space.Back * 100.0, Size.Y + Space.Across * 100.0, Space.High * 100.0));
	}
	for (const BeamLine& Beam : FacadeBeams)
	{
		if (std::find(Blocked.begin(), Blocked.end(), Decor::Facade) == Blocked.end())
		{
			Lines->DrawLine(Site.TransformPosition(FVector(Beam.From.X, Beam.From.Y, Beam.From.Z) * 100.0), Site.TransformPosition(FVector(Beam.To.X, Beam.To.Y, Beam.To.Z) * 100.0), Color, SDPG_World, Thick / 3, Life);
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
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Chosen, Current.Site, Current.Pillars, BuildingBundle);
	StopPreview();
	if (!Outcome.bSucceeded)
	{
		UndoBuild(Outcome);
		return;
	}
	Game.Consume(*Character, Cost);
	CountBuilt(Chosen);
	const OutsideBelts Belts = OutsideBeltsOf(Chosen);
	if (Request.Item == Product::FuelPower)
	{
		Notify(NoticeKind::Success, TEXT("발전소를 지었습니다"), FString::Printf(TEXT("%s 파이프(분당 %s m³)를 연결해 주세요. 전기는 건물 안 전봇대에서 가져갑니다."), *Game.RawNameOf(Request).ToString(), *Tidy(Chosen.OrePerMinute)));
		return;
	}
	if (Request.Item == Product::BiomassPower && Request.MakesParts)
	{
		Notify(NoticeKind::Success, TEXT("발전소를 지었습니다"), FString::Printf(TEXT("%s 벨트 %d개(최대 분당 %s개)를 연결해 주세요. %s"), *Game.RawNameOf(Request).ToString(), Belts.Ore, *Tidy(Chosen.OrePerMinute), *FirstFuelAdvice()));
		return;
	}
	if (Request.Item == Product::BiomassPower)
	{
		Notify(NoticeKind::Success, TEXT("발전소를 지었습니다"), FString::Printf(TEXT("%s 벨트(최대 분당 %s개)를 연결해 주세요. 전기는 건물 안 전봇대에서 가져갑니다."), *Game.RawNameOf(Request).ToString(), *Tidy(Chosen.OrePerMinute)));
		return;
	}
	if (MakesPower(Request.Item))
	{
		const FString FuelBelts = Belts.Ore > 1 ? FString::Printf(TEXT(" %d개(합계 분당 %s개)"), Belts.Ore, *Tidy(Chosen.OrePerMinute)) : FString::Printf(TEXT("(분당 %s개)"), *Tidy(Chosen.OrePerMinute));
		Notify(NoticeKind::Success, TEXT("발전소를 지었습니다"), FString::Printf(TEXT("%s 벨트%s와 %s 파이프(분당 %s m³)를 연결해 주세요. 전기는 건물 안 전봇대에서 가져갑니다."), *Game.RawNameOf(Request).ToString(), *FuelBelts, *Game.SecondRawNameOf(Request).ToString(), *Tidy(Chosen.SecondOrePerMinute)) + (Chosen.BeltGrade > 0 ? TEXT(" ") + FasterBeltAdvice(Chosen.BeltGrade) : FString()) + (Request.Item == Product::NuclearPower ? TEXT(" ") + NuclearAdvice(Game, Request, Chosen) : FString()));
		return;
	}
	if (Stores(Request.Item))
	{
		const FString Each = Belts.Ore > 1 ? FString::Printf(TEXT("앞쪽 벨트 %d개에 저마다 다른 물건을 이을 수 있습니다. 같은 줄의 뒤쪽 벨트로 나옵니다."), Belts.Ore) : FString(TEXT("앞쪽 벨트에 물건을 이으면 뒤쪽 벨트로 나옵니다."));
		Notify(NoticeKind::Success, TEXT("창고를 지었습니다"), Each + TEXT(" ") + StorageBeltAdvice(Chosen.BeltGrade));
		return;
	}
	const FString Unboosted = WhyNotBoosted(Chosen);
	const FString Byproduct = ByproductAdvice(Game, Request, Chosen);
	const FString ProductBelts = (MakesFluid(Request.Item) ? FString::Printf(TEXT(" 제품은 뒤쪽 파이프 %d개로 나옵니다."), Belts.FluidOut) : Belts.Product > 1 ? FString::Printf(TEXT(" 제품은 벨트 %d개로 나옵니다."), Belts.Product) : FString()) + (Chosen.BeltGrade > 0 ? TEXT(" ") + FasterBeltAdvice(Chosen.BeltGrade) : FString()) + (Unboosted.IsEmpty() ? FString() : TEXT(" ") + Unboosted) + (Byproduct.IsEmpty() ? FString() : TEXT(" ") + Byproduct);
	const TArray<FRawNeed> Raws = RawNeeds(Game, Chosen);
	const TArray<FRawNeed> Inlets = InletNeeds(Game, Chosen);
	if (Raws.IsEmpty())
	{
		Notify(NoticeKind::Success, TEXT("공장을 지었습니다"), FString::Printf(TEXT("전력(%s MW)만 연결하면 재료 없이 만듭니다.%s"), *Tidy(Chosen.MaxMegawatts), *ProductBelts));
		return;
	}
	if (Belts.Water > 0)
	{
		const int32 SolidBelts = OnlyOf(Raws, false).Num() * Belts.Ore;
		const FString Solids = SolidBelts > 0 ? FString::Printf(TEXT("재료 %s의 벨트 %d개,"), *CountWord(Raws.Num()), SolidBelts) : Raws[0].Name;
		Notify(NoticeKind::Success, TEXT("공장을 지었습니다"), FString::Printf(TEXT("%s 파이프 %d개와 전력(%s MW)을 연결해 주세요. %s%s"), *Solids, Belts.Water, *Tidy(Chosen.MaxMegawatts), *PipedOrder(Inlets), *ProductBelts));
		return;
	}
	if (BuildsInside(Request) && Inlets.Num() > 1)
	{
		Notify(NoticeKind::Success, TEXT("공장을 지었습니다"), FString::Printf(TEXT("벨트 %d개와 전력(%s MW)을 연결해 주세요. %s%s"), Inlets.Num(), *Tidy(Chosen.MaxMegawatts), *InsideOrder(Inlets), *ProductBelts));
		return;
	}
	if (Inlets.Num() > 2)
	{
		const int32 Uneven = UnevenBeltsOf(Raws);
		const FString Each = Uneven > 0 ? FString::Printf(TEXT("모두 %d개와"), Uneven) : Raws[0].Belts > 1 ? FString::Printf(TEXT("%d개씩과"), Raws[0].Belts) : FString(TEXT("하나씩과"));
		Notify(NoticeKind::Success, TEXT("공장을 지었습니다"), FString::Printf(TEXT("재료 %s의 벨트 %s 전력(%s MW)을 연결해 주세요. %s%s"), *CountWord(Raws.Num()), *Each, *Tidy(Chosen.MaxMegawatts), *InletOrder(Inlets, Chosen.RepeatedStoreys), *ProductBelts));
		return;
	}
	if (Raws.Num() == 2)
	{
		const FString Each = Belts.Ore > 1 ? FString::Printf(TEXT("%d개씩(합계 분당 %s, %s개)"), Belts.Ore, *Tidy(Chosen.OrePerMinute), *Tidy(Chosen.SecondOrePerMinute)) : FString::Printf(TEXT("하나씩(분당 %s, %s개)"), *Tidy(Chosen.OrePerMinute), *Tidy(Chosen.SecondOrePerMinute));
		Notify(NoticeKind::Success, TEXT("공장을 지었습니다"), FString::Printf(TEXT("%s, %s 벨트 %s와 전력(%s MW)을 연결해 주세요. %s%s"), *Raws[0].Name, *Raws[1].Name, *Each, *Tidy(Chosen.MaxMegawatts), *InletOrder(Raws, Chosen.RepeatedStoreys), *ProductBelts));
		return;
	}
	const FString OreBelts = Belts.Ore > 1 ? FString::Printf(TEXT(" %d개(합계 분당 %s개)"), Belts.Ore, *Tidy(Chosen.OrePerMinute)) : FString::Printf(TEXT("(분당 %s개)"), *Tidy(Chosen.OrePerMinute));
	Notify(NoticeKind::Success, TEXT("공장을 지었습니다"), FString::Printf(TEXT("%s 벨트%s와 전력(%s MW)을 연결해 주세요.%s"), *Game.RawNameOf(Request).ToString(), *OreBelts, *Tidy(Chosen.MaxMegawatts), *ProductBelts));
}

FString AArchitectActor::FasterBeltAdvice(std::size_t Grade) const { return FString::Printf(TEXT("%s(분당 %s개) 이상으로 이어 주세요."), *Game.BeltOf(Grade).Name.ToString(), *Tidy(Game.Catalog.FasterBelts[Grade - 1].PerMinute)); }

FString AArchitectActor::StorageBeltAdvice(std::size_t Grade) const { return FString::Printf(TEXT("한 줄에 분당 %s개까지 지나갑니다."), *Tidy(BeltPerMinuteOf(Grade))); }

double AArchitectActor::BeltPerMinuteOf(std::size_t Grade) const { return Grade == 0 ? Game.Catalog.BeltPerMinute : Game.Catalog.FasterBelts[Grade - 1].PerMinute; }

void AArchitectActor::UndoBuild(const FBuildOutcome& Outcome)
{
	Remove(*GetWorld(), Outcome.Built);
	Notify(NoticeKind::Error, TEXT("짓지 못했습니다"), TEXT("놓던 건물을 모두 되돌리고 있습니다. 재료는 쓰지 않았습니다."));

	// 해체는 몇 초에 걸쳐 끝난다.
	FTimerHandle Timer;
	GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this, Built = Outcome.Built] {
		const int32 Remaining = CountRemaining(*GetWorld(), Built);
		if (Remaining > 0)
		{
			Notify(NoticeKind::Error, FString::Printf(TEXT("되돌리지 못한 건물이 %d개 있습니다"), Remaining), TEXT("해체 도구로 직접 치워 주세요."));
		}
	}), SettleSeconds, false);
}

void AArchitectActor::Notify(NoticeKind Kind, const FString& Title, const FString& Body)
{
	Step(FString::Printf(TEXT("notice %s %s"), *Title, *Body));
	Notices.Push(Kind, *Title, *Body, GetWorld()->GetRealTimeSeconds());
}

void AArchitectActor::PickFeeder(Product Item)
{
	const Plan* Chosen = std::get_if<Plan>(&Result);
	if (Chosen == nullptr)
	{
		return;
	}
	const TArray<FRawNeed> Raws = RawNeeds(Game, *Chosen);
	if (const FRawNeed* Raw = Raws.FindByPredicate([&](const FRawNeed& One) { return MakerOf(Game, One) == Item; }))
	{
		Users.Add(Request);
		Request = FeederFor(Item, Raw->PerMinute, Request, Game.Catalog).Wanted;
		RefreshMenu();
	}
}

void AArchitectActor::LeaveFeeder()
{
	if (!Users.IsEmpty())
	{
		Request = Users.Pop();
		RefreshMenu();
	}
}

void AArchitectActor::SetProduct(Product Item)
{
	Users.Empty();
	Request.Item = Item;
	Request.InsideSteps = 0;
	Request.Boosted.clear();
	// 손에 든 것은 연료가 아니라 이파리와 나무라 만드는 쪽을 먼저 보인다.
	Request.MakesParts = Item == Product::BiomassPower;
	Replan();
	if (Request.MakesParts && std::holds_alternative<Locked>(Result))
	{
		Request.MakesParts = false;
		Replan();
	}
	Request.PerMinute = LineRate * 2.0 * StoreysToBuild();
	RefreshMenu();
}

void AArchitectActor::PickRecipe(RecipeKind Recipe) { Remake(WithRecipe(Request, Recipe)); }

void AArchitectActor::SetParts(bool bMade)
{
	FactoryArchitect::Request One = Request;
	One.MakesParts = bMade;
	Remake(One);
}

void AArchitectActor::SetInside(int32 Steps)
{
	Request.InsideSteps = Steps;
	Request.Boosted.clear();
	LimitRate();
	RefreshMenu();
}

void AArchitectActor::Remake(const FactoryArchitect::Request& Wanted)
{
	const Plan* Before = std::get_if<Plan>(&Result);
	const int32 Kept = Before != nullptr ? Before->Lines : FMath::RoundToInt32(Request.PerMinute / LineRate);
	Request = Wanted;
	Replan();
	Request.PerMinute = LineRate * FMath::Clamp(Kept, 1, MaxLinesOf(Request, Game.Catalog) * RepeatedStoreysOf(Request));
	RefreshMenu();
}

void AArchitectActor::ToggleBoost(RecipeKind Recipe)
{
	Request = WithBoost(Request, Recipe, !IsBoosted(Request, Recipe));
	LimitRate();
	RefreshMenu();
}

FBoostCard AArchitectActor::BoostCardOf(RecipeKind Recipe) const
{
	const TSubclassOf<UFGItemDescriptor>& Item = Game.Made[static_cast<std::size_t>(Recipe)];
	FBoostCard Card{static_cast<int32>(Recipe), UFGItemDescriptor::GetItemName(Item), UFGItemDescriptor::GetSmallIcon(Item), IsBoosted(Request, Recipe)};
	const PlanResult Boosted = MakePlan(WithBoost(Request, Recipe, true), Game.Catalog, EnoughShards(Game.Catalog));
	if (const Plan* On = std::get_if<Plan>(&Boosted))
	{
		int32 Shards = 0;
		for (const Placement& One : On->Placements)
		{
			Shards += One.Recipe == Recipe ? One.Shards : 0;
		}
		Card.Shards = FText::FromString(FString::Printf(TEXT("%s %d개"), *BoostItemName(), Shards));
		const TArray<FRawNeed> Raws = RawNeeds(Game, *On);
		const double Poured = TotalOf(OnlyOf(Raws, true));
		const double Carried = TotalOf(OnlyOf(Raws, false));
		TArray<FString> Amounts;
		if (Carried > 0.0)
		{
			Amounts.Add(Tidy(Carried) + TEXT("개"));
		}
		if (Poured > 0.0)
		{
			Amounts.Add(Tidy(Poured) + TEXT(" m³"));
		}
		Card.Effect = FText::FromString(FString::Printf(TEXT("원료 분당 %s, 전력 %s MW"), *FString::Join(Amounts, TEXT(" + ")), *Tidy(On->MaxMegawatts)));
	}
	return Card;
}

FString AArchitectActor::BoostItemName() const { return UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Game.Catalog.BoostItem)]).ToString(); }

FString AArchitectActor::WhyNotBoosted(const Plan& Chosen) const
{
	switch (Chosen.Boost)
	{
	case BoostState::Locked: return TEXT("생산 증폭기를 연구하지 않아 증폭하지 않습니다.");
	case BoostState::Short: return FString::Printf(TEXT("%s %d개가 모자라 증폭하지 않습니다. 최대 생산은 %s입니다."), *BoostItemName(), Chosen.MissingShards, *AmountText(Request.Item, Chosen.MaxPerMinute));
	default: return FString();
	}
}

FRecipeRow AArchitectActor::InsideRow() const
{
	FRecipeRow Row{FText::FromString(TEXT("재료")), nullptr, BuildsInside(Request) ? Request.InsideSteps : 0};
	FactoryArchitect::Request One = Request;
	One.InsideSteps = 0;
	const int32 Deepest = MaxFlowDepth(One, Game.Catalog);
	// 한 단계뿐이면 기존 배치와 넣는 재료가 같다.
	if (Deepest < 2)
	{
		return Row;
	}
	Row.Cards.Add(CardOf(One, 0, FText::FromString(TEXT("기본 배치"))));
	for (One.InsideSteps = 1; One.InsideSteps <= Deepest; ++One.InsideSteps)
	{
		TArray<FString> Names;
		for (const TSubclassOf<UFGItemDescriptor>& Item : Game.RawsOf(One))
		{
			Names.Add(UFGItemDescriptor::GetItemName(Item).ToString());
		}
		Row.Cards.Add(InsideCardOf(One, One.InsideSteps, FText::FromString(FString::Join(Names, TEXT(", ")))));
	}
	return Row;
}

FRecipeCard AArchitectActor::InsideCardOf(const FactoryArchitect::Request& One, int32 Choice, const FText& Name) const
{
	FRecipeCard Card{Choice, Name};
	if (const std::optional<StackPick> Flow = FlowFor(One, Game.Catalog))
	{
		Card.Rate = FText::FromString(FString::Printf(TEXT("기계 %d대"), Flow->Tree.Machines));
		TArray<FString> Raws;
		for (const ItemFlow& Raw : Flow->Tree.Outside)
		{
			Raws.Add(FString::Printf(TEXT("%s %s개"), *UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Raw.Item)]).ToString(), *Tidy(Raw.PerMinute)));
		}
		Card.Raw = FText::FromString(TEXT("분당 ") + FString::Join(Raws, TEXT(", ")));
	}
	else
	{
		Card.Rate = FText::FromString(TEXT("해제 필요"));
	}
	return Card;
}

int32 AArchitectActor::AddRecipeRows(const FactoryArchitect::Request& Wanted, FRecipeRow& PartsRow, TArray<FRecipeRow>& Rows) const
{
	if (CanChooseParts(Wanted) && !BuildsInside(Wanted))
	{
		const bool bPower = MakesPower(Wanted.Item);
		PartsRow = {FText::FromString(bPower ? TEXT("연료") : TEXT("부품")), nullptr, Wanted.MakesParts ? 1 : 0};
		for (const bool bMade : {false, true})
		{
			FactoryArchitect::Request One = Wanted;
			One.MakesParts = bMade;
			PartsRow.Cards.Add(CardOf(One, bMade ? 1 : 0, FText::FromString(!bMade ? TEXT("밖에서 받기") : bPower ? TEXT("이 발전소에서 만들기") : TEXT("이 공장에서 만들기"))));
		}
	}
	int32 Hidden = 0;
	for (const RecipeStep& Step : RecipeStepsOf(Wanted, Game.Catalog))
	{
		Hidden += static_cast<int32>(Step.Locked);
		if (Step.Choices.size() < 2)
		{
			continue;
		}
		const TSubclassOf<UFGItemDescriptor>& Item = Game.Made[static_cast<std::size_t>(Step.Chosen)];
		FRecipeRow& Row = Rows.Add_GetRef({UFGItemDescriptor::GetItemName(Item), UFGItemDescriptor::GetSmallIcon(Item), static_cast<int32>(Step.Chosen)});
		for (const RecipeKind Choice : Step.Choices)
		{
			Row.Cards.Add(CardOf(WithRecipe(Wanted, Choice), static_cast<int32>(Choice), Game.NameOf(Choice)));
		}
	}
	return Hidden;
}

FRecipeCard AArchitectActor::CardOf(FactoryArchitect::Request One, int32 Choice, const FText& Name) const
{
	if (BuildsInside(One))
	{
		return InsideCardOf(One, Choice, Name);
	}
	One.WithBuilding = false;
	One.Deck = false;
	One.PerMinute = SmallestRate;
	const PlanResult Line = MakePlan(One, Game.Catalog, EnoughShards(Game.Catalog));
	FRecipeCard Card{Choice, Name};
	if (const Plan* Single = std::get_if<Plan>(&Line))
	{
		Card.Rate = FText::FromString(MakesPower(One.Item) ? FString::Printf(TEXT("한 대에 %s MW"), *Tidy(Single->MaxPerMinute)) : TEXT("한 줄에 ") + AmountText(One.Item, Single->MaxPerMinute));
		TArray<FString> Raws;
		for (const FRawNeed& Raw : RawNeeds(Game, *Single))
		{
			Raws.Add(FString::Printf(TEXT("%s %s"), *Raw.Name, *AmountOf(Raw)));
		}
		Card.Raw = FText::FromString(Raws.IsEmpty() ? FString(TEXT("재료 없음")) : FString::Join(Raws, TEXT(", ")));
	}
	else if (const Locked* Missing = std::get_if<Locked>(&Line))
	{
		Card.Rate = FText::FromString(FString::Printf(TEXT("해제 필요: %s"), *Game.NameOf(Missing->Missing).ToString()));
	}
	return Card;
}

int32 AArchitectActor::StoreysToBuild() const { return StoreysOf(Request); }

void AArchitectActor::LimitRate() { Request.PerMinute = LimitedRate(Request, Game.Catalog); }

void AArchitectActor::RefreshMenu()
{
	Replan();
	if (OnPlan())
	{
		RefreshSupply();
	}
	if (Menu.IsValid())
	{
		Menu->Show(MenuState());
	}
}

UTexture2D* AArchitectActor::IconOf(ItemId Item) const { return UFGItemDescriptor::GetSmallIcon(Game.Items[static_cast<int32>(Item)]); }

FString AArchitectActor::WhyBlocked() const
{
	if (bFinding)
	{
		return TEXT("기계를 놓을 자리를 찾고 있습니다.");
	}
	if (const TooLarge* Limit = std::get_if<TooLarge>(&Result))
	{
		return FString::Printf(TEXT("너무 큽니다. %s까지 지을 수 있습니다."), *AmountText(Request.Item, Limit->MaxPerMinute));
	}
	if (const Locked* Missing = std::get_if<Locked>(&Result))
	{
		// 화면의 아래 줄에는 두 이름까지만 들어간다. 나머지는 목록에 나온다.
		const int32 Others = static_cast<int32>(Missing->Rest.size()) - 1;
		const FString Text = Others < 0 ? Game.LockedText(*Missing) : Game.NameOf(Missing->Missing).ToString() + TEXT(", ") + Game.NameOf(Missing->Rest[0]).ToString() + (Others > 0 ? FString::Printf(TEXT(" 외 %d가지"), Others) : FString());
		return FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Text);
	}
	return std::holds_alternative<InvalidRate>(Result) ? FString(Stores(Request.Item) ? TEXT("올바른 줄 수를 넣어 주세요.") : MakesPower(Request.Item) ? TEXT("올바른 발전량을 넣어 주세요.") : TEXT("올바른 생산량을 넣어 주세요.")) : FString();
}

FMenuState AArchitectActor::MenuState() const
{
	FMenuState State;
	const auto ProductCardOf = [&](Product Item) {
		FactoryArchitect::Request One = Request;
		One.Item = Item;
		One.PerMinute = SmallestRate;
		One.Storeys = 1;
		One.MakesParts = false;
		One.InsideSteps = 0;
		const TSubclassOf<UFGItemDescriptor> Descriptor = Game.ProductOf(Item);
		return FProductCard{Game.NameOf(Item), Descriptor ? UFGItemDescriptor::GetSmallIcon(Descriptor) : nullptr, std::holds_alternative<Locked>(MakePlan(One, Game.Catalog, {}))};
	};
	for (std::size_t Index = 0; Index < ProductCount; ++Index)
	{
		State.Products.Add(ProductCardOf(static_cast<Product>(Index)));
	}
	State.Storages = {ProductCardOf(Product::SmallStorage), ProductCardOf(Product::LargeStorage)};
	State.Product = static_cast<int32>(Request.Item);
	State.Raw = Game.RawNameOf(Request);
	State.SecondRaw = Game.SecondRawNameOf(Request);
	State.Inside = InsideRow();
	State.LockedRecipes = AddRecipeRows(Request, State.Parts, State.Recipes);
	if (MakesPower(Request.Item))
	{
		TArray<FString> Fuels;
		for (std::size_t Index = 0; Index < RecipeCount; ++Index)
		{
			const RecipeKind Fuel = static_cast<RecipeKind>(Index);
			if (IsAlternate(Fuel) && FactsOf(Fuel).Base == FactsOf(RecipeOf(Request)).Base && !Game.Catalog.Recipes[Index] && Game.Used[Index])
			{
				const FString Where = Game.Guide.Where({Game.Recipes[Index]});
				Fuels.Add(Game.NameOf(Fuel).ToString() + (Where.IsEmpty() ? FString() : FString::Printf(TEXT(" (%s)"), *Where)));
			}
		}
		State.LockedFuels = Fuels.IsEmpty() ? FText::GetEmpty() : FText::FromString(FString::Printf(TEXT("해제하면 고를 수 있는 연료: %s"), *FString::Join(Fuels, TEXT(", "))));
	}
	State.bBoostLocked = !Game.Catalog.BoostUnlocked;
	for (const RecipeKind Step : BoostStepsOf(Request, Game.Catalog))
	{
		State.Boosts.Add(BoostCardOf(Step));
	}
	if (const AFGCharacterPlayer* Player = GetCharacter(); Player != nullptr && !State.Boosts.IsEmpty())
	{
		State.BoostOwned = FText::FromString(FString::Printf(TEXT("가진 %s %d개"), *BoostItemName(), AmountIn(Game.Owned(*Player), Game.Catalog.BoostItem)));
	}
	State.PerMinute = Request.PerMinute;
	State.PerLine = LineRate;
	if (!Users.IsEmpty())
	{
		State.FeederOf = Game.NameOf(Users.Last().Item);
	}
	State.MaxLines = MaxLinesOf(Request, Game.Catalog);
	State.bWithBuilding = Request.WithBuilding;
	State.bDeck = Request.Deck && !Request.OwnGround && !Request.WithBuilding;
	State.Storeys = StoreysToBuild();
	State.MaxStoreys = MaxStoreysOf(Request);
	State.bPower = MakesPower(Request.Item);
	State.bStore = Stores(Request.Item);
	State.bFuelPower = Request.Item == Product::FuelPower;
	State.bNuclearPower = Request.Item == Product::NuclearPower;
	State.bBiomassPower = Request.Item == Product::BiomassPower;
	State.bMakesFuel = State.bBiomassPower && Request.MakesParts;
	State.StoreyMeters = StoreyMetersOf(Request);
	State.TopMeters = TopMetersOf(Request);
	if (BuildsInside(Request))
	{
		State.StoreyMeters = State.TopMeters = StackStoreyMetersOf(FlowRecipesOf(Request, Request.InsideSteps, Game.Catalog));
	}
	State.Style = Request.Style;
	State.Shape = Request.Shape;
	State.Facade = Request.Facade;
	State.Interior = Request.Interior;
	State.Entrance = Request.Entrance;
	const auto IsUsed = [&](Part Kind) { return !IsDecor(Kind) && !IsRoad(Kind) && (State.Storeys > 1 || (Kind != Part::Ramp && (Kind != Part::WideBeltWall || (State.bPower && !State.bFuelPower) || FactsOf(RecipeOf(Request)).Machine == Part::Blender || FactsOf(RecipeOf(Request)).Machine == Part::QuantumEncoder || FactsOf(RecipeOf(Request)).Machine == Part::Converter || FactsOf(RecipeOf(Request)).Machine == Part::Packager))); };
	for (std::size_t Style = 0; Style < Styles().size(); ++Style)
	{
		const std::vector<StylePart>& Parts = Styles()[Style].Parts;
		State.StyleLocked.Add(std::any_of(Parts.begin(), Parts.end(), [&](const StylePart& One) { return IsUsed(One.Kind) && !Game.Catalog.Unlocked[SlotOf(Style, One.Kind)]; }));
	}
	FillRoadMenu(State);
	FillPlanMenu(State);
	State.Blocked = FText::FromString(WhyBlocked());
	if (const Locked* Missing = std::get_if<Locked>(&Result); Missing != nullptr && !Missing->Rest.empty())
	{
		for (const LockedKind& One : FGameParts::AllOf(*Missing))
		{
			State.Unlocks.Add({Game.NameOf(One), FText::FromString(Game.Guide.Where({Game.UnlockerOf(One)}))});
		}
	}
	const Plan* Bare = std::get_if<Plan>(&Result);
	if (Bare == nullptr)
	{
		return State;
	}

	const Plan Decorated = Decorate(*Bare, Request, Game.Catalog, Owned(), 0);
	const Plan* Chosen = &Decorated;
	State.bPiers = Has(Decorated, Decor::Piers);
	State.bCanopy = Has(Decorated, Decor::Canopy);
	State.bSign = Has(Decorated, Decor::Sign);
	State.bSpires = Has(Decorated, Decor::Spires);
	State.bFacade = Has(Decorated, Decor::Facade);
	for (const Placement& Item : Chosen->Placements)
	{
		State.Smelters += Item.Kind == Part::Smelter ? 1 : 0;
		State.Constructors += Item.Kind == Part::Constructor ? 1 : 0;
		State.Assemblers += Item.Kind == Part::Assembler ? 1 : 0;
		State.Foundries += Item.Kind == Part::Foundry ? 1 : 0;
		State.Manufacturers += Item.Kind == Part::Manufacturer ? 1 : 0;
		State.Accelerators += Item.Kind == Part::ParticleAccelerator ? 1 : 0;
		State.Blenders += Item.Kind == Part::Blender ? 1 : 0;
		State.Refineries += Item.Kind == Part::OilRefinery ? 1 : 0;
		State.Encoders += Item.Kind == Part::QuantumEncoder ? 1 : 0;
		State.Converters += Item.Kind == Part::Converter ? 1 : 0;
		State.Packagers += Item.Kind == Part::Packager ? 1 : 0;
	}
	State.Lines = Chosen->Lines;
	State.BuiltStoreys = Chosen->Storeys;
	State.MaxPerMinute = Chosen->MaxPerMinute;
	const TArray<FRawNeed> Raws = RawNeeds(Game, *Chosen);
	const TArray<FRawNeed> Inlets = InletNeeds(Game, *Chosen);
	State.OrePerMinute = Raws.IsEmpty() ? 0.0 : Raws[0].PerMinute;
	State.SecondOrePerMinute = Raws.Num() > 1 ? Raws[1].PerMinute : 0.0;
	State.RawKinds = Raws.Num();
	State.FluidKinds = OnlyOf(Raws, true).Num();
	State.RawsPerMinute = TotalOf(OnlyOf(Raws, false));
	State.FluidsPerMinute = TotalOf(OnlyOf(Raws, true));
	State.Belts = OutsideBeltsOf(*Chosen);
	if (State.bStore)
	{
		State.Slots = Chosen->Lines * Game.SlotsOf(Request.Item);
		State.BeltPerMinute = BeltPerMinuteOf(Chosen->BeltGrade);
	}
	else
	{
		State.Belts.Ore = Raws.IsEmpty() || Raws[0].bFluid ? 0 : Raws[0].Belts;
	}
	State.UnevenBelts = UnevenBeltsOf(OnlyOf(Raws, false));
	State.Megawatts = Chosen->MaxMegawatts;
	State.WidthTiles = Chosen->WidthTiles;
	State.DepthTiles = Chosen->DepthTiles;
	State.ForecourtMeters = Chosen->ForecourtMeters;
	State.HeightMeters = Chosen->HeightMeters;
	const AFGCharacterPlayer* Character = GetCharacter();
	const std::vector<ItemAmount> Have = Character != nullptr ? Game.Owned(*Character) : std::vector<ItemAmount>();
	State.bFree = Character != nullptr && Character->GetInventory() != nullptr && Character->GetInventory()->GetNoBuildCost();
	for (const ItemAmount& Cost : TotalCost(*Chosen, Game.Catalog, 0))
	{
		State.Materials.Add({UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Cost.Item)]), IconOf(Cost.Item), Cost.Amount, AmountIn(Have, Cost.Item)});
	}
	const auto Note = [&](const FString& Text) { State.Notes.Add(FText::FromString(Text)); };
	if (State.bPower)
	{
		State.Generators = Chosen->Lines;
		if (State.bFuelPower)
		{
			Note(FString::Printf(TEXT("%s 파이프를 건물 앞의 입구 하나에 이어 주세요. 물은 필요 없습니다."), *State.Raw.ToString()));
		}
		else if (State.bBiomassPower)
		{
			Note(TEXT("쓰는 전력만큼만 연료를 태웁니다. 물은 필요 없습니다."));
			if (Request.MakesParts)
			{
				Note(FirstFuelAdvice());
			}
			if (Request.WithBuilding && Facades()[Request.Facade].HasLights)
			{
				Note(TEXT("외벽 조명은 전력을 많이 써서 달지 않습니다."));
			}
		}
		else
		{
			State.Extractors = ExtractorsFor(Chosen->SecondOrePerMinute, Game.ExtractorPerMinute);
			Note(TEXT("물 추출기와 발전소까지의 파이프는 물가에 따로 놓아 주세요."));
			if (State.Belts.Ore > 1)
			{
				Note(FString::Printf(TEXT("%s 벨트 %d개를 건물 앞의 입구마다 이어 주세요."), *State.Raw.ToString(), State.Belts.Ore));
			}
			if (State.bNuclearPower)
			{
				State.WastePerMinute = Chosen->WastePerMinute;
				Note(NuclearAdvice(Game, Request, *Chosen));
			}
		}
	}
	else if (State.bStore)
	{
		Note(TEXT("줄끼리 이어지지 않아 줄마다 다른 물건을 넣을 수 있습니다."));
	}
	else if (State.Belts.Water > 0)
	{
		Note(PipedOrder(Inlets));
	}
	else if (Inlets.Num() > 1)
	{
		Note(BuildsInside(Request) ? InsideOrder(Inlets) : InletOrder(Inlets, Chosen->RepeatedStoreys));
	}
	if (BuildsInside(Request) && Chosen->Storeys < State.Storeys)
	{
		Note(FString::Printf(TEXT("층을 더 올려도 땅이 줄지 않아 %d층으로 짓습니다."), Chosen->Storeys));
	}
	if (const FString Text = ByproductAdvice(Game, Request, *Chosen); !Text.IsEmpty())
	{
		Note(Text);
	}
	FillFeeders(State, *Chosen);
	FillSupplies(State, *Chosen);
	if (const FString Text = WhyNotBoosted(*Chosen); !Text.IsEmpty())
	{
		Note(Text);
	}
	if (Chosen->BeltGrade > 0 && !State.bStore)
	{
		Note(FasterBeltAdvice(Chosen->BeltGrade));
	}
	if (const int32 Need = Game.ElevatorNeed(*GetWorld(), Request.Item); Need > 0)
	{
		Note(FString::Printf(TEXT("우주 엘리베이터에 %s개 더 필요합니다. 최대 생산으로 약 %s 걸립니다."), *Grouped(Need), *Duration(MinutesToMake(Need, Chosen->MaxPerMinute))));
	}
	if (Chosen->WindowsReplaced)
	{
		Note(TEXT("창문 재료가 부족해 기본 벽으로 짓습니다."));
	}
	if (!Decorated.Substituted.empty())
	{
		Note(FString::Printf(TEXT("해제하지 않아 %s 부품으로 대신합니다: %s"), Styles().front().Name, *Game.LockedText(Decorated.Substituted, Request.Style)));
	}
	if (!Chosen->Missing.empty())
	{
		Note(FString::Printf(TEXT("%s: %s"), HasFloor(*Chosen) || Chosen->Storeys > 1 ? TEXT("해제하지 않아 빠지는 건물 부품") : TEXT("건물 없이 설비만 짓습니다. 해제하지 않은 부품"), *Game.LockedText(Chosen->Missing)));
	}
	for (const DecorState Why : {DecorState::Locked, DecorState::Short})
	{
		if (const FString Text = DroppedDecor(Game, Decorated, Why); !Text.IsEmpty())
		{
			Note(Text);
		}
	}
	return State;
}

void AArchitectActor::FillFeeders(FMenuState& State, const Plan& Chosen) const
{
	for (const FRawNeed& Raw : RawNeeds(Game, Chosen))
	{
		if (const std::optional<Product> Item = MakerOf(Game, Raw))
		{
			State.Feeders.Add({static_cast<int32>(*Item), FText::FromString(Raw.Name), UFGItemDescriptor::GetSmallIcon(Raw.Item), Raw.PerMinute, FeederFor(*Item, Raw.PerMinute, Request, Game.Catalog).Factories});
		}
	}
}

void AArchitectActor::FillSupplies(FMenuState& State, const Plan& Chosen) const
{
	const auto GradeOf = [](const FText& Name) {
		const FString Text = Name.ToString();
		int32 Space = INDEX_NONE;
		return Text.FindLastChar(TEXT(' '), Space) ? Text.RightChop(Space + 1) : Text;
	};
	const auto AddRaw = [&](TSubclassOf<UFGItemDescriptor> Item, double PerMinute) {
		if (PerMinute <= 0.0 || !FGameParts::IsMined(Item))
		{
			return;
		}
		FSupplyRow Row{UFGItemDescriptor::GetItemName(Item)};
		for (const FNodePurity& Purity : Game.Purities)
		{
			const std::optional<NodeSupply> Supply = SupplyFrom(PerMinute, Purity.Speed, Game.Catalog);
			if (!Supply)
			{
				State.SupplyNote = FText::FromString(FString::Printf(TEXT("채굴기를 해제하면 원료를 캘 광맥의 수를 알려 드립니다.%s"), *Game.MinerHint()));
				return;
			}
			Row.Cells.Add({FText::FromString(FString::Printf(TEXT("%d곳 · %s"), Supply->Nodes, *GradeOf(Game.Miners[static_cast<int32>(Supply->Miner)].Name))), FText::FromString(FString::Printf(TEXT("벨트 %s"), *GradeOf(Game.BeltOf(Supply->Belt).Name)))});
		}
		if (!Row.Cells.IsEmpty())
		{
			State.Supplies.Add(MoveTemp(Row));
		}
	};
	for (const FNodePurity& Purity : Game.Purities)
	{
		State.SupplyPurities.Add(Purity.Name);
	}
	for (const FRawNeed& Raw : RawNeeds(Game, Chosen))
	{
		AddRaw(Raw.Item, Raw.PerMinute);
	}
}

FString AArchitectActor::DescribeShortage(const Plan& Chosen) const
{
	FString Text;
	for (const ItemAmount& Item : Shortage(TotalCost(Chosen, Game.Catalog, Current.Pillars.Num()), Owned()))
	{
		Text += FString::Printf(TEXT("%s%s %s개"), Text.IsEmpty() ? TEXT("") : TEXT(", "), *UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Item.Item)]).ToString(), *Grouped(Item.Amount));
	}
	return Text;
}

FHudState AArchitectActor::HudState() const
{
	if (Mode == EMode::Road)
	{
		return RoadHudState();
	}
	FHudState State;
	State.bPlacing = Mode == EMode::Preview;
	if (!State.bPlacing)
	{
		return State;
	}
	const Plan* Shown = std::get_if<Plan>(&Result);
	State.Title = FText::FromString(FString::Printf(TEXT("%s %s"), *Game.NameOf(Request.Item).ToString(), *AmountText(Request.Item, Shown != nullptr && Shown->Boost == BoostState::Short ? FMath::Min(Request.PerMinute, Shown->MaxPerMinute) : Request.PerMinute)));
	State.bLocked = bLocked;
	if (!bAiming)
	{
		return State;
	}
	const FString Raised = Spot.Height.Raised == 0.0 ? FString() : FString::Printf(TEXT(" · %s m %s"), *Tidy(FMath::Abs(Spot.Height.Raised)), Spot.Height.Raised > 0.0 ? TEXT("올림") : TEXT("내림"));
	State.Snap = FText::FromString(bLocked ? TEXT("자리 고정됨") + Raised : Spot.Snap == ESnap::Floor ? TEXT("기존 토대에 맞춤") : Spot.Snap == ESnap::Grid ? TEXT("전체 격자에 맞춤") : TEXT(""));
	State.Placing = !Current.Problem.IsEmpty() ? EPlacing::Blocked : !ShortageText.IsEmpty() ? EPlacing::Short : EPlacing::Ready;
	State.Reason = FText::FromString(State.Placing == EPlacing::Blocked ? Current.Problem : ShortageText);
	const TCHAR* Break = Current.Advice.IsEmpty() || DecorText.IsEmpty() ? TEXT("") : TEXT("\n");
	State.Advice = FText::FromString(State.Placing == EPlacing::Blocked ? FString() : Current.Advice + Break + DecorText);
	return State;
}

TSharedRef<SArchitectMenu> AArchitectActor::MakeMenu()
{
	const TWeakObjectPtr<AArchitectActor> Self(this);
	// 값을 바꾼 뒤 화면을 다시 채운다.
	const auto Change = [Self](auto Apply) {
		return [Self, Apply](auto Value) {
			if (Self.IsValid())
			{
				Apply(*Self, Value);
				Self->RefreshMenu();
			}
		};
	};
	FMenuActions Actions;
	Actions.PickProduct = [Self](int32 Index) {
		if (Self.IsValid())
		{
			Self->SetProduct(static_cast<Product>(Index));
		}
	};
	Actions.PickFeeder = [Self](int32 Index) {
		if (Self.IsValid())
		{
			Self->PickFeeder(static_cast<Product>(Index));
		}
	};
	Actions.LeaveFeeder = [Self] {
		if (Self.IsValid())
		{
			Self->LeaveFeeder();
		}
	};
	Actions.PickRecipe = [Self](int32 Recipe) {
		if (Self.IsValid())
		{
			Self->PickRecipe(static_cast<RecipeKind>(Recipe));
		}
	};
	Actions.SetParts = [Self](bool bMade) {
		if (Self.IsValid())
		{
			Self->SetParts(bMade);
		}
	};
	Actions.SetInside = [Self](int32 Steps) {
		if (Self.IsValid())
		{
			Self->SetInside(Steps);
		}
	};
	Actions.ToggleBoost = [Self](int32 Recipe) {
		if (Self.IsValid())
		{
			Self->ToggleBoost(static_cast<RecipeKind>(Recipe));
		}
	};
	Actions.SetRate = Change([](AArchitectActor& Actor, double Rate) {
		Actor.Request.PerMinute = Rate;
		Actor.Request.PerMinute = WholeRate(Actor.Request);
	});
	Actions.SetBuilding = Change([](AArchitectActor& Actor, bool bBuilding) {
		Actor.Request.WithBuilding = bBuilding;
		Actor.Request.Deck = false;
		Actor.Request.OwnGround = false;
		Actor.LimitRate();
	});
	Actions.SetDeck = Change([](AArchitectActor& Actor, bool bDeck) {
		Actor.Request.WithBuilding = false;
		Actor.Request.Deck = bDeck;
		Actor.Request.OwnGround = false;
		Actor.LimitRate();
	});
	Actions.PickStyle = Change([](AArchitectActor& Actor, std::size_t Style) { Actor.Request.Style = Style; });
	Actions.PickShape = Change([](AArchitectActor& Actor, std::size_t Shape) { Actor.Request.Shape = Shape; });
	Actions.PickFacade = Change([](AArchitectActor& Actor, std::size_t Facade) { Actor.Request.Facade = Facade; });
	Actions.PickInterior = Change([](AArchitectActor& Actor, std::size_t Interior) { Actor.Request.Interior = Interior; });
	Actions.PickEntrance = Change([](AArchitectActor& Actor, std::size_t Entrance) { Actor.Request.Entrance = Entrance; });
	Actions.PickStoreys = Change([](AArchitectActor& Actor, int32 Storeys) {
		Actor.Request.Storeys = Storeys;
		if (!Actor.Request.WithBuilding && (!Actor.Request.Deck || Actor.Request.OwnGround))
		{
			Actor.Request.Deck = Actor.Request.OwnGround = Storeys > 1;
		}
		Actor.LimitRate();
	});
	Actions.PickPage = Change([](AArchitectActor&, EMenuPage Wanted) { Page = Wanted; });
	Actions.SetRail = Change([](AArchitectActor&, const RailRequest& Wanted) { Rail = Wanted; });
	Actions.SetDock = Change([](AArchitectActor&, const DockRequest& Wanted) { Dock = Wanted; });
	Actions.SetRoad = Change([](AArchitectActor&, const RoadRequest& Wanted) { Road = Wanted; });
	Actions.Place = [Self] {
		if (Self.IsValid())
		{
			if (Self->OnPlan())
			{
				Self->PlaceFromSupply();
				return;
			}
			Page == EMenuPage::Factory ? Self->StartPreview() : Self->StartRoad();
		}
	};
	Actions.Dismantle = [Self] {
		if (Self.IsValid())
		{
			Self->StartDismantle();
		}
	};
	Actions.Close = [Self] {
		if (Self.IsValid())
		{
			Self->CloseMenu();
		}
	};
	BindPlan(Actions);
	return SNew(SArchitectMenu, Theme.ToSharedRef(), MenuState(), Actions);
}
