#include "Buildables/FGBuildableResourceExtractor.h"
#include "CheckActor.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGInventoryComponent.h"
#include "FGPowerConnectionComponent.h"
#include "Resources/FGResourceNode.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace
{
// 드릴이 돌기 시작한 뒤이고 보관함이 차기 전이어야 한다. 차면 멈췄다가 다시 돌기까지 시간이 든다.
constexpr double SpinUpSeconds = 20.0;
// 가장 빠른 채굴기의 보관함이 차기 전에 끝난다.
constexpr double DigSeconds = 10.0;
}

// 순도와 등급마다 채굴기를 하나씩 세워, 게임이 캐는 양을 화면이 쓰는 값과 비교한다.
void ACheckActor::CheckDigging()
{
	Then(0.0, [this] {
		TMap<int32, TArray<AFGResourceNode*>> Free;
		for (TActorIterator<AFGResourceNode> Node(GetWorld()); Node; ++Node)
		{
			if (Node->GetResourceNodeType() == EResourceNodeType::Node && Node->GetResourceClass() && Node->GetResourceClass()->GetName() == TEXT("Desc_OreIron_C") && !Node->IsOccupied())
			{
				Free.FindOrAdd(static_cast<int32>(Node->GetResourcePurity())).Add(*Node);
			}
		}
		for (int32 Purity = 0; Purity < Game.Purities.Num(); ++Purity)
		{
			for (int32 Grade = 0; Grade < Game.Miners.Num(); ++Grade)
			{
				TArray<AFGResourceNode*>& Nodes = Free.FindOrAdd(Purity);
				AFGResourceNode* Node = Nodes.IsEmpty() ? nullptr : Nodes.Pop();
				const FTransform At(Node != nullptr ? Node->GetActorLocation() : FVector::ZeroVector);
				AFGBuildableResourceExtractor* Miner = Node != nullptr ? Cast<AFGBuildableResourceExtractor>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Game.Miners[Grade].Class, At)) : nullptr;
				if (Miner == nullptr)
				{
					Fail(FString::Printf(TEXT("miner %d at purity %d"), Grade + 1, Purity));
					continue;
				}
				Miner->SetExtractableResource(Node);
				Miner->FinishSpawning(At);
				UFGPowerConnectionComponent* Socket = Miner->FindComponentByClass<UFGPowerConnectionComponent>();
				if (Socket == nullptr || !GivePower(*Socket))
				{
					Fail(FString::Printf(TEXT("miner %d power"), Grade + 1));
				}
				Diggers.Add({Miner, Purity, Grade});
			}
		}
	});
	Then(SpinUpSeconds, [this] {
		for (const FDigger& One : Diggers)
		{
			One.Miner->GetOutputInventory()->Empty();
		}
		MeasuredFrom = GetWorld()->GetTimeSeconds();
	});
	Then(DigSeconds, [this] {
		const double Minutes = (GetWorld()->GetTimeSeconds() - MeasuredFrom) / 60.0;
		for (const FDigger& One : Diggers)
		{
			const int32 Dug = One.Miner->GetOutputInventory()->GetNumItems(nullptr);
			const double Expected = Game.Catalog.Miners[static_cast<std::size_t>(One.Grade)].PerMinute * Game.Purities[One.Purity].Speed * Minutes;
			Expect(Diggers.Num() == 9 && FMath::Abs(Dug - Expected) <= 1.5, FString::Printf(TEXT("%s on %s digs %d, expected %.1f, game says %.0f/min"), *Game.Miners[One.Grade].Name.ToString(), *Game.Purities[One.Purity].Name.ToString(), Dug, Expected, One.Miner->GetExtractionPerMinute()));
			One.Miner->Destroy();
		}
		Diggers.Reset();
	});
}
