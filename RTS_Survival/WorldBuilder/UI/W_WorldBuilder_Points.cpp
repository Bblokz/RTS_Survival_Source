// Copyright (C) Bas Blokzijl - All rights reserved.

// The points of UW_WorldBuilder: their panel, and where the enemy panel uses them.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderGroupTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderPoints"

namespace WorldBuilderPointsPrivate
{
	constexpr int32 PointsPerRow = 2;
	constexpr float RowGap = 6.f;
	constexpr float SignGap = 4.f;
	constexpr float PlaceLabelWidth = 96.f;
	constexpr double CmPerMetre = 100.0;

	FText GetShapeName(const EWorldBuilderRegionShape Shape)
	{
		switch (Shape)
		{
		case EWorldBuilderRegionShape::Circle: return LOCTEXT("Circle", "Circle");
		case EWorldBuilderRegionShape::Box: return LOCTEXT("Box", "Box");
		default: return LOCTEXT("Point", "Point");
		}
	}

	const TCHAR* GetShapeIcon(const EWorldBuilderRegionShape Shape)
	{
		switch (Shape)
		{
		case EWorldBuilderRegionShape::Circle: return TEXT("RoundBrush");
		case EWorldBuilderRegionShape::Box: return TEXT("SquareBrush");
		default: return TEXT("Points");
		}
	}

	FText FormatMetres(const float Value)
	{
		return FText::Format(LOCTEXT("Metres", "{0} m"), FMath::RoundToInt32(Value));
	}

	/** What the place where a force appears is called. */
	FText GetFirstPlaceLabel(const EWorldBuilderGroupType Type)
	{
		switch (Type)
		{
		case EWorldBuilderGroupType::Guard: return LOCTEXT("StandsAt", "Stands at");
		case EWorldBuilderGroupType::AirDrop: return LOCTEXT("LandsAt", "Lands at");
		default: return LOCTEXT("AppearsAt", "Appears at");
		}
	}
}

FText UW_WorldBuilder::GetPointName(const int32 Key) const
{
	const FWorldBuilderPoint* const Point = M_Editor->GetDocument()->Mission.FindPoint(Key);
	if (not Point)
	{
		return LOCTEXT("OwnPlace", "Own place");
	}
	return Point->Name.TrimStartAndEnd().IsEmpty() ? LOCTEXT("Unnamed", "Unnamed point") : FText::FromString(Point->Name);
}

// --------------------------------------------------------------------------------------------------- Points panel

void UW_WorldBuilder::BuildPointsPanel(UPanelWidget& Body)
{
	const TArray<FWorldBuilderPoint>& Points = M_Editor->GetDocument()->Mission.Points;
	M_PanelNote->SetText(FText::Format(LOCTEXT("PointCount", "{0} / {1}"), Points.Num(), WorldBuilderMissionLimits::MaxPoints));
	AddPlacedShapes(Body);
	Parts().AddNote(Body, LOCTEXT("PointsNote",
		"Click the ground to place a point. Enemy forces can appear at points and move from point to point. Circles and boxes "
		"are regions: objectives can ask the player to reach or hold them. What uses a point moves along with it."));
	if (const FWorldBuilderPoint* const Selected = M_Editor->GetMission().GetSelectedPoint())
	{
		AddPointSettings(Body, *Selected);
	}
	if (Points.IsEmpty())
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("AllPoints", "On this map"));
	AddPointButtons(Body, M_Editor->GetMission().GetSelectedPointKey(), [this](const int32 Key)
	{
		M_Editor->GetMission().SelectPoint(Key);
		bM_NeedsRefresh = true;
		if (const FWorldBuilderPoint* const Point = M_Editor->GetDocument()->Mission.FindPoint(Key))
		{
			const FVector2D Place = Point->Position;
			RunNextTick([this, Place] { ShowPlace(Place); });
		}
	});
}

void UW_WorldBuilder::AddPlacedShapes(UPanelWidget& Body)
{
	using namespace WorldBuilderPointsPrivate;
	TArray<UWorldBuilderButton*> Tiles;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderRegionShape::Count); ++Index)
	{
		const EWorldBuilderRegionShape Shape = static_cast<EWorldBuilderRegionShape>(Index);
		const bool bIsActive = M_Editor->GetMission().GetPlacedShape() == Shape;
		Tiles.Add(Parts().MakeToolTile(GetShapeName(Shape), LoadIcon(GetShapeIcon(Shape)), bIsActive, [this, Shape]
		{
			M_Editor->GetMission().SetPlacedShape(Shape);
			bM_NeedsRefresh = true;
		}));
	}
	Parts().AddButtonRow(Body, Tiles);
}

