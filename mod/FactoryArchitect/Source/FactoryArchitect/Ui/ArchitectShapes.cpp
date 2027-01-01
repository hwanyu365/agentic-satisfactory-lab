#include "ArchitectShapes.h"

#include "../Core/Decoration.h"
#include "../Core/Facade.h"
#include "../Core/WayDesign.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include <algorithm>

namespace ArchitectUi
{
namespace
{
constexpr float TileMetersAcross = 8.0f;

void Stroke(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const TArray<FVector2f>& Points, const FLinearColor& Tint, float Thickness)
{
	FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint, true, Thickness);
}

// 네 점은 왼쪽 위, 오른쪽 위, 오른쪽 아래, 왼쪽 아래 순서다.
void Quad(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f (&Corners)[4], const FLinearColor& Tint)
{
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("GenericWhiteBox"));
	TArray<FSlateVertex> Vertices;
	for (const FVector2f& Corner : Corners)
	{
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(), Corner, FVector2f(0.5f, 0.5f), Tint.ToFColor(true)));
	}
	FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, {0, 1, 2, 0, 2, 3}, nullptr, 0, 0);
}
}

void SGlyph::Construct(const FArguments& Args)
{
	Glyph = Args._Glyph;
	Tint = Args._Color;
	Size = Args._Size;
}

int32 SGlyph::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const
{
	const FLinearColor Ink = Tint.Get() * Style.GetColorAndOpacityTint();
	const float Unit = Geometry.GetLocalSize().GetMin();
	const auto At = [Unit](float X, float Y) { return FVector2f(X * Unit, Y * Unit); };
	const auto Line = [&](const TArray<FVector2f>& Points) { Stroke(Out, Layer, Geometry, Points, Ink, FMath::Max(1.5f, Unit * 0.09f)); };
	const auto Ring = [&](FVector2f Center, float Radius) {
		TArray<FVector2f> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const float Angle = Step * UE_TWO_PI / 24.0f;
			Points.Add(At(Center.X + Radius * FMath::Cos(Angle), Center.Y + Radius * FMath::Sin(Angle)));
		}
		Line(Points);
	};
	switch (Glyph.Get())
	{
	case EGlyph::Check:
		Line({At(0.16f, 0.54f), At(0.40f, 0.78f), At(0.84f, 0.24f)});
		break;
	case EGlyph::Alert:
		Line({At(0.50f, 0.12f), At(0.94f, 0.88f), At(0.06f, 0.88f), At(0.50f, 0.12f)});
		Line({At(0.50f, 0.40f), At(0.50f, 0.62f)});
		Line({At(0.50f, 0.70f), At(0.50f, 0.75f)});
		break;
	case EGlyph::Cross:
		Line({At(0.20f, 0.20f), At(0.80f, 0.80f)});
		Line({At(0.80f, 0.20f), At(0.20f, 0.80f)});
		break;
	case EGlyph::Lock:
		Line({At(0.18f, 0.46f), At(0.82f, 0.46f), At(0.82f, 0.90f), At(0.18f, 0.90f), At(0.18f, 0.46f)});
		Line({At(0.32f, 0.46f), At(0.32f, 0.26f), At(0.42f, 0.12f), At(0.58f, 0.12f), At(0.68f, 0.26f), At(0.68f, 0.46f)});
		break;
	case EGlyph::Search:
		Ring(FVector2f(0.42f, 0.42f), 0.30f);
		Line({At(0.64f, 0.64f), At(0.90f, 0.90f)});
		break;
	}
	return Layer;
}

void SBuildingView::Construct(const FArguments& Args)
{
	Look = Args._Look;
	Wanted = Args._DesiredSize;
	bDetailed = Args._bDetailed;
}

