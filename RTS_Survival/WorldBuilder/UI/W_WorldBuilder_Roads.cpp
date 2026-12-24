// Copyright (C) Bas Blokzijl - All rights reserved.

// The road panel of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderRoads"

namespace WorldBuilderRoadsPrivate
{
	constexpr float TileSize = 84.f;
	constexpr int32 TileNameLines = 1;
	constexpr float TileGap = 6.f;
	constexpr float CmPerMetre = 100.f;

	const TCHAR* GetRoadPicture(const EWorldBuilderRoadKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderRoadKind::WornAsphalt: return TEXT("RoadWornAsphalt");
		case EWorldBuilderRoadKind::Cobbles: return TEXT("RoadCobbles");
		case EWorldBuilderRoadKind::Gravel: return TEXT("RoadGravel");
		case EWorldBuilderRoadKind::CartTrack: return TEXT("RoadCartTrack");
		case EWorldBuilderRoadKind::Footpath: return TEXT("RoadFootpath");
		default: return TEXT("RoadAsphalt");
		}
	}

	FText FormatWidth(const float Value)
	{
		FNumberFormattingOptions OneDecimal;
		OneDecimal.SetMinimumFractionalDigits(1).SetMaximumFractionalDigits(1);
		return FText::Format(LOCTEXT("Metres", "{0} m"), FText::AsNumber(Value, &OneDecimal));
	}
}

FText UW_WorldBuilder::GetRoadName(const EWorldBuilderRoadKind Kind)
{
	switch (Kind)
	{
	case EWorldBuilderRoadKind::WornAsphalt: return LOCTEXT("WornAsphalt", "War-torn");
	case EWorldBuilderRoadKind::Cobbles: return LOCTEXT("Cobbles", "Cobbles");
	case EWorldBuilderRoadKind::Gravel: return LOCTEXT("Gravel", "Gravel");
	case EWorldBuilderRoadKind::CartTrack: return LOCTEXT("CartTrack", "Cart track");
	case EWorldBuilderRoadKind::Footpath: return LOCTEXT("Footpath", "Footpath");
	default: return LOCTEXT("Asphalt", "Asphalt");
	}
}

void UW_WorldBuilder::BuildRoadsPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderRoadsPrivate;
	const FWorldBuilderRoadEditor& Roads = M_Editor->GetRoads();
	M_PanelNote->SetText(FText::Format(LOCTEXT("RoadCount", "{0} / {1}"), M_Editor->GetDocument()->Roads.Num(),
	                                   WorldBuilderRoadLimits::MaxRoads));
	AddRoadKinds(Body);
	Parts().AddSlider(Body, {LOCTEXT("Width", "Width"), WorldBuilderRoadLimits::MinWidthCm / CmPerMetre,
		WorldBuilderRoadLimits::MaxWidthCm / CmPerMetre, Roads.GetWidth() / CmPerMetre, &FormatWidth,
		[this](const float Value, const bool bIsFinal) { M_Editor->GetRoads().SetWidth(Value * CmPerMetre, bIsFinal); }});
	if (Roads.GetIsFull())
	{
		constexpr bool bIsWarning = true;
		Parts().AddNote(Body, FText::Format(LOCTEXT("RoadsFull", "A map can have {0} roads, and a road {1} points."),
		                                    WorldBuilderRoadLimits::MaxRoads, WorldBuilderRoadLimits::MaxPoints), bIsWarning);
	}
	if (Roads.GetSelectedRoad())
	{
		AddRoadActions(Body);
		return;
	}
}

void UW_WorldBuilder::AddRoadKinds(UPanelWidget& Body)
{
	using namespace WorldBuilderRoadsPrivate;
	UWrapBox* const Tiles = WidgetTree->ConstructWidget<UWrapBox>();
	Tiles->SetInnerSlotPadding(FVector2D(TileGap));
	Parts().AddSpaced(Body, *Tiles, TileGap);
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderRoadKind::Count); ++Index)
	{
		const EWorldBuilderRoadKind Kind = static_cast<EWorldBuilderRoadKind>(Index);
		const bool bIsActive = M_Editor->GetRoads().GetKind() == Kind;
		Tiles->AddChildToWrapBox(Parts().MakeTile(GetRoadName(Kind), LoadIcon(GetRoadPicture(Kind)), TileSize, bIsActive,
		                                          [this, Kind]
		{
			M_Editor->GetRoads().SetKind(Kind);
			bM_NeedsRefresh = true;
		}, TileNameLines));
	}
}

void UW_WorldBuilder::AddRoadActions(UPanelWidget& Body)
{
	Parts().AddHeading(Body, LOCTEXT("SelectedRoad", "Selected road"));
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("LevelGround", "Level the ground"), LoadIcon(TEXT("LevelRoad")), false, [this]
		{
			M_Editor->LevelRoad();
		}),
		Parts().MakePictureTextButton(LOCTEXT("DeleteRoad", "Delete road"), LoadIcon(TEXT("Delete")), false, [this]
		{
			M_Editor->GetRoads().DeleteRoad();
		})
	});
}

#undef LOCTEXT_NAMESPACE
