#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "ArchitectActor.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableFactory.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGPipeConnectionComponent.h"
#include "GameFramework/PlayerController.h"
#include "Resources/FGResourceNode.h"

#include <algorithm>
#include <numeric>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectMine
{
constexpr double NodeReach = 800.0;
constexpr double InletReach = 250.0;
constexpr double GroundUp = 1500.0;
constexpr double GroundDown = 6000.0;
// 이보다 땅에 박히면 받침대의 머리만 보인다.
constexpr double LeastPole = 20.0;
constexpr double SampleMeters = 50.0;
constexpr float LineLife = 0.5f;
constexpr std::size_t MostPairs = 24;
constexpr float LineThick = 12.0f;

Vector Meters(const FVector& At) { return {At.X / 100.0, At.Y / 100.0, At.Z / 100.0}; }

FString NameOf(TSubclassOf<UFGItemDescriptor> Item) { return UFGItemDescriptor::GetItemName(Item).ToString(); }

const TCHAR* Why(LinkProblem Problem, bool bOutlet)
{
	if (bOutlet)
	{
		switch (Problem)
		{
		case LinkProblem::Behind: return TEXT("입구가 출구의 뒤쪽에 있거나 반대쪽을 보고 있어 벨트가 돌아가야 합니다. 다른 입구를 골라 주세요.");
		case LinkProblem::TooClose: return TEXT("출구와 입구가 너무 가까워 벨트가 굽을 자리가 없습니다.");
		default: return TEXT("출구가 너무 멉니다. 480 m 안의 입구를 골라 주세요.");
		}
	}
	switch (Problem)
	{
	case LinkProblem::Behind: return TEXT("광맥이 입구의 뒤쪽에 있어 벨트가 돌아가야 합니다. 입구 앞쪽의 광맥을 골라 주세요.");
	case LinkProblem::TooClose: return TEXT("입구가 광맥과 너무 가까워 벨트를 놓을 자리가 없습니다.");
	default: return TEXT("광맥이 너무 멉니다. 480 m 안의 입구를 골라 주세요.");
	}
}
}

bool AArchitectActor::OnMine() const { return Page == EMenuPage::Mine; }