int32 SBuildingView::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace FactoryArchitect;
	const FBuildingLook Now = Look.Get();
	const StyleColors& Colors = Styles()[Now.Style].Colors;
	const ShapeDefinition& Shape = Shapes()[Now.Shape];
	const std::vector<RoofColumn> Columns = Shape.Columns(Now.WidthTiles);
	const Crown Towers = Shape.CrownOf != nullptr ? Shape.CrownOf(Now.WidthTiles, Now.DepthTiles) : Crown();
	const auto RowsAt = [&](int32 Tile) { return Towers.Rows.empty() ? 0 : *std::max_element(Towers.Rows[static_cast<std::size_t>(Tile)].begin(), Towers.Rows[static_cast<std::size_t>(Tile)].end()); };
	const float Fade = Style.GetColorAndOpacityTint().A * (bEnabled ? 1.0f : 0.4f);
	const auto Tint = [Fade](uint32 Hex, float Shade = 1.0f) {
		FLinearColor Result = Color::Rgb(Hex) * Shade;
		Result.A = Fade;
		return Result;
	};

	float Tallest = 0.0f;
	for (const RoofColumn& Column : Columns)
	{
		Tallest = FMath::Max(Tallest, static_cast<float>(FMath::Max(Column.Left, Column.Right)));
	}
	for (int32 Tile = 0; !Towers.Rows.empty() && Tile < Now.WidthTiles; ++Tile)
	{
		Tallest = FMath::Max(Tallest, static_cast<float>(RowsAt(Tile) * PierMeters));
	}
	constexpr float SpireHeight = 16.0f;
	const float SpireTop = Now.bSpires && !Towers.Spires.empty() ? SpireHeight : 0.0f;
	const float TopStorey = static_cast<float>((Now.Storeys - 1) * Now.StoreyMeters);
	const float EavesHeight = TopStorey + static_cast<float>(Now.TopMeters);
	const float Parapet = Shape.Parapet ? 1.0f : 0.0f;
	const FVector2f Area = FVector2f(Geometry.GetLocalSize());
	const bool bDeck = !Now.bWithBuilding && Now.DeckTiles > 0;
	constexpr float MachineTop = 7.2f;
	constexpr float Slab = 1.0f;
	const float WidthMeters = (bDeck ? Now.DeckTiles : Now.WidthTiles) * TileMetersAcross;
	const float HeightMeters = bDeck ? TopStorey + MachineTop + Slab : Now.bWithBuilding ? EavesHeight + Tallest + FMath::Max(Parapet, SpireTop) : 8.0f;
	const float Reach = Now.bWithBuilding ? static_cast<float>(Facades()[Now.Facade].Reach) : 0.0f;
	const float Scale = FMath::Min(Area.X / (WidthMeters + 4.0f + Reach * 2.0f), Area.Y / (HeightMeters + 2.0f));
	const float OriginX = (Area.X - WidthMeters * Scale) / 2.0f;
	const float Ground = Area.Y - Scale;
	const auto At = [&](float X, float Z) { return FVector2f(OriginX + X * Scale, Ground - Z * Scale); };

	Stroke(Out, Layer, Geometry, {FVector2f(0, Ground), FVector2f(Area.X, Ground)}, Color::Line.CopyWithNewOpacity(Fade), 1.5f);
	if (!Now.bWithBuilding)
	{
		const auto Box = [&](float Left, float Right, float Bottom, float Top, uint32 Hex) { Quad(Out, Layer + 1, Geometry, {At(Left, Top), At(Right, Top), At(Right, Bottom), At(Left, Bottom)}, Tint(Hex)); };
		// 맨 오른쪽 칸은 경사로, 그 옆은 층마다 비켜선 승강기가 지나는 자리다.
		const int32 Storeys = bDeck ? Now.Storeys : 1;
		const int32 Tiles = !bDeck ? Now.WidthTiles : Storeys > 1 ? FMath::Max(1, Now.DeckTiles - 2) : Now.DeckTiles;
		for (int32 Storey = 0; Storey < Storeys; ++Storey)
		{
			const float Base = Storey * static_cast<float>(Now.StoreyMeters) + (bDeck ? Slab : 0.0f);
			for (int32 Tile = 0; Tile < Tiles; ++Tile)
			{
				const float Left = Tile * TileMetersAcross;
				Box(Left + 1.2f, Left + 6.8f, Base, Base + 5.0f, 0x6D7884);
				Box(Left + 2.4f, Left + 4.0f, Base + 5.0f, Base + MachineTop, 0x56606B);
			}
			if (bDeck && (Storey > 0 || Now.bGroundSlab))
			{
				Box(0.0f, WidthMeters, Base - Slab, Base, 0xA9ABA6);
			}
			if (Storey + 1 < Storeys)
			{
				Box(WidthMeters - TileMetersAcross + 0.6f, WidthMeters - 0.6f, Base, Base + static_cast<float>(Now.StoreyMeters) - Slab, 0x7F827D);
			}
		}
		return Layer + 1;
	}

	TArray<FVector2f> Roof;
	for (int32 Tile = 0; Tile < Now.WidthTiles; ++Tile)
	{
		const RoofColumn& Column = Columns[static_cast<std::size_t>(Tile)];
		const float Left = Tile * TileMetersAcross;
		const float Right = Left + TileMetersAcross;
		const int32 Rows = RowsAt(Tile);
		const float LeftTop = EavesHeight + Column.Left + Rows * static_cast<float>(PierMeters) + Parapet;
		const float RightTop = EavesHeight + Column.Right + Rows * static_cast<float>(PierMeters) + Parapet;
		Quad(Out, Layer + 1, Geometry, {At(Left, LeftTop), At(Right, RightTop), At(Right, 0.0f), At(Left, 0.0f)}, Tint(Colors.Wall));
		TArray<float> Ceilings;
		for (int32 Storey = 1; Storey < Now.Storeys; ++Storey)
		{
			Ceilings.Add(static_cast<float>(Storey * Now.StoreyMeters));
		}
		for (float Ceiling = EavesHeight; Ceiling > TopStorey; Ceiling -= static_cast<float>(FactoryArchitect::WindowStepMeters(Now.TopMeters)))
		{
			Ceilings.Add(Ceiling);
		}
		for (const float Ceiling : Ceilings)
		{
			Quad(Out, Layer + 2, Geometry, {At(Left + 0.7f, Ceiling - 0.7f), At(Right - 0.7f, Ceiling - 0.7f), At(Right - 0.7f, Ceiling - 3.3f), At(Left + 0.7f, Ceiling - 3.3f)}, Tint(Colors.Window));
			if (bDetailed)
			{
				Stroke(Out, Layer + 3, Geometry, {At(Left + 4.0f, Ceiling - 0.7f), At(Left + 4.0f, Ceiling - 3.3f)}, Tint(Colors.Wall, 0.7f), 1.5f);
			}
		}
		for (int32 Row = 0; Row < Rows; Row += 2)
		{
			const float Sill = EavesHeight + Row * static_cast<float>(PierMeters);
			Quad(Out, Layer + 2, Geometry, {At(Left + 0.7f, Sill + 3.3f), At(Right - 0.7f, Sill + 3.3f), At(Right - 0.7f, Sill + 0.7f), At(Left + 0.7f, Sill + 0.7f)}, Tint(Colors.Window));
		}
		if (bDetailed)
		{
			for (float Seam = 4.0f; Seam < EavesHeight; Seam += 4.0f)
			{
				Stroke(Out, Layer + 2, Geometry, {At(Left, Seam), At(Right, Seam)}, Tint(Colors.Wall, 0.72f), 1.0f);
			}
			if (Tile > 0)
			{
				Stroke(Out, Layer + 2, Geometry, {At(Left, 0.0f), At(Left, FMath::Min(LeftTop, EavesHeight))}, Tint(Colors.Wall, 0.72f), 1.0f);
			}
		}
		if (Tile == Now.WidthTiles - 1)
		{
			Quad(Out, Layer + 3, Geometry, {At(Left + 1.0f, 4.0f), At(Right - 1.0f, 4.0f), At(Right - 1.0f, 0.0f), At(Left + 1.0f, 0.0f)}, Tint(0x15181D));
		}
		if (Roof.IsEmpty() || !Roof.Last().Equals(At(Left, LeftTop)))
		{
			Roof.Add(At(Left, LeftTop));
		}
		Roof.Add(At(Right, RightTop));
	}
	const float Width = Now.WidthTiles * TileMetersAcross;
	const auto Block = [&](float Left, float Right, float Bottom, float Top, const FLinearColor& Ink) {
		Quad(Out, Layer + 4, Geometry, {At(Left, Top), At(Right, Top), At(Right, Bottom), At(Left, Bottom)}, Ink);
	};
	for (int32 Joint = 0; Now.bPiers && Joint <= Now.WidthTiles; ++Joint)
	{
		const float Center = static_cast<float>(PierY(Columns.size(), Joint));
		Block(Center - 1.0f, Center + 1.0f, 0.0f, static_cast<float>(PierLevels(Columns, Joint, EavesHeight) * PierMeters), Tint(Colors.Roof, 0.8f));
	}
	for (const SpireSpot& Spire : Towers.Spires)
	{
		const float Center = static_cast<float>(Spire.Y) * TileMetersAcross;
		const float Bottom = EavesHeight + Spire.Row * static_cast<float>(PierMeters);
		Block(Center - 1.0f, Center + 1.0f, Bottom, Bottom + SpireTop, Tint(Colors.Roof, 0.8f));
	}
	if (Now.bCanopy)
	{
		const float Center = static_cast<float>(CanopyY(Columns.size()));
		Block(Center - TileMetersAcross / 2.0f, Center + TileMetersAcross / 2.0f, 7.6f, 8.4f, Tint(Colors.Roof));
	}
	if (Now.bSign)
	{
		Block(3.0f, 5.0f, 4.5f, 7.5f, Tint(0x15181D));
		Block(3.5f, 4.5f, 5.8f, 6.8f, Tint(0xE59344));
		Block(3.4f, 4.6f, 5.0f, 5.3f, Tint(0xE59344));
	}
	if (Reach > 0.0f)
	{
		Plan Whole;
		Whole.Storeys = Now.Storeys;
		Whole.StoreyMeters = Now.StoreyMeters;
		Whole.TopMeters = Now.TopMeters;
		Whole.WidthTiles = Now.WidthTiles;
		Whole.DepthTiles = 1;
		for (const BeamLine& Beam : Facades()[Now.Facade].Raise(Whole, Columns, GroundFoot))
		{
			const auto Point = [&](const Vector& End) { return At(static_cast<float>(End.Y), FMath::Max(0.0f, static_cast<float>(End.Z))); };
			Stroke(Out, Layer + 4, Geometry, {Point(Beam.From), Point(Beam.To)}, Tint(Colors.Roof, 0.8f), FMath::Max(1.0f, Scale));
		}
	}
	Stroke(Out, Layer + 4, Geometry, Roof, Tint(Colors.Roof), bDetailed ? 5.0f : 2.5f);
	return Layer + 4;
}

