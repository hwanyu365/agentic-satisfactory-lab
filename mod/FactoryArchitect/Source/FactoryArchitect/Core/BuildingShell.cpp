#include "BuildingShell.h"

#include <algorithm>
#include <cstdlib>

namespace FactoryArchitect
{
namespace
{
constexpr double LowWallMeters = 1.0;

int RiseOf(const RoofColumn& column) { return column.Right - column.Left; }

Part RoofFor(const RoofColumn& column)
{
	switch (std::abs(RiseOf(column)))
	{
	case 0: return Part::FlatRoof;
	case 1: return Part::GentleRoof;
	case 2: return Part::SlopedRoof;
	default: return Part::SteepRoof;
	}
}

Part TriangleFor(const RoofColumn& column, bool isHighRight)
{
	switch (std::abs(RiseOf(column)))
	{
	case 1: return isHighRight ? Part::GentleTriangleHighRight : Part::GentleTriangleHighLeft;
	case 2: return isHighRight ? Part::TriangleHighRight : Part::TriangleHighLeft;
	default: return isHighRight ? Part::SteepTriangleHighRight : Part::SteepTriangleHighLeft;
	}
}
}

Shell::Shell(Plan& plan, const Catalog& catalog, std::size_t style, std::size_t shape, double eaves) : mPlan(plan), mCatalog(catalog), mStyle(style), mShape(Shapes()[shape]), mColumns(mShape.Columns(plan.WidthTiles)), mEaves(eaves) {}

std::optional<std::size_t> Shell::StyleFor(Part part) const { return UsableStyle(mCatalog, mStyle, part); }

bool Shell::Use(Part part)
{
	const std::optional<std::size_t> style = StyleFor(part);
	std::vector<Part>* noted = !style ? &mPlan.Missing : OwnsPart(mStyle, part) && *style != mStyle ? &mPlan.Substituted : nullptr;
	if (noted != nullptr && std::find(noted->begin(), noted->end(), part) == noted->end())
	{
		noted->push_back(part);
	}
	return style.has_value();
}

void Shell::Place(Part kind, const Vector& position, Direction facing) { mPlan.Placements.push_back({kind, position, facing, std::nullopt, *StyleFor(kind)}); }

bool Shell::AddWalls(bool withWindows, std::int32_t rowsPerStorey, const WallChoice& wallAt)
{
	if (!Use(Part::Wall))
	{
		return false;
	}
	mWindow = withWindows && Use(Part::WindowWall) ? Part::WindowWall : Part::Wall;
	mPlan.HasWalls = true;
	const double depth = mPlan.DepthTiles * TileMeters;
	const double width = mPlan.WidthTiles * TileMeters;
	const std::int32_t rows = static_cast<std::int32_t>(mEaves / WallMeters);
	for (std::int32_t row = 0; row < rows; ++row)
	{
		const double z = row * WallMeters;
		const bool isUnderCeiling = row == rows - 1 || (row + 1) % rowsPerStorey == 0;
		const Part usual = isUnderCeiling ? mWindow : Part::Wall;
		const auto add = [&](Direction facing, std::int32_t tile, const Vector& position) {
			if (const std::optional<Part> kind = wallAt(facing, tile, row, usual); kind && (*kind == usual || Use(*kind)))
			{
				Place(*kind, position, facing);
			}
		};
		for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
		{
			add(Direction::Left, x, {CenterY(x), 0.0, z});
			add(Direction::Right, x, {CenterY(x), width, z});
		}
		for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
		{
			add(Direction::Front, y, {0.0, CenterY(y), z});
			add(Direction::Back, y, {depth, CenterY(y), z});
		}
	}
	return true;
}

void Shell::AddRoof()
{
	if (!UseRoof())
	{
		return;
	}
	mPlan.HasRoof = std::all_of(mColumns.begin(), mColumns.end(), [this](const RoofColumn& column) { return StyleFor(RoofFor(column)).has_value(); });
	AddCover();
	AddRaisedSides();
	if (UseGable())
	{
		AddGable(0.0, Direction::Front);
		AddGable(mPlan.DepthTiles * TileMeters, Direction::Back);
	}
	if (mShape.CrownOf != nullptr)
	{
		AddCrown(mShape.CrownOf(mPlan.WidthTiles, mPlan.DepthTiles), Use(Part::LowWall));
	}
	else if (mShape.Parapet && Use(Part::LowWall))
	{
		AddParapet();
	}
}

bool Shell::UseRoof()
{
	const bool isFlat = std::all_of(mColumns.begin(), mColumns.end(), [](const RoofColumn& c) { return RiseOf(c) == 0; });
	bool canUse = true;
	for (const RoofColumn& column : mColumns)
	{
		const bool canUseThis = Use(RoofFor(column));
		canUse = canUse && (canUseThis || (RiseOf(column) == 0 && !isFlat));
	}
	return canUse;
}

bool Shell::UseGable()
{
	bool canUse = true;
	for (const RoofColumn& column : mColumns)
	{
		if (std::min(column.Left, column.Right) % static_cast<int>(WallMeters) != 0)
		{
			canUse = Use(Part::LowWall) && canUse;
		}
		if (RiseOf(column) != 0)
		{
			canUse = Use(TriangleFor(column, false)) && canUse;
			canUse = Use(TriangleFor(column, true)) && canUse;
		}
	}
	return canUse;
}

void Shell::AddCover()
{
	for (std::size_t y = 0; y < mColumns.size(); ++y)
	{
		const RoofColumn& column = mColumns[y];
		mPlan.HeightMeters = std::max(mPlan.HeightMeters, mEaves + std::max(column.Left, column.Right));
		const Part kind = RoofFor(column);
		if (!StyleFor(kind))
		{
			continue;
		}
		const double middle = mEaves + (column.Left + column.Right) / 2.0;
		for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
		{
			if (IsOpen(x, static_cast<std::int32_t>(y)))
			{
				continue;
			}
			Place(kind, {CenterY(x), CenterY(static_cast<std::int32_t>(y)), middle}, RiseOf(column) >= 0 ? Direction::Right : Direction::Left);
		}
	}
}

bool Shell::IsOpen(std::int32_t x, std::int32_t y) const
{
	return std::any_of(mPlan.Openings.begin(), mPlan.Openings.end(), [&](const RoofOpening& opening) { return opening.X == x && opening.Y == y; });
}

void Shell::AddRaisedSides()
{
	for (std::size_t edge = 0; edge <= mColumns.size(); ++edge)
	{
		const int left = edge > 0 ? mColumns[edge - 1].Right : 0;
		const int right = edge < mColumns.size() ? mColumns[edge].Left : 0;
		for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
		{
			Fill({CenterY(x), static_cast<double>(edge) * TileMeters, mEaves}, std::min(left, right), std::max(left, right), left > right ? Direction::Right : Direction::Left, mWindow);
		}
	}
}

void Shell::Fill(const Vector& base, int from, int to, Direction facing, Part tall)
{
	double z = from;
	for (; z + WallMeters <= to; z += WallMeters)
	{
		Place(tall, {base.X, base.Y, base.Z + z}, facing);
	}
	for (; z + LowWallMeters <= to; z += LowWallMeters)
	{
		if (Use(Part::LowWall))
		{
			Place(Part::LowWall, {base.X, base.Y, base.Z + z}, facing);
		}
	}
}

void Shell::AddGable(double x, Direction facing)
{
	for (std::size_t y = 0; y < mColumns.size(); ++y)
	{
		const RoofColumn& column = mColumns[y];
		const int low = std::min(column.Left, column.Right);
		const Vector base{x, CenterY(static_cast<std::int32_t>(y)), mEaves};
		Fill(base, 0, low, facing, Part::Wall);
		if (RiseOf(column) != 0)
		{
			Place(TriangleFor(column, (RiseOf(column) > 0) == (facing == Direction::Front)), {base.X, base.Y, base.Z + low}, facing);
		}
	}
}

void Shell::AddCrown(const Crown& crown, bool hasParapet)
{
	// 부지 밖은 난간도 없는 바닥이다.
	const auto rowOf = [&](std::int32_t x, std::int32_t y) { return x < 0 || y < 0 || x >= mPlan.DepthTiles || y >= mPlan.WidthTiles ? -1 : IsOpen(x, y) ? 0 : crown.Rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)]; };
	const auto addEdge = [&](int before, int after, const Vector& base, Direction towardAfter, Direction towardBefore) {
		if (before == after)
		{
			return;
		}
		const Direction facing = before > after ? towardAfter : towardBefore;
		const int high = std::max(before, after);
		for (int row = std::max(0, std::min(before, after)); row < high; ++row)
		{
			Place(row % 2 == 0 ? mWindow : Part::Wall, {base.X, base.Y, base.Z + row * WallMeters}, facing);
		}
		if (hasParapet)
		{
			Place(Part::LowWall, {base.X, base.Y, base.Z + high * WallMeters}, facing);
		}
	};
	int highest = 0;
	for (std::int32_t x = 0; x <= mPlan.DepthTiles; ++x)
	{
		for (std::int32_t y = 0; y <= mPlan.WidthTiles; ++y)
		{
			if (x < mPlan.DepthTiles)
			{
				addEdge(rowOf(x, y - 1), rowOf(x, y), {CenterY(x), y * TileMeters, mEaves}, Direction::Right, Direction::Left);
			}
			if (y < mPlan.WidthTiles)
			{
				addEdge(rowOf(x - 1, y), rowOf(x, y), {x * TileMeters, CenterY(y), mEaves}, Direction::Back, Direction::Front);
			}
			if (const int row = rowOf(x, y); row > 0)
			{
				Place(Part::FlatRoof, {CenterY(x), CenterY(y), mEaves + row * WallMeters}, Direction::Right);
				highest = std::max(highest, row);
			}
		}
	}
	mPlan.HeightMeters = mEaves + highest * WallMeters + (hasParapet ? LowWallMeters : 0.0);
}

void Shell::AddParapet()
{
	mPlan.HeightMeters += LowWallMeters;
	const double depth = mPlan.DepthTiles * TileMeters;
	const double width = mPlan.WidthTiles * TileMeters;
	for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
	{
		Place(Part::LowWall, {CenterY(x), 0.0, mEaves + mColumns.front().Left}, Direction::Left);
		Place(Part::LowWall, {CenterY(x), width, mEaves + mColumns.back().Right}, Direction::Right);
	}
	for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
	{
		const double z = mEaves + mColumns[static_cast<std::size_t>(y)].Left;
		Place(Part::LowWall, {0.0, CenterY(y), z}, Direction::Front);
		Place(Part::LowWall, {depth, CenterY(y), z}, Direction::Back);
	}
}
}
