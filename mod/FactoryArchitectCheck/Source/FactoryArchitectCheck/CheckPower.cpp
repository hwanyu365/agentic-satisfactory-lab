#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildablePipeline.h"
#include "CheckActor.h"
#include "Core/Facade.h"
#include "Engine/World.h"
#include "FGInventoryComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGPipeNetwork.h"
#include "FGPipeSubsystem.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "Core/RecipeChoice.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace PowerCheck
{
constexpr double Litres = 1000.0;
// 파이프가 늘 차 있게 드는 양보다 많이 내민다. 남는 물은 들어가지 않는다.
constexpr double Surplus = 1.5;
constexpr double SampleSeconds = 5.0;
constexpr double WarmSeconds = 240.0;
constexpr double MeasureSeconds = 240.0;
constexpr double RemoveSeconds = 20.0;
// 안내가 이르는 이파리의 수.
constexpr int32 FirstFuel = 100;
constexpr double LightSeconds = 120.0;
// 정격을 넘으면 차단기가 내려간다.
constexpr double FullLoad = 0.99;

// 계획의 전력에는 조명도 들어 있다.
double MakersMegawatts(const Plan& Chosen, const Catalog& Parts)
{
	return Parts.ConstructorMegawatts * std::count_if(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& One) { return One.Kind == Part::Constructor; });
}

TArray<AFGBuildableGeneratorFuel*> BurnersIn(const TArray<FBuiltPart>& Built)
{
	TArray<AFGBuildableGeneratorFuel*> Burners;
	for (const FBuiltPart& One : Built)
	{
		if (AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(One.Actor.Get()))
		{
			Burners.Add(Burner);
		}
	}
	return Burners;
}

int32 LeastHeld(const TArray<AFGBuildableGeneratorFuel*>& Burners, TSubclassOf<UFGItemDescriptor> Fuel)
{
	int32 Least = MAX_int32;
	for (const AFGBuildableGeneratorFuel* Burner : Burners)
	{
		Least = FMath::Min(Least, Burner->GetFuelInventory()->GetNumItems(Fuel));
	}
	return Least;
}

int32 ShortOf(const TArray<AFGBuildableGeneratorFuel*>& Burners, TSubclassOf<UFGItemDescriptor> Fuel)
{
	int32 Short = 0;
	for (const AFGBuildableGeneratorFuel* Burner : Burners)
	{
		Short += UFGItemDescriptor::GetStackSize(Fuel) - Burner->GetFuelInventory()->GetNumItems(Fuel);
	}
	return Short;
}
}

TSubclassOf<UFGItemDescriptor> ACheckActor::BurnedBy(const FFactory& Factory) const
{
	Request Brought = Factory.Request;
	Brought.MakesParts = false;
	return Game.RawsOf(Brought)[0];
}

