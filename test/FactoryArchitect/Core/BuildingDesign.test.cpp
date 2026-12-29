#include "BuildingDesign.h"
#include "FactoryPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace FactoryArchitect;
using TestRunner::Near;

namespace
{
constexpr ItemId Cement = 1;
constexpr ItemId Silica = 2;
constexpr ItemId Steel = 3;

std::size_t StyleNamed(const wchar_t* name)
{
	const auto& styles = Styles();
	const auto found = std::find_if(styles.begin(), styles.end(), [&](const StyleDefinition& s) { return std::wstring(s.Name) == name; });
	CHECK(found != styles.end());
	return static_cast<std::size_t>(found - styles.begin());
}

std::size_t ShapeNamed(const wchar_t* name)
{
	const auto& shapes = Shapes();
	const auto found = std::find_if(shapes.begin(), shapes.end(), [&](const ShapeDefinition& s) { return std::wstring(s.Name) == name; });
	CHECK(found != shapes.end());
	return static_cast<std::size_t>(found - shapes.begin());
}

bool Owns(std::size_t style, Part part)
{
	const auto& parts = Styles()[style].Parts;
	return std::any_of(parts.begin(), parts.end(), [&](const StylePart& p) { return p.Kind == part; });
}

Catalog FullCatalog()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t part = static_cast<std::size_t>(Part::Floor); part < PartCount; ++part)
		{
			catalog.Cost[SlotOf(style, static_cast<Part>(part))] = {{style == 0 ? Cement : Steel, 2}};
		}
		catalog.Cost[SlotOf(style, Part::WindowWall)] = {{Silica, 2}};
	}
	catalog.Cost[SlotOf(StyleNamed(L"유리"), Part::Wall)] = {{Silica, 2}};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::IronIngot)] = ProductionRecipe{2.0, 1.0, 1.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::IronPlate)] = ProductionRecipe{6.0, 3.0, 2.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::IronRod)] = ProductionRecipe{4.0, 1.0, 1.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::Screw)] = ProductionRecipe{6.0, 1.0, 4.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::CopperIngot)] = ProductionRecipe{2.0, 1.0, 1.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::CopperSheet)] = ProductionRecipe{6.0, 2.0, 1.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::Wire)] = ProductionRecipe{4.0, 1.0, 2.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::Cable)] = ProductionRecipe{2.0, 2.0, 1.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::Concrete)] = ProductionRecipe{4.0, 3.0, 1.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::ReinforcedPlate)] = ProductionRecipe{12.0, 6.0, 1.0, 12.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::Rotor)] = ProductionRecipe{15.0, 5.0, 1.0, 25.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::ModularFrame)] = ProductionRecipe{60.0, 3.0, 2.0, 12.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::SteelIngot)] = ProductionRecipe{4.0, 3.0, 3.0, 3.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::SteelBeam)] = ProductionRecipe{4.0, 4.0, 1.0};
	catalog.BeltPerMinute = 60.0;
	catalog.BeltMetersPerCost = 2.0;
	catalog.PowerLineMetersPerCost = 25.0;
	return catalog;
}

std::vector<ItemAmount> Plenty() { return {{Cement, 100000}, {Silica, 100000}, {Steel, 100000}}; }

int LanesPerLine(Product product) { return product == Product::ModularFrame ? 3 : product == Product::ReinforcedPlate || product == Product::SteelBeam ? 2 : 1; }

Plan Make(std::size_t style, std::size_t shape, int widthTiles, const Catalog& catalog = FullCatalog(), Product product = Product::IronPlate, const std::vector<ItemAmount>& owned = Plenty(), int storeys = 1)
{
	Request request{product, (widthTiles - (storeys > 1 ? 2 : 1)) * storeys * (product == Product::Screw ? 40.0 : product == Product::Concrete ? 15.0 : product == Product::ReinforcedPlate ? 5.0 / 3.0 : product == Product::ModularFrame ? 2.0 / 3.0 : product == Product::SteelBeam ? 11.25 / 2.0 : 20.0), true};
	request.Style = style;
	request.Shape = shape;
	request.Storeys = storeys;
	const PlanResult result = MakePlan(request, catalog, owned);
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
}

int Count(const Plan& plan, Part part)
{
	return static_cast<int>(std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == part; }));
}

int RoofRiseOf(Part part)
{
	switch (part)
	{
	case Part::FlatRoof: return 0;
	case Part::GentleRoof: return 1;
	case Part::SlopedRoof: return 2;
	case Part::SteepRoof: return 4;
	default: return -1;
	}
}

