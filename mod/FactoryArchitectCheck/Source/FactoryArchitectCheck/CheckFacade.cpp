#include "Camera/CameraActor.h"
#include "Buildables/FGBuildableFloodlight.h"
#include "CheckActor.h"
#include "FGBuildableBeam.h"
#include "FGRecipeManager.h"
#include "GameFramework/PlayerController.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Core/Facade.h"
#include "Ui/ArchitectHud.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace RoadCheck
{
const FBuildableBeamLightweightData* BeamAt(UWorld& World, const FBuiltPart& Built);
}

namespace FacadeCheck
{
const FVector Plate(-160000.0, -200000.0, 60000.0);
constexpr double PlateSize = 40000.0;
constexpr double Settle = 0.7;
constexpr double Rate = 60.0;
const FVector FirstAim = Plate + FVector(-12000.0, -12000.0, 0.0);
const FVector LitAim = Plate + FVector(-12000.0, 6000.0, 0.0);
const FVector PlainAim = Plate + FVector(6000.0, -12000.0, 0.0);

struct FSeen
{
	FVector At = FVector::ZeroVector;
	double Width = 0.0;
};
FSeen Last;

bool IsFacadeBlocked(const APlayActor& Play)
{
	const std::vector<Decor>& Blocked = Play.Current.BlockedDecor;
	return std::find(Blocked.begin(), Blocked.end(), Decor::Facade) != Blocked.end();
}
}

void ACheckActor::CheckFacadeBeams(const FFactory& Factory)
{
	const std::vector<BeamLine>& Wanted = Factory.Plan.Beams;
	int32 Seen = 0;
	int32 Wrong = 0;
	int32 Units = 0;
	int32 WantedUnits = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		const AFGBuildableBeam* Default = Cast<AFGBuildableBeam>(One.Class.GetDefaultObject());
		if (Default == nullptr || Seen >= static_cast<int32>(Wanted.size()))
		{
			continue;
		}
		const BeamLine& Line = Wanted[static_cast<std::size_t>(Seen++)];
		const double Meters = FVector(Line.To.X - Line.From.X, Line.To.Y - Line.From.Y, Line.To.Z - Line.From.Z).Size();
		const FBuildableBeamLightweightData* Data = RoadCheck::BeamAt(*GetWorld(), One);
		const AFGBuildableBeam* Actor = Cast<AFGBuildableBeam>(One.Actor.Get());
		const float Length = Data != nullptr ? Data->BeamLength : Actor != nullptr ? Actor->GetLength() : 0.0f;
		Wrong += FMath::IsNearlyEqual(Length, Meters * 100.0, 1.0) && One.Class == Game.PartOf(Line.Kind, Factory.Request.Style).Class ? 0 : 1;
		Units += Default->GetDismantleReturnsMultiplierForBeam(Length);
		WantedUnits += BeamUnits(Meters, Game.Catalog.BeamMetersPerCost);
	}
	Expect(Seen == static_cast<int32>(Wanted.size()) && Wrong == 0 && Units == WantedUnits, FString::Printf(TEXT("%s beams %d/%d wrong %d units %d/%d"), *Factory.Name, Seen, static_cast<int32>(Wanted.size()), Wrong, Units, WantedUnits));
}

void ACheckActor::PlaceFacade(std::size_t Facade, const FVector& Aim)
{
	Then(0.0, [this, Facade, Aim] {
		Play->OpenMenu();
		const FMenuActions& Do = PlayInput::Actions();
		Do.PickProduct(static_cast<int32>(Product::IronPlate));
		Do.SetRate(FacadeCheck::Rate);
		Do.PickFacade(Facade);
		const FMenuState Menu = Play->MenuState();
		Expect(Menu.Facade == Facade && Menu.bFacade == (Facade != 0) && Menu.Blocked.IsEmpty(), FString::Printf(TEXT("facade %d is picked %s"), static_cast<int32>(Facade), *Menu.Blocked.ToString()));
		Do.Place();
		AimAt(Aim);
	});
	Then(FacadeCheck::Settle, [] {});
}

