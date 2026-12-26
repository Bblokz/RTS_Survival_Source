// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishSetupTypes.h"

#include "RTS_Survival/Game/Players/RTSPlayers.h"

#define LOCTEXT_NAMESPACE "SkirmishSetup"

namespace SkirmishSetupPrivate
{
	struct FSide
	{
		int32 RelationTeam = INDEX_NONE;
		int32 Size = 0;
		bool bHasHuman = false;
	};

	// Random keeps its even split between the Soviets and the Strike Division; the Soviet half splits evenly
	// between the Director of Shield and the Director of Forge. The rail base is new and only comes when it is picked;
	// adding it here would also change the start positions, which are drawn after this from the same stream.
	void ResolveAIFaction(const ESkirmishAIFaction Faction, FRandomStream& Random, FSkirmishResolvedPlayer& OutPlayer)
	{
		ESkirmishAIFaction RolledFaction = Faction;
		if (Faction == ESkirmishAIFaction::Random)
		{
			const bool bRollsStrikeDivision = Random.RandRange(0, 1) == 1;
			const bool bRollsForge = Random.RandRange(0, 1) == 1;
			RolledFaction = bRollsStrikeDivision
				                ? ESkirmishAIFaction::StrikeDivision
				                : (bRollsForge ? ESkirmishAIFaction::SovietForge : ESkirmishAIFaction::Soviet);
		}
		OutPlayer.bStrikeDivision = RolledFaction == ESkirmishAIFaction::StrikeDivision;
		OutPlayer.EnemyDirector = RolledFaction == ESkirmishAIFaction::SovietForge
			                          ? EEnemyDirector::DirectorOfForge
			                          : EEnemyDirector::DirectorOfShield;
		OutPlayer.bUsesShieldRails = RolledFaction == ESkirmishAIFaction::SovietShieldRails;
	}
}

int32 FSkirmishMatchSetup::GetOccupiedSlotCount() const
{
	int32 Count = 0;
	for (const FSkirmishSlotSetup& Slot : Slots)
	{
		Count += Slot.GetIsOccupied() ? 1 : 0;
	}
	return Count;
}

int32 FSkirmishMatchSetup::GetHumanSlotIndex() const
{
	return Slots.IndexOfByPredicate([](const FSkirmishSlotSetup& Slot)
	{
		return Slot.Occupant == ESkirmishSlotOccupant::Human;
	});
}