void AArchitectActor::PlanMine(double Seconds)
{
	using namespace ArchitectMine;
	const double Until = FPlatformTime::Seconds() + Seconds;
	const FRoadCheck HeldRoad = MoveTemp(RoadCheck);
	const FMineCheck HeldMine = MoveTemp(MineCheck);
	const FPipeCheck HeldPipe = MoveTemp(PipeCheck);
	const FString HeldShortage = MoveTemp(ShortageText);
	FMineSearch Search = MoveTemp(MineSearch);
	MineSearch = FMineSearch();
	RoadCheck = FRoadCheck();
	RoadCheck.bPlanned = true;
	MineCheck = FMineCheck();
	PipeCheck = FPipeCheck();
	WireCheck = FWireCheck();
	ShortageText.Empty();
	const auto HoldPipe = [&](const UFGPipeConnectionComponent& Outlet, const UFGPipeConnectionComponent& Inlet) {
		if (HeldPipe.Link.Outlet.Get() == &Outlet && HeldPipe.Link.Inlet.Get() == &Inlet)
		{
			RoadCheck = HeldRoad;
			PipeCheck = HeldPipe;
			ShortageText = HeldShortage;
		}
	};
	FVector Eye;
	FRotator Look;
	GetController()->GetPlayerViewPoint(Eye, Look);
	const TOptional<FLinkOutlet> Near = RoadStart ? TOptional<FLinkOutlet>() : OutletNear(*GetWorld(), Eye, RoadAim, InletReach);
	const TOptional<FPipeNear> Pipe = RoadStart || !Game.bPipeLinks ? TOptional<FPipeNear>() : PipeOutletNear(*GetWorld(), Eye, RoadAim, InletReach);
	const TOptional<FSocketNear> Socket = RoadStart ? TOptional<FSocketNear>() : SocketNear(*GetWorld(), Eye, RoadAim, SocketReach, nullptr);
	// 벨트의 이음매는 모두 이어진 출구다 → 비어 있는 자리가 닿지 않을 때만 고른다.
	const TOptional<FLinkOutlet> Joined = RoadStart || Near ? TOptional<FLinkOutlet>() : OutletNear(*GetWorld(), Eye, RoadAim, InletReach, true);
	const TOptional<FPipeNear> JoinedPipe = RoadStart || Near || Pipe || !Game.bPipeLinks ? TOptional<FPipeNear>() : PipeOutletNear(*GetWorld(), Eye, RoadAim, InletReach, true);
	// 전력이 없는 기계의 출구를 고르려 할 때 그 기계의 전력 자리가 먼저 잡히지 않게 한다.
	const bool bSocketFirst = Socket && (Socket->bPole ? (!Near || Socket->Away < Near->Away) && (!Pipe || Socket->Away < Pipe->Away) && (!Joined || Socket->Away < Joined->Away) && (!JoinedPipe || Socket->Away < JoinedPipe->Away) : !Near && !Pipe);
	if (UFGPowerConnectionComponent* Power = RoadStart ? PowerFrom.Get() : bSocketFirst ? Socket->Port.Get() : nullptr)
	{
		PlanWire(Eye, *Power);
		return;
	}
	if (UFGPipeConnectionComponent* Mouth = RoadStart ? PipeOutlet.Get() : Pipe && (!Near || Pipe->Away < Near->Away) ? Pipe->Port.Get() : nullptr)
	{
		PlanPipe(Eye, *Mouth, Until, HoldPipe);
		return;
	}
	UFGFactoryConnectionComponent* Outlet = Near ? Near->Port.Get() : RoadStart ? MineOutlet.Get() : nullptr;
	AFGResourceNode* Node = Outlet != nullptr ? nullptr : RoadStart ? MineNode.Get() : NodeNear(*GetWorld(), RoadAim, NodeReach);
	if (Outlet == nullptr && JoinedPipe && (Node == nullptr || Node->IsOccupied()) && (!Joined || JoinedPipe->Away < Joined->Away))
	{
		PlanPipe(Eye, *JoinedPipe->Port, Until, HoldPipe);
		return;
	}
	if (Outlet == nullptr && Joined && (Node == nullptr || Node->IsOccupied()))
	{
		Outlet = Joined->Port.Get();
		Node = nullptr;
	}
	if (Outlet == nullptr && Node == nullptr)
	{
		RoadCheck.Problem = RoadStart ? TEXT("고른 곳을 찾을 수 없습니다. 오른쪽 클릭으로 다시 골라 주세요.") : TEXT("");
		return;
	}
	RoadCheck.Problem = Outlet != nullptr ? AimAtOutlet(*Outlet) : AimAtNode(*Node);
	if (!RoadCheck.Problem.IsEmpty() || !RoadStart)
	{
		return;
	}

	TOptional<FMineInlet> Inlet = InletNear(*GetWorld(), Eye, RoadAim, InletReach);
	if (!Inlet)
	{
		Inlet = InletNear(*GetWorld(), Eye, RoadAim, InletReach, true);
	}
	if (!Inlet)
	{
		return;
	}
	MineCheck.Inlet = Inlet->Port;
	if (MineCheck.bDock && !MineCheck.Item)
	{
		TArray<TSubclassOf<UFGItemDescriptor>> Wanted = WantedAt(*Inlet->Port);
		if (Outlet->IsConnected())
		{
			Wanted.RemoveAll([&](const TSubclassOf<UFGItemDescriptor>& One) { return UseOf(*Outlet->GetConnection(), One).bRefuses; });
		}
		RoadCheck.Problem = ChooseDocked({}, Wanted, MineCheck.Item);
		if (!RoadCheck.Problem.IsEmpty())
		{
			return;
		}
		MineCheck.Load.Used = UsedFrom(*Outlet, MineCheck.Item);
	}
	const FString Name = NameOf(MineCheck.Item);
	const FInletUse Use = UseOf(*Inlet->Port, MineCheck.Item);
	if (Use.bRefuses || Use.bFed)
	{
		RoadCheck.Problem = Use.bRefuses ? FString::Printf(TEXT("이 입구의 기계가 쓰지 않는 재료입니다 (%s). 다른 입구를 골라 주세요."), *Name)
			: FString::Printf(TEXT("이 입구의 기계에는 같은 재료(%s)가 다른 벨트로 이미 들어옵니다. 다른 입구를 골라 주세요."), *Name);
		return;
	}
	const bool bJoins = Inlet->Port->IsConnected();
	if (Outlet != nullptr && SharesLine(*Outlet, *Inlet->Port))
	{
		RoadCheck.Problem = TEXT("고른 출구와 이미 이어진 벨트입니다. 다른 입구를 골라 주세요.");
		return;
	}
	if (bJoins)
	{
		RoadCheck.Problem = AimAtJoined(*Inlet->Port, Use.PerMinute);
		if (!RoadCheck.Problem.IsEmpty())
		{
			return;
		}
	}
	const bool bForks = Outlet != nullptr && Outlet->IsConnected();
	MineCheck.Need = Use.PerMinute;
	MineCheck.Load.Made = MineCheck.Most;
	MineCheck.Load.Need = Use.PerMinute;
	if (bForks || bJoins || MineCheck.Load.Used > 0.0)
	{
		MineCheck.Flow = FlowThrough(MineCheck.Load);
	}
	TArray<FSplice> Forks;
	TArray<FSplice> Joins;
	std::vector<LinkSource> Sources;
	std::vector<LinkTarget> Entries;
	std::vector<std::pair<std::size_t, std::size_t>> Pairs;
	if (bForks || bJoins)
	{
		const auto Expand = [](const UFGFactoryConnectionComponent& Port, TArray<FSplice>& Into) {
			for (const FSplice& One : LineAt(Port).Splices)
			{
				for (const double Side : One.Port.IsValid() ? TArray<double>{1.0} : TArray<double>{1.0, -1.0})
				{
					Into.Add_GetRef(One).Side = Side;
				}
			}
		};
		if (bForks)
		{
			Expand(*Outlet, Forks);
		}
		if (bJoins)
		{
			Expand(*Inlet->Port, Joins);
			Joins.RemoveAll([&](const FSplice& One) { return Outlet != nullptr && Feeds(*One.Owner(), *Outlet); });
		}
		for (const FSplice& One : Forks)
		{
			Sources.push_back(One.Outlet());
		}
		for (const FSplice& One : Joins)
		{
			Entries.push_back(One.Inlet());
		}
		if (!bForks)
		{
			Sources.push_back(Outlet != nullptr ? LinkSource(OutletAt(*Outlet).From) : LinkSource(Meters(Node->GetPlacementLocation(Node->GetActorLocation()))));
		}
		if (!bJoins)
		{
			Entries.push_back(Inlet->Target);
		}
		const auto Ranked = RankSplices(Sources, Entries, Sources.size() * Entries.size());
		for (int32 Turn = 0; Turn <= 2 * BehindPort; ++Turn)
		{
			std::size_t Left = MostPairs;
			for (const auto& [Source, Entry] : Ranked)
			{
				const int32 Mine = (bForks ? Forks[static_cast<int32>(Source)].Turn : 0) + (bJoins ? Joins[static_cast<int32>(Entry)].Turn : 0);
				if (Mine == Turn && Left > 0)
				{
					Pairs.push_back({Source, Entry});
					--Left;
				}
			}
		}
		if (Pairs.empty())
		{
			RoadCheck.Problem = bJoins && Joins.IsEmpty() ? TEXT("이 입구로 오는 벨트에 병합기를 끼울 곧은 자리가 없습니다. 다른 입구를 골라 주세요.")
				: TEXT("이어진 벨트에서 이 입구까지 갈 길이 없습니다. 다른 입구를 고르거나 더 가까운 벨트에서 시작해 주세요.");
			return;
		}
	}
	TArray<FMineInlet> Chosen;
	std::vector<ShareTarget> Targets;
	// 출구 하나는 입구 하나에만 잇고, 나오는 양을 모두 나르게 한다.
	for (const FSharedInlet& One : Outlet != nullptr || bJoins ? TArray<FSharedInlet>{{*Inlet, MineCheck.Most}} : SharedInlets(*Inlet, Use))
	{
		Chosen.Add(One.Inlet);
		Targets.push_back({One.Inlet.Target, FMath::Min(One.PerMinute, MineCheck.Most)});
	}
	const FVector NodeAway = *RoadStart - Inlet->Port->GetConnectorLocation();
	const double Nearer = NodeAway.Y * Inlet->Target.IntoX - NodeAway.X * Inlet->Target.IntoY >= 0.0 ? 1.0 : -1.0;
	struct FCandidate
	{
		int32 Count;
		double Rise;
		double Side;
		// Pairs 의 번호.
		int32 Pair = INDEX_NONE;
	};
	TArray<FCandidate> Candidates;
	for (int32 Pair = 0; Pair < static_cast<int32>(Pairs.size()); ++Pair)
	{
		Candidates.Add({1, 0.0, Nearer, Pair});
	}
	for (int32 Count = Pairs.empty() ? Chosen.Num() : 0; Count > 0; --Count)
	{
		for (const double Rise : {0.0, ShareRise})
		{
			for (const double Side : {Nearer, -Nearer})
			{
				if ((Rise == 0.0 || Game.Catalog.Unlocked[SlotOf(0, Part::Lift)]) && (Count > 1 || Side == Nearer))
				{
					Candidates.Add({Count, Rise, Side});
				}
			}
		}
	}
	if (Search.Node != Node || Search.Outlet != Outlet || Search.Inlet != Inlet->Port || Search.Candidates != Candidates.Num())
	{
		Search = FMineSearch{Node, Outlet, Inlet->Port, Candidates.Num()};
	}
	const FMineCheck Blank = MineCheck;
	for (int32 Index = Search.Next; Index < Candidates.Num(); ++Index)
	{
		if (Index > Search.Next && FPlatformTime::Seconds() >= Until)
		{
			Search.Next = Index;
			MineSearch = MoveTemp(Search);
			MineCheck = Blank;
			MineCheck.Inlet.Reset();
			RoadCheck.Problem.Empty();
			if (HeldMine.Inlet == Inlet->Port && HeldMine.Link.Node == Node && HeldMine.Link.Outlet == Outlet)
			{
				RoadCheck = HeldRoad;
				MineCheck = HeldMine;
				ShortageText = HeldShortage;
			}
			return;
		}
		const FCandidate& One = Candidates[Index];
		std::vector<ShareTarget> Fed(Targets.begin(), Targets.begin() + One.Count);
		MineCheck = Blank;
		MineCheck.Need = Use.PerMinute;
		if (One.Count > 1)
		{
			MineCheck.Need = std::accumulate(Fed.begin(), Fed.end(), 0.0, [](double Sum, const ShareTarget& Each) { return Sum + Each.PerMinute; });
		}
		if (One.Pair != INDEX_NONE)
		{
			const auto& [Source, Entry] = Pairs[static_cast<std::size_t>(One.Pair)];
			Fed[0].At = Entries[Entry];
			MineCheck.Link.Fork = bForks ? Forks[static_cast<int32>(Source)] : TOptional<FSplice>();
			MineCheck.Link.Join = bJoins ? Joins[static_cast<int32>(Entry)] : TOptional<FSplice>();
			if (bJoins && MineCheck.Link.Join->Turn == BeyondSplitter)
			{
				SpliceLoad& Load = MineCheck.Load;
				Load.IntoRate = FMath::Min(Load.IntoRate, Load.Had + FMath::Max(0.0, MineCheck.Link.Join->PerMinute - MineCheck.Passing));
				MineCheck.Flow = FlowThrough(Load);
			}
		}
		const std::optional<double> Carried = MineCheck.Flow ? MineCheck.Flow->PerMinute : MineCheck.Need;
		MineCheck.Link.Grades = MineCheck.bDock ? DockGrades(Carried, Game.Catalog) : Outlet != nullptr ? GradesFrom(bForks ? *Carried : MineCheck.Most, Carried, Game.Catalog) : *GradesFor(Carried, MineCheck.Purity.Speed, Game.Catalog);
		for (int32 Each = 0; Each < One.Count; ++Each)
		{
			MineCheck.Link.Inlets.Add(Chosen[Each].Port);
		}
		MineCheck.Link.Share = ShareInlets(Fed, One.Side, One.Rise, Game.Catalog);
		RoadCheck.Problem = FitMine();
		if (RoadCheck.Problem.IsEmpty())
		{
			if (Game.bBeltPole)
			{
				PlaceBeltPoles();
			}
			const FMineLink& Link = MineCheck.Link;
			RoadCheck.Cost = Outlet != nullptr ? BeltCost(Link.Route, Link.Grades.Belt, Link.Poles.Num(), Game.Catalog) : LinkCost(Link.Route, Link.Grades, Link.Poles.Num(), Game.Catalog);
			AddCost(RoadCheck.Cost, ShareCost(MineCheck.Link.Share, Game.Catalog), 1);
			AddSpliceCost();
			CheckShortage();
			return;
		}
		if (One.Rise == 0.0 && One.Side == Nearer && One.Pair <= 0)
		{
			Search.First = RoadCheck.Problem;
			Search.Shown = MineCheck;
		}
	}
	RoadCheck.Problem = Search.First;
	MineCheck = Search.Shown;
}