void SRoadView::Construct(const FArguments& Args)
{
	Look = Args._Look;
	Wanted = Args._DesiredSize;
}

// 비스듬히 내려다본 도로. 뒤로 갈수록 오른쪽 위로 간다.
int32 SRoadView::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const FRoadLook Now = Look.Get();
	const FVector2f Area = FVector2f(Geometry.GetLocalSize());
	constexpr int32 Slices = 10;
	constexpr float Tile = 8.0f;
	const float Rise = Now.bSteep ? 2.0f : 1.0f;
	const int32 Levels[Slices + 1] = {0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3};
	const float Width = Now.WidthTiles * Tile;
	const float Span = Slices * Tile * 0.92f + Width * 0.45f;
	const float Tall = Now.Design < FactoryArchitect::WayDesigns().size() ? static_cast<float>(FactoryArchitect::WayDesigns()[Now.Design].Height) : 0.0f;
	const float Unit = FMath::Min(Area.X / (Span + 4.0f), Area.Y / FMath::Max(42.0f, 14.0f + Width * 0.55f + 3.0f * Rise + Tall));
	const float Left = (Area.X - Span * Unit) * 0.5f;
	// 폭은 왼쪽 위로, 진행 방향은 오른쪽으로 뻗는다.
	const auto At = [&](float Along, float Across, float Height) {
		return FVector2f(Left + (Along * 0.92f + (Width - Across) * 0.45f) * Unit, Area.Y - (6.0f + Along * 0.16f + Across * 0.55f + Height) * Unit);
	};
	const FLinearColor Top = Color::Rgb(Now.bAsphalt ? 0x3E444B : 0x9A9C98);
	const FLinearColor Side = Color::Rgb(Now.bAsphalt ? 0x2A2F35 : 0x6F726F);
	const FLinearColor Joint = Color::Rgb(Now.bAsphalt ? 0x565D66 : 0x82857F);
	const FLinearColor Rail = Color::Rgb(0xC9CBC6);
	const auto HeightAt = [&](int32 Edge) { return Levels[Edge] * Rise + 1.0f; };
	const auto Fence = [&](float Across, int32 Order) {
		for (int32 Slice = 0; Slice < Slices; ++Slice)
		{
			const float From = Slice * Tile;
			const float Low = HeightAt(Slice);
			const float High = HeightAt(Slice + 1);
			Quad(Out, Order, Geometry, {At(From + 0.3f, Across, Low + 1.1f), At(From + Tile - 0.3f, Across, High + 1.1f), At(From + Tile - 0.3f, Across, High), At(From + 0.3f, Across, Low)}, Rail);
		}
	};
	Stroke(Out, Layer, Geometry, {FVector2f(0, Area.Y - 3.0f * Unit), FVector2f(Area.X, Area.Y - 3.0f * Unit)}, Color::Line, 1.5f);
	for (int32 Slice = 0; Slice < Slices; ++Slice)
	{
		const float From = Slice * Tile;
		const float To = From + Tile;
		const float Low = HeightAt(Slice);
		const float High = HeightAt(Slice + 1);
		if (Slice >= 5 && Slice % 2 == 1)
		{
			Quad(Out, Layer + 1, Geometry, {At(From + 3.0f, 0.5f, Low - 1.0f), At(From + 5.0f, 0.5f, Low - 1.0f), At(From + 5.0f, 0.5f, -From * 0.16f - 3.0f), At(From + 3.0f, 0.5f, -From * 0.16f - 3.0f)}, Side);
		}
		Quad(Out, Layer + 2, Geometry, {At(From, Width, Low), At(To, Width, High), At(To, 0.0f, High), At(From, 0.0f, Low)}, Top);
		Quad(Out, Layer + 2, Geometry, {At(From, 0.0f, Low), At(To, 0.0f, High), At(To, 0.0f, High - 1.0f), At(From, 0.0f, Low - 1.0f)}, Side);
		Stroke(Out, Layer + 3, Geometry, {At(To, 0.0f, High), At(To, Width, High)}, Joint, 1.0f);
		for (int32 Across = 1; Across < Now.WidthTiles; ++Across)
		{
			Stroke(Out, Layer + 3, Geometry, {At(From, Across * Tile, Low), At(To, Across * Tile, High)}, Joint, 1.0f);
		}
		if (Now.bLanes)
		{
			const FLinearColor Yellow = Color::Rgb(0xE8B023);
			const auto Line = [&](float Across, float Begin, float End, const FLinearColor& Tint) {
				Stroke(Out, Layer + 4, Geometry, {At(From + Begin, Across, FMath::Lerp(Low, High, Begin / Tile)), At(From + End, Across, FMath::Lerp(Low, High, End / Tile))}, Tint, FMath::Max(1.5f, 0.6f * Unit));
			};
			Line(1.4f, 0.0f, Tile, Color::Rgb(0xF2F2EE));
			Line(Width - 1.4f, 0.0f, Tile, Color::Rgb(0xF2F2EE));
			for (int32 Lane = 1; Lane < Now.WidthTiles; ++Lane)
			{
				Line(Width * 0.5f + (Lane - Now.WidthTiles * 0.5f) * Tile, 2.0f, 6.0f, Yellow);
			}
			Quad(Out, Layer + 3, Geometry, {At(From, 0.0f, Low), At(To, 0.0f, High), At(To, 0.0f, High - 0.5f), At(From, 0.0f, Low - 0.5f)}, Yellow);
			if (Slice >= 5)
			{
				Quad(Out, Layer + 3, Geometry, {At(From, 1.0f, Low - 1.5f), At(To, 1.0f, High - 1.5f), At(To, 1.0f, High - 2.3f), At(From, 1.0f, Low - 2.3f)}, Color::Rgb(0x4B5560));
			}
		}
	}
	if (Now.bRaisedBed)
	{
		const FLinearColor Bright = Color::Rgb(0xB9BAB5);
		const FLinearColor Dim = Color::Rgb(0x8E908C);
		const auto Strip = [&](float Near, float Far, float Tall, int32 Order) {
			for (int32 Slice = 0; Slice < Slices; ++Slice)
			{
				const float From = Slice * Tile;
				const float To = From + Tile;
				const float Low = HeightAt(Slice);
				const float High = HeightAt(Slice + 1);
				Quad(Out, Order, Geometry, {At(From, Far, Low + Tall), At(To, Far, High + Tall), At(To, Near, High + Tall), At(From, Near, Low + Tall)}, Bright);
				Quad(Out, Order, Geometry, {At(From, Near, Low + Tall), At(To, Near, High + Tall), At(To, Near, High), At(From, Near, Low)}, Dim);
			}
		};
		Strip(Width - 0.75f, Width + 0.25f, 0.4f, Layer + 3);
		for (int32 Track = 0; Track < Now.Tracks; ++Track)
		{
			const float Center = Width * 0.5f + (Track * 2 - Now.Tracks + 1) * 4.0f;
			Strip(Center + 2.3f, Center + 3.3f, 0.25f, Layer + 3);
			Strip(Center - 3.3f, Center - 2.3f, 0.25f, Layer + 3);
		}
		Strip(-0.25f, 0.75f, 0.4f, Layer + 5);
		for (int32 Slice = 5; Slice < Slices; ++Slice)
		{
			const float From = Slice * Tile;
			Quad(Out, Layer + 3, Geometry, {At(From, 1.0f, HeightAt(Slice) - 1.0f), At(From + Tile, 1.0f, HeightAt(Slice + 1) - 1.0f), At(From + Tile, 1.0f, HeightAt(Slice + 1) - 1.9f), At(From, 1.0f, HeightAt(Slice) - 1.9f)}, Color::Rgb(0x4B5560));
		}
	}
	for (int32 Track = 0; Track < Now.Tracks; ++Track)
	{
		const float Center = Width * 0.5f + (Track * 2 - Now.Tracks + 1) * 4.0f;
		for (int32 Slice = 0; Slice < Slices; ++Slice)
		{
			const float From = Slice * Tile;
			const float Low = HeightAt(Slice);
			const float High = HeightAt(Slice + 1);
			for (const float Tie : {1.0f, 3.0f, 5.0f, 7.0f})
			{
				const float Height = FMath::Lerp(Low, High, Tie / Tile);
				Stroke(Out, Layer + 4, Geometry, {At(From + Tie, Center - 1.7f, Height), At(From + Tie, Center + 1.7f, Height)}, Side, 2.0f);
			}
			for (const float Offset : {-1.0f, 1.0f})
			{
				Stroke(Out, Layer + 5, Geometry, {At(From, Center + Offset, Low + 0.2f), At(From + Tile, Center + Offset, High + 0.2f)}, Color::Rgb(0xD98A3D), 2.0f);
			}
		}
	}
	if (Now.bBarriers)
	{
		Fence(Width - 0.3f, Layer + 4);
		Fence(0.3f, Layer + 5);
	}
	if (Now.Design == 0)
	{
		return Layer + 5;
	}

	FactoryArchitect::RoadLayout Layout;
	Layout.WidthTiles = Now.WidthTiles;
	Layout.Slices = FactoryArchitect::RoadSlices(Slices * Tile, 0.0, Now.WidthTiles);
	for (const int32 Level : Levels)
	{
		Layout.Levels.push_back(static_cast<int32>(Level * Rise));
	}
	const FactoryArchitect::WayFrame Frame = FactoryArchitect::FrameOf(Layout, Now.Design);
	const auto Where = [&](const FactoryArchitect::Vector& Point) { return At(Point.X, Width * 0.5f - Point.Y, Point.Z + 1.0f); };
	const auto LayerOf = [&](double Right) { return Right > 0.5 ? Layer + 8 : Layer + 6; };
	for (const FactoryArchitect::BeamLine& Beam : Frame.Beams)
	{
		const bool bCable = Beam.Kind == FactoryArchitect::Part::CableBeam;
		const bool bConcrete = Beam.Kind == FactoryArchitect::Part::ConcreteBeam;
		const FLinearColor Tint = Color::Rgb(bCable ? 0xAEB6BF : bConcrete ? 0xC9CAC4 : 0x7F9BB8);
		Stroke(Out, LayerOf(FMath::Max(Beam.From.Y, Beam.To.Y)), Geometry, {Where(Beam.From), Where(Beam.To)}, Tint, FMath::Max(1.0f, Unit * (bCable ? 0.25f : 0.8f)));
	}
	for (const FactoryArchitect::Placement& One : Frame.Placements)
	{
		const FactoryArchitect::Vector& Center = One.Position;
		if (One.Kind == FactoryArchitect::Part::StreetLight)
		{
			const double Reach = One.Facing == FactoryArchitect::Direction::Right ? 2.5 : -2.5;
			const FVector2f Head = Where({Center.X, Center.Y + Reach, Center.Z + 9.0});
			Stroke(Out, LayerOf(Center.Y), Geometry, {Where(Center), Where({Center.X, Center.Y, Center.Z + 9.0}), Head}, Color::Rgb(0xB9BEC4), FMath::Max(1.0f, Unit * 0.45f));
			Stroke(Out, Layer + 9, Geometry, {Head - FVector2f(Unit, 0.0f), Head + FVector2f(Unit, 0.0f)}, Color::Rgb(0xFFD98A), FMath::Max(2.0f, Unit));
			continue;
		}
		const int32 Slice = FMath::Clamp(FMath::FloorToInt32(Center.X / Tile), 0, Slices - 1);
		const auto Corner = [&](int32 Edge, double Side) { return Where({static_cast<double>(Edge * Tile), Center.Y + Side, Layout.Levels[Edge] + FactoryArchitect::TileMeters}); };
		FLinearColor Glass = Color::Rgb(0x8FC7E8);
		Glass.A = 0.28f;
		Quad(Out, Layer + 7, Geometry, {Corner(Slice, -4.0), Corner(Slice + 1, -4.0), Corner(Slice + 1, 4.0), Corner(Slice, 4.0)}, Glass);
	}
	return Layer + 9;
}

