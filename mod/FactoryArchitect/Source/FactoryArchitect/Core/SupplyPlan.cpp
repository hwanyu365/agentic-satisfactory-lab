#include "SupplyPlan.h"

#include "RawSupply.h"
#include "RecipeChoice.h"
#include "TextValue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <variant>

namespace FactoryArchitect
{
namespace
{
constexpr double Trace = 1e-9;

struct UnitRaw
{
	ItemId Item = NoItem;
	// 제품 하나에 드는 양.
	double Amount = 0.0;
};

using UnitRaws = std::optional<std::vector<UnitRaw>>;

bool Holds(const std::vector<RecipeKind>& recipes, RecipeKind recipe) { return std::find(recipes.begin(), recipes.end(), recipe) != recipes.end(); }

const SupplyPin* PinOf(const SupplyRequest& wanted, Product item)
{
	const auto found = std::find_if(wanted.Pins.begin(), wanted.Pins.end(), [&](const SupplyPin& pin) { return pin.Item == item; });
	return found != wanted.Pins.end() ? &*found : nullptr;
}

SupplyPin& PinFor(SupplyRequest& wanted, Product item)
{
	const auto found = std::find_if(wanted.Pins.begin(), wanted.Pins.end(), [&](const SupplyPin& pin) { return pin.Item == item; });
	return found != wanted.Pins.end() ? *found : wanted.Pins.emplace_back(SupplyPin{item, {}, std::nullopt});
}

// 창문을 벽으로 바꾸지 않을 만큼.
std::vector<ItemAmount> EnoughFor(const Catalog& catalog)
{
	std::set<ItemId> items;
	for (const std::vector<ItemAmount>& cost : catalog.Cost)
	{
		for (const ItemAmount& one : cost)
		{
			items.insert(one.Item);
		}
	}
	std::vector<ItemAmount> owned;
	for (const ItemId item : items)
	{
		owned.push_back({item, std::numeric_limits<std::int32_t>::max()});
	}
	return owned;
}

class SupplyPlanner
{
public:
	SupplyPlanner(const SupplyRequest& wanted, const Request& look, const Catalog& catalog)
		: mWanted(wanted), mLook(look), mCatalog(catalog), mOwned(EnoughFor(catalog))
	{
		std::copy_if(wanted.Goals.begin(), wanted.Goals.end(), std::back_inserter(mGoals), [](const SupplyAmount& goal) { return !MakesPower(goal.Item) && !Stores(goal.Item) && goal.PerMinute > 0.0; });
		std::copy_if(wanted.Power.begin(), wanted.Power.end(), std::back_inserter(mGoals), [](const SupplyAmount& goal) { return MakesPower(goal.Item) && goal.PerMinute > 0.0; });
		if (MeetsPower())
		{
			for (const SupplyAmount& stock : wanted.Stock)
			{
				const double unasked = stock.PerMinute - AmountOf(wanted.Power, stock.Item);
				if (MakesPower(stock.Item) && stock.Item != wanted.Plant && unasked > 0.0)
				{
					mGoals.push_back({stock.Item, unasked});
				}
			}
			// 전력을 맞출 때 이 양만 바꾼다.
			mGoals.push_back({wanted.Plant, 0.0});
		}
		for (std::size_t index = 0; index < ProductCount; ++index)
		{
			const Product item = static_cast<Product>(index);
			mChosen[index] = StartOf(item);
			if (!MakesPower(item) && OutOf(item) != NoItem)
			{
				mMakers.emplace(OutOf(item), item);
			}
		}
	}

	SupplyPlan Run()
	{
		VisitGoals();
		if (mWanted.SavesRaw)
		{
			SaveRaws();
		}
		mOrder.clear();
		mVisited.clear();
		VisitGoals();
		std::reverse(mOrder.begin(), mOrder.end());
		for (std::size_t place = 0; place < mOrder.size(); ++place)
		{
			mPlaces[mOrder[place]] = place;
		}
		Settle();
		if (MeetsPower())
		{
			mPlan.Matched = MeetPower();
		}
		for (const auto& [item, amount] : mCost)
		{
			mPlan.Cost.push_back({item, static_cast<std::int32_t>(std::min<std::int64_t>(amount, std::numeric_limits<std::int32_t>::max()))});
		}
		return std::move(mPlan);
	}

private:
	using Amounts = std::map<ItemId, double>;