void UW_WorldBuilder::AddPointButtons(UPanelWidget& Body, const int32 ChosenKey, TFunction<void(int32)> Choose,
                                      const bool bOnlyRegions)
{
	using namespace WorldBuilderPointsPrivate;
	TArray<UWorldBuilderButton*> Row;
	for (const FWorldBuilderPoint& Point : M_Editor->GetDocument()->Mission.Points)
	{
		if (bOnlyRegions && not Point.GetIsRegion())
		{
			continue;
		}
		const int32 Key = Point.Key;
		Row.Add(Parts().MakeButton(GetPointName(Key), Key == ChosenKey, [Choose, Key] { Choose(Key); }));
		if (Row.Num() == PointsPerRow)
		{
			Parts().AddButtonRow(Body, Row);
			Row.Reset();
		}
	}
	if (not Row.IsEmpty())
	{
		Parts().AddButtonRow(Body, Row);
	}
}

void UW_WorldBuilder::AddPointSettings(UPanelWidget& Body, const FWorldBuilderPoint& Point)
{
	using namespace WorldBuilderPointsPrivate;
	const int32 PointKey = Point.Key;
	Parts().AddHeading(Body, LOCTEXT("PointName", "Name of the selected point"));
	UWorldBuilderField* const Name = Parts().MakeField(FText::FromString(Point.Name));
	Name->SetSelectAllTextWhenFocused(true);
	Name->InitAction(WorldBuilderMissionLimits::MaxPointNameLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		M_Editor->GetMission().RenameSelectedPoint(Text.ToString(), bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Name, RowGap);
	AddRegionSettings(Body, Point);
	AddNewForceTiles(Body, PointKey);
	AddPointUsers(Body, PointKey);
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("DeletePoint", "Delete this point"), false, [this]
	{
		M_Editor->GetMission().DeleteSelectedPoint();
		bM_NeedsRefresh = true;
	})});
}

void UW_WorldBuilder::AddRegionSettings(UPanelWidget& Body, const FWorldBuilderPoint& Point)
{
	using namespace WorldBuilderPointsPrivate;
	TArray<UWorldBuilderButton*> Shapes;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderRegionShape::Count); ++Index)
	{
		const EWorldBuilderRegionShape Shape = static_cast<EWorldBuilderRegionShape>(Index);
		Shapes.Add(Parts().MakeButton(GetShapeName(Shape), Point.Shape == Shape, [this, Shape]
		{
			M_Editor->GetMission().SetSelectedShape(Shape);
		}));
	}
	Parts().AddButtonRow(Body, Shapes);
	if (not Point.GetIsRegion())
	{
		return;
	}
	const bool bIsCircle = Point.Shape == EWorldBuilderRegionShape::Circle;
	// A box is as long as twice its half size; for a circle its radius says more.
	const double PerMetre = bIsCircle ? CmPerMetre : CmPerMetre * 0.5;
	const FVector2D Shown = Point.HalfSize / PerMetre;
	const float Least = static_cast<float>(WorldBuilderMissionLimits::MinRegionCm / PerMetre);
	const float Most = static_cast<float>(WorldBuilderMissionLimits::MaxRegionCm / PerMetre);
	const auto AddSide = [this, &Body, Least, Most, PerMetre](const FText& Label, const float Value, const bool bIsNorth)
	{
		Parts().AddSlider(Body, {Label, Least, Most, Value, &FormatMetres, [this, PerMetre, bIsNorth](const float Metres, const bool bIsFinal)
		{
			const FWorldBuilderPoint* const Region = M_Editor->GetMission().GetSelectedPoint();
			if (not Region)
			{
				return;
			}
			FVector2D HalfSize = Region->HalfSize;
			(bIsNorth ? HalfSize.X : HalfSize.Y) = FMath::RoundToDouble(Metres) * PerMetre;
			M_Editor->GetMission().SetSelectedSize(HalfSize, bIsFinal);
		}});
	};
	constexpr bool bIsNorth = true;
	AddSide(bIsCircle ? LOCTEXT("Radius", "Radius") : LOCTEXT("NorthSide", "North to south"), static_cast<float>(Shown.X), bIsNorth);
	if (not bIsCircle)
	{
		AddSide(LOCTEXT("EastSide", "West to east"), static_cast<float>(Shown.Y), not bIsNorth);
	}
}

