#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "ArchitectActor.h"
#include "Buildables/FGBuildableFactory.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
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

Vector Meters(const FVector& At) { return {At.X / 100.0, At.Y / 100.0, At.Z / 100.0}; }

FString RawOf(const AFGResourceNode& Node) { return UFGItemDescriptor::GetItemName(Node.GetResourceClass()).ToString(); }

const TCHAR* Why(LinkProblem Problem)
{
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
	const FString HeldShortage = MoveTemp(ShortageText);
	FMineSearch Search = MoveTemp(MineSearch);
	MineSearch = FMineSearch();
	RoadCheck = FRoadCheck();
	RoadCheck.bPlanned = true;
	MineCheck = FMineCheck();
	ShortageText.Empty();
	AFGResourceNode* Node = RoadStart ? MineNode.Get() : NodeNear(*GetWorld(), RoadAim, NodeReach);
	if (Node == nullptr)
	{
		RoadCheck.Problem = RoadStart ? TEXT("고른 광맥을 찾을 수 없습니다. 오른쪽 클릭으로 다시 골라 주세요.") : TEXT("");
		return;
	}
	MineCheck.Link.Node = Node;
	MineCheck.Purity = PurityOf(*Node);
	const std::optional<LinkGrades> Most = GradesFor(std::nullopt, MineCheck.Purity.Speed, Game.Catalog);
	if (Node->IsOccupied())
	{
		RoadCheck.Problem = TEXT("이미 쓰고 있는 광맥입니다. 다른 광맥을 골라 주세요.");
		return;
	}
	if (!Most)
	{
		RoadCheck.Problem = TEXT("먼저 해제해야 합니다: 채굴기") + Game.MinerHint();
		return;
	}
	MineCheck.Link.Grades = *Most;
	MineCheck.Most = Most->PerMinute;
	if (!RoadStart)
	{
		return;
	}

	FVector Eye;
	FRotator Look;
	GetController()->GetPlayerViewPoint(Eye, Look);
	const TOptional<FMineInlet> Inlet = InletNear(*GetWorld(), Eye, RoadAim, InletReach);
	if (!Inlet)
	{
		return;
	}
	MineCheck.Inlet = Inlet->Port;
	const FString Raw = RawOf(*Node);
	const FInletUse Use = UseOf(*Inlet->Port, Node->GetResourceClass());
	if (Use.bRefuses || Use.bFed)
	{
		RoadCheck.Problem = Use.bRefuses ? FString::Printf(TEXT("이 입구의 기계가 쓰지 않는 원료입니다 (%s). 다른 입구나 광맥을 골라 주세요."), *Raw)
			: FString::Printf(TEXT("이 입구의 기계에는 같은 원료(%s)가 다른 벨트로 이미 들어옵니다. 다른 입구를 골라 주세요."), *Raw);
		return;
	}
	TArray<FMineInlet> Chosen;
	std::vector<ShareTarget> Targets;
	for (const FSharedInlet& One : SharedInlets(*Inlet, Use))
	{
		Chosen.Add(One.Inlet);
		Targets.push_back({One.Inlet.Target, FMath::Min(One.PerMinute, MineCheck.Most)});
	}
	const FVector NodeAway = Node->GetActorLocation() - Inlet->Port->GetConnectorLocation();
	const double Nearer = NodeAway.Y * Inlet->Target.IntoX - NodeAway.X * Inlet->Target.IntoY >= 0.0 ? 1.0 : -1.0;
	struct FCandidate
	{
		int32 Count;
		double Rise;
		double Side;
	};
	TArray<FCandidate> Candidates;
	for (int32 Count = Chosen.Num(); Count > 0; --Count)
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
	if (Search.Node != Node || Search.Inlet != Inlet->Port || Search.Inlets != Chosen.Num())
	{
		Search = FMineSearch{Node, Inlet->Port, Chosen.Num()};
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
			if (HeldMine.Inlet == Inlet->Port && HeldMine.Link.Node == Node)
			{
				RoadCheck = HeldRoad;
				MineCheck = HeldMine;
				ShortageText = HeldShortage;
			}
			return;
		}
		const FCandidate& One = Candidates[Index];
		const std::vector<ShareTarget> Fed(Targets.begin(), Targets.begin() + One.Count);
		MineCheck = Blank;
		MineCheck.Need = Use.PerMinute;
		if (One.Count > 1)
		{
			MineCheck.Need = std::accumulate(Fed.begin(), Fed.end(), 0.0, [](double Sum, const ShareTarget& Each) { return Sum + Each.PerMinute; });
		}
		MineCheck.Link.Grades = *GradesFor(MineCheck.Need, MineCheck.Purity.Speed, Game.Catalog);
		for (int32 Each = 0; Each < One.Count; ++Each)
		{
			MineCheck.Link.Inlets.Add(Chosen[Each].Port);
		}
		MineCheck.Link.Share = ShareInlets(Fed, One.Side, One.Rise, Game.Catalog);
		RoadCheck.Problem = FitMine(*Node);
		if (RoadCheck.Problem.IsEmpty())
		{
			if (Game.bBeltPole)
			{
				PlaceBeltPoles();
			}
			RoadCheck.Cost = LinkCost(MineCheck.Link.Route, MineCheck.Link.Grades, MineCheck.Link.Poles.Num(), Game.Catalog);
			AddCost(RoadCheck.Cost, ShareCost(MineCheck.Link.Share, Game.Catalog), 1);
			CheckShortage();
			return;
		}
		if (One.Rise == 0.0 && One.Side == Nearer)
		{
			Search.First = RoadCheck.Problem;
			Search.Shown = MineCheck;
		}
	}
	RoadCheck.Problem = Search.First;
	MineCheck = Search.Shown;
}