namespace
{
// 하역장을 덮는 건물. 안이 비쳐 보인다. At(along, across, height) 의 across 는 보는 쪽에서 멀어진다.
template <typename Project>
int32 PaintHall(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, const FactoryArchitect::HallRequest& Hall, int32 LengthTiles, const std::vector<float>& Tops, float Length, float Eaves, float OpenTo, bool bOpenEnds, const Project& At)
{
	using namespace FactoryArchitect;
	const StyleColors& Colors = Styles()[Hall.Style].Colors;
	const auto Ink = [](uint32 Hex, float Shade, float Alpha) {
		FLinearColor Result = Color::Rgb(Hex) * Shade;
		Result.A = Alpha;
		return Result;
	};
	if (const FacadeDefinition& Facade = Facades()[Hall.Facade]; !Hall.Open && Facade.Raise != nullptr)
	{
		for (const BeamLine& Beam : HallFacade(Hall, LengthTiles, static_cast<int32>(Tops.size() / 2), Eaves))
		{
			const auto Point = [&](const Vector& End) { return At(static_cast<float>(End.X), static_cast<float>(End.Y), static_cast<float>(End.Z)); };
			if (Beam.From.Y < 0.0)
			{
				Stroke(Out, Layer + 4, Geometry, {Point(Beam.From), Point(Beam.To)}, Ink(Colors.Roof, 0.8f, 1.0f), 1.5f);
			}
		}
	}
	OpenTo = Hall.Open ? Eaves : OpenTo;
	const int32 Tiles = static_cast<int32>(Tops.size() / 2);
	constexpr float Tile = static_cast<float>(TileMeters);
	const float Width = Tiles * Tile;
	for (int32 Index = 0; !bOpenEnds && !Hall.Open && Index < Tiles; ++Index)
	{
		const float Y = Index * Tile;
		Quad(Out, Layer + 1, Geometry, {At(Length, Y, Eaves), At(Length, Y + Tile, Eaves), At(Length, Y + Tile, 0.0f), At(Length, Y, 0.0f)}, Ink(Colors.Wall, 0.55f, 0.55f));
	}
	for (int32 Index = Tiles - 1; Index >= 0; --Index)
	{
		const float Y = Index * Tile;
		const float Near = Eaves + Tops[Index * 2];
		const float Far = Eaves + Tops[Index * 2 + 1];
		Quad(Out, Layer, Geometry, {At(0.0f, Y + Tile, Far), At(Length, Y + Tile, Far), At(Length, Y, Near), At(0.0f, Y, Near)}, Ink(Colors.Roof, Far < Near ? 0.75f : 1.0f, 0.5f));
		Quad(Out, Layer + 1, Geometry, {At(Length, Y, Near), At(Length, Y + Tile, Far), At(Length, Y + Tile, Eaves), At(Length, Y, Eaves)}, Ink(Colors.Wall, 0.55f, 0.55f));
		if (const float Before = Index > 0 ? Eaves + Tops[Index * 2 - 1] : Eaves; Near > Before)
		{
			Quad(Out, Layer + 1, Geometry, {At(0.0f, Y, Near), At(Length, Y, Near), At(Length, Y, Before), At(0.0f, Y, Before)}, Ink(Colors.Wall, 0.8f, 0.55f));
		}
	}
	if (!Hall.Open)
	{
		Quad(Out, Layer + 2, Geometry, {At(0.0f, 0.0f, Eaves), At(Length, 0.0f, Eaves), At(Length, 0.0f, OpenTo), At(0.0f, 0.0f, OpenTo)}, Ink(Colors.Wall, 0.8f, 0.6f));
		Quad(Out, Layer + 3, Geometry, {At(0.0f, 0.0f, Eaves - 0.7f), At(Length, 0.0f, Eaves - 0.7f), At(Length, 0.0f, Eaves - 3.3f), At(0.0f, 0.0f, Eaves - 3.3f)}, Ink(Colors.Window, 1.0f, 0.8f));
	}
	for (int32 Joint = 0; Joint <= LengthTiles; ++Joint)
	{
		Stroke(Out, Layer + 2, Geometry, {At(Joint * Tile, 0.0f, 0.0f), At(Joint * Tile, 0.0f, OpenTo)}, Ink(Colors.Wall, 0.8f, 1.0f), 2.0f);
	}
	Stroke(Out, Layer + 3, Geometry, {At(0.0f, 0.0f, OpenTo), At(0.0f, 0.0f, Eaves), At(0.0f, Width, Eaves)}, Ink(Colors.Wall, 1.2f, 1.0f), 1.5f);
	return Layer + 5;
}

// 칸마다 앞쪽과 뒤쪽 가장자리의 처마 위 높이.
std::vector<float> HallTops(const FactoryArchitect::HallRequest& Hall, int32 Tiles, int32 LengthTiles)
{
	using namespace FactoryArchitect;
	const ShapeDefinition& Shape = Shapes()[Hall.Shape];
	const Crown Towers = Shape.CrownOf != nullptr ? Shape.CrownOf(Tiles, LengthTiles) : Crown();
	std::vector<float> Tops;
	for (int32 Index = 0; const RoofColumn& Column : Shape.Columns(Tiles))
	{
		const float Tower = Towers.Rows.empty() ? 0.0f : static_cast<float>(*std::max_element(Towers.Rows[Index].begin(), Towers.Rows[Index].end()) * WallMeters);
		Tops.push_back(Column.Left + Tower);
		Tops.push_back(Column.Right + Tower);
		++Index;
	}
	return Tops;
}
}