void UW_WorldBuilder::AddNewForceTiles(UPanelWidget& Body, const int32 PointKey)
{
	Parts().AddHeading(Body, LOCTEXT("NewHere", "New enemy force at this point"));
	TArray<UWorldBuilderButton*> Tiles;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderGroupType::Count); ++Index)
	{
		const EWorldBuilderGroupType Type = static_cast<EWorldBuilderGroupType>(Index);
		Tiles.Add(Parts().MakeToolTile(WorldBuilderGroupTexts::GetTypeName(Type), LoadIcon(WorldBuilderGroupTexts::GetIcon(Type)),
		                               false, [this, Type, PointKey] { PlaceGroupAtPoint(Type, PointKey); }));
	}
	Parts().AddButtonRow(Body, Tiles);
}

void UW_WorldBuilder::AddPointUsers(UPanelWidget& Body, const int32 PointKey)
{
	TArray<int32> Users;
	for (const FWorldBuilderGroup& Group : M_Editor->GetDocument()->Mission.Groups)
	{
		if (Group.GetUsesPoint(PointKey))
		{
			Users.Add(Group.Key);
		}
	}
	if (Users.IsEmpty())
	{
		Parts().AddNote(Body, LOCTEXT("NoUsers", "No enemy force uses this point yet."));
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("UsedBy", "Used by"));
	for (const int32 Key : Users)
	{
		const FWorldBuilderGroup* const Group = M_Editor->GetDocument()->Mission.FindGroup(Key);
		UTexture2D* const Picture = LoadIcon(WorldBuilderGroupTexts::GetIcon(Group->Type));
		Parts().AddButtonRow(Body, {Parts().MakePictureTextButton(GetGroupName(Key), Picture, false, [this, Key]
		{
			ShowEnemyGroup(Key);
		})});
	}
}

void UW_WorldBuilder::PlaceGroupAtPoint(const EWorldBuilderGroupType Type, const int32 PointKey)
{
	const int32 CountBefore = M_Editor->GetDocument()->Mission.Groups.Num();
	if (CountBefore >= WorldBuilderMissionLimits::MaxGroups)
	{
		ShowMessage(FText::Format(LOCTEXT("TooManyGroups", "The map cannot hold more than {0} enemy forces"), CountBefore), true);
		return;
	}
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	M_Editor->GetMission().PlaceGroupAtPoint(Type, PointKey);
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::ShowEnemyGroup(const int32 Key)
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	M_Editor->GetMission().SelectGroup(Key);
	bM_NeedsRefresh = true;
}

// ------------------------------------------------------------------------------------------ Places of enemy forces

void UW_WorldBuilder::AddGroupPlaces(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderPointsPrivate;
	AddPlaceRow(Body, GetFirstPlaceLabel(Group.Type), INDEX_NONE, Group.PointKey);
	if (not Group.GetHasRoute())
	{
		return;
	}
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Route", "Route: {0} of {1} stops"), Group.Route.Num(),
	                                       WorldBuilderMissionLimits::MaxRoutePoints));
	for (int32 Index = 0; Index < Group.Route.Num(); ++Index)
	{
		AddPlaceRow(Body, FText::Format(LOCTEXT("Stop", "Stop {0}"), Index + 1), Index, Group.Route[Index].PointKey);
	}
	if (Group.Route.Num() >= WorldBuilderMissionLimits::MaxRoutePoints)
	{
		return;
	}
	const bool bIsAdding = M_Editor->GetMission().GetClick() == EWorldBuilderEnemyClick::AddRoutePoint;
	const bool bIsListOpen = M_PlaceList.Open == FWorldBuilderPlaceList::NewStop;
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(bIsAdding ? LOCTEXT("StopRoute", "Route is complete") : LOCTEXT("AddRoute", "Click stops"), bIsAdding,
		                   [this]
		                   {
			                   M_Editor->GetMission().StartRoute();
			                   bM_NeedsRefresh = true;
		                   }),
		Parts().MakeButton(LOCTEXT("AddPointStop", "Add a point"), bIsListOpen, [this] { TogglePlaceList(FWorldBuilderPlaceList::NewStop); })
	});
	if (bIsAdding)
	{
		Parts().AddNote(Body, LOCTEXT("ClickStops", "Click points or the ground on the map, in the order of the route."));
	}
	if (bIsListOpen)
	{
		AddPlaceChoice(Body, FWorldBuilderPlaceList::NewStop, INDEX_NONE);
	}
}

