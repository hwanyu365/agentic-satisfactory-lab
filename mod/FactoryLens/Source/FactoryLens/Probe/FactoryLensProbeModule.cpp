#include "FactoryLensProbeModule.h"

#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableManufacturerVariablePower.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGRecipe.h"
#include "GameFramework/PlayerController.h"
#include "Resources/FGItemDescriptor.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogFactoryLensProbe, Log, All);

namespace
{
constexpr float PollIntervalSeconds = 0.25f;
constexpr double DumpIntervalSeconds = 5.0;
constexpr double TraceLengthCm = 5000.0;

template <typename T>
bool SizeMatches()
{
	const int32 Expected = static_cast<int32>(sizeof(T));
	const int32 Actual = T::StaticClass()->GetStructureSize();
	UE_LOG(LogFactoryLensProbe, Display, TEXT("layout %s header=%d game=%d %s"), *T::StaticClass()->GetName(), Expected, Actual,
		Expected == Actual ? TEXT("OK") : TEXT("MISMATCH"));
	return Expected == Actual;
}

// 게임이 등록한 오프셋으로 읽은 값이다. 헤더의 inline 접근자와 다르면 헤더의 멤버 배치가 게임과 다르다.
template <typename PropertyType, typename ValueType>
bool MatchesGameOffset(const UObject& Object, const TCHAR* Name, const ValueType& FromHeader)
{
	const PropertyType* Property = FindFProperty<PropertyType>(Object.GetClass(), Name);
	bool bMatches = false;
	if constexpr (std::is_same_v<PropertyType, FObjectPropertyBase>)
	{
		bMatches = Property != nullptr && Property->GetObjectPropertyValue_InContainer(&Object) == FromHeader;
	}
	else
	{
		bMatches = Property != nullptr && Property->GetPropertyValue_InContainer(&Object) == FromHeader;
	}
	if (!bMatches)
	{
		UE_LOG(LogFactoryLensProbe, Error, TEXT("offset %s.%s %s"), *Object.GetClass()->GetName(), Name,
			Property == nullptr ? TEXT("NOT_FOUND") : TEXT("MISMATCH"));
	}
	return bMatches;
}

bool OffsetsMatch(const AFGBuildableManufacturer& Building)
{
	bool bMatches = MatchesGameOffset<FFloatProperty>(Building, TEXT("mCurrentPotential"), Building.GetCurrentPotential());
	bMatches &= MatchesGameOffset<FFloatProperty>(Building, TEXT("mPendingPotential"), Building.GetPendingPotential());
	bMatches &= MatchesGameOffset<FFloatProperty>(Building, TEXT("mCurrentProductionBoost"), Building.GetCurrentProductionBoost());
	bMatches &= MatchesGameOffset<FFloatProperty>(Building, TEXT("mManufacturingSpeed"), Building.GetManufacturingSpeed());
	bMatches &= MatchesGameOffset<FBoolProperty>(Building, TEXT("mHasPower"), Building.HasPower());
	bMatches &= MatchesGameOffset<FBoolProperty>(Building, TEXT("mIsProductionPaused"), Building.IsProductionPaused());
	bMatches &= MatchesGameOffset<FObjectPropertyBase>(Building, TEXT("mInputInventory"), static_cast<UObject*>(Building.GetInputInventory()));
	bMatches &= MatchesGameOffset<FObjectPropertyBase>(Building, TEXT("mOutputInventory"), static_cast<UObject*>(Building.GetOutputInventory()));
	bMatches &= MatchesGameOffset<FObjectPropertyBase>(Building, TEXT("mPowerInfo"), static_cast<UObject*>(Building.GetPowerInfo()));
	bMatches &= MatchesGameOffset<FObjectPropertyBase>(Building, TEXT("mCurrentRecipe"), static_cast<UObject*>(Building.GetCurrentRecipe().Get()));
	return bMatches;
}

bool IsFluid(TSubclassOf<UFGItemDescriptor> Item)
{
	const EResourceForm Form = UFGItemDescriptor::GetForm(Item);
	return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}

FString ItemName(TSubclassOf<UFGItemDescriptor> Item)
{
	return Item ? UFGItemDescriptor::GetItemName(Item).ToString() : FString(TEXT("-"));
}

const TCHAR* StatusText(FactoryLens::BuildingStatus Status)
{
	switch (Status)
	{
	case FactoryLens::BuildingStatus::NoRecipe: return TEXT("레시피 없음");
	case FactoryLens::BuildingStatus::Paused: return TEXT("일시정지");
	case FactoryLens::BuildingStatus::FuseTriggered: return TEXT("퓨즈 차단");
	case FactoryLens::BuildingStatus::NoPower: return TEXT("전력 없음");
	case FactoryLens::BuildingStatus::Producing: return TEXT("생산 중");
	case FactoryLens::BuildingStatus::OutputFull: return TEXT("출력 가득 참");
	case FactoryLens::BuildingStatus::MissingInput: return TEXT("재료 부족");
	case FactoryLens::BuildingStatus::Restarting: return TEXT("재가동 대기");
	default: return TEXT("원인 불명");
	}
}

FactoryLens::RecipeItem ToRecipeItem(const FItemAmount& Amount)
{
	FactoryLens::RecipeItem Item;
	Item.Id = Amount.ItemClass ? Amount.ItemClass->GetUniqueID() : 0;
	Item.AmountPerCycle = Amount.Amount;
	Item.IsFluid = IsFluid(Amount.ItemClass);
	return Item;
}

FactoryLens::BuildingSnapshot ReadSnapshot(const AFGBuildableManufacturer& Building, const TArray<FItemAmount>& Ingredients, const TArray<FItemAmount>& Products)
{
	FactoryLens::BuildingSnapshot Snapshot;
	Snapshot.Id = Building.GetUniqueID();
	Snapshot.ManufacturingSpeed = Building.GetManufacturingSpeed();
	Snapshot.ClockMultiplier = Building.GetCurrentPotential();
	Snapshot.ProductionBoost = Building.GetCurrentProductionBoost();
	Snapshot.IsProducing = Building.IsProducing();
	Snapshot.IsPaused = Building.IsProductionPaused();
	Snapshot.HasPower = Building.HasPower();
	Snapshot.IsFuseTriggered = Building.GetPowerInfo() != nullptr && Building.GetPowerInfo()->IsFuseTriggered();

	if (!Building.GetCurrentRecipe())
	{
		return Snapshot;
	}

	FactoryLens::Recipe Recipe;
	Recipe.DurationSeconds = UFGRecipe::GetManufacturingDuration(Building.GetCurrentRecipe());
	const UFGInventoryComponent* Input = Building.GetInputInventory();
	for (const FItemAmount& Ingredient : Ingredients)
	{
		Recipe.Inputs.push_back({ToRecipeItem(Ingredient), Input != nullptr ? Input->GetNumItems(Ingredient.ItemClass) : 0});
	}

	const UFGInventoryComponent* Output = Building.GetOutputInventory();
	for (int32 Index = 0; Index < Products.Num(); ++Index)
	{
		FactoryLens::OutputItem Item;
		Item.Item = ToRecipeItem(Products[Index]);
		if (Output != nullptr)
		{
			Item.Stock = Output->GetNumItems(Products[Index].ItemClass);
			if (Output->IsValidIndex(Index))
			{
				Item.Capacity = Output->GetSlotSize(Index, Products[Index].ItemClass);
			}
		}
		Recipe.Outputs.push_back(Item);
	}
	Snapshot.CurrentRecipe = Recipe;
	return Snapshot;
}

FString DescribeSlots(const UFGInventoryComponent* Inventory, const TArray<FItemAmount>& Expected)
{
	if (Inventory == nullptr)
	{
		return TEXT("null");
	}

	TArray<FInventoryStack> Stacks;
	Inventory->GetInventoryStacks(Stacks, true);
	FString Result = FString::Printf(TEXT("size=%d"), Inventory->GetSizeLinear());
	for (int32 Index = 0; Index < Stacks.Num(); ++Index)
	{
		Result += FString::Printf(TEXT(" [%d] %s x%d allowed="), Index, *ItemName(Stacks[Index].Item.GetItemClass()), Stacks[Index].NumItems);
		for (int32 ItemIndex = 0; ItemIndex < Expected.Num(); ++ItemIndex)
		{
			const TSubclassOf<UFGItemDescriptor> Item = Expected[ItemIndex].ItemClass;
			if (Inventory->IsItemAllowed(Item, Index))
			{
				Result += FString::Printf(TEXT("%d(slot=%d) "), ItemIndex, Inventory->GetSlotSize(Index, Item));
			}
		}
	}
	return Result;
}

FString DescribeAmounts(const TArray<FItemAmount>& Amounts)
{
	FString Result;
	for (const FItemAmount& Amount : Amounts)
	{
		Result += FString::Printf(TEXT("%s x%d%s  "), *ItemName(Amount.ItemClass), Amount.Amount, IsFluid(Amount.ItemClass) ? TEXT("(fluid)") : TEXT(""));
	}
	return Result;
}

FString DescribeRates(const TArray<FItemAmount>& Amounts, const std::vector<FactoryLens::ItemRate>& Rates)
{
	FString Result;
	for (int32 Index = 0; Index < Amounts.Num() && Index < static_cast<int32>(Rates.size()); ++Index)
	{
		const FactoryLens::ItemRate& Rate = Rates[Index];
		Result += ItemName(Amounts[Index].ItemClass) + TEXT(" ");
		Result += Rate.PerMinute ? FString::Printf(TEXT("%.3f"), *Rate.PerMinute) : FString(TEXT("?"));
		Result += Rate.IsFluid ? TEXT(" m³/분  ") : TEXT("/분  ");
	}
	return Result;
}
}

