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

	FText GetShotName(const FWorldBuilderShot& Shot, const int32 Index)
	{
		const FString Caption = Shot.Caption.TrimStartAndEnd();
		return FText::Format(LOCTEXT("ShotLine", "{0}. {1} ({2})"), Index + 1,
		                     Caption.IsEmpty() ? LOCTEXT("NoCaption", "No caption") : FText::FromString(Caption),
		                     FormatSeconds(Shot.Seconds));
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
	if (Shots.IsEmpty())
	{
		return;
	}
	Parts().AddButtonRow(Body, {Parts().MakeButton(
		FText::Format(LOCTEXT("ShowAll", "Show the whole intro ({0})"), FormatSeconds(WorldBuilderShots::GetTotalSeconds(Shots))), false,
		[this]
		{
			M_Editor->GetMission().FinishEdit();
			RunNextTick([this] { M_Controller->ShowShots(M_Editor->GetDocument()->Mission.Shots); });
		})});
	if (Shots.IsValidIndex(Selected))
	{
		AddShotSettings(Body, Shots[Selected], Selected);
	}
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
		}, Index > 0)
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
