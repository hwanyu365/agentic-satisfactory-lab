#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildablePipeline.h"
#include "CheckActor.h"
#include "Engine/World.h"
#include "FGInventoryComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGPipeNetwork.h"
#include "FGPipeSubsystem.h"
#include "FGPowerConnectionComponent.h"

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

UFGPipeConnectionComponent* OpenInlet(const TArray<FBuiltPart>& Built)
{
	for (const FBuiltPart& One : Built)
	{
		const AFGBuildablePipeline* Pipe = Cast<AFGBuildablePipeline>(One.Actor.Get());
		if (Pipe != nullptr && !Pipe->GetPipeConnection0()->IsConnected())
		{
			return Pipe->GetPipeConnection0();
		}
	}
	return nullptr;
}
}

void ACheckActor::StartPower()
{
	for (int32 Generators = 1; Generators <= MaxLinesOf(Product::CoalPower); ++Generators)
	{
		Request One;
		One.Item = Product::CoalPower;
		One.PerMinute = LineRateOf(One.Item, Game.Catalog).value_or(0.0) * Generators;
		One.Style = (Generators - 1) % Styles().size();
		One.Shape = (Generators - 1) * 3 % Shapes().size();
		Add(FString::Printf(TEXT("power%d-style%d-shape%d"), Generators, static_cast<int32>(One.Style), static_cast<int32>(One.Shape)), One);
	}
	Then(0.0, [this] {
		BuildAll();
		for (FFactory& Factory : Factories)
		{
			// 앞쪽 발전기의 석탄 칸이 차는 동안에는 뒤쪽이 덜 받는다. 다 찬 뒤의 정격을 잰다.
			for (const AFGBuildableGeneratorFuel* Burner : PowerCheck::BurnersIn(Factory.Built))
			{
				const TSubclassOf<UFGItemDescriptor> Coal = Game.Used[static_cast<std::size_t>(RecipeKind::CoalPower)];
				Burner->GetFuelInventory()->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(Coal), Coal), true);
			}
			Factory.Inlet = PowerCheck::OpenInlet(Factory.Built);
			if (!Factory.Inlet.IsValid())
			{
				Fail(Factory.Name + TEXT(" water"));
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
				}
			});
		}
	};
	Then(20.0, [this] { DescribeFlow(Factories[0]); });
	Keep(PowerCheck::WarmSeconds);
	Then(0.0, [this] {
		for (FFactory& Factory : Factories)
		{
			Factory.WaterUsed = 0.0;
			Factory.IdleSamples = 0;
		}
	});
	Keep(PowerCheck::MeasureSeconds);
	Then(0.0, [this] {
		DescribeFlow(Factories[0]);
		for (const FFactory& Factory : Factories)
		{
			MeasurePower(Factory);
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

// 물이 모자랄 때 막힌 자리를 찾는다.
void ACheckActor::DescribeFlow(const FFactory& Factory)
{
	if (Factory.Inlet.IsValid())
	{
		const AFGPipeNetwork* Network = AFGPipeSubsystem::Get(GetWorld())->FindPipeNetwork(Factory.Inlet->GetPipeNetworkID());
		Report(FString::Printf(TEXT("  poured %.1f, network %d fluid %s parts %d runs %d"), Factory.WaterUsed, Factory.Inlet->GetPipeNetworkID(), Network != nullptr && Network->GetFluidDescriptor() ? *Network->GetFluidDescriptor()->GetName() : TEXT("none"), Network != nullptr ? Network->NumFluidIntegrants() : 0, Network != nullptr && Network->ShouldRunSimulation()));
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

// 물 추출기처럼 발전소로 들어가는 파이프에 물을 밀어 넣는다.
void ACheckActor::PourWater(FFactory& Factory, double DeltaSeconds)
{
	if (Factory.Inlet.IsValid())
	{
		const int32 Offered = FMath::CeilToInt32(Factory.Plan.SecondOrePerMinute / 60.0 * PowerCheck::Surplus * PowerCheck::Litres * DeltaSeconds);
		Factory.WaterUsed += Factory.Inlet->Factory_Internal_PushPipeOutput(DeltaSeconds, FInventoryStack(Offered, Game.UsedSecond[static_cast<std::size_t>(RecipeKind::CoalPower)])) / PowerCheck::Litres;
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
	const double Water = Factory.WaterUsed * 60.0 / PowerCheck::MeasureSeconds;
	const FString Line = FString::Printf(TEXT("%s generators %d power %.1f planned %.1f MW, water %.1f game needs %.1f planned %.1f, idle samples %d"), *Factory.Name, Burners.Num(), Megawatts, Factory.Plan.MaxPerMinute, Water, Need, Factory.Plan.SecondOrePerMinute, Factory.IdleSamples);
	const bool bRight = Burners.Num() == Factory.Plan.Lines && FMath::IsNearlyEqual(Megawatts, Factory.Plan.MaxPerMinute, 0.1) && FMath::IsNearlyEqual(Need, Factory.Plan.SecondOrePerMinute, 0.1) && FMath::Abs(Water - Need) <= Need * 0.05;
	bRight && Factory.IdleSamples == 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
	CheckPower(Factory);
	CheckUnits(Factory);
}
