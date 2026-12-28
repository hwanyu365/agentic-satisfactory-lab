#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableWire.h"
#include "Camera/CameraActor.h"
#include "CheckActor.h"
#include "FGBuildableSubsystem.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipeManager.h"
#include "GameFramework/PlayerController.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace WireCheck
{
const FVector Flat(-160000.0, -200000.0, 60000.0);
constexpr double FlatSize = 80000.0;
constexpr double PowerSeconds = 60.0;

FVector FootOf(const UFGPowerConnectionComponent& Port) { return Port.GetOwner()->GetActorLocation() + FVector(0.0, 0.0, 100.0); }

int32 Running(const TArray<FBuiltPart>& Built)
{
	int32 Count = 0;
	for (const FBuiltPart& One : Built)
	{
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(One.Actor.Get());
		Count += Machine != nullptr && Machine->HasPower() && Machine->IsProducing() ? 1 : 0;
	}
	return Count;
}

int32 Powered(const TArray<FBuiltPart>& Built)
{
	int32 Count = 0;
	for (const FBuiltPart& One : Built)
	{
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(One.Actor.Get());
		Count += Machine != nullptr && Machine->HasPower() ? 1 : 0;
	}
	return Count;
}
}

UFGPowerConnectionComponent* ACheckActor::PutPole(const FVector& At, double Megawatts, int32 Generators)
{
	const FPart& What = Game.PartOf(Part::PowerPole);
	AFGBuildable* Pole = AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(What.Class, FTransform(At));
	Pole->SetBuiltWithRecipe(What.Recipe);
	Pole->FinishSpawning(FTransform(At));
	UFGPowerConnectionComponent* Port = Pole->FindComponentByClass<UFGPowerConnectionComponent>();
	for (int32 Index = 0; Index < Generators; ++Index)
	{
		if (!GivePower(*Port, Megawatts))
		{
			Fail(TEXT("pole power"));
		}
	}
	return Port;
}

