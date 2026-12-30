// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishLanSetup.h"

#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderShippedMaps.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "SkirmishMapDefinition.h"

#define LOCTEXT_NAMESPACE "SkirmishLanSetup"

namespace SkirmishLanSetupPrivate
{
	/** The lobby for two knows teams 1 to 4 only; whoever fights alone gets a team that nobody else has. */
	uint8 TakeTeam(const int32 RelationTeam, TMap<int32, uint8>& Teams)
	{
		if (const uint8* const Known = Teams.Find(RelationTeam))
		{
			return *Known;
		}
		uint8 Team = 1;
		while (Teams.FindKey(Team) && Team < RTSPlayers::MaxPlayers)
		{
			++Team;
		}
		return Teams.Add(RelationTeam, Team);
	}

	int32 FindFreeStart(const TArray<FSkirmishResolvedPlayer>& Players, const int32 StartCount)
	{
		for (int32 Start = 0; Start < StartCount; ++Start)
		{
			if (not Players.ContainsByPredicate([Start](const FSkirmishResolvedPlayer& Player) { return Player.StartPosition == Start; }))
			{
				return Start;
			}
		}
		return INDEX_NONE;
	}

	uint8 TakeColour(TSet<uint8>& Taken)
	{
		uint8 Colour = 1;
		while (Taken.Contains(Colour) && Colour < RTSLobby::LastColour)
		{
			++Colour;
		}
		Taken.Add(Colour);
		return Colour;
	}

	bool TryFindMap(const USkirmishMapDefinition& Map, FRTSCoopCustomMap& OutMap)
	{
		const UWorldBuilderMapDefinition* const Custom = Cast<UWorldBuilderMapDefinition>(&Map);
		if (not Custom)
		{
			return WorldBuilderShippedMaps::TryDescribe(Map, OutMap);
		}
		const TArray<FRTSCoopCustomMap> Maps = FRTSCoopCustomMapSource::GetMaps();
		const FRTSCoopCustomMap* const Found = Maps.FindByPredicate([Custom](const FRTSCoopCustomMap& Each)
		{
			return Each.Id == Custom->MapId;
		});
		if (Found)
		{
			OutMap = *Found;
		}
		return Found != nullptr;
	}
}

FRTSCoopSkirmish SkirmishLanSetup::MakePlayers(const FSkirmishMatchSetup& Setup, const TArray<FSkirmishResolvedPlayer>& Players,
                                               const int32 StartCount, const uint8 HostPalette)
{
	using namespace SkirmishLanSetupPrivate;
	TArray<FSkirmishResolvedPlayer> AIs = Players;
	const FSkirmishResolvedPlayer Host = AIs[0];
	AIs.RemoveAt(0);
	FSkirmishResolvedPlayer Guest = Host;
	const int32 FreeStart = FindFreeStart(Players, StartCount);
	if (FreeStart != INDEX_NONE)
	{
		Guest.StartPosition = FreeStart;
	}
	else
	{
		Guest = AIs.Pop();
	}

	TMap<int32, uint8> Teams;
	for (const FSkirmishResolvedPlayer& Player : Players)
	{
		if (Player.RelationTeam <= RTSPlayers::MaxPlayers)
		{
			Teams.Add(Player.RelationTeam, static_cast<uint8>(Player.RelationTeam));
		}
	}
	// The first two are the colours of both seats until their profiles arrive.
	TSet<uint8> Colours = {RTSLobby::Host, RTSLobby::Guest, HostPalette};
	FRTSCoopSkirmish Result;
	const auto Seat = [&Result, &Teams](const int32 Number, const FSkirmishResolvedPlayer& Player)
	{
		Result.SetTeam(Number, TakeTeam(Player.RelationTeam, Teams));
		Result.SetStart(Number, static_cast<uint8>(Player.StartPosition));
	};
	for (int32 Index = 0; Index < AIs.Num(); ++Index)
	{
		const FSkirmishSlotSetup& Choice = Setup.Slots[AIs[Index].SlotIndex];
		const int32 Number = FRTSCoopSkirmish::FirstAI + Index;
		Result.AddAI(Number, Choice.AIFaction, TakeColour(Colours));
		Result.SetPersonality(Number, Choice.Personality);
	}
	Seat(RTSLobby::Host, Host);
	Seat(RTSLobby::Guest, Guest);
	for (int32 Index = 0; Index < AIs.Num(); ++Index)
	{
		Seat(FRTSCoopSkirmish::FirstAI + Index, AIs[Index]);
	}
	return Result;
}

bool SkirmishLanSetup::TryMake(const FSkirmishMatchSetup& Setup, const USkirmishMapDefinition& Map,
                               const ERTSGameDifficulty Difficulty, FRTSCoopShared& OutShared, FText& OutReason)
{
	FRTSCoopShared Shared;
	if (not SkirmishLanSetupPrivate::TryFindMap(Map, Shared.Custom))
	{
		OutReason = LOCTEXT("MapForOne", "This map is for one player.");
		return false;
	}
	Shared.Map = ERTSCoopMap::Custom;
	Shared.Difficulty = Difficulty;
	if (Shared.IsSkirmish())
	{
		TArray<FSkirmishResolvedPlayer> Players;
		if (not Setup.Resolve(Map.StartPositions.Num(), Players, OutReason))
		{
			return false;
		}
		const int32 Human = Setup.GetHumanSlotIndex();
		if (Setup.Slots[Human].bHumanUsesShieldRails)
		{
			OutReason = LOCTEXT("RailsAlone", "A Shield rail base can only be played alone.");
			return false;
		}
		Shared.Skirmish = MakePlayers(Setup, Players, Shared.Custom.StartCount, RTSLobbyProfile::Get().Palette);
	}
	if (not Shared.Legal() || not Shared.Installed())
	{
		OutReason = LOCTEXT("NotForTwo", "Two people cannot play this map.");
		return false;
	}
	OutShared = Shared;
	return true;
}

#undef LOCTEXT_NAMESPACE
