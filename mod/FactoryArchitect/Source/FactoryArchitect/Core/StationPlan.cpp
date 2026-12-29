#include "StationPlan.h"

#include "BuildingShell.h"
#include "Facade.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace FactoryArchitect
{
namespace
{
constexpr std::int32_t StationWidth = 5;
constexpr std::int32_t HallWidth = 6;
constexpr std::int32_t YardDepth = 4;
// 디자인된 도로의 가로등 간격과 같아야 드나드는 두 자리가 함께 비켜 간다.
constexpr std::int32_t StopPitch = 4;
constexpr double TruckLane = 12.0;
constexpr double FirstStop = 21.4;
constexpr std::int32_t StationHallRows = 6;
constexpr std::int32_t YardHallRows = 4;
constexpr std::int32_t ArcadeRows = static_cast<std::int32_t>(ArcadeMeters / WallMeters);
constexpr std::int32_t HallWindowRows = 2;

// 칸 수가 정해진 건물의 벽과 지붕. x 가 용마루를 따라간다.
Plan MakeHall(const HallRequest& request, std::int32_t length, std::int32_t across, std::int32_t rows, bool openEnds, const Catalog& catalog)
{
	Plan hall;
	hall.DepthTiles = length;
	hall.WidthTiles = across;
	hall.HeightMeters = rows * WallMeters;
	Shell shell(hall, catalog, request.Style, request.Shape, hall.HeightMeters);
	const auto wallAt = [&](Direction facing, std::int32_t, std::int32_t row, Part usual) -> std::optional<Part> {
		const bool isEnd = facing == Direction::Front || facing == Direction::Back;
		return request.Open || (isEnd ? openEnds : row < ArcadeRows) ? std::nullopt : std::optional<Part>(usual);
	};
	if (shell.AddWalls(true, HallWindowRows, wallAt))
	{
		shell.AddRoof();
		if (!request.Open && Facades()[request.Facade].Raise != nullptr && shell.Use(Part::Brace))
		{
			hall.Beams = HallFacade(request, length, across, rows * WallMeters);
			for (BeamLine& beam : hall.Beams)
			{
				beam.Style = *UsableStyle(catalog, request.Style, Part::Brace);
			}
		}
	}
	return hall;
}

// Turn 은 건물의 자리와 방향을 바닥의 것으로 옮긴다.
template <typename Turn>
void AddHall(Plan& plan, const Plan& hall, bool isOpen, double eaves, const std::vector<Vector>& posts, const Catalog& catalog, const Turn& turn)
{
	const bool canPost = catalog.Unlocked[SlotOf(0, Part::Beam)];
	if (isOpen && hall.HasWalls && !canPost)
	{
		plan.Missing.push_back(Part::Beam);
		return;
	}
	for (Placement item : hall.Placements)
	{
		turn(item);
		plan.Placements.push_back(item);
	}
	plan.Substituted = hall.Substituted;
	plan.Missing = hall.Missing;
	if (!hall.HasWalls)
	{
		return;
	}
	plan.HeightMeters = hall.HeightMeters;
	for (BeamLine beam : hall.Beams)
	{
		for (Vector* end : {&beam.From, &beam.To})
		{
			Placement moved{beam.Kind, *end};
			turn(moved);
			*end = moved.Position;
		}
		plan.Beams.push_back(beam);
	}
	if (!canPost)
	{
		plan.Missing.push_back(Part::Beam);
		return;
	}
	for (const Vector& foot : posts)
	{
		plan.Beams.push_back({Part::Beam, foot, {foot.X, foot.Y, isOpen ? eaves : ArcadeRows * WallMeters}});
	}
}

// 벽이 없는 건물의 처마를 두르는 보와, 양 끝을 뺀 16 m 마다 건너는 보.
void AddTies(Plan& plan, double fromX, double toX, double fromY, double toY, bool acrossY, double eaves)
{
	constexpr double Below = 0.5;
	constexpr double Every = 16.0;
	if (plan.Beams.empty())
	{
		return;
	}
	const auto tie = [&](double x1, double y1, double x2, double y2) { plan.Beams.push_back({Part::Beam, {x1, y1, eaves - Below}, {x2, y2, eaves - Below}}); };
	tie(fromX, fromY, toX, fromY);
	tie(fromX, toY, toX, toY);
	tie(fromX, fromY, fromX, toY);
	tie(toX, fromY, toX, toY);
	const double from = acrossY ? fromX : fromY;
	const double to = acrossY ? toX : toY;
	for (double at = from + Every; at < to; at += Every)
	{
		acrossY ? tie(at, fromY, at, toY) : tie(fromX, at, toX, at);
	}
	plan.Beams = SplitBeams(plan.Beams);
}
}

std::vector<BeamLine> HallFacade(const HallRequest& request, std::int32_t length, std::int32_t across, double eaves)
{
	// 창문 한 줄을 한 층으로 보아 외벽의 가로 줄을 창문에 맞춘다.
	Plan frame;
	frame.DepthTiles = length;
	frame.WidthTiles = across;
	frame.StoreyMeters = frame.TopMeters = HallWindowRows * WallMeters;
	frame.Storeys = static_cast<std::int32_t>(eaves / frame.StoreyMeters);
	return SplitBeams(Facades()[request.Facade].Raise(frame, Shapes()[request.Shape].Columns(across), ArcadeMeters));
}

RoadLayout StationLayout(std::int32_t cars, bool withHall)
{
	RoadLayout layout;
	layout.WidthTiles = withHall ? HallWidth : StationWidth;
	layout.Slices = RoadSlices((cars + 1) * PlatformMeters, 0.0, layout.WidthTiles);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	return layout;
}

double StationRail(bool beltsRight, bool withHall) { return (beltsRight && !withHall ? 2 : 3) * TileMeters; }

std::vector<StationPort> PortsOf(const Placement& platform)
{
	using Use = StationPort::Use;
	// 게임 부품의 원점에서 잰 자리.
	std::vector<StationPort> ports;
	if (platform.Kind == Part::FreightPlatform)
	{
		ports = {{Use::BeltIn, {-3.0, 16.0, 1.0}}, {Use::BeltIn, {-3.0, 16.0, 5.0}}, {Use::BeltOut, {3.0, 16.0, 1.0}}, {Use::BeltOut, {3.0, 16.0, 5.0}}, {Use::Power, {0.0, 20.25, 16.65}}};
	}
	else if (platform.Kind == Part::FluidPlatform)
	{
		ports = {{Use::PipeIn, {-3.0, 16.0, 1.75}}, {Use::PipeIn, {-3.0, 16.0, 5.75}}, {Use::PipeOut, {3.0, 16.0, 1.75}}, {Use::PipeOut, {3.0, 16.0, 5.75}}, {Use::Power, {0.0, 20.25, 16.65}}};
	}
	else if (platform.Kind == Part::TrainStation)
	{
		ports = {{Use::Power, {-0.26, -16.63, 18.8}}};
	}
	else if (IsTruckStop(platform.Kind))
	{
		ports = platform.Kind == Part::FluidTruckStation ? std::vector<StationPort>{{Use::Fuel, {7.0, -10.05, 1.0}}, {Use::PipeIn, {3.0, -10.05, 1.8}}, {Use::PipeIn, {3.0, -10.05, 3.8}}, {Use::PipeOut, {-3.0, -10.06, 1.8}}, {Use::PipeOut, {-3.0, -10.06, 3.8}}, {Use::Power, {-2.51, -9.94, 10.68}}}
			: std::vector<StationPort>{{Use::Fuel, {7.0, -10.05, 1.0}}, {Use::BeltIn, {3.0, -10.05, 1.0}}, {Use::BeltIn, {3.0, -10.05, 3.0}}, {Use::BeltOut, {-3.0, -10.06, 1.0}}, {Use::BeltOut, {-3.0, -10.06, 3.0}}, {Use::Power, {-2.51, -9.94, 10.68}}};
		for (StationPort& port : ports)
		{
			port.At = {platform.Position.X - port.At.Y, platform.Position.Y + port.At.X, platform.Position.Z + port.At.Z};
		}
		return ports;
	}
	const double turn = platform.Facing == Direction::Right ? 1.0 : -1.0;
	for (StationPort& port : ports)
	{
		port.At = {platform.Position.X + turn * port.At.X, platform.Position.Y + turn * port.At.Y, platform.Position.Z + port.At.Z};
	}
	return ports;
}

std::variant<Plan, Locked> MakeStation(const StationRequest& request, bool beltsRight, const Catalog& catalog)
{
	RoadRequest floor;
	floor.Asphalt = request.Asphalt;
	floor.Barriers = false;
	const RoadLayout bed = StationLayout(request.Cars, request.Hall.Built);
	const Part cargo = request.Fluid ? Part::FluidPlatform : Part::FreightPlatform;
	auto made = AlsoNeeds({Part::TrainStation, cargo}, catalog, MakeRoad(bed, floor, catalog));
	if (Plan* plan = std::get_if<Plan>(&made))
	{
		for (std::int32_t car = 0; car <= request.Cars; ++car)
		{
			const Vector at{(car + 0.5) * PlatformMeters, StationRail(beltsRight, request.Hall.Built), 0.0};
			plan->Placements.push_back(car == request.Cars ? Placement{Part::TrainStation, at, Direction::Back} : Placement{cargo, at, beltsRight ? Direction::Right : Direction::Left});
		}
		if (request.Hall.Built)
		{
			const std::int32_t length = static_cast<std::int32_t>(bed.Slices.size());
			std::vector<Vector> posts;
			for (std::int32_t joint = 0; joint <= length; ++joint)
			{
				posts.push_back({joint * TileMeters, 0.0, 0.0});
				posts.push_back({joint * TileMeters, bed.WidthTiles * TileMeters, 0.0});
			}
			AddHall(*plan, MakeHall(request.Hall, length, bed.WidthTiles, StationHallRows, true, catalog), request.Hall.Open, StationHallRows * WallMeters, posts, catalog, [](Placement&) {});
			if (request.Hall.Open)
			{
				AddTies(*plan, 0.0, length * TileMeters, 0.0, bed.WidthTiles * TileMeters, true, StationHallRows * WallMeters);
			}
		}
	}
	return made;
}

RoadLayout YardLayout(std::int32_t stops)
{
	RoadLayout layout;
	layout.WidthTiles = StopPitch * stops + YardMouthTiles;
	layout.Slices = RoadSlices(YardDepth * TileMeters, 0.0, layout.WidthTiles);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	return layout;
}

std::vector<RoadMouth> YardMouths(std::int32_t stops)
{
	const double half = YardMouthTiles * TileMeters / 2.0;
	const double width = YardLayout(stops).WidthTiles * TileMeters;
	return {{{0.0, half, 0.0}, Direction::Front}, {{0.0, width - half, 0.0}, Direction::Front}};
}

bool BesideFloor(const std::vector<LocalFloor>& floors, std::int32_t widthTiles, double top)
{
	for (std::int32_t tile = 0; tile < widthTiles; ++tile)
	{
		const auto isFloor = [&](std::int32_t row) { return std::any_of(floors.begin(), floors.end(), [&](const LocalFloor& floor) { return floor.X == row && floor.Y == tile && std::abs(floor.Top - top) <= JoinTolerance; }); };
		if (!isFloor(-1) || isFloor(0))
		{
			return false;
		}
	}
	return true;
}

std::optional<YardSpot> FindYard(const std::vector<FloorTile>& floors, const FloorTile& floor, double x, double y, std::int32_t stops, bool otherSide, const std::function<bool(const SitePose&)>& isOpen)
{
	constexpr int Quarters = 4;
	const std::int32_t width = YardLayout(stops).WidthTiles;
	std::array<std::optional<YardSpot>, Quarters> spots;
	std::optional<int> nearest;
	double best = 0.0;
	for (int quarter = 0; quarter < Quarters; ++quarter)
	{
		const double yaw = floor.Yaw + 90.0 * quarter;
		const SitePose front = MoveAhead({floor.X, floor.Y, yaw}, -TileMeters / 2.0);
		const SitePose tile = PoseFromFront(front.X, front.Y, yaw, {TileMeters, TileMeters});
		const std::optional<std::int32_t> ahead = TilesToEdge(LocalFloors(tile, floors), 1, floor.Top);
		// 더 멀면 도로가 아니라 도로에 이어진 다른 바닥의 가장자리다.
		if (!ahead || *ahead > MaxRoadWidth)
		{
			continue;
		}
		const SitePose edge = MoveAhead(tile, *ahead * TileMeters);
		const auto aside = [&](const SitePose& from, double meters) {
			const SitePose moved = MoveAhead({from.X, from.Y, yaw + 90.0}, meters);
			return SitePose{moved.X, moved.Y, yaw};
		};
		const SitePose right = MoveAhead({0.0, 0.0, yaw + 90.0}, 1.0);
		const bool rightHalf = (x - floor.X) * right.X + (y - floor.Y) * right.Y > 0.0;
		const std::int32_t middle = -width / 2 + (rightHalf ? 1 : 0);
		const std::int32_t nearer = rightHalf ? -1 : 1;
		std::optional<YardSpot>& spot = spots[static_cast<std::size_t>(quarter)];
		for (std::int32_t step = 0; step < 2 * width && !(spot && spot->Open); ++step)
		{
			const std::int32_t slide = middle + nearer * (step % 2 == 0 ? -step / 2 : (step + 1) / 2);
			if (slide > 0 || slide <= -width)
			{
				continue;
			}
			const SitePose pose = aside(edge, slide * TileMeters);
			if (!BesideFloor(LocalFloors(pose, floors), width, floor.Top))
			{
				continue;
			}
			const bool open = isOpen(pose);
			if (open || !spot)
			{
				spot = YardSpot{pose, floor.Top, open};
			}
		}
		const SitePose out = MoveAhead({0.0, 0.0, yaw}, 1.0);
		const double away = (edge.X - x) * out.X + (edge.Y - y) * out.Y;
		const bool openNow = nearest && spots[static_cast<std::size_t>(*nearest)]->Open;
		if (spot && (!nearest || (spot->Open != openNow ? spot->Open : away < best)))
		{
			nearest = quarter;
			best = away;
		}
	}
	return nearest ? spots[static_cast<std::size_t>((*nearest + (otherSide ? Quarters / 2 : 0)) % Quarters)] : std::nullopt;
}

std::vector<RoadPost> YardPosts(std::int32_t stops)
{
	constexpr double Inset = 4.0;
	constexpr double Slab = 1.0;
	const double width = YardLayout(stops).WidthTiles * TileMeters;
	const std::int32_t gaps = YardLayout(stops).WidthTiles / 2;
	std::vector<RoadPost> posts;
	for (const double out : {1.5 * TileMeters, YardDepth * TileMeters - Inset})
	{
		for (std::int32_t post = 0; post <= gaps; ++post)
		{
			posts.push_back({out, std::lerp(Inset, width - Inset, static_cast<double>(post) / gaps), -Slab});
		}
	}
	return posts;
}

namespace
{
void AddYardHall(Plan& plan, const YardRequest& request, const Catalog& catalog)
{
	constexpr double BeltClear = 1.6;
	const std::int32_t length = YardLayout(request.Stops).WidthTiles;
	const double width = length * TileMeters;
	const double back = YardDepth * TileMeters;
	// 도로 쪽은 트럭이 어디서든 비스듬히 드나들므로 양 끝에만 세운다.
	std::vector<Vector> posts = {{TileMeters, 0.0, 0.0}, {TileMeters, width, 0.0}};
	for (std::int32_t joint = 0; joint <= length; ++joint)
	{
		const double y = joint * TileMeters;
		const bool isBelt = std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& item) {
			const std::vector<StationPort> ports = PortsOf(item);
			return std::any_of(ports.begin(), ports.end(), [&](const StationPort& port) { return port.Kind != StationPort::Use::Power && std::abs(port.At.Y - y) < BeltClear; });
		});
		if (!isBelt)
		{
			posts.push_back({back, y, 0.0});
		}
	}
	const auto turn = [width](Placement& item) {
		item.Position = {TileMeters + item.Position.Y, width - item.Position.X, item.Position.Z};
		switch (item.Facing)
		{
		case Direction::Front: item.Facing = Direction::Right; break;
		case Direction::Back: item.Facing = Direction::Left; break;
		case Direction::Left: item.Facing = Direction::Front; break;
		case Direction::Right: item.Facing = Direction::Back; break;
		}
	};
	AddHall(plan, MakeHall(request.Hall, length, YardDepth - 1, YardHallRows, false, catalog), request.Hall.Open, YardHallRows * WallMeters, posts, catalog, turn);
	if (request.Hall.Open)
	{
		AddTies(plan, TileMeters, back, 0.0, width, false, YardHallRows * WallMeters);
	}
}
}

