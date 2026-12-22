// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_CoopLobby.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"

#define LOCTEXT_NAMESPACE "RTSCoopLobby"

namespace RTSCoopLobbySkirmish
{
	// The choice after the factions of an AI player.
	constexpr int32 NoAI = INDEX_NONE;
	constexpr float AIWidth = 196.f;
	constexpr float PersonalityWidth = 164.f;
	constexpr float ColourWidth = 158.f;
	constexpr float TeamWidth = 112.f;
	constexpr float StartWidth = 112.f;
	constexpr int32 MarkSize = 15;
	const FMargin MarkPadding(8.f, 2.f);
	const FVector2D MarkMiddle(0.5, 0.5);
	const FLinearColor MarkFill(0.01f, 0.012f, 0.015f, 0.85f);
	const FLinearColor CamoMark(0.35f, 0.36f, 0.3f, 1.f);
	const FLinearColor FreeMark(0.12f, 0.12f, 0.12f, 1.f);
}

void UW_CoopLobby::AddSideSettings(UHorizontalBox& Line, const uint8 Player, const bool bEditing)
{
	using namespace RTSCoopLobbySkirmish;
	AddSetting(Line, FText(), ERTSCoopButton::SetTeam, Player, bEditing, TeamWidth);
	AddSetting(Line, FText(), ERTSCoopButton::SetStart, Player, bEditing, StartWidth);
}

UWidget* UW_CoopLobby::MakeAICard(const uint8 Player, const bool bEditing)
{
	using namespace RTSCoopLobbySkirmish;
	const FRTSCoopSkirmish& Skirmish = M_View.Setup.Shared.Skirmish;
	const bool bPlays = Skirmish.At(Player).bPlays;
	const TOptional<FLinearColor> Stripe = bPlays
		? TOptional<FLinearColor>(RTSArmy::PaletteColour(Skirmish.At(Player).Palette)) : TOptional<FLinearColor>();
	UVerticalBox* Lines = nullptr;
	constexpr bool bOwn = false;
	auto* const Card = MakeCard(bOwn, Stripe, Lines);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Lines->AddChildToVerticalBox(Line);
	// The second AI player joins after the first one.
	const bool bCanJoin = Player == FRTSCoopSkirmish::FirstAI || Skirmish.At(Player - 1).bPlays;
	AddSetting(*Line, FText(), ERTSCoopButton::SetAI, Player, bEditing && bCanJoin, AIWidth);
	if (bPlays)
	{
		AddSetting(*Line, FText(), ERTSCoopButton::SetAIPersonality, Player, bEditing, PersonalityWidth);
		AddSetting(*Line, FText(), ERTSCoopButton::SetAIColour, Player, bEditing, ColourWidth);
		AddSideSettings(*Line, Player, bEditing);
	}
	return Card;
}

UWidget* UW_CoopLobby::MarkStarts(UWidget& Picture)
{
	using namespace RTSCoopLobbySkirmish;
	const FRTSCoopShared& Shared = M_View.Setup.Shared;
	const FRTSCoopCustomMapSource& Source = FRTSCoopCustomMapSource::Get();
	const TArray<FVector2D> Places = Source.ListStarts ? Source.ListStarts(Shared.Custom) : TArray<FVector2D>();
	auto* const Layers = WidgetTree->ConstructWidget<UOverlay>();
	auto* const Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	for (UWidget* const Layer : {&Picture, static_cast<UWidget*>(Canvas)})
	{
		UOverlaySlot* const LayerSlot = Layers->AddChildToOverlay(Layer);
		LayerSlot->SetHorizontalAlignment(HAlign_Fill);
		LayerSlot->SetVerticalAlignment(VAlign_Fill);
	}
	for (int32 Start = 0; Start < Places.Num(); ++Start)
	{
		FLinearColor Rim = FreeMark;
		for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
		{
			if (Shared.Skirmish.At(Player).bPlays && Shared.Skirmish.At(Player).Start == Start)
			{
				const uint8 Palette = Player < FRTSCoopSkirmish::FirstAI
					? M_View.Setup.Row(static_cast<uint8>(Player)).Choices.Palette : Shared.AIPalette(Player);
				Rim = Palette == 0 ? CamoMark : RTSArmy::PaletteColour(Palette);
			}
		}
		auto* const Mark = WidgetTree->ConstructWidget<UBorder>();
		Mark->SetBrush(RTSSteel::RoundedBrush(MarkFill, Rim));
		Mark->SetPadding(MarkPadding);
		Mark->SetContent(MakeText(FText::AsNumber(Start + 1), MarkSize, M_Skin.Bright(), true));
		UCanvasPanelSlot* const MarkSlot = Canvas->AddChildToCanvas(Mark);
		MarkSlot->SetAnchors(FAnchors(Places[Start].X, Places[Start].Y));
		MarkSlot->SetAlignment(MarkMiddle);
		MarkSlot->SetAutoSize(true);
		MarkSlot->SetPosition(FVector2D::ZeroVector);
	}
	return Layers;
}

