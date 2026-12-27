#pragma once

#include "FactoryPlan.h"

#include <functional>

namespace FactoryArchitect
{
constexpr double CenterY(std::int32_t tile) { return (tile + 0.5) * TileMeters; }

// 벽 한 칸에 놓을 부품. 비우려면 값을 주지 않는다. usual 은 그 단의 보통 벽이나 창이다.
using WallChoice = std::function<std::optional<Part>(Direction facing, std::int32_t tile, std::int32_t row, Part usual)>;

// 칸 수가 정해진 Plan 에 벽과 지붕을 더한다. 대신하거나 빠진 부품은 Plan 에 적는다.
class Shell
{
public:
	Shell(Plan& plan, const Catalog& catalog, std::size_t style, std::size_t shape, double eaves);

	bool Use(Part part);
	void Place(Part kind, const Vector& position, Direction facing = Direction::Back);
	// 벽을 해제하지 않았으면 거짓이고, 지붕도 놓을 수 없다.
	bool AddWalls(bool withWindows, std::int32_t rowsPerStorey, const WallChoice& wallAt);
	void AddRoof();

private:
	std::optional<std::size_t> StyleFor(Part part) const;
	bool UseRoof();
	bool UseGable();
	void AddCover();
	bool IsOpen(std::int32_t x, std::int32_t y) const;
	void AddRaisedSides();
	void Fill(const Vector& base, int from, int to, Direction facing, Part tall);
	void AddGable(double x, Direction facing);
	void AddCrown(const Crown& crown, bool hasParapet);
	void AddParapet();

	Plan& mPlan;
	const Catalog& mCatalog;
	const std::size_t mStyle;
	const ShapeDefinition& mShape;
	const std::vector<RoofColumn> mColumns;
	const double mEaves;
	Part mWindow = Part::Wall;
};
}
