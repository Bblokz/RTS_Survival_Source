// Copyright (C) Bas Blokzijl - All rights reserved.

// The mirror tool of UW_WorldBuilder and its dialog.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderMinimap.h"
#include "WorldBuilderMirrorPreview.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMirrorDialog"

namespace WorldBuilderMirrorDialogPrivate
{
	constexpr int32 DialogGaps = 7;
	constexpr int32 DialogTurns = 90;
	constexpr float PictureSize = 224.f;
	constexpr float ColumnGap = 26.f;
	constexpr float SideGap = 5.f;

	bool GetIsFour(const EWorldBuilderMirrorWay Way)
	{
		return Way == EWorldBuilderMirrorWay::TurnFour || Way == EWorldBuilderMirrorWay::FlipFour;
	}

	FText GetWayName(const EWorldBuilderMirrorWay Way)
	{
		switch (Way)
		{
		case EWorldBuilderMirrorWay::Turn: return LOCTEXT("Turn", "Turn");
		case EWorldBuilderMirrorWay::Flip: return LOCTEXT("Flip", "Flip");
		case EWorldBuilderMirrorWay::TurnFour: return LOCTEXT("TurnFour", "Turn, four sides");
		default: return LOCTEXT("FlipFour", "Flip, four sides");
		}
	}

	FText GetWayNote(const EWorldBuilderMirrorWay Way)
	{
		switch (Way)
		{
		case EWorldBuilderMirrorWay::Turn:
			return LOCTEXT("TurnNote", "Copies one half onto the other, turned by half a circle. Fair for two sides.");
		case EWorldBuilderMirrorWay::Flip:
			return LOCTEXT("FlipNote", "Copies one half onto the other, as in a mirror. Fair for two sides.");
		case EWorldBuilderMirrorWay::TurnFour:
			return LOCTEXT("TurnFourNote", "Copies one quarter onto the other three, each turned further. Fair for four sides.");
		default:
			return LOCTEXT("FlipFourNote", "Copies one quarter onto the other three, as in two mirrors. Fair for four sides.");
		}
	}

	FText GetSideName(const EWorldBuilderMirrorSide Side)
	{
		switch (Side)
		{
		case EWorldBuilderMirrorSide::North: return LOCTEXT("North", "north");
		case EWorldBuilderMirrorSide::NorthEast: return LOCTEXT("NorthEast", "north-east");
		case EWorldBuilderMirrorSide::East: return LOCTEXT("East", "east");
		case EWorldBuilderMirrorSide::SouthEast: return LOCTEXT("SouthEast", "south-east");
		case EWorldBuilderMirrorSide::South: return LOCTEXT("South", "south");
		case EWorldBuilderMirrorSide::SouthWest: return LOCTEXT("SouthWest", "south-west");
		case EWorldBuilderMirrorSide::West: return LOCTEXT("West", "west");
		default: return LOCTEXT("NorthWest", "north-west");
		}
	}

	FText GetPartName(const FWorldBuilderMirrorOptions& Options)
	{
		return FText::Format(GetIsFour(Options.Way) ? LOCTEXT("Quarter", "the {0} quarter") : LOCTEXT("HalfPart", "the {0} half"),
		                     GetSideName(Options.Side));
	}

	FText FormatSeam(const float Value)
	{
		const int32 Metres = FMath::RoundToInt32(Value);
		return Metres == 0 ? LOCTEXT("HardSeam", "off") : FText::Format(LOCTEXT("SeamMetres", "{0} m"), Metres);
	}
}

void UW_WorldBuilder::Mirror()
{
	const FText Problem = M_Editor->Mirror();
	const bool bIsProblem = not Problem.IsEmpty();
	ShowMessage(bIsProblem ? Problem : LOCTEXT("Mirrored", "The map is mirrored. Ctrl + Z takes it back."), bIsProblem);
}

FText UW_WorldBuilder::DescribeMirror() const
{
	using namespace WorldBuilderMirrorDialogPrivate;
	const FWorldBuilderMirrorOptions& Options = M_Editor->GetMirrorOptions();
	const bool bIsTurn = Options.Way == EWorldBuilderMirrorWay::Turn || Options.Way == EWorldBuilderMirrorWay::TurnFour;
	return FText::Format(LOCTEXT("MirrorNow", "Mirror copies {0} onto the rest of the map, {1}. Mirror options changes that."),
	                     GetPartName(Options), bIsTurn ? LOCTEXT("Turned", "turned") : LOCTEXT("Flipped", "flipped"));
}

void UW_WorldBuilder::OpenMirrorDialog()
{
	M_Editor->GetMission().FinishEdit();
	BuildMirrorDialog();
}

void UW_WorldBuilder::ChangeMirror(const TFunctionRef<void(FWorldBuilderMirrorOptions&)> Change)
{
	FWorldBuilderMirrorOptions Options = M_Editor->GetMirrorOptions();
	Change(Options);
	M_Editor->SetMirrorOptions(Options);
	// The note in the terrain panel names the part.
	bM_NeedsRefresh = true;
	RunNextTick([this] { BuildMirrorDialog(); });
}

