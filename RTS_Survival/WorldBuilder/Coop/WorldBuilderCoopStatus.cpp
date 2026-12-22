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
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_TargetsLeft);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_HostResult);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_GuestResult);
	DOREPLIFETIME(AWorldBuilderCoopStatus, M_PlayersOut);
}

void AWorldBuilderCoopStatus::SetTargetsLeft(const TArray<int32>& TargetsLeft)
{
	if (not HasAuthority() || M_TargetsLeft == TargetsLeft)
	{
		return;
	}
	M_TargetsLeft = TargetsLeft;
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

bool AWorldBuilderCoopStatus::GetIsOver() const
{
	return M_HostResult != EWorldBuilderCoopResult::Running && M_GuestResult != EWorldBuilderCoopResult::Running;
}