FString AArchitectActor::AimAtNode(AFGResourceNode& Node)
{
	MineCheck.Link.Node = &Node;
	MineCheck.Purity = PurityOf(Node);
	MineCheck.Item = Node.GetResourceClass();
	const std::optional<LinkGrades> Most = GradesFor(std::nullopt, MineCheck.Purity.Speed, Game.Catalog);
	if (Node.IsOccupied())
	{
		return TEXT("이미 쓰고 있는 광맥입니다. 다른 광맥을 골라 주세요.");
	}
	if (!Most)
	{
		return TEXT("먼저 해제해야 합니다: 채굴기") + Game.MinerHint();
	}
	MineCheck.Link.Grades = *Most;
	MineCheck.Most = Most->PerMinute;
	return FString();
}

FString AArchitectActor::AimAtOutlet(UFGFactoryConnectionComponent& Outlet)
{
	MineCheck.Link.Outlet = &Outlet;
	if (Outlet.IsConnected() && !Game.Catalog.Unlocked[SlotOf(0, Part::Splitter)])
	{
		return FString::Printf(TEXT("이미 이어진 출구입니다. 나누어 이으려면 먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::Splitter}));
	}
	const FOutletFlow Flow = FlowOf(Outlet);
	if (!Flow.bDock && (Flow.bUnknown || Flow.Items.IsEmpty()))
	{
		return TEXT("무엇이 나올지 알 수 없는 출구입니다. 제품이 정해진 기계의 출구를 골라 주세요.");
	}
	if (Flow.Items.Num() > 1)
	{
		return FString::Printf(TEXT("두 가지 이상이 섞여 나오는 출구입니다 (%s, %s). 다른 출구를 골라 주세요."), *ArchitectMine::NameOf(Flow.Items[0]), *ArchitectMine::NameOf(Flow.Items[1]));
	}
	MineCheck.bDock = Flow.bDock;
	if (!Flow.Held.IsEmpty() && Flow.bDock)
	{
		if (const FString Problem = ChooseDocked(Flow.Held, {}, MineCheck.Item); !Problem.IsEmpty())
		{
			return Problem;
		}
	}
	else if (!Flow.bDock)
	{
		MineCheck.Item = Flow.Items[0];
	}
	MineCheck.Link.Grades = Flow.bDock ? DockGrades(std::nullopt, Game.Catalog) : GradesFrom(Flow.PerMinute, std::nullopt, Game.Catalog);
	MineCheck.Most = Flow.bDock ? MineCheck.Link.Grades.PerMinute : Flow.PerMinute;
	MineCheck.Load.Used = MineCheck.Item ? UsedFrom(Outlet, MineCheck.Item) : 0.0;
	if (Outlet.IsConnected())
	{
		const FBeltLine Line = LineAt(Outlet);
		MineCheck.Load.FromRate = Line.PerMinute;
		if (Line.Splices.IsEmpty())
		{
			return TEXT("이어진 벨트에 분배기를 끼울 곧은 자리가 없습니다. 다른 출구를 골라 주세요.");
		}
	}
	return FString();
}

FString AArchitectActor::AimAtJoined(const UFGFactoryConnectionComponent& Inlet, const std::optional<double>& Need)
{
	if (!Game.Catalog.Unlocked[SlotOf(0, Part::Merger)])
	{
		return FString::Printf(TEXT("이미 이어진 입구입니다. 모아 이으려면 먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::Merger}));
	}
	const UFGFactoryConnectionComponent& Feeder = *Inlet.GetConnection();
	const FOutletFlow Flow = FlowOf(Feeder);
	if (Flow.bUnknown || Flow.Items.Num() != 1)
	{
		return TEXT("무엇이 지나는지 알 수 없거나 여러 물건이 섞인 벨트입니다. 다른 입구를 골라 주세요.");
	}
	if (Flow.Items[0] != MineCheck.Item)
	{
		return FString::Printf(TEXT("다른 물건(%s)이 지나는 벨트입니다. 다른 입구를 골라 주세요."), *ArchitectMine::NameOf(Flow.Items[0]));
	}
	MineCheck.Load.IntoRate = LineAt(Inlet).PerMinute;
	MineCheck.Passing = Flow.PerMinute;
	const double Others = FMath::Max(0.0, UsedFrom(Feeder, MineCheck.Item) - Need.value_or(0.0));
	MineCheck.Load.Had = FMath::Clamp(Flow.PerMinute - Others, 0.0, MineCheck.Load.IntoRate);
	return FString();
}

void AArchitectActor::AddSpliceCost()
{
	const auto Add = [&](const TOptional<FSplice>& Splice, Part Kind) {
		const AFGBuildableConveyorBelt* Belt = Splice ? Splice->Belt.Get() : nullptr;
		if (Belt == nullptr)
		{
			return;
		}
		AddCost(RoadCheck.Cost, Game.Catalog.Cost[SlotOf(0, Kind)], 1);
		for (std::size_t Grade = 0; Grade <= Game.Catalog.FasterBelts.size(); ++Grade)
		{
			if (Game.BeltOf(Grade).Class == Belt->GetClass())
			{
				AddCost(RoadCheck.Cost, Grade > 0 ? Game.Catalog.FasterBelts[Grade - 1].BeltCost : Game.Catalog.Cost[SlotOf(0, Part::Belt)], SpliceUnits(Belt->GetLength() / 100.0, Splice->Offset, Game.Catalog.BeltMetersPerCost));
			}
		}
	};
	Add(MineCheck.Link.Fork, Part::Splitter);
	Add(MineCheck.Link.Join, Part::Merger);
}

TArray<AArchitectActor::FSharedInlet> AArchitectActor::SharedInlets(const FMineInlet& Aimed, const FInletUse& Use) const
{
	TArray<FSharedInlet> Beside{{Aimed, Use.PerMinute.value_or(MineCheck.Most)}};
	std::vector<ShareInlet> Known{{0.0, Use.PerMinute, Use.Machines}};
	if (Game.Catalog.Unlocked[SlotOf(0, Part::Splitter)] && Use.PerMinute && *Use.PerMinute < MineCheck.Most)
	{
		for (const FMineInlet& One : InletsBeside(*GetWorld(), Aimed))
		{
			const FInletUse Other = UseOf(*One.Port, MineCheck.Item);
			if (!Other.bRefuses && !Other.bFed && Other.Slot == Use.Slot)
			{
				Beside.Add({One, Other.PerMinute.value_or(0.0)});
				Known.push_back({FVector::Dist2D(One.Port->GetConnectorLocation(), Aimed.Port->GetConnectorLocation()), Other.PerMinute, Other.Machines});
			}
		}
	}
	TArray<FSharedInlet> Chosen;
	for (const std::size_t Index : ChooseShared(Known, MineCheck.Most))
	{
		Chosen.Add(Beside[static_cast<int32>(Index)]);
	}
	return Chosen;
}

FString AArchitectActor::FitMine()
{
	using namespace ArchitectMine;
	const TCHAR* const Taken = TEXT("벨트가 지나는 자리에 다른 건물이나 벨트가 있습니다.");
	UFGFactoryConnectionComponent* Outlet = MineCheck.Link.Outlet.Get();
	const AFGResourceNode* Node = MineCheck.Link.Node.Get();
	const LinkTarget& Entry = MineCheck.Link.Share.Entry;
	const auto Routed = MineCheck.Link.Fork ? RouteLink(MineCheck.Link.Fork->Outlet(), Entry) : Outlet != nullptr ? RouteLink(OutletAt(*Outlet).From, Entry) : RouteLink(Meters(Node->GetPlacementLocation(Node->GetActorLocation())), Entry);
	if (const LinkProblem* Problem = std::get_if<LinkProblem>(&Routed))
	{
		return Why(*Problem, Outlet != nullptr);
	}
	LinkRoute& Route = MineCheck.Link.Route;
	Route = std::get<LinkRoute>(Routed);
	if (Outlet == nullptr && OverlapsBuilding(*GetWorld(), MinerTransform(*Node, Route), MinerBox()))
	{
		return TEXT("채굴기가 놓일 자리에 다른 건물이 있습니다.");
	}
	if (IsTaken(SpliceBoxes(MineCheck.Link)) || IsTaken(ShareBoxes(MineCheck.Link)))
	{
		return Taken;
	}
	std::vector<LinkBelt> Belts;
	for (const ShareBelt& One : BeltsOf(MineCheck.Link.Share))
	{
		Belts.push_back(One.Belt);
	}
	if (!IsAboveGround(Belts))
	{
		return TEXT("땅이 가팔라 벨트를 놓을 수 없습니다. 다른 입구를 골라 주세요.");
	}
	if (const FString Problem = RaiseOverGround(Route, TEXT("벨트")); !Problem.IsEmpty())
	{
		return Problem;
	}
	const std::vector<LinkBelt> Trunk = BeltsOf(Route);
	Belts.insert(Belts.end(), Trunk.begin(), Trunk.end());
	if (CrossesRock(Belts))
	{
		return TEXT("벨트가 지나는 자리를 바위나 절벽이 막고 있습니다. 다른 입구를 골라 주세요.");
	}
	const auto Boxes = [&] { return TrunkBoxes(MineCheck.Link); };
	return IsTaken(Boxes()) && !RaiseOverBelts(Route, Boxes) ? Taken : TEXT("");
}

bool AArchitectActor::RaiseOverBelts(LinkRoute& Route, TFunctionRef<TArray<FBeltBox>()> Boxes) const
{
	const LinkRoute Low = Route;
	double Near = Route.Joints.front().Z * 100.0;
	const auto Ground = [&](const LinkSpot& Spot) {
		Near = Spot.Belt == 0 ? Low.Joints.front().Z * 100.0 : Near;
		const FVector Point(Spot.X * 100.0, Spot.Y * 100.0, Near);
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		const bool bHit = TraceSurface(Point + FVector(0, 0, ArchitectMine::GroundUp), Point - FVector(0, 0, ArchitectMine::GroundDown), Hit, Surface, true);
		Near = bHit ? Hit.Z : Near;
		return bHit ? std::optional<double>(Hit.Z / 100.0) : std::nullopt;
	};
	const std::vector<Vector> Hurdles = HurdlesNear(*GetWorld(), Route, Boxes());
	if (!Hurdles.empty() && RaiseOver(Route, Ground, Hurdles) && !CrossesRock(BeltsOf(Route)) && !IsTaken(Boxes()))
	{
		return true;
	}
	Route = Low;
	return false;
}

bool AArchitectActor::IsTaken(const TArray<FBeltBox>& Boxes) const
{
	return Boxes.ContainsByPredicate([&](const FBeltBox& One) { return OverlapsBuilding(*GetWorld(), One.Site, One.Local, true, One.Joined); }) || HitsBelt(*GetWorld(), Boxes);
}

FString AArchitectActor::RaiseOverGround(LinkRoute& Route, const TCHAR* What) const
{
	using namespace ArchitectMine;
	std::vector<double> Heights;
	double Near = Route.Joints.front().Z * 100.0;
	for (const LinkSpot& Sample : SpotsOf(Route))
	{
		const FVector Point(Sample.X * 100.0, Sample.Y * 100.0, Near);
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!TraceSurface(Point + FVector(0, 0, GroundUp), Point - FVector(0, 0, GroundDown), Hit, Surface, true))
		{
			return FString::Printf(TEXT("%s가 지날 곳의 땅을 찾을 수 없습니다. 더 가까이에서 골라 주세요."), What);
		}
		Near = Hit.Z;
		Heights.push_back(Hit.Z / 100.0);
	}
	return RaiseLink(Route, Heights) ? FString() : FString::Printf(TEXT("땅이 가팔라 %s를 놓을 수 없습니다. 다른 입구를 골라 주세요."), What);
}

bool AArchitectActor::IsAboveGround(const std::vector<LinkBelt>& Belts) const
{
	constexpr double Step = 200.0;
	// 분배기의 폭까지 본다.
	constexpr double Beside = 180.0;
	for (const LinkBelt& Belt : Belts)
	{
		const int32 Parts = FMath::Max(1, FMath::CeilToInt32(Belt.Meters * 100.0 / Step));
		const FVector Across = FVector(-Belt.Arrive.Y, Belt.Arrive.X, 0.0).GetSafeNormal() * Beside;
		for (int32 Part = 0; Part <= Parts; ++Part)
		{
			const FVector At = PointOn(Belt, static_cast<double>(Part) / Parts);
			for (const FVector& Point : {At, At + Across, At - Across})
			{
				FVector Hit;
				ESurface Surface = ESurface::Ground;
				if (TraceSurface(Point + FVector(0, 0, ArchitectMine::GroundUp), Point - FVector(0, 0, BeltClearance * 100.0), Hit, Surface, true))
				{
					return false;
				}
			}
		}
	}
	return true;
}

bool AArchitectActor::CrossesRock(const std::vector<LinkBelt>& Belts) const
{
	constexpr int32 Pieces = 4;
	// 벨트에 실린 물건의 한가운데.
	const FVector Over(0.0, 0.0, 50.0);
	for (const LinkBelt& Belt : Belts)
	{
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const FVector From = PointOn(Belt, static_cast<double>(Piece) / Pieces) + Over;
			const FVector To = PointOn(Belt, static_cast<double>(Piece + 1) / Pieces) + Over;
			FVector Hit;
			ESurface Surface = ESurface::Ground;
			// 지형은 바깥쪽에서 들어올 때만 닿는다 → 양쪽에서 본다.
			if (TraceSurface(From, To, Hit, Surface, true) || TraceSurface(To, From, Hit, Surface, true))
			{
				return true;
			}
		}
	}
	return false;
}

void AArchitectActor::PlaceBeltPoles()
{
	PlacePoles(MineCheck.Link.Route, Game.BeltPoleHeights, MineCheck.Link.Poles);
	for (const ShareBranch& Branch : MineCheck.Link.Share.Branches)
	{
		PlacePoles(Branch.Route, Game.BeltPoleHeights, MineCheck.Link.Poles);
	}
}

void AArchitectActor::PlacePoles(const LinkRoute& Route, const TArray<double>& Heights, TArray<FBeltPole>& Poles) const
{
	constexpr double Around = 80.0;
	const std::vector<Vector>& Joints = Route.Joints;
	for (std::size_t Index = 1; Index + 1 < Joints.size(); ++Index)
	{
		const FVector Top = FVector(Joints[Index].X, Joints[Index].Y, Joints[Index].Z) * 100.0;
		const FVector Ahead = FVector(Joints[Index].X - Joints[Index - 1].X, Joints[Index].Y - Joints[Index - 1].Y, 0.0);
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!TraceSurface(Top, Top - FVector(0, 0, ArchitectMine::GroundDown), Hit, Surface, true) || Top.Z - Hit.Z < ArchitectMine::LeastPole)
		{
			continue;
		}
		// 남는 길이는 땅에 묻는다.
		const double Tall = Top.Z - Hit.Z;
		const double* Height = Heights.FindByPredicate([&](double One) { return One >= Tall - 1.0; });
		if (Height != nullptr && !OverlapsBuilding(*GetWorld(), FTransform(Top), FBox(FVector(-Around, -Around, -Tall), FVector(Around, Around, 0.0))))
		{
			Poles.Add({FTransform(Ahead.Rotation(), Top - FVector(0, 0, *Height)), *Height});
		}
	}
}

void AArchitectActor::DrawRing(const FVector& Center, double Radius, const FLinearColor& Tint)
{
	constexpr int32 Sides = 24;
	const auto Rim = [&](int32 Side) { return Center + FRotator(0.0, 360.0 * Side / Sides, 0.0).Vector() * Radius; };
	for (int32 Side = 0; Side < Sides; ++Side)
	{
		Lines->DrawLine(Rim(Side), Rim(Side + 1), Tint, SDPG_World, ArchitectMine::LineThick, ArchitectMine::LineLife);
	}
}

void AArchitectActor::DrawBelts(const std::vector<LinkBelt>& Belts, const FLinearColor& Tint)
{
	constexpr int32 Pieces = 6;
	for (const LinkBelt& Belt : Belts)
	{
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			Lines->DrawLine(PointOn(Belt, static_cast<double>(Piece) / Pieces), PointOn(Belt, static_cast<double>(Piece + 1) / Pieces), Tint, SDPG_World, ArchitectMine::LineThick, ArchitectMine::LineLife);
		}
	}
}

