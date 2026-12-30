// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishLobbyRules.h"

#include "SkirmishMapDefinition.h"

FSkirmishMatchSetup SkirmishLobbyRules::ChangeMap(const FSkirmishMatchSetup& Old, const USkirmishMapDefinition& Map)
{
	FSkirmishMatchSetup Setup = Map.MakeDefaultSetup();
	if (not Map.GetUsesSkirmishAI())
	{
		// The enemy of a mission map is fixed, so nothing of the old opponents may close its slot.
		if (Setup.Slots.IsValidIndex(0) && Old.Slots.IsValidIndex(Old.GetHumanSlotIndex()))
		{
			Setup.Slots[0].bHumanUsesShieldRails = Old.Slots[Old.GetHumanSlotIndex()].bHumanUsesShieldRails;
		}
		return Setup;
	}
	for (int32 Index = 0; Index < Setup.Slots.Num() && Index < Old.Slots.Num(); ++Index)
	{
		const FSkirmishSlotSetup& Before = Old.Slots[Index];
		FSkirmishSlotSetup& Slot = Setup.Slots[Index];
		Slot.Occupant = Before.Occupant;
		Slot.AIFaction = Before.AIFaction;
		Slot.bHumanUsesShieldRails = Before.bHumanUsesShieldRails;
		Slot.Personality = Before.Personality;
		Slot.BuildFocus = Before.BuildFocus;
		// A smaller map offers fewer teams.
		Slot.Team = Map.GetSupportsTeams() && Before.Team <= Map.GetMaxPlayers() ? Before.Team : 0;
		Slot.StartPosition = Slot.GetIsOccupied() ? Slot.StartPosition : INDEX_NONE;
	}
	if (Setup.GetHumanSlotIndex() == INDEX_NONE && not Setup.Slots.IsEmpty())
	{
		Setup.Slots[0].Occupant = ESkirmishSlotOccupant::Human;
	}
	return Setup;
}

void SkirmishLobbyRules::SetAI(FSkirmishMatchSetup& Setup, const int32 Slot, const int32 Army)
{
	if (not Setup.Slots.IsValidIndex(Slot) || Setup.Slots[Slot].Occupant == ESkirmishSlotOccupant::Human
		|| Army > static_cast<int32>(ESkirmishAIFaction::Random))
	{
		return;
	}
	FSkirmishSlotSetup& Entry = Setup.Slots[Slot];
	if (Army <= NoAI)
	{
		Entry.Occupant = ESkirmishSlotOccupant::Closed;
		Entry.StartPosition = INDEX_NONE;
		Entry.Team = 0;
		return;
	}
	Entry.Occupant = ESkirmishSlotOccupant::AI;
	Entry.AIFaction = static_cast<ESkirmishAIFaction>(Army);
}

void SkirmishLobbyRules::SetTeam(FSkirmishMatchSetup& Setup, const int32 Slot, const int32 Team,
	const USkirmishMapDefinition& Map)
{
	if (Setup.Slots.IsValidIndex(Slot) && Map.GetSupportsTeams())
	{
		Setup.Slots[Slot].Team = FMath::Clamp(Team, 0, Map.GetMaxPlayers());
	}
}

void SkirmishLobbyRules::SetStart(FSkirmishMatchSetup& Setup, const int32 Slot, const int32 Start,
	const USkirmishMapDefinition& Map)
{
	if (not Setup.Slots.IsValidIndex(Slot) || Start < INDEX_NONE || Start >= Map.GetMaxPlayers())
	{
		return;
	}
	const int32 Holder = FindSlotOnStart(Setup, Start);
	if (Holder != INDEX_NONE)
	{
		Setup.Slots[Holder].StartPosition = Setup.Slots[Slot].StartPosition;
	}
	Setup.Slots[Slot].StartPosition = Start;
}

int32 SkirmishLobbyRules::FindSlotOnStart(const FSkirmishMatchSetup& Setup, const int32 Start)
{
	return Start == INDEX_NONE ? INDEX_NONE : Setup.Slots.IndexOfByPredicate([Start](const FSkirmishSlotSetup& Slot)
	{
		return Slot.GetIsOccupied() && Slot.StartPosition == Start;
	});
}
