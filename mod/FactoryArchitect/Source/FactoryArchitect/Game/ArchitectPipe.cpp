#include "../Ui/ArchitectHud.h"
#include "ArchitectActor.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGPipeConnectionComponent.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectPipe
{
constexpr double InletReach = 250.0;
constexpr double SmallestFlow = 0.05;
constexpr std::size_t MostPairs = 24;

FString NameOf(TSubclassOf<UFGItemDescriptor> Item) { return UFGItemDescriptor::GetItemName(Item).ToString(); }

const TCHAR* Why(LinkProblem Problem)
{
	switch (Problem)
	{
	case LinkProblem::Behind: return TEXT("입구가 출구의 뒤쪽에 있거나 반대쪽을 보고 있어 파이프가 돌아가야 합니다. 다른 입구를 골라 주세요.");
	case LinkProblem::TooClose: return TEXT("출구와 입구가 너무 가까워 파이프가 굽을 자리가 없습니다.");
	default: return TEXT("출구가 너무 멉니다. 480 m 안의 입구를 골라 주세요.");
	}
}
}

bool AArchitectActor::OnPipe() const { return OnMine() && (RoadStart ? PipeOutlet.IsValid() : PipeCheck.Link.Outlet.IsValid()); }

void AArchitectActor::PlanPipe(const FVector& Eye, UFGPipeConnectionComponent& Outlet, double Until, TFunctionRef<void(const UFGPipeConnectionComponent&, const UFGPipeConnectionComponent&)> Hold)
{
	FPipeSearch Search = MoveTemp(PipeSearch);
	PipeSearch = FPipeSearch();
	using namespace ArchitectPipe;
	PipeCheck.Link.Outlet = &Outlet;
	const FPipeSide From = SideOf(Outlet, Game.PipeLift);
	RoadCheck.Problem = AimAtPipe(Outlet, From);
	if (!RoadCheck.Problem.IsEmpty() || !RoadStart)
	{
		return;
	}
	TOptional<FPipeNear> Near = PipeInletNear(*GetWorld(), Eye, RoadAim, InletReach, Outlet);
	if (!Near)
	{
		Near = PipeInletNear(*GetWorld(), Eye, RoadAim, InletReach, Outlet, true);
	}
	if (!Near)
	{
		return;
	}
	UFGPipeConnectionComponent& Inlet = *Near->Port;
	PipeCheck.Link.Inlet = &Inlet;
	if (From.Ends.Contains(&Inlet))
	{
		RoadCheck.Problem = TEXT("이미 이 출구와 이어진 파이프입니다. 다른 입구를 골라 주세요.");
		return;
	}
	const FPipeSide Into = SideOf(Inlet, Game.PipeLift);
	if (PipeCheck.bDock && !PipeCheck.Item)
	{
		TArray<TSubclassOf<UFGItemDescriptor>> Wanted = WantedAt(Into);
		Wanted.RemoveAll([&](const TSubclassOf<UFGItemDescriptor>& One) { return NeedOf(From, One).bRefuses; });
		RoadCheck.Problem = ChooseDocked({}, Wanted, PipeCheck.Item);
		if (!RoadCheck.Problem.IsEmpty())
		{
			return;
		}
	}
	const FPipeNeed Need = NeedOf(Into, PipeCheck.Item);
	if (PipeCheck.bDock)
	{
		PipeCheck.Given = Need.PerMinute.value_or(Game.Catalog.PipePerMinute);
	}
	if (Need.bRefuses)
	{
		RoadCheck.Problem = FString::Printf(TEXT("이 입구에는 다른 유체가 들어 있거나, 기계가 쓰지 않는 유체입니다 (%s). 다른 입구를 골라 주세요."), *NameOf(PipeCheck.Item));
		return;
	}
	PipeCheck.Need = Need.PerMinute;
	PipeCheck.bFeedsGenerator = Into.Takers.ContainsByPredicate([](const UFGPipeConnectionComponent* One) { return One->GetOwner()->IsA<AFGBuildableGenerator>(); });
	const bool bForks = Outlet.IsConnected();
	const bool bJoins = Inlet.IsConnected();
	if (bJoins && !Game.Catalog.Unlocked[SlotOf(0, Part::PipeJunction)])
	{
		RoadCheck.Problem = FString::Printf(TEXT("이미 이어진 입구입니다. 모아 이으려면 먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::PipeJunction}));
		return;
	}
	if (bForks)
	{
		const FPipeSupply Supply = SupplyOf(From, PipeCheck.bDock ? PipeCheck.Item : nullptr);
		SpliceLoad Load;
		Load.Made = PipeCheck.bDock ? Game.Catalog.PipePerMinute : Supply.Made;
		Load.Used = PipeCheck.Used = Supply.Used;
		Load.Need = Need.PerMinute;
		Load.FromRate = Load.IntoRate = Game.Catalog.PipePerMinute;
		const SpliceFlow Split = FlowThrough(Load);
		PipeCheck.Flow = {Split.PerMinute, Split.Missing, 0.0};
	}
	else
	{
		PipeCheck.Flow = FlowThrough(PipeCheck.Given, Need.PerMinute, Game.Catalog.PipePerMinute);
	}
	const auto Makes = [](const UFGPipeConnectionComponent* One) { return One->GetOwner()->IsA<AFGBuildableManufacturer>(); };
	PipeCheck.bBacksUp = bJoins && PipeCheck.Flow.Spare > SmallestFlow && (From.Makers.ContainsByPredicate(Makes) || Into.Makers.ContainsByPredicate(Makes));
	if (!bForks && !bJoins)
	{
		RoadCheck.Problem = FitPipe();
		PricePipe(From, Into);
		return;
	}
	const TArray<FPipeSplice> Forks = bForks ? PipeSplicesAt(Outlet) : TArray<FPipeSplice>();
	const TArray<FPipeSplice> Joins = bJoins ? PipeSplicesAt(Inlet) : TArray<FPipeSplice>();
	if ((bForks && Forks.IsEmpty()) || (bJoins && Joins.IsEmpty()))
	{
		RoadCheck.Problem = bForks && Forks.IsEmpty() ? TEXT("이 출구에서 나가는 파이프에 접합부를 끼울 곧은 자리가 없습니다. 다른 출구를 골라 주세요.") : TEXT("이 입구로 오는 파이프에 접합부를 끼울 곧은 자리가 없습니다. 다른 입구를 골라 주세요.");
		return;
	}
	std::vector<LinkSource> Sources;
	std::vector<LinkTarget> Entries;
	for (const FPipeSplice& One : Forks)
	{
		Sources.push_back(One.Outlet());
	}
	for (const FPipeSplice& One : Joins)
	{
		Entries.push_back(One.Inlet());
	}
	if (!bForks)
	{
		Sources.push_back(OutletOf(Outlet));
	}
	if (!bJoins)
	{
		Entries.push_back(TargetOf(Inlet));
	}
	const auto Pairs = RankSplices(Sources, Entries, MostPairs);
	if (Pairs.empty())
	{
		RoadCheck.Problem = TEXT("이어진 파이프에서 이 입구까지 갈 길이 없습니다. 다른 입구를 고르거나 더 가까운 파이프에서 시작해 주세요.");
		return;
	}
	const int32 Count = static_cast<int32>(Pairs.size());
	if (Search.Outlet != &Outlet || Search.Inlet != &Inlet || Search.Candidates != Count)
	{
		Search = FPipeSearch{&Outlet, &Inlet, Count};
	}
	const FPipeCheck Blank = PipeCheck;
	for (int32 Index = Search.Next; Index < Count; ++Index)
	{
		if (Index > Search.Next && FPlatformTime::Seconds() >= Until)
		{
			Search.Next = Index;
			PipeSearch = MoveTemp(Search);
			PipeCheck = Blank;
			PipeCheck.Link.Inlet.Reset();
			RoadCheck.Problem.Empty();
			Hold(Outlet, Inlet);
			return;
		}
		const auto& [Source, Entry] = Pairs[static_cast<std::size_t>(Index)];
		PipeCheck = Blank;
		PipeCheck.Link.Fork = bForks ? Forks[static_cast<int32>(Source)] : TOptional<FPipeSplice>();
		PipeCheck.Link.Join = bJoins ? Joins[static_cast<int32>(Entry)] : TOptional<FPipeSplice>();
		RoadCheck.Problem = FitPipe();
		if (RoadCheck.Problem.IsEmpty())
		{
			PricePipe(From, Into);
			return;
		}
		if (Index == 0)
		{
			Search.First = RoadCheck.Problem;
			Search.Shown = PipeCheck;
		}
	}
	RoadCheck.Problem = Search.First;
	PipeCheck = Search.Shown;
}

void AArchitectActor::PricePipe(const FPipeSide& From, const FPipeSide& Into)
{
	if (!RoadCheck.Problem.IsEmpty())
	{
		return;
	}
	const bool bLiquid = UFGItemDescriptor::GetForm(PipeCheck.Item) == EResourceForm::RF_LIQUID;
	PipeCheck.LiftShort = LiftShort(bLiquid ? From.Sources : std::vector<PipeSource>(), PipeCheck.Link.Route, Into.Top);
	if (Game.bPipePole)
	{
		PlacePoles(PipeCheck.Link.Route, Game.PipePoleHeights, PipeCheck.Link.Poles);
	}
	RoadCheck.Cost = PipeCost(PipeCheck.Link.Route, PipeCheck.Link.Poles.Num(), Game.Catalog);
	for (const TOptional<FPipeSplice>* One : {&PipeCheck.Link.Fork, &PipeCheck.Link.Join})
	{
		if (const AFGBuildablePipeline* Pipe = One->IsSet() ? (*One)->Pipe.Get() : nullptr)
		{
			AddCost(RoadCheck.Cost, Game.Catalog.Cost[SlotOf(0, Part::PipeJunction)], 1);
			AddCost(RoadCheck.Cost, Game.Catalog.Cost[SlotOf(0, Part::Pipe)], SpliceUnits(Pipe->GetLength() / 100.0, (*One)->Offset, Game.Catalog.PipeMetersPerCost));
		}
	}
	CheckShortage();
}

FString AArchitectActor::AimAtPipe(const UFGPipeConnectionComponent& Outlet, const FPipeSide& From)
{
	if (!Game.Catalog.Unlocked[SlotOf(0, Part::Pipe)])
	{
		return FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::Pipe}));
	}
	if (Outlet.IsConnected() && !Game.Catalog.Unlocked[SlotOf(0, Part::PipeJunction)])
	{
		return FString::Printf(TEXT("이미 이어진 출구입니다. 나누어 이으려면 먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::PipeJunction}));
	}
	if (From.Makers.IsEmpty())
	{
		return TEXT("유체가 나오지 않는 파이프입니다. 추출기나 유체를 만드는 기계의 출구를 먼저 골라 주세요.");
	}
	const FPipeSupply Supply = SupplyOf(From);
	if (Supply.bDock)
	{
		PipeCheck.bDock = true;
		return Supply.Held.IsEmpty() ? FString() : ChooseDocked(Supply.Held, {}, PipeCheck.Item);
	}
	if (Supply.bUnknown || Supply.Items.IsEmpty())
	{
		return TEXT("무엇이 나올지 알 수 없는 출구입니다. 제품이 정해진 기계의 출구를 골라 주세요.");
	}
	if (Supply.Items.Num() > 1)
	{
		return FString::Printf(TEXT("두 가지 이상이 섞여 나오는 출구입니다 (%s, %s). 다른 출구를 골라 주세요."), *ArchitectPipe::NameOf(Supply.Items[0]), *ArchitectPipe::NameOf(Supply.Items[1]));
	}
	PipeCheck.Item = Supply.Items[0];
	PipeCheck.Given = Supply.PerMinute;
	return FString();
}

FString AArchitectActor::FitPipe()
{
	const FPipeLink& Link = PipeCheck.Link;
	if (IsTaken(PipeSpliceBoxes(Link)))
	{
		return TEXT("접합부를 끼울 자리에 다른 건물이나 벨트가 있습니다.");
	}
	const auto Routed = RouteLink(Link.Fork ? Link.Fork->Outlet() : OutletOf(*Link.Outlet), Link.Join ? Link.Join->Inlet() : TargetOf(*Link.Inlet));
	if (const LinkProblem* Problem = std::get_if<LinkProblem>(&Routed))
	{
		return ArchitectPipe::Why(*Problem);
	}
	PipeCheck.Link.Route = std::get<LinkRoute>(Routed);
	if (const FString Problem = RaiseOverGround(PipeCheck.Link.Route, TEXT("파이프")); !Problem.IsEmpty())
	{
		return Problem;
	}
	if (CrossesRock(BeltsOf(Link.Route)))
	{
		return TEXT("파이프가 지나는 자리를 바위나 절벽이 막고 있습니다. 다른 입구를 골라 주세요.");
	}
	const auto Boxes = [&] { return PipeBoxes(Link); };
	return IsTaken(Boxes()) && !RaiseOverBelts(PipeCheck.Link.Route, Boxes) ? TEXT("파이프가 지나는 자리에 다른 건물이나 벨트가 있습니다.") : TEXT("");
}

void AArchitectActor::DrawPipe()
{
	constexpr double Ring = 130.0;
	const FPipeLink& Link = PipeCheck.Link;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ShortageText.IsEmpty();
	const FLinearColor Ink = bGood ? FLinearColor(0.1f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.05f, 0.05f);
	DrawRing(Link.Outlet->GetConnectorLocation() + FVector(0, 0, 60.0), Ring, bGood && !RoadStart ? FLinearColor::White : Ink);
	if (!Link.Route.Joints.empty())
	{
		DrawBelts(BeltsOf(Link.Route), bGood ? FLinearColor::White : Ink);
		DrawPoles(Link.Poles, Ink);
		for (const FBeltBox& One : PipeSpliceBoxes(Link))
		{
			DrawRing(One.Site.GetLocation(), Ring, Ink);
		}
	}
}

void AArchitectActor::ClickPipe()
{
	if (!RoadStart)
	{
		if (RoadCheck.Problem.IsEmpty())
		{
			ForgetStart();
			PipeOutlet = PipeCheck.Link.Outlet;
			RoadStart = PipeOutlet->GetConnectorLocation();
			RoadCheck.bPlanned = false;
		}
		return;
	}
	Game.UpdateUnlocks(*GetWorld());
	PlanMine();
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !PipeCheck.Link.Inlet.IsValid() || !RoadCheck.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}
	const FPipeCheck Done = PipeCheck;
	const std::vector<ItemAmount> Cost = RoadCheck.Cost;
	const FBuildOutcome Outcome = LinkPipe(*GetWorld(), Game, Done.Link);
	if (!Outcome.bSucceeded)
	{
		StopPreview();
		const int32 Broken = RejoinPipes(*GetWorld(), Game, Outcome);
		UndoBuild(Outcome);
		if (Broken > 0)
		{
			Notify(NoticeKind::Error, TEXT("파이프가 끊긴 채 남았습니다"), TEXT("접합부를 끼우려던 자리를 직접 이어 주세요."));
		}
		return;
	}
	Game.Consume(*Character, Cost);
	RoadStart.Reset();
	RoadCheck = FRoadCheck();
	PipeCheck = FPipeCheck();
	const FString Sent = FString::Printf(TEXT("%s 분당 %s m³를 보냅니다. "), *ArchitectPipe::NameOf(Done.Item), *Tidy(Done.Flow.PerMinute));
	const TCHAR* const Next = Done.bFeedsGenerator ? TEXT("파이프가 다 차기 전에 발전기가 멈추면 발전기 화면에서 차단기를 올려 주세요.") : TEXT("이어서 다른 출구나 광맥을 고를 수 있습니다.");
	Notify(NoticeKind::Success, TEXT("파이프를 이었습니다"), (Done.LiftShort > 0.0 ? PumpText(Done.LiftShort) + TEXT(" ") : Sent) + Next);
}

