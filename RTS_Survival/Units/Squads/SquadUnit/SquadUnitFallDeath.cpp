// Copyright (C) Bas Blokzijl - All rights reserved.

// The floor under a soldier is gone (UClimbableRuinComponent): he falls to his death.

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"

namespace SquadUnitFallDeathStatics
{
	// A nudge: the floor slides away under him, nothing strikes him.
	constexpr float PushFraction = 0.08f;
}

void ASquadUnit::FallToDeath(const FVector& PushDirection, const bool bMayScream)
{
	if (not IsUnitAlive() || not GetIsValidHealthComponent() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// The scream is his death line; a selected soldier still reports the loss over the radio.
	bM_NoDeathVoiceLineOnDeath = bM_NoDeathVoiceLineOnDeath || not GetIsSelected();
	if (bMayScream)
	{
		RunOver_PlayScream();
	}
	M_DeathHit = FSquadUnitDeathHit();
	M_DeathHit.PushDirection = PushDirection.GetSafeNormal2D();
	M_DeathHit.DamageFraction = SquadUnitFallDeathStatics::PushFraction;
	// Health first, so the squad's health bar loses him like any other death.
	HealthComponent->SetCurrentHealth(0.f);
	UnitDies(ERTSDeathType::Kinetic);
	UCharacterMovementComponent* const Movement = GetCharacterMovement();
	if (bM_HasCompletedDeathMontage || not IsValid(Movement))
	{
		return;
	}
	// No ragdoll for him (switched off, or too many bodies at once): his body plays its death montage while it drops, so
	// that it does not lie in the air.
	Movement->bRunPhysicsWithNoController = true;
	Movement->SetComponentTickEnabled(true);
	Movement->SetMovementMode(MOVE_Falling);
}
