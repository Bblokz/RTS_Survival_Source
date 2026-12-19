#pragma once

#include "RTSPlayerStatesSubsystem.h"

/** @brief Set up P2 before any owner-specific upgrades can modify the human baseline. */
struct FRTSMatchStatTables
{
	template<typename TGameState>
	static bool Install(TGameState& State)
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(State.GetWorld());
		if (not Slots)
		{
			return false;
		}
		constexpr uint8 GuestSet = 2;
		constexpr uint8 FirstExtra = 0;
		auto& Set = State.M_StatTableSetOfSlot[FRTSMatchSlots::Guest];
		if (Set == GuestSet)
		{
			return true;
		}
		auto& Guest = State.M_ExtraStatTableSets[FirstExtra];
		// The existing faction helpers fill the player maps. Resolve P2 first and leave P1 installed.
		ConfigureTraining(State, Slots->Find(FRTSMatchSlots::Guest)->Faction);
		State.AddGerBuildingBxpOptions();
		Guest.WeaponData = State.M_TPlayerWeaponDataHashMap;
		Guest.TankData = State.M_TPlayerTankDataHashMap;
		Guest.StandaloneTurretData = State.M_TPlayerStandaloneTurretDataHashMap;
		Guest.AircraftData = State.M_TPlayerAircraftDataHashMap;
		Guest.NomadicData = State.M_TPlayerNomadicDataHashMap;
		Guest.SquadData = State.M_TPlayerSquadDataHashMap;
		Guest.BxpData = State.M_TPlayerBxpDataHashMap;
		Guest.DigInData = State.M_TPlayerDigInDataHashMap;
		Guest.AttachedRocketData = State.M_TPlayerAttachedRocketDataHashMap;
		Set = GuestSet;
		ConfigureTraining(State, Slots->Find(FRTSMatchSlots::Host)->Faction);
		return true;
	}

private:
	template<typename TGameState>
	static void ConfigureTraining(TGameState& State, const ERTSFaction Faction)
	{
		if (Faction == ERTSFaction::GerBreakthroughDoctrine)
		{
			State.SetupBreakThroughTrainingOptions();
			return;
		}
		State.SetupStrikeDivisionTrainingOptions();
	}
};