TArray<AArchitectActor::FSharedInlet> AArchitectActor::SharedInlets(const FMineInlet& Aimed, const FInletUse& Use) const
{
	TArray<FSharedInlet> Beside{{Aimed, Use.PerMinute.value_or(MineCheck.Most)}};
	std::vector<ShareInlet> Known{{0.0, Use.PerMinute, Use.Machines}};
	if (Game.Catalog.Unlocked[SlotOf(0, Part::Splitter)] && Use.PerMinute && *Use.PerMinute < MineCheck.Most)
	{
		for (const FMineInlet& One : InletsBeside(*GetWorld(), Aimed))
		{
			const FInletUse Other = UseOf(*One.Port, MineCheck.Link.Node->GetResourceClass());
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

FString AArchitectActor::FitMine(const AFGResourceNode& Node)
{
	using namespace ArchitectMine;
	const TCHAR* const Steep = TEXT("땅이 가팔라 벨트를 놓을 수 없습니다. 다른 입구나 광맥을 골라 주세요.");
	const TCHAR* const Taken = TEXT("벨트가 지나는 자리에 다른 건물이 있습니다.");
	const auto Routed = RouteLink(Meters(Node.GetPlacementLocation(Node.GetActorLocation())), MineCheck.Link.Share.Entry);
	if (const LinkProblem* Problem = std::get_if<LinkProblem>(&Routed))
	{
		return Why(*Problem);
	}
	LinkRoute& Route = MineCheck.Link.Route;
	Route = std::get<LinkRoute>(Routed);
	if (OverlapsBuilding(*GetWorld(), MinerTransform(Node, Route), MinerBox()))
	{
		return TEXT("채굴기가 놓일 자리에 다른 건물이 있습니다.");
	}
	const auto IsTaken = [&](const TArray<FBeltBox>& Boxes) {
		return Boxes.ContainsByPredicate([&](const FBeltBox& One) { return OverlapsBuilding(*GetWorld(), One.Site, One.Local, true, One.Joined); });
	};
	if (IsTaken(ShareBoxes(MineCheck.Link)))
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
		return Steep;
	}
	std::vector<double> Heights;
	double Near = Node.GetActorLocation().Z;
	for (const LinkSpot& Sample : SpotsOf(Route))
	{
		const FVector Point(Sample.X * 100.0, Sample.Y * 100.0, Near);
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!TraceSurface(Point + FVector(0, 0, GroundUp), Point - FVector(0, 0, GroundDown), Hit, Surface, true))
		{
			return TEXT("벨트가 지날 곳의 땅을 찾을 수 없습니다. 더 가까이에서 골라 주세요.");
		}
		Near = Hit.Z;
		Heights.push_back(Hit.Z / 100.0);
	}
	if (!RaiseLink(Route, Heights))
	{
		return Steep;
	}
	const std::vector<LinkBelt> Trunk = BeltsOf(Route);
	Belts.insert(Belts.end(), Trunk.begin(), Trunk.end());
	if (CrossesRock(Belts))
	{
		return TEXT("벨트가 지나는 자리를 바위나 절벽이 막고 있습니다. 다른 입구나 광맥을 골라 주세요.");
	}
	return IsTaken(TrunkBoxes(MineCheck.Link)) ? Taken : TEXT("");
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
	PlaceBeltPoles(MineCheck.Link.Route);
	for (const ShareBranch& Branch : MineCheck.Link.Share.Branches)
	{
		PlaceBeltPoles(Branch.Route);
	}
}

void AArchitectActor::PlaceBeltPoles(const LinkRoute& Route)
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
		const double* Height = Game.BeltPoleHeights.FindByPredicate([&](double One) { return One >= Tall - 1.0; });
		if (Height != nullptr && !OverlapsBuilding(*GetWorld(), FTransform(Top), FBox(FVector(-Around, -Around, -Tall), FVector(Around, Around, 0.0))))
		{
			MineCheck.Link.Poles.Add({FTransform(Ahead.Rotation(), Top - FVector(0, 0, *Height)), *Height});
		}
	}
}