void ACheckActor::StartWire()
{
	using namespace WireCheck;
	Ground(Flat - FVector(0.0, 0.0, 100.0), FVector(FlatSize, FlatSize, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(Flat + FVector(-29000.0, 29000.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Request One;
	One.Item = Product::IronPlate;
	One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0);
	Add(TEXT("plates"), One);
	Factories[0].Site = FTransform(Flat + FVector(8000.0, 0.0, 0.0));
	Then(1.0, [this] {
		Play->OpenMenu();
		Play->HandleKey(EKeys::Escape, false);
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		const FPart& Line = Play->Game.PartOf(Part::PowerLine);
		for (const FPart& Part : Play->Game.Parts)
		{
			if (Part.IsValid() && Part.Recipe != Line.Recipe && !Manager->IsRecipeAvailable(Part.Recipe))
			{
				Manager->AddAvailableRecipe(Part.Recipe);
			}
		}
		Give(500);
		BuildAll();
		for (const FBuiltPart& Part : Factories[0].Built)
		{
			UFGPowerConnectionComponent* Port = Part.Class == Game.PartOf(FactoryArchitect::Part::PowerPole).Class ? Part.Actor->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
			TArray<AFGBuildableWire*> Wires;
			if (Port != nullptr)
			{
				Port->GetWires(Wires);
			}
			for (AFGBuildableWire* Wire : Wires)
			{
				if (Wire->GetConnection(0)->GetOwner()->IsA<AFGBuildableGenerator>() || Wire->GetConnection(1)->GetOwner()->IsA<AFGBuildableGenerator>())
				{
					DeadPole = Port;
					Wire->Destroy();
				}
			}
		}
		Expect(DeadPole.IsValid(), TEXT("factory has a pole for outside power"));
	});
	Then(4.0, [this] { CheckWiring(); });
}

void ACheckActor::CheckWiring()
{
	using namespace WireCheck;
	if (!DeadPole.IsValid())
	{
		return;
	}
	Expect(Powered(Factories[0].Built) == 0 && FMath::IsNearlyEqual(LoadOf(*DeadPole).Uses, Factories[0].Plan.MaxMegawatts, 0.1), FString::Printf(TEXT("factory stands still and would use %.1f MW of %.1f"), LoadOf(*DeadPole).Uses, Factories[0].Plan.MaxMegawatts));
	const TWeakObjectPtr<UFGPowerConnectionComponent> Source = PutPole(Flat + FVector(-16000.0, 0.0, 0.0), 100.0);
	const TWeakObjectPtr<UFGPowerConnectionComponent> Weak = PutPole(Flat + FVector(-16000.0, 4000.0, 0.0), 5.0);
	const TWeakObjectPtr<UFGPowerConnectionComponent> Full = PutPole(Flat + FVector(-16000.0, -4000.0, 0.0), 1.0, 4);
	const TWeakObjectPtr<UFGPowerConnectionComponent> Behind = PutPole(Flat + FVector(-24000.0, 0.0, 0.0), 1.0);
	Ground(Flat + FVector(-20000.0, 0.0, 5000.0), FVector(200.0, 20000.0, 10000.0));
	Plan Alone;
	Placement Machine;
	Machine.Kind = Part::Constructor;
	Machine.Recipe = RecipeKind::IronPlate;
	Alone.Placements.push_back(Machine);
	const TArray<FBuiltPart> Lone = Build(*GetWorld(), Game, Alone, FTransform(Flat + FVector(-14000.0, -9000.0, 0.0)), {}).Built;
	const TWeakObjectPtr<UFGPowerConnectionComponent> Motor = Lone.Num() == 1 ? Lone[0].Actor->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
	Expect(Motor.IsValid() && Motor->GetNumConnections() == 0, TEXT("lone machine stands"));
	if (!Motor.IsValid())
	{
		return;
	}
	const FVector SourceAt = FootOf(*Source);
	const auto OpenLinks = [this] {
		Then(0.0, [this] {
			Play->OpenMenu();
			PlayInput::Actions().PickPage(EMenuPage::Mine);
			PlayInput::Actions().Place();
		});
	};
	// 공장 안의 전봇대는 건물 안에서 바라본다.
	const auto LookInside = [this] {
		const FVector Foot = FootOf(*DeadPole);
		const FVector Middle = Factories[0].Site.TransformPosition(FVector(Factories[0].Plan.DepthTiles, Factories[0].Plan.WidthTiles, 0.0) * TileMeters * 50.0);
		const FVector Eye = Foot + (Middle - Foot).GetSafeNormal2D() * 300.0 + FVector(0.0, 0.0, 300.0);
		Camera->SetActorLocationAndRotation(Eye, (Foot - Eye).Rotation());
	};
	const auto Pick = [this](const TCHAR* Name, const TWeakObjectPtr<UFGPowerConnectionComponent>& Port) {
		ClickWay(Name, FootOf(*Port), false);
		Then(0.0, [this, Name, Port] { Expect(Play->PowerFrom == Port, FString::Printf(TEXT("%s is where the line starts"), Name)); });
	};
	const auto BuildLine = [this](const TCHAR* Name, const TWeakObjectPtr<UFGPowerConnectionComponent>& From, const TWeakObjectPtr<UFGPowerConnectionComponent>& To, int32 LeastPoles, bool bShort) {
		Then(1.0, [this, Name, From, To, LeastPoles, bShort] {
			const FHudState Hud = Play->HudState();
			Expect(Hud.Placing == EPlacing::Ready && Play->WireCheck.Link.To == To && Hud.Advice.ToString().Contains(TEXT("모자라")) == bShort, FString::Printf(TEXT("%s shows %s, %s, %s %s"), Name, *Hud.Title.ToString(), *Hud.Snap.ToString(), *Hud.Advice.ToString(), *Hud.Reason.ToString()));
			MineCost = Play->RoadCheck.Cost;
			StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
			Play->HandleMouse(EKeys::LeftMouseButton);
			CheckReturned(Name);
			Loose.Reset();
			int32 Poles = 0;
			int32 Spans = 0;
			double Most = 0.0;
			for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
			{
				if (StoodParts.Contains(One))
				{
					continue;
				}
				Loose.Add({One, One->GetClass(), One->GetBuiltWithRecipe(), One->GetActorTransform()});
				if (const AFGBuildableWire* Wire = Cast<AFGBuildableWire>(One))
				{
					++Spans;
					Most = FMath::Max(Most, FVector::Dist(Wire->GetConnection(0)->GetComponentLocation(), Wire->GetConnection(1)->GetComponentLocation()));
				}
				else
				{
					++Poles;
				}
			}
			Expect(Poles >= LeastPoles && Spans == Poles + 1 && Most <= Play->Game.WireMeters * 100.0, FString::Printf(TEXT("%s has %d poles, longest line %.1f m"), Name, Poles, Most / 100.0));
		});
		// 전력망은 다음 갱신에서 합쳐진다.
		Then(2.0, [this, Name, From, To] { Expect(OnSameGrid(*From, *To), FString::Printf(TEXT("%s joins grids %d and %d"), Name, From->GetCircuitID(), To->GetCircuitID())); });
	};

	OpenLinks();
	Then(0.0, [this, SourceAt] { AimAt(SourceAt); });
	Then(1.0, [this] {
		// 게임은 전력선을 처음부터 해제해 두므로 잠긴 값을 넣어 본다.
		std::vector<bool>::reference Open = Play->Game.Catalog.Unlocked[SlotOf(0, Part::PowerLine)];
		const bool bWas = Open;
		Open = false;
		Play->PlanMine();
		const FString Said = Play->HudState().Reason.ToString();
		Expect(bWas && Play->HudState().Placing == EPlacing::Blocked && Said.Contains(TEXT("먼저 해제해야 합니다")), TEXT("locked power line: ") + Said);
		Open = bWas;
		Play->RoadCheck.bPlanned = false;
	});
	RefuseWay(TEXT("full pole"), FootOf(*Full), TEXT("이을 자리가 없습니다"));
	Pick(TEXT("source"), Source);
	RefuseWay(TEXT("to a full pole"), FootOf(*Full), TEXT("이을 자리가 없습니다"));
	RefuseWay(TEXT("through a cliff"), FootOf(*Behind), TEXT("전봇대를 세울 자리가 없거나"));
	Then(0.0, [this] { Give(0); });
	RefuseWay(TEXT("line without materials"), FootOf(*Weak), TEXT("개"));
	Then(0.0, [this, LookInside] {
		Give(500);
		LookInside();
	});
	Then(1.0, [] {});
	BreakBuild(TEXT("power line"), false);
	Then(2.0, [this, Source] { Expect(!OnSameGrid(*Source, *DeadPole) && Source->GetNumConnections() == 1 && Powered(Factories[0].Built) == 0, TEXT("broken power line leaves two grids")); });

	OpenLinks();
	Pick(TEXT("source"), Source);
	Then(0.0, LookInside);
	BuildLine(TEXT("power line"), Source, DeadPole, 2, false);
	Until(PowerSeconds, [this] { return Running(Factories[0].Built) > 0; }, [this] { Expect(Running(Factories[0].Built) > 0, FString::Printf(TEXT("%d machines run"), Running(Factories[0].Built))); });
	SnapFrom(TEXT("power line side"), Flat + FVector(-5000.0, -13000.0, 4500.0), Flat + FVector(-2000.0, 0.0, 500.0));
	Pick(TEXT("joined source"), Source);
	Then(0.0, LookInside);
	Then(1.0, [this] {
		const FString Said = Play->HudState().Reason.ToString();
		Expect(Play->HudState().Placing == EPlacing::Blocked && Said.Contains(TEXT("이미 한 전력망")), TEXT("the same grid is refused: ") + Said);
		Play->HandleMouse(EKeys::RightMouseButton);
	});
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	Then(4.0, [this, Source] { Expect(!OnSameGrid(*Source, *DeadPole) && Source->GetNumConnections() == 1 && Powered(Factories[0].Built) == 0, TEXT("removed power line stops the factory")); });

	// 전봇대가 섰던 자리마다 그 위로 전력선을 걸어 두고 다시 잇는다.
	const TSharedRef<TArray<FVector>> Spots = MakeShared<TArray<FVector>>();
	const TSharedRef<TArray<FBuiltPart>> Hung = MakeShared<TArray<FBuiltPart>>();
	Then(0.0, [this, Spots, Hung] {
		constexpr double Aside = 900.0;
		for (const FBuiltPart& One : Loose)
		{
			if (One.Class == Game.PartOf(Part::PowerPole).Class)
			{
				Spots->Add(One.Transform.GetLocation());
			}
		}
		for (const FVector& Spot : *Spots)
		{
			UFGPowerConnectionComponent* Left = PutPole(Spot - FVector(0.0, Aside, 0.0), 0.0, 0);
			UFGPowerConnectionComponent* Right = PutPole(Spot + FVector(0.0, Aside, 0.0), 0.0, 0);
			const FTransform At(Left->GetComponentLocation());
			AFGBuildableWire* Wire = Cast<AFGBuildableWire>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Game.PartOf(Part::PowerLine).Class, At));
			const bool bHung = Wire->Connect(Left, Right);
			Wire->FinishSpawning(At);
			Expect(bHung, TEXT("a line hangs over the spot"));
			for (AFGBuildable* One : {Cast<AFGBuildable>(Left->GetOwner()), Cast<AFGBuildable>(Right->GetOwner()), Cast<AFGBuildable>(Wire)})
			{
				Hung->Add({One, One->GetClass(), One->GetBuiltWithRecipe(), One->GetActorTransform()});
			}
		}
	});
	Then(1.0, [this, Spots] {
		for (const FVector& Spot : *Spots)
		{
			Expect(!OverlapsBuilding(*GetWorld(), FTransform(Spot), FBox(FVector(-80.0, -80.0, 0.0), FVector(80.0, 80.0, 800.0))), TEXT("the spot under a line is free"));
		}
	});
	Pick(TEXT("source under lines"), Source);
	Then(0.0, LookInside);
	BuildLine(TEXT("line under lines"), Source, DeadPole, 2, false);
	Then(0.0, [this, Spots, Hung] {
		int32 Same = 0;
		for (const FBuiltPart& One : Loose)
		{
			Same += One.Class == Game.PartOf(Part::PowerPole).Class && Spots->ContainsByPredicate([&](const FVector& Spot) { return FVector::Dist(Spot, One.Transform.GetLocation()) < 10.0; }) ? 1 : 0;
		}
		Expect(Spots->Num() >= 2 && Same == Spots->Num(), FString::Printf(TEXT("%d of %d poles stand under lines"), Same, Spots->Num()));
		Remove(*GetWorld(), Loose);
		Remove(*GetWorld(), *Hung);
	});
	Then(4.0, [this, Source, Hung] { Expect(!OnSameGrid(*Source, *DeadPole) && !Hung->ContainsByPredicate([](const FBuiltPart& One) { return One.Actor.IsValid(); }), TEXT("nothing is left of the lines")); });

	Pick(TEXT("weak source"), Weak);
	Then(0.0, LookInside);
	BuildLine(TEXT("weak line"), Weak, DeadPole, 2, true);
	Pick(TEXT("source to a machine"), Source);
	Then(0.0, [this, Motor] { AimAt(FootOf(*Motor)); });
	BuildLine(TEXT("machine line"), Source, Motor, 0, false);
	CloseWay();
}
