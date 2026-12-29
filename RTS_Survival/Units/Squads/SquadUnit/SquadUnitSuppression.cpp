// Copyright (C) Bas Blokzijl - All rights reserved.

// The suppression part of ASquadUnit: a suppressed soldier lies down where he is and neither moves nor fires until
// his squad's suppression ends. UBehSquadSuppressed on the squad drives it; see Docs/Units/Squads/SquadSuppression.md.

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"

#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace SquadUnitSuppressionStatics
{
	// Slower than this a soldier counts as standing still, so his animation can lie him down.
	constexpr float StandingStillSpeedCmPerSecond = 5.0f;
}

void ASquadUnit::BeginSuppression(UObject* Source)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not IsValid(Source) || not IsUnitAlive() || not GetIsHumanSoldier())
	{
		return;
	}
	const bool bIsKnownSource = M_SuppressionSources.ContainsByPredicate(
		[Source](const TWeakObjectPtr<UObject>& SuppressionSource)
		{
			return SuppressionSource.Get() == Source;
		});
	if (bIsKnownSource)
	{
		return;
	}
	const bool bWasSuppressed = GetIsSuppressed();
	M_SuppressionSources.Add(Source);
	// One restriction per source: the weapon fires again only when every suppression and the cover let it.
	if (GetIsValidWeapon())
	{
		M_InfantryWeapon->SetCoverFireBlocked(Source, true);
	}
	if (bWasSuppressed)
	{
		return;
	}
	// Stress sprays and runs for cover, both of which suppression forbids; it ends here and cannot start while he
	// lies down.
	EndStress();
	if (not GetStaysInPlaceWhenSuppressed())
	{
		// He goes down where he stands: a cover point he was walking to or holding is given up.
		ClearCoverState();
	}
	StopSuppressedSoldierInPlace();
	TryLieDownForSuppression();
}

void ASquadUnit::MaintainSuppression()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not GetIsSuppressed() || not IsUnitAlive())
	{
		return;
	}
	const bool bIsMoving = GetVelocity().SizeSquared2D() >
		FMath::Square(SquadUnitSuppressionStatics::StandingStillSpeedCmPerSecond);
	if (bIsMoving || GetIsPathFollowingActive())
	{
		StopSuppressedSoldierInPlace();
	}
	TryLieDownForSuppression();
}

void ASquadUnit::EndSuppression(UObject* Source, const bool bStandUpInPlace)
{
	const int32 RemovedSources = M_SuppressionSources.RemoveAll([Source](const TWeakObjectPtr<UObject>& SuppressionSource)
	{
		return SuppressionSource.Get() == Source;
	});
	// Shock can outlive a bailed-out crew member. The corpse still exists after its weapon was destroyed.
	if (RemovedSources > 0 && (not FRTSStartGate::Matches || IsUnitAlive()) && GetIsValidWeapon())
	{
		M_InfantryWeapon->SetCoverFireBlocked(Source, false);
	}
	if (RemovedSources == 0 || GetIsSuppressed() || not IsUnitAlive())
	{
		return;
	}
	M_SuppressionSources.Reset();
	StandUpFromSuppression(bStandUpInPlace);
}

bool ASquadUnit::GetIsSuppressed() const
{
	for (const TWeakObjectPtr<UObject>& SuppressionSource : M_SuppressionSources)
	{
		if (SuppressionSource.IsValid())
		{
			return true;
		}
	}
	return false;
}

void ASquadUnit::StopSuppressedSoldierInPlace()
{
	// Only a running path is stopped: stopping an idle controller would report a move that is not there.
	if (GetIsPathFollowingActive() && GetIsValidAISquadUnit())
	{
		M_AISquadUnit->StopMovement();
	}
	if (UCharacterMovementComponent* UnitMovement = GetCharacterMovement())
	{
		UnitMovement->StopMovementImmediately();
	}
	// The animation only takes a cover pose while idle; without this it would wait for the squad's next update.
	UpdateAnimationStateFromVelocity();
}

bool ASquadUnit::TryLieDownForSuppression()
{
	// Silent: a soldier without an animation instance (a cinematic or test pawn) has no pose to change.
	if (not IsValid(AnimBp_SquadUnit) || GetStaysInPlaceWhenSuppressed())
	{
		return true;
	}
	const bool bIsLyingDown = AnimBp_SquadUnit->GetIdleAnimationPose() == ESquadIdleAnimationPose::ProneCover &&
		AnimBp_SquadUnit->GetIsCoverAnimationActive();
	if (bIsLyingDown)
	{
		return true;
	}
	if (AnimBp_SquadUnit->GetMovementState() != ESquadMovementAnimState::Idle)
	{
		return false;
	}
	AnimBp_SquadUnit->EnterCover(ESquadIdleAnimationPose::ProneCover);
	return AnimBp_SquadUnit->GetIsCoverAnimationActive();
}

bool ASquadUnit::GetStaysInPlaceWhenSuppressed() const
{
	// A trench already is the lowest he can get, and a crew's pose belongs to its team weapon.
	if (GetIsOperatingEmplacement() || GetIsHoldingTrenchCover())
	{
		return true;
	}
	return IsValid(AnimBp_SquadUnit) && AnimBp_SquadUnit->GetIsTeamWeaponCrewAnimationActive();
}

void ASquadUnit::StandUpFromSuppression(const bool bStandUpInPlace)
{
	// A soldier with a cover point is in that cover's pose, not in the suppression's: his cover keeps it.
	if (not IsValid(AnimBp_SquadUnit) || M_CoverRuntimeState.GetHasAssignment() ||
		AnimBp_SquadUnit->GetIdleAnimationPose() != ESquadIdleAnimationPose::ProneCover)
	{
		return;
	}
	if (bStandUpInPlace && AnimBp_SquadUnit->ExitCover())
	{
		return;
	}
	// Still going down, or an order is about to move him: up at once.
	AnimBp_SquadUnit->CancelCoverAnimation();
}