void AArchitectActor::DrawMine()
{
	const AFGResourceNode* Node = MineCheck.Link.Node.Get();
	if (Node == nullptr)
	{
		return;
	}
	constexpr float Life = 0.5f;
	constexpr float Thick = 12.0f;
	constexpr double Ring = 400.0;
	constexpr int32 Sides = 24;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ShortageText.IsEmpty();
	const FLinearColor Ink = bGood ? FLinearColor(0.1f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.05f, 0.05f);
	const auto Draw = [&](const FVector& From, const FVector& To, const FLinearColor& Tint) { Lines->DrawLine(From, To, Tint, SDPG_World, Thick, Life); };
	const FVector Center = Node->GetPlacementLocation(Node->GetActorLocation()) + FVector(0, 0, 60.0);
	const auto Rim = [&](int32 Side) { return Center + FRotator(0.0, 360.0 * Side / Sides, 0.0).Vector() * Ring; };
	for (int32 Side = 0; Side < Sides; ++Side)
	{
		Draw(Rim(Side), Rim(Side + 1), bGood && !RoadStart ? FLinearColor::White : Ink);
	}
	const LinkRoute& Route = MineCheck.Link.Route;
	if (Route.Joints.empty())
	{
		return;
	}
	const FTransform Miner = MinerTransform(*Node, Route);
	const FBox Box = MinerBox();
	const auto Corner = [&](int32 Index, double Z) { return Miner.TransformPosition(FVector(Index == 0 || Index == 3 ? Box.Min.X : Box.Max.X, Index < 2 ? Box.Min.Y : Box.Max.Y, Z)); };
	for (int32 Index = 0; Index < 4; ++Index)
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
	const FRotator Facing = FacingOf(MineCheck.Link.Share);
	for (const ShareBranch& Branch : MineCheck.Link.Share.Branches)
	{
		constexpr double HalfSplitter = 200.0;
		if (Branch.Splitter)
		{
			const FTransform Splitter(Facing, FVector(Branch.Splitter->X, Branch.Splitter->Y, Branch.Splitter->Z) * 100.0);
			const auto Edge = [&](int32 Index) { return Splitter.TransformPosition(FVector(Index == 0 || Index == 3 ? -HalfSplitter : HalfSplitter, Index < 2 ? -HalfSplitter : HalfSplitter, 0.0)); };
			for (int32 Index = 0; Index < 4; ++Index)
			{
				Draw(Edge(Index), Edge((Index + 1) % 4), Ink);
			}
		}
		if (Branch.Lift)
		{
			const FVector Top = FVector(Branch.Lift->X, Branch.Lift->Y, Branch.Lift->Z) * 100.0;
			Draw(Top, Top - FVector(0, 0, MineCheck.Link.Share.Rise * 100.0), Ink);
		}
	}
	for (const LinkBelt& Belt : Belts)
	{
		constexpr int32 Pieces = 6;
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			Draw(PointOn(Belt, static_cast<double>(Piece) / Pieces), PointOn(Belt, static_cast<double>(Piece + 1) / Pieces), bGood ? FLinearColor::White : Ink);
		}
	}
	for (const FBeltPole& Pole : MineCheck.Link.Poles)
	{
		Draw(Pole.Transform.GetLocation(), Pole.Transform.GetLocation() + FVector(0, 0, Pole.Height), Ink);
	}
}