int32 SLoopView::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	using namespace FactoryArchitect;
	constexpr float Approach = 24.0f;
	constexpr float Slant = 0.4f;
	constexpr float Deep = 0.5f;
	constexpr float Tile = static_cast<float>(TileMeters);
	const FVector2f Area = FVector2f(Geometry.GetLocalSize());
	const RoadLayout Bed = LoopLayout();
	const float Length = Bed.Slices.size() * Tile;
	const float Width = Bed.WidthTiles * Tile;
	const float Unit = FMath::Min(Area.X / (Approach + Length + Width * Slant + 4.0f), Area.Y / (Width * Deep + 8.0f));
	const FVector2f Origin((Area.X - (Approach + Length + Width * Slant) * Unit) * 0.5f + Approach * Unit, Area.Y - 5.0f * Unit);
	// 진행 방향의 오른쪽이 화면 앞쪽이다.
	const auto At = [&](float Along, float Across) { return Origin + FVector2f(Along + (Width - Across) * Slant, -(Width - Across) * Deep) * Unit; };
	const FLinearColor Top = Color::Rgb(Asphalt.Get() ? 0x3E444B : 0x9A9C98);
	const FLinearColor Side = Color::Rgb(Asphalt.Get() ? 0x2A2F35 : 0x6F726F);
	const FLinearColor Joint = Color::Rgb(Asphalt.Get() ? 0x565D66 : 0x82857F);
	const FLinearColor Rail = Color::Rgb(0xD98A3D);
	const FVector2f Thick(0.0f, Unit);
	const float Near = Width * 0.5f + 12.0f;
	const float Far = Width * 0.5f - 12.0f;
	Quad(Out, Layer, Geometry, {At(-Approach, Far), At(0.0f, Far), At(0.0f, Near), At(-Approach, Near)}, Top);
	Quad(Out, Layer, Geometry, {At(-Approach, Near), At(0.0f, Near), At(0.0f, Near) + Thick, At(-Approach, Near) + Thick}, Side);
	Quad(Out, Layer, Geometry, {At(0.0f, 0.0f), At(Length, 0.0f), At(Length, Width), At(0.0f, Width)}, Top);
	Quad(Out, Layer, Geometry, {At(0.0f, Width), At(Length, Width), At(Length, Width) + Thick, At(0.0f, Width) + Thick}, Side);
	Quad(Out, Layer, Geometry, {At(Length, Width), At(Length, 0.0f), At(Length, 0.0f) + Thick, At(Length, Width) + Thick}, Side);
	for (float Along = Tile - Approach; Along < Length; Along += Tile)
	{
		const bool bBefore = Along <= 0.0f;
		Stroke(Out, Layer + 1, Geometry, {At(Along, bBefore ? Far : 0.0f), At(Along, bBefore ? Near : Width)}, Joint, 1.0f);
	}
	for (float Across = Tile; Across < Width; Across += Tile)
	{
		Stroke(Out, Layer + 1, Geometry, {At(Across > Far && Across < Near ? -Approach : 0.0f, Across), At(Length, Across)}, Joint, 1.0f);
	}
	for (const float Line : {-4.0f, 4.0f})
	{
		for (const float Offset : {-1.0f, 1.0f})
		{
			Stroke(Out, Layer + 2, Geometry, {At(-Approach, Width * 0.5f + Line + Offset), At(0.0f, Width * 0.5f + Line + Offset)}, Rail, 2.0f);
		}
	}
	for (const RailTrack& Track : LoopTracks())
	{
		TArray<FVector2f> Lines[2];
		for (std::size_t Index = 0; Index + 1 < Track.Points.size(); ++Index)
		{
			const RailPoint& A = Track.Points[Index];
			const RailPoint& B = Track.Points[Index + 1];
			const auto Flat = [](const Vector& One) { return FVector2D(One.X, One.Y); };
			constexpr int32 Pieces = 8;
			for (int32 Piece = 0; Piece <= Pieces; ++Piece)
			{
				const double Share = static_cast<double>(Piece) / Pieces;
				const FVector2D Middle = FMath::CubicInterp(Flat(A.At), Flat(A.Leave), Flat(B.At), Flat(B.Arrive), Share);
				const FVector2D Ahead = FMath::CubicInterpDerivative(Flat(A.At), Flat(A.Leave), Flat(B.At), Flat(B.Arrive), Share).GetSafeNormal();
				Lines[0].Add(At(Middle.X + Ahead.Y, Middle.Y - Ahead.X));
				Lines[1].Add(At(Middle.X - Ahead.Y, Middle.Y + Ahead.X));
			}
		}
		for (const TArray<FVector2f>& Line : Lines)
		{
			Stroke(Out, Layer + 2, Geometry, Line, Rail, 2.0f);
		}
	}
	const auto Arrow = [&](float Across, float Way) {
		const float Tip = -Approach * 0.5f + 5.0f * Way;
		Stroke(Out, Layer + 3, Geometry, {At(Tip - 10.0f * Way, Across), At(Tip, Across)}, Color::Accent, 2.5f);
		Stroke(Out, Layer + 3, Geometry, {At(Tip - 2.6f * Way, Across - 1.6f), At(Tip, Across), At(Tip - 2.6f * Way, Across + 1.6f)}, Color::Accent, 2.5f);
	};
	Arrow(Width * 0.5f + 4.0f, 1.0f);
	Arrow(Width * 0.5f - 4.0f, -1.0f);
	return Layer + 3;
}