UFactoryLensProbeModule::UFactoryLensProbeModule()
{
	bRootModule = true;
}

void UFactoryLensProbeModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	Super::DispatchLifecycleEvent(Phase);

	if (Phase == ELifecyclePhase::POST_INITIALIZATION)
	{
		Start();
	}
}

void UFactoryLensProbeModule::BeginDestroy()
{
	Stop();
	Super::BeginDestroy();
}

void UFactoryLensProbeModule::Start()
{
	UWorld* World = GetWorld();
	if (World == nullptr || World->GetNetMode() != NM_Standalone || World->GetGameViewport() == nullptr)
	{
		UE_LOG(LogFactoryLensProbe, Display, TEXT("probe skipped: not a single player game world"));
		return;
	}

	bool bLayoutMatches = SizeMatches<AFGBuildableFactory>();
	bLayoutMatches &= SizeMatches<AFGBuildableManufacturer>();
	bLayoutMatches &= SizeMatches<AFGCharacterPlayer>();
	bLayoutMatches &= SizeMatches<UFGInventoryComponent>();
	bLayoutMatches &= SizeMatches<UFGPowerInfoComponent>();
	bLayoutMatches &= SizeMatches<UFGRecipe>();
	if (!bLayoutMatches)
	{
		UE_LOG(LogFactoryLensProbe, Error, TEXT("probe disabled: game layout differs from headers"));
		return;
	}

	Overlay = SNew(SBox)
		.Visibility(EVisibility::HitTestInvisible)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(24.0f, 160.0f, 0.0f, 0.0f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f))
			.Padding(FMargin(12.0f))
			[
				SAssignNew(OverlayText, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
				.ColorAndOpacity(FLinearColor::White)
				.Text(FText::FromString(TEXT("FactoryLens 시험 모드")))
			]
		];
	World->GetGameViewport()->AddViewportWidgetContent(Overlay.ToSharedRef(), 10);
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(this, &UFactoryLensProbeModule::OnWorldCleanup);
	World->GetTimerManager().SetTimer(PollTimer, this, &UFactoryLensProbeModule::Poll, PollIntervalSeconds, true);
	UE_LOG(LogFactoryLensProbe, Display, TEXT("probe started"));
}

