#pragma once

#include "RoadPlan.h"

namespace FactoryArchitect
{
// 거더가 바닥 밑면에서 내려온 깊이.
constexpr double GirderMeters = 1.0;

// 굽이를 대신하는 90도 호. 조각 First 부터 End 앞까지를 덮는다.
struct DeckArc
{
	std::size_t First = 0;
	std::size_t End = 0;
	Vector Pivot;
	double Radius = 0.0;
	Direction In = Direction::Back;
	// 오른쪽으로 굽으면 1, 왼쪽이면 -1.
	double Sign = 1.0;
	// 호를 나눈 수.
	std::int32_t Pieces = 0;

	// turned 는 호의 시작에서 돈 각도(도), across 는 길의 가운데에서 오른쪽으로 떨어진 거리.
	Vector At(double turned, double across) const;
};

// 길을 따라가는 꺾은선의 한 점. 오른쪽으로 a 떨어진 줄은 At + Right * a 를 지난다.
struct DeckPoint
{
	Vector At;
	Vector Right;
	// 이 점에서 끝나는 토막이 떠 있다.
	bool Raised = false;
};

// 앞뒤에 자리가 있으면 굽이를 호로 바꾸고 참을 낸다. Levels 를 정하기 전에 부른다.
bool RoundCorner(RoadLayout& layout);

bool HasBend(const RoadLayout& layout);

std::optional<DeckArc> ArcOf(const RoadLayout& layout);

// 호가 걸치지만 조각에는 없는 안쪽 모서리의 칸.
std::optional<RoadSlice> InnerCorner(const RoadLayout& layout);

std::vector<DeckPoint> DeckLine(const RoadLayout& layout);

std::vector<Placement> PaveArc(const RoadLayout& layout, Part floor);

std::vector<Placement> ArcBarriers(const RoadLayout& layout);

// 차선, 테두리, 거더. 해제하지 않은 부품은 보지 않는다.
std::vector<BeamLine> DeckBeams(const RoadLayout& layout);

void AddDeck(Plan& plan, const RoadLayout& layout, const Catalog& catalog);

// 선로마다 양옆에 돋운 노반, 길 가장자리의 턱, 거더. offsets 는 길의 가운데에서 선로까지의 거리다.
std::vector<BeamLine> TrackBedBeams(const RoadLayout& layout, const std::vector<double>& offsets);

void AddTrackBed(Plan& plan, const RoadLayout& layout, const std::vector<double>& offsets, const Catalog& catalog);
}