std::variant<Plan, Locked> MakeYard(const YardRequest& request, const Catalog& catalog)
{
	RoadRequest floor;
	floor.Asphalt = request.Asphalt;
	floor.Barriers = false;
	const RoadLayout layout = YardLayout(request.Stops);
	const Part dock = request.Fluid ? Part::FluidTruckStation : Part::TruckStation;
	auto made = AlsoNeeds({dock}, catalog, MakeRoad(layout, floor, catalog));
	Plan* plan = std::get_if<Plan>(&made);
	if (plan == nullptr)
	{
		return made;
	}
	for (std::int32_t stop = 0; stop < request.Stops; ++stop)
	{
		plan->Placements.push_back({dock, {TruckLane, FirstStop + stop * StopPitch * TileMeters, 0.0}, Direction::Right});
	}
	if (request.Hall.Built)
	{
		AddYardHall(*plan, request, catalog);
	}
	if (catalog.Unlocked[SlotOf(0, Part::Barrier)])
	{
		constexpr double Inset = 0.3;
		constexpr double Length = 4.0;
		const double width = layout.WidthTiles * TileMeters;
		const double end = (plan->HeightMeters > 0.0 && !request.Hall.Open ? 1 : YardDepth - 1) * TileMeters;
		for (double out = Length / 2.0; out < end; out += Length)
		{
			plan->Placements.push_back({Part::Barrier, {out, Inset, 0.0}, Direction::Left});
			plan->Placements.push_back({Part::Barrier, {out, width - Inset, 0.0}, Direction::Right});
		}
	}
	return made;
}
}