void ACheckActor::StartPower()
{
	const auto Ask = [this](Product Item, int32 Generators, RecipeKind Fuel, bool bMakesFuel = false) {
		Request One;
		One.Item = Item;
		One.MakesParts = bMakesFuel;
		One = WithRecipe(One, Fuel);
		One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * Generators;
		One.Style = (Generators - 1) % Styles().size();
		One.Shape = (Generators - 1) * 3 % Shapes().size();
		One.Facade = Facades().size() - 1;
		Add(FString::Printf(TEXT("%s%d%s-style%d-shape%d"), *Game.NameOf(Fuel).ToString(), Generators, bMakesFuel ? TEXT("-made") : TEXT(""), static_cast<int32>(One.Style), static_cast<int32>(One.Shape)), One);
	};
	for (int32 Generators = 1; Generators <= MaxLinesOf({Product::CoalPower}); ++Generators)
	{
		Ask(Product::CoalPower, Generators, RecipeKind::CoalPower);
	}
	Ask(Product::CoalPower, 1, RecipeKind::CompactedCoalPower);
	Ask(Product::CoalPower, MaxLinesOf({Product::CoalPower}), RecipeKind::PetroleumCokePower);
	Ask(Product::FuelPower, 1, RecipeKind::FuelPower);
	Ask(Product::FuelPower, 2, RecipeKind::FuelPower);
	for (const RecipeKind Fuel : {RecipeKind::BiofuelPower, RecipeKind::TurboFuelPower, RecipeKind::RocketFuelPower, RecipeKind::IonizedFuelPower})
	{
		Ask(Product::FuelPower, 1, Fuel);
	}
	for (const RecipeKind Rod : {RecipeKind::NuclearPower, RecipeKind::PlutoniumPower, RecipeKind::FicsoniumPower})
	{
		Ask(Product::NuclearPower, 1, Rod);
	}
	Ask(Product::BiomassPower, 1, RecipeKind::BiomassPower);
	// 연료가 기본 벨트 하나와 같은 양이라 가장 빠듯하다.
	Ask(Product::BiomassPower, MaxLinesOf({Product::BiomassPower}), RecipeKind::BiomassPower);
	Ask(Product::BiomassPower, MaxLinesOf({Product::BiomassPower}), RecipeKind::SolidBiofuelPower);
	// 이파리 제작기 한 줄이 연소기 세 대를 대는 것이 가장 빠듯하다.
	Ask(Product::BiomassPower, 3, RecipeKind::BiomassPower, true);
	// 처음에 한 대가 맡는 전력이 가장 크다.
	Ask(Product::BiomassPower, 1, RecipeKind::SolidBiofuelPower, true);
	Ask(Product::BiomassPower, MaxLinesOf({Product::BiomassPower}), RecipeKind::SolidBiofuelPower, true);
	// 외벽 조명은 밤에만 전력을 쓴다.
	bNight = true;
	Then(0.0, [this] {
		BuildAll();
		for (FFactory& Factory : Factories)
		{
			// 연소기는 쓰는 전력만큼만 태운다. 미리 넣으면 벨트가 끊겨도 줄지 않아 알 수 없다.
			if (Factory.Request.Item == Product::BiomassPower)
			{
				// 제작기가 이 발전소의 전기로 돈다 → 안내대로 연소기마다 넣고, 그것이 없어진 뒤에도 도는지 본다.
				for (const AFGBuildableGeneratorFuel* Burner : Factory.Request.MakesParts ? PowerCheck::BurnersIn(Factory.Built) : TArray<AFGBuildableGeneratorFuel*>())
				{
					Burner->GetFuelInventory()->AddStack(FInventoryStack(PowerCheck::FirstFuel, Game.RawsOf(Factory.Request)[0]), true);
				}
				continue;
			}
			// 앞쪽 발전기의 연료 칸이 차는 동안에는 뒤쪽이 덜 받는다. 다 찬 뒤의 정격을 잰다.
			for (const AFGBuildableGeneratorFuel* Burner : PowerCheck::BurnersIn(Factory.Built))
			{
				const TSubclassOf<UFGItemDescriptor> Fuel = BurnedBy(Factory);
				Burner->GetFuelInventory()->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(Fuel), Fuel), true);
			}
		}
	});
	const auto Keep = [this](double Seconds) {
		for (double Passed = 0.0; Passed < Seconds; Passed += PowerCheck::SampleSeconds)
		{
			Then(PowerCheck::SampleSeconds, [this] {
				for (FFactory& Factory : Factories)
				{
					for (const AFGBuildableGeneratorFuel* Burner : PowerCheck::BurnersIn(Factory.Built))
					{
						Factory.IdleSamples += Burner->IsProducing() ? 0 : 1;
					}
					BurnFirstFuel(Factory);
				}
			});
		}
	};
	Then(20.0, [this] { DescribeFlow(Factories[0]); });
	Keep(PowerCheck::WarmSeconds);
	Then(0.0, [this] {
		for (FFactory& Factory : Factories)
		{
			if (Factory.Request.MakesParts)
			{
				Expect(Factory.IdleSamples == 0, FString::Printf(TEXT("%s keeps running from the first fuel on, idle samples %d"), *Factory.Name, Factory.IdleSamples));
			}
			Factory.WaterUsed = 0.0;
			Factory.MadeBefore = MadeBy(Factory);
			Factory.IdleSamples = 0;
			if (Factory.Request.Item == Product::BiomassPower)
			{
				LoadFully(Factory);
			}
		}
	});
	Keep(PowerCheck::MeasureSeconds / 2.0);
	Then(0.0, [this] {
		for (FFactory& Factory : Factories)
		{
			if (Factory.Request.Item == Product::BiomassPower)
			{
				Factory.ShortHalfway = PowerCheck::ShortOf(PowerCheck::BurnersIn(Factory.Built), BurnedBy(Factory));
			}
		}
	});
	Keep(PowerCheck::MeasureSeconds / 2.0);
	Then(0.0, [this] {
		DescribeFlow(Factories[0]);
		for (const FFactory& Factory : Factories)
		{
			MeasurePower(Factory);
			if (Factory.Request.Item == Product::BiomassPower)
			{
				MeasureFullLoad(Factory);
			}
			Remove(*GetWorld(), Factory.Built);
		}
	});
	Then(PowerCheck::RemoveSeconds, [this] {
		for (const FFactory& Factory : Factories)
		{
			const int32 Left = CountRemaining(*GetWorld(), Factory.Built);
			Left == 0 ? Report(TEXT("ok removed ") + Factory.Name) : Fail(FString::Printf(TEXT("%s left %d parts"), *Factory.Name, Left));
		}
	});
}

