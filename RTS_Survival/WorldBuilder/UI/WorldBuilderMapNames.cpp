// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMapNames.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerSearch.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMapNames"

namespace WorldBuilderMapNamesPrivate
{
	constexpr int32 NameSize = 13;
	constexpr float PlateOpacity = 0.6f;
	constexpr double GroupNameHeightCm = 1500.0;
	const FVector2D PlateEdge(5.0, 1.0);
	constexpr int32 TriggerSize = 10;
	constexpr int32 MostTriggers = 3;
	const FLinearColor TriggerColor = FLinearColor::FromSRGBColor(FColor(0xff, 0xc6, 0x5c));

	/** A line of text on the map, in the middle below a place of the screen. */
	struct FLine
	{
		FText Text;
		FSlateFontInfo Font;
		FLinearColor Color;
		FVector2D Size;

		/** @param Scale Of the screen: small letters are not exactly as much narrower as the screen is smaller. */
		FLine(const FText& NewText, const int32 FontSize, const FLinearColor& NewColor, const float Scale)
			: Text(NewText)
			, Font(FCoreStyle::GetDefaultFontStyle("Bold", FontSize))
			, Color(NewColor)
			, Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(NewText, Font, Scale) / Scale)
		{
		}
	};
}

TArray<FText> UWorldBuilderMapNames::ListTriggerLines(const FWorldBuilderMission& Mission, const TArray<int32>& Triggers)
{
	using namespace WorldBuilderMapNamesPrivate;
	TArray<FText> Lines;
	const int32 Shown = Triggers.Num() > MostTriggers ? MostTriggers - 1 : Triggers.Num();
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		Lines.Add(WorldBuilderTriggerChoices::GetTriggerName(Mission, Triggers[Index]));
	}
	if (Shown < Triggers.Num())
	{
		Lines.Add(FText::Format(LOCTEXT("MoreTriggers", "+ {0} more"), Triggers.Num() - Shown));
	}
	return Lines;
}

const TArray<FText>& UWorldBuilderMapNames::FindTriggers(const int32 PointKey) const
{
	const uint32 Revision = M_Editor->GetHistory().GetRevision();
	if (Revision != M_FoundAt)
	{
		M_Triggers.Reset();
		M_FoundAt = Revision;
	}
	if (const TArray<FText>* const Known = M_Triggers.Find(PointKey))
	{
		return *Known;
	}
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderTriggerUse Use{EWorldBuilderField::Place, PointKey};
	return M_Triggers.Add(PointKey, ListTriggerLines(Mission, WorldBuilderTriggerSearch::ListUsers(Mission, Use)));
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
	const bool bIsForFilms = M_Editor->GetSettings().Tool == EWorldBuilderTool::Intro;
	if (bIsForFilms || Document.Header.Type == EWorldBuilderMapType::Skirmish || not M_Editor->GetIsShown(EWorldBuilderLayer::Points))
	{
		return;
	}
	const bool bShowsTriggers = M_Editor->GetView().bShowsTriggerNames;
	for (const FWorldBuilderPoint& Point : Document.Mission.Points)
	{
		PaintName(Geometry, Elements, Layer, M_GetPointName(Point.Key), Point.Position, FWorldBuilderMissionEditor::PointHeightCm,
		          bShowsTriggers ? FindTriggers(Point.Key) : TArray<FText>());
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
                                      const FText& Name, const FVector2D& Position, const double HeightCm,
                                      const TArray<FText>& Triggers) const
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
	const float Scale = FMath::Max(Geometry.Scale, UE_KINDA_SMALL_NUMBER);
	TArray<FLine> Lines = {FLine(Name, NameSize, FLinearColor::White, Scale)};
	for (const FText& Trigger : Triggers)
	{
		Lines.Emplace(Trigger, TriggerSize, TriggerColor, Scale);
	}
	FVector2D Size = FVector2D::ZeroVector;
	for (const FLine& Line : Lines)
	{
		Size = FVector2D(FMath::Max(Size.X, Line.Size.X), Size.Y + Line.Size.Y);
	}
	// The name stays where it is without triggers.
	const FVector2D Corner = Place - FVector2D(Size.X * 0.5, Lines[0].Size.Y);
	FSlateDrawElement::MakeBox(Elements, Layer,
	                           Geometry.ToPaintGeometry(Size + PlateEdge * 2.0, FSlateLayoutTransform(Corner - PlateEdge)),
	                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None,
	                           FLinearColor(0.f, 0.f, 0.f, PlateOpacity));
	double Top = Corner.Y;
	for (const FLine& Line : Lines)
	{
		const FVector2D LineCorner(Place.X - Line.Size.X * 0.5, Top);
		FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(Line.Size, FSlateLayoutTransform(LineCorner)), Line.Text,
		                            Line.Font, ESlateDrawEffect::None, Line.Color);
		Top += Line.Size.Y;
	}
}

#undef LOCTEXT_NAMESPACE
