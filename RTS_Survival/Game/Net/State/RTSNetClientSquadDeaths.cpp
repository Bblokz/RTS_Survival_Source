// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"

#include "Engine/AssetManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

void FRTSNetClientSquads::ExpectDeath(const uint64 UnitId)
{
	FRTSNetSquadSlotId Slot;
	if (not FRTSNetSquadSlotId::TryFromUnitId(FRTSNetUnitId{UnitId}, Slot))
	{
		return;
	}
	const int32 Index = M_Table.FindIndex(Slot);
	if (Index != INDEX_NONE)
	{
		M_Table.GetSoldier(Index).bDeathExpected = true;
		return;
	}
	M_AbsentDeaths.Add(UnitId);
}

void FRTSNetClientSquads::NoteDeath(const FRTSNetAddress Address, const AActor* Actor)
{
	FRTSNetSquadSlotId Slot;
	if (not FRTSNetSquadSlotId::TryFromUnitId(FRTSNetUnitId{Address.Id}, Slot))
	{
		return;
	}
	const int32 Index = M_Table.FindIndex(Slot);
	if (Index != INDEX_NONE && M_Table.GetSoldier(Index).Puppet.Get() == Actor)
	{
		auto& Soldier = M_Table.GetSoldier(Index);
		Soldier.bDeathPlayed = true;
		if (auto* const Body = Cast<ASquadUnit>(Soldier.Puppet.Get()))
		{
			Soldier.Presentation.Suspend(*Body);
		}
	}
}

void FRTSNetClientSquads::RemovePuppet(const FRTSNetSquadSlotId SlotId, FRTSNetDeathLedger* Ledger)
{
	const int32 SoldierIndex = M_Table.FindIndex(SlotId);
	if (SoldierIndex == INDEX_NONE)
	{
		return;
	}
	ASquadUnit* const Puppet = Cast<ASquadUnit>(M_Table.GetSoldier(SoldierIndex).Puppet.Get());
	if (not IsValid(Puppet))
	{
		const auto& Missing = M_Table.GetSoldier(SoldierIndex);
		if (Missing.bDeathExpected && not Missing.bDeathPlayed)
		{
			M_AbsentDeaths.Add(SlotId.ToUnitId().Value);
		}
		return;
	}
	M_Table.GetSoldier(SoldierIndex).Presentation.Suspend(*Puppet);
	++M_Stats.PuppetsRemoved;
	const auto& Soldier = M_Table.GetSoldier(SoldierIndex);
	const FRTSNetAddress Address{SlotId.ToUnitId().Value, ERTSNetAddressKind::Soldier};
	if (not Ledger && FRTSNetRole::GetIsConnectedClient(*Puppet))
	{
		Ledger = FRTSNetDeathLedger::Get(Puppet->GetWorld());
	}
	if (Soldier.bDeathPlayed || (Soldier.bDeathExpected && Ledger
		&& Ledger->Retain(*Puppet, Address, Soldier.JoinedGeneration, M_RosterGeneration)))
	{
		RTS_FIGHT_WRITE(Puppet, DeathHold);
		// The slot may be reused immediately. The held actor stays in its squad until
		// NetCopy_PlayDeath unregisters it and starts the actual presentation.
		return;
	}
	if (ASquadController* const Squad = FindSquadActor(SlotId.SquadId))
	{
		Squad->RemoveHostDrivenSoldierPuppet(Puppet);
		return;
	}
	// The squad's copy is gone already; a puppet reports its end to no squad.
	Puppet->Destroy();
}
