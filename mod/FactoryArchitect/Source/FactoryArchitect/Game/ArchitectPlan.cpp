#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "ArchitectActor.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGGameState.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectSupply
{
const TCHAR* Why(OutsideReason Reason)
{
	switch (Reason)
	{
	case OutsideReason::Mined: return TEXT("광맥");
	case OutsideReason::Water: return TEXT("물 추출기");
	case OutsideReason::Fluid: return TEXT("파이프");
	case OutsideReason::Locked: return TEXT("해제 필요");
	case OutsideReason::Loop: return TEXT("서로를 재료로 써서 따로 구하기");
	default: return TEXT("직접 구하기");
	}
}

bool IsPoured(TSubclassOf<UFGItemDescriptor> Item)
{
	const EResourceForm Form = UFGItemDescriptor::GetForm(Item);
	return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}

FText Say(const FString& Text) { return FText::FromString(Text); }
}

SupplyRequest AArchitectActor::SupplyWanted;
FString AArchitectActor::SupplyPath;
std::string AArchitectActor::SupplyText;
Product AArchitectActor::SupplyPick = Product::Count;

bool AArchitectActor::OnPlan() const { return Page == EMenuPage::Plan; }

bool AArchitectActor::CanPlan() const { return !Stores(Request.Item) && (std::holds_alternative<Plan>(Result) || std::holds_alternative<TooLarge>(Result)); }

FString AArchitectActor::SessionName() const
{
	const AFGGameState* State = GetWorld()->GetGameState<AFGGameState>();
	return State != nullptr ? State->GetSessionName() : FString();
}

void AArchitectActor::LoadSupply(const FString& Session)
{
	// 파일 이름에 쓸 수 없는 글자를 바꾸면 다른 세션과 같아질 수 있다.
	const FString Path = FPaths::ProjectSavedDir() / TEXT("FactoryArchitect/Plans") / FString::Printf(TEXT("%s-%08x.txt"), *FPaths::MakeValidFileName(Session, TEXT('_')), FCrc::StrCrc32(*Session));
	if (Path == SupplyPath)
	{
		return;
	}
	SupplyPath = Path;
	SupplyPick = Product::Count;
	FString Text;
	SupplyWanted = IFileManager::Get().FileExists(*Path) && FFileHelper::LoadFileToString(Text, *Path) ? ReadSupply(TCHAR_TO_UTF8(*Text)) : SupplyRequest();
	SupplyText = WriteSupply(SupplyWanted);
}

void AArchitectActor::SaveSupply()
{
	const std::string Text = WriteSupply(SupplyWanted);
	if (SupplyPath.IsEmpty() || Text == SupplyText)
	{
		return;
	}
	if (FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Text.c_str())), *SupplyPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		SupplyText = Text;
	}
	else
	{
		UE_LOG(LogFactoryArchitect, Warning, TEXT("could not save the plan to %s"), *SupplyPath);
	}
}

void AArchitectActor::RefreshSupply()
{
	SupplyRequest Asked = SupplyWanted;
	Asked.Built.clear();
	const std::string Key = WriteSupply(Asked) + std::to_string(Request.WithBuilding) + std::to_string(Request.Deck) + std::to_string(Request.OwnGround) + "," + std::to_string(Request.Style) + "," + std::to_string(Request.Shape);
	if (Key != SuppliedFor)
	{
		Supplied = PlanSupply(Asked, Request, Game.Catalog);
		SuppliedFor = Key;
	}
	if (PickedFactory() == nullptr)
	{
		const auto First = std::find_if(Supplied.Factories.begin(), Supplied.Factories.end(), [](const SupplyFactory& One) { return One.Factories > 0; });
		SupplyPick = First != Supplied.Factories.end() ? First->Wanted.Item : Supplied.Factories.empty() ? Product::Count : Supplied.Factories.front().Wanted.Item;
	}
}

const SupplyFactory* AArchitectActor::PickedFactory() const
{
	const auto Found = std::find_if(Supplied.Factories.begin(), Supplied.Factories.end(), [](const SupplyFactory& One) { return One.Wanted.Item == SupplyPick; });
	return Found != Supplied.Factories.end() ? &*Found : nullptr;
}

void AArchitectActor::AddToSupply()
{
	if (!CanPlan())
	{
		return;
	}
	AddGoal(SupplyWanted, Request);
	SupplyPick = Request.Item;
	Page = EMenuPage::Plan;
	SaveSupply();
	RefreshMenu();
}

void AArchitectActor::PlaceFromSupply()
{
	const SupplyFactory* Picked = PickedFactory();
	if (Picked == nullptr || Picked->Factories == 0)
	{
		return;
	}
	Users.Empty();
	Request = Picked->Wanted;
	Replan();
	StartPreview();
}

