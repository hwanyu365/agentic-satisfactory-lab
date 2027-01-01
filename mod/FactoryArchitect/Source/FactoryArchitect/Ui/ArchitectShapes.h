#pragma once

#include "../Core/BuildingDesign.h"
#include "../Core/RailPlan.h"
#include "../Core/StationPlan.h"
#include "ArchitectTheme.h"
#include "Widgets/SLeafWidget.h"

namespace ArchitectUi
{
enum class EGlyph
{
	Check,
	Alert,
	Cross,
	Lock,
	Search
};

class SGlyph : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGlyph) : _Glyph(EGlyph::Check), _Color(FLinearColor::White), _Size(18.0f) {}
		SLATE_ATTRIBUTE(EGlyph, Glyph)
		SLATE_ATTRIBUTE(FLinearColor, Color)
		SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	TAttribute<EGlyph> Glyph;
	TAttribute<FLinearColor> Tint;
	float Size = 18.0f;
};

struct FRoadLook
{
	int32 WidthTiles = 2;
	bool bSteep = false;
	bool bAsphalt = false;
	bool bBarriers = true;
	int32 Tracks = 0;
	std::size_t Design = 0;
	bool bLanes = false;
	bool bRaisedBed = false;
};

class SRoadView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRoadView) : _DesiredSize(FVector2D(420, 170)) {}
		SLATE_ATTRIBUTE(FRoadLook, Look)
		SLATE_ARGUMENT(FVector2D, DesiredSize)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return Wanted; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	TAttribute<FRoadLook> Look;
	FVector2D Wanted;
};

class SLoopView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLoopView) {}
		SLATE_ATTRIBUTE(bool, Asphalt)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args) { Asphalt = Args._Asphalt; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420, 170); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	TAttribute<bool> Asphalt;
};

class SMineView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMineView) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420, 170); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
};

class SStationView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SStationView) {}
		SLATE_ATTRIBUTE(FactoryArchitect::DockRequest, Look)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args) { Look = Args._Look; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420, 170); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	int32 PaintYard(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const;

	TAttribute<FactoryArchitect::DockRequest> Look;
};

struct FBuildingLook
{
	std::size_t Style = 0;
	std::size_t Shape = 0;
	int32 WidthTiles = 4;
	bool bWithBuilding = true;
	bool bPiers = false;
	bool bCanopy = false;
	bool bSign = false;
	int32 Storeys = 1;
	double StoreyMeters = 0.0;
	int32 DepthTiles = 5;
	bool bSpires = false;
	double TopMeters = FactoryArchitect::EavesMeters;
	std::size_t Facade = 0;
	// 건물 없이 층을 쌓거나 토대를 깔 때의 폭. 아니면 0 이다.
	int32 DeckTiles = 0;
	// 1층에도 토대를 깐다.
	bool bGroundSlab = true;
};

// 건물을 앞에서 본 그림. 형태 정의의 높이를 그대로 그린다.
class SBuildingView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBuildingView) : _DesiredSize(FVector2D(96, 44)), _bDetailed(false) {}
		SLATE_ATTRIBUTE(FBuildingLook, Look)
		SLATE_ARGUMENT(FVector2D, DesiredSize)
		SLATE_ARGUMENT(bool, bDetailed)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return Wanted; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	TAttribute<FBuildingLook> Look;
	FVector2D Wanted;
	bool bDetailed = false;
};
}