	bool MeetsPower() const { return mWanted.MeetsPower && MakesPower(mWanted.Plant); }

	void Settle()
	{
		BuildAll({});
		if (mWanted.ReusesByproducts)
		{
			Reuse();
		}
	}

	bool HasPower() const { return mPlan.GeneratedMegawatts >= mPlan.Megawatts * (1.0 - Trace); }

	// 연료의 공장도 전력을 써서 발전소를 늘리면 드는 전력도 는다.
	PowerMatch MeetPower()
	{
		constexpr int mostRounds = 16;
		constexpr double mostGrowth = 1000.0;
		// 채수를 올림한 차이가 묻힐 만큼 큰 발전량(MW).
		constexpr double probe = 1e8;
		double& added = mGoals.back().PerMinute;
		const double planned = AmountOf(mWanted.Power, mWanted.Plant);
		double first = 0.0;
		for (int round = 0; !HasPower() && round < mostRounds && added <= first * mostGrowth; ++round)
		{
			added = std::max(added, mPlan.Megawatts - (mPlan.GeneratedMegawatts - mPlantMegawatts) - planned);
			first = round == 0 ? added : first;
			Settle();
			if (!HasPower() && mPlantMegawatts < (added + planned) * (1.0 - Trace))
			{
				return PowerMatch::Locked;
			}
		}
		if (HasPower())
		{
			return PowerMatch::Met;
		}

		const double reached = added;
		const auto settleAt = [&](double amount) {
			added = amount;
			Settle();
			return std::pair(mPlan.Megawatts, mPlan.GeneratedMegawatts);
		};
		const auto [usedNear, givenNear] = settleAt(probe);
		const auto [usedFar, givenFar] = settleAt(probe * 2.0);
		const double rate = (usedFar - usedNear) / (givenFar - givenNear);
		if (rate < 1.0 - Trace)
		{
			// 채수를 올림하지 않을 때의 양에서 시작해, 올림한 몫만 더 찾는다.
			settleAt(std::max(reached, first / (1.0 - rate)));
			for (double stride = mPlan.Megawatts - mPlan.GeneratedMegawatts; !HasPower() && added <= first * mostGrowth; stride *= 2.0)
			{
				settleAt(added + stride);
			}
			if (HasPower())
			{
				return PowerMatch::Met;
			}
		}
		// 목록에서 연료를 바꿀 수 있게 발전소를 남긴다.
		settleAt(first);
		return PowerMatch::Endless;
	}

	void Generate(Product item, double megawatts)
	{
		if (MakesPower(item))
		{
			mPlan.GeneratedMegawatts += megawatts;
			mPlantMegawatts += item == mWanted.Plant ? megawatts : 0.0;
		}
	}

	void BuildAll(const Amounts& offered)
	{
		mPlan = {};
		mPlantMegawatts = 0.0;
		mNeeds.clear();
		mFlows.clear();
		mGiven.clear();
		mReused.clear();
		mCost.clear();
		mOffered = offered;
		for (const SupplyAmount& goal : mGoals)
		{
			mNeeds[goal.Item] += goal.PerMinute;
			mFlows[goal.Item] += goal.PerMinute;
		}
		for (const Product item : mOrder)
		{
			Build(item);
		}
		for (OutsideNeed& need : mPlan.Outside)
		{
			need.PerMinute -= TakeOffered(need.Item, need.PerMinute);
		}
		std::erase_if(mPlan.Outside, [](const OutsideNeed& need) { return need.PerMinute <= Trace; });
		for (ByproductAmount& byproduct : mPlan.Byproducts)
		{
			byproduct.ReusedPerMinute = mReused[byproduct.Item];
		}
	}

	// 부산물을 재료로 쓰면 공장이 줄어 부산물도 준다 → 쓰는 양이 나오는 양을 넘지 않을 때까지 줄인다.
	void Reuse()
	{
		constexpr int mostRounds = 32;
		constexpr double slack = 1e-7;
		Amounts offered = mGiven;
		for (int round = 0; round < mostRounds; ++round)
		{
			BuildAll(offered);
			bool settled = true;
			for (auto& [item, amount] : offered)
			{
				if (mReused[item] > mGiven[item] * (1.0 + slack))
				{
					amount = mGiven[item];
					settled = false;
				}
			}
			if (settled)
			{
				return;
			}
		}
		BuildAll({});
	}