bool FSkirmishMatchSetup::Resolve(const int32 NumStartPositions, TArray<FSkirmishResolvedPlayer>& OutPlayers,
                                  FText& OutError) const
{
	OutPlayers.Reset();
	OutError = FText::GetEmpty();
	int32 Humans = 0;
	int32 AIs = 0;
	for (const FSkirmishSlotSetup& Slot : Slots)
	{
		Humans += Slot.Occupant == ESkirmishSlotOccupant::Human ? 1 : 0;
		AIs += Slot.Occupant == ESkirmishSlotOccupant::AI ? 1 : 0;
	}
	if (Humans != 1)
	{
		OutError = LOCTEXT("OneHuman", "Exactly one slot must be you.");
		return false;
	}
	if (AIs < 1)
	{
		OutError = LOCTEXT("OneAI", "Add at least one AI opponent.");
		return false;
	}
	if (Humans + AIs > FMath::Min(NumStartPositions, RTSPlayers::MaxPlayers))
	{
		OutError = FText::Format(LOCTEXT("TooMany", "This map has room for {0} players."),
		                         FMath::Min(NumStartPositions, RTSPlayers::MaxPlayers));
		return false;
	}

	// Explicit start positions must be on the map and unique.
	TArray<bool> TakenPositions;
	TakenPositions.Init(false, FMath::Max(NumStartPositions, 0));
	for (const FSkirmishSlotSetup& Slot : Slots)
	{
		if (not Slot.GetIsOccupied() || Slot.StartPosition == INDEX_NONE)
		{
			continue;
		}
		if (not TakenPositions.IsValidIndex(Slot.StartPosition))
		{
			OutError = LOCTEXT("BadStart", "A start position is not on this map.");
			return false;
		}
		if (TakenPositions[Slot.StartPosition])
		{
			OutError = LOCTEXT("SameStart", "Two players picked the same start position.");
			return false;
		}
		TakenPositions[Slot.StartPosition] = true;
	}

	FRandomStream Random(RandomSeed);
	TArray<int32> FreePositions;
	for (int32 Index = 0; Index < TakenPositions.Num(); ++Index)
	{
		if (not TakenPositions[Index])
		{
			FreePositions.Add(Index);
		}
	}

	// Human first (player 1), then AI players 2, 3, 4 in lobby order.
	int32 NextAIPlayer = RTSPlayers::FirstAIPlayer;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const ESkirmishSlotOccupant Wanted = Pass == 0 ? ESkirmishSlotOccupant::Human : ESkirmishSlotOccupant::AI;
		for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
		{
			const FSkirmishSlotSetup& Slot = Slots[SlotIndex];
			if (Slot.Occupant != Wanted)
			{
				continue;
			}
			FSkirmishResolvedPlayer Player;
			Player.SlotIndex = SlotIndex;
			Player.bIsHuman = Pass == 0;
			Player.Player = Player.bIsHuman ? RTSPlayers::HumanPlayer : NextAIPlayer++;
			Player.StartPosition = Slot.StartPosition;
			Player.RelationTeam = Slot.Team > 0 ? Slot.Team : SkirmishSetup::SoloRelationTeamBase + Player.Player;
			Player.bUsesShieldRails = Player.bIsHuman && Slot.bHumanUsesShieldRails;
			if (not Player.bIsHuman)
			{
				SkirmishSetupPrivate::ResolveAIFaction(Slot.AIFaction, Random, Player);
			}
			Player.Personality = Slot.Personality;
			Player.BuildFocus = Slot.BuildFocus;
			OutPlayers.Add(Player);
		}
	}
	// Random start positions: drawn after every explicit pick is known, in player order.
	for (FSkirmishResolvedPlayer& Player : OutPlayers)
	{
		if (Player.StartPosition != INDEX_NONE)
		{
			continue;
		}
		const int32 Pick = Random.RandRange(0, FreePositions.Num() - 1);
		Player.StartPosition = FreePositions[Pick];
		FreePositions.RemoveAt(Pick);
	}

	// Somebody must be hostile to somebody: everyone on one team is no match.
	const int32 FirstTeam = OutPlayers[0].RelationTeam;
	const bool bAllOneTeam = not OutPlayers.ContainsByPredicate([FirstTeam](const FSkirmishResolvedPlayer& Player)
	{
		return Player.RelationTeam != FirstTeam;
	});
	if (bAllOneTeam)
	{
		OutError = LOCTEXT("OneTeam", "Everyone is on the same team: put an opponent on another team.");
		OutPlayers.Reset();
		return false;
	}
	return true;
}

FText FSkirmishMatchSetup::GetMatchLabel(const TArray<FSkirmishResolvedPlayer>& Players)
{
	using namespace SkirmishSetupPrivate;
	TArray<FSide> Sides;
	for (const FSkirmishResolvedPlayer& Player : Players)
	{
		FSide* Side = Sides.FindByPredicate([&Player](const FSide& Candidate)
		{
			return Candidate.RelationTeam == Player.RelationTeam;
		});
		if (not Side)
		{
			Side = &Sides.AddDefaulted_GetRef();
			Side->RelationTeam = Player.RelationTeam;
		}
		++Side->Size;
		Side->bHasHuman |= Player.bIsHuman;
	}
	if (Sides.Num() < 2)
	{
		return FText::GetEmpty();
	}
	// The human's side first, then the others largest first.
	Sides.StableSort([](const FSide& A, const FSide& B)
	{
		if (A.bHasHuman != B.bHasHuman)
		{
			return A.bHasHuman;
		}
		return A.Size > B.Size;
	});
	TArray<FString> Parts;
	for (const FSide& Side : Sides)
	{
		Parts.Add(FString::FromInt(Side.Size));
	}
	return FText::FromString(FString::Join(Parts, TEXT("v")));
}