struct WallShape
{
	double Height = 0.0;
	// 0 이면 네모, 1 이면 바깥에서 볼 때 오른쪽이 높고 -1 이면 왼쪽이 높다.
	int HighSide = 0;
};

std::optional<WallShape> WallShapeOf(Part part)
{
	switch (part)
	{
	case Part::Wall:
	case Part::WindowWall:
	case Part::WideBeltWall:
	case Part::BeltWall: return WallShape{4.0, 0};
	case Part::LowWall: return WallShape{1.0, 0};
	case Part::GentleTriangleHighLeft: return WallShape{1.0, -1};
	case Part::GentleTriangleHighRight: return WallShape{1.0, 1};
	case Part::TriangleHighLeft: return WallShape{2.0, -1};
	case Part::TriangleHighRight: return WallShape{2.0, 1};
	case Part::SteepTriangleHighLeft: return WallShape{4.0, -1};
	case Part::SteepTriangleHighRight: return WallShape{4.0, 1};
	default: return std::nullopt;
	}
}

double RoofHeightAt(const Placement& roof, double y)
{
	const double rise = RoofRiseOf(roof.Kind);
	const double across = (y - roof.Position.Y) / TileMeters * (roof.Facing == Direction::Right ? 1.0 : -1.0);
	CHECK(rise == 0.0 || roof.Facing == Direction::Right || roof.Facing == Direction::Left);
	return roof.Position.Z + across * rise;
}

using Span = std::pair<double, double>;

bool Fills(std::vector<Span> spans, double from, double to)
{
	std::sort(spans.begin(), spans.end());
	double at = from;
	for (const Span& span : spans)
	{
		if (!Near(span.first, at))
		{
			return false;
		}
		at = span.second;
	}
	return Near(at, to);
}

std::vector<Span> EndSpans(const Plan& plan, double x, double y)
{
	std::vector<Span> spans;
	for (const Placement& p : plan.Placements)
	{
		const auto wall = WallShapeOf(p.Kind);
		if (!wall || (p.Facing != Direction::Front && p.Facing != Direction::Back) || !Near(p.Position.X, x) || std::abs(p.Position.Y - y) >= TileMeters / 2)
		{
			continue;
		}
		double top = wall->Height;
		if (wall->HighSide != 0)
		{
			// 앞을 보는 벽을 밖에서 보면 왼쪽에 y 가 작은 쪽이 온다.
			const double right = (y - p.Position.Y) / TileMeters * (p.Facing == Direction::Front ? 1.0 : -1.0);
			top *= 0.5 + right * wall->HighSide;
		}
		spans.push_back({p.Position.Z, p.Position.Z + top});
	}
	return spans;
}

std::vector<Span> SideSpans(const Plan& plan, double x, double y, std::optional<Direction> facing)
{
	std::vector<Span> spans;
	for (const Placement& p : plan.Placements)
	{
		const auto wall = WallShapeOf(p.Kind);
		if (wall && (p.Facing == Direction::Left || p.Facing == Direction::Right) && Near(p.Position.X, x) && Near(p.Position.Y, y))
		{
			CHECK(wall->HighSide == 0);
			CHECK(!facing || p.Facing == *facing);
			spans.push_back({p.Position.Z, p.Position.Z + wall->Height});
		}
	}
	return spans;
}