// 벨트의 연료가 닿을 때가 지나면, 처음에 직접 넣은 것이 다 탄 것처럼 비운다.
void ACheckActor::BurnFirstFuel(FFactory& Factory)
{
	Factory.LitAfter += PowerCheck::SampleSeconds;
	if (!Factory.Request.MakesParts || Factory.LitAfter != PowerCheck::LightSeconds)
	{
		return;
	}
	const TSubclassOf<UFGItemDescriptor> Raw = Game.RawsOf(Factory.Request)[0];
	int32 Left = 0;
	for (const AFGBuildableGeneratorFuel* Burner : PowerCheck::BurnersIn(Factory.Built))
	{
		UFGInventoryComponent* Held = Burner->GetFuelInventory();
		const int32 Kept = Held->GetNumItems(Raw);
		Left += Kept;
		Held->Remove(Raw, Kept);
	}
	Report(FString::Printf(TEXT("  %s keeps %d first %s after %.0f s, idle samples %d"), *Factory.Name, Left, *Raw->GetName(), Factory.LitAfter, Factory.IdleSamples));
}

// 조명 하나가 발전소의 남는 전력을 모두 쓰게 한다.
void ACheckActor::LoadFully(FFactory& Factory)
{
	const TArray<AFGBuildableGeneratorFuel*> Burners = PowerCheck::BurnersIn(Factory.Built);
	const TSubclassOf<UFGItemDescriptor> Fuel = BurnedBy(Factory);
	Factory.LeastFuel = PowerCheck::LeastHeld(Burners, Fuel);
	for (const AFGBuildableGeneratorFuel* Burner : Burners)
	{
		const int32 Missing = UFGItemDescriptor::GetStackSize(Fuel) - Burner->GetFuelInventory()->GetNumItems(Fuel);
		if (Missing > 0)
		{
			Burner->GetFuelInventory()->AddStack(FInventoryStack(Missing, Fuel), true);
		}
	}
	double Others = 0.0;
	for (const FBuiltPart& One : Factory.Built)
	{
		const AFGBuildableLightSource* Light = Cast<AFGBuildableLightSource>(One.Actor.Get());
		UFGPowerInfoComponent* Info = Light != nullptr ? Light->FindComponentByClass<UFGPowerInfoComponent>() : nullptr;
		if (Info != nullptr)
		{
			Others += Factory.Load.IsValid() ? Info->GetTargetConsumption() : 0.0;
			Factory.Load = Factory.Load.IsValid() ? Factory.Load : Info;
		}
	}
	if (Factory.Load.IsValid())
	{
		const float Extra = Factory.Plan.MaxPerMinute * PowerCheck::FullLoad - Others - PowerCheck::MakersMegawatts(Factory.Plan, Game.Catalog);
		Factory.Load->SetMaximumTargetConsumption(Extra);
		Factory.Load->SetTargetConsumption(Extra);
	}
}

