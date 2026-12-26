// Copyright (C) Bas Blokzijl - All rights reserved.

// The small menus of the cutting room: the films, the looks of a title, and what can be done with a piece.

#include "W_WorldBuilderCuttingRoom.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCuttingRoomPopup"

namespace WorldBuilderCuttingRoomPopupPrivate
{
	constexpr int32 PopupZOrder = 10;
	constexpr float MenuWidth = 230.f;
	constexpr float FilmWidth = 380.f;
	constexpr float PresetWidth = 280.f;
	constexpr float ChoiceGap = 3.f;
	constexpr float ChoiceHeight = 46.f;
	constexpr float PopupEdge = 8.f;
	constexpr double BelowGap = 4.0;
}

void UW_WorldBuilderCuttingRoom::ClosePopup()
{
	if (IsValid(M_Widgets.Popup))
	{
		M_Widgets.Popup->RemoveFromParent();
	}
	M_Widgets.Popup = nullptr;
}

void UW_WorldBuilderCuttingRoom::OpenChoices(const FVector2D& Place, const float Width, const TArray<FWorldBuilderFilmChoice>& Choices)
{
	using namespace WorldBuilderCuttingRoomPopupPrivate;
	ClosePopup();
	UCanvasPanel* const Layer = WidgetTree->ConstructWidget<UCanvasPanel>();
	UWorldBuilderButton* const Cover = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Unseen = RTSSteel::EmptyBrush();
	Cover->SetStyle(RTSSteel::ButtonLook(Unseen, Unseen, Unseen));
	Cover->InitAction([this] { RunNextTick([this] { ClosePopup(); }); });
	UCanvasPanelSlot* const CoverSlot = Layer->AddChildToCanvas(Cover);
	CoverSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	CoverSlot->SetOffsets(FMargin(0.f));
	FLinearColor Fill = RTSSteel::PlainFill;
	Fill.A = 1.f;
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(Fill, RTSSteel::PlainRim));
	Plate->SetPadding(FMargin(PopupEdge));
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	for (const FWorldBuilderFilmChoice& Choice : Choices)
	{
		UWorldBuilderButton* const Line = Parts().MakeButton(Choice.Name, Choice.bIsChosen, [this, Action = Choice.Action]
		{
			RunNextTick([this, Action]
			{
				ClosePopup();
				Action();
			});
		}, Choice.bCanClick);
		Parts().AddSpaced(*Column, *Line, ChoiceGap);
	}
	Plate->SetContent(Parts().MakeSized(*Column, Width, 0.f));
	// A menu near the edge opens to the other side.
	const FVector2D Size(Width + PopupEdge * 2.0, Choices.Num() * ChoiceHeight + PopupEdge * 2.0);
	const FVector2D Whole(M_Canvas->GetCachedGeometry().GetLocalSize());
	const FVector2D Inside = Whole.GetMin() > 0.0 ? FVector2D::Max(FVector2D::Min(Place, Whole - Size), FVector2D::ZeroVector) : Place;
	UCanvasPanelSlot* const PlateSlot = Layer->AddChildToCanvas(Plate);
	PlateSlot->SetAutoSize(true);
	PlateSlot->SetPosition(Inside);
	UCanvasPanelSlot* const LayerSlot = M_Canvas->AddChildToCanvas(Layer);
	LayerSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	LayerSlot->SetOffsets(FMargin(0.f));
	LayerSlot->SetZOrder(PopupZOrder);
	M_Widgets.Popup = Layer;
}

FVector2D UW_WorldBuilderCuttingRoom::FindPlaceBelow(const UWidget& Other) const
{
	const FGeometry& Shape = Other.GetCachedGeometry();
	const FVector2D Corner = M_Canvas->GetCachedGeometry().AbsoluteToLocal(Shape.LocalToAbsolute(FVector2D(0.0, Shape.GetLocalSize().Y)));
	return Corner + FVector2D(0.0, WorldBuilderCuttingRoomPopupPrivate::BelowGap);
}

void UW_WorldBuilderCuttingRoom::OpenFilm(const int32 Number)
{
	StopPlaying();
	M_Editor->GetMission().FinishEdit();
	ClearOwnSoundSelection();
	Film().OpenFilm(Number);
	bM_EditsEnd = false;
	FollowFilm();
}

