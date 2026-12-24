// Copyright (C) Bas Blokzijl - All rights reserved.

void AAircraftMaster::StartWeaponFire()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	FRTSAircraftHelpers::AircraftDebug("fire weapons", FColor::Purple);
	FireAttachedWeapons();
	StartRocketFire();
	IssuedActionsState.bM_AreWeaponsActive = true;
}

bool AAircraftMaster::GetCarriesRockets() const
{
	return IsValid(M_AircraftBombComponent) && M_AircraftBombComponent->GetFiresRockets();
}

void AAircraftMaster::StartRocketFire()
{
	if (not GetCarriesRockets())
	{
		return;
	}
	if (M_AircraftAttackData.bM_IsAttackGround)
	{
		M_AircraftBombComponent->StartRocketsAtLocation(M_AircraftAttackData.TargetLocation);
		return;
	}
	// Unguided: against another aircraft they stay under the wings.
	if (AActor* const Target = M_AircraftAttackData.TargetActor.Get(); IsValid(Target) && not Target->IsA<AAircraftMaster>())
	{
		M_AircraftBombComponent->StartRockets(Target);
	}
}

void AAircraftMaster::FireAttachedWeapons() const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not EnsureAircraftWeaponIsValid())
	{
		return;
	}
	if (M_AircraftAttackData.bM_IsAttackGround)
	{
		M_AircraftWeapon->AllWeaponsFireAtLocation(M_AircraftAttackData.TargetLocation);
		return;
	}
	M_AircraftWeapon->AllWeaponsFire(M_AircraftAttackData.TargetActor);
}

void AAircraftMaster::StartBombThrowing(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValidBombComponent())
	{
		return;
	}
	M_AircraftBombComponent->StartThrowingBombs(TargetActor);
	IssuedActionsState.bM_AreBombsActive = true;
}

void AAircraftMaster::StartBombThrowingAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValidBombComponent())
	{
		return;
	}
	M_AircraftBombComponent->StartThrowingBombsAtLocation(TargetLocation);
	IssuedActionsState.bM_AreBombsActive = true;
}

void AAircraftMaster::Strafe_UpdateWeaponTargetLocation() const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IssuedActionsState.bM_AreWeaponsActive)
	{
		return;
	}

	if (GetCarriesRockets())
	{
		M_AircraftBombComponent->UpdateGroundTargetLocation(M_AircraftAttackData.TargetLocation);
	}
	if (not EnsureAircraftWeaponIsValid())
	{
		return;
	}

	M_AircraftWeapon->UpdateGroundTargetLocation(M_AircraftAttackData.TargetLocation);
}

void AAircraftMaster::CarpetBombing_UpdateBombTargetLocation() const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const bool bIsBombing = M_CarpetBombingState.Phase == EAircraftCarpetBombingPhase::BombingToEnd
		|| M_CarpetBombingState.Phase == EAircraftCarpetBombingPhase::BombingToStart;
	if (not bIsBombing || not IsValidBombComponent())
	{
		return;
	}

	FVector MovingBombTargetLocation = GetActorLocation();
	MovingBombTargetLocation.Z -= M_AircraftMovementSettings.TakeOffHeight;
	M_AircraftBombComponent->UpdateGroundTargetLocation(MovingBombTargetLocation);
}