void CheckClosed(const Plan& plan, bool parapet)
{
	const double depth = plan.DepthTiles * TileMeters;
	const double width = plan.WidthTiles * TileMeters;
	std::multimap<std::pair<double, double>, double> outside;
	const auto cross = [&](double x, double y) {
		const double center = (std::floor(y / TileMeters) + 0.5) * TileMeters;
		outside.insert({{x, center}, y - center});
	};
	for (const Connection& belt : plan.Connections)
	{
		if (belt.Kind == Part::Belt && !belt.From.Placement)
		{
			cross(0.0, belt.From.Position.Y);
		}
		if (belt.Kind == Part::Belt && !belt.To.Placement)
		{
			cross(depth, belt.To.Position.Y);
		}
	}
	const double extra = parapet ? 1.0 : 0.0;
	double highest = 0.0;
	for (int tileX = 0; tileX < plan.DepthTiles; ++tileX)
	{
		const double x = (tileX + 0.5) * TileMeters;
		std::vector<const Placement*> roofs;
		for (int tileY = 0; tileY < plan.WidthTiles; ++tileY)
		{
			const double y = (tileY + 0.5) * TileMeters;
			const Placement* roof = nullptr;
			for (const Placement& p : plan.Placements)
			{
				if (RoofRiseOf(p.Kind) >= 0 && Near(p.Position.X, x) && Near(p.Position.Y, y))
				{
					CHECK(roof == nullptr);
					roof = &p;
				}
			}
			CHECK(roof != nullptr);
			if (roof == nullptr)
			{
				return;
			}
			roofs.push_back(roof);
		}
		for (int edge = 0; edge <= plan.WidthTiles; ++edge)
		{
			const double y = edge * TileMeters;
			const auto left = edge > 0 ? std::optional<double>(RoofHeightAt(*roofs[static_cast<std::size_t>(edge - 1)], y)) : std::nullopt;
			const auto right = edge < plan.WidthTiles ? std::optional<double>(RoofHeightAt(*roofs[static_cast<std::size_t>(edge)], y)) : std::nullopt;
			highest = std::max({highest, left.value_or(0.0) + extra, right.value_or(0.0) + extra});
			if (!left)
			{
				CHECK(Fills(SideSpans(plan, x, y, Direction::Left), 0.0, *right + extra));
			}
			else if (!right)
			{
				CHECK(Fills(SideSpans(plan, x, y, Direction::Right), 0.0, *left + extra));
			}
			else
			{
				CHECK(Fills(SideSpans(plan, x, y, *left > *right ? Direction::Right : Direction::Left), std::min(*left, *right), std::max(*left, *right)));
			}
		}
		if (tileX != 0 && tileX != plan.DepthTiles - 1)
		{
			continue;
		}
		const double end = tileX == 0 ? 0.0 : depth;
		for (int tileY = 0; tileY < plan.WidthTiles; ++tileY)
		{
			const double center = (tileY + 0.5) * TileMeters;
			const bool isDoor = tileX == 0 && tileY == plan.WidthTiles - 1;
			for (const double offset : {-3.0, 0.0, 3.0})
			{
				CHECK(Fills(EndSpans(plan, end, center + offset), isDoor ? 8.0 : 0.0, RoofHeightAt(*roofs[static_cast<std::size_t>(tileY)], center + offset) + extra));
			}
			const auto holesOf = [&](Part kind) {
				return std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == kind && Near(p.Position.X, end) && Near(p.Position.Y, center) && Near(p.Position.Z, 0.0); });
			};
			const auto [first, last] = outside.equal_range({end, center});
			std::set<double> asides;
			for (auto at = first; at != last; ++at)
			{
				CHECK(Near(at->second, 0.0) || Near(std::abs(at->second), 2.0));
				CHECK(asides.insert(at->second).second);
			}
			const bool isWide = std::any_of(asides.begin(), asides.end(), [](double aside) { return !Near(aside, 0.0); });
			CHECK(holesOf(Part::BeltWall) == (!asides.empty() && !isWide ? 1 : 0));
			CHECK(holesOf(Part::WideBeltWall) == (isWide ? 1 : 0));
		}
	}
	CHECK(Near(plan.HeightMeters, highest));
	std::set<std::tuple<double, double, double>> floors;
	for (const Placement& p : plan.Placements)
	{
		CHECK(p.Kind != Part::Floor || floors.insert({p.Position.X, p.Position.Y, p.Position.Z}).second);
	}
	CHECK(floors.size() == static_cast<std::size_t>(plan.DepthTiles * plan.WidthTiles * plan.Storeys - 2 * (plan.Storeys - 1)));
	CHECK(Count(plan, Part::BeltWall) + Count(plan, Part::WideBeltWall) == static_cast<int>(std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return (p.Kind == Part::BeltWall || p.Kind == Part::WideBeltWall) && Near(p.Position.Z, 0.0); })));
	CHECK(width > 0.0);
}

