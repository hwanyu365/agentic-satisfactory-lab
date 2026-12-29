#pragma once

#include "RoadPlan.h"

namespace FactoryArchitect
{
// 굽이 사이의 곧은 구간. 구간의 시작에서 along, 가운데에서 오른쪽으로 across, 바닥에서 up 만큼 떨어진 자리를 낸다. 단위는 m.
struct WayRun
{
	const RoadLayout* Layout = nullptr;
	std::size_t First = 0;
	std::int32_t Tiles = 0;
	// 시작이나 끝이 구조물이 선 굽이에 닿는다.
	bool JoinsBefore = false;
	bool JoinsAfter = false;

	double Meters() const { return Tiles * TileMeters; }
	double Half() const;
	Direction Travel() const;
	double LevelAt(double along) const;
	Vector At(double along, double across, double up) const;
};

struct WayFrame
{
	std::vector<Placement> Placements;
	std::vector<BeamLine> Beams;
	// Placements 의 번호를 전력선으로 잇는 순서.
	std::vector<std::pair<std::size_t, std::size_t>> Wires;
};

// 두 곧은 구간 사이의 정사각형. 바깥쪽 모서리는 들어온 방향으로 멀고 나가는 방향의 반대쪽이다.
struct WayTurn
{
	Vector Center;
	double Half = 0.0;
	Direction In = Direction::Back;
	Direction Out = Direction::Right;

	Vector At(double ahead, double aside, double up) const;
};

struct WayDesign
{
	const wchar_t* Name;
	const wchar_t* Detail;
	// 비우는 자리를 포함해 바닥에서 잰 높이.
	double Height = 0.0;
	std::int32_t MinTiles = 1;
	void (*Raise)(const WayRun& run, WayFrame& frame) = nullptr;
	void (*Turn)(const WayTurn& turn, WayFrame& frame) = nullptr;
};

// 저장한 번호가 뜻을 유지하도록 끝에만 더한다.
const std::vector<WayDesign>& WayDesigns();

std::vector<WayRun> RunsOf(const RoadLayout& layout);

std::optional<WayTurn> BendOf(const RoadLayout& layout);

// 해제하지 않은 부품은 보지 않는다. 화면의 그림도 이 값으로 그린다.
WayFrame FrameOf(const RoadLayout& layout, std::size_t design);

void AddDesign(Plan& plan, const RoadLayout& layout, std::size_t design, const Catalog& catalog);
}