void AArchitectActor::ClickMine()
{
	if (!RoadStart)
	{
		if (RoadCheck.Problem.IsEmpty() && MineCheck.Link.Node.IsValid())
		{
			MineNode = MineCheck.Link.Node;
			RoadStart = MineNode->GetActorLocation();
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
		UndoBuild(Outcome);
		return;
	}
	Game.Consume(*Character, Cost);
	RoadStart.Reset();
	RoadCheck = FRoadCheck();
	MineCheck = FMineCheck();
	Notify(NoticeKind::Success, TEXT("광맥을 이었습니다"), FString::Printf(TEXT("채굴기에 전력 %s MW 를 이으면 분당 %s개를 보냅니다. 이어서 다른 광맥을 고를 수 있습니다."), *Tidy(MinerMegawatts(Done.Link.Grades.Miner)), *Tidy(Done.Link.Grades.PerMinute)));
}

double AArchitectActor::MinerMegawatts(std::size_t Grade) const
{
	const AFGBuildableFactory* Miner = Cast<AFGBuildableFactory>(Game.Miners[static_cast<int32>(Grade)].Class.GetDefaultObject());
	return Miner != nullptr ? Miner->GetProducingPowerConsumptionBase() : 0.0;
}

FHudState AArchitectActor::MineHudState() const
{
	using namespace ArchitectMine;
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bMine = true;
	State.bHasStart = RoadStart.IsSet();
	const AFGResourceNode* Node = RoadStart ? MineNode.Get() : MineCheck.Link.Node.Get();
	if (Node == nullptr || !RoadCheck.bPlanned)
	{
		State.Title = FText::FromString(TEXT("채굴"));
		return State;
	}
	const LinkGrades& Grades = MineCheck.Link.Grades;
	const FString Raw = FString::Printf(TEXT("%s · %s"), *RawOf(*Node), *PurityOf(*Node).Name.ToString());
	const bool bHasInlet = MineCheck.Inlet.IsValid();
	State.Title = FText::FromString(Raw);
	if (!bAiming || (RoadStart && !bHasInlet && RoadCheck.Problem.IsEmpty()))
	{
		State.Snap = FText::FromString(MineCheck.Most > 0.0 ? FString::Printf(TEXT("분당 %s개까지"), *Tidy(MineCheck.Most)) : FString());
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
		State.Snap = FText::FromString(FString::Printf(TEXT("분당 %s개까지"), *Tidy(MineCheck.Most)));
		return State;
	}
	State.Title = FText::FromString(FString::Printf(TEXT("%s · %s · %s"), *Raw, *Game.Miners[static_cast<int32>(Grades.Miner)].Name.ToString(), *Game.BeltOf(Grades.Belt).Name.ToString()));
	const int32 Inlets = MineCheck.Link.Inlets.Num();
	const FString Flow = FString::Printf(TEXT("분당 %s개"), *Tidy(Grades.PerMinute));
	State.Snap = FText::FromString(Inlets > 1 ? FString::Printf(TEXT("%s · 입구 %d곳"), *Flow, Inlets) : Flow);
	FString Advice = FString::Printf(TEXT("채굴기에 전력 %s MW 를 이어 주세요."), *Tidy(MinerMegawatts(Grades.Miner)));
	if (MineCheck.Need)
	{
		const double Left = MineCheck.Most - *MineCheck.Need;
		Advice += Grades.Missing > 0.0 ? FString::Printf(TEXT(" 입구에는 분당 %s개가 들어 %s개가 모자랍니다."), *Tidy(*MineCheck.Need), *Tidy(Grades.Missing))
			: Left > 0.5 ? FString::Printf(TEXT(" 입구에는 분당 %s개가 들어 광맥에 %s개가 남습니다."), *Tidy(*MineCheck.Need), *Tidy(Left))
			: Inlets > 1 ? FString::Printf(TEXT(" 입구에는 분당 %s개가 듭니다."), *Tidy(*MineCheck.Need)) : FString();
	}
	State.Advice = FText::FromString(Advice);
	return State;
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
	const std::optional<LinkGrades> Least = GradesFor(0.0, 1.0, Game.Catalog);
	if (!Least)
	{
		State.RoadBlocked = FText::FromString(TEXT("먼저 해제해야 합니다: 채굴기") + Game.MinerHint());
		return;
	}
	const auto Sample = RouteLink({}, {{ArchitectMine::SampleMeters, 0.0, MinerPortHeight}, 1.0, 0.0});
	const LinkRoute& Route = std::get<LinkRoute>(Sample);
	FillWayMaterials(State, LinkCost(Route, *Least, Game.bBeltPole ? static_cast<std::int32_t>(Route.Joints.size()) - 2 : 0, Game.Catalog));
}