// 처마 위 탑의 칸 경계마다 낮은 쪽 지붕부터 높은 쪽 난간까지 벽이 한 겹인지 본다.
void CheckCrown(const Plan& plan, const Crown& crown)
{
	const double eaves = EavesOf(plan);
	Plan above;
	std::map<std::pair<double, double>, std::vector<double>> roofs;
	int highest = 0;
	for (const Placement& p : plan.Placements)
	{
		if (WallShapeOf(p.Kind) && p.Position.Z >= eaves)
		{
			above.Placements.push_back(p);
		}
		if (RoofRiseOf(p.Kind) >= 0)
		{
			roofs[{p.Position.X, p.Position.Y}].push_back(p.Position.Z);
		}
	}
	const auto rowOf = [&](int x, int y) { return x < 0 || y < 0 || x >= plan.DepthTiles || y >= plan.WidthTiles ? -1 : crown.Rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)]; };
	std::size_t walls = 0;
	const auto edge = [&](int before, int after, double x, double y, bool isSide) {
		const double low = eaves + std::max(0, std::min(before, after)) * 4.0;
		const double high = eaves + std::max(before, after) * 4.0 + 1.0;
		const Direction facing = isSide ? (before > after ? Direction::Right : Direction::Left) : (before > after ? Direction::Back : Direction::Front);
		const std::vector<Span> spans = isSide ? SideSpans(above, x, y, facing) : EndSpans(above, x, y);
		walls += spans.size();
		CHECK(before == after ? spans.empty() : Fills(spans, low, high));
		CHECK(isSide || std::all_of(above.Placements.begin(), above.Placements.end(), [&](const Placement& p) {
			return (p.Facing != Direction::Front && p.Facing != Direction::Back) || !Near(p.Position.X, x) || !Near(p.Position.Y, y) || p.Facing == facing;
		}));
	};
	for (int x = 0; x <= plan.DepthTiles; ++x)
	{
		for (int y = 0; y <= plan.WidthTiles; ++y)
		{
			if (x < plan.DepthTiles)
			{
				edge(rowOf(x, y - 1), rowOf(x, y), (x + 0.5) * TileMeters, y * TileMeters, true);
			}
			if (y < plan.WidthTiles)
			{
				edge(rowOf(x - 1, y), rowOf(x, y), x * TileMeters, (y + 0.5) * TileMeters, false);
			}
			if (x < plan.DepthTiles && y < plan.WidthTiles)
			{
				const int row = rowOf(x, y);
				std::vector<double> expected{eaves};
				if (row > 0)
				{
					expected.push_back(eaves + row * 4.0);
				}
				std::vector<double> placed = roofs[{(x + 0.5) * TileMeters, (y + 0.5) * TileMeters}];
				std::sort(placed.begin(), placed.end());
				CHECK(placed == expected);
				highest = std::max(highest, row);
			}
		}
	}
	CHECK(walls == above.Placements.size());
	CHECK(Near(plan.HeightMeters, eaves + highest * 4.0 + 1.0));
}

void CheckShell(const Plan& plan, std::size_t shape)
{
	const ShapeDefinition& definition = Shapes()[shape];
	if (definition.CrownOf == nullptr)
	{
		CheckClosed(plan, definition.Parapet);
		return;
	}
	CheckCrown(plan, definition.CrownOf(plan.WidthTiles, plan.DepthTiles));
	Plan base = plan;
	const double eaves = EavesOf(plan);
	std::erase_if(base.Placements, [&](const Placement& p) { return (WallShapeOf(p.Kind) && p.Position.Z >= eaves) || (RoofRiseOf(p.Kind) >= 0 && p.Position.Z > eaves); });
	base.HeightMeters = eaves;
	CheckClosed(base, false);
}

const wchar_t* const Landmarks[] = {L"마천루", L"계단 피라미드", L"성채", L"쌍둥이 탑"};
}

TEST_CASE("TC#73 모든 스타일과 형태의 벽과 지붕에 틈과 겹침이 없다")
{
	const Catalog catalog = FullCatalog();
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int width = 2; width <= MaxLanes + 1; ++width)
			{
				for (const Product product : {Product::IronPlate, Product::Screw, Product::Concrete, Product::ReinforcedPlate, Product::ModularFrame, Product::SteelBeam})
				{
					if ((width - 1) % LanesPerLine(product) != 0)
					{
						continue;
					}
					const Plan plan = Make(style, shape, width, catalog, product);
					CHECK(plan.WidthTiles == width);
					CheckShell(plan, shape);
					CHECK(plan.Substituted.empty() && plan.Missing.empty());
				}
			}
		}
	}
}