void UW_WorldBuilder::BuildMirrorDialog()
{
	using namespace WorldBuilderMirrorDialogPrivate;
	const FWorldBuilderMirrorOptions Options = M_Editor->GetMirrorOptions();
	UVerticalBox* const Body = OpenDialog(LOCTEXT("Title", "Mirror options"), RTSSteel::PanelSize(DialogGaps, DialogTurns));
	Parts().AddHeading(*Body, LOCTEXT("HowHeading", "How to mirror"));
	TArray<UWorldBuilderButton*> Ways;
	for (const EWorldBuilderMirrorWay Way : {EWorldBuilderMirrorWay::Turn, EWorldBuilderMirrorWay::Flip,
		     EWorldBuilderMirrorWay::TurnFour, EWorldBuilderMirrorWay::FlipFour})
	{
		Ways.Add(Parts().MakeButton(GetWayName(Way), Options.Way == Way, [this, Way]
		{
			ChangeMirror([Way](FWorldBuilderMirrorOptions& Changed) { Changed.Way = Way; });
		}));
	}
	Parts().AddButtonRow(*Body, Ways);
	Parts().AddNote(*Body, GetWayNote(Options.Way));

	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Parts().AddSpaced(*Body, *Row, RTSSteel::SectionGap);
	AddMirrorSource(*Row, Options);
	AddMirrorResult(*Row, Options);
	AddMirrorChecks(*Row, Options);

	const FText Problem = M_Editor->FindMirrorProblem();
	const bool bCanMirror = Problem.IsEmpty();
	// Always there, so the buttons below do not jump.
	Parts().AddNote(*Body, bCanMirror ? LOCTEXT("UndoNote", "Ctrl + Z takes the whole step back.") : Problem, not bCanMirror);
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("Reset", "Usual settings"), false, [this]
		{
			const EWorldBuilderMapType Type = M_Editor->GetDocument()->Header.Type;
			ChangeMirror([Type](FWorldBuilderMirrorOptions& Changed) { Changed = FWorldBuilderMirrorOptions::MakeFor(Type); });
		}),
		Parts().MakeButton(LOCTEXT("MirrorNowButton", "Mirror the map"), true, [this]
		{
			RunNextTick([this] { CloseDialog(); Mirror(); });
		}, bCanMirror),
		Parts().MakeButton(LOCTEXT("Close", "Close"), false, [this] { RunNextTick([this] { CloseDialog(); }); })
	});
}

void UW_WorldBuilder::AddMirrorSource(UHorizontalBox& Row, const FWorldBuilderMirrorOptions& Options)
{
	using namespace WorldBuilderMirrorDialogPrivate;
	const auto MakeSide = [this, &Options](const EWorldBuilderMirrorSide Side, const FText& Sign)
	{
		FWorldBuilderMirrorOptions Shown = Options;
		Shown.Side = Side;
		const FText Tip = FText::Format(LOCTEXT("CopyPart", "Copy {0}"), GetPartName(Shown));
		return Parts().MakeSignButton(Sign, Tip, [this, Side]
		{
			ChangeMirror([Side](FWorldBuilderMirrorOptions& Changed) { Changed.Side = Side; });
		}, Side == Options.Side);
	};
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(Parts().Steel().MakeText(LOCTEXT("SourceHeading", "Part to copy"), RTSSteel::SmallSize,
	                                                       M_Skin.Bright(), true));
	const auto AddLine = [this, Column](UWidget* Left, UWidget* Middle, UWidget* Right)
	{
		UHorizontalBox* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		UHorizontalBoxSlot* const LeftSlot = Line->AddChildToHorizontalBox(Left);
		LeftSlot->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* const MiddleSlot = Line->AddChildToHorizontalBox(Middle);
		MiddleSlot->SetPadding(FMargin(SideGap, 0.f));
		MiddleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		MiddleSlot->SetHorizontalAlignment(HAlign_Center);
		Line->AddChildToHorizontalBox(Right)->SetVerticalAlignment(VAlign_Center);
		Column->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, SideGap, 0.f, 0.f));
	};
	UWorldBuilderMirrorPreview* const Preview = MakeMirrorPreview(Options, false);
	AddLine(MakeSide(EWorldBuilderMirrorSide::NorthWest, LOCTEXT("SignNW", "NW")),
	        MakeSide(EWorldBuilderMirrorSide::North, LOCTEXT("SignN", "N")),
	        MakeSide(EWorldBuilderMirrorSide::NorthEast, LOCTEXT("SignNE", "NE")));
	AddLine(MakeSide(EWorldBuilderMirrorSide::West, LOCTEXT("SignW", "W")), Parts().MakeSized(*Preview, PictureSize, PictureSize),
	        MakeSide(EWorldBuilderMirrorSide::East, LOCTEXT("SignE", "E")));
	AddLine(MakeSide(EWorldBuilderMirrorSide::SouthWest, LOCTEXT("SignSW", "SW")),
	        MakeSide(EWorldBuilderMirrorSide::South, LOCTEXT("SignS", "S")),
	        MakeSide(EWorldBuilderMirrorSide::SouthEast, LOCTEXT("SignSE", "SE")));
	Row.AddChildToHorizontalBox(Column);
}