void AArchitectActor::CountBuilt(const Plan& Chosen)
{
	LoadSupply(SessionName());
	RefreshSupply();
	const bool bPlanned = std::any_of(Supplied.Factories.begin(), Supplied.Factories.end(), [](const SupplyFactory& One) { return One.Wanted.Item == Request.Item; });
	if (bPlanned)
	{
		SetAmount(SupplyWanted.Built, Request.Item, AmountOf(SupplyWanted.Built, Request.Item) + Chosen.MaxPerMinute);
		SaveSupply();
	}
}

void AArchitectActor::FillPlanMenu(FMenuState& State) const
{
	State.bCanPlan = CanPlan();
	if (!OnPlan())
	{
		return;
	}
	using ArchitectSupply::Say;
	FPlanMenu& Menued = State.Plan;
	const auto NameAt = [&](ItemId Item) { return UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Item)]); };
	const auto AmountAt = [&](ItemId Item, double PerMinute) { return Say(FString::Printf(TEXT("분당 %s%s"), *Tidy(PerMinute), ArchitectSupply::IsPoured(Game.Items[static_cast<int32>(Item)]) ? TEXT(" m³") : TEXT("개"))); };
	const auto PlannedName = [&](Product Item) { return MakesPower(Item) ? Say(Game.NameOf(Item).ToString() + TEXT(" (MW)")) : Game.NameOf(Item); };
	for (const std::vector<SupplyAmount>* Goals : {&SupplyWanted.Goals, &SupplyWanted.Power})
	{
		for (const SupplyAmount& Goal : *Goals)
		{
			Menued.Goals.Add({static_cast<int32>(Goal.Item), PlannedName(Goal.Item), UFGItemDescriptor::GetSmallIcon(Game.ProductOf(Goal.Item)), Goal.PerMinute});
		}
	}
	Menued.bSavesRaw = SupplyWanted.SavesRaw;
	Menued.bReuses = SupplyWanted.ReusesByproducts;
	Menued.bMeetsPower = SupplyWanted.MeetsPower;
	Menued.Plant = static_cast<int32>(SupplyWanted.Plant);
	if (Supplied.Matched == PowerMatch::Locked)
	{
		Menued.PowerNote = Say(FString::Printf(TEXT("%s을 먼저 해제해야 전력을 맞출 수 있습니다."), *Game.NameOf(SupplyWanted.Plant).ToString()));
	}
	else if (Supplied.Matched == PowerMatch::Endless)
	{
		Menued.PowerNote = Say(TEXT("연료를 만드는 전력이 너무 커서 발전소를 늘려도 전력이 맞지 않습니다. 목록에서 발전소의 연료를 바꾸거나 다른 발전소를 골라 주세요."));
	}
	for (const SupplyFactory& One : Supplied.Factories)
	{
		const Product Item = One.Wanted.Item;
		if (Item == SupplyPick)
		{
			Menued.Picked = Menued.Rows.Num();
		}
		Menued.Rows.Add({static_cast<int32>(Item), PlannedName(Item), UFGItemDescriptor::GetSmallIcon(Game.ProductOf(Item)), One.Factories, One.NeedPerMinute, One.MaxPerMinute, AmountOf(SupplyWanted.Stock, Item), AmountOf(SupplyWanted.Built, Item), One.ReusedPerMinute});
		Menued.Factories += One.Factories;
	}
	Menued.Megawatts = Supplied.Megawatts;
	Menued.Generated = Supplied.GeneratedMegawatts;
	for (const OutsideNeed& Need : Supplied.Outside)
	{
		const FString Where = Need.Why == OutsideReason::Locked && Need.Maker ? Game.Guide.Where({Game.Recipes[static_cast<std::size_t>(RecipeOf({*Need.Maker}))]}) : FString();
		Menued.Outside.Add({NameAt(Need.Item), IconOf(Need.Item), Need.Maker && MakesPower(*Need.Maker) ? Say(Tidy(Need.PerMinute) + TEXT(" MW")) : AmountAt(Need.Item, Need.PerMinute), Say(Where.IsEmpty() ? FString(ArchitectSupply::Why(Need.Why)) : FString::Printf(TEXT("%s · %s"), ArchitectSupply::Why(Need.Why), *Where)), Need.Why == OutsideReason::Locked});
	}
	for (const ByproductAmount& One : Supplied.Byproducts)
	{
		Menued.Byproducts.Add({NameAt(One.Item), IconOf(One.Item), AmountAt(One.Item, One.PerMinute), Say(One.ReusedPerMinute > 0.0 ? FString::Printf(TEXT("재료로 다시 씀 %s · 남으면 빼내기"), *Tidy(One.ReusedPerMinute)) : FString(TEXT("빼내기")))});
	}
	const AFGCharacterPlayer* Character = GetCharacter();
	const std::vector<ItemAmount> Have = Character != nullptr ? Game.Owned(*Character) : std::vector<ItemAmount>();
	for (const ItemAmount& Cost : Supplied.Cost)
	{
		const auto Held = std::find_if(Have.begin(), Have.end(), [&](const ItemAmount& One) { return One.Item == Cost.Item; });
		Menued.Materials.Add({NameAt(Cost.Item), IconOf(Cost.Item), Cost.Amount, Held != Have.end() ? Held->Amount : 0});
	}
	const SupplyFactory* Picked = PickedFactory();
	if (Picked == nullptr)
	{
		Menued.Blocked = Say(SupplyWanted.Goals.empty() && SupplyWanted.Power.empty() ? TEXT("먼저 목표를 담아 주세요.") : TEXT("목표를 만들 레시피나 기계를 먼저 해제해야 합니다."));
		return;
	}
	Menued.bPinned = std::any_of(SupplyWanted.Pins.begin(), SupplyWanted.Pins.end(), [](const SupplyPin& Pin) { return Pin.Item == SupplyPick; });
	AddRecipeRows(Picked->Wanted, Menued.Parts, Menued.Recipes);
	if (Picked->Factories == 0)
	{
		const bool bCovered = Picked->ReusedPerMinute + Picked->StockPerMinute >= Picked->NeedPerMinute * (1.0 - 1e-6);
		Menued.PickedFacts = Say(!bCovered ? TEXT("지을 부품을 먼저 해제해야 합니다") : Picked->ReusedPerMinute > 0.0 ? TEXT("부산물과 이미 만드는 양으로 충분합니다") : TEXT("이미 만드는 양으로 충분합니다"));
		Menued.Blocked = Say(FString::Printf(TEXT("%s. 다른 공장을 골라 주세요."), *Menued.PickedFacts.ToString()));
		return;
	}
	if (MakesPower(Picked->Wanted.Item))
	{
		Menued.PickedFacts = Say(FString::Printf(TEXT("한 채에 %s MW"), *Tidy(Picked->MaxPerMinute / Picked->Factories)));
		return;
	}
	const FString Storeys = Picked->Wanted.Storeys > 1 ? FString::Printf(TEXT(" · %d층"), Picked->Wanted.Storeys) : FString();
	Menued.PickedFacts = Say(FString::Printf(TEXT("한 채에 분당 %s%s%s · %s MW"), *Tidy(Picked->MaxPerMinute / Picked->Factories), MakesFluid(Picked->Wanted.Item) ? TEXT(" m³") : TEXT("개"), *Storeys, *Tidy(Picked->Megawatts / Picked->Factories)));
}