TEST_CASE("TC#117 여러 층 건물의 바닥과 벽과 지붕에 틈과 겹침이 없다")
{
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int lanes = 1; lanes <= MaxLanes; ++lanes)
			{
				for (const Product product : {Product::IronPlate, Product::Concrete, Product::ReinforcedPlate, Product::ModularFrame, Product::SteelBeam})
				{
					if (lanes % LanesPerLine(product) != 0)
					{
						continue;
					}
					const double rise = LanesPerLine(product) > 1 && product != Product::SteelBeam ? 16.0 : 12.0;
					for (const int storeys : {2, 3})
					{
						const Plan plan = Make(style, shape, lanes + 2, FullCatalog(), product, Plenty(), storeys);
						CHECK(plan.WidthTiles == lanes + 2 && plan.Storeys == storeys);
						CheckShell(plan, shape);
						CHECK(plan.Substituted.empty() && plan.Missing.empty());
						const auto isWindowTop = [&](const Placement& p) {
							const double local = std::fmod(p.Position.Z, rise);
							const bool isTop = p.Position.Z >= (storeys - 1) * rise;
							return isTop ? Near(local, 8.0) : Near(local, rise - 4.0);
						};
						const double eaves = (storeys - 1) * rise + 12.0;
						for (const Placement& p : plan.Placements)
						{
							CHECK((p.Kind != Part::Wall && p.Kind != Part::WindowWall) || p.Position.Z >= eaves || (p.Kind == Part::WindowWall) == isWindowTop(p));
						}
						const Plan single = Make(style, shape, lanes + 2 <= MaxLanes + 1 ? lanes + 2 : MaxLanes + 1, FullCatalog(), Product::IronPlate);
						CHECK(lanes + 2 > MaxLanes + 1 || Shapes()[shape].CrownOf != nullptr || Near(plan.HeightMeters, single.HeightMeters + (storeys - 1) * rise));
					}
				}
			}
		}
	}
}

TEST_CASE("TC#74 형태마다 정해진 높이")
{
	const std::map<std::wstring, std::array<double, 3>> expected = {
		{L"박공", {14, 16, 20}}, {L"외지붕", {14, 17, 20}}, {L"톱니지붕", {16, 16, 16}}, {L"솟을지붕", {13, 18, 20}}, {L"평지붕", {13, 13, 13}},
		{L"나비지붕", {13, 14, 16}}, {L"둥근지붕", {16, 18, 19}}, {L"층진 지붕", {13, 21, 21}}};
	for (const auto& [name, heights] : expected)
	{
		const std::size_t shape = ShapeNamed(name.c_str());
		CHECK(Near(Make(0, shape, 2).HeightMeters, heights[0]));
		CHECK(Near(Make(0, shape, 5).HeightMeters, heights[1]));
		CHECK(Near(Make(0, shape, 8).HeightMeters, heights[2]));
	}
}

TEST_CASE("TC#75 고른 스타일의 부품과 재료를 쓰고 설비는 그대로다")
{
	const std::size_t steel = StyleNamed(L"강철");
	const std::size_t shape = ShapeNamed(L"솟을지붕");
	const Plan styled = Make(steel, shape, 5);
	const Plan plain = Make(0, ShapeNamed(L"박공"), 5);
	int walls = 0;
	for (const Placement& p : styled.Placements)
	{
		CHECK(p.Style == (Owns(steel, p.Kind) ? steel : 0));
		walls += p.Kind == Part::Wall ? 1 : 0;
	}
	CHECK(walls > 0 && Owns(steel, Part::Wall) && !Owns(steel, Part::Floor));

	std::vector<Placement> equipment[2];
	for (int i = 0; i < 2; ++i)
	{
		for (const Placement& p : (i == 0 ? styled : plain).Placements)
		{
			if (p.Kind < Part::Floor)
			{
				equipment[i].push_back(p);
			}
		}
	}
	CHECK(!equipment[0].empty() && equipment[0].size() == equipment[1].size());
	CHECK(std::equal(equipment[0].begin(), equipment[0].end(), equipment[1].begin(), equipment[1].end(), [](const Placement& a, const Placement& b) {
		return a.Kind == b.Kind && a.Facing == b.Facing && Near(a.Position.X, b.Position.X) && Near(a.Position.Y, b.Position.Y) && Near(a.Position.Z, b.Position.Z);
	}));

	int steelParts = 0;
	for (const Placement& p : styled.Placements)
	{
		steelParts += p.Style == steel && p.Kind != Part::WindowWall ? 1 : 0;
	}
	const auto missing = Shortage(TotalCost(styled, FullCatalog(), 0), {{Cement, 100000}, {Silica, 100000}});
	CHECK(missing.size() == 1 && missing[0].Item == Steel && missing[0].Amount == steelParts * 2);
}

