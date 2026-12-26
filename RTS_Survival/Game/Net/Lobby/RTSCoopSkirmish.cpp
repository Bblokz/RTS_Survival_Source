// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSCoopSkirmish.h"

#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTSCoopMatchSetup.h"

namespace RTSCoopSkirmishPrivate
{
	constexpr int32 Humans = 2;
	constexpr int32 FirstTeam = 1;
	constexpr int32 SecondTeam = 2;
}

FRTSCoopSkirmish::FRTSCoopSkirmish()
{
	using namespace RTSCoopSkirmishPrivate;
	M_Players.SetNum(RTSPlayers::MaxPlayers);
	for (int32 Index = 0; Index < M_Players.Num(); ++Index)
	{
		FRTSCoopSkirmishPlayer& Player = M_Players[Index];
		Player.bPlays = Index < Humans;
		Player.Team = Index < Humans ? FirstTeam : SecondTeam;
		Player.Start = static_cast<uint8>(Index);
	}
}

FRTSCoopSkirmish FRTSCoopSkirmish::MakeFor(const int32 StartCount)
{
	using namespace RTSCoopSkirmishPrivate;
	FRTSCoopSkirmish Result;
	if (StartCount > Humans)
	{
		Result.M_Players[FirstAI - 1].bPlays = true;
		return Result;
	}
	Result.M_Players[RTSLobby::Guest - 1].Team = SecondTeam;
	return Result;
}

int32 FRTSCoopSkirmish::GetPlayerCount() const
{
	int32 Count = 0;
	for (const FRTSCoopSkirmishPlayer& Player : M_Players)
	{
		Count += Player.bPlays ? 1 : 0;
	}
	return Count;
}

bool FRTSCoopSkirmish::Legal(const int32 StartCount) const
{
	using namespace RTSCoopSkirmishPrivate;
	if (M_Players.Num() != RTSPlayers::MaxPlayers || StartCount > RTSPlayers::MaxPlayers
		|| not At(RTSLobby::Host).bPlays || not At(RTSLobby::Guest).bPlays
		|| (At(RTSPlayers::MaxPlayers).bPlays && not At(FirstAI).bPlays))
	{
		return false;
	}
	uint32 Starts = 0;
	uint32 Teams = 0;
	for (const FRTSCoopSkirmishPlayer& Player : M_Players)
	{
		if (not Player.bPlays)
		{
			continue;
		}
		const bool bIsInRange = Player.Team >= FirstTeam && Player.Team <= RTSPlayers::MaxPlayers
			&& Player.Start < StartCount && Player.Palette <= RTSLobby::LastColour
			&& Player.Faction <= ESkirmishAIFaction::Random && Player.Personality <= ESkirmishPersonality::Steamroller;
		if (not bIsInRange || (Starts & 1u << Player.Start) != 0)
		{
			return false;
		}
		Starts |= 1u << Player.Start;
		Teams |= 1u << Player.Team;
	}
	// Somebody must be there to fight.
	return FMath::CountBits(Teams) > 1;
}

FRTSMatchSides FRTSCoopSkirmish::Sides() const
{
	FRTSMatchSides Result;
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		Result.Teams[Player] = At(Player).bPlays ? At(Player).Team : 0;
	}
	return Result;
}

FRTSCoopSkirmishPlayer* FRTSCoopSkirmish::FindPlaying(const int32 Player)
{
	const int32 Index = Player - 1;
	return M_Players.IsValidIndex(Index) && M_Players[Index].bPlays ? &M_Players[Index] : nullptr;
}

uint8 FRTSCoopSkirmish::FindFreeStart() const
{
	for (uint8 Start = 0; Start < RTSPlayers::MaxPlayers; ++Start)
	{
		const bool bIsTaken = M_Players.ContainsByPredicate([Start](const FRTSCoopSkirmishPlayer& Player)
		{
			return Player.bPlays && Player.Start == Start;
		});
		if (not bIsTaken)
		{
			return Start;
		}
	}
	return 0;
}