	double TakeOffered(ItemId item, double most)
	{
		const auto found = mOffered.find(item);
		if (found == mOffered.end())
		{
			return 0.0;
		}
		const double taken = std::min(most, found->second);
		found->second -= taken;
		mReused[item] += taken;
		return taken;
	}

	ItemId OutOf(Product item) const { return mCatalog.Items[static_cast<std::size_t>(RecipeOf({item}))].Out; }

	ItemSource SourceOf(ItemId item) const { return item < mCatalog.Sources.size() ? mCatalog.Sources[item] : ItemSource::Crafted; }

	std::optional<Product> MakerOf(ItemId item) const
	{
		const auto found = SourceOf(item) == ItemSource::Crafted ? mMakers.find(item) : mMakers.end();
		return found != mMakers.end() ? std::optional(found->second) : std::nullopt;
	}

	const Request& ChosenFor(Product item) const { return mChosen[static_cast<std::size_t>(item)]; }

	Request StartOf(Product item) const
	{
		Request start = mLook;
		start.Item = item;
		start.Storeys = 1;
		start.Boosted.clear();
		start.Recipes.clear();
		start.MakesParts = false;
		start.InsideSteps = 0;
		if (const SupplyPin* pin = PinOf(mWanted, item))
		{
			start.MakesParts = pin->MakesParts.value_or(false);
			for (const RecipeKind recipe : pin->Recipes)
			{
				start = WithRecipe(start, recipe);
			}
			DropLockedRecipes(start, mCatalog);
		}
		return start;
	}

	const UnitRaws& RawsFor(const Request& factory)
	{
		std::vector<std::size_t> key{static_cast<std::size_t>(factory.Item), factory.MakesParts ? std::size_t{1} : std::size_t{0}};
		std::transform(factory.Recipes.begin(), factory.Recipes.end(), std::back_inserter(key), [](RecipeKind recipe) { return static_cast<std::size_t>(recipe); });
		std::sort(key.begin() + 2, key.end());
		const auto [found, added] = mUnits.try_emplace(std::move(key));
		if (added)
		{
			constexpr double smallest = 0.001;
			Request one = factory;
			one.WithBuilding = false;
			one.Deck = false;
			one.PerMinute = smallest;
			const PlanResult result = MakePlan(one, mCatalog, {});
			if (const Plan* line = std::get_if<Plan>(&result))
			{
				std::vector<UnitRaw>& raws = found->second.emplace();
				for (const RawFlow& raw : line->Raws)
				{
					raws.push_back({mCatalog.Items[static_cast<std::size_t>(raw.Recipe)].In[raw.Input], raw.PerMinute / line->MaxPerMinute});
				}
			}
		}
		return found->second;
	}

	void VisitGoals()
	{
		for (const SupplyAmount& goal : mGoals)
		{
			Visit(goal.Item);
		}
	}

	// 쓰는 쪽이 뒤에 온다.
	void Visit(Product item)
	{
		if (!mVisited.insert(item).second)
		{
			return;
		}
		if (const UnitRaws& raws = RawsFor(ChosenFor(item)))
		{
			for (const UnitRaw& raw : *raws)
			{
				if (const std::optional<Product> maker = MakerOf(raw.Item))
				{
					Visit(*maker);
				}
			}
		}
		mOrder.push_back(item);
	}

	bool Reaches(Product from, Product target, std::set<Product>& seen)
	{
		if (from == target)
		{
			return true;
		}
		if (!seen.insert(from).second)
		{
			return false;
		}
		const UnitRaws& raws = RawsFor(ChosenFor(from));
		return raws && std::any_of(raws->begin(), raws->end(), [&](const UnitRaw& raw) {
			const std::optional<Product> maker = MakerOf(raw.Item);
			return maker && Reaches(*maker, target, seen);
		});
	}

