// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilderCoopHud.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopDirector.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCoopHud"

namespace WorldBuilderCoopHudPrivate
{
	const FVector2D ListPosition(150.0, 110.0);
	const FMargin ListPadding(14.f, 8.f);
	const FMargin LinePadding(0.f, 3.f);
	const FMargin ButtonPadding(0.f, 26.f, 0.f, 0.f);
	const FLinearColor ResultShade(0.004f, 0.006f, 0.01f, 0.9f);
	constexpr float ListWrapWidth = 330.f;
	constexpr int32 ResultSize = 34;
	constexpr int32 ResultZOrder = 1;

	FText GetTitle(const EWorldBuilderCoopResult Result)
	{
		switch (Result)
		{
		case EWorldBuilderCoopResult::Victory: return LOCTEXT("Victory", "VICTORY");
		case EWorldBuilderCoopResult::Defeat: return LOCTEXT("Defeat", "DEFEAT");
		default: return LOCTEXT("Stopped", "MATCH STOPPED");
		}
	}

	/** @param bHasLostObjective Whether a building that the players had to protect is gone. */
	FText GetReason(const EWorldBuilderCoopResult Result, const bool bIsSkirmish, const bool bHasLostObjective)
	{
		if (bHasLostObjective && Result == EWorldBuilderCoopResult::Defeat)
		{
			return LOCTEXT("ProtectDefeat", "A building that you had to protect was destroyed.");
		}
		if (bIsSkirmish && Result == EWorldBuilderCoopResult::Victory)
		{
			return LOCTEXT("SkirmishVictory", "No other team is left.");
		}
		if (bIsSkirmish && Result == EWorldBuilderCoopResult::Defeat)
		{
			return LOCTEXT("SkirmishDefeat", "Your team has no headquarters, factory or truck left.");
		}
		switch (Result)
		{
		case EWorldBuilderCoopResult::Victory: return LOCTEXT("VictoryReason", "The enemy is beaten.");
		case EWorldBuilderCoopResult::Defeat: return LOCTEXT("DefeatReason", "A headquarters was destroyed.");
		case EWorldBuilderCoopResult::HostLeft: return LOCTEXT("HostLeftReason", "The host left the match.");
		default: return LOCTEXT("StoppedReason", "A part of this map could not start. Check the map in the world builder.");
		}
	}
}

void UW_WorldBuilderCoopHud::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Skin.Load();
	M_Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = M_Canvas;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UW_WorldBuilderCoopHud::InitObjectives(const TArray<FWorldBuilderObjective>& Objectives)
{
	M_Objectives = Objectives;
	TArray<FText> Titles;
	for (const FWorldBuilderObjective& Objective : Objectives)
	{
		Titles.Add(FText::FromString(Objective.Title));
	}
	AddList(LOCTEXT("Objectives", "Objectives"), Titles);
}