UWorldBuilderMirrorPreview* UW_WorldBuilder::MakeMirrorPreview(const FWorldBuilderMirrorOptions& Options, const bool bShowResult)
{
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	const bool bNewStarts = bShowResult && Options.bStarts;
	TArray<FVector2D> Places;
	for (const FWorldBuilderStart& Start : bNewStarts ? WorldBuilderMirror::FindStarts(Document, Options) : Document.Header.Starts)
	{
		Places.Add(Start.Position / Document.Header.GetHalfExtentCm());
	}
	UWorldBuilderMirrorPreview* const Preview =
		WidgetTree->ConstructWidget<UWorldBuilderMirrorPreview>(UWorldBuilderMirrorPreview::StaticClass());
	Preview->InitPreview(M_Overview.Minimap->GetPicture(), Options, Places, bShowResult);
	return Preview;
}

void UW_WorldBuilder::AddMirrorResult(UHorizontalBox& Row, const FWorldBuilderMirrorOptions& Options)
{
	using namespace WorldBuilderMirrorDialogPrivate;
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(Parts().Steel().MakeText(LOCTEXT("ResultHeading", "Map after mirroring"), RTSSteel::SmallSize,
	                                                       M_Skin.Bright(), true));
	UWidget* const Picture = Parts().MakeSized(*MakeMirrorPreview(Options, true), PictureSize, PictureSize);
	UVerticalBoxSlot* const PictureSlot = Column->AddChildToVerticalBox(Picture);
	// Level with the picture of the part to copy, which has a row of buttons above it.
	PictureSlot->SetPadding(FMargin(0.f, FWorldBuilderParts::SignButtonHeight + SideGap * 2.f, 0.f, 0.f));
	const bool bIsExact = Options.bHeights && Options.bPaint && Options.bObjects && Options.bClearRest;
	if (not bIsExact)
	{
		UTextBlock* const Note = Parts().Steel().MakeText(LOCTEXT("PictureNote", "Roughly: the picture copies all."),
		                                                  RTSSteel::SmallSize, M_Skin.Muted());
		Column->AddChildToVerticalBox(Note)->SetPadding(FMargin(0.f, SideGap, 0.f, 0.f));
	}
	Row.AddChildToHorizontalBox(Column)->SetPadding(FMargin(ColumnGap, 0.f, 0.f, 0.f));
}

void UW_WorldBuilder::AddMirrorChecks(UHorizontalBox& Row, const FWorldBuilderMirrorOptions& Options)
{
	using namespace WorldBuilderMirrorDialogPrivate;
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	UHorizontalBoxSlot* const ColumnSlot = Row.AddChildToHorizontalBox(Column);
	ColumnSlot->SetPadding(FMargin(ColumnGap, 0.f, 0.f, 0.f));
	ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	const auto AddOption = [this, Column, &Options](const FText& Label, bool FWorldBuilderMirrorOptions::* Flag)
	{
		Parts().AddCheck(*Column, Label, Options.*Flag, [this, Flag]
		{
			ChangeMirror([Flag](FWorldBuilderMirrorOptions& Changed) { Changed.*Flag = not (Changed.*Flag); });
		});
	};
	Column->AddChildToVerticalBox(Parts().Steel().MakeText(LOCTEXT("WhatHeading", "What to copy"), RTSSteel::SmallSize,
	                                                       M_Skin.Bright(), true));
	AddOption(LOCTEXT("Heights", "Shape of the ground"), &FWorldBuilderMirrorOptions::bHeights);
	AddOption(LOCTEXT("Paint", "Paint"), &FWorldBuilderMirrorOptions::bPaint);
	AddOption(LOCTEXT("Objects", "Objects"), &FWorldBuilderMirrorOptions::bObjects);
	AddOption(LOCTEXT("StartPositions", "Start positions"), &FWorldBuilderMirrorOptions::bStarts);
	if (M_Editor->GetDocument()->Header.Type != EWorldBuilderMapType::Skirmish)
	{
		AddOption(LOCTEXT("Forces", "Enemy forces and points"), &FWorldBuilderMirrorOptions::bForces);
	}
	AddOption(LOCTEXT("Clear", "Clear the other side first"), &FWorldBuilderMirrorOptions::bClearRest);
	Parts().AddSlider(*Column, {LOCTEXT("Seam", "Soft seam"), 0.f, WorldBuilderMirror::MaxSeamM, Options.SeamM,
		&FormatSeam, [this](const float Value, bool)
		{
			FWorldBuilderMirrorOptions Changed = M_Editor->GetMirrorOptions();
			Changed.SeamM = FMath::RoundToFloat(Value);
			M_Editor->SetMirrorOptions(Changed);
		}});
}

#undef LOCTEXT_NAMESPACE