	// 제품 하나를 만들 때 밖에서 구할 것의 합.
	double PriceOf(Product item, std::set<Product>& open)
	{
		if (const auto known = mPrices.find(item); known != mPrices.end())
		{
			return known->second;
		}
		const UnitRaws& raws = RawsFor(ChosenFor(item));
		if (!raws || !open.insert(item).second)
		{
			return 1.0;
		}
		const double price = PriceOf(*raws, open);
		open.erase(item);
		return mPrices[item] = price;
	}

	double PriceOf(const std::vector<UnitRaw>& raws, std::set<Product>& open)
	{
		double price = 0.0;
		for (const UnitRaw& raw : raws)
		{
			const std::optional<Product> maker = MakerOf(raw.Item);
			price += raw.Amount * (maker ? PriceOf(*maker, open) : SourceOf(raw.Item) == ItemSource::Water ? 0.0 : 1.0);
		}
		return price;
	}

	// 광맥과 물 말고 밖에서 구해야 하는 것.
	const std::set<ItemId>& ImportsOf(Product item)
	{
		const auto [found, added] = mImports.try_emplace(item);
		if (added)
		{
			const UnitRaws& raws = RawsFor(StartOf(item));
			const std::set<ItemId> imports = raws ? ImportsOf(*raws) : std::set<ItemId>{OutOf(item)};
			mImports[item] = imports;
		}
		return mImports[item];
	}

	std::set<ItemId> ImportsOf(const std::vector<UnitRaw>& raws)
	{
		std::set<ItemId> imports;
		for (const UnitRaw& raw : raws)
		{
			if (const std::optional<Product> maker = MakerOf(raw.Item))
			{
				const std::set<ItemId> below = ImportsOf(*maker);
				imports.insert(below.begin(), below.end());
			}
			else if (SourceOf(raw.Item) == ItemSource::Crafted || SourceOf(raw.Item) == ItemSource::Fluid)
			{
				imports.insert(raw.Item);
			}
		}
		return imports;
	}

	bool Improves(Product item, const Request& other)
	{
		const UnitRaws& raws = RawsFor(other);
		if (!raws)
		{
			return false;
		}
		// 재료의 레시피가 나중에 바뀌어도 새로 구할 것이 생기지 않도록 처음 레시피의 것과 견준다.
		const std::set<ItemId> imports = ImportsOf(*raws);
		const std::set<ItemId>& allowed = ImportsOf(item);
		if (!std::includes(allowed.begin(), allowed.end(), imports.begin(), imports.end()))
		{
			return false;
		}
		for (const UnitRaw& raw : *raws)
		{
			std::set<Product> seen;
			if (const std::optional<Product> maker = MakerOf(raw.Item); maker && Reaches(*maker, item, seen))
			{
				return false;
			}
		}
		std::set<Product> open;
		const double now = PriceOf(item, open);
		return PriceOf(*raws, open) < now * (1.0 - Trace);
	}

	bool SaveIn(Product item)
	{
		// 발전소의 연료는 플레이어가 고른 것이다.
		if (MakesPower(item) || !RawsFor(StartOf(item)))
		{
			return false;
		}
		const SupplyPin* pin = PinOf(mWanted, item);
		bool changed = false;
		for (const RecipeStep& step : RecipeStepsOf(ChosenFor(item), mCatalog))
		{
			const RecipeKind base = step.Choices.front();
			if (pin != nullptr && std::any_of(pin->Recipes.begin(), pin->Recipes.end(), [&](RecipeKind recipe) { return FactsOf(recipe).Base == base && mCatalog.Recipes[static_cast<std::size_t>(recipe)]; }))
			{
				continue;
			}
			for (const RecipeKind choice : step.Choices)
			{
				const Request other = WithRecipe(ChosenFor(item), choice);
				if (Improves(item, other))
				{
					mChosen[static_cast<std::size_t>(item)] = other;
					mPrices.clear();
					changed = true;
				}
			}
		}
		return changed;
	}

	void SaveRaws()
	{
		// 고를 때마다 합이 줄어 끝나지만, 화면이 멈추지 않게 한도를 둔다.
		constexpr int mostRounds = 8;
		bool changed = true;
		for (int round = 0; changed && round < mostRounds; ++round)
		{
			changed = false;
			// 고른 레시피가 새 재료를 부르면 그 재료도 본다.
			const std::vector<Product> items = mOrder;
			for (const Product item : items)
			{
				changed |= SaveIn(item);
			}
			mVisited.clear();
			mOrder.clear();
			VisitGoals();
			changed |= mOrder != items;
		}
	}