TArray<FRTSCoopOption> UW_CoopLobby::SkirmishOptions(const ERTSCoopButton Kind, const uint8 Player) const
{
	using namespace RTSCoopLobbySkirmish;
	TArray<FRTSCoopOption> Result;
	switch (Kind)
	{
	case ERTSCoopButton::SetAI:
		Result.Add({NoAI, LOCTEXT("NoAI", "No AI player")});
		for (int32 Value = 0; Value <= static_cast<int32>(ESkirmishAIFaction::Random); ++Value)
		{
			const ESkirmishAIFaction Faction = static_cast<ESkirmishAIFaction>(Value);
			Result.Add({Value, FText::Format(LOCTEXT("AIFaction", "AI: {0}"), SkirmishSetup::GetAIFactionName(Faction)),
				SkirmishSetup::GetAIFactionDescription(Faction)});
		}
		break;
	case ERTSCoopButton::SetTeam:
		for (int32 Team = 1; Team <= RTSPlayers::MaxPlayers; ++Team)
		{
			Result.Add({Team, FText::Format(LOCTEXT("TeamName", "Team {0}"), SkirmishSetup::GetTeamName(Team))});
		}
		break;
	case ERTSCoopButton::SetStart:
		for (int32 Start = 0; Start < M_View.Setup.Shared.Custom.StartCount; ++Start)
		{
			Result.Add({Start, FText::Format(LOCTEXT("StartName", "Start {0}"), Start + 1)});
		}
		break;
	default:
		break;
	}
	return Result;
}

int32 UW_CoopLobby::SkirmishChosen(const ERTSCoopButton Kind, const uint8 Player) const
{
	if (Player < RTSPlayers::HumanPlayer || Player > RTSPlayers::MaxPlayers)
	{
		return INDEX_NONE;
	}
	const FRTSCoopSkirmishPlayer& Entry = M_View.Setup.Shared.Skirmish.At(Player);
	switch (Kind)
	{
	case ERTSCoopButton::SetAI: return Entry.bPlays ? static_cast<int32>(Entry.Faction) : RTSCoopLobbySkirmish::NoAI;
	case ERTSCoopButton::SetAIPersonality: return static_cast<int32>(Entry.Personality);
	case ERTSCoopButton::SetAIColour: return Entry.Palette;
	case ERTSCoopButton::SetTeam: return Entry.Team;
	case ERTSCoopButton::SetStart: return Entry.Start;
	default: return INDEX_NONE;
	}
}

bool UW_CoopLobby::TryChangeSkirmish(const ERTSCoopButton Kind, const int32 Value, const uint8 Player,
	FRTSCoopMatchSetup& Setup) const
{
	FRTSCoopSkirmish& Skirmish = Setup.Shared.Skirmish;
	switch (Kind)
	{
	case ERTSCoopButton::SetAI:
		if (Value == RTSCoopLobbySkirmish::NoAI)
		{
			Skirmish.RemoveAI(Player);
			return true;
		}
		Skirmish.AddAI(Player, static_cast<ESkirmishAIFaction>(Value), Setup.FreeColour());
		Skirmish.SetFaction(Player, static_cast<ESkirmishAIFaction>(Value));
		return true;
	case ERTSCoopButton::SetAIPersonality:
		Skirmish.SetPersonality(Player, static_cast<ESkirmishPersonality>(Value));
		return true;
	case ERTSCoopButton::SetAIColour:
		Skirmish.SetPalette(Player, static_cast<uint8>(Value));
		return true;
	case ERTSCoopButton::SetTeam:
		Skirmish.SetTeam(Player, static_cast<uint8>(Value));
		return true;
	case ERTSCoopButton::SetStart:
		Skirmish.SetStart(Player, static_cast<uint8>(Value));
		return true;
	default:
		return false;
	}
}

#undef LOCTEXT_NAMESPACE