// 벨트 쪽 앞에서 비스듬히 내려다본 역. 왼쪽 끝에서 선로가 들어온다.
int32 SMineView::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const FVector2f Area = FVector2f(Geometry.GetLocalSize());
	constexpr float Length = 84.0f;
	constexpr float Depth = 26.0f;
	constexpr float Slant = 0.4f;
	constexpr float Deep = 0.5f;
	constexpr float Tall = 16.0f;
	const float Unit = FMath::Min(Area.X / (Length + Depth * Slant), Area.Y / (Depth * Deep + Tall + 6.0f));
	const FVector2f Origin((Area.X - (Length + Depth * Slant) * Unit) * 0.5f, Area.Y - 3.0f * Unit);
	const auto At = [&](float Along, float Back, float Up) { return Origin + FVector2f(Along + Back * Slant, -Back * Deep - Up) * Unit; };
	const auto Block = [&](int32 Order, float X0, float X1, float Y0, float Y1, float Z0, float Z1, const FLinearColor& Tint) {
		Quad(Out, Order, Geometry, {At(X0, Y1, Z1), At(X1, Y1, Z1), At(X1, Y0, Z1), At(X0, Y0, Z1)}, Tint);
		Quad(Out, Order, Geometry, {At(X0, Y0, Z1), At(X1, Y0, Z1), At(X1, Y0, Z0), At(X0, Y0, Z0)}, Tint * FLinearColor(0.7f, 0.7f, 0.7f, 1.0f));
		Quad(Out, Order, Geometry, {At(X1, Y0, Z1), At(X1, Y1, Z1), At(X1, Y1, Z0), At(X1, Y0, Z0)}, Tint * FLinearColor(0.5f, 0.5f, 0.5f, 1.0f));
	};
	const FLinearColor Steel = Color::Rgb(0x8C949C);
	const FLinearColor Orange = Color::Rgb(0xD98A3D);
	TArray<FVector2f> Rim;
	for (int32 Step = 0; Step <= 32; ++Step)
	{
		const float Turn = UE_TWO_PI * Step / 32.0f;
		Rim.Add(At(12.0f + 11.0f * FMath::Cos(Turn), 9.0f + 9.0f * FMath::Sin(Turn), 0.0f));
	}
	Stroke(Out, Layer, Geometry, Rim, Orange, 2.0f);
	Block(Layer + 1, 60.0f, 82.0f, 6.0f, 24.0f, 0.0f, 12.0f, Color::Rgb(0x9A9C98));
	Quad(Out, Layer + 2, Geometry, {At(60.0f, 6.0f, 9.5f), At(82.0f, 6.0f, 9.5f), At(82.0f, 6.0f, 7.0f), At(60.0f, 6.0f, 7.0f)}, Color::Rgb(0x5FA8C8));
	Block(Layer + 1, 6.0f, 18.0f, 5.0f, 12.0f, 0.0f, 5.0f, Steel);
	Block(Layer + 2, 7.5f, 11.5f, 6.5f, 10.5f, 5.0f, 14.0f, Orange);
	for (const float Post : {26.0f, 38.0f, 50.0f})
	{
		Block(Layer + 1, Post, Post + 0.8f, 8.4f, 9.2f, 0.0f, 2.4f, Steel);
	}
	Block(Layer + 3, 18.0f, 60.0f, 7.6f, 9.6f, 2.2f, 2.9f, Color::Rgb(0x565D66));
	for (float Along = 21.0f; Along < 58.0f; Along += 5.0f)
	{
		Block(Layer + 4, Along, Along + 1.6f, 7.9f, 9.3f, 2.9f, 4.1f, Orange);
	}
	return Layer + 4;
}