void ACheckActor::StartFacades()
{
	using namespace FacadeCheck;
	const auto Ask = [this](Product Item, int32 LineCount, std::size_t Facade, std::size_t Style, std::size_t Shape, int32 Storeys) {
		Request One;
		One.Item = Item;
		One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount;
		One.Style = Style;
		One.Shape = Shape;
		One.Storeys = Storeys;
		One.Facade = Facade;
		Add(FString::Printf(TEXT("facade%d-style%d-shape%d-storeys%d"), static_cast<int32>(Facade), static_cast<int32>(Style), static_cast<int32>(Shape), Storeys), One);
		const Plan& Made = Factories.Last().Plan;
		Expect(!Made.Beams.empty(), FString::Printf(TEXT("%s has %d beams"), *Factories.Last().Name, static_cast<int32>(Made.Beams.size())));
	};
	Ask(Product::IronPlate, 6, 1, 2, 2, 2);
	Ask(Product::IronPlate, 4, 2, 0, 1, 1);
	Ask(Product::IronPlate, 4, 2, 3, 8, 1);
	Ask(Product::IronPlate, 6, 3, 1, 0, 2);
	Ask(Product::IronPlate, 4, 4, 2, 0, 1);
	Ask(Product::Rotor, 4, 4, 3, 1, 2);
	ShowAll();
	Then(0.0, [this] {
		for (const FFactory& Factory : Factories)
		{
			CheckFacadeBeams(Factory);
			const double Width = Factory.Plan.WidthTiles * TileMeters;
			const double Depth = Factory.Plan.DepthTiles * TileMeters;
			const double Height = Factory.Plan.HeightMeters;
			Look(Factory, TEXT("side-left"), FVector(-10.0, -Depth * 0.7, Height * 0.6), FVector(Depth * 0.55, 0.0, Height * 0.45));
			Look(Factory, TEXT("side-right"), FVector(Depth + 10.0, Width + Depth * 0.7, Height * 0.6), FVector(Depth * 0.45, Width, Height * 0.45));
			Look(Factory, TEXT("side-close"), FVector(-5.0, -7.0, 2.0), FVector(8.0, 0.0, 5.0));
		}
	});

	const auto CheckFloodlights = [this](bool bShouldGlow) {
		for (const FFactory& Factory : Factories)
		{
			int32 Seen = 0;
			int32 Glowing = 0;
			for (const FBuiltPart& One : Factory.Built)
			{
				if (const AFGBuildableFloodlight* Light = Cast<AFGBuildableFloodlight>(One.Actor.Get()))
				{
					++Seen;
					Glowing += Light->HasPower() && Light->ShouldLightBeOn() ? 1 : 0;
				}
			}
			const int32 Wanted = static_cast<int32>(std::count_if(Factory.Plan.Placements.begin(), Factory.Plan.Placements.end(), [](const Placement& One) { return One.Kind == Part::Floodlight; }));
			Expect(Seen == Wanted && (Wanted > 0) == Facades()[Factory.Request.Facade].HasLights && Glowing == (bShouldGlow ? Wanted : 0), FString::Printf(TEXT("%s floodlights %d/%d, %d glow %s"), *Factory.Name, Seen, Wanted, Glowing, bShouldGlow ? TEXT("at night") : TEXT("at noon")));
		}
	};
	constexpr double Dusk = 3.0;
	Then(0.0, [this, CheckFloodlights] {
		CheckFloodlights(false);
		bNight = true;
	});
	Then(Dusk, [CheckFloodlights] { CheckFloodlights(true); });
	for (const FFactory& Factory : Factories)
	{
		if (Facades()[Factory.Request.Facade].HasLights)
		{
			const double Width = Factory.Plan.WidthTiles * TileMeters;
			const double Depth = Factory.Plan.DepthTiles * TileMeters;
			const double Height = Factory.Plan.HeightMeters;
			Look(Factory, TEXT("night-left"), FVector(-10.0, -Depth * 0.7, Height * 0.6), FVector(Depth * 0.55, 0.0, Height * 0.45));
			Look(Factory, TEXT("night-close"), FVector(-5.0, -7.0, 2.0), FVector(8.0, 0.0, 5.0));
			Look(Factory, TEXT("night-outlet"), FVector(Depth * 0.5, Width - 9.0, Height * 0.6), FVector(Depth * 0.4, Width, Height * 0.75));
		}
	}
	Then(0.0, [this] { bNight = false; });

	Ground(Plate - FVector(0.0, 0.0, 100.0), FVector(PlateSize, PlateSize, 200.0));
	Then(1.0, [this] {
		APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
		Pawn->SetCanBeDamaged(false);
		Pawn->TeleportTo(Plate + FVector(-19000.0, 19000.0, 200.0), FRotator::ZeroRotator);
		Play = GetWorld()->SpawnActor<APlayActor>();
	});
	Then(1.0, [this] {
		Play->OpenMenu();
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		for (const FPart& One : Play->Game.Parts)
		{
			if (One.IsValid() && !Manager->IsRecipeAvailable(One.Recipe))
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		Give(FullBag);
		GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator::ZeroRotator);
		Play->HandleKey(EKeys::Escape, false);
	});
	PlaceFacade(2, FirstAim);
	Snap(TEXT("facade preview"), [this] { AimAt(FirstAim, 5000.0); });
	Then(0.0, [this] { AimAt(FirstAim); });
	Then(Settle, [this] {
		Expect(!IsFacadeBlocked(*Play) && !Play->ChosenPlan().Beams.empty(), TEXT("open ground takes the facade"));
		Last = {Play->Current.Site.GetLocation(), Play->SizeOfSite().Width * 100.0};
		ClickBuild(TEXT("facade"));
		Give(FullBag);
	});

	const auto Beside = [this] { AimAt(FVector(Last.At.X + 70.0, Last.At.Y + 1.5 * Last.Width + 60.0, Plate.Z)); };
	PlaceFacade(2, FirstAim);
	Then(0.0, Beside);
	Then(Settle, [this] {
		const double Gap = Play->Current.Site.GetLocation().Y - Last.At.Y - Last.Width;
		Expect(FMath::IsNearlyZero(Gap, 1.0) && Play->Current.Problem.Contains(TEXT("겹칩니다")), FString::Printf(TEXT("touching a facade, %.0f cm apart: %s"), Gap, *Play->Current.Problem));
		Hold(true, false);
		Play->HandleKey(EKeys::Right, false);
		Hold(false, false);
	});
	Then(Settle, [this] {
		const double Gap = Play->Current.Site.GetLocation().Y - Last.At.Y - Last.Width;
		Expect(FMath::IsNearlyEqual(Gap, 800.0, 1.0) && Play->Current.Problem.IsEmpty() && !IsFacadeBlocked(*Play), FString::Printf(TEXT("one tile from a facade, %.0f cm apart: %s"), Gap, *Play->Current.Problem));
		ClickBuild(TEXT("one tile apart"));
		Give(FullBag);
	});
	Snap(TEXT("facades one tile apart"), [this] {
		const FVector Middle = Last.At + FVector(0.0, Last.Width + 400.0, 300.0);
		const FVector Eye = Middle + FVector(-3500.0, 0.0, 1200.0);
		Camera->SetActorLocationAndRotation(Eye, (Middle - Eye).Rotation());
	});

	PlaceFacade(0, PlainAim);
	Then(0.0, [this] {
		Expect(Play->ChosenPlan().Beams.empty(), TEXT("plain sides have no beams"));
		Last = {Play->Current.Site.GetLocation(), Play->SizeOfSite().Width * 100.0};
		ClickBuild(TEXT("plain"));
		Give(FullBag);
	});
	PlaceFacade(1, PlainAim);
	Then(0.0, Beside);
	// 빠지는 장식의 안내는 잠시마다 다시 센다.
	Then(Settle * 3.0, [this] {
		const FString Advice = Play->HudState().Advice.ToString();
		Expect(Play->Current.Problem.IsEmpty() && IsFacadeBlocked(*Play) && Play->ChosenPlan().Beams.empty() && Advice.Contains(TEXT("외벽")), TEXT("touching a plain factory drops only the facade: ") + Play->Current.Problem + Advice);
		ClickBuild(TEXT("beside plain"));
	});

	PlaceFacade(4, LitAim);
	Then(0.0, [this] {
		Expect(Play->Current.BlockedDecor.empty(), TEXT("open ground takes the floodlights"));
		Last = {Play->Current.Site.GetLocation(), Play->SizeOfSite().Width * 100.0};
		ClickBuild(TEXT("eaves"));
		Give(FullBag);
	});
	// 버팀대가 가장 멀리 나온다.
	for (const std::size_t Facade : {std::size_t{2}, std::size_t{4}})
	{
		PlaceFacade(Facade, LitAim);
		Then(0.0, Beside);
		Then(Settle, [this] {
			Hold(true, false);
			Play->HandleKey(EKeys::Right, false);
			Hold(false, false);
		});
		Then(Settle * 3.0, [this, Facade] {
			const double Gap = Play->Current.Site.GetLocation().Y - Last.At.Y - Last.Width;
			const std::vector<Decor>& Blocked = Play->Current.BlockedDecor;
			const FString Advice = Play->HudState().Advice.ToString();
			const bool bDropsLights = Blocked == std::vector<Decor>{Decor::Floodlights} && Advice.Contains(TEXT("외벽 조명"));
			Expect(FMath::IsNearlyEqual(Gap, 800.0, 1.0) && Play->Current.Problem.IsEmpty() && !Play->ChosenPlan().Beams.empty() && (Facade == 4 ? bDropsLights : Blocked.empty()), FString::Printf(TEXT("facade %d one tile from floodlights: "), static_cast<int32>(Facade)) + Play->Current.Problem + Advice);
			Play->HandleKey(EKeys::Escape, false);
		});
	}
}