void AArchitectActor::DrawPoles(const TArray<FBeltPole>& Poles, const FLinearColor& Tint)
{
	for (const FBeltPole& Pole : Poles)
	{
		const FVector Foot = Pole.Transform.GetLocation();
		Lines->DrawLine(Foot, Foot + FVector(0, 0, Pole.Height), Tint, SDPG_World, ArchitectMine::LineThick, ArchitectMine::LineLife);
	}
}

void AArchitectActor::DrawMine()
{
	if (OnPipe())
	{
		DrawPipe();
		return;
	}
	if (OnWire())
	{
		DrawWire();
		return;
	}
	const AFGResourceNode* Node = MineCheck.Link.Node.Get();
	const UFGFactoryConnectionComponent* Outlet = MineCheck.Link.Outlet.Get();
	if (Node == nullptr && Outlet == nullptr)
	{
		return;
	}
	const double Ring = Outlet != nullptr ? 130.0 : 400.0;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ShortageText.IsEmpty();
	const FLinearColor Ink = bGood ? FLinearColor(0.1f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.05f, 0.05f);
	const auto Draw = [&](const FVector& From, const FVector& To, const FLinearColor& Tint) { Lines->DrawLine(From, To, Tint, SDPG_World, ArchitectMine::LineThick, ArchitectMine::LineLife); };
	const FVector Center = (Outlet != nullptr ? Outlet->GetConnectorLocation() : Node->GetPlacementLocation(Node->GetActorLocation())) + FVector(0, 0, 60.0);
	DrawRing(Center, Ring, bGood && !RoadStart ? FLinearColor::White : Ink);
	const LinkRoute& Route = MineCheck.Link.Route;
	if (Route.Joints.empty())
	{
		return;
	}
	const FTransform Miner = Node != nullptr ? MinerTransform(*Node, Route) : FTransform::Identity;
	const FBox Box = MinerBox();
	const auto Corner = [&](int32 Index, double Z) { return Miner.TransformPosition(FVector(Index == 0 || Index == 3 ? Box.Min.X : Box.Max.X, Index < 2 ? Box.Min.Y : Box.Max.Y, Z)); };
	for (int32 Index = 0; Node != nullptr && Index < 4; ++Index)
	{
		Draw(Corner(Index, Box.Min.Z), Corner((Index + 1) % 4, Box.Min.Z), Ink);
		Draw(Corner(Index, Box.Max.Z), Corner((Index + 1) % 4, Box.Max.Z), Ink);
		Draw(Corner(Index, Box.Min.Z), Corner(Index, Box.Max.Z), Ink);
	}
	std::vector<LinkBelt> Belts = BeltsOf(Route);
	for (const ShareBelt& One : BeltsOf(MineCheck.Link.Share))
	{
		Belts.push_back(One.Belt);
	}
	const auto DrawBody = [&](const FTransform& Site) {
		constexpr double Half = 200.0;
		const auto Edge = [&](int32 Index) { return Site.TransformPosition(FVector(Index == 0 || Index == 3 ? -Half : Half, Index < 2 ? -Half : Half, 0.0)); };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Draw(Edge(Index), Edge((Index + 1) % 4), Ink);
		}
	};
	for (const FBeltBox& One : SpliceBoxes(MineCheck.Link))
	{
		DrawBody(One.Site);
	}
	const FRotator Facing = FacingOf(MineCheck.Link.Share);
	for (const ShareBranch& Branch : MineCheck.Link.Share.Branches)
	{
		if (Branch.Splitter)
		{
			DrawBody(FTransform(Facing, FVector(Branch.Splitter->X, Branch.Splitter->Y, Branch.Splitter->Z) * 100.0));
		}
		if (Branch.Lift)
		{
			const FVector Top = FVector(Branch.Lift->X, Branch.Lift->Y, Branch.Lift->Z) * 100.0;
			Draw(Top, Top - FVector(0, 0, MineCheck.Link.Share.Rise * 100.0), Ink);
		}
	}
	DrawBelts(Belts, bGood ? FLinearColor::White : Ink);
	DrawPoles(MineCheck.Link.Poles, Ink);
}

