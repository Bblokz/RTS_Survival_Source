// Copyright (C) Bas Blokzijl - All rights reserved.

// The films panel of UW_WorldBuilder: the intro before a mission, and the films that triggers play.

#include "W_WorldBuilder.h"

#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFilmsPanel"

namespace WorldBuilderFilmsPanelPrivate
{
	constexpr float FilmGap = 12.f;

	float RoundSeconds(const float Seconds)
	{
		constexpr float Step = 0.5f;
		return FMath::RoundToFloat(Seconds / Step) * Step;
	}

	FText GetShotName(const FWorldBuilderShot& Shot, const int32 Number)
	{
		const FString Caption = Shot.Caption.TrimStartAndEnd();
		return FText::Format(LOCTEXT("ShotLine", "{0}. {1} ({2})"), Number,
		                     Caption.IsEmpty() ? LOCTEXT("NoCaption", "No caption") : FText::FromString(Caption),
		                     WorldBuilderFilmList::GetSecondsText(Shot.Seconds));
	}
}

void UW_WorldBuilder::BuildFilmsPanel(UPanelWidget& Body)
{
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const int32 Open = M_Editor->GetMission().GetOpenFilm();
	M_PanelNote->SetText(FText::Format(LOCTEXT("ShotCount", "{0} / {1}"), Mission.Shots.Num(), WorldBuilderShotLimits::MaxShots));
	for (int32 Number = WorldBuilderFilmList::Intro; Number <= WorldBuilderShotLimits::MaxFlight; ++Number)
	{
		// A new film has no shots yet.
		const bool bIsShown = Number == WorldBuilderFilmList::Intro || Number == Open || WorldBuilderFilmList::GetCanPlay(Mission.Shots, Number);
		if (bIsShown)
		{
			AddFilmHeading(Body, Number);
		}
		if (Number == Open)
		{
			AddFilmShots(Body, Number);
		}
	}
	const bool bHasRoom = Mission.Shots.Num() < WorldBuilderShotLimits::MaxShots
		&& WorldBuilderFilmList::FindFree(Mission) != INDEX_NONE;
	Parts().AddSpaced(Body, *Parts().MakeButton(LOCTEXT("NewFilm", "New film"), false, [this]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().StartFilm();
		bM_NeedsRefresh = true;
	}, bHasRoom), WorldBuilderFilmsPanelPrivate::FilmGap);
	if (const FWorldBuilderShot* const Shot = M_Editor->GetMission().GetShot())
	{
		AddShotSettings(Body, *Shot, M_Editor->GetMission().GetSelectedShot());
	}
	if (Open != WorldBuilderFilmList::Intro)
	{
		AddTriggerUsers(Body, EWorldBuilderField::Film, Open);
	}
}

void UW_WorldBuilder::AddFilmHeading(UPanelWidget& Body, const int32 Number)
{
	const FWorldBuilderFilmInfo Film = WorldBuilderFilmList::Get(M_Editor->GetDocument()->Mission.Shots, Number);
	Parts().AddSpaced(Body, *Parts().MakeDropdown(WorldBuilderFilmList::GetSummary(Film), [this, Number]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().OpenFilm(Number);
		bM_NeedsRefresh = true;
	}), WorldBuilderFilmsPanelPrivate::FilmGap);
}

void UW_WorldBuilder::AddFilmShots(UPanelWidget& Body, const int32 Number)
{
	const TArray<FWorldBuilderShot>& Shots = M_Editor->GetDocument()->Mission.Shots;
	const int32 Selected = M_Editor->GetMission().GetSelectedShot();
	int32 Count = 0;
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		if (Shots[Index].Flight != Number)
		{
			continue;
		}
		const FText Name = WorldBuilderFilmsPanelPrivate::GetShotName(Shots[Index], ++Count);
		Parts().AddButtonRow(Body, {Parts().MakeButton(Name, Index == Selected, [this, Index]
		{
			M_Editor->GetMission().FinishEdit();
			M_Editor->GetMission().SelectShot(Index);
			bM_NeedsRefresh = true;
		})});
	}
	const bool bHasRoom = Shots.Num() < WorldBuilderShotLimits::MaxShots;
	const bool bIsEmpty = Count == 0;
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddShot", "Add a shot from this view"), bIsEmpty,
	                                               [this] { AddShotFromView(); }, bHasRoom)});
	if (not bIsEmpty)
	{
		Parts().AddButtonRow(Body, {Parts().MakePictureTextButton(LOCTEXT("PlayFilm", "Play"), LoadIcon(TEXT("Play")), false,
		                                                          [this, Number] { PlayFilm(Number); })});
	}
}