FText SkirmishSetup::GetTeamName(const int32 Team)
{
	if (Team <= 0)
	{
		return LOCTEXT("NoTeam", "-");
	}
	return FText::FromString(FString::Chr(static_cast<TCHAR>(TEXT('A') + Team - 1)));
}

FText SkirmishSetup::GetPersonalityName(const ESkirmishPersonality Personality)
{
	switch (Personality)
	{
	case ESkirmishPersonality::Aggressive: return LOCTEXT("PersAggressive", "Aggressive");
	case ESkirmishPersonality::Defensive: return LOCTEXT("PersDefensive", "Defensive");
	case ESkirmishPersonality::Steamroller: return LOCTEXT("PersSteamroller", "Steamroller");
	case ESkirmishPersonality::Balanced:
	default: return LOCTEXT("PersBalanced", "Balanced");
	}
}

FText SkirmishSetup::GetPersonalityDescription(const ESkirmishPersonality Personality)
{
	switch (Personality)
	{
	case ESkirmishPersonality::Aggressive:
		return LOCTEXT("PersAggressiveText", "Attacks often in small groups of units.");
	case ESkirmishPersonality::Defensive:
		return LOCTEXT("PersDefensiveText", "Doesn't attack much, mostly builds defences.");
	case ESkirmishPersonality::Steamroller:
		return LOCTEXT("PersSteamrollerText",
			"Does everything it can to build up a force as fast as possible to crush you as fast as possible.");
	case ESkirmishPersonality::Balanced:
	default:
		return LOCTEXT("PersBalancedText", "Finds a balance between attacking and building defensive structures.");
	}
}

FText SkirmishSetup::GetBuildFocusName(const ESkirmishBuildFocus Focus)
{
	switch (Focus)
	{
	case ESkirmishBuildFocus::InfantryAndArmoredCars: return LOCTEXT("FocusInfantry", "Infantry & cars");
	case ESkirmishBuildFocus::TankLover: return LOCTEXT("FocusTanks", "Tank lover");
	case ESkirmishBuildFocus::HeavyTankRoller: return LOCTEXT("FocusHeavy", "Heavy tanks");
	case ESkirmishBuildFocus::Turtle: return LOCTEXT("FocusTurtle", "Turtle");
	case ESkirmishBuildFocus::Normal:
	default: return LOCTEXT("FocusNormal", "Normal");
	}
}

FText SkirmishSetup::GetBuildFocusDescription(const ESkirmishBuildFocus Focus)
{
	switch (Focus)
	{
	case ESkirmishBuildFocus::InfantryAndArmoredCars:
		return LOCTEXT("FocusInfantryText", "Trains infantry and armoured cars.");
	case ESkirmishBuildFocus::TankLover:
		return LOCTEXT("FocusTanksText", "Favours medium tanks.");
	case ESkirmishBuildFocus::HeavyTankRoller:
		return LOCTEXT("FocusHeavyText", "More harvesters, then heavy tanks.");
	case ESkirmishBuildFocus::Turtle:
		return LOCTEXT("FocusTurtleText", "Rings its bases with weapon pits; attacks late.");
	case ESkirmishBuildFocus::Normal:
	default:
		return LOCTEXT("FocusNormalText", "The faction's standard build order.");
	}
}

void SkirmishSetup::ResolveAIFaction(const ESkirmishAIFaction Faction, FRandomStream& Random,
                                     FSkirmishResolvedPlayer& OutPlayer)
{
	SkirmishSetupPrivate::ResolveAIFaction(Faction, Random, OutPlayer);
}

