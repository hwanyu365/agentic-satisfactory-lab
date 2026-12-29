#include "Facade.h"

#include <algorithm>

namespace FactoryArchitect
{
namespace
{
constexpr double BeamHalf = 0.5;
constexpr double SheetOut = WallHalf + BeamHalf;
constexpr double LegOut = 2.25;
constexpr double EavesOut = SheetOut + 2.0 * BeamHalf;
constexpr double BracketDrop = 3.5;

struct Side
{
	const Plan& Whole;
	std::vector<BeamLine>& Beams;
	bool IsRight = false;
	double Top = 0.0;
	double Foot = GroundFoot;

	Vector At(double along, double out, double z) const { return {along, IsRight ? Whole.WidthTiles * TileMeters + out : -out, z}; }
	void Add(const Vector& from, const Vector& to) const { Beams.push_back({Part::Brace, from, to}); }
	double Joint(std::int32_t joint) const { return std::clamp(joint * TileMeters, BeamHalf, Whole.DepthTiles * TileMeters - BeamHalf); }

	void AddPosts() const
	{
		for (std::int32_t joint = 0; joint <= Whole.DepthTiles; ++joint)
		{
			Add(At(Joint(joint), SheetOut, Foot), At(Joint(joint), SheetOut, Top));
		}
	}

	// 세로 빔과 겹치지 않게 그 사이만 잇는다.
	void AddRail(double top) const
	{
		for (std::int32_t tile = 0; tile < Whole.DepthTiles; ++tile)
		{
			Add(At(Joint(tile) + BeamHalf, SheetOut, top - BeamHalf), At(Joint(tile + 1) - BeamHalf, SheetOut, top - BeamHalf));
		}
	}

	// 창문 줄의 윗변을 아래부터. 마지막은 옆벽의 꼭대기다.
	std::vector<double> Heads() const
	{
		std::vector<double> heads;
		for (std::int32_t storey = 1; storey < Whole.Storeys; ++storey)
		{
			heads.push_back(storey * Whole.StoreyMeters);
		}
		const double floor = (Whole.Storeys - 1) * Whole.StoreyMeters;
		const std::size_t below = heads.size();
		for (double head = EavesOf(Whole); head > floor; head -= WindowStepMeters(Whole.TopMeters))
		{
			heads.insert(heads.begin() + static_cast<std::ptrdiff_t>(below), head);
		}
		std::erase_if(heads, [this](double head) { return head <= Foot; });
		return heads;
	}
};

void RaiseFrame(const Side& side)
{
	side.AddPosts();
	for (const double head : side.Heads())
	{
		side.AddRail(head);
		side.AddRail(head - WallMeters + BeamHalf);
	}
	if (side.Top > side.Heads().back())
	{
		side.AddRail(side.Top);
	}
}

void RaiseButtress(const Side& side)
{
	const bool isGrounded = side.Foot < 0.0;
	const double knee = (std::max(0.0, side.Foot) + side.Top) / 2.0;
	for (std::int32_t joint = 0; joint <= side.Whole.DepthTiles; ++joint)
	{
		const double along = side.Joint(joint);
		side.Add(isGrounded ? side.At(along, LegOut, side.Foot) : side.At(along, SheetOut, side.Foot + BeamHalf), side.At(along, LegOut, knee));
		side.Add(side.At(along, LegOut, knee), side.At(along, SheetOut, side.Top - BeamHalf));
		side.Add(side.At(along, WallHalf, knee), side.At(along, LegOut - BeamHalf, knee));
		if (isGrounded)
		{
			side.Add(side.At(along, WallHalf, side.Foot + BeamHalf), side.At(along, LegOut - BeamHalf, side.Foot + BeamHalf));
		}
	}
}

void RaiseBraces(const Side& side)
{
	side.AddPosts();
	std::vector<double> heads = side.Heads();
	heads.back() = side.Top;
	double floor = std::max(0.0, side.Foot + BeamHalf);
	for (const double head : heads)
	{
		side.AddRail(head);
		for (std::int32_t tile = 0; tile < side.Whole.DepthTiles; ++tile)
		{
			const double left = side.Joint(tile) + BeamHalf;
			const double right = side.Joint(tile + 1) - BeamHalf;
			const bool isRising = tile % 2 == 0;
			side.Add(side.At(isRising ? left : right, SheetOut, floor), side.At(isRising ? right : left, SheetOut, head - 2.0 * BeamHalf));
		}
		floor = head;
	}
}

void RaiseEaves(const Side& side)
{
	side.AddPosts();
	side.AddRail(side.Top);
	const double z = side.Top - BeamHalf;
	side.Add(side.At(0.0, EavesOut, z), side.At(side.Whole.DepthTiles * TileMeters, EavesOut, z));
	for (std::int32_t joint = 0; joint <= side.Whole.DepthTiles; ++joint)
	{
		side.Add(side.At(side.Joint(joint), SheetOut, side.Top - BracketDrop), side.At(side.Joint(joint), EavesOut, z - BeamHalf));
	}
}

template <void (*Raise)(const Side&)>
std::vector<BeamLine> OnBothSides(const Plan& plan, const std::vector<RoofColumn>& columns, double foot)
{
	std::vector<BeamLine> beams;
	for (const bool isRight : {false, true})
	{
		Raise({plan, beams, isRight, SideMeters(columns, isRight, EavesOf(plan)), foot});
	}
	return beams;
}
}

double SideMeters(const std::vector<RoofColumn>& columns, bool isRight, double eaves) { return eaves + (isRight ? columns.back().Right : columns.front().Left); }

const std::vector<FacadeDefinition>& Facades()
{
	static const std::vector<FacadeDefinition> facades = {
		{L"기본"},
		{L"골조", SheetOut + BeamHalf, OnBothSides<RaiseFrame>},
		{L"버팀대", LegOut + BeamHalf, OnBothSides<RaiseButtress>},
		{L"사선", SheetOut + BeamHalf, OnBothSides<RaiseBraces>},
		{L"처마", EavesOut + BeamHalf, OnBothSides<RaiseEaves>, true},
	};
	return facades;
}
}