void AArchitectActor::ForgetStart()
{
	MineNode.Reset();
	MineOutlet.Reset();
	PipeOutlet.Reset();
	PowerFrom.Reset();
}

void AArchitectActor::ClickMine()
{
	if (OnPipe())
	{
		ClickPipe();
		return;
	}
	if (OnWire())
	{
		ClickWire();
		return;
	}
	if (!RoadStart)
	{
		const UFGFactoryConnectionComponent* Outlet = MineCheck.Link.Outlet.Get();
		if (RoadCheck.Problem.IsEmpty() && (Outlet != nullptr || MineCheck.Link.Node.IsValid()))
		{
			ForgetStart();
			MineNode = MineCheck.Link.Node;
			MineOutlet = MineCheck.Link.Outlet;
			RoadStart = Outlet != nullptr ? Outlet->GetConnectorLocation() : MineNode->GetActorLocation();
			RoadCheck.bPlanned = false;
		}
		return;
	}
	Game.UpdateUnlocks(*GetWorld());
	MineSearch = FMineSearch();
	PlanMine();
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !MineCheck.Inlet.IsValid() || !RoadCheck.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}
	const FMineCheck Done = MineCheck;
	const std::vector<ItemAmount> Cost = RoadCheck.Cost;
	const FBuildOutcome Outcome = LinkMine(*GetWorld(), Game, Done.Link);
	if (!Outcome.bSucceeded)
	{
		StopPreview();
		const int32 Broken = RejoinBelts(*GetWorld(), Game, Outcome);
		UndoBuild(Outcome);
		if (Broken > 0)
		{
			Notify(NoticeKind::Error, TEXT("벨트가 끊긴 채 남았습니다"), TEXT("분배기나 병합기를 끼우려던 자리를 직접 이어 주세요."));
		}
		return;
	}
	Game.Consume(*Character, Cost);
	RoadStart.Reset();
	RoadCheck = FRoadCheck();
	MineCheck = FMineCheck();
	if (Done.Link.Outlet.IsValid())
	{
		Notify(NoticeKind::Success, TEXT("벨트를 이었습니다"), FString::Printf(TEXT("%s 분당 %s개를 보냅니다. 이어서 다른 출구나 광맥을 고를 수 있습니다."), *ArchitectMine::NameOf(Done.Item), *Tidy(Done.Link.Grades.PerMinute)));
		return;
	}
	Notify(NoticeKind::Success, TEXT("광맥을 이었습니다"), FString::Printf(TEXT("채굴기에 전력 %s MW 를 이으면 분당 %s개를 보냅니다. 이어서 전봇대와 채굴기를 고르면 전력을 잇습니다."), *Tidy(MinerMegawatts(Done.Link.Grades.Miner)), *Tidy(Done.Link.Grades.PerMinute)));
}