void FRTSCoopSkirmish::SetTeam(const int32 Player, const uint8 Team)
{
	if (FRTSCoopSkirmishPlayer* const Entry = FindPlaying(Player))
	{
		Entry->Team = Team;
	}
}

void FRTSCoopSkirmish::SetStart(const int32 Player, const uint8 Start)
{
	FRTSCoopSkirmishPlayer* const Entry = FindPlaying(Player);
	if (not Entry)
	{
		return;
	}
	FRTSCoopSkirmishPlayer* const Other = M_Players.FindByPredicate([Start](const FRTSCoopSkirmishPlayer& Candidate)
	{
		return Candidate.bPlays && Candidate.Start == Start;
	});
	if (Other)
	{
		Other->Start = Entry->Start;
	}
	Entry->Start = Start;
}

void FRTSCoopSkirmish::SetPersonality(const int32 Player, const ESkirmishPersonality Personality)
{
	if (FRTSCoopSkirmishPlayer* const Entry = FindPlaying(Player))
	{
		Entry->Personality = Personality;
	}
}

void FRTSCoopSkirmish::SetPalette(const int32 Player, const uint8 Palette)
{
	if (FRTSCoopSkirmishPlayer* const Entry = FindPlaying(Player))
	{
		Entry->Palette = Palette;
	}
}

void FRTSCoopSkirmish::SetFaction(const int32 Player, const ESkirmishAIFaction Faction)
{
	if (FRTSCoopSkirmishPlayer* const Entry = FindPlaying(Player))
	{
		Entry->Faction = Faction;
	}
}

void FRTSCoopSkirmish::AddAI(const int32 Player, const ESkirmishAIFaction Faction, const uint8 Palette)
{
	if (Player < FirstAI || Player > RTSPlayers::MaxPlayers || At(Player).bPlays)
	{
		return;
	}
	FRTSCoopSkirmishPlayer Entry;
	Entry.Team = At(Player).Team;
	Entry.Start = FindFreeStart();
	Entry.Faction = Faction;
	Entry.Palette = Palette;
	Entry.bPlays = true;
	M_Players[Player - 1] = Entry;
}

void FRTSCoopSkirmish::RemoveAI(const int32 Player)
{
	if (Player < FirstAI || not FindPlaying(Player))
	{
		return;
	}
	M_Players.RemoveAt(Player - 1);
	FRTSCoopSkirmishPlayer& Last = M_Players.AddDefaulted_GetRef();
	Last.Team = RTSCoopSkirmishPrivate::SecondTeam;
	LetPeopleFight();
}

void FRTSCoopSkirmish::LetPeopleFight()
{
	using namespace RTSCoopSkirmishPrivate;
	FRTSCoopSkirmishPlayer* const Host = FindPlaying(RTSLobby::Host);
	FRTSCoopSkirmishPlayer* const Guest = FindPlaying(RTSLobby::Guest);
	if (Host && Guest && GetPlayerCount() == Humans && Host->Team == Guest->Team)
	{
		Guest->Team = Host->Team == FirstTeam ? SecondTeam : FirstTeam;
	}
}

void FRTSCoopSkirmish::Put(FRTSStartWire& Wire) const
{
	for (const FRTSCoopSkirmishPlayer& Player : M_Players)
	{
		Wire.Put(Player.bPlays, 1);
		Wire.Put(Player.Team, 1);
		Wire.Put(Player.Start, 1);
		Wire.Put(Player.Palette, 1);
		Wire.Put(static_cast<uint8>(Player.Faction), 1);
		Wire.Put(static_cast<uint8>(Player.Personality), 1);
	}
}

void FRTSCoopSkirmish::Transfer(FArchive& Archive)
{
	M_Players.SetNum(RTSPlayers::MaxPlayers);
	for (FRTSCoopSkirmishPlayer& Player : M_Players)
	{
		uint8 Plays = Player.bPlays ? 1 : 0;
		Archive << Plays << Player.Team << Player.Start << Player.Palette << Player.Faction << Player.Personality;
		Player.bPlays = Plays != 0;
	}
}