int32 SStationView::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	using namespace FactoryArchitect;
	if (Look.Get().Trucks)
	{
		return PaintYard(Geometry, Out, Layer);
	}
	const StationRequest Now = Look.Get().Rail;
	const FVector2f Area = FVector2f(Geometry.GetLocalSize());
	constexpr float Approach = 14.0f;
	constexpr float Slant = 0.4f;
	constexpr float Deep = 0.5f;
	const float Length = static_cast<float>((Now.Cars + 1) * PlatformMeters);
	const float Width = static_cast<float>(StationLayout(Now.Cars, Now.Hall.Built).WidthTiles * TileMeters);
	const int32 Tiles = StationLayout(Now.Cars, Now.Hall.Built).WidthTiles;
	const int32 LengthTiles = (Now.Cars + 1) * 2;
	constexpr float Eaves = 24.0f;
	const std::vector<float> Tops = Now.Hall.Built ? HallTops(Now.Hall, Tiles, LengthTiles) : std::vector<float>();
	const float Tall = Now.Hall.Built ? Eaves + *std::max_element(Tops.begin(), Tops.end()) : 12.0f;
	const float RailAt = Width - static_cast<float>(StationRail(true, Now.Hall.Built));
	const float Unit = FMath::Min(Area.X / (Approach + Length + Width * Slant + 4.0f), Area.Y / (Width * Deep + Tall + 8.0f));
	const FVector2f Origin((Area.X - (Approach + Length + Width * Slant) * Unit) * 0.5f + Approach * Unit, Area.Y - 5.0f * Unit);
	const auto At = [&](float Along, float Across, float Height) { return Origin + FVector2f(Along + Across * Slant, -Across * Deep - Height) * Unit; };
	const auto Box = [&](int32 Order, float X0, float X1, float Y0, float Y1, float Z0, float Z1, const FLinearColor& Tint) {
		Quad(Out, Order, Geometry, {At(X0, Y1, Z1), At(X1, Y1, Z1), At(X1, Y0, Z1), At(X0, Y0, Z1)}, Tint);
		Quad(Out, Order, Geometry, {At(X0, Y0, Z1), At(X1, Y0, Z1), At(X1, Y0, Z0), At(X0, Y0, Z0)}, Tint * FLinearColor(0.7f, 0.7f, 0.7f, 1.0f));
		Quad(Out, Order, Geometry, {At(X1, Y0, Z1), At(X1, Y1, Z1), At(X1, Y1, Z0), At(X1, Y0, Z0)}, Tint * FLinearColor(0.5f, 0.5f, 0.5f, 1.0f));
	};
	const FLinearColor Floor = Color::Rgb(Now.Asphalt ? 0x3E444B : 0x9A9C98);
	Box(Layer, -Approach, 0.0f, RailAt - 8.0f, RailAt + 8.0f, -1.0f, 0.0f, Color::Rgb(0x9A9C98));
	Box(Layer, 0.0f, Length, 0.0f, Width, -1.0f, 0.0f, Floor);
	for (const float Offset : {-1.0f, 1.0f})
	{
		Stroke(Out, Layer + 1, Geometry, {At(-Approach, RailAt + Offset, 0.2f), At(Length, RailAt + Offset, 0.2f)}, Color::Rgb(0xD98A3D), 2.0f);
	}
	for (int32 Car = 0; Car <= Now.Cars; ++Car)
	{
		const float From = static_cast<float>(Car * PlatformMeters) + 0.6f;
		const float To = From + static_cast<float>(PlatformMeters) - 1.2f;
		const bool bStation = Car == Now.Cars;
		const FLinearColor Tint = Color::Rgb(bStation ? 0x4C9A6A : Now.Fluid ? 0x3F9FA6 : 0x5B84B1);
		Box(Layer + 2, From, To, RailAt + 4.0f, RailAt + 15.0f, 0.0f, bStation ? 9.0f : 4.0f, Tint);
		Box(Layer + 3, From, To, RailAt - 15.0f, RailAt - 4.0f, 0.0f, bStation ? 2.0f : 6.0f, Tint);
		if (bStation)
		{
			continue;
		}
		const float Middle = (From + To) * 0.5f;
		for (const bool bLeaves : {false, true})
		{
			const float X = Middle + (bLeaves ? 3.0f : -3.0f);
			const float Tip = bLeaves ? 0.8f : RailAt - 15.4f;
			const float Tail = bLeaves ? RailAt - 15.4f : 0.8f;
			const float Back = bLeaves ? 2.6f : -2.6f;
			Stroke(Out, Layer + 4, Geometry, {At(X, Tail, 0.4f), At(X, Tip, 0.4f)}, Color::Accent, 2.5f);
			Stroke(Out, Layer + 4, Geometry, {At(X - 1.6f, Tip + Back, 0.4f), At(X, Tip, 0.4f), At(X + 1.6f, Tip + Back, 0.4f)}, Color::Accent, 2.5f);
		}
	}
	return Now.Hall.Built ? PaintHall(Geometry, Out, Layer + 5, Now.Hall, LengthTiles, Tops, Length, Eaves, 8.0f, true, At) : Layer + 5;
}

