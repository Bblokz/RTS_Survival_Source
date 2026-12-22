// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderNetSkirmish.h"

#include "Engine/World.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderCoopStatus.h"

#define LOCTEXT_NAMESPACE "WorldBuilderNetSkirmish"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderNetSkirmish, Log, All);

namespace WorldBuilderNetSkirmishPrivate
{
	const FLinearColor CamoColour(0.55f, 0.56f, 0.48f);

	FLinearColor GetColour(const FRTSCoopMatchSetup& Setup, const int32 Player)
	{
		const bool bIsHuman = Player < FRTSCoopSkirmish::FirstAI;
		const uint8 Palette = bIsHuman
			                      ? Setup.Row(static_cast<uint8>(Player)).Choices.Palette
			                      : Setup.Shared.AIPalette(Player);
		const auto Options = FactionTeamColorPickerLayout::GetTeamColorOptions();
		return Palette != 0 && Options.IsValidIndex(Palette) ? Options[Palette].Color : CamoColour;
	}

	bool GetIsOut(const uint8 PlayersOut, const int32 Player)
	{
		return (PlayersOut & FRTSPlayers::GetPlayerBit(Player)) != 0;
	}
}

FWorldBuilderNetSkirmish::FWorldBuilderNetSkirmish(const FRTSCoopMatchSetup& Setup)
{
	const FRTSCoopSkirmish& Skirmish = Setup.Shared.Skirmish;
	FRandomStream Random(static_cast<int32>(Setup.Seed));
	for (int32 Number = RTSPlayers::HumanPlayer; Number <= RTSPlayers::MaxPlayers; ++Number)
	{
		const FRTSCoopSkirmishPlayer& Choice = Skirmish.At(Number);
		if (not Choice.bPlays)
		{
			continue;
		}
		FSkirmishResolvedPlayer& Player = M_Players.AddDefaulted_GetRef();
		Player.Player = Number;
		Player.SlotIndex = Number - 1;
		Player.StartPosition = Choice.Start;
		Player.RelationTeam = Choice.Team;
		Player.bIsHuman = Number < FRTSCoopSkirmish::FirstAI;
		Player.Personality = Choice.Personality;
		if (not Player.bIsHuman)
		{
			SkirmishSetup::ResolveAIFaction(Choice.Faction, Random, Player);
		}
		M_Colours.Add(Number, WorldBuilderNetSkirmishPrivate::GetColour(Setup, Number));
	}
}

TArray<FWorldBuilderStart> FWorldBuilderNetSkirmish::GetHumanStarts(const FWorldBuilderMapHeader& Header) const
{
	TArray<FWorldBuilderStart> Starts;
	for (const FSkirmishResolvedPlayer& Player : M_Players)
	{
		if (Player.bIsHuman && Header.Starts.IsValidIndex(Player.StartPosition))
		{
			Starts.Add(Header.Starts[Player.StartPosition]);
		}
	}
	return Starts;
}

TArray<FWorldBuilderNetPlayerLine> FWorldBuilderNetSkirmish::MakeLines(const int32 Viewer) const
{
	TArray<FWorldBuilderNetPlayerLine> Lines;
	for (const FSkirmishResolvedPlayer& Player : M_Players)
	{
		FWorldBuilderNetPlayerLine& Line = Lines.AddDefaulted_GetRef();
		Line.Player = Player.Player;
		Line.Colour = M_Colours.FindRef(Player.Player);
		const FText Name = Player.Player == Viewer ? LOCTEXT("You", "You")
			: Player.bIsHuman ? LOCTEXT("OtherPlayer", "The other player")
			: FText::Format(LOCTEXT("AIPlayer", "AI player {0}"), Player.Player - FRTSCoopSkirmish::FirstAI + 1);
		Line.Text = FText::Format(LOCTEXT("PlayerLine", "Team {0}: {1}"), SkirmishSetup::GetTeamName(Player.RelationTeam), Name);
	}
	return Lines;
}

void FWorldBuilderNetSkirmish::StartJudging(UWorld& World, AWorldBuilderCoopStatus& Status) const
{
	USkirmishOutcomeSubsystem* const Outcome = World.GetSubsystem<USkirmishOutcomeSubsystem>();
	if (not IsValid(Outcome))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom skirmish: nothing can judge the match."));
		return;
	}
	Outcome->StartWatchingForNetwork(M_Players, [Players = M_Players, WeakStatus = TWeakObjectPtr<AWorldBuilderCoopStatus>(&Status)](
		                                 const TArray<int32>& KnockedOut)
	{
		if (AWorldBuilderCoopStatus* const Live = WeakStatus.Get())
		{
			Judge(Players, KnockedOut, *Live);
		}
	});
}

void FWorldBuilderNetSkirmish::Judge(const TArray<FSkirmishResolvedPlayer>& Players, const TArray<int32>& KnockedOut,
                                     AWorldBuilderCoopStatus& Status)
{
	using namespace WorldBuilderNetSkirmishPrivate;
	uint8 PlayersOut = Status.GetPlayersOut();
	for (const int32 Player : KnockedOut)
	{
		PlayersOut |= FRTSPlayers::GetPlayerBit(Player);
	}
	Status.SetPlayersOut(PlayersOut);
	TSet<int32> TeamsLeft;
	for (const FSkirmishResolvedPlayer& Player : Players)
	{
		if (not GetIsOut(PlayersOut, Player.Player))
		{
			TeamsLeft.Add(Player.RelationTeam);
		}
	}
	for (const FSkirmishResolvedPlayer& Player : Players)
	{
		if (not Player.bIsHuman || Status.GetResultOf(Player.Player) != EWorldBuilderCoopResult::Running)
		{
			continue;
		}
		// A player whose allies still stand has not lost yet, even without a base.
		if (not TeamsLeft.Contains(Player.RelationTeam))
		{
			Status.SetResultOf(Player.Player, EWorldBuilderCoopResult::Defeat);
		}
		else if (TeamsLeft.Num() == 1)
		{
			Status.SetResultOf(Player.Player, EWorldBuilderCoopResult::Victory);
		}
	}
	UE_LOG(LogWorldBuilderNetSkirmish, Display, TEXT("RTS_CUSTOM_SKIRMISH out=%d teams_left=%d host=%d guest=%d"), PlayersOut,
	       TeamsLeft.Num(), static_cast<int32>(Status.GetResultOf(1)), static_cast<int32>(Status.GetResultOf(2)));
}

#undef LOCTEXT_NAMESPACE
