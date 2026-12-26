// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisGifts.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionWire.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisGiftsPrivate
{
	constexpr int64 RepairIntervalMs = CoopParis::MsPerSecond;

	bool GetIsPlayer(const uint8 Player)
	{
		return Player == FRTSMatchSlots::Host || Player == FRTSMatchSlots::Guest;
	}
}

void UCoopParisGifts::Start(const FCoopParisMap& Map, const UCoopParisData& Data, const uint8 LocalPlayer)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not CoopParisGiftsPrivate::GetIsPlayer(LocalPlayer))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the gifts of the crowns started without a world or player."));
		return;
	}
	M_LocalPlayer = LocalPlayer;
	bM_IsHost = not FRTSNetRole::GetIsConnectedClient(World);
	M_TowerLocation = Map.GetCrownLocation(ECoopParisCrown::Tower);
	// Sight of human players is shortened in a match; the number in the data is what they get.
	M_TowerSightCm = Data.Gifts.TowerSightCm * RTSVision::FullPermille / RTSVision::HumanPermille;
	M_Repair.Centre = Map.GetCrownLocation(ECoopParisCrown::Invalides);
	M_Repair.RadiusCm = Data.Gifts.RepairRadiusCm;
	M_Repair.Share = Data.Gifts.RepairShare * CoopParisGiftsPrivate::RepairIntervalMs / CoopParis::MsPerSecond;
	M_Repair.SecondsOutOfCombat = Data.Gifts.SecondsOutOfCombat;
	bM_IsRunning = true;
}

void UCoopParisGifts::Step(const uint8 CountedCrowns, const int64 Now)
{
	if (not bM_IsRunning)
	{
		return;
	}
	AllowStrikes((CountedCrowns & CoopParis::Bit(ECoopParisCrown::Arc)) != 0);
	if (not bM_IsHost)
	{
		return;
	}
	ShowTowerSight((CountedCrowns & CoopParis::Bit(ECoopParisCrown::Tower)) != 0);
	RepairUnits((CountedCrowns & CoopParis::Bit(ECoopParisCrown::Invalides)) != 0, Now);
}

void UCoopParisGifts::Stop()
{
	if (not bM_IsRunning)
	{
		return;
	}
	bM_IsRunning = false;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || World->bIsTearingDown)
	{
		// Everything goes with the world.
		return;
	}
	AllowStrikes(false);
	ShowTowerSight(false);
}

void UCoopParisGifts::ShowTowerSight(const bool bIsHeld)
{
	if (IsValid(M_TowerSight) == bIsHeld)
	{
		return;
	}
	if (not bIsHeld)
	{
		M_TowerSight->Destroy();
		M_TowerSight = nullptr;
		return;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_TowerSight = GetWorld()->SpawnActor<AGlobalAbilityVisionBubble>(M_TowerLocation, FRotator::ZeroRotator, Parameters);
	if (not IsValid(M_TowerSight))
	{
		return;
	}
	// Zero seconds stays until it is destroyed. The players are allies, so the sight of one serves both.
	constexpr float Seconds = 0.f;
	M_TowerSight->StartVision(M_TowerSightCm, Seconds, FRTSMatchSlots::Host);
}

UGlobalAbilitiesManager* UCoopParisGifts::GetAbilities(const uint8 Player) const
{
	if (bM_IsHost)
	{
		return GlobalAirDelivery::Manager(this, Player);
	}
	const ACPPController* const Controller = Player == M_LocalPlayer
		? Cast<ACPPController>(GetWorld()->GetFirstPlayerController()) : nullptr;
	return IsValid(Controller) ? Controller->GetGlobalAbilitiesManager() : nullptr;
}

void UCoopParisGifts::AllowStrikes(const bool bIsHeld)
{
	const UCoopParisStrikeSubsystem* const Strikes = GetWorld()->GetSubsystem<UCoopParisStrikeSubsystem>();
	if (not IsValid(Strikes))
	{
		return;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		UGlobalAbilitiesManager* const Abilities = GetAbilities(Player);
		if (not IsValid(Abilities))
		{
			continue;
		}
		// On the guest this only changes the tooltip; the host's answer greys the button.
		Strikes->SetIsUsable(*Abilities, bIsHeld);
		const UGlobalAbility* const Strike = Strikes->FindStrike(Abilities);
		if (IsValid(Strike))
		{
			M_Recharge[Player - 1].See(Strike->GetAbilityCosts().CoolDownRemaining, bIsHeld);
		}
	}
}

void UCoopParisGifts::RepairUnits(const bool bIsHeld, const int64 Now)
{
	if (not bIsHeld || Now < M_NextRepairAt)
	{
		return;
	}
	M_NextRepairAt = Now + CoopParisGiftsPrivate::RepairIntervalMs;
	M_Repair.Run(*GetWorld());
}

bool UCoopParisGifts::TakeStrikeRecharged(const uint8 Player)
{
	return CoopParisGiftsPrivate::GetIsPlayer(Player) && M_Recharge[Player - 1].Take();
}