void UW_WorldBuilder::AddPlaceRow(UPanelWidget& Body, const FText& Label, const int32 Stop, const int32 PointKey)
{
	using namespace WorldBuilderPointsPrivate;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* const Text = Parts().Steel().MakeText(Label, RTSSteel::SmallSize, M_Skin.Muted());
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Text, PlaceLabelWidth, 0.f))->SetVerticalAlignment(VAlign_Center);
	UWorldBuilderButton* const Choice = Parts().MakeDropdown(GetPointName(PointKey), [this, Stop] { TogglePlaceList(Stop); });
	Parts().AddTip(*Choice, LOCTEXT("PlaceTip", "Pick the point for this place, or drag it onto a point on the map"));
	Row->AddChildToHorizontalBox(Choice)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	const auto AddSign = [this, Row](const FText& Sign, const FText& Tip, TFunction<void()> Action)
	{
		UHorizontalBoxSlot* const SignSlot = Row->AddChildToHorizontalBox(Parts().MakeSignButton(Sign, Tip, MoveTemp(Action)));
		SignSlot->SetPadding(FMargin(SignGap, 0.f, 0.f, 0.f));
		SignSlot->SetVerticalAlignment(VAlign_Center);
	};
	if (Stop > 0)
	{
		AddSign(LOCTEXT("Up", "\u2191"), LOCTEXT("UpTip", "Earlier in the route"), [this, Stop] { M_Editor->GetMission().MoveStopUp(Stop); });
	}
	if (Stop != INDEX_NONE)
	{
		AddSign(LOCTEXT("Remove", "x"), LOCTEXT("RemoveTip", "Remove this stop"), [this, Stop] { M_Editor->GetMission().RemoveStop(Stop); });
	}
	Parts().AddSpaced(Body, *Row, RowGap);
	if (M_PlaceList.Open == Stop)
	{
		AddPlaceChoice(Body, Stop, PointKey);
	}
}

void UW_WorldBuilder::AddPlaceChoice(UPanelWidget& Body, const int32 Stop, const int32 PointKey)
{
	if (M_Editor->GetDocument()->Mission.Points.IsEmpty())
	{
		Parts().AddNote(Body, LOCTEXT("NoPoints", "This map has no points yet. Place them with Points (7) in the bar above."));
		return;
	}
	const bool bIsNew = Stop == FWorldBuilderPlaceList::NewStop;
	if (not bIsNew)
	{
		Parts().AddButtonRow(Body, {Parts().MakeButton(GetPointName(INDEX_NONE), PointKey == INDEX_NONE,
		                                               [this, Stop] { ChoosePlace(Stop, INDEX_NONE); })});
	}
	AddPointButtons(Body, PointKey, [this, Stop](const int32 Key) { ChoosePlace(Stop, Key); });
}

void UW_WorldBuilder::ChoosePlace(const int32 Stop, const int32 PointKey)
{
	if (Stop == FWorldBuilderPlaceList::NewStop)
	{
		// The list stays open: a route usually gets several stops.
		M_Editor->GetMission().AddStopAtPoint(PointKey);
		return;
	}
	M_PlaceList.Open = FWorldBuilderPlaceList::Closed;
	M_Editor->GetMission().SetPlace(Stop, PointKey);
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::TogglePlaceList(const int32 Place)
{
	const int32 GroupKey = M_Editor->GetMission().GetSelectedKey();
	const bool bIsOpen = M_PlaceList.GroupKey == GroupKey && M_PlaceList.Open == Place;
	M_PlaceList = {GroupKey, bIsOpen ? FWorldBuilderPlaceList::Closed : Place};
	bM_NeedsRefresh = true;
}

#undef LOCTEXT_NAMESPACE