void ACheckActor::MeasureFullLoad(const FFactory& Factory)
{
	const TArray<AFGBuildableGeneratorFuel*> Burners = PowerCheck::BurnersIn(Factory.Built);
	const int32 Short = PowerCheck::ShortOf(Burners, BurnedBy(Factory));
	double Produced = 0.0;
	for (const AFGBuildableGeneratorFuel* Burner : Burners)
	{
		Produced += Burner->GetPowerInfo()->GetRegulatedDynamicProduction();
	}
	Request Brought = Factory.Request;
	Brought.MakesParts = false;
	const PlanResult Fed = MakePlan(Brought, Game.Catalog, {});
	const Plan* Burning = std::get_if<Plan>(&Fed);
	// 제작기는 쉬는 동안 전기를 쓰지 않는다.
	const double Least = Factory.Plan.MaxPerMinute * 0.98 - PowerCheck::MakersMegawatts(Factory.Plan, Game.Catalog);
	const double Burned = (Burning != nullptr ? Burning->OrePerMinute : 0.0) * PowerCheck::FullLoad * PowerCheck::MeasureSeconds / 2.0 / 60.0;
	const FString Line = FString::Printf(TEXT("%s full load %.1f of %.1f MW, fuel short %d then %d, %.0f planned to burn between"), *Factory.Name, Produced, Factory.Plan.MaxPerMinute, Factory.ShortHalfway, Short, Burned);
	// 앞 절반에는 뒤쪽 연소기까지 가는 벨트가 채워지느라 준다. 뒤 절반에는 태우기 시작한 것이 한 대에 하나씩 어긋난다.
	const bool bFed = Factory.Load.IsValid() && Produced >= Least && Short - Factory.ShortHalfway <= Burners.Num() && Burned > Burners.Num();
	bFed ? Report(TEXT("ok ") + Line) : Fail(Line);
}

// 물이 모자랄 때 막힌 자리를 찾는다.
void ACheckActor::DescribeFlow(const FFactory& Factory)
{
	for (const FPipeInlet& Inlet : Factory.Pipes)
	{
		const AFGPipeNetwork* Network = AFGPipeSubsystem::Get(GetWorld())->FindPipeNetwork(Inlet.Port->GetPipeNetworkID());
		Report(FString::Printf(TEXT("  poured %.1f, network %d fluid %s parts %d runs %d"), Factory.WaterUsed, Inlet.Port->GetPipeNetworkID(), Network != nullptr && Network->GetFluidDescriptor() ? *Network->GetFluidDescriptor()->GetName() : TEXT("none"), Network != nullptr ? Network->NumFluidIntegrants() : 0, Network != nullptr && Network->ShouldRunSimulation()));
	}
	for (const FBuiltPart& One : Factory.Built)
	{
		if (AFGBuildablePipeline* Pipe = Cast<AFGBuildablePipeline>(One.Actor.Get()))
		{
			const FFluidBox* Box = Pipe->GetFluidBox();
			Report(FString::Printf(TEXT("  pipe %.1f m content %.2f/%.2f flow %.3f joined %d %d"), Pipe->GetLength() / 100.0, Box->Content, Box->MaxContent, Box->FlowThrough, Pipe->GetPipeConnection0()->IsConnected(), Pipe->GetPipeConnection1()->IsConnected()));
		}
	}
	for (const AFGBuildableGeneratorFuel* Burner : PowerCheck::BurnersIn(Factory.Built))
	{
		TInlineComponentArray<UFGPowerConnectionComponent*> Sockets(Burner);
		Report(FString::Printf(TEXT("  generator water %.2f fuel %d producing %d load %.2f circuit %d"), Burner->GetSupplementalAmount(), Burner->HasFuel(), Burner->IsProducing(), Burner->GetLoadPercentage(), Sockets.IsEmpty() ? INDEX_NONE : Sockets[0]->GetCircuitID()));
	}
}

// 물 추출기처럼 건물로 들어가는 파이프마다 유체를 밀어 넣는다.
void ACheckActor::PourWater(FFactory& Factory, double DeltaSeconds)
{
	for (const FPipeInlet& Inlet : Factory.Pipes)
	{
		if (Inlet.Port.IsValid())
		{
			// 연료는 물보다 훨씬 적게 들어, 드는 양에 맞추면 재기 전에 파이프가 차지 않는다.
			const double PerMinute = Factory.Request.Item == Product::FuelPower ? Game.Catalog.PipePerMinute : Inlet.PerMinute * PowerCheck::Surplus;
			const int32 Offered = FMath::CeilToInt32(PerMinute / 60.0 * PowerCheck::Litres * DeltaSeconds);
			Factory.WaterUsed += Inlet.Port->Factory_Internal_PushPipeOutput(DeltaSeconds, FInventoryStack(Offered, Inlet.Item)) / PowerCheck::Litres;
		}
	}
}

