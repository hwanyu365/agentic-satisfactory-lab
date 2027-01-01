#pragma once

#include "../Core/LinkShare.h"
#include "../Core/LinkSplice.h"
#include "FactorySpawner.h"

class AFGBuildableConveyorBelt;
class AFGResourceNode;
class UFGFactoryConnectionComponent;

namespace ArchitectGame
{
struct FMineInlet
{
	TWeakObjectPtr<UFGFactoryConnectionComponent> Port;
	FactoryArchitect::LinkTarget Target;
};

struct FLinkOutlet
{
	TWeakObjectPtr<UFGFactoryConnectionComponent> Port;
	FactoryArchitect::LinkOutlet From;
	// 시선에서 떨어진 거리.
	double Away = 0.0;
};

// 출구 하나에서 나오는 고체.
struct FOutletFlow
{
	TArray<TSubclassOf<UFGItemDescriptor>> Items;
	double PerMinute = 0.0;
	// 무엇을 내보낼지 알 수 없는 건물이 닿는다.
	bool bUnknown = false;
	// 닿는 것이 하역장뿐이다. 하역장에 실린 고체는 Held 다.
	bool bDock = false;
	TArray<TSubclassOf<UFGItemDescriptor>> Held;
};

struct FInletUse
{
	// 닿는 기계 가운데 이 원료를 쓰지 않는 것이 있다.
	bool bRefuses = false;
	// 닿는 기계의 다른 투입구로 같은 원료가 이미 들어온다.
	bool bFed = false;
	// 닿는 기계가 없으면 비어 있다.
	std::optional<double> PerMinute;
	std::vector<const void*> Machines;
	// 처음 닿은 기계의 투입구.
	FName Slot;
};

struct FBeltPole
{
	FTransform Transform;
	double Height = 0.0;
};

// 끼울 자리를 보는 순서. 고른 연결구의 바깥 벨트가 0 이다.
constexpr int32 BeyondSplitter = 1;
// 공장의 출구나 입구면 건물 안의 벨트다.
constexpr int32 BehindPort = 2;

// 이어진 벨트에서 갈라 내거나 모으는 자리. 분배기나 병합기를 끼울 벨트와, 이미 놓인 것의 빈 연결구 가운데 하나만 있다.
struct FSplice
{
	TWeakObjectPtr<AFGBuildableConveyorBelt> Belt;
	// 벨트의 시작에서 끼울 것의 가운데까지(m).
	double Offset = 0.0;
	TWeakObjectPtr<UFGFactoryConnectionComponent> Port;
	// 끼울 것의 가운데와 벨트가 나아가는 방향. Port 가 있으면 그 연결구의 자리와 바깥 방향이다.
	FactoryArchitect::LinkOutlet Line;
	double Side = 1.0;
	int32 Turn = 0;
	// 이 자리가 있는 벨트 줄이 나르는 양.
	double PerMinute = MAX_dbl;

	FactoryArchitect::LinkOutlet Outlet() const;
	FactoryArchitect::LinkTarget Inlet() const;
	const AActor* Owner() const;
	FTransform Site() const;
};

// 두 갈림길이나 기계 사이의 이어진 벨트.
struct FBeltLine
{
	TArray<FSplice> Splices;
	double PerMinute = MAX_dbl;
};

struct FMineLink
{
	// 광맥이나 출구 가운데 하나만 있다.
	TWeakObjectPtr<AFGResourceNode> Node;
	TWeakObjectPtr<UFGFactoryConnectionComponent> Outlet;
	// Share 의 입구 번호 순서다. 첫째가 바라본 입구다.
	TArray<TWeakObjectPtr<UFGFactoryConnectionComponent>> Inlets;
	// 이어진 출구에서 갈라 낼 때와 이어진 입구에 모을 때만 있다.
	TOptional<FSplice> Fork;
	TOptional<FSplice> Join;
	FactoryArchitect::LinkRoute Route;
	FactoryArchitect::LinkShare Share;
	FactoryArchitect::LinkGrades Grades;
	TArray<FBeltPole> Poles;
};

// 채굴기로 캐는 광맥 가운데 가장 가까운 것. 이미 쓰는 것도 낸다.
AFGResourceNode* NodeNear(UWorld& World, const FVector& Near, double Radius);

// 벨트를 이을 수 있는 자리 가운데 시선에 가장 가까운 것.
TOptional<FMineInlet> InletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, bool bJoined = false);

TOptional<FLinkOutlet> OutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, bool bJoined = false);

