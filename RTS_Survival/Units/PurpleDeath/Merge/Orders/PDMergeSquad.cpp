#include "RTS_Survival/Units/SquadController.h"

#include "Components/CapsuleComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/USquadHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

bool ASquadController::CanRetirePDMergeMember(const ASquadUnit& Member) const
{
	// The engine's IsUnitAlive getter is non-const even though it only reads bIsDying.
	const UHealthComponent* Health = Member.GetHealthComponent();
	return IsValid(GetWorld()) && Member.GetWorld() == GetWorld() && Member.HasAuthority()
		&& IsValid(&Member) && not Member.IsActorBeingDestroyed() && const_cast<ASquadUnit&>(Member).IsUnitAlive()
		&& IsValid(Health) && Health->GetCurrentHealth() > 0.f && not Member.GetIsHostDrivenPuppet()
		&& Member.M_SquadController == this && M_TSquadUnits.Contains(&Member)
		&& not Member.GetIsInParachuteDrop() && Member.GetAttachParentActor() == nullptr
		&& (not IsValid(CargoSquad) || not CargoSquad->GetIsInsideCargo())
		&& IsValid(SquadReinforcement) && SquadReinforcement->HasExpectedPDMergeMember(Member.GetClass());
}

void ASquadController::RetirePDMergeMember(ASquadUnit& Member)
{
	if (not ensure(CanRetirePDMergeMember(Member)))
	{
		return;
	}
	const USelectionComponent* Selection = Member.GetSelectionComponent();
	const bool bWasSelected = IsValid(Selection) && Selection->GetIsSelected();
	SquadReinforcement->ClosePDMergeMemberPlace(Member.GetClass());
	M_TSquadUnits.RemoveSingle(&Member);
	M_UnitsCompletedCommand = FMath::Min(M_UnitsCompletedCommand, M_TSquadUnits.Num());
	M_SquadUnitPaths.Remove(&Member);
	Member.M_SquadController = nullptr;

	const TWeakObjectPtr<ASquadController> WeakSquad(this);
	const TWeakObjectPtr<ASquadUnit> WeakMember(&Member);
	if (not M_TSquadUnits.IsEmpty() && IsValid(SquadHealthComponent))
	{
		const TWeakObjectPtr<USquadHealthComponent> WeakHealth(SquadHealthComponent);
		const float RemainingMax = SquadHealthComponent->GetFullSquadMaxHealth() - Member.GetHealthComponent()->GetMaxHealth();
		SquadHealthComponent->UnregisterUnit(Member.HealthComponent);
		const ASquadController* LiveSquad = WeakSquad.Get();
		USquadHealthComponent* Health = WeakHealth.Get();
		if (IsValid(LiveSquad) && not LiveSquad->IsActorBeingDestroyed() && IsValid(Health) && RemainingMax > 0.f)
		{
			Health->InitializeFullSquadMax(RemainingMax);
		}
	}
	if (ASquadUnit* Retiring = WeakMember.Get(); IsValid(Retiring) && not Retiring->IsActorBeingDestroyed())
	{
		Retiring->RetireForPDMerge();
	}
	ASquadController* Squad = WeakSquad.Get();
	if (not IsValid(Squad) || Squad->IsActorBeingDestroyed())
	{
		return;
	}
	if (not Squad->M_TSquadUnits.IsEmpty())
	{
		Squad->UpdateReinforcementAvailability();
		return;
	}
	// BeforeRetire recorded the panel hand-off before selection changed.
	if (bWasSelected && IsValid(Squad->PlayerController))
	{
		Squad->PlayerController->RemoveSquadFromSelectionAndUpdateUI(Squad);
	}
	Squad = WeakSquad.Get();
	if (not IsValid(Squad) || Squad->IsActorBeingDestroyed())
	{
		return;
	}
	// A vanished pack has no command to complete.
	Squad->SetUnitToIdle();
	Squad = WeakSquad.Get();
	if (IsValid(Squad) && not Squad->IsActorBeingDestroyed())
	{
		Squad->Destroy();
	}
}