	void AddOutside(ItemId item, OutsideReason why, double perMinute, std::optional<Product> maker)
	{
		const auto found = std::find_if(mPlan.Outside.begin(), mPlan.Outside.end(), [&](const OutsideNeed& need) { return need.Item == item && need.Why == why; });
		if (found != mPlan.Outside.end())
		{
			found->PerMinute += perMinute;
			return;
		}
		mPlan.Outside.push_back({item, why, perMinute, maker});
	}

	void Demand(ItemId item, double perMinute, double flow, Product user)
	{
		if (const std::optional<Product> maker = MakerOf(item))
		{
			if (mPlaces[*maker] <= mPlaces[user])
			{
				AddOutside(item, OutsideReason::Loop, perMinute, maker);
				return;
			}
			mNeeds[*maker] += perMinute;
			mFlows[*maker] += flow;
			return;
		}
		const ItemSource source = SourceOf(item);
		AddOutside(item, source == ItemSource::Mined ? OutsideReason::Mined : source == ItemSource::Water ? OutsideReason::Water : source == ItemSource::Fluid ? OutsideReason::Fluid : OutsideReason::Unmade, perMinute, std::nullopt);
	}

	std::pair<Feeder, PlanResult> SizeFor(const Request& factory, double perMinute) const
	{
		Feeder feeder = SizedFor(factory, perMinute, mCatalog);
		if (feeder.Factories > 1)
		{
			const std::int32_t factories = feeder.Factories;
			feeder = SizedFor(factory, perMinute / factories, mCatalog);
			feeder.Factories = factories;
		}
		PlanResult result = MakePlan(feeder.Wanted, mCatalog, mOwned);
		return {std::move(feeder), std::move(result)};
	}

	void Build(Product item)
	{
		const double need = mNeeds[item];
		if (need <= 0.0)
		{
			return;
		}
		const double reused = TakeOffered(OutOf(item), need);
		const double stocked = std::min(need - reused, AmountOf(mWanted.Stock, item));
		const double rest = need - reused - stocked;
		Generate(item, stocked);
		if (!RawsFor(ChosenFor(item)))
		{
			if (rest > need * Trace)
			{
				AddOutside(OutOf(item), OutsideReason::Locked, rest, item);
			}
			return;
		}
		SupplyFactory row{ChosenFor(item), 0, need, stocked, reused};
		if (rest > need * Trace)
		{
			auto [feeder, result] = SizeFor(ChosenFor(item), rest);
			if (!std::holds_alternative<Plan>(result))
			{
				// 건물이나 토대의 부품을 해제하지 않았으면 설비만 짓는다.
				Request bare = ChosenFor(item);
				bare.WithBuilding = false;
				bare.Deck = false;
				std::tie(feeder, result) = SizeFor(bare, rest);
			}
			if (const Plan* one = std::get_if<Plan>(&result))
			{
				row.Wanted = feeder.Wanted;
				row.Factories = feeder.Factories;
				row.MaxPerMinute = one->MaxPerMinute * feeder.Factories;
				row.Megawatts = one->MaxMegawatts * feeder.Factories;
				AddFactory(item, *one, feeder.Factories, std::max(0.0, mFlows[item] - reused - stocked));
			}
		}
		mPlan.Megawatts += row.Megawatts;
		Generate(item, row.MaxPerMinute);
		mPlan.Factories.push_back(std::move(row));
	}