void UW_WorldBuilderCoopHud::SetIsWaiting(const int32 Objective, const bool bIsWaiting)
{
	if (M_Lines.IsValidIndex(Objective))
	{
		M_Lines[Objective]->SetVisibility(bIsWaiting ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UW_WorldBuilderCoopHud::InitPlayers(const TArray<FWorldBuilderNetPlayerLine>& Players)
{
	M_Players = Players;
	TArray<FText> Lines;
	for (const FWorldBuilderNetPlayerLine& Player : M_Players)
	{
		Lines.Add(Player.Text);
	}
	AddList(LOCTEXT("Players", "Players"), Lines);
	for (int32 Index = 0; Index < M_Lines.Num(); ++Index)
	{
		// The dark team colours are too hard to read as they are.
		constexpr float TowardsWhite = 0.35f;
		M_Lines[Index]->SetColorAndOpacity(FMath::Lerp(M_Players[Index].Colour, FLinearColor::White, TowardsWhite));
	}
}

void UW_WorldBuilderCoopHud::AddList(const FText& Title, const TArray<FText>& Lines)
{
	using namespace WorldBuilderCoopHudPrivate;
	const FRTSSteelParts Steel{*WidgetTree, M_Skin};
	UBorder* const Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrush(RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim));
	Frame->SetPadding(ListPadding);
	Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
	UVerticalBox* const List = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->SetContent(List);
	List->AddChildToVerticalBox(Steel.MakeText(Title, RTSSteel::StatusSize, M_Skin.Accent(), true));
	for (const FText& Text : Lines)
	{
		UTextBlock* const Line = Steel.MakeText(Text, RTSSteel::ValueSize, M_Skin.Bright());
		Line->SetWrapTextAt(ListWrapWidth);
		List->AddChildToVerticalBox(Line)->SetPadding(LinePadding);
		M_Lines.Add(Line);
	}
	UCanvasPanelSlot* const ListSlot = M_Canvas->AddChildToCanvas(Frame);
	ListSlot->SetPosition(ListPosition);
	ListSlot->SetAutoSize(true);
}

void UW_WorldBuilderCoopHud::RefreshPlayers(const uint8 PlayersOut)
{
	if (PlayersOut == M_ShownPlayersOut)
	{
		return;
	}
	M_ShownPlayersOut = PlayersOut;
	for (int32 Index = 0; Index < FMath::Min(M_Players.Num(), M_Lines.Num()); ++Index)
	{
		if ((PlayersOut & FRTSPlayers::GetPlayerBit(M_Players[Index].Player)) != 0)
		{
			M_Lines[Index]->SetText(FText::Format(LOCTEXT("PlayerOut", "{0} - defeated"), M_Players[Index].Text));
			M_Lines[Index]->SetColorAndOpacity(M_Skin.Muted());
		}
	}
}

void UW_WorldBuilderCoopHud::Refresh(const AWorldBuilderCoopStatus& Status, const int32 Viewer)
{
	RefreshObjectives(Status.GetObjectivesLeft());
	const EWorldBuilderCoopResult Result = Status.GetResultOf(Viewer);
	const bool bIsNews = Result != M_ShownResult || Status.GetIsOver() != bM_ShownIsOver;
	if (bIsNews && Result != EWorldBuilderCoopResult::Running)
	{
		ShowResult(Result, Status.GetIsOver());
	}
	RefreshPlayers(Status.GetPlayersOut());
}

void UW_WorldBuilderCoopHud::RefreshObjectives(const TArray<int32>& ObjectivesLeft)
{
	if (ObjectivesLeft == M_ShownLeft)
	{
		return;
	}
	M_ShownLeft = ObjectivesLeft;
	for (int32 Index = 0; Index < FMath::Min(ObjectivesLeft.Num(), M_Lines.Num()); ++Index)
	{
		const int32 Left = ObjectivesLeft[Index];
		SetIsWaiting(Index, Left == FWorldBuilderObjectiveProgress::Waiting);
		const FText Title = FText::FromString(M_Objectives[Index].Title);
		const FText Progress = WorldBuilderObjectiveTexts::GetProgress(M_Objectives[Index], Left);
		M_Lines[Index]->SetText(Progress.IsEmpty() ? Title : FText::Format(LOCTEXT("Progress", "{0} - {1}"), Title, Progress));
		const FSlateColor OpenColour = Left == FWorldBuilderObjectiveProgress::Lost ? M_Skin.Warning() : M_Skin.Bright();
		M_Lines[Index]->SetColorAndOpacity(Left == FWorldBuilderObjectiveProgress::Done ? M_Skin.Accept() : OpenColour);
	}
}

void UW_WorldBuilderCoopHud::ShowResult(const EWorldBuilderCoopResult Result, const bool bIsOver)
{
	using namespace WorldBuilderCoopHudPrivate;
	M_ShownResult = Result;
	bM_ShownIsOver = bIsOver;
	if (IsValid(M_ResultShade))
	{
		M_ResultShade->RemoveFromParent();
	}
	const FWorldBuilderParts Parts{*WidgetTree, M_Skin};
	UBorder* const Shade = WidgetTree->ConstructWidget<UBorder>();
	M_ResultShade = Shade;
	Shade->SetBrushColor(ResultShade);
	Shade->SetHorizontalAlignment(HAlign_Center);
	Shade->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* const Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Shade->SetContent(Lines);
	const FSlateColor TitleColour = Result == EWorldBuilderCoopResult::Victory ? M_Skin.Accept() : M_Skin.Warning();
	Lines->AddChildToVerticalBox(Parts.Steel().MakeText(GetTitle(Result), ResultSize, TitleColour, true))
	     ->SetHorizontalAlignment(HAlign_Center);
	Lines->AddChildToVerticalBox(Parts.Steel().MakeText(GetReason(Result, M_Players.Num() > 0, M_ShownLeft.Contains(FWorldBuilderObjectiveProgress::Lost)), RTSSteel::StatusSize, M_Skin.Bright()))
	     ->SetHorizontalAlignment(HAlign_Center);
	AddResultButtons(*Lines, bIsOver);
	UCanvasPanelSlot* const ShadeSlot = M_Canvas->AddChildToCanvas(Shade);
	ShadeSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	ShadeSlot->SetOffsets(FMargin(0.f));
	ShadeSlot->SetZOrder(ResultZOrder);
	if (APlayerController* const Viewer = GetOwningPlayer())
	{
		Viewer->SetShowMouseCursor(true);
		Viewer->SetInputMode(FInputModeUIOnly());
	}
}

void UW_WorldBuilderCoopHud::AddResultButtons(UVerticalBox& Lines, const bool bIsOver)
{
	using namespace WorldBuilderCoopHudPrivate;
	const FWorldBuilderParts Parts{*WidgetTree, M_Skin};
	const bool bStopsOther = not bIsOver && GetWorld()->GetNetMode() != NM_Client;
	const FText LeaveText = bStopsOther
		                        ? LOCTEXT("EndMatch", "Back to menu (ends the match)")
		                        : LOCTEXT("Menu", "Back to menu");
	TArray<UWorldBuilderButton*> Buttons;
	if (not bIsOver)
	{
		Buttons.Add(Parts.MakeButton(LOCTEXT("Watch", "Keep watching"), false, [this]() { KeepWatching(); }));
	}
	Buttons.Add(Parts.MakeButton(LeaveText, false, [this]() { LeaveMatch(); }));
	for (UWorldBuilderButton* const Button : Buttons)
	{
		UVerticalBoxSlot* const ButtonSlot = Lines.AddChildToVerticalBox(Button);
		ButtonSlot->SetPadding(ButtonPadding);
		ButtonSlot->SetHorizontalAlignment(HAlign_Center);
	}
}

void UW_WorldBuilderCoopHud::KeepWatching()
{
	if (IsValid(M_ResultShade))
	{
		M_ResultShade->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (APlayerController* const Viewer = GetOwningPlayer())
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		Viewer->SetInputMode(InputMode);
	}
}

void UW_WorldBuilderCoopHud::LeaveMatch() const
{
	if (UWorldBuilderCoopDirector* const Director = GetWorld()->GetSubsystem<UWorldBuilderCoopDirector>())
	{
		Director->LeaveMatch();
	}
}

#undef LOCTEXT_NAMESPACE