void UFactoryLensProbeModule::Stop()
{
	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	WorldCleanupHandle.Reset();
	if (Overlay.IsValid() && GEngine != nullptr && GEngine->GameViewport != nullptr)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	OverlayText.Reset();
	Overlay.Reset();
}

void UFactoryLensProbeModule::OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (World == GetWorld())
	{
		World->GetTimerManager().ClearTimer(PollTimer);
		Stop();
		UE_LOG(LogFactoryLensProbe, Display, TEXT("probe stopped"));
	}
}

void UFactoryLensProbeModule::Poll()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const AFGCharacterPlayer* Player = Controller != nullptr ? Cast<AFGCharacterPlayer>(Controller->GetPawn()) : nullptr;
	if (Player == nullptr || !OverlayText.IsValid())
	{
		return;
	}

	AActor* Usable = Player->GetBestUsableActor();
	if (!MatchesGameOffset<FObjectPropertyBase>(*Player, TEXT("mBestUsableActor"), static_cast<UObject*>(Usable)))
	{
		OverlayText->SetText(FText::FromString(TEXT("FactoryLens 시험 중단: 게임 버전 불일치")));
		GetWorld()->GetTimerManager().ClearTimer(PollTimer);
		return;
	}

	const FString AimText = DescribeAim(*Player);
	if (AimText != LastAimText)
	{
		LastAimText = AimText;
		UE_LOG(LogFactoryLensProbe, Display, TEXT("aim %s"), *AimText);
	}

	AFGBuildableManufacturer* Aimed = Cast<AFGBuildableManufacturer>(Usable);
	if (Aimed != nullptr && Aimed->IsA<AFGBuildableManufacturerVariablePower>())
	{
		Aimed = nullptr;
	}
	if (Aimed != nullptr && Aimed != LastBuilding.Get())
	{
		if (!OffsetsMatch(*Aimed))
		{
			OverlayText->SetText(FText::FromString(TEXT("FactoryLens 시험 중단: 게임 버전 불일치")));
			GetWorld()->GetTimerManager().ClearTimer(PollTimer);
			return;
		}
		UE_LOG(LogFactoryLensProbe, Display, TEXT("offsets OK %s"), *Aimed->GetName());
		LastBuilding = Aimed;
		LastStateKey.Reset();
	}

	if (const AFGBuildableManufacturer* Building = LastBuilding.Get())
	{
		ObserveBuilding(*Building, Building == Aimed, AimText);
		return;
	}
	if (LastBuilding.IsStale())
	{
		UE_LOG(LogFactoryLensProbe, Display, TEXT("target gone"));
		LastBuilding.Reset();
	}
	OverlayText->SetText(FText::FromString(TEXT("FactoryLens 시험 모드\n") + AimText));
}

