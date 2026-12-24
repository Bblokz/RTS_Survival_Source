#include "DontLoseHQMission.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"

#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Defeat/RTSDefeatType.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Types/MovePlayerCameraTypes.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace DontLoseHQMissionConstants
{
	constexpr int32 RetryFindHQDelaySeconds = 2;
	constexpr int32 MaxFindHQAttempts = 5;
}

void UDontLoseHQMission::OnMissionStart()
{
	if (GetIsMissionComplete())
	{
		return;
	}

	// The HQ is found in OnMissionStartedNative, which also runs when a trigger starts this mission later; binding
	// only here skipped every DontLoseHQ mission that waits on a trigger (Ger_Berlin's KeepHQ).
	Super::OnMissionStart();
}

void UDontLoseHQMission::OnMissionStartedNative()
{
	Super::OnMissionStartedNative();
	M_HQFindAttempts = 0;
	M_BoundHQs = 0;
	M_FallenHQs = 0;
	bM_HasTriggeredHQLossFlow = false;
	M_PlayerHQ = nullptr;
	if (FRTSPlayers::HasMatchRoles())
	{
		if (auto* const Units = FRTS_Statics::GetGameUnitManager(this))
		{
			Units->GameUnitDelegates.RegisterListener(this, FRTSMatchSlots::Host, &UDontLoseHQMission::OnMatchTankChanged);
			Units->GameUnitDelegates.RegisterListener(this, FRTSMatchSlots::Guest, &UDontLoseHQMission::OnMatchTankChanged);
		}
	}
	TryFindAndBindPlayerHQ();
}

void UDontLoseHQMission::OnMissionComplete()
{
	bM_HasTriggeredHQLossFlow = true;
	ClearMissionTimers();
	Super::OnMissionComplete();
}

void UDontLoseHQMission::OnMissionFailed()
{
	bM_HasTriggeredHQLossFlow = true;
	ClearMissionTimers();
	Super::OnMissionFailed();
}

void UDontLoseHQMission::ClearMissionTimers()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	if (FRTSPlayers::HasMatchRoles())
	{
		if (auto* const Units = FRTS_Statics::GetGameUnitManager(this))
		{
			Units->GameUnitDelegates.UnregisterTankListener(this, FRTSMatchSlots::Host);
			Units->GameUnitDelegates.UnregisterTankListener(this, FRTSMatchSlots::Guest);
		}
	}
	World->GetTimerManager().ClearTimer(M_RetryFindHQHandle);
	World->GetTimerManager().ClearTimer(M_DefeatAfterHQLostHandle);
}

void UDontLoseHQMission::OnMatchTankChanged(ATankMaster* Tank, const bool bAdded)
{
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not bAdded || not IsValid(Tank) || not Tank->IsA<ANomadicVehicle>() || GetIsMissionComplete())
	{
		return;
	}
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(Tank);
	if (not FRTSPlayers::IsHumanPlayer(Player) || EnemyMissionPlayers::LivingHQ(this, Player) != Tank)
	{
		return;
	}
	const uint8 Bit = FRTSPlayers::GetPlayerBit(Player);
	M_FallenHQs &= ~Bit;
	M_BoundHQs &= ~Bit;
	bM_HasTriggeredHQLossFlow = false;
	World->GetTimerManager().ClearTimer(M_DefeatAfterHQLostHandle);
	BindMatchHQs();
}

void UDontLoseHQMission::BindMatchHQs()
{
	for (uint8 Player = FRTSMatchSlots::Host; Player <= FRTSMatchSlots::Guest; ++Player)
	{
		if (FRTSPlayers::IsPlayerInMask(Player, M_BoundHQs))
		{
			continue;
		}
		ANomadicVehicle* const HQ = EnemyMissionPlayers::LivingHQ(this, Player);
		if (HQ == nullptr)
		{
			continue;
		}
		HQ->OnUnitDies.RemoveAll(this);
		HQ->OnUnitDies.AddUObject(this, &UDontLoseHQMission::OnMatchHQDied, Player, TWeakObjectPtr<ANomadicVehicle>(HQ));
		M_BoundHQs |= FRTSPlayers::GetPlayerBit(Player);
	}
	// A late arrival is not a death. Keep listening for the missing seat until mission teardown.
	if (M_BoundHQs != EnemyMissionPlayers::Humans() && GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(M_RetryFindHQHandle, this, &UDontLoseHQMission::HandleRetryFindPlayerHQ,
			DontLoseHQMissionConstants::RetryFindHQDelaySeconds, false);
	}
}

void UDontLoseHQMission::OnMatchHQDied(const uint8 Player, const TWeakObjectPtr<ANomadicVehicle> HQ)
{
	if (GetIsMissionComplete() || bM_HasTriggeredHQLossFlow)
	{
		return;
	}
	M_FallenHQs |= FRTSPlayers::GetPlayerBit(Player);
	if (not EnemyMissionPlayers::AllFallen(M_FallenHQs, EnemyMissionPlayers::Humans()))
	{
		return;
	}
	M_PlayerHQ = HQ;
	HandlePlayerHQDied();
}