FLinkOutlet OutletAt(UFGFactoryConnectionComponent& Port);

FOutletFlow FlowOf(const UFGFactoryConnectionComponent& Outlet);

// 하역장이면 실린 것을 Held 에 더한다. 하역장이 아니면 false 다.
bool HeldAt(const AActor& One, bool bFluid, TArray<TSubclassOf<UFGItemDescriptor>>& Held);

// 하역장에서 보낼 것을 Item 에 정한다. 정하지 못하면 그 이유를 낸다.
FString ChooseDocked(const TArray<TSubclassOf<UFGItemDescriptor>>& Held, const TArray<TSubclassOf<UFGItemDescriptor>>& Wanted, TSubclassOf<UFGItemDescriptor>& Item);

// 이 출구의 물건을 만드는 곳에 이미 이어진 기계들이 쓰는 양.
double UsedFrom(const UFGFactoryConnectionComponent& Outlet, TSubclassOf<UFGItemDescriptor> Item);

// Port 가 이어진 벨트. 출구면 갈라 낼 자리를, 입구면 모을 자리를 낸다.
FBeltLine LineAt(const UFGFactoryConnectionComponent& Port);

// 벨트의 물건이 이 출구로 나온다. 여기에 출구를 모으면 고리가 된다.
bool Feeds(const AActor& Belt, const UFGFactoryConnectionComponent& Outlet);

// 출구의 물건이 이미 이 입구를 지나가거나, 이으면 벨트가 고리가 된다.
bool SharesLine(const UFGFactoryConnectionComponent& Outlet, const UFGFactoryConnectionComponent& Inlet);

// Chosen 과 한 벽에 나란히 있는 비어 있는 입구. Chosen 은 빼고 낸다.
TArray<FMineInlet> InletsBeside(UWorld& World, const FMineInlet& Chosen);

FInletUse UseOf(const UFGFactoryConnectionComponent& Inlet, TSubclassOf<UFGItemDescriptor> Raw);

// 입구에 닿는 기계가 모두 받고 아직 들어오지 않는 재료.
TArray<TSubclassOf<UFGItemDescriptor>> WantedAt(const UFGFactoryConnectionComponent& Inlet);

// 로컬 X 는 벨트가 나아가는 방향이고 단위는 cm 다.
struct FBeltBox
{
	FTransform Site;
	FBox Local;
	// 이으려는 건물. 닿아도 막는 것으로 보지 않는다.
	const AActor* Joined = nullptr;
};

FTransform MinerTransform(const AFGResourceNode& Node, const FactoryArchitect::LinkRoute& Route);
FBox MinerBox();
// 상자 안을 다른 벨트나 파이프가 지나는가.
bool HitsBelt(const UWorld& World, const TArray<FBeltBox>& Boxes);

struct FBeltCrossing
{
	const AActor* Belt = nullptr;
	FVector At = FVector::ZeroVector;
};

// 벨트나 파이프의 가운데가 상자 안을 처음 지나는 자리.
TOptional<FBeltCrossing> BeltThrough(const UWorld& World, const FTransform& Site, const FBox& Local);

// 길 둘레에 놓인 벨트와 파이프를 따라 촘촘히 잰 자리. Mine 의 것은 뺀다.
std::vector<FactoryArchitect::Vector> HurdlesNear(const UWorld& World, const FactoryArchitect::LinkRoute& Route, const TArray<FBeltBox>& Mine);

// 길을 따라 놓는 것. Source 와 Target 은 양 끝에 닿는 건물이고 없으면 비운다.
TArray<FBeltBox> RouteBoxes(const FactoryArchitect::LinkRoute& Route, const AActor* Source, const AActor* Target);
// 광맥이나 출구에서 오는 벨트. 채굴기는 뺀다.
TArray<FBeltBox> TrunkBoxes(const FMineLink& Link);
TArray<FBeltBox> ShareBoxes(const FMineLink& Link);
TArray<FBeltBox> SpliceBoxes(const FMineLink& Link);

// 로컬 X 가 공장 쪽이다.
FRotator FacingOf(const FactoryArchitect::LinkShare& Share);

FVector PointOn(const FactoryArchitect::LinkBelt& Belt, double Share);

FBuildOutcome LinkMine(UWorld& World, const FGameParts& Game, const FMineLink& Link);

// 짓다가 나눈 벨트를 다시 하나로 잇는다. 끼운 것을 해체하기 전에 부른다. 잇지 못한 수를 낸다.
int32 RejoinBelts(UWorld& World, const FGameParts& Game, const FBuildOutcome& Outcome);
}
