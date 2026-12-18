#include "RTS_Survival/Game/Net/RTSNetRole.h"
// Copyright (C) Bas Blokzijl - All rights reserved.

const AActor* USkirmishWallComponent::FindDeployedHQ(const ASkirmishEnemyController& Controller) const
{
	const int32 Player = Controller.GetControlledPlayer();
	const FVector Home = Controller.GetActorLocation();
	for (TActorIterator<ANomadicVehicle> Nomad(GetWorld()); Nomad; ++Nomad)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*Nomad))
		{
			continue;
		}
		if (Nomad->GetNomadicStatus() == ENomadStatus::Building && FRTSPlayers::GetOwningPlayerOfActor(*Nomad) == Player
			&& FVector::Dist2D(Nomad->GetActorLocation(), Home) < SkirmishWallComponentFilePrivate::WallHomeRadius)
		{
			return *Nomad;
		}
	}
	return nullptr;
}