void ASquadUnit::HoldPDMergePosition()
{
	if (M_ActiveCommand == EAbilityID::IdPDMerge)
	{
		if (GetIsPathFollowingActive())
		{
			StopMovementAndClearPath();
		}
		return;
	}
	CancelAutomaticCoverForCommandMovement(TEXT("Merge"));
	ClearPlayerPlannedPosition();
	StopMovementAndClearPath();
	M_ActiveCommand = EAbilityID::IdPDMerge;
	M_TargetActor = nullptr;
	M_CombatAbilityBeforeRangeClosing = EAbilityID::IdNoAbility;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	if (IsValid(M_InfantryWeapon))
	{
		M_InfantryWeapon->SetCoverFireBlocked(M_InfantryWeapon, true);
		M_InfantryWeapon->DisableWeaponSearch();
	}
}

bool ASquadUnit::MoveForPDMerge(const FVector& Goal)
{
	if (M_ActiveCommand != EAbilityID::IdPDMerge)
	{
		HoldPDMergePosition();
	}
	if (not GetIsValidAISquadUnit())
	{
		return false;
	}
	const UPathFollowingComponent* Following = M_AISquadUnit->GetPathFollowingComponent();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (IsValid(Following) && IsValid(Capsule) && GetIsPathFollowingActive()
		&& FVector::DistSquared2D(Following->GetPathDestination(), Goal)
			<= FMath::Square(Capsule->GetScaledCapsuleRadius()))
	{
		return true;
	}
	FAIMoveRequest Request(Goal);
	Request.SetAllowPartialPath(false);
	Request.SetAcceptanceRadius(0.f);
	Request.SetReachTestIncludesAgentRadius(false);
	Request.SetProjectGoalLocation(false);
	Request.SetNavigationFilter(M_AISquadUnit->GetDefaultNavigationFilterClass());
	// Approach resolves arrival by contact sampling. No movement completion is attached to the squad queue.
	const FPathFollowingRequestResult Result = M_AISquadUnit->MoveTo(Request);
	return Result.Code != EPathFollowingRequestResult::Failed;
}

void ASquadUnit::EndPDMergeMovement()
{
	const bool bHadMergeMovement = M_ActiveCommand == EAbilityID::IdPDMerge;
	if (bHadMergeMovement)
	{
		TerminateMovementCommand();
	}
	if (IsValid(M_InfantryWeapon))
	{
		M_InfantryWeapon->SetCoverFireBlocked(M_InfantryWeapon, false);
		if (bHadMergeMovement)
		{
			M_InfantryWeapon->SetAutoEngageTargets(false);
		}
	}
}

void ASquadUnit::RetireForPDMerge()
{
	// The squad already unlinked us. No teardown here can report a completed move or a lost squad.
	SetCanBeDamaged(false);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
	M_CoverApproachMove.bReplacedMoveCommandWalk = false;
	M_ActiveCommand = EAbilityID::IdIdle;
	M_TargetActor = nullptr;
	M_CombatAbilityBeforeRangeClosing = EAbilityID::IdNoAbility;
	M_RangeClosingRequestID = FAIRequestID::InvalidRequest;
	M_CurrentPath.Reset();

	if (IsValid(SelectionComponent))
	{
		SelectionComponent->SetCanBeSelected(false);
		SelectionComponent->SetShowHostileMarker(false);
		SelectionComponent->HideDecals();
	}
	UnitDies_DestroyInfantryWeapon();
	UnitDies_RemoveFromAIController();
	UnitDies_CleanupComponents();
	Destroy();
}

bool USquadReinforcementComponent::HasExpectedPDMergeMember(const TSubclassOf<ASquadUnit> UnitClass) const
{
	return UnitClass && M_InitialSquadUnitClasses.Contains(UnitClass);
}

void USquadReinforcementComponent::ClosePDMergeMemberPlace(const TSubclassOf<ASquadUnit> UnitClass)
{
	const int32 Closed = M_InitialSquadUnitClasses.RemoveSingle(UnitClass);
	ensure(Closed == 1);
	M_MaxSquadUnits = M_InitialSquadUnitClasses.Num();
}