void UW_WorldBuilderCuttingRoom::OpenFilmList()
{
	TArray<FWorldBuilderFilmChoice> Choices;
	const int32 Open = Film().GetFilm();
	for (int32 Number = WorldBuilderFilmList::Intro; Number <= WorldBuilderShotLimits::MaxFlight; ++Number)
	{
		// A new film has no shots yet.
		const bool bIsThere = Number == WorldBuilderFilmList::Intro || Number == Open || WorldBuilderFilmList::GetCanPlay(Mission().Shots, Number)
			|| Mission().FilmClips.ContainsByPredicate([Number](const FWorldBuilderFilmClip& Clip) { return Clip.Film == Number; });
		if (bIsThere)
		{
			const FText Name = WorldBuilderFilmList::GetSummary(WorldBuilderFilmList::Get(Mission().Shots, Number));
			Choices.Add({Name, [this, Number] { OpenFilm(Number); }, Number == Open, true});
		}
	}
	const bool bHasRoom = WorldBuilderFilmList::FindFree(Mission()) != INDEX_NONE;
	Choices.Add({LOCTEXT("NewFilm", "New film"), [this]
	{
		M_Editor->GetMission().FinishEdit();
		const int32 Number = M_Editor->GetMission().StartFilm();
		if (Number != INDEX_NONE)
		{
			OpenFilm(Number);
		}
	}, false, bHasRoom});
	OpenChoices(FindPlaceBelow(*M_Widgets.FilmButton), WorldBuilderCuttingRoomPopupPrivate::FilmWidth, Choices);
}

void UW_WorldBuilderCuttingRoom::OpenPresetList(const UWidget& Below)
{
	const FWorldBuilderFilmClip* const Clip = Film().GetClip();
	if (not Clip)
	{
		return;
	}
	TArray<FWorldBuilderFilmChoice> Choices;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderTitlePreset::Count); ++Index)
	{
		const EWorldBuilderTitlePreset Preset = static_cast<EWorldBuilderTitlePreset>(Index);
		Choices.Add({WorldBuilderFilmLibrary::GetPresetName(Preset), [this, Preset]
		{
			ShowClip();
			Film().EditClip(LOCTEXT("ChangePreset", "Look of a title"), [Preset](FWorldBuilderFilmClip& Changed) { Changed.Preset = Preset; });
		}, Preset == Clip->Preset, true});
	}
	OpenChoices(FindPlaceBelow(Below), WorldBuilderCuttingRoomPopupPrivate::PresetWidth, Choices);
}

void UW_WorldBuilderCuttingRoom::OpenMenu(const FVector2D& ScreenPosition)
{
	const FWorldBuilderFilmItem Item = Film().GetSelected();
	if (not Item.GetIsSet())
	{
		return;
	}
	TArray<FWorldBuilderFilmChoice> Choices;
	if (Item.Kind != EWorldBuilderFilmItem::Marker)
	{
		const float Start = WorldBuilderFilmTimeline::GetStart(Mission(), Item);
		const float End = Start + WorldBuilderFilmTimeline::GetSeconds(Mission(), Item);
		const bool bCanCut = Film().GetPlayhead() > Start && Film().GetPlayhead() < End;
		Choices.Add({LOCTEXT("Cut", "Cut at the playhead"), [this] { SplitAtPlayhead(); }, false, bCanCut});
		Choices.Add({LOCTEXT("Copy", "Duplicate"), [this] { DuplicateSelected(); }});
	}
	Choices.Add({LOCTEXT("GoTo", "Playhead to its start"), [this, Item] { JumpTo(WorldBuilderFilmTimeline::GetStart(Mission(), Item)); }});
	Choices.Add({LOCTEXT("Delete", "Delete"), [this] { DeleteSelected(); }});
	OpenChoices(M_Canvas->GetCachedGeometry().AbsoluteToLocal(ScreenPosition), WorldBuilderCuttingRoomPopupPrivate::MenuWidth, Choices);
}

#undef LOCTEXT_NAMESPACE
