// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopStatus.h"

#include "Net/UnrealNetwork.h"

AWorldBuilderCoopStatus::AWorldBuilderCoopStatus()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;
}

void AWorldBuilderCoopStatus::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWorldBuilderCoopStatus, bM_IsFromHost);
	DOREPLIFETIME(AWorldBuilderCoopStatus, bM_HasBegunIntro);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_ObjectivesLeft);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_HostResult);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_GuestResult);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_PlayersOut);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_HappenedTriggers);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_ShownActions);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_ShownTimers);
}

void AWorldBuilderCoopStatus::SetIsFromHost()
{
	if (not HasAuthority() || bM_IsFromHost)
	{
		return;
	}
	bM_IsFromHost = true;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetHasBegunIntro()
{
	if (not HasAuthority() || bM_HasBegunIntro)
	{
		return;
	}
	bM_HasBegunIntro = true;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetObjectivesLeft(const TArray<int32>& ObjectivesLeft)
{
	if (not HasAuthority() || M_ObjectivesLeft == ObjectivesLeft)
	{
		return;
	}
	M_ObjectivesLeft = ObjectivesLeft;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetResult(const EWorldBuilderCoopResult Result)
{
	SetResultOf(1, Result);
	SetResultOf(2, Result);
}

void AWorldBuilderCoopStatus::SetResultOf(const int32 Human, const EWorldBuilderCoopResult Result)
{
	EWorldBuilderCoopResult& Current = Human == 1 ? M_HostResult : M_GuestResult;
	if (not HasAuthority() || Current == Result)
	{
		return;
	}
	Current = Result;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetPlayersOut(const uint8 Players)
{
	if (not HasAuthority() || M_PlayersOut == Players)
	{
		return;
	}
	M_PlayersOut = Players;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetHappenedTriggers(const uint32 Triggers)
{
	if (not HasAuthority() || M_HappenedTriggers == Triggers)
	{
		return;
	}
	M_HappenedTriggers = Triggers;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetShownActions(const TArray<FWorldBuilderShownAction>& Actions)
{
	if (not HasAuthority() || M_ShownActions == Actions)
	{
		return;
	}
	M_ShownActions = Actions;
	ForceNetUpdate();
}

void AWorldBuilderCoopStatus::SetShownTimers(const TArray<FWorldBuilderShownTimer>& Timers)
{
	if (not HasAuthority() || M_ShownTimers == Timers)
	{
		return;
	}
	M_ShownTimers = Timers;
	ForceNetUpdate();
}

bool AWorldBuilderCoopStatus::GetIsOver() const
{
	return M_HostResult != EWorldBuilderCoopResult::Running && M_GuestResult != EWorldBuilderCoopResult::Running;
}