// 벨트 쪽 앞에서 비스듬히 내려다본 트럭 정류장. 도로는 뒤에 있다.
int32 SStationView::PaintYard(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const
{
	using namespace FactoryArchitect;
	const YardRequest Now = Look.Get().Yard;
	const FVector2f Area = FVector2f(Geometry.GetLocalSize());
	constexpr float Slant = 0.4f;
	constexpr float Squash = 0.5f;
	constexpr float Verge = 6.0f;
	constexpr float RoadWide = 16.0f;
	const RoadLayout Layout = YardLayout(Now.Stops);
	const float Length = static_cast<float>(Layout.WidthTiles * TileMeters);
	const float Width = static_cast<float>(Layout.Slices.size() * TileMeters);
	const float Deep = Width + RoadWide;
	constexpr float Eaves = 16.0f;
	const int32 HallTiles = static_cast<int32>(Layout.Slices.size()) - 1;
	const std::vector<float> Tops = Now.Hall.Built ? HallTops(Now.Hall, HallTiles, Layout.WidthTiles) : std::vector<float>();
	const float Tall = Now.Hall.Built ? Eaves + *std::max_element(Tops.begin(), Tops.end()) : 0.0f;
	const float Unit = FMath::Min(Area.X / (Length + 2 * Verge + Deep * Slant), Area.Y / FMath::Max(Deep * Squash + 14.0f, (Width - 8.0f) * Squash + Tall + 6.0f));
	const FVector2f Origin((Area.X - (Length + Deep * Slant) * Unit) * 0.5f, Area.Y - 4.0f * Unit);
	const auto At = [&](float Along, float Across, float Height) { return Origin + FVector2f(Along + Across * Slant, -Across * Squash - Height) * Unit; };
	const auto Box = [&](int32 Order, float X0, float X1, float Y0, float Y1, float Z0, float Z1, const FLinearColor& Tint) {
		Quad(Out, Order, Geometry, {At(X0, Y1, Z1), At(X1, Y1, Z1), At(X1, Y0, Z1), At(X0, Y0, Z1)}, Tint);
		Quad(Out, Order, Geometry, {At(X0, Y0, Z1), At(X1, Y0, Z1), At(X1, Y0, Z0), At(X0, Y0, Z0)}, Tint * FLinearColor(0.7f, 0.7f, 0.7f, 1.0f));
		Quad(Out, Order, Geometry, {At(X1, Y0, Z1), At(X1, Y1, Z1), At(X1, Y1, Z0), At(X1, Y0, Z0)}, Tint * FLinearColor(0.5f, 0.5f, 0.5f, 1.0f));
	};
	const auto Arrow = [&](int32 Order, const FVector2f& From, const FVector2f& To, const FLinearColor& Tint) {
		const float X = To.X - From.X;
		const float Y = To.Y - From.Y;
		const float Size = 2.2f / FMath::Sqrt(X * X + Y * Y);
		Stroke(Out, Order, Geometry, {At(From.X, From.Y, 0.3f), At(To.X, To.Y, 0.3f)}, Tint, 2.5f);
		Stroke(Out, Order, Geometry, {At(To.X - (X + Y) * Size, To.Y - (Y - X) * Size, 0.3f), At(To.X, To.Y, 0.3f), At(To.X - (X - Y) * Size, To.Y - (Y + X) * Size, 0.3f)}, Tint, 2.5f);
	};
	Box(Layer, -Verge, Length + Verge, Width, Deep, -1.0f, 0.0f, Color::Rgb(0x9A9C98));
	Box(Layer, 0.0f, Length, 0.0f, Width, -1.0f, 0.0f, Color::Rgb(Now.Asphalt ? 0x3E444B : 0x8B8E8A));
	const float Mouth = static_cast<float>(YardMouthTiles * TileMeters);
	Stroke(Out, Layer + 1, Geometry, {At(Mouth, Width, 0.8f), At(Length - Mouth, Width, 0.8f)}, Color::Rgb(0xD0D3D6), 3.0f);
	const float Lane = Width - 12.0f;
	for (int32 Stop = 0; Stop < Now.Stops; ++Stop)
	{
		const float From = Mouth * (1.0f + 2.0f * Stop);
		Box(Layer + 3, From + 2.0f, From + 10.0f, Lane - 1.3f, Lane + 1.3f, 0.0f, 3.0f, Color::Rgb(0xD9A441));
		Box(Layer + 4, From, From + Mouth, 12.0f, Lane - 2.5f, 0.0f, 9.0f, Color::Rgb(Now.Fluid ? 0x3F9FA6 : 0x5B84B1));
		Arrow(Layer + 5, FVector2f(From + Mouth * 0.2f, 2.0f), FVector2f(From + Mouth * 0.2f, 11.0f), Color::Accent);
		Arrow(Layer + 5, FVector2f(From + Mouth * 0.5f, 2.0f), FVector2f(From + Mouth * 0.5f, 11.0f), FLinearColor::White);
		Arrow(Layer + 5, FVector2f(From + Mouth * 0.8f, 11.0f), FVector2f(From + Mouth * 0.8f, 2.0f), FLinearColor::White);
	}
	// 정류장에 가려도 들어오는 길은 보여야 한다.
	Arrow(Layer + 6, FVector2f(Mouth * 0.3f, Width + 5.0f), FVector2f(Mouth * 0.9f, Lane), Color::Good);
	Arrow(Layer + 6, FVector2f(Length - Mouth * 0.9f, Lane), FVector2f(Length - Mouth * 0.3f, Width + 5.0f), Color::Good);
	return Now.Hall.Built ? PaintHall(Geometry, Out, Layer + 7, Now.Hall, Layout.WidthTiles, Tops, Length, Eaves, 8.0f, false, At) : Layer + 7;
}
}