void AArchitectActor::BindPlan(FMenuActions& Actions)
{
	const TWeakObjectPtr<AArchitectActor> Self(this);
	const auto Change = [Self](auto Apply) {
		return [Self, Apply](auto... Values) {
			if (Self.IsValid())
			{
				Apply(Values...);
				Self->SaveSupply();
				Self->RefreshMenu();
			}
		};
	};
	Actions.AddToPlan = [Self] {
		if (Self.IsValid())
		{
			Self->AddToSupply();
		}
	};
	Actions.SetGoal = Change([](int32 Item, double PerMinute) { SetGoal(SupplyWanted, static_cast<Product>(Item), PerMinute); });
	Actions.SetStock = Change([](int32 Item, double PerMinute) { SetAmount(SupplyWanted.Stock, static_cast<Product>(Item), PerMinute); });
	Actions.ForgetBuilt = Change([](int32 Item) { SetAmount(SupplyWanted.Built, static_cast<Product>(Item), 0.0); });
	Actions.SetSavesRaw = Change([](bool bSaves) { SupplyWanted.SavesRaw = bSaves; });
	Actions.SetReuses = Change([](bool bReuses) { SupplyWanted.ReusesByproducts = bReuses; });
	Actions.SetMeetsPower = Change([](bool bMeets) { SupplyWanted.MeetsPower = bMeets; });
	// 연료를 바로 바꿀 수 있게 발전소를 골라 둔다.
	Actions.PickPlant = Change([](int32 Plant) { SupplyWanted.Plant = SupplyPick = static_cast<Product>(Plant); });
	Actions.PickPlanned = Change([](int32 Item) { SupplyPick = static_cast<Product>(Item); });
	Actions.PickPlanRecipe = Change([](int32 Recipe) { PinRecipe(SupplyWanted, SupplyPick, static_cast<RecipeKind>(Recipe)); });
	Actions.SetPlanParts = Change([](bool bMade) { PinParts(SupplyWanted, SupplyPick, bMade); });
	Actions.UnpinPlanned = Change([] { Unpin(SupplyWanted, SupplyPick); });
}
