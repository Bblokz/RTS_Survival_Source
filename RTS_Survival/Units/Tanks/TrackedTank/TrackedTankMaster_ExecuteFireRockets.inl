// Copyright (C) Bas Blokzijl - All rights reserved.

void ATrackedTankMaster::ExecuteFireRockets()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (IsValid(M_AttachedRockets))
	{
		M_AttachedRockets->ExecuteFireAllRockets();
	}
}