FString UFactoryLensProbeModule::DescribeAim(const AFGCharacterPlayer& Player) const
{
	FVector Eye;
	FRotator Rotation;
	Player.GetController()->GetPlayerViewPoint(Eye, Rotation);
	FHitResult Hit;
	FCollisionQueryParams Params(FName(TEXT("FactoryLensProbe")), false, &Player);
	GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Rotation.Vector() * TraceLengthCm, ECC_Visibility, Params);

	const AActor* Usable = Player.GetBestUsableActor();
	const AActor* HitActor = Hit.GetActor();
	// 0.5 m 단위로 내려야 가만히 서 있을 때 같은 줄이 반복해서 남지 않는다.
	const double Meters = Hit.bBlockingHit ? FMath::FloorToDouble(Hit.Distance / 50.0) * 0.5 : -1.0;
	return FString::Printf(TEXT("use=%s trace=%s dist=%.1fm useDist=%.1fm buildGun=%d"),
		Usable != nullptr ? *Usable->GetClass()->GetName() : TEXT("-"),
		HitActor != nullptr ? *HitActor->GetClass()->GetName() : TEXT("-"),
		Meters, Player.GetUseDistance() / 100.0, Player.IsBuildGunEquipped() ? 1 : 0);
}

void UFactoryLensProbeModule::ObserveBuilding(const AFGBuildableManufacturer& Building, bool bAimed, const FString& AimText)
{
	const TSubclassOf<UFGRecipe> Recipe = Building.GetCurrentRecipe();
	TArray<FItemAmount> BaseIngredients;
	TArray<FItemAmount> Ingredients;
	TArray<FItemAmount> Products;
	if (Recipe)
	{
		const UFGRecipe* RecipeDefault = Recipe.GetDefaultObject();
		BaseIngredients = RecipeDefault->GetIngredients();
		Ingredients = RecipeDefault->GetIngredientsWithPartsCostMultiplier(GetWorld());
		Products = RecipeDefault->GetProducts();
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const FactoryLens::Diagnosis Diagnosis = Diagnoser.Diagnose(ReadSnapshot(Building, Ingredients, Products), Now);
	const UFGPowerInfoComponent* Power = Building.GetPowerInfo();

	FString Related;
	if (Diagnosis.RelatedItem)
	{
		for (const TArray<FItemAmount>* Amounts : {&Ingredients, &Products})
		{
			for (const FItemAmount& Amount : *Amounts)
			{
				if (Amount.ItemClass && Amount.ItemClass->GetUniqueID() == *Diagnosis.RelatedItem)
				{
					Related = TEXT(" (") + ItemName(Amount.ItemClass) + TEXT(")");
				}
			}
		}
	}

	const FString Status = StatusText(Diagnosis.Status) + Related;
	const FString Flags = FString::Printf(TEXT("producing=%d paused=%d power=%d/%d connected=%d fuse=%d indicator=%d"),
		Building.IsProducing(), Building.IsProductionPaused(), Building.HasPower(), Power != nullptr && Power->HasPower(),
		Power != nullptr && Power->IsConnected(), Power != nullptr && Power->IsFuseTriggered(), static_cast<int32>(Building.GetProductionIndicatorStatus()));
	const FString Clock = FString::Printf(TEXT("clock=%.4f->%.4f boost=%.4f->%.4f speed=%.3f"),
		Building.GetCurrentPotential(), Building.GetPendingPotential(), Building.GetCurrentProductionBoost(), Building.GetPendingProductionBoost(), Building.GetManufacturingSpeed());
	const FString Productivity = FString::Printf(TEXT("productivity=%.3f window=%.1fs"), Building.GetProductivity(), Building.GetProductivityMeasurementDuration());
	const FString Consumption = Power != nullptr
		? FString::Printf(TEXT("powerMW actual=%.3f target=%.3f"), Power->GetActualConsumption(), Power->GetTargetConsumption())
		: FString(TEXT("powerMW null"));
	const FString RecipeName = Recipe ? UFGRecipe::GetRecipeName(Recipe).ToString() : FString(TEXT("-"));
	const FString InputRates = DescribeRates(Ingredients, Diagnosis.InputRates);
	const FString OutputRates = DescribeRates(Products, Diagnosis.OutputRates);

	const FString StateKey = Building.GetName() + Status + Flags + Clock + RecipeName;
	const bool bChanged = StateKey != LastStateKey;
	if (bChanged || Now - LastDumpSeconds >= DumpIntervalSeconds)
	{
		LastStateKey = StateKey;
		LastDumpSeconds = Now;
		UE_LOG(LogFactoryLensProbe, Display, TEXT("%s t=%.2f %s [%s] status=%s"), bChanged ? TEXT("CHANGE") : TEXT("state"), Now, *Building.GetName(), *RecipeName, *Status);
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  %s progress=%.3f aimed=%d"), *Flags, Building.GetProductionProgress(), bAimed);
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  %s cycle=%.3f duration=%.3f"), *Clock, Building.GetProductionCycleTime(), Recipe ? UFGRecipe::GetManufacturingDuration(Recipe) : 0.0f);
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  %s | %s"), *Productivity, *Consumption);
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  in/cycle base: %s| applied: %s| rate: %s"), *DescribeAmounts(BaseIngredients), *DescribeAmounts(Ingredients), *InputRates);
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  out/cycle: %s| rate: %s"), *DescribeAmounts(Products), *OutputRates);
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  inSlots %s"), *DescribeSlots(Building.GetInputInventory(), Ingredients));
		UE_LOG(LogFactoryLensProbe, Display, TEXT("  outSlots %s fluidStack=%d"), *DescribeSlots(Building.GetOutputInventory(), Products), Building.GetScaledFluidStackSize());
	}

	OverlayText->SetText(FText::FromString(FString::Printf(
		TEXT("FactoryLens 시험 모드 %s\n%s · %s\n상태: %s\n입력: %s\n출력: %s\n가동률 %.1f%% · 전력 %.3f MW · 클럭 %.2f%%\n%s\n%s"),
		bAimed ? TEXT("[조준 중]") : TEXT("[마지막 건물]"), *Building.mDisplayName.ToString(), *RecipeName, *Status, *InputRates, *OutputRates,
		Building.GetProductivity() * 100.0f, Power != nullptr ? Power->GetActualConsumption() : 0.0f, Building.GetCurrentPotential() * 100.0f, *Flags, *AimText)));
}
