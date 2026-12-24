// Copyright (C) Bas Blokzijl - All rights reserved.

// The intro panel of UW_WorldBuilder: the shots that the camera shows before a mission begins.

#include "W_WorldBuilder.h"

#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderIntroPanel"

namespace WorldBuilderIntroPanelPrivate
{
	FText FormatSeconds(const float Seconds)
	{
		FNumberFormattingOptions Options;
		Options.SetMaximumFractionalDigits(1);
		return FText::Format(LOCTEXT("Seconds", "{0} s"), FText::AsNumber(Seconds, &Options));
	}

	float RoundSeconds(const float Seconds)
	{
		constexpr float Step = 0.5f;
		return FMath::RoundToFloat(Seconds / Step) * Step;
	}

	FText GetFlightName(const int32 Flight)
	{
		return Flight == 0 ? LOCTEXT("Intro", "Intro") : FText::Format(LOCTEXT("Flight", "Flight {0}"), Flight);
	}

	FText GetShotName(const FWorldBuilderShot& Shot, const int32 Index)
	{
		const FString Caption = Shot.Caption.TrimStartAndEnd();
		const FText Line = Shot.Flight == 0 ? LOCTEXT("ShotLine", "{0}. {1} ({2})") : LOCTEXT("FlightLine", "{0}. {3}: {1} ({2})");
		return FText::Format(Line, Index + 1,
		                     Caption.IsEmpty() ? LOCTEXT("NoCaption", "No caption") : FText::FromString(Caption),
		                     FormatSeconds(Shot.Seconds), GetFlightName(Shot.Flight));
	}
}

void UW_WorldBuilder::BuildIntroPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderIntroPanelPrivate;
	const TArray<FWorldBuilderShot>& Shots = M_Editor->GetDocument()->Mission.Shots;
	const int32 Selected = M_Editor->GetMission().GetSelectedShot();
	M_PanelNote->SetText(FText::Format(LOCTEXT("ShotCount", "{0} / {1}"), Shots.Num(), WorldBuilderShotLimits::MaxShots));
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		Parts().AddButtonRow(Body, {Parts().MakeButton(GetShotName(Shots[Index], Index), Index == Selected, [this, Index]
		{
			M_Editor->GetMission().FinishEdit();
			M_Editor->GetMission().SelectShot(Index);
			bM_NeedsRefresh = true;
		})});
	}
	const bool bHasRoom = Shots.Num() < WorldBuilderShotLimits::MaxShots;
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddShot", "Add a shot from this view"), false,
	                                               [this] { AddShotFromView(); }, bHasRoom)});
	const int32 Flight = Shots.IsValidIndex(Selected) ? Shots[Selected].Flight : 0;
	const TArray<FWorldBuilderShot> Together = WorldBuilderShots::ListFlight(Shots, Flight);
	if (not Together.IsEmpty())
	{
		const FText Line = Flight == 0 ? LOCTEXT("ShowAll", "Show the whole intro ({0})") : LOCTEXT("ShowFlight", "Show the whole flight ({0})");
		Parts().AddButtonRow(Body, {Parts().MakeButton(FText::Format(Line, FormatSeconds(WorldBuilderShots::GetTotalSeconds(Together))), false,
		                                               [this, Flight] { ShowFlight(Flight); })});
	}
	if (Shots.IsValidIndex(Selected))
	{
		AddShotSettings(Body, Shots[Selected], Selected);
	}
}

void UW_WorldBuilder::ShowFlight(const int32 Flight)
{
	M_Editor->GetMission().FinishEdit();
	RunNextTick([this, Flight]
	{
		M_Controller->ShowShots(WorldBuilderShots::ListFlight(M_Editor->GetDocument()->Mission.Shots, Flight));
	});
}

void UW_WorldBuilder::AddShotFlight(UPanelWidget& Body, const FWorldBuilderShot& Shot)
{
	using namespace WorldBuilderIntroPanelPrivate;
	Parts().AddSlider(Body, {LOCTEXT("PartOf", "Part of"), 0.f, static_cast<float>(WorldBuilderShotLimits::MaxFlight),
		static_cast<float>(Shot.Flight), [](const float Value) { return GetFlightName(FMath::RoundToInt(Value)); },
		[this](const float Value, const bool bIsFinal)
		{
			M_Editor->GetMission().EditShot(LOCTEXT("EditFlight", "Flight of the shot"),
			                                [Value](FWorldBuilderShot& Changed) { Changed.Flight = FMath::RoundToInt(Value); }, bIsFinal);
		}});
}

void UW_WorldBuilder::AddShotSettings(UPanelWidget& Body, const FWorldBuilderShot& Shot, const int32 Index)
{
	using namespace WorldBuilderIntroPanelPrivate;
	Parts().AddHeading(Body, FText::Format(LOCTEXT("ShotHeading", "Shot {0}"), Index + 1));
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
		Shot.Seconds, [](const float Value) { return FormatSeconds(RoundSeconds(Value)); },
		[this](const float Value, const bool bIsFinal)
		{
			M_Editor->GetMission().EditShot(LOCTEXT("EditLength", "Length of the shot"),
			                                [Value](FWorldBuilderShot& Changed) { Changed.Seconds = RoundSeconds(Value); }, bIsFinal);
		}});
	AddShotFlight(Body, Shot);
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
		Parts().MakeButton(LOCTEXT("ShowShot", "Show this shot"), false, [this]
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
		Parts().MakeButton(LOCTEXT("Earlier", "Show it earlier"), false, [this, Index]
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