TEST_CASE("TC#76 해제하지 않은 스타일 부품은 창고 부품으로 대신하고 알린다")
{
	const std::size_t steel = StyleNamed(L"강철");
	const std::size_t gable = ShapeNamed(L"박공");
	const Plan full = Make(steel, gable, 5);

	Catalog noWall = FullCatalog();
	noWall.Unlocked[SlotOf(steel, Part::Wall)] = false;
	const Plan replaced = Make(steel, gable, 5, noWall);
	CHECK(replaced.Substituted == std::vector<Part>{Part::Wall});
	CHECK(replaced.Missing.empty());
	CHECK(replaced.Placements.size() == full.Placements.size());
	for (const Placement& p : replaced.Placements)
	{
		CHECK(p.Style == (Owns(steel, p.Kind) && p.Kind != Part::Wall ? steel : 0));
	}

	Catalog noRoof = FullCatalog();
	noRoof.Unlocked[SlotOf(steel, Part::SlopedRoof)] = false;
	noRoof.Unlocked[SlotOf(0, Part::SlopedRoof)] = false;
	const Plan open = Make(steel, gable, 5, noRoof);
	CHECK(open.Missing == std::vector<Part>{Part::SlopedRoof});
	CHECK(open.Substituted.empty());
	CHECK(std::all_of(open.Placements.begin(), open.Placements.end(), [](const Placement& p) { return p.Position.Z < 12.0; }));
	CHECK(Near(open.HeightMeters, 12.0));

	Catalog noSteep = FullCatalog();
	noSteep.Unlocked[SlotOf(steel, Part::SteepRoof)] = false;
	noSteep.Unlocked[SlotOf(0, Part::SteepRoof)] = false;
	const Plan unaffected = Make(steel, gable, 5, noSteep);
	CHECK(unaffected.Missing.empty() && unaffected.Substituted.empty());
	const Plan sawtooth = Make(steel, ShapeNamed(L"톱니지붕"), 5, noSteep);
	CHECK(sawtooth.Missing == std::vector<Part>{Part::SteepRoof});

	Catalog noFlat = FullCatalog();
	noFlat.Unlocked[SlotOf(steel, Part::FlatRoof)] = false;
	noFlat.Unlocked[SlotOf(0, Part::FlatRoof)] = false;
	CHECK(Near(Make(steel, ShapeNamed(L"평지붕"), 5, noFlat).HeightMeters, 12.0));
	CHECK(Near(Make(steel, gable, 5, noFlat).HeightMeters, full.HeightMeters));
}

TEST_CASE("TC#77 창문 재료가 부족하면 벽으로 바꿔 풀릴 때만 바꾼다")
{
	const std::vector<ItemAmount> noSilica = {{Cement, 100000}, {Steel, 100000}};
	const std::size_t steel = StyleNamed(L"강철");
	const Plan walls = Make(steel, ShapeNamed(L"톱니지붕"), 5, FullCatalog(), Product::IronPlate, noSilica);
	CHECK(walls.WindowsReplaced);
	CHECK(Count(walls, Part::WindowWall) == 0);
	CHECK(std::all_of(walls.Placements.begin(), walls.Placements.end(), [&](const Placement& p) { return p.Kind != Part::Wall || p.Style == steel; }));
	CheckClosed(walls, false);

	const Plan glass = Make(StyleNamed(L"유리"), ShapeNamed(L"톱니지붕"), 5, FullCatalog(), Product::IronPlate, noSilica);
	CHECK(!glass.WindowsReplaced);
	CHECK(Count(glass, Part::WindowWall) > 0);
	const auto missing = Shortage(TotalCost(glass, FullCatalog(), 0), noSilica);
	CHECK(missing.size() == 1 && missing[0].Item == Silica);
}

TEST_CASE("TC#78 등록된 정의가 규칙을 지킨다")
{
	std::set<std::wstring> names;
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		const StyleDefinition& definition = Styles()[style];
		CHECK(!std::wstring(definition.Name).empty() && names.insert(definition.Name).second);
		std::set<Part> kinds;
		for (const StylePart& part : definition.Parts)
		{
			CHECK(part.Kind >= Part::Floor && part.Kind < Part::Count);
			CHECK(kinds.insert(part.Kind).second);
			CHECK(std::wstring(part.Recipe).find(L"/Recipe_") != std::wstring::npos);
		}
		CHECK(style != 0 || kinds.size() == PartCount - static_cast<std::size_t>(Part::Floor));
	}
	CHECK(names.size() == 5);

	names.clear();
	for (const ShapeDefinition& shape : Shapes())
	{
		CHECK(!std::wstring(shape.Name).empty() && names.insert(shape.Name).second);
		for (int width = 2; width <= MaxLanes + 2; ++width)
		{
			const std::vector<RoofColumn> columns = shape.Columns(width);
			CHECK(columns.size() == static_cast<std::size_t>(width));
			for (const RoofColumn& column : columns)
			{
				const int rise = std::abs(column.Right - column.Left);
				CHECK(column.Left >= 0 && column.Right >= 0);
				CHECK(rise == 0 || rise == 1 || rise == 2 || rise == 4);
			}
		}
	}
	CHECK(names.size() == 13);
}