void UDontLoseHQMission::TryFindAndBindPlayerHQ()
{
	if (FRTSPlayers::HasMatchRoles())
	{
		BindMatchHQs();
		return;
	}
	UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("DontLoseHQMission failed finding the player HQ because GameUnitManager is invalid.");
		return;
	}

	ANomadicVehicle* PlayerHQ = GameUnitManager->GetPlayerHQ();
	if (not IsValid(PlayerHQ))
	{
		HandleNoPlayerHQFound();
		return;
	}

	M_PlayerHQ = PlayerHQ;
	M_LastKnownHQPosition = PlayerHQ->GetActorLocation();
	BindToPlayerHQDeath();
}

void UDontLoseHQMission::HandleNoPlayerHQFound()
{
	M_HQFindAttempts += 1;
	if (M_HQFindAttempts >= DontLoseHQMissionConstants::MaxFindHQAttempts)
	{
		RTSFunctionLibrary::ReportError("DontLoseHQMission failed to find the player HQ after maximum retries.");
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("DontLoseHQMission could not schedule the player HQ retry because world is invalid.");
		return;
	}

	World->GetTimerManager().SetTimer(
		M_RetryFindHQHandle,
		this,
		&UDontLoseHQMission::HandleRetryFindPlayerHQ,
		DontLoseHQMissionConstants::RetryFindHQDelaySeconds,
		false);
}

void UDontLoseHQMission::BindToPlayerHQDeath()
{
	if (not GetIsValidPlayerHQ())
	{
		return;
	}

	M_PlayerHQ->OnUnitDies.AddUObject(this, &UDontLoseHQMission::HandlePlayerHQDied);
}

void UDontLoseHQMission::HandlePlayerHQDied()
{
	if (GetIsMissionComplete() || bM_HasTriggeredHQLossFlow)
	{
		return;
	}
	bM_HasTriggeredHQLossFlow = true;

	ANomadicVehicle* PlayerHQ = M_PlayerHQ.Get();
	if (IsValid(PlayerHQ))
	{
		M_LastKnownHQPosition = PlayerHQ->GetActorLocation();
	}

	// The defeat could not pause the game while a tour of this mission holds the screen.
	CancelActiveCameraTour();
	StartHQLossCameraPan();
	TriggerHQLossAnnouncerVoiceLine();
	ScheduleMissionDefeat();
}

void UDontLoseHQMission::StartHQLossCameraPan()
{
	FMovePlayerCamera CameraMove;
	CameraMove.MoveToLocation = M_LastKnownHQPosition;
	CameraMove.TimeToMove = M_CameraPanTimeToHQDeathLocation;
	CameraMove.TimeCameraInputDisabled = M_CameraPanTimeToHQDeathLocation;
	MoveCamera(CameraMove);
}

void UDontLoseHQMission::TriggerHQLossAnnouncerVoiceLine() const
{
	PlayPlayerAnnouncerLine(EAnnouncerVoiceLineType::DefeatLostHQ);
}

void UDontLoseHQMission::ScheduleMissionDefeat()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("DontLoseHQMission could not schedule defeat because world is invalid.");
		return;
	}

	const float DefeatDelaySeconds = FMath::Max(0.0f, M_DefeatDelayAfterHQLost);
	if (DefeatDelaySeconds <= KINDA_SMALL_NUMBER)
	{
		HandleTriggerDefeatDelayed();
		return;
	}

	World->GetTimerManager().SetTimer(
		M_DefeatAfterHQLostHandle,
		this,
		&UDontLoseHQMission::HandleTriggerDefeatDelayed,
		DefeatDelaySeconds,
		false);
}

void UDontLoseHQMission::HandleRetryFindPlayerHQ()
{
	if (GetIsMissionComplete())
	{
		return;
	}

	TryFindAndBindPlayerHQ();
}

void UDontLoseHQMission::HandleTriggerDefeatDelayed()
{
	if (GetIsMissionComplete())
	{
		return;
	}

	if (FRTSPlayers::HasMatchRoles())
	{
		for (uint8 Player = FRTSMatchSlots::Host; Player <= FRTSMatchSlots::Guest; ++Player)
		{
			if (EnemyMissionPlayers::LivingHQ(this, Player))
			{
				M_FallenHQs &= ~FRTSPlayers::GetPlayerBit(Player);
			}
		}
		if (not EnemyMissionPlayers::AllFallen(M_FallenHQs, EnemyMissionPlayers::Humans()))
		{
			M_BoundHQs = M_FallenHQs;
			bM_HasTriggeredHQLossFlow = false;
			BindMatchHQs();
			return;
		}
	}

	AMissionManager* MissionManager = GetMissionManagerChecked();
	if (not IsValid(MissionManager))
	{
		RTSFunctionLibrary::ReportError("DontLoseHQMission failed triggering defeat because mission manager is invalid.");
		return;
	}

	MissionManager->TriggerDefeat(ERTSDefeatType::LostHQ);
}

bool UDontLoseHQMission::GetIsValidPlayerHQ() const
{
	if (M_PlayerHQ.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_PlayerHQ",
		"UDontLoseHQMission::GetIsValidPlayerHQ",
		this);

	return false;
}