FText SkirmishSetup::GetAIFactionName(const ESkirmishAIFaction Faction)
{
	switch (Faction)
	{
	case ESkirmishAIFaction::StrikeDivision: return LOCTEXT("FactionStrike", "Strike Division");
	// Kept as short as "Strike Division": the lobby's side column fits no more; the descriptions give the full name.
	case ESkirmishAIFaction::SovietForge: return LOCTEXT("FactionSovietForge", "Forge Director");
	case ESkirmishAIFaction::SovietShieldRails: return LOCTEXT("FactionShieldRails", "Shield (Rails)");
	case ESkirmishAIFaction::Random: return LOCTEXT("FactionRandom", "Random");
	case ESkirmishAIFaction::Soviet:
	default: return LOCTEXT("FactionSoviet", "Shield Director");
	}
}

FText SkirmishSetup::GetAIFactionDescription(const ESkirmishAIFaction Faction)
{
	switch (Faction)
	{
	case ESkirmishAIFaction::StrikeDivision:
		return LOCTEXT("FactionStrikeText", "Drives nomadic trucks that deploy into buildings.");
	case ESkirmishAIFaction::SovietForge:
		return LOCTEXT("FactionSovietForgeText",
		               "Soviets under the Director of Forge: refineries and trench lines, fielding the Forge versions "
		               "of their units.");
	case ESkirmishAIFaction::SovietShieldRails:
		return LOCTEXT("FactionShieldRailsText",
		               "Soviets under the Director of Shield, with a base on rails: cranes and rail guns ride between its "
		               "platforms. Cut the track to switch buildings off.");
	case ESkirmishAIFaction::Random:
		return LOCTEXT("FactionRandomText",
		               "Soviets (Shield or Forge) or the Strike Division, picked at random for the match.");
	case ESkirmishAIFaction::Soviet:
	default:
		return LOCTEXT("FactionSovietText",
		               "Soviets under the Director of Shield: refineries and trench lines, fielding their standard "
		               "units.");
	}
}

FText SkirmishSetup::GetHumanSideName(const bool bUsesShieldRails)
{
	return bUsesShieldRails ? GetAIFactionName(ESkirmishAIFaction::SovietShieldRails) : LOCTEXT("SideGerman", "German");
}

FText SkirmishSetup::GetHumanSideDescription(const bool bUsesShieldRails)
{
	return bUsesShieldRails
		       ? LOCTEXT("SideShieldRailsText", "Soviets under the Director of Shield. Buildings stand on plates joined by "
			                 "track; cranes and rail guns ride between them.")
		       : LOCTEXT("SideGermanText", "Pick a German army on the next screen.");
}

FText SkirmishSetup::GetOccupantName(const ESkirmishSlotOccupant Occupant)
{
	switch (Occupant)
	{
	case ESkirmishSlotOccupant::Human: return LOCTEXT("OccupantHuman", "You");
	case ESkirmishSlotOccupant::AI: return LOCTEXT("OccupantAI", "AI");
	case ESkirmishSlotOccupant::Closed:
	default: return LOCTEXT("OccupantClosed", "Closed");
	}
}

FLinearColor SkirmishSetup::GetSlotColor(const int32 SlotIndex)
{
	static const FLinearColor Colors[] = {
		FLinearColor(FColor::FromHex(TEXT("3FA9F5"))), // blue
		FLinearColor(FColor::FromHex(TEXT("E5483B"))), // red
		FLinearColor(FColor::FromHex(TEXT("F2C230"))), // yellow
		FLinearColor(FColor::FromHex(TEXT("5BC85B"))), // green
	};
	return Colors[FMath::Abs(SlotIndex) % UE_ARRAY_COUNT(Colors)];
}

#undef LOCTEXT_NAMESPACE
