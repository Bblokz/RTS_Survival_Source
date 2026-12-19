// Copyright (C) Bas Blokzijl - All rights reserved.

void UAttachedRockets::OnFireRocketInSalvo()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	FireRocket();
	M_RocketsRemainingToFire--;
	UWorld* World = GetWorld();
	if (M_RocketsRemainingToFire <= 0 && World)
	{
		OnSalvoFinished();
	}
}