	void AddFactory(Product item, const Plan& one, std::int32_t factories, double flow)
	{
		const double share = flow / one.MaxPerMinute;
		for (const RawFlow& raw : one.Raws)
		{
			Demand(mCatalog.Items[static_cast<std::size_t>(raw.Recipe)].In[raw.Input], raw.PerMinute * factories, raw.PerMinute * share, item);
		}
		for (const ItemAmount& cost : TotalCost(one, mCatalog, 0))
		{
			mCost[cost.Item] += static_cast<std::int64_t>(cost.Amount) * factories;
		}
		const ItemId byproduct = mCatalog.Items[static_cast<std::size_t>(RecipeOf(ChosenFor(item)))].Byproduct;
		const double given = one.ByproductPerMinute + one.WastePerMinute;
		if (byproduct == NoItem || given <= 0.0)
		{
			return;
		}
		mGiven[byproduct] += given * share;
		const auto found = std::find_if(mPlan.Byproducts.begin(), mPlan.Byproducts.end(), [&](const ByproductAmount& each) { return each.Item == byproduct; });
		(found != mPlan.Byproducts.end() ? *found : mPlan.Byproducts.emplace_back(ByproductAmount{byproduct})).PerMinute += given * factories;
	}

	const SupplyRequest& mWanted;
	const Request& mLook;
	const Catalog& mCatalog;
	std::vector<ItemAmount> mOwned;
	std::vector<SupplyAmount> mGoals;
	std::array<Request, ProductCount> mChosen;
	std::map<ItemId, Product> mMakers;
	std::map<std::vector<std::size_t>, UnitRaws> mUnits;
	std::map<Product, double> mPrices;
	std::map<Product, std::set<ItemId>> mImports;
	std::set<Product> mVisited;
	std::vector<Product> mOrder;
	std::map<Product, std::size_t> mPlaces;
	std::map<Product, double> mNeeds;
	// 목표만큼만 만들 때 드는 양. 부산물은 이만큼 돌 때 나오는 양만 믿는다.
	std::map<Product, double> mFlows;
	Amounts mGiven;
	Amounts mOffered;
	Amounts mReused;
	std::map<ItemId, std::int64_t> mCost;
	SupplyPlan mPlan;
	// 전력을 맞추는 발전소가 내는 전력.
	double mPlantMegawatts = 0.0;
};

void AddAmounts(std::string& text, std::string_view name, const std::vector<SupplyAmount>& amounts)
{
	for (const SupplyAmount& one : amounts)
	{
		char digits[32];
		const auto [end, error] = std::to_chars(std::begin(digits), std::end(digits), one.PerMinute);
		text.append(name).append("=").append(std::to_string(static_cast<std::size_t>(one.Item))).append(",").append(digits, end).append("\n");
	}
}

void ReadAmount(std::vector<SupplyAmount>& amounts, std::string_view value)
{
	const std::optional<std::size_t> item = IndexIn(TakeUntil(value, ','), ProductCount);
	const std::optional<double> rate = NumberIn<double>(value);
	if (item && rate && std::isfinite(*rate) && *rate > 0.0)
	{
		SetAmount(amounts, static_cast<Product>(*item), *rate);
	}
}

void ReadPin(SupplyRequest& wanted, std::string_view value)
{
	const std::optional<std::size_t> item = IndexIn(TakeUntil(value, ','), ProductCount);
	const std::string_view parts = TakeUntil(value, ',');
	const std::optional<std::size_t> made = IndexIn(parts, 2);
	if (!item || (!made && !parts.empty()))
	{
		return;
	}
	if (made)
	{
		PinParts(wanted, static_cast<Product>(*item), *made == 1);
	}
	while (!value.empty())
	{
		if (const std::optional<std::size_t> recipe = IndexIn(TakeUntil(value, ','), RecipeCount))
		{
			PinRecipe(wanted, static_cast<Product>(*item), static_cast<RecipeKind>(*recipe));
		}
	}
}
}

SupplyPlan PlanSupply(const SupplyRequest& wanted, const Request& look, const Catalog& catalog) { return SupplyPlanner(wanted, look, catalog).Run(); }

double AmountOf(const std::vector<SupplyAmount>& amounts, Product item)
{
	const auto found = std::find_if(amounts.begin(), amounts.end(), [&](const SupplyAmount& one) { return one.Item == item; });
	return found != amounts.end() ? found->PerMinute : 0.0;
}

void SetAmount(std::vector<SupplyAmount>& amounts, Product item, double perMinute)
{
	const auto found = std::find_if(amounts.begin(), amounts.end(), [&](const SupplyAmount& one) { return one.Item == item; });
	const double kept = Stores(item) ? 0.0 : std::min(perMinute, MaxSupplyPerMinute);
	if (!(kept > 0.0))
	{
		if (found != amounts.end())
		{
			amounts.erase(found);
		}
	}
	else if (found != amounts.end())
	{
		found->PerMinute = kept;
	}
	else
	{
		amounts.push_back({item, kept});
	}
}

void SetGoal(SupplyRequest& wanted, Product item, double amount) { SetAmount(MakesPower(item) ? wanted.Power : wanted.Goals, item, amount); }

void PinRecipe(SupplyRequest& wanted, Product item, RecipeKind recipe)
{
	std::vector<RecipeKind>& recipes = PinFor(wanted, item).Recipes;
	std::erase_if(recipes, [&](RecipeKind each) { return FactsOf(each).Base == FactsOf(recipe).Base; });
	recipes.push_back(recipe);
}

void PinParts(SupplyRequest& wanted, Product item, bool made) { PinFor(wanted, item).MakesParts = made; }

void Unpin(SupplyRequest& wanted, Product item)
{
	std::erase_if(wanted.Pins, [&](const SupplyPin& pin) { return pin.Item == item; });
}

void AddGoal(SupplyRequest& wanted, const Request& factory)
{
	if (Stores(factory.Item))
	{
		return;
	}
	SetGoal(wanted, factory.Item, factory.PerMinute);
	Unpin(wanted, factory.Item);
	const std::vector<RecipeKind> used = RecipesIn(ProductionOf(factory));
	for (const RecipeKind recipe : factory.Recipes)
	{
		if (Holds(used, recipe))
		{
			PinRecipe(wanted, factory.Item, recipe);
		}
	}
	if (factory.MakesParts && CanChooseParts(factory))
	{
		PinParts(wanted, factory.Item, true);
	}
}

std::string WriteSupply(const SupplyRequest& wanted)
{
	std::string text = wanted.SavesRaw ? "saves=1\n" : "saves=0\n";
	text.append(wanted.ReusesByproducts ? "reuses=1\n" : "reuses=0\n");
	text.append(wanted.MeetsPower ? "meets=1\n" : "meets=0\n");
	text.append("plant=").append(std::to_string(static_cast<std::size_t>(wanted.Plant))).append("\n");
	AddAmounts(text, "goal", wanted.Goals);
	AddAmounts(text, "power", wanted.Power);
	AddAmounts(text, "stock", wanted.Stock);
	AddAmounts(text, "built", wanted.Built);
	for (const SupplyPin& pin : wanted.Pins)
	{
		text.append("pin=").append(std::to_string(static_cast<std::size_t>(pin.Item))).append(",").append(!pin.MakesParts ? "" : *pin.MakesParts ? "1" : "0");
		for (const RecipeKind recipe : pin.Recipes)
		{
			text.append(",").append(std::to_string(static_cast<std::size_t>(recipe)));
		}
		text.append("\n");
	}
	return text;
}

SupplyRequest ReadSupply(std::string_view text)
{
	SupplyRequest wanted;
	while (!text.empty())
	{
		std::string_view value = TakeUntil(text, '\n');
		if (value.ends_with('\r'))
		{
			value.remove_suffix(1);
		}
		const std::string_view name = TakeUntil(value, '=');
		if (name == "saves")
		{
			wanted.SavesRaw = value == "1";
		}
		else if (name == "reuses")
		{
			wanted.ReusesByproducts = value != "0";
		}
		else if (name == "meets")
		{
			wanted.MeetsPower = value == "1";
		}
		else if (name == "plant")
		{
			const std::optional<std::size_t> plant = IndexIn(value, ProductCount);
			wanted.Plant = plant && MakesPower(static_cast<Product>(*plant)) ? static_cast<Product>(*plant) : wanted.Plant;
		}
		else if (name == "goal")
		{
			ReadAmount(wanted.Goals, value);
		}
		else if (name == "power")
		{
			ReadAmount(wanted.Power, value);
			std::erase_if(wanted.Power, [](const SupplyAmount& one) { return !MakesPower(one.Item); });
		}
		else if (name == "stock")
		{
			ReadAmount(wanted.Stock, value);
		}
		else if (name == "built")
		{
			ReadAmount(wanted.Built, value);
		}
		else if (name == "pin")
		{
			ReadPin(wanted, value);
		}
	}
	return wanted;
}
}