// 나가는 파이프를 큰 탱크에 이은 것처럼 비운다.
void ACheckActor::DrainFluid(FFactory& Factory, double DeltaSeconds)
{
	for (const FPipeInlet& Outlet : Factory.Drains)
	{
		FInventoryStack Taken;
		const int32 Wanted = FMath::CeilToInt32(Outlet.PerMinute / 60.0 * PowerCheck::Surplus * PowerCheck::Litres * DeltaSeconds);
		if (Outlet.Port.IsValid() && Outlet.Port->Factory_Internal_PullPipeInput(DeltaSeconds, Taken, Outlet.Item, Wanted))
		{
			Factory.FluidTaken += Taken.NumItems / PowerCheck::Litres;
		}
	}
}

void ACheckActor::MeasurePower(const FFactory& Factory)
{
	double Megawatts = 0.0;
	double Need = 0.0;
	const TArray<AFGBuildableGeneratorFuel*> Burners = PowerCheck::BurnersIn(Factory.Built);
	for (const AFGBuildableGeneratorFuel* Burner : Burners)
	{
		Megawatts += Burner->GetPowerProductionCapacity();
		Need += Burner->GetSupplementalConsumptionRateMaximum() * 60.0;
	}
	const bool bFuel = Factory.Request.Item == Product::FuelPower;
	const bool bBiomass = Factory.Request.Item == Product::BiomassPower;
	const double Planned = bFuel ? Factory.Plan.OrePerMinute : Factory.Plan.SecondOrePerMinute;
	const double Water = Factory.WaterUsed * 60.0 / PowerCheck::MeasureSeconds;
	const FString Line = FString::Printf(TEXT("%s generators %d power %.1f planned %.1f MW, poured %.2f supplemental %.1f planned %.2f, idle samples %d"), *Factory.Name, Burners.Num(), Megawatts, Factory.Plan.MaxPerMinute, Water, Need, Planned, Factory.IdleSamples);
	// 발전기는 연료를 1 m³ 씩 태운다 → 재는 구간의 양 끝에서 한 대에 1 m³ 씩 어긋날 수 있다.
	const double Slack = Planned * 0.05 + (bFuel ? Burners.Num() * 60.0 / PowerCheck::MeasureSeconds : 0.0);
	const bool bRight = Burners.Num() == Factory.Plan.Lines && FMath::IsNearlyEqual(Megawatts, Factory.Plan.MaxPerMinute, 0.1) && FMath::IsNearlyEqual(Need, bFuel ? 0.0 : Planned, 0.1) && (Planned > 0.0) != bBiomass && FMath::Abs(Water - Planned) <= Slack;
	bRight && Factory.IdleSamples == 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
	if (Factory.Request.Item == Product::CoalPower || bBiomass)
	{
		// 석탄 발전기에는 처음에 한 묶음을 넣었다. 벨트로 받지 못하면 재는 동안 절반 아래로 준다.
		const TSubclassOf<UFGItemDescriptor> Solid = BurnedBy(Factory);
		const int32 Least = bBiomass ? Factory.LeastFuel : PowerCheck::LeastHeld(Burners, Solid);
		const int32 Stack = UFGItemDescriptor::GetStackSize(Solid);
		const FString Held = FString::Printf(TEXT("%s %s planned %.2f/min, belt grade %d, least held %d of %d"), *Factory.Name, *Solid->GetName(), Factory.Plan.OrePerMinute, static_cast<int32>(Factory.Plan.BeltGrade), Least, Stack);
		Least >= (bBiomass ? 1 : Stack / 2) ? Report(TEXT("ok ") + Held) : Fail(Held);
	}
	if (Factory.Request.Item == Product::NuclearPower)
	{
		const int32 Out = MadeBy(Factory) - Factory.MadeBefore;
		const double Expected = Factory.Plan.WastePerMinute * PowerCheck::MeasureSeconds / 60.0;
		const FString Waste = FString::Printf(TEXT("%s waste %d planned %.1f"), *Factory.Name, Out, Expected);
		// 재는 구간의 양 끝에서 하나씩, 벨트 위에서 하나씩 어긋날 수 있다.
		FMath::Abs(Out - Expected) <= 2.0 && (Expected > 0.0) == (Out > 0) ? Report(TEXT("ok ") + Waste) : Fail(Waste);
	}
	CheckPower(Factory);
	CheckUnits(Factory);
}