void UW_WorldBuilder::PlayFilm(const int32 Number)
{
	M_Editor->GetMission().FinishEdit();
	RunNextTick([this, Number]
	{
		if (M_Controller.IsValid())
		{
			M_Controller->ShowShots(WorldBuilderShots::ListFlight(M_Editor->GetDocument()->Mission.Shots, Number));
		}
	});
}

void UW_WorldBuilder::AddShotSettings(UPanelWidget& Body, const FWorldBuilderShot& Shot, const int32 Index)
{
	using namespace WorldBuilderFilmsPanelPrivate;
	Parts().AddHeading(Body, FText::Format(LOCTEXT("ShotHeading", "Shot {0}"),
	                                       WorldBuilderShots::GetNumberInFilm(M_Editor->GetDocument()->Mission.Shots, Index)));
	UWorldBuilderField* const Field = Parts().MakeField(FText::FromString(Shot.Caption));
	Field->SetHintText(LOCTEXT("CaptionHint", "Caption, or nothing"));
	Field->InitAction(WorldBuilderShotLimits::MaxCaptionLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		M_Editor->GetMission().EditShot(LOCTEXT("EditCaption", "Caption of the shot"),
		                                [&Text](FWorldBuilderShot& Changed) { Changed.Caption = Text.ToString(); }, bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Field, RTSSteel::SectionGap);
	Parts().AddSlider(Body, {LOCTEXT("Length", "Length"), WorldBuilderShotLimits::MinSeconds, WorldBuilderShotLimits::MaxSeconds,
		Shot.Seconds, [](const float Value) { return WorldBuilderFilmList::GetSecondsText(RoundSeconds(Value)); },
		[this](const float Value, const bool bIsFinal)
		{
			M_Editor->GetMission().EditShot(LOCTEXT("EditLength", "Length of the shot"),
			                                [Value](FWorldBuilderShot& Changed) { Changed.Seconds = RoundSeconds(Value); }, bIsFinal);
		}});
	AddShotViews(Body, Shot);
	AddShotActions(Body, Index);
}

void UW_WorldBuilder::AddShotViews(UPanelWidget& Body, const FWorldBuilderShot& Shot)
{
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("StartHere", "Start with this view"), false, [this] { SetShotView(&FWorldBuilderShot::From); }),
		Parts().MakeButton(LOCTEXT("EndHere", "End with this view"), false, [this] { SetShotView(&FWorldBuilderShot::To); })
	});
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("GoToStart", "Go to the start"), false, [this, View = Shot.From] { ShowShotView(View); }),
		Parts().MakeButton(LOCTEXT("GoToEnd", "Go to the end"), false, [this, View = Shot.To] { ShowShotView(View); })
	});
}

void UW_WorldBuilder::AddShotActions(UPanelWidget& Body, const int32 Index)
{
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("ShowShot", "Play this shot"), false, [this]
		{
			M_Editor->GetMission().FinishEdit();
			RunNextTick([this]
			{
				if (const FWorldBuilderShot* const Shot = M_Editor->GetMission().GetShot())
				{
					M_Controller->ShowShots({*Shot});
				}
			});
		}),
		Parts().MakeButton(LOCTEXT("Earlier", "Move it up"), false, [this, Index]
		{
			M_Editor->GetMission().FinishEdit();
			M_Editor->GetMission().MoveShotUp(Index);
		}, M_Editor->GetMission().FindShotBefore(Index) != INDEX_NONE)
	});
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("RemoveShot", "Remove this shot"), false, [this, Index]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().RemoveShot(Index);
	})});
}

void UW_WorldBuilder::AddShotFromView()
{
	if (not M_Controller.IsValid())
	{
		return;
	}
	const FWorldBuilderView View = M_Controller->GetCameraView();
	M_Editor->GetMission().FinishEdit();
	M_Editor->GetMission().AddShot(View);
	ShowShotView(View);
}

void UW_WorldBuilder::SetShotView(FWorldBuilderView FWorldBuilderShot::* const View)
{
	if (not M_Controller.IsValid())
	{
		return;
	}
	const FWorldBuilderView Seen = M_Controller->GetCameraView();
	M_Editor->GetMission().FinishEdit();
	M_Editor->GetMission().EditShot(LOCTEXT("EditView", "View of the shot"),
	                                [&Seen, View](FWorldBuilderShot& Changed) { Changed.*View = Seen.GetClamped(); });
	ShowShotView(Seen);
}

void UW_WorldBuilder::ShowShotView(const FWorldBuilderView& View)
{
	if (not M_Controller.IsValid())
	{
		return;
	}
	const FWorldBuilderView Shown = View.GetClamped();
	M_Controller->SetCameraView(Shown);
	if (not (Shown == View))
	{
		ShowMessage(LOCTEXT("ViewClamped", "A match cannot look that flat or from that far, so the shot shows this instead"));
	}
}

#undef LOCTEXT_NAMESPACE
