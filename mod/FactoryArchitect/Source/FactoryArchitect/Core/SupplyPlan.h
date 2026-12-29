#pragma once

#include "FactoryPlan.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace FactoryArchitect
{
constexpr double MaxSupplyPerMinute = 10000.0;

struct SupplyAmount
{
	Product Item = Product::IronPlate;
	double PerMinute = 0.0;
};

// 한 품목의 공장에서 직접 고른 것. 기본 레시피도 담는다.
struct SupplyPin
{
	Product Item = Product::IronPlate;
	std::vector<RecipeKind> Recipes;
	std::optional<bool> MakesParts;
};

struct SupplyRequest
{
	std::vector<SupplyAmount> Goals;
	// 목표인 발전소와 그 발전량(MW).
	std::vector<SupplyAmount> Power;
	// 이미 만들고 있는 양.
	std::vector<SupplyAmount> Stock;
	std::vector<SupplyAmount> Built;
	std::vector<SupplyPin> Pins;
	bool SavesRaw = false;
	bool ReusesByproducts = true;
	// 계획의 공장이 쓰는 전력을 Plant 로 댄다.
	bool MeetsPower = false;
	Product Plant = Product::CoalPower;
};

enum class PowerMatch
{
	// 맞추지 않는다.
	Off,
	Met,
	Locked,
	// 연료에 드는 전력이 내는 전력보다 많다.
	Endless
};

enum class OutsideReason
{
	Mined,
	Water,
	Fluid,
	Unmade,
	Locked,
	Loop
};

struct OutsideNeed
{
	ItemId Item = NoItem;
	OutsideReason Why = OutsideReason::Mined;
	double PerMinute = 0.0;
	// 해제하면 모드로 만들 수 있는 품목.
	std::optional<Product> Maker;
};

struct SupplyFactory
{
	// 한 채.
	Request Wanted;
	std::int32_t Factories = 0;
	double NeedPerMinute = 0.0;
	// 이미 만들고 있는 것으로 채운 양.
	double StockPerMinute = 0.0;
	// 다른 공장의 부산물로 채운 양.
	double ReusedPerMinute = 0.0;
	// 모두 지었을 때의 합.
	double MaxPerMinute = 0.0;
	double Megawatts = 0.0;
};

struct ByproductAmount
{
	ItemId Item = NoItem;
	// 모든 공장이 최대로 돌 때의 양.
	double PerMinute = 0.0;
	// 계획 안의 다른 공장이 재료로 쓰는 양.
	double ReusedPerMinute = 0.0;
};

struct SupplyPlan
{
	// 쓰는 공장이 재료 공장보다 앞에 온다. 이미 만들고 있는 것과 부산물로 모두 채웠으면 채수가 0 이다.
	std::vector<SupplyFactory> Factories;
	std::vector<OutsideNeed> Outside;
	std::vector<ByproductAmount> Byproducts;
	double Megawatts = 0.0;
	// 지을 발전소와 이미 있는 발전소가 내는 전력.
	double GeneratedMegawatts = 0.0;
	PowerMatch Matched = PowerMatch::Off;
	// 땅에 맞추는 기둥은 빼고 센다.
	std::vector<ItemAmount> Cost;
};

// 스타일과 형태, 건물 포함 여부는 look 의 것을 따른다.
SupplyPlan PlanSupply(const SupplyRequest& wanted, const Request& look, const Catalog& catalog);

double AmountOf(const std::vector<SupplyAmount>& amounts, Product item);
// 0 이하면 뺀다. MaxSupplyPerMinute 를 넘지 않는다.
void SetAmount(std::vector<SupplyAmount>& amounts, Product item, double perMinute);
// 발전소면 amount 는 MW 다.
void SetGoal(SupplyRequest& wanted, Product item, double amount);

// 공장에서 고른 레시피를 그 품목의 것으로 둔다.
void PinRecipe(SupplyRequest& wanted, Product item, RecipeKind recipe);
void PinParts(SupplyRequest& wanted, Product item, bool made);
// 직접 고른 것을 잊는다.
void Unpin(SupplyRequest& wanted, Product item);
void AddGoal(SupplyRequest& wanted, const Request& factory);

std::string WriteSupply(const SupplyRequest& wanted);
// 읽을 수 없는 값은 뺀다.
SupplyRequest ReadSupply(std::string_view text);
}