double AArchitectActor::MinerMegawatts(std::size_t Grade) const
{
	const AFGBuildableFactory* Miner = Cast<AFGBuildableFactory>(Game.Miners[static_cast<int32>(Grade)].Class.GetDefaultObject());
	return Miner != nullptr ? Miner->GetProducingPowerConsumptionBase() : 0.0;
}

FHudState AArchitectActor::MineHudState() const
{
	if (OnPipe())
	{
		return PipeHudState();
	}
	if (OnWire())
	{
		return WireHudState();
	}
	using namespace ArchitectMine;
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bMine = true;
	State.bHasStart = RoadStart.IsSet();
	const AFGResourceNode* Node = RoadStart ? MineNode.Get() : MineCheck.Link.Node.Get();
	State.bOutlet = RoadStart ? MineOutlet.IsValid() : MineCheck.Link.Outlet.IsValid();
	if ((Node == nullptr && !State.bOutlet) || !RoadCheck.bPlanned)
	{
		State.Title = FText::FromString(TEXT("연결"));
		return State;
	}
	const LinkGrades& Grades = MineCheck.Link.Grades;
	const FString Raw = !State.bOutlet ? FString::Printf(TEXT("%s · %s"), *NameOf(Node->GetResourceClass()), *PurityOf(*Node).Name.ToString()) : MineCheck.Item ? NameOf(MineCheck.Item) : FString(MineCheck.bDock ? TEXT("하역장") : TEXT("출구"));
	const bool bHasInlet = MineCheck.Inlet.IsValid();
	State.Title = FText::FromString(Raw);
	const double Rest = FMath::Max(0.0, FMath::Min(MineCheck.Most, MineCheck.Load.FromRate) - MineCheck.Load.Used);
	const FString Given = MineCheck.bDock ? FString(MineCheck.Item ? TEXT("내린 물건을 보냅니다") : TEXT("입구가 쓰는 재료를 보냅니다")) : FString::Printf(TEXT("분당 %s개%s"), *Tidy(MineCheck.Most), State.bOutlet ? MineCheck.Load.Used > 0.0 ? *FString::Printf(TEXT(" · 남는 양 %s개"), *Tidy(Rest)) : TEXT("") : TEXT("까지"));
	const FString Through = MineCheck.Link.Fork && MineCheck.Link.Join ? TEXT(" · 분배기와 병합기") : MineCheck.Link.Fork ? TEXT(" · 분배기") : MineCheck.Link.Join ? TEXT(" · 병합기") : TEXT("");
	if (!bAiming || (RoadStart && !bHasInlet && RoadCheck.Problem.IsEmpty()))
	{
		State.Snap = FText::FromString(MineCheck.Most > 0.0 ? Given : FString());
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
	if (State.bOutlet)
	{
		State.Title = FText::FromString(FString::Printf(TEXT("%s · %s"), *Raw, *Game.BeltOf(Grades.Belt).Name.ToString()));
		State.Snap = FText::FromString(FString::Printf(TEXT("분당 %s개%s"), *Tidy(Grades.PerMinute), *Through));
		if (MineCheck.Flow)
		{
			State.Advice = FText::FromString(SharedAdvice());
			return State;
		}
		const double Spare = Grades.PerMinute - MineCheck.Need.value_or(Grades.PerMinute);
		TArray<FString> Notes;
		if (MineCheck.bDock && MineCheck.Need && Grades.Missing <= 0.5)
		{
			Notes.Add(FString::Printf(TEXT("기계가 쉬지 않으려면 하역장에 분당 %s개를 내려야 합니다."), *Tidy(*MineCheck.Need)));
		}
		if (!MineCheck.bDock && MineCheck.Most - Grades.PerMinute > 0.5)
		{
			Notes.Add(FString::Printf(TEXT("출구에서는 분당 %s개가 나오지만 해제한 벨트로는 %s개까지 나릅니다."), *Tidy(MineCheck.Most), *Tidy(Grades.PerMinute)));
		}
		if (Grades.Missing > 0.5 || Spare > 0.5)
		{
			Notes.Add(FString::Printf(TEXT("입구에는 분당 %s개가 들어 %s개가 %s."), *Tidy(*MineCheck.Need), *Tidy(FMath::Max(Grades.Missing, Spare)), Spare > 0.5 ? TEXT("남습니다") : TEXT("모자랍니다")));
		}
		State.Advice = FText::FromString(FString::Join(Notes, TEXT(" ")));
		return State;
	}
	State.Title = FText::FromString(FString::Printf(TEXT("%s · %s · %s"), *Raw, *Game.Miners[static_cast<int32>(Grades.Miner)].Name.ToString(), *Game.BeltOf(Grades.Belt).Name.ToString()));
	const int32 Inlets = MineCheck.Link.Inlets.Num();
	const FString Flow = FString::Printf(TEXT("분당 %s개"), *Tidy(Grades.PerMinute));
	State.Snap = FText::FromString(Inlets > 1 ? FString::Printf(TEXT("%s · 입구 %d곳"), *Flow, Inlets) : Flow + Through);
	FString Advice = FString::Printf(TEXT("채굴기에 전력 %s MW 를 이어 주세요."), *Tidy(MinerMegawatts(Grades.Miner)));
	if (MineCheck.Flow)
	{
		Advice += TEXT(" ") + SharedAdvice();
	}
	else if (MineCheck.Need)
	{
		const double Left = MineCheck.Most - *MineCheck.Need;
		Advice += Grades.Missing > 0.0 ? FString::Printf(TEXT(" 입구에는 분당 %s개가 들어 %s개가 모자랍니다."), *Tidy(*MineCheck.Need), *Tidy(Grades.Missing))
			: Left > 0.5 ? FString::Printf(TEXT(" 입구에는 분당 %s개가 들어 광맥에 %s개가 남습니다."), *Tidy(*MineCheck.Need), *Tidy(Left))
			: Inlets > 1 ? FString::Printf(TEXT(" 입구에는 분당 %s개가 듭니다."), *Tidy(*MineCheck.Need)) : FString();
	}
	State.Advice = FText::FromString(Advice);
	return State;
}

FString AArchitectActor::SharedAdvice() const
{
	constexpr double Noticed = 0.5;
	const SpliceLoad& Load = MineCheck.Load;
	const SpliceFlow& Flow = *MineCheck.Flow;
	TArray<FString> Notes;
	if (Flow.PerMinute - MineCheck.Link.Grades.PerMinute > Noticed)
	{
		Notes.Add(FString::Printf(TEXT("해제한 벨트로는 분당 %s개까지 나릅니다."), *Tidy(MineCheck.Link.Grades.PerMinute)));
	}
	if (Flow.IsIntoSlow || Flow.IsFromSlow)
	{
		Notes.Add(FString::Printf(TEXT("%s 벨트가 분당 %s개까지만 날라 %s개가 모자랍니다."), Flow.IsIntoSlow ? TEXT("입구 앞") : TEXT("이미 이어진"), *Tidy(Flow.IsIntoSlow ? Load.IntoRate : Load.FromRate), *Tidy(Flow.Missing)));
	}
	else if (Flow.Missing > Noticed)
	{
		Notes.Add(Load.Used > 0.0 ? FString::Printf(TEXT("이미 이어진 곳까지 모두 채우려면 분당 %s개까지 모자랄 수 있습니다."), *Tidy(Flow.Missing)) : FString::Printf(TEXT("입구를 채우려면 분당 %s개가 모자랍니다."), *Tidy(Flow.Missing)));
	}
	else if (Load.Need && *Load.Need - Load.Had <= Noticed)
	{
		Notes.Add(TEXT("이 입구에는 이미 필요한 만큼 들어옵니다."));
	}
	else if (MineCheck.bDock && Load.Need)
	{
		Notes.Add(FString::Printf(TEXT("기계가 쉬지 않으려면 하역장에 분당 %s개를 내려야 합니다."), *Tidy(Load.Used + *Load.Need - Load.Had)));
	}
	return FString::Join(Notes, TEXT(" "));
}

void AArchitectActor::FillMineMenu(FMenuState& State) const
{
	for (const FNodePurity& Purity : Game.Purities)
	{
		State.MinePurities.Add(Purity.Name);
	}
	for (int32 Index = 0; Index < Game.Miners.Num(); ++Index)
	{
		const MinerGrade& Grade = Game.Catalog.Miners[static_cast<std::size_t>(Index)];
		FMinerRow Row{Game.Miners[Index].Name, !Grade.Unlocked};
		for (const FNodePurity& Purity : Game.Purities)
		{
			Row.Rates.Add(FText::FromString(FString::Printf(TEXT("분당 %s"), *Tidy(Grade.PerMinute * Purity.Speed))));
		}
		State.Miners.Add(MoveTemp(Row));
	}
	if (!Game.Catalog.Unlocked[SlotOf(0, Part::Belt)])
	{
		State.RoadBlocked = FText::FromString(FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::Belt})));
		return;
	}
	const std::optional<LinkGrades> Least = GradesFor(0.0, 1.0, Game.Catalog);
	if (!Least)
	{
		State.DesignNote = FText::FromString(TEXT("광맥을 이으려면 먼저 해제해야 합니다: 채굴기") + Game.MinerHint());
	}
	const auto Sample = RouteLink(Vector{}, {{ArchitectMine::SampleMeters, 0.0, MinerPortHeight}, 1.0, 0.0});
	const LinkRoute& Route = std::get<LinkRoute>(Sample);
	const std::int32_t Poles = Game.bBeltPole ? static_cast<std::int32_t>(Route.Joints.size()) - 2 : 0;
	FillWayMaterials(State, Least ? LinkCost(Route, *Least, Poles, Game.Catalog) : BeltCost(Route, 0, Poles, Game.Catalog));
}