FString AArchitectActor::PumpText(double Short) { return FString::Printf(TEXT("여기까지 올리려면 펌프가 필요합니다. %s m 이상을 더 올려야 합니다."), *Tidy(FMath::CeilToDouble(Short * 10.0) / 10.0)); }

FHudState AArchitectActor::PipeHudState() const
{
	using namespace ArchitectPipe;
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bMine = true;
	State.bOutlet = true;
	State.bPipe = true;
	State.bHasStart = RoadStart.IsSet();
	const FString Raw = PipeCheck.Item ? NameOf(PipeCheck.Item) : FString(PipeCheck.bDock ? TEXT("하역장") : TEXT("파이프"));
	State.Title = FText::FromString(Raw);
	if (!RoadCheck.bPlanned)
	{
		return State;
	}
	const bool bHasInlet = PipeCheck.Link.Inlet.IsValid();
	const FString Given = PipeCheck.bDock ? FString(PipeCheck.Item ? TEXT("내린 유체를 보냅니다") : TEXT("입구가 쓰는 유체를 보냅니다")) : FString::Printf(TEXT("분당 %s m³"), *Tidy(PipeCheck.Given));
	if (!bAiming || (RoadStart && !bHasInlet && RoadCheck.Problem.IsEmpty()))
	{
		State.Snap = FText::FromString(PipeCheck.Item || PipeCheck.bDock ? Given : FString());
		return State;
	}
	State.Placing = !RoadCheck.Problem.IsEmpty() ? EPlacing::Blocked : !ShortageText.IsEmpty() ? EPlacing::Short : EPlacing::Ready;
	State.Reason = FText::FromString(State.Placing == EPlacing::Blocked ? RoadCheck.Problem : ShortageText);
	if (State.Placing == EPlacing::Blocked)
	{
		return State;
	}
	if (!RoadStart)
	{
		State.Snap = FText::FromString(Given);
		return State;
	}
	const PipeFlow& Flow = PipeCheck.Flow;
	State.Title = FText::FromString(FString::Printf(TEXT("%s · %s"), *Raw, *Game.PartOf(Part::Pipe).Name.ToString()));
	State.Snap = FText::FromString(FString::Printf(TEXT("분당 %s m³%s"), *Tidy(Flow.PerMinute), PipeCheck.Link.Fork || PipeCheck.Link.Join ? TEXT(" · 접합부") : TEXT("")));
	TArray<FString> Notes;
	if (PipeCheck.LiftShort > 0.0)
	{
		Notes.Add(PumpText(PipeCheck.LiftShort));
	}
	if (PipeCheck.bDock && PipeCheck.Need && Flow.Missing <= SmallestFlow)
	{
		Notes.Add(FString::Printf(TEXT("기계가 쉬지 않으려면 하역장에 분당 %s m³를 내려야 합니다."), *Tidy(*PipeCheck.Need + PipeCheck.Used)));
	}
	if (!PipeCheck.bDock && !PipeCheck.Link.Fork && PipeCheck.Given - Flow.PerMinute > SmallestFlow)
	{
		Notes.Add(FString::Printf(TEXT("출구에서는 분당 %s m³가 나오지만 이 파이프로는 %s m³까지 나릅니다."), *Tidy(PipeCheck.Given), *Tidy(Flow.PerMinute)));
	}
	if (PipeCheck.Link.Fork)
	{
		if (Flow.Missing > SmallestFlow)
		{
			Notes.Add(FString::Printf(TEXT("이미 이어진 곳까지 모두 채우려면 분당 %s m³까지 모자랄 수 있습니다."), *Tidy(Flow.Missing)));
		}
	}
	else if (PipeCheck.Need && FMath::Max(Flow.Missing, Flow.Spare) > SmallestFlow)
	{
		Notes.Add(FString::Printf(TEXT("입구에는 분당 %s m³가 들어 %s m³가 %s."), *Tidy(*PipeCheck.Need), *Tidy(FMath::Max(Flow.Missing, Flow.Spare)), Flow.Spare > SmallestFlow ? TEXT("남습니다") : TEXT("모자랍니다")));
	}
	if (PipeCheck.bBacksUp)
	{
		Notes.Add(TEXT("남는 만큼 파이프가 차서, 이 유체를 내는 공장이 멈출 수 있습니다."));
	}
	State.Advice = FText::FromString(FString::Join(Notes, TEXT(" ")));
	return State;
}