TEST_CASE("TC#133 외지붕과 톱니지붕이 아닌 형태는 좌우가 같다")
{
	for (const wchar_t* name : {L"박공", L"솟을지붕", L"평지붕", L"나비지붕", L"둥근지붕", L"층진 지붕"})
	{
		const std::size_t shape = ShapeNamed(name);
		if (shape >= Shapes().size())
		{
			continue;
		}
		const bool isButterfly = std::wstring(name) == L"나비지붕";
		const bool isTerraced = std::wstring(name) == L"층진 지붕";
		for (int width = 2; width <= MaxLanes + 2; ++width)
		{
			const std::vector<RoofColumn> columns = Shapes()[shape].Columns(width);
			for (std::size_t tile = 0; tile < columns.size(); ++tile)
			{
				const RoofColumn& mirrored = columns[columns.size() - 1 - tile];
				CHECK(columns[tile].Left == mirrored.Right && columns[tile].Right == mirrored.Left);
				if (tile * 2 + 1 < columns.size())
				{
					CHECK(isButterfly ? columns[tile].Left > columns[tile].Right : columns[tile].Left <= columns[tile].Right);
				}
				if (isTerraced && tile > 0)
				{
					const int step = std::abs(columns[tile].Left - columns[tile - 1].Right);
					CHECK(step == 0 || step == 4);
				}
			}
			const RoofColumn& middle = columns[columns.size() / 2];
			CHECK(isButterfly ? middle.Left == 0 : columns.front().Left == 0);
		}
	}
}

TEST_CASE("TC#153 랜드마크형의 탑은 좌우와 앞뒤가 같고 두 단 이상 솟는다")
{
	for (const wchar_t* name : Landmarks)
	{
		const std::size_t shape = ShapeNamed(name);
		if (shape >= Shapes().size() || Shapes()[shape].CrownOf == nullptr)
		{
			CHECK(false);
			continue;
		}
		for (int width = 2; width <= MaxLanes + 2; ++width)
		{
			for (int depth = 4; depth <= 14; ++depth)
			{
				const Crown crown = Shapes()[shape].CrownOf(width, depth);
				CHECK(crown.Rows.size() == static_cast<std::size_t>(width));
				int highest = 0;
				for (std::size_t y = 0; y < crown.Rows.size(); ++y)
				{
					CHECK(crown.Rows[y].size() == static_cast<std::size_t>(depth));
					std::vector<int> turned = crown.Rows[y];
					std::reverse(turned.begin(), turned.end());
					CHECK(turned == crown.Rows[y]);
					CHECK(crown.Rows[y] == crown.Rows[crown.Rows.size() - 1 - y]);
					highest = std::max(highest, *std::max_element(turned.begin(), turned.end()));
				}
				CHECK(highest >= 2);
				CHECK(crown.Spires.empty() == (std::wstring(name) == L"계단 피라미드"));
				for (const SpireSpot& spire : crown.Spires)
				{
					CHECK(spire.Row == highest);
					for (const double asideX : {-0.125, 0.125})
					{
						for (const double asideY : {-0.125, 0.125})
						{
							const auto x = static_cast<std::size_t>(spire.X + asideX);
							const auto y = static_cast<std::size_t>(spire.Y + asideY);
							CHECK(y < crown.Rows.size() && x < crown.Rows[y].size() && crown.Rows[y][x] == spire.Row);
						}
					}
				}
			}
		}
	}
}

