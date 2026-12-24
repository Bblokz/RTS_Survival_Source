// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMapNames.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace WorldBuilderMapNamesPrivate
{
	constexpr int32 NameSize = 13;
	constexpr float PlateOpacity = 0.6f;
	constexpr double GroupNameHeightCm = 1500.0;
	const FVector2D PlateEdge(5.0, 1.0);
}

void UWorldBuilderMapNames::InitNames(UWorldBuilderEditor* Editor, FGetName GetPointName, FGetName GetGroupName)
{
	M_Editor = Editor;
	M_GetPointName = MoveTemp(GetPointName);
	M_GetGroupName = MoveTemp(GetGroupName);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

int32 UWorldBuilderMapNames::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                                         const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                         const int32 LayerId, const FWidgetStyle& InWidgetStyle, const bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
	                                       bParentEnabled);
	if (not IsValid(M_Editor) || not M_Editor->GetIsReady())
	{
		return Layer;
	}
	PaintNames(AllottedGeometry, OutDrawElements, Layer + 1);
	return Layer + 2;
}

void UWorldBuilderMapNames::PaintNames(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer) const
{
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	if (Document.Header.Type == EWorldBuilderMapType::Skirmish || not M_Editor->GetIsShown(EWorldBuilderLayer::Points))
	{
		return;
	}
	for (const FWorldBuilderPoint& Point : Document.Mission.Points)
	{
		PaintName(Geometry, Elements, Layer, M_GetPointName(Point.Key), Point.Position, FWorldBuilderMissionEditor::PointHeightCm);
	}
	const EWorldBuilderTool Tool = M_Editor->GetSettings().Tool;
	const bool bShowsGroups = Tool == EWorldBuilderTool::Points || Tool == EWorldBuilderTool::Enemy
		|| Tool == EWorldBuilderTool::Objectives || Tool == EWorldBuilderTool::Triggers;
	if (not bShowsGroups)
	{
		return;
	}
	for (const FWorldBuilderGroup& Group : Document.Mission.Groups)
	{
		PaintName(Geometry, Elements, Layer, M_GetGroupName(Group.Key), Group.Position,
		          WorldBuilderMapNamesPrivate::GroupNameHeightCm);
	}
}

void UWorldBuilderMapNames::PaintName(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                      const FText& Name, const FVector2D& Position, const double HeightCm) const
{
	using namespace WorldBuilderMapNamesPrivate;
	const double Ground = M_Editor->GetTerrain()->GetGroundZ(FVector(Position, 0.0));
	FVector2D Place;
	constexpr bool bIsPlayerRelative = false;
	if (not UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), FVector(Position, Ground + HeightCm),
	                                                                   Place, bIsPlayerRelative))
	{
		return;
	}
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", NameSize);
	const FVector2D Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, Font));
	const FVector2D Corner = Place - FVector2D(Size.X * 0.5, Size.Y);
	FSlateDrawElement::MakeBox(Elements, Layer,
	                           Geometry.ToPaintGeometry(Size + PlateEdge * 2.0, FSlateLayoutTransform(Corner - PlateEdge)),
	                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None,
	                           FLinearColor(0.f, 0.f, 0.f, PlateOpacity));
	FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)), Name, Font,
	                            ESlateDrawEffect::None, FLinearColor::White);
}