TEST_CASE("TC#467 혼합 스타일은 콘크리트 벽, 유리 창, 강철 지붕을 쓴다")
{
	const std::size_t mixed = StyleNamed(L"혼합");
	CHECK(mixed == 4);
	if (mixed >= Styles().size())
	{
		return;
	}
	const auto recipe = [](std::size_t style, Part kind) -> std::wstring {
		const auto& parts = Styles()[style].Parts;
		const auto found = std::find_if(parts.begin(), parts.end(), [&](const StylePart& part) { return part.Kind == kind; });
		return found != parts.end() ? found->Recipe : L"";
	};
	const auto same = [&](const wchar_t* from, std::initializer_list<Part> kinds) {
		for (const Part kind : kinds)
		{
			CHECK(!recipe(mixed, kind).empty() && recipe(mixed, kind) == recipe(StyleNamed(from), kind));
		}
	};
	same(L"콘크리트", {Part::Wall, Part::BeltWall, Part::WideBeltWall, Part::LowWall, Part::GentleTriangleHighLeft, Part::GentleTriangleHighRight, Part::TriangleHighLeft, Part::TriangleHighRight, Part::SteepTriangleHighLeft, Part::SteepTriangleHighRight});
	same(L"유리", {Part::WindowWall, Part::Canopy});
	same(L"강철", {Part::FlatRoof, Part::GentleRoof, Part::SlopedRoof, Part::SteepRoof, Part::Pier, Part::Spire, Part::Brace});
}

TEST_CASE("TC#468 층계탑은 세 덩어리가 한쪽 구석으로 물러나며 오른다")
{
	const std::size_t shape = ShapeNamed(L"층계탑");
	CHECK(shape == 12);
	if (shape >= Shapes().size() || Shapes()[shape].CrownOf == nullptr)
	{
		CHECK(false);
		return;
	}
	const std::set<int> tiers = {4, 8, 12};
	for (int width = 2; width <= MaxLanes + 2; ++width)
	{
		for (int depth = 4; depth <= 14; ++depth)
		{
			const Crown crown = Shapes()[shape].CrownOf(width, depth);
			CHECK(crown.Rows.size() == static_cast<std::size_t>(width));
			std::set<int> heights;
			std::set<int> tallSide;
			for (std::size_t y = 0; y < crown.Rows.size(); ++y)
			{
				CHECK(crown.Rows[y].size() == static_cast<std::size_t>(depth));
				tallSide.insert(crown.Rows[y].back());
				for (std::size_t x = 0; x < crown.Rows[y].size(); ++x)
				{
					heights.insert(crown.Rows[y][x]);
					CHECK(x == 0 || crown.Rows[y][x] >= crown.Rows[y][x - 1]);
					CHECK(y == 0 || crown.Rows[y][x] >= crown.Rows[y - 1][x]);
				}
			}
			CHECK(heights == tiers);
			CHECK(crown.Rows.front().front() == 4 && crown.Rows.back().back() == 12);
			CHECK(width < 3 || tallSide == tiers);
			CHECK(crown.Spires.size() == 1);
			const SpireSpot& spire = crown.Spires.front();
			CHECK(spire.Row == 12);
			for (const double aside : {-0.125, 0.125})
			{
				CHECK(crown.Rows[static_cast<std::size_t>(spire.Y + aside)][static_cast<std::size_t>(spire.X + aside)] == 12);
			}
		}
	}
}

TEST_CASE("TC#154 랜드마크형의 설비와 처마 아래는 평지붕 공장과 같다")
{
	const std::size_t flat = ShapeNamed(L"평지붕");
	for (const wchar_t* name : Landmarks)
	{
		const std::size_t shape = ShapeNamed(name);
		if (shape >= Shapes().size())
		{
			continue;
		}
		for (const int storeys : {1, 3})
		{
			const Plan plan = Make(0, shape, 5, FullCatalog(), Product::IronPlate, Plenty(), storeys);
			const Plan plain = Make(0, flat, 5, FullCatalog(), Product::IronPlate, Plenty(), storeys);
			const auto below = [](const Plan& from) {
				std::multiset<std::tuple<Part, double, double, double, Direction>> parts;
				for (const Placement& p : from.Placements)
				{
					if (p.Position.Z < EavesOf(from) || (p.Kind == Part::FlatRoof && Near(p.Position.Z, EavesOf(from))))
					{
						parts.insert({p.Kind, p.Position.X, p.Position.Y, p.Position.Z, p.Facing});
					}
				}
				return parts;
			};
			CHECK(below(plan) == below(plain));
			CHECK(plan.Connections.size() == plain.Connections.size());
			CHECK(Near(plan.MaxPerMinute, plain.MaxPerMinute) && Near(plan.MaxMegawatts, plain.MaxMegawatts));
		}
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
