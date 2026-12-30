// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/SquadController.h"

#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponBarrageLog.h"
#include "RTS_Survival/Units/Squads/SquadReplacement.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/Grapple/GrappleComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "BrainComponent.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourSquadRetreat/SquadRetreatBehaviour.h"
#include "RTS_Survival/CaptureMechanic/CaptureMechanicHelpers.h"
#include "RTS_Survival/CaptureMechanic/CaptureInterface/CaptureInterface.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/PickupItems/Items/WeaponPickUp/WeaponPickup.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/SquadTargetAcquisition/SquadTargetAcquisition.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "Components/WidgetComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/FRTS_VeterancyCamo.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairComponent.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairHelpers/RepairHelpers.h"
#include "RTS_Survival/RTSComponents/MedicComponent/HealAbilityTypes.h"
#include "RTS_Survival/RTSComponents/MedicComponent/MedicComponent.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionAbilityComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Scavenging/ScavengerComponent/ScavengerComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "RTS_Survival/Units/Squads/Reinforcement/ReinforcementPoint.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/USquadHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/SquadWeaponIcons/SquadWeaponIcons.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/SquadWeaponIcons/SquadWeaponIconSettings/SquadWeaponIconSettings.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/FlashbangComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnitHpComp/SquadUnitHealthComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace SquadControllerSpawnStatics
{
	// A spawn grid point lies on the navmesh and a unit's location is its capsule centre: lift it by its half height
	// plus this margin so it stands on the ground instead of dropping onto it.
	constexpr float SpawnLiftMarginCm = 10.f;
}

namespace SquadControllerParachuteStatics
{
	// Reach of the trace that finds the ground under a unit hidden in the air.
	constexpr float GroundTraceHalfHeight = 200000.0f;

	/**
	 * @brief A hidden unit has no collision, so a unit that is still falling when it is hidden (the spawner places
	 * soldiers a little above the ground) never lands: it sinks through the world while it waits for its jump. Crewmen
	 * of a team weapon stay hidden at their post and their parachute proxy lands where they are, so they would come
	 * down under the map. Puts a falling unit on the landscape below it and lets it walk.
	 */
	void PutFallingUnitOnGround(ASquadUnit* SquadUnit)
	{
		UCharacterMovementComponent* CharacterMovement = SquadUnit->GetCharacterMovement();
		const UWorld* World = SquadUnit->GetWorld();
		if (not IsValid(CharacterMovement) || not CharacterMovement->IsFalling() || not IsValid(World))
		{
			return;
		}
		const FVector Location = SquadUnit->GetActorLocation();
		const FVector TraceStart(Location.X, Location.Y, Location.Z + GroundTraceHalfHeight);
		const FVector TraceEnd(Location.X, Location.Y, Location.Z - GroundTraceHalfHeight);
		FHitResult LandscapeHit;
		if (not World->LineTraceSingleByChannel(LandscapeHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE))
		{
			return;
		}
		const UCapsuleComponent* Capsule = SquadUnit->GetCapsuleComponent();
		const float HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 0.0f;
		CharacterMovement->StopMovementImmediately();
		SquadUnit->SetActorLocation(LandscapeHit.ImpactPoint + FVector(0.0f, 0.0f, HalfHeight), false, nullptr,
		                            ETeleportType::TeleportPhysics);
		CharacterMovement->SetMovementMode(MOVE_Walking);
	}
}

namespace SquadControllerRemanStatics
{
	void ReassignSquadUnitsToController(const TArray<ASquadUnit*>& SquadUnits, ASquadController* SquadController)
	{
		if (not IsValid(SquadController))
		{
			return;
		}

		for (ASquadUnit* SquadUnit : SquadUnits)
		{
			if (not IsValid(SquadUnit))
			{
				continue;
			}

			SquadUnit->SetSquadController(SquadController);
		}
	}
}

FSquadStartGameAction::FSquadStartGameAction()
{
}

void FSquadStartGameAction::InitStartGameAction(const EAbilityID InAbilityID, AActor* InTargetActor,
                                                const FVector& InTargetLocation, ASquadController* InMySquad)
{
	if (not IsValid(InMySquad))
	{
		return;
	}
	StartGameAction = InAbilityID;
	TargetLocation = InTargetLocation;
	TargetActor = InTargetActor;
	M_MySquad = InMySquad;
	if (UWorld* World = M_MySquad->GetWorld())
	{
		FTimerDelegate TimerDel;
		// This struct is a member of the squad: the timer must stop with the squad.
		TimerDel.BindWeakLambda(InMySquad, [this]()
		{
			TimerIteration();
		});
		World->GetTimerManager().SetTimer(ActionTimer, TimerDel, 1.33f, true);
	}
}

void FSquadStartGameAction::OnUnitDies(UWorld* World)
{
	if (not World)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(ActionTimer);
}

void FSquadStartGameAction::TimerIteration()
{
	if (not GetIsValidSquadController() || not GetIsSquadFullyLoaded())
	{
		return;
	}
	if (not ExecuteStartAbility())
	{
		return;
	}

	if (UWorld* World = M_MySquad->GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActionTimer);
	}
}

bool FSquadStartGameAction::GetIsValidSquadController() const
{
	if (not M_MySquad.IsValid())
	{
		RTSFunctionLibrary::ReportError("SquadController is not valid!"
			"\n At function: FSquadStartGameAction::GetIsValidSquadController");
		return false;
	}
	return true;
}

bool FSquadStartGameAction::GetIsSquadFullyLoaded() const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}
	return M_MySquad->GetIsSquadFullyLoaded();
}

bool FSquadStartGameAction::ExecuteStartAbility() const
{
	switch (StartGameAction)
	{
	case EAbilityID::IdNoAbility:
		break;
	case EAbilityID::IdNoAbility_MoveCloserToTarget:
		break;
	case EAbilityID::IdNoAbility_MoveToEvasionLocation:
		break;
	case EAbilityID::IdIdle:
		break;
	case EAbilityID::IdGeneral_Confirm:
		break;
	case EAbilityID::IdAttack:
		return M_MySquad->AttackActor(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdAttackGround:
		return M_MySquad->AttackGround(TargetLocation, true) == ECommandQueueError::NoError;
	case EAbilityID::IdMove:
		return M_MySquad->MoveToLocation(TargetLocation, true, FRotator::ZeroRotator, false) ==
			ECommandQueueError::NoError;
	case EAbilityID::IdPatrol:
		return M_MySquad->PatrolToLocation(TargetLocation, true) == ECommandQueueError::NoError;
	case EAbilityID::IdMarch:
		return M_MySquad->MarchToLocation(TargetLocation, true) == ECommandQueueError::NoError;
	case EAbilityID::IdStop:
		break;
	case EAbilityID::IdSwitchWeapon:
		return M_MySquad->SwitchWeapons(true) == ECommandQueueError::NoError;
	case EAbilityID::IdSwitchMelee:
		break;
	case EAbilityID::IdProne:
		break;
	case EAbilityID::IdCrouch:
		break;
	case EAbilityID::IdStand:
		break;
	case EAbilityID::IdSwitchSingleBurst:
		break;
	case EAbilityID::IdReverseMove:
		return M_MySquad->MoveToLocation(TargetLocation, true, FRotator::ZeroRotator, false) ==
			ECommandQueueError::NoError;
	case EAbilityID::IdRotateTowards:
		return M_MySquad->RotateTowards(
			UKismetMathLibrary::FindLookAtRotation(M_MySquad->GetActorLocation(), TargetLocation),
			true) == ECommandQueueError::NoError;
	case EAbilityID::IdCreateBuilding:
		break;
	case EAbilityID::IdConvertToVehicle:
		break;
	case EAbilityID::IdHarvestResource:
		break;
	case EAbilityID::IdReturnCargo:
		break;
	case EAbilityID::IdPickupItem:
		break;
	case EAbilityID::IdScavenge:
		return M_MySquad->ScavengeObject(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdDigIn:
		break;
	case EAbilityID::IdBreakCover:
		break;
	case EAbilityID::IdFireRockets:
		break;
	case EAbilityID::IdCancelRocketFire:
		break;
	case EAbilityID::IdRocketsReloading:
		break;
	case EAbilityID::IdRepair:
		return M_MySquad->RepairActor(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdReturnToBase:
		break;
	case EAbilityID::IdAircraftOwnerNotExpanded:
		break;
	case EAbilityID::IdEnterCargo:
		return M_MySquad->EnterCargo(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdExitCargo:
		break;
	case EAbilityID::IdEnableResourceConversion:
		break;
	case EAbilityID::IdDisableResourceConversion:
		break;
	case EAbilityID::IdCapture:
		return M_MySquad->CaptureActor(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdReinforceSquad:
		break;
	case EAbilityID::IdRegisterUnitAsBlackboardIdle:
		return M_MySquad->RegisterAsBlackboardIdle(true) == ECommandQueueError::NoError;
	}
	return true;
}

void FDamageSquadGameStart::ApplyStartDamageToSquad(const TArray<ASquadUnit*>& SquadUnits) const
{
	if (SquadUnits.IsEmpty())
	{
		return;
	}

	if (AmountSquadUnitsInstantKill > 0)
	{
		KillSquadUnits(SquadUnits, AmountSquadUnitsInstantKill);
	}

	if (AmountSquadUnitsPercentageDamage > 0)
	{
		DamageUnitsToPercentage(SquadUnits, AmountSquadUnitsPercentageDamage, AmountSquadUnitsInstantKill);
	}
}

USquadUnitHealthComponent* FDamageSquadGameStart::GetValidSquadUnitHealthComponent(const ASquadUnit* SquadUnit) const
{
	if (not IsValid(SquadUnit))
	{
		return nullptr;
	}

	UHealthComponent* HealthComponent = SquadUnit->GetHealthComponent();
	USquadUnitHealthComponent* SquadUnitHealthComponent = Cast<USquadUnitHealthComponent>(HealthComponent);
	if (not IsValid(SquadUnitHealthComponent))
	{
		const FString UnitName = SquadUnit->GetName();
		RTSFunctionLibrary::ReportError("SquadUnit " + UnitName +
			" does not have a valid USquadUnitHealthComponent."
			"\n At function: FDamageSquadGameStart::GetValidSquadUnitHealthComponent");
		return nullptr;
	}

	return SquadUnitHealthComponent;
}

void FDamageSquadGameStart::KillSquadUnits(const TArray<ASquadUnit*>& SquadUnits, const int32 UnitsToKill) const
{
	int32 RemainingUnitsToKill = UnitsToKill;
	TArray<ASquadUnit*> UnitsToDamage;
	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (RemainingUnitsToKill <= 0)
		{
			break;
		}
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		ASquadController* SquadController = SquadUnit->GetSquadControllerChecked();
		if (not IsValid(SquadController) || not SquadController->GetIsValidSquadHealthComponent())
		{
			continue;
		}

		UnitsToDamage.Add(SquadUnit);
		RemainingUnitsToKill--;
	}
	for (auto EachToDamageUnit : UnitsToDamage)
	{
		if (not IsValid(EachToDamageUnit))
		{
			continue;
		}
		EachToDamageUnit->SetNoDeathVoiceLineOnDeath();
		EachToDamageUnit->TakeFatalDamage();
	}
}

void FDamageSquadGameStart::DamageUnitsToPercentage(const TArray<ASquadUnit*>& SquadUnits,
                                                    const int32 UnitsToDamage, int32 InstantKilledUnits) const
{
	const float ClampedPercentageLifeLeft = FMath::Clamp(PercentageLifeLeft, 0.0f, 1.0f);

	int32 RemainingUnitsToDamage = UnitsToDamage;
	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (InstantKilledUnits > 0)
		{
			InstantKilledUnits--;
			continue;
		}
		if (RemainingUnitsToDamage <= 0)
		{
			return;
		}

		USquadUnitHealthComponent* SquadUnitHealthComponent = GetValidSquadUnitHealthComponent(SquadUnit);
		if (not IsValid(SquadUnitHealthComponent))
		{
			continue;
		}

		const float MaxHealth = SquadUnitHealthComponent->GetMaxHealth();
		const float TargetHealth = MaxHealth * ClampedPercentageLifeLeft;
		const float CurrentHealth = SquadUnitHealthComponent->GetCurrentHealth();
		if (CurrentHealth <= TargetHealth)
		{
			continue;
		}

		ASquadController* SquadController = SquadUnit->GetSquadControllerChecked();
		if (not IsValid(SquadController) || not SquadController->GetIsValidSquadHealthComponent())
		{
			continue;
		}

		SquadUnitHealthComponent->SetCurrentHealth(TargetHealth);
		SquadController->SquadHealthComponent->OnUnitStateChanged(SquadUnitHealthComponent,
		                                                          MaxHealth,
		                                                          TargetHealth,
		                                                          true);
		RemainingUnitsToDamage--;
	}
}

FTargetPickupItemState::FTargetPickupItemState()
	: M_TargetPickupItem(nullptr)
	  , bIsBusyPickingUp(false)
{
}

FTargetScavengeState::FTargetScavengeState()
	: M_TargetScavengeObject(nullptr)
	  , bIsBusyScavenging(false)
{
}

FTargetManAbandonedTeamWeaponState::FTargetManAbandonedTeamWeaponState()
	: M_TargetTeamWeapon(nullptr)
	  , bM_IsBusyManningTeamWeapon(false)
{
}

FRepairState::FRepairState()
	: M_TargetRepairObject(nullptr)
{
}

FCaptureState::FCaptureState()
	: M_TargetCaptureActor(nullptr)
	  , bIsCaptureInProgress(false)
{
}

ASquadController::ASquadController(): PlayerController(nullptr), RTSComponent(nullptr)
{
	using DeveloperSettings::GamePlay::Navigation::SqPathFinding_OffsetDistance;
	using DeveloperSettings::GamePlay::Navigation::SqPathFinding_FinalDestSpread;
	M_SqPath_Offsets = {
		FVector(SqPathFinding_OffsetDistance, 0, 0), FVector(-SqPathFinding_OffsetDistance, 0, 0),
		FVector(0, SqPathFinding_OffsetDistance, 0), FVector(0, -SqPathFinding_OffsetDistance, 0),
		FVector(SqPathFinding_OffsetDistance, SqPathFinding_OffsetDistance, 0),
		FVector(-SqPathFinding_OffsetDistance, -SqPathFinding_OffsetDistance, 0),
	};
	ExperienceComponent = CreateDefaultSubobject<URTSExperienceComp>(TEXT("ExperienceComponent"));

	// NEW: create the cargo squad component so all cargo logic lives outside the controller.
	CargoSquad = CreateDefaultSubobject<UCargoSquad>(TEXT("CargoSquad"));

	SquadReinforcement = CreateDefaultSubobject<USquadReinforcementComponent>(TEXT("SquadReinforcement"));

	M_SquadWeaponSwitch.Init(this);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

ETargetPreference ASquadController::GetSquadTargetPreference()
{
	TArray<ASquadUnit*> SquadUnits = GetSquadUnitsChecked();
	if (SquadUnits.IsEmpty() || not IsValid(SquadUnits[0]) || not IsValid(SquadUnits[0]->GetInfantryWeapon()))
	{
		return ETargetPreference::None;
	}
	return SquadUnits[0]->GetInfantryWeapon()->GetTargetPreference();
	
}

void ASquadController::SetTargetPreference(const ETargetPreference TargetPreference)
{
	EnsureSquadUnitsValid();
	for (auto EachSquad : M_TSquadUnits)
	{
		EachSquad->GetInfantryWeapon()->SetTargetPreference(TargetPreference);
	}
}

void ASquadController::SetAggroStance(const ERTSAggroBehaviour NewStance) const
{
	if (not GetIsValidTargetAcquisition())
	{
		return ;
	}
	return M_TargetAcquisition->SetEngagementStance(NewStance);
}

ERTSAggroBehaviour ASquadController::GetEngagementStance() const
{
	if (not GetIsValidTargetAcquisition())
	{
		return ERTSAggroBehaviour::Stance_None;
	}
	return M_TargetAcquisition->GetEngagementStance();
}

bool ASquadController::GetIsSquadUnit()
{
	return true;
}

void ASquadController::UnstuckSquadMoveUp(const float ZOffset)
{
	EnsureSquadUnitsValid();
	for (auto EachSquadUnit : M_TSquadUnits)
	{
		FVector TeleportLocation = EachSquadUnit->GetActorLocation() + FVector(0, 0, ZOffset);
		EachSquadUnit->SetActorLocation(TeleportLocation, false, nullptr, ETeleportType::ResetPhysics);
	}
}

TArray<UWeaponState*> ASquadController::GetWeaponsOfSquad()
{
	TArray<UWeaponState*> Weapons;
	for (const auto EachSquadUnit : GetSquadUnitsChecked())
	{
		if (auto EachWeaponState = EachSquadUnit->GetWeaponState())
		{
			Weapons.Add(EachWeaponState);
		}
	}
	return Weapons;
}

void ASquadController::ApplyTechMaxHealthMultiplier(const float HealthMultiplier)
{
	if (HealthMultiplier <= 0.f)
	{
		RTSFunctionLibrary::ReportError("ApplyTechMaxHealthMultiplier needs a positive multiplier on " + GetName());
		return;
	}
	M_TechMaxHealthMultiplier *= HealthMultiplier;
	for (ASquadUnit* EachSquadUnit : GetSquadUnitsChecked())
	{
		if (not IsValid(EachSquadUnit->HealthComponent))
		{
			continue;
		}
		// Keeps each soldier's health percentage; the squad health bar receives the change from the soldier.
		EachSquadUnit->HealthComponent->SetMaxHealth(EachSquadUnit->HealthComponent->GetMaxHealth() * HealthMultiplier);
	}
}

void ASquadController::ApplyExperienceStatMultipliers(const float HealthMultiplier, const float WalkSpeedMultiplier,
                                                      const float VisionMultiplier)
{
	if (HealthMultiplier <= 0.f || WalkSpeedMultiplier <= 0.f || VisionMultiplier <= 0.f)
	{
		RTSFunctionLibrary::ReportError("ApplyExperienceStatMultipliers needs positive multipliers on " + GetName());
		return;
	}
	ApplyExperienceHealthMultiplierToSoldiers(HealthMultiplier);
	ApplyExperienceWalkSpeedMultiplierToSoldiers(WalkSpeedMultiplier);
	ApplyExperienceVisionMultiplier(VisionMultiplier);
}

void ASquadController::ApplyExperienceHealthMultiplierToSoldiers(const float HealthMultiplier)
{
	if (FMath::IsNearlyEqual(HealthMultiplier, 1.f))
	{
		return;
	}
	M_ExperienceMaxHealthMultiplier *= HealthMultiplier;
	for (ASquadUnit* EachSquadUnit : GetSquadUnitsChecked())
	{
		if (not IsValid(EachSquadUnit->HealthComponent))
		{
			continue;
		}
		// Keeps each soldier's health percentage; the squad health bar receives the change from the soldier.
		EachSquadUnit->HealthComponent->SetMaxHealth(EachSquadUnit->HealthComponent->GetMaxHealth() * HealthMultiplier);
	}
}

void ASquadController::ApplyExperienceWalkSpeedMultiplierToSoldiers(const float WalkSpeedMultiplier)
{
	if (FMath::IsNearlyEqual(WalkSpeedMultiplier, 1.f))
	{
		return;
	}
	M_ExperienceWalkSpeedMultiplier *= WalkSpeedMultiplier;
	for (ASquadUnit* EachSquadUnit : GetSquadUnitsChecked())
	{
		// Through the soldier, so a march or stress that is on him right now still finds its own speed to undo.
		EachSquadUnit->ScaleBaseWalkSpeed(WalkSpeedMultiplier);
	}
}

void ASquadController::ApplyExperienceVisionMultiplier(const float VisionMultiplier)
{
	if (FMath::IsNearlyEqual(VisionMultiplier, 1.f))
	{
		return;
	}
	M_ExperienceVisionMultiplier *= VisionMultiplier;
	M_SquadVisionRange *= VisionMultiplier;
	for (ASquadUnit* EachSquadUnit : GetSquadUnitsChecked())
	{
		// Every soldier has its own vision bubble; resize it instead of creating a new fow component.
		EachSquadUnit->SetFowVisionRadius(M_SquadVisionRange);
	}
	if (IsValid(M_FowComponent))
	{
		M_FowComponent->SetVisionRadius(M_SquadVisionRange);
	}
}

bool ASquadController::GetIsUnitInCombat() const
{
	if (not GetIsValidRTSComponent())
	{
		return false;
	}
	return RTSComponent->GetIsUnitInCombat();
}

UBehaviourComp* ASquadController::GetBehaviourComponentOfSquad() const
{
	return BehaviourComponent;
}

int32 ASquadController::GetCurrentAliveSquadUnitCountPure() const
{
	int32 AliveSquadUnitCount = 0;

	for (const ASquadUnit* const EachSquadUnit : M_TSquadUnits)
	{
		if (not IsValid(EachSquadUnit))
		{
			continue;
		}

		AliveSquadUnitCount++;
	}

	return AliveSquadUnitCount;
}

int32 ASquadController::GetSquadUnitAmount()
{
	EnsureSquadUnitsValid();
	return M_TSquadUnits.Num();
}

void ASquadController::SetSquadSpawnLocation(const FVector& SpawnLocation)
{
	M_SquadSpawnLocation.bIsSetByTrainer = true;
	M_SquadSpawnLocation.SpawnLocation = SpawnLocation;
}

void ASquadController::RequestSquadMoveForAbility(const FVector& MoveToLocation, const EAbilityID AbilityID)
{
	GeneralMoveToForAbility(MoveToLocation, AbilityID);
}

FVector ASquadController::GetPredictedAbilityMoveDestination(const FVector& SquadPathEnd, const int32 UnitOrder) const
{
	// Same projection radius as GeneratePaths_Assign uses for the offset path points.
	constexpr float DestinationProjectionRadius = 200.f;
	const int32 OffsetCount = M_SqPath_Offsets.Num();
	if (UnitOrder <= 0 || OffsetCount <= 0)
	{
		return SquadPathEnd;
	}
	const FVector UnitOffset = M_SqPath_Offsets[UnitOrder % OffsetCount];
	return ProjectLocationOnNavMesh(SquadPathEnd + GetFinalPathPointOffset(UnitOffset), DestinationProjectionRadius,
	                                false);
}

bool ASquadController::TryGetAbilityMovePathPoints(const FVector& MoveToLocation, TArray<FVector>& OutPathPoints)
{
	OutPathPoints.Reset();
	FNavPathSharedPtr SquadPath;
	if (GenerateBaseSquadPath(MoveToLocation, SquadPath) != ESquadPathFindingError::NoError || not SquadPath.IsValid())
	{
		return false;
	}
	for (const FNavPathPoint& PathPoint : SquadPath->GetPathPoints())
	{
		OutPathPoints.Add(PathPoint.Location);
	}
	return not OutPathPoints.IsEmpty();
}

bool ASquadController::GetIsSquadFullyLoaded() const
{
	return M_SquadLoadingStatus.bM_HasFinishedLoading;
}

bool ASquadController::GetIsSquadFullyLoadedAndInitialized() const
{
	return M_SquadLoadingStatus.bM_HasFinishedLoading && M_SquadLoadingStatus.bM_HasInitializedData;
}

void ASquadController::PlaySquadUnitLostVoiceLine()
{
	if (not GetIsValidPlayerController())
	{
		return;
	}
	PlayerController->PlayVoiceLine(this, ERTSVoiceLine::SquadUnitLost, true, false);
}

void ASquadController::OnSquadUnitKilledActor(AActor* KilledActor) const
{
	IExpOnKilledActor(KilledActor);
}

void ASquadController::SetSquadSelected(const bool bIsSelected)
{
	EnsureSquadUnitsValid();
	for (const auto EachSquadUnit : M_TSquadUnits)
	{
		USelectionComponent* SelectionComponent = EachSquadUnit->GetSelectionComponent();
		if (not IsValid(SelectionComponent))
		{
			const FString UnitName = EachSquadUnit ? EachSquadUnit->GetName() : "nullptr";
			RTSFunctionLibrary::ReportError("SquadUnit : " + UnitName + " does not have a valid SelectionComponent!"
				"\n At function: ASquadController::SetSquadSelected"
				"\n Squad: " + GetName() + "\n"
				" This will not be selected or deselected, skipping.");
			continue;
		}
		if (bIsSelected)
		{
			SelectionComponent->SetUnitSelected();
		}
		else
		{
			SelectionComponent->SetUnitDeselected();
		}
	}
}

void ASquadController::OnSquadUnitInCombat()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	RTSComponent->SetUnitInCombat(true);
	// One soldier in a fight stops the whole patrol or march; idle squads engage on their own.
	const EAbilityID ActiveCommand = GetActiveCommandID();
	if (ActiveCommand == EAbilityID::IdPatrol || ActiveCommand == EAbilityID::IdMarch)
	{
		StopCommand();
	}
}

int32 ASquadController::GetSquadUnitIndex(const ASquadUnit* SquadUnit)
{
	EnsureSquadUnitsValid();
	return M_TSquadUnits.IndexOfByKey(SquadUnit);
}

bool ASquadController::GetIsValidSquadHealthComponent() const
{
	if (not IsValid(SquadHealthComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "SquadHealthComponent",
		                                             "ASquadController::GetIsValidSquadHealthComponent");
		return false;
	}
	return true;
}

float ASquadController::GetSquadRange()
{
	float HighestRange = 0.f;
	for (const UWeaponState* WeaponState : GetWeaponsOfSquad())
	{
		if (IsValid(WeaponState))
		{
			HighestRange = FMath::Max(HighestRange, WeaponState->GetWeaponRangeBehaviourAdjusted());
		}
	}
	return HighestRange;
}

bool ASquadController::GetIsValidTargetAcquisition() const
{
	if (IsValid(M_TargetAcquisition))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_TargetAcquisition", "ASquadController::GetIsValidTargetAcquisition", this);
	return false;
}

TArray<ASquadUnit*> ASquadController::GetSquadUnitsChecked()
{
	// Create a copy of the current units array
	TArray<ASquadUnit*> CurrentSquadUnits = M_TSquadUnits;

	TArray<ASquadUnit*> ValidSquadUnits;
	for (ASquadUnit* SquadUnit : CurrentSquadUnits)
	{
		if (IsValid(SquadUnit))
		{
			ValidSquadUnits.Add(SquadUnit);
			continue;
		}
		RTSFunctionLibrary::ReportError("Squad unit in array of SquadController is not valid!"
			"\n At function: ASquadController::GetSquadUnitsChecked"
			"\n Squad: " + GetName());
	}
	M_TSquadUnits = ValidSquadUnits;
	return M_TSquadUnits;
}

bool ASquadController::GetIsScavenger()
{
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit) && SquadUnit->GetHasValidScavengerComp())
		{
			return true;
		}
	}
	return false;
}

float ASquadController::GetScavengeRewardMultiplier() const
{
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}

		const UScavengerComponent* ScavengerComponent = SquadUnit->GetScavengerComponent();
		if (IsValid(ScavengerComponent))
		{
			return ScavengerComponent->GetScavengeRewardMultiplier();
		}
	}
	return 1.f;
}

bool ASquadController::GetIsRepairUnit()
{
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit) && SquadUnit->GetHasValidRepairComp())
		{
			return true;
		}
	}
	return false;
}

float ASquadController::GetUnitRepairRadius()
{
	RTSFunctionLibrary::ReportError("Calling Get Unit repair radius on a squad controller!");
	return 100.f;
}

void ASquadController::HandleWeaponSwitchOnUnitDeath(ASquadUnit* UnitThatDied)
{
	M_SquadWeaponSwitch.HandleWeaponSwitchOnUnitDeath(UnitThatDied);
}

void ASquadController::UnitInSquadDied(ASquadUnit* UnitDied, const bool bUnitSelected,
                                       const ERTSDeathType DeathType)
{
	M_TSquadUnits.Remove(UnitDied);
	UnitInSquadDied_HandleGrenadeComp(UnitDied);
	// Adjust the completed command count if necessary.
	if (M_UnitsCompletedCommand > M_TSquadUnits.Num())
	{
		M_UnitsCompletedCommand = M_TSquadUnits.Num();
	}
	const bool bHadCargoSquadInside = IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
	if (bHadCargoSquadInside)
	{
		CargoSquad->OnUnitDiedWhileInside(UnitDied);
	}
	UpdateReinforcementAvailability();
	// If there are still units left, no squad-wide cleanup is needed.
	if (M_TSquadUnits.Num() > 0)
	{
		return;
	}
	// At this point the squad is empty; if we were inside cargo, free that state.
	if (bHadCargoSquadInside)
	{
		CargoSquad->OnSquadCompletelyDiedInside();
	}
	if (IsValid(PlayerController))
	{
		if (bUnitSelected)
		{
			PlayerController->RemoveSquadFromSelectionAndUpdateUI(this);
		}
		const bool bShouldPlayAnnouncer = DeathType != ERTSDeathType::Scavenging
			&& not bM_IsLossUnannounced
			&& GetIsValidRTSComponent()
			&& RTSNoticeRouting::RouteUnitAnnouncer(*this, EAnnouncerVoiceLineType::LostSquad);
		if (bShouldPlayAnnouncer)
		{
			PlayerController->PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::LostSquad, true, false);
		}
	}
	// Re-enable the scavengeable object so other squads can scavenge it.
	// This is not valid if the squad completely scavenged the object; expected, no error report.
	if (IsValid(M_TargetScavengeState.M_TargetScavengeObject))
	{
		M_TargetScavengeState.M_TargetScavengeObject->PauseScavenging(this);
	}
	SetUnitToIdle();
	Destroy();
}

void ASquadController::OnSquadUnitDiedBeforeCompletingCommand(const EAbilityID UnfinishedAbilityID)
{
	// An empty squad already went idle and destroys itself in UnitInSquadDied.
	if (UnfinishedAbilityID == EAbilityID::IdIdle || M_TSquadUnits.IsEmpty())
	{
		return;
	}
	TGuardValue<bool> ReportingDeadUnitCommand(bM_IsReportingDeadUnitCommand, true);
	OnSquadUnitCommandComplete(UnfinishedAbilityID);
}

void ASquadController::OnSquadUnitCommandComplete(const EAbilityID CompletedAbilityID)
{
	// Arrival and stale squad movement reports cannot advance a Merge execution.
	if (CompletedAbilityID == EAbilityID::IdPDMerge
		|| (M_UnitCommandData && M_UnitCommandData->GetCurrentActiveCommand() == EAbilityID::IdPDMerge))
	{
		return;
	}
	// The dead unit already left M_TSquadUnits: counting it as well would end the command one arrival early.
	if (not bM_IsReportingDeadUnitCommand)
	{
		M_UnitsCompletedCommand++;
	}
	if (CompletedAbilityID == EAbilityID::IdPickupItem)
	{
		// Check if the overlap failed, if so we need to force a pickup.
		CheckCloseEnoughToItemPickupAnyway();
	}
	if (CompletedAbilityID == EAbilityID::IdManAbandonedTeamWeapon)
	{
		CheckCloseEnoughToManAbandonedTeamWeaponAnyway();
	}
	// Special hand-off: when the EnterCargo move finishes for all units,
	// we don't finish the command yet; let CargoSquad finalize (seat assignment & attach).
	if (CompletedAbilityID == EAbilityID::IdEnterCargo && IsValid(CargoSquad))
	{
		if (M_UnitsCompletedCommand >= M_TSquadUnits.Num())
		{
			CargoSquad->OnEnterCargo_MoveToEntranceCompleted();
			M_UnitsCompletedCommand = 0;
		}
		return;
	}
	if (CompletedAbilityID == EAbilityID::IdRetreat)
	{
		if (M_UnitsCompletedCommand >= M_TSquadUnits.Num())
		{
			HandleRetreatCommandCleanup();
			DoneExecutingCommand(EAbilityID::IdRetreat);
			M_UnitsCompletedCommand = 0;
		}
		return;
	}

	// If all units have completed the command.
	if (M_UnitsCompletedCommand >= M_TSquadUnits.Num())
	{
		// All units have completed, call DoneExecutingCommand.
		FTeamWeaponBarrageLog::Ends(this, GetCurrentActiveCommand(), TEXT("every soldier reported his own order done"));
		DoneExecutingCommand(CompletedAbilityID);
		M_UnitsCompletedCommand = 0;
	}
}

bool ASquadController::CanSquadPickupWeapon()
{
	for (const auto EachSquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(EachSquadUnit))
		{
			continue;
		}
		bool bSquadUnitHasValidSecondaryWpComponent = false;
		if (!EachSquadUnit->GetHasSecondaryWeapon(bSquadUnitHasValidSecondaryWpComponent))
		{
			if (bSquadUnitHasValidSecondaryWpComponent)
			{
				return true;
			}
		}
	}
	return false;
}

bool ASquadController::HasSquadSecondaryWeapons()
{
	for (const auto EachSquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(EachSquadUnit))
		{
			bool bValid = false;
			if (EachSquadUnit->GetHasSecondaryWeapon(bValid))
			{
				return true;
			}
		}
	}
	return false;
}

FVector ASquadController::GetSquadLocation()
{
	EnsureSquadUnitsValid();
	const int32 N = M_TSquadUnits.Num();
	if (N <= 0)
	{
		return GetActorLocation();
	}
	FVector Sum = FVector::ZeroVector;
	for (ASquadUnit* U : M_TSquadUnits)
	{
		if (IsValid(U)) { Sum += U->GetActorLocation(); }
	}
	return Sum / static_cast<float>(N);
}

void ASquadController::OnRTSUnitSpawned(const bool bSetDisabled, const float TimeNotSelectable, const FVector MoveTo)
{
	if (bSetDisabled)
	{
		// Soldiers whose classes are still loading are held too when they spawn (OnSquadUnitClassLoaded).
		bM_IsHeldHiddenForTraining = true;
		for (auto eachSqUnit : M_TSquadUnits)
		{
			if (GetIsValidSquadUnit(eachSqUnit))
			{
				eachSqUnit->HoldHiddenForTraining();
			}
		}
		return;
	}
	bM_IsHeldHiddenForTraining = false;
	// center grid generation around squad controller location.
	StartGeneratingSpawnLocations(GetSpawnLocationForSquad());
	for (auto eachSqUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(eachSqUnit))
		{
			// Uses the grid points and attempts to project them to obtain valid points.
			// (This used to add "(0, 0, 150)": the comma operator made that +150 on X, Y and Z, so every soldier
			// jumped 2.1 m diagonally and dropped 60 cm when it was placed.)
			const UCapsuleComponent* const Capsule = eachSqUnit->GetCapsuleComponent();
			const float LiftCm = (IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 90.f)
				+ SquadControllerSpawnStatics::SpawnLiftMarginCm;
			const FVector SpawnLocation = FindIdealSpawnLocation() + FVector(0.f, 0.f, LiftCm);

			eachSqUnit->OnSquadSpawned(bSetDisabled, TimeNotSelectable, SpawnLocation);
		}
	}

	if (UWorld* World = GetWorld())
	{
		FTimerDelegate Del;
		Del.BindWeakLambda(this, [WeakSquadController = TWeakObjectPtr<ASquadController>(this), MoveTo]()
		{
			if (not WeakSquadController.IsValid())
			{
				return;
			}
			if (not WeakSquadController->GetIsUnitIdle())
			{
				// Squad not IDLE!! makes use of command queue at spawn; do not override with standard movement command.
				return;
			}

			ASquadController* StrongSquadController = WeakSquadController.Get();
			// A rally point on a target (resource, item, capture point, ...) replaces the plain spawn move.
			TFunction<bool(ASquadController&)> RallyOrder = MoveTemp(StrongSquadController->M_SpawnRallyOrder);
			StrongSquadController->M_SpawnRallyOrder = nullptr;
			if (RallyOrder && RallyOrder(*StrongSquadController))
			{
				return;
			}
			StrongSquadController->SetIsSpawning(true);
			const FVector MoveToProjected = StrongSquadController->ProjectLocationOnNavMesh(MoveTo, 200.0f, true);
			const FRotator FinalRotation = UKismetMathLibrary::FindLookAtRotation(
				StrongSquadController->GetActorLocation(), MoveToProjected);
			StrongSquadController->MoveToLocation(MoveTo, true, FinalRotation);
		});
		World->GetTimerManager().SetTimer(M_SpawningTimer, Del, 0.5, false);
	}
}

void ASquadController::HoldSquadHiddenForTraining()
{
	bM_IsHeldHiddenForTraining = true;
}

void ASquadController::KeepFirstSquadUnitClasses(const int32 Count)
{
	const int32 KeptCount = FMath::Clamp(Count, 1, FMath::Max(1, SquadUnitClasses.Num()));
	if (SquadUnitClasses.Num() > KeptCount)
	{
		SquadUnitClasses.SetNum(KeptCount);
	}
}

void ASquadController::SetSpawnRallyOrder(TFunction<bool(ASquadController&)> RallyOrder)
{
	M_SpawnRallyOrder = MoveTemp(RallyOrder);
}

void ASquadController::BeginParachuteDrop()
{
	bM_IsInParachuteDrop = true;
	if (UWorld* World = GetWorld())
	{
		// The async spawner's delayed move to the spawn location must not run while the squad is in the air.
		World->GetTimerManager().ClearTimer(M_SpawningTimer);
	}
	bM_AcceptsOrdersDuringParachuteDrop = false;
	SetCommandQueueEnabled(false);
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		ParachuteDrop_HideUnit(SquadUnit);
	}
}

void ASquadController::OnParatrooperLanded(ASquadUnit* LandedUnit)
{
	if (not bM_IsInParachuteDrop || not GetIsValidSquadUnit(LandedUnit))
	{
		return;
	}
	if (not bM_AcceptsOrdersDuringParachuteDrop)
	{
		bM_AcceptsOrdersDuringParachuteDrop = true;
		SetCommandQueueEnabled(true);
	}
	LandedUnit->EndParachuteDrop();
}

void ASquadController::EndParachuteDrop()
{
	if (not bM_IsInParachuteDrop)
	{
		return;
	}
	bM_IsInParachuteDrop = false;
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->EndParachuteDrop();
		}
	}
	if (not bM_AcceptsOrdersDuringParachuteDrop)
	{
		SetCommandQueueEnabled(true);
		return;
	}
	bM_AcceptsOrdersDuringParachuteDrop = false;
	// Enabling the queue again would throw away the order the squad is carrying out.
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		CommandData->StartCommandDelayedByOwner();
	}
}

bool ASquadController::GetMustDelayCommand(const EAbilityID Ability) const
{
	// Only a move can be split per soldier; an attack or a capture needs the whole squad on the ground.
	return bM_IsInParachuteDrop && Ability != EAbilityID::IdMove;
}

void ASquadController::ParachuteDrop_HideUnit(ASquadUnit* SquadUnit) const
{
	if (not IsValid(SquadUnit))
	{
		return;
	}
	SquadUnit->BeginParachuteDrop();
	SquadUnit->CancelPendingSpawnPlacement();
	SquadUnit->OnSquadSpawned(true, 0.f, SquadUnit->GetActorLocation());
	SquadControllerParachuteStatics::PutFallingUnitOnGround(SquadUnit);
	if (AInfantryWeaponMaster* InfantryWeapon = SquadUnit->GetInfantryWeapon())
	{
		InfantryWeapon->DisableWeaponSearch(true, true);
	}
}

void ASquadController::OnSquadUnitOutOfRange(
	const FVector& TargetLocation,
	const EAbilityID CombatAbility)
{
	// If one unit is out of range, ensure we're allowed to move (exit cargo if needed) and move everyone closer.
	if (IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo())
	{
		return;
	}
	const UCommandData* const CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData) || CommandData->GetCurrentlyActiveCommandType() != CombatAbility)
	{
		return;
	}
	if (CombatAbility != EAbilityID::IdAttack && CombatAbility != EAbilityID::IdAttackGround)
	{
		return;
	}

	if (not GetMayStartRangeClosing(TargetLocation))
	{
		return;
	}

	FVector ProjectedLocation = ProjectLocationOnNavMesh(TargetLocation, 500, true);
	GeneralMoveToForAbility(ProjectedLocation, EAbilityID::IdNoAbility_MoveCloserToTarget);
	RecordRangeClosingAttempt();
	if constexpr (DeveloperSettings::Debugging::GSquadUnit_Weapons_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("SQUAD out of range; move closer", FColor::Red);
	}
}

namespace SquadRangeClosingStatics
{
	// A target that moved this far, or a squad that got this much closer, is a new situation: no waiting.
	constexpr float TargetMovedDistanceAfterWalk = 300.0f;
	constexpr float TargetMovedDistanceAfterFailure = 1500.0f;
	constexpr float MinimumProgressDistance = 100.0f;
	constexpr float FirstBackoffSeconds = 0.6f;
	constexpr float MaximumBackoffSeconds = 20.0f;
}

void ASquadController::RecordRangeClosingAttempt()
{
	using namespace SquadRangeClosingStatics;
	bool bSetSomebodyWalking = false;
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		bSetSomebodyWalking = bSetSomebodyWalking || (IsValid(SquadUnit) &&
			SquadUnit->GetActiveCommand() == EAbilityID::IdNoAbility_MoveCloserToTarget);
	}
	M_RangeClosingGuard.bLastAttemptSetNobodyWalking = not bSetSomebodyWalking;
	const UWorld* World = GetWorld();
	if (bSetSomebodyWalking || not IsValid(World))
	{
		return;
	}
	// No path for anybody: the wait doubles whatever the target does in the meantime.
	M_RangeClosingGuard.BackoffSeconds = FMath::Clamp(
		M_RangeClosingGuard.BackoffSeconds * 2.0f,
		FirstBackoffSeconds,
		MaximumBackoffSeconds);
	M_RangeClosingGuard.NextAttemptWorldSeconds = World->GetTimeSeconds() + M_RangeClosingGuard.BackoffSeconds;
}

bool ASquadController::GetMayStartRangeClosing(const FVector& TargetLocation)
{
	using namespace SquadRangeClosingStatics;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return true;
	}
	const float WorldSeconds = World->GetTimeSeconds();
	// After an attempt that set nobody walking the target has to move a good deal further before it is worth
	// searching again early: a few steps do not make a place that cannot be walked to reachable.
	const float TargetMovedDistance = M_RangeClosingGuard.bLastAttemptSetNobodyWalking
		? TargetMovedDistanceAfterFailure
		: TargetMovedDistanceAfterWalk;
	const bool bTargetMoved = FVector::Dist2D(TargetLocation, M_RangeClosingGuard.TargetLocationAtLastAttempt) >
		TargetMovedDistance;
	if (not bTargetMoved && WorldSeconds < M_RangeClosingGuard.NextAttemptWorldSeconds)
	{
		return false;
	}
	FVector SquadLocation = FVector::ZeroVector;
	int32 LivingUnitCount = 0;
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (IsValid(SquadUnit))
		{
			SquadLocation += SquadUnit->GetActorLocation();
			++LivingUnitCount;
		}
	}
	SquadLocation = LivingUnitCount > 0 ? SquadLocation / LivingUnitCount : GetActorLocation();
	const float DistanceToTarget = FVector::Dist2D(SquadLocation, TargetLocation);
	const bool bGotCloser = DistanceToTarget < M_RangeClosingGuard.DistanceAtLastAttempt - MinimumProgressDistance;
	// Each attempt that changed nothing doubles the wait, so a target that cannot be reached costs a path
	// search every few seconds instead of on every weapon update.
	// A failed attempt keeps its wait; RecordRangeClosingAttempt doubles it again if this one fails too.
	const bool bIsNewSituation = (bTargetMoved || bGotCloser) && not M_RangeClosingGuard.bLastAttemptSetNobodyWalking;
	if (bIsNewSituation)
	{
		M_RangeClosingGuard.BackoffSeconds = 0.0f;
	}
	else if (not M_RangeClosingGuard.bLastAttemptSetNobodyWalking)
	{
		M_RangeClosingGuard.BackoffSeconds = FMath::Clamp(
			M_RangeClosingGuard.BackoffSeconds * 2.0f,
			FirstBackoffSeconds,
			MaximumBackoffSeconds);
	}
	M_RangeClosingGuard.NextAttemptWorldSeconds = WorldSeconds + M_RangeClosingGuard.BackoffSeconds;
	M_RangeClosingGuard.DistanceAtLastAttempt = DistanceToTarget;
	M_RangeClosingGuard.TargetLocationAtLastAttempt = TargetLocation;
	return true;
}

bool ASquadController::TryRemanAbandonedTeamWeapon(ATeamWeapon* AbandonedTeamWeapon)
{
	if (not TryRemanAbandonedTeamWeapon_GetCanStartReman(AbandonedTeamWeapon))
	{
		return false;
	}

	TSubclassOf<ATeamWeaponController> TeamWeaponControllerClass = nullptr;
	ESquadSubtype TeamWeaponSquadSubtype = ESquadSubtype::Squad_None;
	if (not TryRemanAbandonedTeamWeapon_TryGetSetupData(
		AbandonedTeamWeapon,
		TeamWeaponControllerClass,
		TeamWeaponSquadSubtype))
	{
		return false;
	}

	ATeamWeaponController* NewTeamWeaponController =
		TryRemanAbandonedTeamWeapon_SpawnReplacementController(TeamWeaponControllerClass);
	if (not IsValid(NewTeamWeaponController))
	{
		return false;
	}

	if (not TryRemanAbandonedTeamWeapon_ConfigureReplacementController(
		NewTeamWeaponController,
		AbandonedTeamWeapon,
		TeamWeaponSquadSubtype))
	{
		NewTeamWeaponController->Destroy();
		return false;
	}

	const TArray<ASquadUnit*> ValidSquadUnits = GetSquadUnitsChecked();
	TryRemanAbandonedTeamWeapon_TransferUnitsToReplacementController(NewTeamWeaponController, ValidSquadUnits);
	if (not NewTeamWeaponController->GetHasControlledTeamWeapon())
	{
		TryRemanAbandonedTeamWeapon_RollbackFailedTransfer(NewTeamWeaponController, ValidSquadUnits);
		return false;
	}

	TryRemanAbandonedTeamWeapon_FinalizeSuccessfulTransfer(NewTeamWeaponController);
	return true;
}

bool ASquadController::GetSquadAlreadyHasTeamWeapon() const
{
	return false;
}

bool ASquadController::TryRemanAbandonedTeamWeapon_GetCanStartReman(ATeamWeapon* AbandonedTeamWeapon)
{
	if (GetSquadAlreadyHasTeamWeapon())
	{
		RTSFunctionLibrary::ReportError("Squad already controls a team weapon and cannot reman another one."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_GetCanStartReman");
		return false;
	}

	if (not GetIsSquadFullyLoaded())
	{
		RTSFunctionLibrary::ReportError("Squad is not fully loaded while trying to reman an abandoned team weapon."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_GetCanStartReman");
		return false;
	}

	if (not FAbilityHelpers::GetCanSquadRemanAbandonedTeamWeapon(this, AbandonedTeamWeapon))
	{
		return false;
	}

	if (not GetIsValidRTSComponent())
	{
		return false;
	}

	return true;
}

bool ASquadController::TryRemanAbandonedTeamWeapon_TryGetSetupData(
	ATeamWeapon* AbandonedTeamWeapon,
	TSubclassOf<ATeamWeaponController>& OutTeamWeaponControllerClass,
	ESquadSubtype& OutTeamWeaponSquadSubtype) const
{
	OutTeamWeaponControllerClass = nullptr;
	OutTeamWeaponSquadSubtype = ESquadSubtype::Squad_None;

	if (not IsValid(AbandonedTeamWeapon))
	{
		RTSFunctionLibrary::ReportError("AbandonedTeamWeapon not valid in "
			"ASquadController::TryRemanAbandonedTeamWeapon_TryGetSetupData");
		return false;
	}

	OutTeamWeaponControllerClass = AbandonedTeamWeapon->GetLastTeamWeaponControllerClass();
	if (not OutTeamWeaponControllerClass)
	{
		RTSFunctionLibrary::ReportError("Abandoned team weapon has no cached team weapon controller class."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_TryGetSetupData");
		return false;
	}

	OutTeamWeaponSquadSubtype = AbandonedTeamWeapon->GetSquadSubtypeFromRTSComponent();
	if (OutTeamWeaponSquadSubtype == ESquadSubtype::Squad_None)
	{
		RTSFunctionLibrary::ReportError("Abandoned team weapon has invalid squad subtype on RTS component."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_TryGetSetupData");
		return false;
	}

	return true;
}

ATeamWeaponController* ASquadController::TryRemanAbandonedTeamWeapon_SpawnReplacementController(
	TSubclassOf<ATeamWeaponController> TeamWeaponControllerClass)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(
			"World not valid in ASquadController::TryRemanAbandonedTeamWeapon_SpawnReplacementController");
		return nullptr;
	}

	const FTransform SpawnTransform(GetActorRotation(), GetActorLocation());
	ATeamWeaponController* NewTeamWeaponController = World->SpawnActorDeferred<ATeamWeaponController>(
		TeamWeaponControllerClass,
		SpawnTransform,
		this,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(NewTeamWeaponController))
	{
		RTSFunctionLibrary::ReportError("Failed to spawn deferred team weapon controller in reman flow."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_SpawnReplacementController");
		return nullptr;
	}

	ASquadController* NewControllerAsSquad = NewTeamWeaponController;
	NewControllerAsSquad->SetShouldSkipInitialSquadUnitLoad(true);
	UGameplayStatics::FinishSpawningActor(NewTeamWeaponController, SpawnTransform);
	if (not IsValid(NewTeamWeaponController))
	{
		RTSFunctionLibrary::ReportError("Failed to finish spawning team weapon controller in reman flow."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_SpawnReplacementController");
		return nullptr;
	}

	return NewTeamWeaponController;
}

bool ASquadController::TryRemanAbandonedTeamWeapon_ConfigureReplacementController(
	ATeamWeaponController* NewTeamWeaponController,
	ATeamWeapon* AbandonedTeamWeapon,
	const ESquadSubtype TeamWeaponSquadSubtype) const
{
	if (not IsValid(NewTeamWeaponController))
	{
		RTSFunctionLibrary::ReportError("NewTeamWeaponController not valid in "
			"ASquadController::TryRemanAbandonedTeamWeapon_ConfigureReplacementController");
		return false;
	}

	if (not GetIsValidRTSComponent())
	{
		return false;
	}

	URTSComponent* NewControllerRTS = NewTeamWeaponController->GetRTSComponent();
	if (not IsValid(NewControllerRTS))
	{
		RTSFunctionLibrary::ReportError("New team weapon controller has invalid RTS component in reman flow."
			"\n At function: ASquadController::TryRemanAbandonedTeamWeapon_ConfigureReplacementController");
		return false;
	}

	NewControllerRTS->SetUnitType(EAllUnitType::UNType_Squad);
	NewControllerRTS->SetUnitSubtype(ENomadicSubtype::Nomadic_None, ETankSubtype::Tank_None, TeamWeaponSquadSubtype);
	NewControllerRTS->SetOwningPlayerRuntime(RTSComponent->GetOwningPlayer());

	if (not NewTeamWeaponController->PrepareToAdoptAbandonedTeamWeapon(AbandonedTeamWeapon))
	{
		return false;
	}

	return true;
}

void ASquadController::TryRemanAbandonedTeamWeapon_TransferUnitsToReplacementController(
	ATeamWeaponController* NewTeamWeaponController,
	const TArray<ASquadUnit*>& ValidSquadUnits) const
{
	if (not IsValid(NewTeamWeaponController))
	{
		return;
	}

	SquadControllerRemanStatics::ReassignSquadUnitsToController(ValidSquadUnits, NewTeamWeaponController);
	NewTeamWeaponController->M_TSquadUnits = ValidSquadUnits;
	NewTeamWeaponController->M_SquadLoadingStatus.bM_HasInitializedData = false;
	NewTeamWeaponController->M_SquadLoadingStatus.bM_HasFinishedLoading = true;
	NewTeamWeaponController->M_SquadLoadingStatus.M_AmountOfSquadUnitsToLoad = 0;

	ASquadController* NewControllerAsSquad = NewTeamWeaponController;
	NewControllerAsSquad->OnAllSquadUnitsLoaded();
}

void ASquadController::TryRemanAbandonedTeamWeapon_RollbackFailedTransfer(
	ATeamWeaponController* NewTeamWeaponController,
	const TArray<ASquadUnit*>& ValidSquadUnits)
{
	SquadControllerRemanStatics::ReassignSquadUnitsToController(ValidSquadUnits, this);
	M_SquadLoadingStatus.bM_HasInitializedData = false;
	OnAllSquadUnitsLoaded();

	if (not IsValid(NewTeamWeaponController))
	{
		return;
	}

	NewTeamWeaponController->M_TSquadUnits.Reset();
	NewTeamWeaponController->Destroy();
}

void ASquadController::TryRemanAbandonedTeamWeapon_FinalizeSuccessfulTransfer(
	ATeamWeaponController* NewTeamWeaponController)
{
	if (IsValid(PlayerController))
	{
		PlayerController->ReplaceSelectedSquadControllerAndUpdateUI(this, NewTeamWeaponController);
	}
	if (IsValid(NewTeamWeaponController))
	{
		SquadReplacement::OnReplaced().Broadcast(*this, *NewTeamWeaponController);
	}
	M_TSquadUnits.Reset();
	Destroy();
}

void ASquadController::BeginPlay()
{
	Super::BeginPlay();
	// The constructor's Init only reaches the class default object: the weapon switch's controller pointer is a
	// UPROPERTY, so a Blueprint instance gets the archetype's value copied over it (and a placed squad the saved one).
	M_SquadWeaponSwitch.Init(this);
	BeginPlay_SetupPlayerController();
	// Init cargo subsystem early.
	if (IsValid(CargoSquad))
	{
		CargoSquad->Init(this);
	}
	if (bM_ShouldSkipInitialSquadUnitLoad)
	{
		return;
	}
	// A client spawns no soldiers of its own: its squad stays in the state of a squad that is still loading
	// until the soldiers of the host's squad arrive.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Without soldiers there is nothing to follow or animate; a team weapon would ask for its gun every frame.
		SetActorTickEnabled(false);
		return;
	}
	// Start loading the squad units asynchronously
	LoadSquadUnitsAsync();
}

void ASquadController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	PDMergeOrders::Abandon(*this, M_UnitCommandData);
	Super::EndPlay(EndPlayReason);
	NetCopy_ShowInCargo(nullptr);
	M_SquadStartGameAction.OnUnitDies(GetWorld());
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		EndPlay_DestroyRemainingSquadUnits();
	}
}

void ASquadController::EndPlay_DestroyRemainingSquadUnits()
{
	// A controller destroyed with living units (e.g. an enemy retreat despawning the squad) must take them along now:
	// BeginDestroy only runs at the next GC, and by then the units were left ticking without a controller (soak: an
	// orphaned enemy squad per retreat that lived, reporting errors, until the map unloaded).
	const TArray<ASquadUnit*> SquadUnitsToDestroy = M_TSquadUnits;
	M_TSquadUnits.Reset();
	for (ASquadUnit* SquadUnit : SquadUnitsToDestroy)
	{
		if (IsValid(SquadUnit) && not SquadUnit->IsActorBeingDestroyed()
			&& not (SquadUnit->GetIsHostDrivenPuppet() && FRTSNetHostEvents::Enabled(GetWorld())))
		{
			SquadUnit->Destroy();
		}
	}
}

void ASquadController::BeginDestroy()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SpawningTimer);
	}
	// Destroy the squad units
	// Unit teardown can remove entries from the controller's live squad array.
	const TArray<ASquadUnit*> SquadUnitsToDestroy = M_TSquadUnits;
	for (ASquadUnit* SquadUnit : SquadUnitsToDestroy)
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}
		SquadUnit->Destroy();
	}
	Super::BeginDestroy();
}

void ASquadController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateControllerPositionToAverage();
	UpdateHealthBarAnchor(DeltaSeconds);
	UpdateSquadUnitAnimationStates();
}

void ASquadController::UpdateSquadUnitAnimationStates()
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_Squad_UpdateUnitAnimationStates);
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (IsValid(SquadUnit))
		{
			SquadUnit->UpdateAnimationStateFromVelocity();
		}
	}
}

bool ASquadController::GetCanCaptureUnits()
{
	return true;
}

void ASquadController::SetSquadStartGameAction(AActor* TargetActor, const FVector TargetLocation,
                                               const EAbilityID StartGameAbility)
{
	// A client's squad never finishes loading and gives itself no order: the action would wait forever.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_SquadStartGameAction.InitStartGameAction(StartGameAbility, TargetActor, TargetLocation, this);
}

bool ASquadController::GetIsValidBehaviourComponent() const
{
	if (not IsValid(BehaviourComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "BehaviourComponent",
		                                             "ASquadController::GetIsValidBehaviourComponent");
		return false;
	}
	return true;
}

bool ASquadController::GetIsValidRTSComponent() const
{
	if (IsValid(RTSComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this, "RTSComponent", "ASquadController::GetIsValidRTSComponent");
	return false;
}

bool ASquadController::EnsureValidExperienceComponent()
{
	if (IsValid(ExperienceComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Experience component is not valid"
		"\n At function: ASquadController::EnsureValidExperienceComponent"
		"\n For tank: " + GetName());
	ExperienceComponent = NewObject<URTSExperienceComp>(this, "ExperienceComponent");
	return IsValid(ExperienceComponent);
}

void ASquadController::InitSquadData_SetupSquadHealthAggregation()
{
	if (not IsValid(SquadHealthComponent))
	{
		return;
	}

	SquadHealthComponent->ResetUnitSnapshots();

	float SumMax = 0.f;
	float SumCur = 0.f;

	EnsureSquadUnitsValid();
	for (ASquadUnit* EachSqUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(EachSqUnit))
		{
			continue;
		}
		if (not IsValid(EachSqUnit->HealthComponent))
		{
			continue;
		}

		USquadUnitHealthComponent* UnitHp = Cast<USquadUnitHealthComponent>(EachSqUnit->HealthComponent);
		if (not IsValid(UnitHp))
		{
			continue;
		}

		UnitHp->SetSquadHealthComponent(SquadHealthComponent);

		const float UnitMax = UnitHp->GetMaxHealth();
		const float UnitCur = UnitHp->GetCurrentHealth();

		SquadHealthComponent->SeedUnitSnapshot(UnitHp, UnitMax, UnitCur);

		SumMax += UnitMax;
		SumCur += UnitCur;
	}

	// Full-squad max is fixed from here on (until you explicitly re-init).
	SquadHealthComponent->InitializeFullSquadMax(SumMax);
	SquadHealthComponent->SetCurrentHealth(SumCur);
}

URTSExperienceComp* ASquadController::GetExperienceComponent() const
{
	return ExperienceComponent;
}

void ASquadController::OnUnitLevelUp(const int32 Level, const EVeterancyIconSet IconSetUsed)
{
	// Update icon in healthbar.
	OnLevelUp_UpdateHealthbarRankIcon(Level, IconSetUsed);
	// Team weapons wear their veterancy camo on the gun actor; the crew's experience lives on this controller.
	if (const ATeamWeaponController* const TeamWeaponController = Cast<ATeamWeaponController>(this))
	{
		FRTS_VeterancyCamo::ApplyForLevel(TeamWeaponController->GetControlledTeamWeaponNoReport(), Level);
	}
	// Soldiers wear their own veterancy camo (Soviet infantry: SK_RussianSoldier materials in DA_VeterancyCamo).
	ApplyVeterancyCamoToSquadUnits(Level);
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	if (GetHasSelectedSquadUnit())
	{
		M_SpatialVoiceLinePlayer->PlayVoiceLineOverRadio(ERTSVoiceLine::UnitPromoted, true, false);
		return;
	}

	M_SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::UnitPromoted, GetActorLocation(), true);
}

void ASquadController::OnSquadSubtypeSet(
)
{
	if (M_SquadLoadingStatus.bM_HasFinishedLoading && not M_SquadLoadingStatus.bM_HasInitializedData)
	{
		InitSquadData();
	}
}

void ASquadController::SetSquadVisionRange(const float NewVision)
{
	if (not IsValid(RTSComponent))
	{
		return;
	}
	M_SquadVisionRange = NewVision;
	EnsureSquadUnitsValid();
	for (auto EachSquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(EachSquadUnit))
		{
			EachSquadUnit->SetOwningPlayerAndStartFow(RTSComponent->GetOwningPlayer(), NewVision);
		}
	}
	if (GetIsValidFowComponent())
	{
		// Human units contribute to allied fog.
		// The unit either has a vision bubble or is hidden/shown depending on their fow position.
		// Note that squad units of the enemy should always have a vision radius and hence are passiveEnemyVision.
		const EFowBehaviour FowBehaviour = FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer())
			                                   ? EFowBehaviour::Fow_Active
			                                   : EFowBehaviour::Fow_PassiveEnemyVision;
		M_FowComponent->SetVisionRadius(M_SquadVisionRange);
		// No start immediately as this squad could have been async loaded and does not participate yet.
		// A timer is used instead.
		M_FowComponent->StartFow(FowBehaviour, false);
	}
}

void ASquadController::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SetActorTickEnabled(true);

	SquadHealthComponent = FindComponentByClass<USquadHealthComponent>();
	if (!IsValid(SquadHealthComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             " squad unit SquadHealthComponent",
		                                             "ASquadController::PostInitializeComponents");
	}

	RTSComponent = FindComponentByClass<URTSComponent>();
	if (!IsValid(RTSComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "RTSComponent",
		                                             "ASquadController::PostInitializeComponents");
	}

	UBehaviourComp* FoundBehaviourComp = FindComponentByClass<UBehaviourComp>();
	if (not IsValid(FoundBehaviourComp))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "BehaviourComponent",
		                                             "ASquadController::PostInitializeComponents");
	}
	BehaviourComponent = FoundBehaviourComp;

	// Pass on a reference to self so the CommandData can access the interface.
	M_UnitCommandData = NewObject<UCommandData>(this);
	M_UnitCommandData->InitCommandData(this);
	UObject* Outer = M_UnitCommandData->GetOuter();
	if (Outer != this)
	{
		RTSFunctionLibrary::ReportError("The outer on this CommandData is not set to this object."
			"\n ASquadController::PostInitializeComponents");
	}

	M_TargetAcquisition = FindComponentByClass<USquadTargetAcquisition>();
	(void)GetIsValidTargetAcquisition();

	PostInitializeComponents_SetupGrenadeComponent();
	PostInitializeComponent_SetupFieldConstructionAbilities();
	PostInit_FindFOWComponent();
	PostInit_FindSpatialVoiceLinePlayer();
}

void ASquadController::PostInit_FindFOWComponent()
{
	M_FowComponent = FindComponentByClass<UFowComp>();
	// Error check.
	(void)GetIsValidFowComponent();
}

void ASquadController::PostInit_FindSpatialVoiceLinePlayer()
{
	M_SpatialVoiceLinePlayer = FindComponentByClass<USpatialVoiceLinePlayer>();
	// Error check.
	(void)GetIsValidSpatialVoiceLinePlayer();
}

void ASquadController::PostInitializeComponents_SetupGrenadeComponent()
{
	UFlashbangComponent::AddToEligibleSquad(*this);
	M_GrenadeComponent = FindComponentByClass<UGrenadeComponent>();
	if (not GetIsValidGrenadeComponent())
	{
		return;
	}

	// Multiple card entries (e.g. a grenade and a breach charge) share the same command with different subtypes.
	TInlineComponentArray<UGrenadeComponent*> Grenades(this);
	for (UGrenadeComponent* Grenade : Grenades)
	{
		if (IsValid(Grenade))
		{
			Grenade->Init(this);
		}
	}
}

void ASquadController::PostInitializeComponent_SetupFieldConstructionAbilities()
{
	M_FieldConstructionAbilities.Reset();

	TInlineComponentArray<UFieldConstructionAbilityComponent*> FoundAbilityComponents;
	GetComponents(FoundAbilityComponents);

	M_FieldConstructionAbilities.Append(FoundAbilityComponents);
}

UFieldConstructionAbilityComponent* ASquadController::GetFieldConstructionAbility(
	const EFieldConstructionType ConstructionType) const
{
	for (UFieldConstructionAbilityComponent* AbilityComponent : M_FieldConstructionAbilities)
	{
		if (IsValid(AbilityComponent) && AbilityComponent->GetConstructionType() == ConstructionType)
		{
			return AbilityComponent;
		}
	}
	return nullptr;
}

void ASquadController::SetUnitToIdleSpecificLogic()
{
}

UCommandData* ASquadController::GetIsValidCommandData()
{
	if (M_UnitCommandData)
	{
		return M_UnitCommandData;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "UnitCommandData",
	                                                      "ASquadController::GetIsValidCommandData", this);
	return nullptr;
}

void ASquadController::OnUnitIdleAndNoNewCommands()
{
	// Important; calls the delegate in base ICommands.
	ICommands::OnUnitIdleAndNoNewCommands();
}

void ASquadController::ExecuteMoveCommand(const FVector MoveToLocation)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdMove);
	}
	M_UnitsCompletedCommand = 0;
	GeneralMoveToForAbility(MoveToLocation, EAbilityID::IdMove);
}

void ASquadController::ExecuteRetreatCommand(const FVector RetreatLocation)
{
	if (RetreatLocation.IsNearlyZero())
	{
		DoneExecutingCommand(EAbilityID::IdRetreat);
		return;
	}

	if (not GetIsValidBehaviourComponent())
	{
		DoneExecutingCommand(EAbilityID::IdRetreat);
		return;
	}

	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdRetreat);
	}

	M_UnitsCompletedCommand = 0;
	BehaviourComponent->AddBehaviour(USquadRetreatBehaviour::StaticClass());
	HandleRetreatCommandStart();
	GeneralMoveToForAbility(RetreatLocation, EAbilityID::IdRetreat);
}

#include "RTS_Survival/Enemy/EnemyWaves/CoopWavePath.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "SquadBasePath.inl"

ESquadPathFindingError ASquadController::GeneratePaths_SetupNav(UWorld*& OutWorld,
                                                                UNavigationSystemV1*& OutNavSystem,
                                                                AAIController*& OutAIController)
{
	OutWorld = GetWorld();
	if (!OutWorld)
	{
		return ESquadPathFindingError::InvalidWorld;
	}
	OutNavSystem = UNavigationSystemV1::GetCurrent(OutWorld);
	if (!OutNavSystem)
	{
		return ESquadPathFindingError::InvalidNavSystem;
	}

	if (M_TSquadUnits.Num() == 0 || !IsValid(M_TSquadUnits[0]))
	{
		return ESquadPathFindingError::NoUnitsLeftInSquad;
	}

	OutAIController = M_TSquadUnits[0]->GetAISquadUnitChecked();
	if (!OutAIController)
	{
		return ESquadPathFindingError::InvalidAIController;
	}
	return ESquadPathFindingError::NoError;
}

ESquadPathFindingError ASquadController::GeneratePaths_GenerateQuery(
	const FVector& MoveToLocation,
	UNavigationSystemV1* NavSystem,
	const AAIController* AIController,
	FPathFindingQuery& OutPFQuery)
{
	return BuildPathQuery(*M_TSquadUnits[0], *AIController, MoveToLocation, *NavSystem, OutPFQuery);
}

ESquadPathFindingError ASquadController::BuildSoldierPathQuery(const ASquadUnit& Soldier, const FVector& Goal,
                                                               UNavigationSystemV1& NavSystem, FPathFindingQuery& OutQuery)
{
	const AAIController* const SoldierController = Cast<AAIController>(Soldier.GetController());
	return IsValid(SoldierController)
		       ? BuildPathQuery(Soldier, *SoldierController, Goal, NavSystem, OutQuery)
		       : ESquadPathFindingError::InvalidAIController;
}

ESquadPathFindingError ASquadController::BuildPathQuery(const ASquadUnit& Soldier, const AAIController& SoldierController,
                                                        const FVector& Goal, UNavigationSystemV1& NavSystem,
                                                        FPathFindingQuery& OutQuery)
{
	// Project location to the navmesh.
	FNavLocation NavLocation;
	if (not NavSystem.ProjectPointToNavigation(Soldier.GetPathStartLocation(), NavLocation, FVector(100.0f, 100.0f, 500.0f)))
	{
		return ESquadPathFindingError::CannotProjectStartLocation;
	}

	FAIMoveRequest MoveRequest(Goal);
	FRTSNavigationHelpers::ConfigureMoveRequestForPartialPathFinding(MoveRequest);
	MoveRequest.SetNavigationFilter(SoldierController.GetDefaultNavigationFilterClass());
	MoveRequest.SetAcceptanceRadius(DeveloperSettings::GamePlay::Navigation::SquadUnitAcceptanceRadius);
	MoveRequest.SetReachTestIncludesAgentRadius(false);
	MoveRequest.SetCanStrafe(false);

	// Build the pathfinding query
	if (not SoldierController.BuildPathfindingQuery(MoveRequest, OutQuery))
	{
		return ESquadPathFindingError::CannotBuildValidPathFindingQuery;
	}
	// The query was built from where the soldier stands, which for one that holds a cover socket (in a trench)
	// lies off the navmesh; the path has to start where he will be put back to walk.
	OutQuery.StartLocation = NavLocation.Location;
	return ESquadPathFindingError::NoError;
}

ESquadPathFindingError ASquadController::GeneratePaths_ExeQuery(UNavigationSystemV1* NavSystem,
                                                                const FPathFindingQuery& PFQuery,
                                                                FNavPathSharedPtr& OutNavPath) const
{
	const FPathFindingResult PathResult = NavSystem->FindPathSync(PFQuery);

	const ESquadPathFindingError Error = GetPathFindingErrorFromQuery(PathResult);
	if (Error != ESquadPathFindingError::NoError)
	{
		return Error;
	}
	// Each soldier gets a copy of this path, so it is completed here, before the copies are made.
	FRTSNavigationHelpers::ContinueSearchLimitedPath(*NavSystem, PFQuery, *PathResult.Path);
	PathResult.Path->EnableRecalculationOnInvalidation(true);
	OutNavPath = PathResult.Path;
	return ESquadPathFindingError::NoError;
}

#include "SquadPathAssignment.inl"

FVector ASquadController::GetFinalPathPointOffset(const FVector& UnitOffset) const
{
	using DeveloperSettings::GamePlay::Navigation::SqPathFinding_OffsetDistance;
	using DeveloperSettings::GamePlay::Navigation::SqPathFinding_FinalDestSpread;
	return UnitOffset * SqPathFinding_FinalDestSpread / SqPathFinding_OffsetDistance;
}

void ASquadController::SetPlannedMoveDestinations(
	const FVector& CommandLocation,
	TArray<FSquadUnitPlannedDestination>&& UnitDestinations)
{
	// Plans of moves that never started (queue cleared, squad stopped) must not pile up.
	constexpr int32 MaximumPendingPlannedMoves = 8;
	if (M_PendingPlannedMoves.Num() >= MaximumPendingPlannedMoves)
	{
		M_PendingPlannedMoves.RemoveAt(0);
	}
	FSquadPlannedMove& PlannedMove = M_PendingPlannedMoves.AddDefaulted_GetRef();
	PlannedMove.CommandLocation = CommandLocation;
	PlannedMove.UnitDestinations = MoveTemp(UnitDestinations);
}

bool ASquadController::TryTakePlannedMove(const FVector& MoveToLocation, FSquadPlannedMove& OutPlannedMove)
{
	constexpr float CommandLocationTolerance = 1.0f;
	// Newest first: a repeated order to the same spot must use the plan that came with it.
	for (int32 PlanIndex = M_PendingPlannedMoves.Num() - 1; PlanIndex >= 0; --PlanIndex)
	{
		if (not M_PendingPlannedMoves[PlanIndex].CommandLocation.Equals(MoveToLocation, CommandLocationTolerance))
		{
			continue;
		}
		OutPlannedMove = MoveTemp(M_PendingPlannedMoves[PlanIndex]);
		M_PendingPlannedMoves.RemoveAt(PlanIndex);
		return true;
	}
	return false;
}

void ASquadController::ExecutePlannedMove(const FSquadPlannedMove& PlannedMove, const FVector& MoveToLocation)
{
	TMap<const ASquadUnit*, const FSquadUnitPlannedPosition*> PlannedPositionPerUnit;
	PlannedPositionPerUnit.Reserve(PlannedMove.UnitDestinations.Num());
	for (const FSquadUnitPlannedDestination& Destination : PlannedMove.UnitDestinations)
	{
		PlannedPositionPerUnit.Add(Destination.SquadUnit.Get(), &Destination.Position);
	}
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}
		const FSquadUnitPlannedPosition* const* PlannedPosition = PlannedPositionPerUnit.Find(SquadUnit);
		if (PlannedPosition == nullptr)
		{
			if (bM_IsInParachuteDrop)
			{
				// He may still be in the air, where only a planned position waits for his landing.
				SquadUnit->ExecutePlannedMove(GetFormationPositionAt(MoveToLocation, 0, SquadUnit->GetActorForwardVector()));
				continue;
			}
			// Joined the squad after the plan was made, for example a reinforcement.
			SquadUnit->ExecuteMoveToSelfPathFinding(MoveToLocation, EAbilityID::IdMove);
			continue;
		}
		SquadUnit->ExecutePlannedMove(**PlannedPosition);
	}
}

void ASquadController::ExecuteParachuteDropMove(const FVector& MoveToLocation)
{
	constexpr float DestinationProjectionRadius = 200.f;
	const FVector Destination = ProjectLocationOnNavMesh(MoveToLocation, DestinationProjectionRadius, false);
	const FVector Facing = (Destination - GetSquadLocation()).GetSafeNormal2D();
	int32 UnitOrder = 0;
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->ExecutePlannedMove(GetFormationPositionAt(Destination, UnitOrder++, Facing));
		}
	}
}

FSquadUnitPlannedPosition ASquadController::GetFormationPositionAt(const FVector& MoveToLocation, const int32 UnitOrder,
                                                                   const FVector& Facing) const
{
	FSquadUnitPlannedPosition Position;
	Position.Type = ESquadPlannedPositionType::RegularStanding;
	Position.Location = GetPredictedAbilityMoveDestination(MoveToLocation, UnitOrder);
	Position.Facing = Facing;
	return Position;
}

void ASquadController::GeneralMoveToForAbility(const FVector& MoveToLocation, const EAbilityID AbilityID)
{
	FSquadPlannedMove PlannedMove;
	if (AbilityID == EAbilityID::IdMove && TryTakePlannedMove(MoveToLocation, PlannedMove))
	{
		ExecutePlannedMove(PlannedMove, MoveToLocation);
		return;
	}
	if (AbilityID == EAbilityID::IdMove && bM_IsInParachuteDrop)
	{
		ExecuteParachuteDropMove(MoveToLocation);
		return;
	}

	// Generate paths for each squad unit
	ESquadPathFindingError Error = ESquadPathFindingError::NoError;
	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_Squad_GeneratePathsForUnits);
		Error = GeneratePathsForSquadUnits(MoveToLocation);
	}
	if (Error != ESquadPathFindingError::NoError)
	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_Squad_ReportPathError);
		RTSFunctionLibrary::ReportError(GetSquadPathFindingErrorMsg(Error));
	}
	QUICK_SCOPE_CYCLE_COUNTER(STAT_Squad_AssignPathsToUnits);

	// Assign paths to squad units
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}
		// Closing range is only needed by the units that are out of range; the others keep firing from where they
		// are, in cover or in the open.
		if (AbilityID == EAbilityID::IdNoAbility_MoveCloserToTarget &&
			SquadUnit->GetMayKeepFiringWhileSquadClosesRange())
		{
			continue;
		}
		const FNavPathSharedPtr* UnitPathPtr = M_SquadUnitPaths.Find(SquadUnit);
		if (UnitPathPtr && UnitPathPtr->IsValid())
		{
			SquadUnit->ExecuteMoveAlongPath(*UnitPathPtr, AbilityID);
		}
		else
		{
			// Fall back to moving directly to the location if no path found
			SquadUnit->ExecuteMoveToSelfPathFinding(MoveToLocation, AbilityID);
		}
	}

	// Clear the paths after assignment
	M_SquadUnitPaths.Empty();
}

void ASquadController::TerminateMoveCommand()
{
	UCommandData* CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return;
	}

	if (CommandData->GetHasQueuedMovementCommandAfterActive())
	{
		for (ASquadUnit* SquadUnit : M_TSquadUnits)
		{
			if (GetIsValidSquadUnit(SquadUnit))
			{
				SquadUnit->TerminateMovementCommandDoNotKillVelocity();
			}
		}
	}
	else
	{
		for (ASquadUnit* SquadUnit : M_TSquadUnits)
		{
			if (GetIsValidSquadUnit(SquadUnit))
			{
				SquadUnit->TerminateMovementCommand();
			}
		}
	}
}

void ASquadController::TerminateMoveCommandForMovementReplacement()
{
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->TerminateMovementCommandDoNotKillVelocity();
		}
	}
}

void ASquadController::TerminateRetreatCommand()
{
	TerminateMoveCommand();
	HandleRetreatCommandCleanup();
}

void ASquadController::ExecuteReinforceCommand(AActor* ReinforcementTarget)
{
	if (not GetIsValidSquadReinforcementComponent())
	{
		DoneExecutingCommand(EAbilityID::IdReinforceSquad);
		return;
	}

	UReinforcementPoint* ReinforcementPoint = nullptr;
	if (IsValid(ReinforcementTarget))
	{
		ReinforcementPoint = ReinforcementTarget->FindComponentByClass<UReinforcementPoint>();
	}

	if (not IsValid(ReinforcementPoint))
	{
		DoneExecutingCommand(EAbilityID::IdReinforceSquad);
		return;
	}

	SquadReinforcement->Reinforce(ReinforcementPoint);
	DoneExecutingCommand(EAbilityID::IdReinforceSquad);
}

void ASquadController::TerminateReinforceCommand()
{
}

void ASquadController::ExecuteCaptureCommand(AActor* CaptureTarget)
{
	M_CaptureState.Reset();

	ICaptureInterface* CaptureInterface = FCaptureMechanicHelpers::GetValidCaptureInterface(CaptureTarget);
	if (not CaptureInterface || not GetIsValidRTSComponent())
	{
		DoneExecutingCommand(EAbilityID::IdCapture);
		return;
	}

	EnsureSquadUnitsValid();
	const int32 NumSquadUnitsAlive = M_TSquadUnits.Num();
	const int32 UnitsNeededToCapture = CaptureInterface->GetCaptureUnitAmountNeeded();
	if (NumSquadUnitsAlive < UnitsNeededToCapture)
	{
		PlayAnnouncerLineNotEnoughSquadMembersToCapture();
		DoneExecutingCommand(EAbilityID::IdCapture);
		return;
	}

	// Store the target so arrival callbacks can safely use it.
	M_CaptureState.M_TargetCaptureActor = CaptureTarget;

	// Move the squad towards the closest capture location exposed by the actor.
	const FVector DesiredLocation = CaptureInterface->GetCaptureLocationClosestTo(GetActorLocation());
	const FVector FallbackLocation = CaptureTarget ? CaptureTarget->GetActorLocation() : DesiredLocation;
	const FVector MoveToLocation = GetProjectedCaptureMoveLocation(DesiredLocation, FallbackLocation, CaptureTarget);
	GeneralMoveToForAbility(MoveToLocation, EAbilityID::IdCapture);
}

void ASquadController::TerminateCaptureCommand()
{
	// If the capture command is cancelled while units are navigating,
	// stop their movement so they do not keep walking to the capture actor.
	TerminateMoveCommand();

	// Reset capture state so late arrivals no longer try to start a capture.
	M_CaptureState.Reset();
}

void ASquadController::RemoveCaptureUnitsFromSquad(const int32 AmountCaptureUnits)
{
	// A client consumes no soldiers for a capture: the host's deaths end them.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	EnsureSquadUnitsValid();
	if (AmountCaptureUnits <= 0 || M_TSquadUnits.Num() == 0 || AmountCaptureUnits > M_TSquadUnits.Num())
	{
		RTSFunctionLibrary::ReportError("Invalid amount of capture units to remove from squad!"
			"\n At function: ASquadController::RemoveCaptureUnitsFromSquad"
			"\n Squad: " + GetName());
		return;
	}

	// Work on a copy so we can safely modify M_TSquadUnits via UnitInSquadDied inside the loop.
	const TArray<ASquadUnit*> CurrentSquadUnits = M_TSquadUnits;

	int32 UnitsToRemove = AmountCaptureUnits;
	for (ASquadUnit* SquadUnit : CurrentSquadUnits)
	{
		if (UnitsToRemove <= 0)
		{
			break;
		}
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}

		bool bWasSelected = false;
		if (USelectionComponent* SelectionComponent = SquadUnit->GetSelectionComponent())
		{
			bWasSelected = SelectionComponent->GetIsSelected();
		}

		// Use the existing helper so selection, squad array bookkeeping and squad HP aggregation
		// all update exactly the same as on a normal death.
		UnitInSquadDied(SquadUnit, bWasSelected, ERTSDeathType::Scavenging);

		// Prevent this unit from telling the controller again from its own UnitDies / EndPlay path.
		SquadUnit->M_SquadController = nullptr;

		// Make sure the unit does not complete the capture command again when it dies.
		SquadUnit->M_ActiveCommand = EAbilityID::IdIdle;

		// Run the normal death pipeline so the unit cleans up correctly (we use a default death type).
		// todo make sure scavenging death does not trigger voice lines on squad units.
		SquadUnit->UnitDies(ERTSDeathType::Scavenging);

		--UnitsToRemove;
	}
}

FVector ASquadController::GetProjectedCaptureMoveLocation(const FVector& DesiredLocation,
                                                          const FVector& FallbackLocation,
                                                          const AActor* CaptureTarget) const
{
	const bool bFallbackPreferred = DesiredLocation.IsNearlyZero() && not FallbackLocation.IsNearlyZero();
	const FVector PreferredLocation = bFallbackPreferred ? FallbackLocation : DesiredLocation;
	bool bWasSuccessful = false;
	constexpr float CaptureProjectionScale = 5.f;
	const FVector ProjectedPreferredLocation = RTSFunctionLibrary::GetLocationProjected(
		this,
		PreferredLocation,
		true,
		bWasSuccessful,
		CaptureProjectionScale);

	if (bWasSuccessful)
	{
		if (bFallbackPreferred)
		{
			const FString CaptureActorName = CaptureTarget ? CaptureTarget->GetName() : "nullptr";
			RTSFunctionLibrary::ReportWarning(
				"Capture sockets missing; falling back to actor location."
				"\n Capture actor: " + CaptureActorName + "\n");
		}
		return ProjectedPreferredLocation;
	}

	bool bFallbackProjected = false;
	const FVector ProjectedFallbackLocation = RTSFunctionLibrary::GetLocationProjected(
		this,
		FallbackLocation,
		true,
		bFallbackProjected,
		CaptureProjectionScale);
	if (bFallbackProjected)
	{
		const FString CaptureActorName = CaptureTarget ? CaptureTarget->GetName() : "nullptr";
		RTSFunctionLibrary::ReportWarning(
			"Capture move location projection failed; using actor location instead."
			"\n Capture actor: " + CaptureActorName + "\n");
		return ProjectedFallbackLocation;
	}
	const FString CaptureActorName = CaptureTarget ? CaptureTarget->GetName() : "nullptr";
	RTSFunctionLibrary::ReportWarning(
		"Failed to project location for capture command; using raw fallback location."
		"\n Capture actor: " + CaptureActorName + "\n");
	return FallbackLocation;
}

void ASquadController::ExecuteFieldConstructionCommand(const EFieldConstructionType FieldConstruction,
                                                       const FVector& ConstructionLocation,
                                                       const FRotator& ConstructionRotation, AActor* StaticPreviewActor)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdFieldConstruction);
	}
	UFieldConstructionAbilityComponent* FieldConstructionComponent = GetFieldConstructionAbility(FieldConstruction);
	if (not IsValid(FieldConstructionComponent))
	{
		const FString ConstructionTypeName = UEnum::GetValueAsString(FieldConstruction);
		RTSFunctionLibrary::ReportError(
			"Missing field construction ability component for type: " + ConstructionTypeName);
		DoneExecutingCommand(EAbilityID::IdFieldConstruction);
		return;
	}
	AStaticPreviewMesh* PreviewMeshActor = Cast<AStaticPreviewMesh>(StaticPreviewActor);
	if (StaticPreviewActor && not IsValid(PreviewMeshActor))
	{
		RTSFunctionLibrary::ReportError("Static preview actor invalid for field construction execution.");
	}
	FieldConstructionComponent->ExecuteFieldConstruction(ConstructionLocation, ConstructionRotation, PreviewMeshActor);
}

void ASquadController::TerminateFieldConstructionCommand(EFieldConstructionType FieldConstructionType,
                                                         AActor* StaticPreviewActor)
{
	UFieldConstructionAbilityComponent* FieldConstructionComponent = GetFieldConstructionAbility(FieldConstructionType);
	if (not IsValid(FieldConstructionComponent))
	{
		const FString ConstructionTypeName = UEnum::GetValueAsString(FieldConstructionType);
		RTSFunctionLibrary::ReportError(
			"Missing field construction ability component during termination for type: " + ConstructionTypeName);
		if (IsValid(StaticPreviewActor))
		{
			StaticPreviewActor->Destroy();
		}
		return;
	}
	FieldConstructionComponent->TerminateFieldConstructionCommand(StaticPreviewActor);
}

void ASquadController::StartFieldConstructionMove(const FVector& ConstructionLocation)
{
	GeneralMoveToForAbility(ConstructionLocation, EAbilityID::IdFieldConstruction);
}

#include "RTS_Survival/Units/SquadController_ExecuteAttackCommand.inl"
ECommandQueueError ASquadController::AttackActorBeforeActiveCommand(AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	if (GetActiveCommandID() == EAbilityID::IdPDMerge)
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	// The attack starts inside this call, so ExecuteAttackCommand still sees the flag.
	TGuardValue<bool> IssuingAutonomousAttack(bM_IsIssuingAutonomousAttack, true);
	return ICommands::AttackActorBeforeActiveCommand(Target);
}

bool ASquadController::GetCanStartAttackMoveEngagement() const
{
	if (bM_IsInParachuteDrop)
	{
		// The attack would wait for the last soldier to land and stop the move until then.
		return false;
	}
	return not IsValid(CargoSquad) || not CargoSquad->GetIsInsideCargo();
}

void ASquadController::TerminateAttackCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->TerminateAttackCommand();
		}
	}
}

void ASquadController::ExecuteAttackGroundCommand(const FVector GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (GroundLocation.IsNearlyZero())
	{
		DoneExecutingCommand(EAbilityID::IdAttackGround);
		return;
	}
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->ExecuteAttackGroundCommand(GroundLocation);
		}
	}
}

void ASquadController::TerminateAttackGroundCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->TerminateAttackGroundCommand();
		}
	}
}

void ASquadController::ExecutePatrolCommand(const FVector PatrolToLocation)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdPatrol);
	}
	M_UnitsCompletedCommand = 0;
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			FVector StartLocation = SquadUnit->GetActorLocation();
			SquadUnit->ExecutePatrol(StartLocation, PatrolToLocation);
		}
	}
}

void ASquadController::TerminatePatrolCommand()
{
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->TerminatePatrol();
		}
	}
}

void ASquadController::ExecuteGrappleCommand(const FVector& Location)
{
	UGrappleComponent* Grapple = FindComponentByClass<UGrappleComponent>();
	if (not IsValid(Grapple))
	{
		DoneExecutingCommand(EAbilityID::IdGrapple);
		return;
	}
	Grapple->Start(Location);
}

void ASquadController::TerminateGrappleCommand()
{
	if (UGrappleComponent* Grapple = FindComponentByClass<UGrappleComponent>())
	{
		Grapple->Cancel();
	}
}

bool ASquadController::CanExecuteWhilePerched(const EAbilityID Ability) const
{
	const UGrappleComponent* Grapple = FindComponentByClass<UGrappleComponent>();
	if (not IsValid(Grapple) || not Grapple->IsPerched())
	{
		return true;
	}
	return Ability == EAbilityID::IdGrapple || Ability == EAbilityID::IdStop ||
		Ability == EAbilityID::IdAttack || Ability == EAbilityID::IdAttackGround ||
		Ability == EAbilityID::IdSwitchWeapon || Ability == EAbilityID::IdSwitchSingleBurst;
}

void ASquadController::ExecuteMarchCommand(const FVector MarchToLocation)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdMarch);
	}

	M_UnitsCompletedCommand = 0;

	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->ExecuteMarch(SquadUnit->GetActorLocation(), MarchToLocation);
		}
	}
}

void ASquadController::SetMarchSpeedOverride(const float MarchWalkSpeedCms)
{
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->SetMarchSpeedOverride(MarchWalkSpeedCms);
		}
	}
}

bool ASquadController::RedirectMarch(const FVector& NewMarchToLocation)
{
	if (GetActiveCommandID() != EAbilityID::IdMarch)
	{
		return false;
	}
	// Keep the soldiers spread as they walk instead of funnelling them onto one point.
	constexpr float MaxKeptSoldierOffset = 350.f;
	const FVector SquadCentre = GetSquadLocation();
	bool bAnyRedirected = false;
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}
		const FVector Offset = (SquadUnit->GetActorLocation() - SquadCentre).GetClampedToMaxSize2D(MaxKeptSoldierOffset);
		bAnyRedirected |= SquadUnit->RedirectMarch(NewMarchToLocation + FVector(Offset.X, Offset.Y, 0.f));
	}
	return bAnyRedirected;
}

void ASquadController::TerminateMarchCommand()
{
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->TerminateMarch();
		}
	}
}

void ASquadController::ExecutePickupItemCommand(AItemsMaster* TargetItem)
{
	Debug_ItemPickup("EXECUTE Pickup Item");
	if (not IsValid(TargetItem))
	{
		RTSFunctionLibrary::ReportError("Target item not valid for pickup in ASquadController::ExecutePickupItemCommand"
			"aborting command...");
		DoneExecutingCommand(EAbilityID::IdPickupItem);
		return;
	}
	if (!CanSquadPickupWeapon())
	{
		// In this case the squad has already picked up something with an earlier command (shift-queue)
		// and the squad is not able to pick up another weapon.
		DoneExecutingCommand(EAbilityID::IdPickupItem);
		return;
	}
	M_UnitsCompletedCommand = 0;
	M_TargetPickupItemState.M_TargetPickupItem = TargetItem;
	// This will be set to true once the squad is close enough to the item.
	M_TargetPickupItemState.bIsBusyPickingUp = false;
	if (GetDistanceToActor(TargetItem) <= DeveloperSettings::GamePlay::Navigation::SquadUnitWeaponPickupDistance)
	{
		OnItemCloseEnoughInstantPickup();
		return;
	}
	GeneralMoveToForAbility(TargetItem->GetActorLocation(), EAbilityID::IdPickupItem);
}

void ASquadController::OnMoveToScavengeObjectComplete()
{
	if (not IsValid(M_TargetScavengeState.M_TargetScavengeObject))
	{
		return;
	}
	if (!M_TargetScavengeState.bIsBusyScavenging)
	{
		StartScavengeObject(M_TargetScavengeState.M_TargetScavengeObject);
	}
}

void ASquadController::OnScavengingComplete()
{
	EnsureSquadUnitsValid();
	if (not GetIsValidPlayerController() || M_TSquadUnits.Num() <= 0)
	{
		return;
	}
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && GetIsValidRTSComponent()
		&& not FRTSPlayerStates::IsLocalPlayer(this, RTSComponent->GetOwningPlayer()))
	{
		FRTSNetEventNotes::NotePlayerNotice(RTSComponent->GetOwningPlayer(), ERTSNetNoticeKind::Spatial,
			uint8(ERTSVoiceLine::CommandCompleted), M_TSquadUnits[0]);
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	const bool bIsSelected = M_TSquadUnits[0]->GetIsSelected();
	if (bIsSelected)
	{
		PlayerController->PlayVoiceLine(this, ERTSVoiceLine::CommandCompleted, false, false);
	}
	else
	{
		M_TSquadUnits[0]->PlaySpatialVoiceLine(ERTSVoiceLine::CommandCompleted, false);
	}
	DoneExecutingCommand(EAbilityID::IdScavenge);
}

void ASquadController::ConsumeSquadOnScavengingComplete()
{
	// A client consumes no squad for a finished scavenge: the host's deaths end its soldiers.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	EnsureSquadUnitsValid();
	if (M_TSquadUnits.Num() <= 0)
	{
		return;
	}
	M_TargetScavengeState.Reset();
	const TArray<ASquadUnit*> CurrentSquadUnits = M_TSquadUnits;
	for (ASquadUnit* SquadUnit : CurrentSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}
		SquadUnit->UnitDies(ERTSDeathType::Scavenging);
	}
}

void ASquadController::OnSquadUnitArrivedAtCaptureActor()
{
	ICaptureInterface* CaptureInterface =
		FCaptureMechanicHelpers::GetValidCaptureInterface(M_CaptureState.M_TargetCaptureActor);
	if (not CaptureInterface || not GetIsValidRTSComponent())
	{
		DoneExecutingCommand(EAbilityID::IdCapture);
		return;
	}
	// Only the first arriving unit should start the capture.
	if (M_CaptureState.bIsCaptureInProgress)
	{
		return;
	}
	// A client starts no capture and gives no soldiers for one: the order ends as for a squad that is too small.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		DoneExecutingCommand(EAbilityID::IdCapture);
		return;
	}

	EnsureSquadUnitsValid();
	const int32 NumSquadUnitsAlive = M_TSquadUnits.Num();
	const int32 UnitsNeededToCapture = CaptureInterface->GetCaptureUnitAmountNeeded();
	if (NumSquadUnitsAlive < UnitsNeededToCapture)
	{
		DoneExecutingCommand(EAbilityID::IdCapture);
		return;
	}

	M_CaptureState.bIsCaptureInProgress = true;

	// 1. Remove the committed units from the squad (destroy them, update HP, selection, etc.).
	RemoveCaptureUnitsFromSquad(UnitsNeededToCapture);

	// 2. Start capture logic on the actor (which will run its timer and call the BP event on completion).
	const int32 OwningPlayer = RTSComponent->GetOwningPlayer();
	CaptureInterface->OnCaptureByPlayer(OwningPlayer);

	// 3. Capture command is done from the squad's perspective; the actor handles the progress / completion.
	DoneExecutingCommand(EAbilityID::IdCapture);
}

void ASquadController::OnSquadUnitArrivedAtThrowGrenadeLocation(ASquadUnit* SquadUnit)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UGrenadeComponent* GrenadeComponent = FAbilityHelpers::GetGrenadeAbilityCompOfType(
		M_ActiveGrenadeAbilityType, this);
	if (not IsValid(GrenadeComponent))
	{
		DoneExecutingCommand(EAbilityID::IdThrowGrenade);
		return;
	}

	GrenadeComponent->OnSquadUnitArrivedAtThrowLocation(SquadUnit);
}

bool ASquadController::GetIsValidSpatialVoiceLinePlayer() const
{
	if (not IsValid(M_SpatialVoiceLinePlayer))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "SpatialVoiceLinePlayer",
		                                             "ASquadController::GetIsValidSpatialVoiceLinePlayer");
		return false;
	}
	return true;
}

bool ASquadController::GetHasSelectedSquadUnit() const
{
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}

		if (SquadUnit->GetIsSelected())
		{
			return true;
		}
	}

	return false;
}

bool ASquadController::GetIsValidFowComponent() const
{
	if (not IsValid(M_FowComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "FOWComponent", "ASquadController::GetIsValidFOWComponent");
		return false;
	}
	return true;
}

float ASquadController::GetDistanceToActor(const TObjectPtr<AActor> TargetActor)
{
	// find squad unit with closest distance to the item.
	float ClosestDistance = FLT_MAX;
	for (const auto EachSquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(EachSquadUnit))
		{
			continue;
		}
		const float Distance = FVector::Dist(EachSquadUnit->GetActorLocation(), TargetActor->GetActorLocation());
		if (Distance < ClosestDistance)
		{
			ClosestDistance = Distance;
		}
	}
	if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols ||
		DeveloperSettings::Debugging::GSquadUnit_SwitchPickUp_Weapons_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			"The closest distance to the item is: " + FString::SanitizeFloat(ClosestDistance), FColor::Purple);
	}
	return ClosestDistance;
}

void ASquadController::OnItemCloseEnoughInstantPickup()
{
	OnWeaponPickup.Broadcast();
	Debug_ItemPickup("Instant pickup!");
	if (!M_TargetPickupItemState.M_TargetPickupItem)
	{
		RTSFunctionLibrary::ReportError("Pickup item is not valid in ASquadController::OnItemCloseEnoughInstantPickup");
		return;
	}
	// The item is close enough for instant pickup.
	AWeaponPickup* WeaponItem = Cast<AWeaponPickup>(M_TargetPickupItemState.M_TargetPickupItem);
	if (IsValid(WeaponItem))
	{
		StartPickupWeapon(WeaponItem);
		DoneExecutingCommand(EAbilityID::IdPickupItem);
	}
	else
	{
		RTSFunctionLibrary::ReportError("TODO: logic for squad controller to pickup items other than weapons."
			"\n at function ExecutePickupItemCommand");
	}
}

void ASquadController::CheckCloseEnoughToItemPickupAnyway()
{
	if (not IsValid(M_TargetPickupItemState.M_TargetPickupItem) || M_TargetPickupItemState.bIsBusyPickingUp)
	{
		return;
	}
	// Check if close enough even when no overlap happened.
	if (GetDistanceToActor(M_TargetPickupItemState.M_TargetPickupItem) >
		DeveloperSettings::GamePlay::Navigation::SquadUnitWeaponPickupDistance)
	{
		return;
	}
	Debug_ItemPickup("A unit of the squad arrived at the pickup item but no overlap happened,"
		"we force a start by casting the pickup item");
	OnItemCloseEnoughInstantPickup();
}

void ASquadController::TerminatePickupItemCommand()
{
	// Reset pickup target pointer.
	M_TargetPickupItemState.Reset();
	for (const auto EachSquad : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(EachSquad))
		{
			continue;
		}
		// todo different for different items.
		EachSquad->TerminatePickupWeapon();
	}
}

void ASquadController::ExecuteSwitchWeaponsCommand()
{
	M_UnitsCompletedCommand = 0;
	for (const auto EachSquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(EachSquadUnit))
		{
			continue;
		}
		bool bValidComp = false;
		if (EachSquadUnit->GetHasSecondaryWeapon(bValidComp) && !EachSquadUnit->bM_IsSwitchingWeapon)
		{
			EachSquadUnit->ExecuteSwitchWeapon();
			continue;
		}
		// Squad units with no weapon will instantly finish the command.
		M_UnitsCompletedCommand++;
	}
	if (M_UnitsCompletedCommand >= M_TSquadUnits.Num())
	{
		DoneExecutingCommand(EAbilityID::IdSwitchWeapon);
	}
}

void ASquadController::TerminateSwitchWeaponsCommand()
{
	for (const auto EachSquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(EachSquadUnit))
		{
			EachSquadUnit->TerminateSwitchWeapon();
		}
	}
}

void ASquadController::ExecuteReverseCommand(const FVector ReverseToLocation)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdReverseMove);
	}
	// Squad units do not reverse; use regular move function
	ExecuteMoveCommand(ReverseToLocation);
}

void ASquadController::TerminateReverseCommand()
{
	TerminateMoveCommand();
}

void ASquadController::TerminateReverseCommandForMovementReplacement()
{
	TerminateMoveCommandForMovementReplacement();
}

void ASquadController::ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand)
{
	M_UnitsCompletedCommand = 0;

	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->ExecuteRotateTowards(RotateToRotator);
		}
	}
}

void ASquadController::TerminateRotateTowardsCommand()
{
	// No additional termination logic needed for rotation
}

void ASquadController::ExecuteScavengeObject(AActor* TargetObject)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdScavenge);
	}
	Debug_Scavenging("Execute scavenging");
	AScavengeableObject* ScavengeableObject = Cast<AScavengeableObject>(TargetObject);
	if (not ExeScav_EnsureValidObj(ScavengeableObject))
	{
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	FVector SquadUnitLocation = FVector(0.0f);
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}
		if (UScavengerComponent* ScavComp = SquadUnit->GetScavengerComponent(); IsValid(
			SquadUnit->GetScavengerComponent()))
		{
			ScavComp->SetScavengeState(EScavengeState::MoveToObject);
			ScavComp->SetTargetScavengeObject(ScavengeableObject);
			ScavComp->UpdateOwnerBlockScavengeObjects(false);
			SquadUnitLocation = SquadUnit->GetActorLocation();
		}
	}

	M_UnitsCompletedCommand = 0;
	M_TargetScavengeState.M_TargetScavengeObject = ScavengeableObject;
	M_TargetScavengeState.bIsBusyScavenging = false;
	// If the squad is close enough to the obj start immediately; otherwise move to closest scav point.
	ExeScav_StartOrMoveToScavObj(ScavengeableObject, SquadUnitLocation);
}

void ASquadController::TerminateScavengeObject()
{
	// Loop through all squad units and instruct them to terminate scavenging
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->TerminateScavenging();
		}
	}

	// Re-enable the scavengeable object so other squads can scavenge it this is not valid
	// if the squad completely scavenged the object; expected, no error report.
	if (IsValid(M_TargetScavengeState.M_TargetScavengeObject))
	{
		// This will also make the scav object valid for new scavenging.
		M_TargetScavengeState.M_TargetScavengeObject->PauseScavenging(this);
	}

	// Reset the scavenge state
	M_TargetScavengeState.Reset();
}

void ASquadController::ExecuteRepairCommand(AActor* TargetActor)
{
	if (not FRTSRepairHelpers::GetIsUnitValidForRepairs(TargetActor))
	{
		FRTSRepairHelpers::Debug_Repair("Unit not valid for repairs, Terminating command...");
		DoneExecutingCommand(EAbilityID::IdRepair);
		return;
	}
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdRepair);
	}
	EnsureSquadUnitsValid();
	TArray<URepairComponent*> RepairComponents;
	for (auto EachSquadUnit : M_TSquadUnits)
	{
		URepairComponent* RepairComp = EachSquadUnit->GetRepairComponent();
		if (not IsValid(RepairComp))
		{
			RTSFunctionLibrary::ReportError(
				"Repair component is not valid for squad unit: " + EachSquadUnit->GetName() +
				"\n at function: ASquadController::ExecuteRepairCommand"
			);
			DoneExecutingCommand(EAbilityID::IdRepair);
			return;
		}
		RepairComponents.Add(RepairComp);
	}
	bool bAreOffsetsValid = false;
	TArray<FVector> EachRepairOffset = FRTSRepairHelpers::GetRepairSquadOffsets(
		M_TSquadUnits.Num(), TargetActor, bAreOffsetsValid);
	if (not bAreOffsetsValid)
	{
		RTSFunctionLibrary::ReportError("failed to get repair offsets for squad of size: " +
			FString::FromInt(M_TSquadUnits.Num()) + "\n at function: ASquadController::ExecuteRepairCommand"
			"\n Will terminate repair command.");
		DoneExecutingCommand(EAbilityID::IdRepair);
		return;
	}
	for (int32 i = 0; i < RepairComponents.Num(); i++)
	{
		URepairComponent* RepairComp = RepairComponents[i];
		FVector RepairOffset = EachRepairOffset.IsValidIndex(i) ? EachRepairOffset[i] : FVector::ZeroVector;
		// If the repair component is valid, start the repair command.
		RepairComp->ExecuteRepair(TargetActor, RepairOffset);
	}
	M_RepairState.M_TargetRepairObject = TargetActor;
}

void ASquadController::TerminateRepairCommand()
{
	M_RepairState.Reset();
	EnsureSquadUnitsValid();
	for (const auto EachUnit : M_TSquadUnits)
	{
		URepairComponent* RepairComp = EachUnit->GetRepairComponent();
		if (RepairComp)
		{
			RepairComp->TerminateRepair();
		}
	}
}

TArray<UMedicComponent*> ASquadController::GetMedicComponentsOfSquad() const
{
	TArray<UMedicComponent*> MedicComponents;
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		UMedicComponent* MedicComponent = IsValid(SquadUnit) ? SquadUnit->GetMedicComponent() : nullptr;
		if (IsValid(MedicComponent))
		{
			MedicComponents.Add(MedicComponent);
		}
	}
	return MedicComponents;
}

ASquadUnit* ASquadController::GetHealPatientFromTarget(AActor* TargetActor) const
{
	if (ASquadUnit* TargetUnit = Cast<ASquadUnit>(TargetActor))
	{
		return TargetUnit;
	}
	ASquadController* TargetSquad = Cast<ASquadController>(TargetActor);
	if (not IsValid(TargetSquad))
	{
		return nullptr;
	}
	// Any soldier will do: the medics pick who of that squad needs them most.
	const TArray<ASquadUnit*> TargetSquadUnits = TargetSquad->GetSquadUnitsChecked();
	return TargetSquadUnits.IsEmpty() ? nullptr : TargetSquadUnits[0];
}

bool ASquadController::GetHasMedicOnHealOrder() const
{
	for (const UMedicComponent* MedicComponent : GetMedicComponentsOfSquad())
	{
		if (MedicComponent->GetIsOrderedHeal())
		{
			return true;
		}
	}
	return false;
}

void ASquadController::SetHealAbilityCardSubtype(const EHealAbilityType NewSubtype)
{
	const EHealAbilityType OldSubtype = NewSubtype == EHealAbilityType::HealingActive
		                                    ? EHealAbilityType::HealingDisabled
		                                    : EHealAbilityType::HealingActive;
	FUnitAbilityEntry HealAbilityEntry;
	HealAbilityEntry.AbilityId = EAbilityID::IdHeal;
	HealAbilityEntry.CustomType = static_cast<int32>(NewSubtype);
	// Finds nothing, and changes nothing, when the card already shows the wanted subtype.
	SwapAbility(EAbilityID::IdHeal, static_cast<int32>(OldSubtype), HealAbilityEntry);
}

void ASquadController::ExecuteHealCommand(AActor* TargetActor)
{
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdHeal);
	}
	EnsureSquadUnitsValid();
	ASquadUnit* Patient = GetHealPatientFromTarget(TargetActor);
	bM_IsStartingHealOrder = true;
	for (UMedicComponent* MedicComponent : GetMedicComponentsOfSquad())
	{
		MedicComponent->StartOrderedHeal(Patient);
	}
	bM_IsStartingHealOrder = false;
	if (not GetHasMedicOnHealOrder())
	{
		// No medics, or nobody of the target's squad is an injured ally outside a vehicle.
		DoneExecutingCommand(EAbilityID::IdHeal);
		return;
	}
	SetHealAbilityCardSubtype(EHealAbilityType::HealingDisabled);
}

void ASquadController::TerminateHealCommand()
{
	for (UMedicComponent* MedicComponent : GetMedicComponentsOfSquad())
	{
		MedicComponent->StopHealing();
	}
	SetHealAbilityCardSubtype(EHealAbilityType::HealingActive);
}

void ASquadController::ExecuteCancelHealCommand()
{
	// Otherwise the medics, idle again, would walk straight back to the patients they were told to leave.
	for (UMedicComponent* MedicComponent : GetMedicComponentsOfSquad())
	{
		MedicComponent->SuppressAutoHealUntilNextCommand();
	}
	if (GetActiveCommandID() == EAbilityID::IdHeal)
	{
		DoneExecutingCommand(EAbilityID::IdHeal);
	}
}

void ASquadController::OnMedicFinishedOrderedHeal()
{
	const bool bIsHealOrderRunning = GetActiveCommandID() == EAbilityID::IdHeal && not bM_IsStartingHealOrder;
	if (not bIsHealOrderRunning || GetHasMedicOnHealOrder())
	{
		return;
	}
	DoneExecutingCommand(EAbilityID::IdHeal);
}

void ASquadController::ExecuteEnterCoverAndHoldCommand()
{
	constexpr float SettledCheckIntervalSeconds = 0.25f;
	constexpr float MaximumOrderSeconds = 20.0f;
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdEnterCoverAndHold);
	}
	EnsureSquadUnitsValid();
	// Copied: a unit that starts its walk can call back into the squad.
	const TArray<ASquadUnit*> SquadUnits = M_TSquadUnits;
	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (IsValid(SquadUnit))
		{
			SquadUnit->TryEnterNearbyCoverOnOrder();
		}
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		DoneExecutingCommand(EAbilityID::IdEnterCoverAndHold);
		return;
	}
	M_EnterCoverAndHoldDeadlineWorldSeconds = World->GetTimeSeconds() + MaximumOrderSeconds;
	TWeakObjectPtr<ASquadController> WeakThis(this);
	FTimerDelegate SettledCheckDelegate;
	SettledCheckDelegate.BindLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->UpdateEnterCoverAndHoldOrder();
		}
	});
	World->GetTimerManager().SetTimer(
		M_EnterCoverAndHoldTimer,
		SettledCheckDelegate,
		SettledCheckIntervalSeconds,
		true);
}

void ASquadController::UpdateEnterCoverAndHoldOrder()
{
	if (GetActiveCommandID() != EAbilityID::IdEnterCoverAndHold)
	{
		StopEnterCoverAndHoldTimer();
		return;
	}
	const UWorld* World = GetWorld();
	const bool bIsPastDeadline = not IsValid(World) ||
		World->GetTimeSeconds() >= M_EnterCoverAndHoldDeadlineWorldSeconds;
	if (GetIsAnySquadUnitOnItsWayIntoCover() && not bIsPastDeadline)
	{
		return;
	}
	// Soldiers that found no cover hold where they stand.
	SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
	DoneExecutingCommand(EAbilityID::IdEnterCoverAndHold);
}

bool ASquadController::GetIsAnySquadUnitOnItsWayIntoCover() const
{
	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (IsValid(SquadUnit) && SquadUnit->GetIsOnItsWayIntoCover())
		{
			return true;
		}
	}
	return false;
}

void ASquadController::TerminateEnterCoverAndHoldCommand()
{
	// An order that is replaced before the squad settled does not change its stance.
	StopEnterCoverAndHoldTimer();
}

void ASquadController::StopEnterCoverAndHoldTimer()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_EnterCoverAndHoldTimer);
	}
}

void ASquadController::OnCommandExecutionStarting(const EAbilityID AbilityStarting)
{
	for (UMedicComponent* MedicComponent : GetMedicComponentsOfSquad())
	{
		MedicComponent->OnSquadCommandStarting(AbilityStarting);
	}
}

void ASquadController::ExecuteThrowGrenadeCommand(const FVector TargetLocation,
                                                  const EGrenadeAbilityType GrenadeAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UGrenadeComponent* GrenadeComponent = FAbilityHelpers::GetGrenadeAbilityCompOfType(
		GrenadeAbilityType, this);
	if (not IsValid(GrenadeComponent))
	{
		DoneExecutingCommand(EAbilityID::IdThrowGrenade);
		return;
	}
	M_ActiveGrenadeAbilityType = GrenadeAbilityType;
	GrenadeComponent->ExecuteThrowGrenade(TargetLocation);
}

void ASquadController::TerminateThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType)
{
	UGrenadeComponent* GrenadeComponent = FAbilityHelpers::GetGrenadeAbilityCompOfType(
		GrenadeAbilityType, this);
	if (not IsValid(GrenadeComponent))
	{
		return;
	}
	GrenadeComponent->TerminateThrowGrenade();
}

void ASquadController::ExecuteCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType)
{
	UGrenadeComponent* GrenadeComponent = FAbilityHelpers::GetGrenadeAbilityCompOfType(
		GrenadeAbilityType, this);
	if (not IsValid(GrenadeComponent))
	{
		DoneExecutingCommand(EAbilityID::IdCancelThrowGrenade);
		return;
	}
	GrenadeComponent->CancelThrowGrenade();
	DoneExecutingCommand(EAbilityID::IdCancelThrowGrenade);
}

void ASquadController::TerminateCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType)
{
}

void ASquadController::ExecuteAimAbilityCommand(const FVector TargetLocation, const EAimAbilityType AimAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, this);
	if (not IsValid(AimAbilityComponent))
	{
		DoneExecutingCommand(EAbilityID::IdAimAbility);
		return;
	}
	AimAbilityComponent->ExecuteAimAbility(TargetLocation);
}

void ASquadController::TerminateAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
	UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, this);
	if (not IsValid(AimAbilityComponent))
	{
		return;
	}
	AimAbilityComponent->TerminateAimAbility();
}

void ASquadController::ExecuteCancelAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
	UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, this);
	if (IsValid(AimAbilityComponent))
	{
		AimAbilityComponent->ExecuteCancelAimAbility();
	}
	StopMovement();
	DoneExecutingCommand(EAbilityID::IdCancelAimAbility);
}

void ASquadController::TerminateCancelAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
}

void ASquadController::ExecuteEnterCargoCommand(AActor* CarrierActor)
{
	// Start the cargo enter flow on the component. This will:
	// - validate the target cargo
	// - path the squad to the closest entrance with Ability = IdEnterCargo
	// - when all units finish that move, call UCargoSquad::OnEnterCargo_MoveToEntranceCompleted(),
	//   which seats/attaches everyone and calls DoneExecutingCommand(IdEnterCargo).
	if (!IsValid(CargoSquad))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "CargoSquad", "ASquadController::ExecuteEnterCargoCommand");
		DoneExecutingCommand(EAbilityID::IdEnterCargo);
		return;
	}
	M_UnitsCompletedCommand = 0; // we count unit move completions for IdEnterCargo
	CargoSquad->ExecuteEnterCargo(CarrierActor);
}

void ASquadController::TerminateEnterCargoCommand()
{
	// If the queue is cleared or the command is interrupted, make sure any in-flight
	// "move to entrance" is stopped. We do NOT force an exit here; if the squad already
	// boarded, the command has finished and Terminate is a no-op (consistent with other abilities).
	StopBehaviourTree();
	StopMovement();
	// Note: Do not call ExitCargoImmediate() here; termination must not undo the result.
	// (If you need a "cancel boarding" behavior later, expose one on UCargoSquad and gate it here.)
}

void ASquadController::ExecuteManAbandonedTeamWeaponCommand(AActor* TeamWeaponActor)
{
	ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(TeamWeaponActor);
	if (not IsValid(TeamWeapon))
	{
		DoneExecutingCommand(EAbilityID::IdManAbandonedTeamWeapon);
		return;
	}

	if (not TeamWeapon->GetIsAbandoned())
	{
		DoneExecutingCommand(EAbilityID::IdManAbandonedTeamWeapon);
		return;
	}

	M_UnitsCompletedCommand = 0;
	M_TargetManAbandonedTeamWeaponState.M_TargetTeamWeapon = TeamWeapon;
	M_TargetManAbandonedTeamWeaponState.bM_IsBusyManningTeamWeapon = false;

	const float DistanceToTeamWeapon = GetDistanceToActor(TeamWeapon);
	if (DistanceToTeamWeapon > DeveloperSettings::GamePlay::Navigation::SquadUnitWeaponPickupDistance)
	{
		GeneralMoveToForAbility(TeamWeapon->GetActorLocation(), EAbilityID::IdManAbandonedTeamWeapon);
		return;
	}

	CheckCloseEnoughToManAbandonedTeamWeaponAnyway();
}

void ASquadController::TerminateManAbandonedTeamWeaponCommand()
{
	M_TargetManAbandonedTeamWeaponState.Reset();
}

void ASquadController::CheckCloseEnoughToManAbandonedTeamWeaponAnyway()
{
	ATeamWeapon* TargetTeamWeapon = M_TargetManAbandonedTeamWeaponState.M_TargetTeamWeapon;
	if (not IsValid(TargetTeamWeapon) || M_TargetManAbandonedTeamWeaponState.bM_IsBusyManningTeamWeapon)
	{
		return;
	}

	if (GetDistanceToActor(TargetTeamWeapon) > DeveloperSettings::GamePlay::Navigation::SquadUnitWeaponPickupDistance)
	{
		return;
	}

	M_TargetManAbandonedTeamWeaponState.bM_IsBusyManningTeamWeapon = true;
	if (not TryRemanAbandonedTeamWeapon(TargetTeamWeapon))
	{
		DoneExecutingCommand(EAbilityID::IdManAbandonedTeamWeapon);
		return;
	}

	DoneExecutingCommand(EAbilityID::IdManAbandonedTeamWeapon);
}

void ASquadController::ExecuteExitCargoCommand()
{
	// Explicit player command: exit immediately and mark command done from the component.
	if (!IsValid(CargoSquad))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "CargoSquad", "ASquadController::ExecuteExitCargoCommand");
		DoneExecutingCommand(EAbilityID::IdExitCargo);
		return;
	}
	CargoSquad->ExecuteExitCargo_Explicit();
}

void ASquadController::TerminateExitCargoCommand()
{
	// Nothing to clean up; exit is instantaneous and already handled by UCargoSquad.
}


void ASquadController::StopBehaviourTree()
{
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit) || not SquadUnit->GetIsValidAISquadUnit())
		{
			continue;
		}
		UBrainComponent* BrainComp = SquadUnit->M_AISquadUnit->GetBrainComponent();
		if (BrainComp)
		{
			BrainComp->StopLogic("Command Terminated");
		}
	}
}

void ASquadController::StopMovement()
{
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit) && SquadUnit->GetIsValidAISquadUnit())
		{
			SquadUnit->M_AISquadUnit->StopMovement();
		}
	}
}

void ASquadController::HandleRetreatCommandStart()
{
	SetSquadUnitsCanBeSelected(false);
	if (GetIsValidPlayerController())
	{
		PlayerController->RemoveSquadFromSelectionAndUpdateUI(this);
	}
}

void ASquadController::HandleRetreatCommandCleanup()
{
	if (GetIsValidBehaviourComponent())
	{
		BehaviourComponent->RemoveBehaviour(USquadRetreatBehaviour::StaticClass());
	}
	SetSquadUnitsCanBeSelected(true);
}

void ASquadController::SetSquadUnitsCanBeSelected(const bool bCanBeSelected)
{
	EnsureSquadUnitsValid();
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(SquadUnit))
		{
			continue;
		}

		// A body stays unselectable, also when its squad's retreat ends while it is still being taken out.
		if (bCanBeSelected && not SquadUnit->IsUnitAlive())
		{
			continue;
		}
		USelectionComponent* SelectionComponent = SquadUnit->GetSelectionComponent();
		if (not IsValid(SelectionComponent))
		{
			continue;
		}
		SelectionComponent->SetCanBeSelected(bCanBeSelected);
	}
}

void ASquadController::StartPickupWeapon(AWeaponPickup* TargetWeaponItem)
{
	// A client takes no weapon from the map: the pickup stays until the host removes it.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// TargetWeaponItem == pickup item saved at this squad controller has already been checked at the item itself.
	if (not GetIsValidRTSComponent() || not GetIsValidWeaponPickup(TargetWeaponItem))
	{
		return;
	}

	if (not IsPickupWeaponCommandActive(TargetWeaponItem))
	{
		return;
	}

	TObjectPtr<ASquadUnit> SquadUnitWithLowestWeaponValue = FindSquadUnitWithLowestWeaponValueForPickup();
	if (not SquadUnitWithLowestWeaponValue)
	{
		// todo in game visual feedback that no unit can pick up the weapon.
		RTSFunctionLibrary::ReportError("No squad unit found with place for a second weapon on squad " + GetName());
		return;
	}

	// Calls Destroy and SetItemDisabled on the pick up to make sure only this unit can pick it up.
	SquadUnitWithLowestWeaponValue->StartPickupWeapon(TargetWeaponItem);
	PlayPickupSound(SquadUnitWithLowestWeaponValue);
	FRTSNetCue Cue;
	Cue.Kind = ERTSNetCue::WeaponPickedUp;
	FRTSNetCues::Note(*this, Cue, ERTSNetCueAudience::Seers, true);
	OnWeaponPickup.Broadcast();
}

void ASquadController::PlayPickupSound(const ASquadUnit* SquadUnit) const
{
	if (not IsValid(PickupSoundSettings.PickupSound))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	const FVector SoundLocation = IsValid(SquadUnit) ? SquadUnit->GetActorLocation() : GetActorLocation();
	UGameplayStatics::SpawnSoundAtLocation(World,
	                                       PickupSoundSettings.PickupSound,
	                                       SoundLocation,
	                                       FRotator::ZeroRotator,
	                                       1.0f,
	                                       1.0f,
	                                       0.0f,
	                                       PickupSoundSettings.PickupSoundAttenuation,
	                                       PickupSoundSettings.PickupSoundConcurrency);
}

bool ASquadController::GetIsValidWeaponPickup(AWeaponPickup* TargetWeaponItem) const
{
	if (not IsValid(TargetWeaponItem))
	{
		return false;
	}

	return TargetWeaponItem->EnsurePickupInitialized();
}

bool ASquadController::IsPickupWeaponCommandActive(const AWeaponPickup* TargetWeaponItem) const
{
	const EAbilityID CurrentAbility = M_UnitCommandData->GetCurrentlyActiveCommandType();
	if (CurrentAbility == EAbilityID::IdPickupItem)
	{
		return true;
	}

	const FString ItemName = IsValid(TargetWeaponItem) ? TargetWeaponItem->GetName() : "null";
	RTSFunctionLibrary::ReportError(
		"Pickup item of name: " + ItemName + " is not the current command type for squad: " + GetName() +
		"\n But did trigger a StartPickupWeapon!");
	return false;
}

TObjectPtr<ASquadUnit> ASquadController::FindSquadUnitWithLowestWeaponValueForPickup()
{
	TObjectPtr<ASquadUnit> SquadUnitWithLowestWeaponValue = nullptr;
	int32 LowestWeaponValue = TNumericLimits<int32>::Max();
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not CanSquadUnitPickupWeapon(SquadUnit))
		{
			continue;
		}

		const int32 WeaponValue = GetWeaponValueForSquadUnit(SquadUnit);
		if (WeaponValue >= LowestWeaponValue)
		{
			continue;
		}

		LowestWeaponValue = WeaponValue;
		SquadUnitWithLowestWeaponValue = SquadUnit;
	}

	return SquadUnitWithLowestWeaponValue;
}

bool ASquadController::CanSquadUnitPickupWeapon(ASquadUnit* SquadUnit) const
{
	if (not GetIsValidSquadUnit(SquadUnit))
	{
		return false;
	}

	bool bHasValidSecondaryWeaponComponent = false;
	const bool bHasSecondaryWeapon = SquadUnit->GetHasSecondaryWeapon(bHasValidSecondaryWeaponComponent);
	if (not bHasValidSecondaryWeaponComponent)
	{
		return false;
	}

	if (bHasSecondaryWeapon)
	{
		return false;
	}

	if (SquadUnit->bM_IsSwitchingWeapon)
	{
		RTSFunctionLibrary::PrintString(
			"Skipped unit for pickup as the unit is busy with switching weapons!!!.", FColor::Red);
		return false;
	}

	return true;
}

int32 ASquadController::GetWeaponValueForSquadUnit(const ASquadUnit* SquadUnit) const
{
	if (not GetIsValidSquadUnit(SquadUnit))
	{
		return TNumericLimits<int32>::Max();
	}

	const UWeaponState* WeaponState = SquadUnit->GetWeaponState();
	if (not IsValid(WeaponState))
	{
		RTSFunctionLibrary::ReportError(
			"Squad unit weapon state invalid when selecting pickup target for squad: " + GetName());
		return TNumericLimits<int32>::Max();
	}

	return Global_GetWeaponValue(WeaponState->GetRawWeaponData().WeaponName);
}

bool ASquadController::ExeScav_EnsureValidObj(const AScavengeableObject* ScavengeableObject)
{
	if (not IsValid(ScavengeableObject))
	{
		RTSFunctionLibrary::ReportError("Invalid target for scavenging in ASquadController::ExecuteScavengeObject");
		return false;
	}
	if (!ScavengeableObject->GetCanScavenge())
	{
		Debug_Scavenging("Scavengable object is not valid for scavenging: " + ScavengeableObject->GetName());
		return false;
	}
	Debug_Scavenging("Squad set to scavenge object: " + ScavengeableObject->GetName());
	return true;
}


void ASquadController::StartScavengeObject(AScavengeableObject* ScavengeableObject)
{
	if (!IsValid(ScavengeableObject) || !ScavengeableObject->GetCanScavenge())
	{
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	// A client starts no scavenging and does not disable the object for others: the order ends as for an object
	// that cannot be scavenged.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	M_TargetScavengeState.bIsBusyScavenging = true;

	ScavengeableObject->SetIsScavengeEnabled(false);
	// Remove any invalid units.
	EnsureSquadUnitsValid();

	TArray<ASquadUnit*> ScavengingUnits = M_TSquadUnits;
	// Get scavenge positions from the scavengeable object
	TArray<FVector> ScavengeLocations = ScavengeableObject->GetScavengePositions(ScavengingUnits.Num());

	// Assign locations to units
	for (int32 i = 0; i < ScavengingUnits.Num(); ++i)
	{
		ASquadUnit* SquadUnit = ScavengingUnits[i];

		if (SquadUnit->GetHasValidScavengerComp())
		{
			FVector ScavengeLocation = ScavengeLocations.IsValidIndex(i)
				                           ? ScavengeLocations[i]
				                           : ScavengeLocations.Last();

			UScavengerComponent* ScavengerComp = SquadUnit->GetScavengerComponent();
			ScavengerComp->SetScavengeState(EScavengeState::MoveToScavengeLocation);
			SquadUnit->ExecuteMoveToSelfPathFinding(ScavengeLocation, EAbilityID::IdScavenge, false);
			// Teleports in two seconds.
			ScavengerComp->TeleportAndRotateAtScavSocket(ScavengeLocation);
		}
	}
}

void ASquadController::ExeScav_StartOrMoveToScavObj(AScavengeableObject* ScavengeableObject,
                                                    const FVector& SquadUnitLocation)
{
	const float DistanceToObject = GetDistanceToActor(ScavengeableObject);
	if (DistanceToObject <= DeveloperSettings::GamePlay::Navigation::SquadUnitScavengeDistance)
	{
		if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Squad is close enough to scavenge object, instant scavenge!",
			                                FColor::Red);
		}
		StartScavengeObject(ScavengeableObject);
	}
	else
	{
		// Move to closest scavenge location socket with respect to one of the units in the squad.
		GeneralMoveToForAbility(ScavengeableObject->GetScavLocationClosestToPosition(SquadUnitLocation),
		                        EAbilityID::IdScavenge);
	}
}

FVector ASquadController::GetOwnerLocation() const
{
	return GetActorLocation();
}

FString ASquadController::GetOwnerName() const
{
	return GetName();
}

AActor* ASquadController::GetOwnerActor()
{
	return this;
}

void ASquadController::OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing)
{
}

void ASquadController::InitSquadData_InitExperienceComponent()
{
	if (not EnsureValidExperienceComponent() || not GetIsValidRTSComponent())
	{
		return;
	}
	FTrainingOption UnitTypeAndSubType;
	UnitTypeAndSubType.UnitType = RTSComponent->GetUnitType();
	UnitTypeAndSubType.SubtypeValue = RTSComponent->GetUnitSubType();

	ExperienceComponent->InitExperienceComponent(
		this,
		UnitTypeAndSubType,
		RTSComponent->GetOwningPlayer());
}


FVector ASquadController::FindNavigablePointNear(const FVector& Location, const float Radius) const
{
	if (!GetWorld())
	{
		return Location;
	}

	const UNavigationSystemV1* NavSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!NavSystem)
	{
		return Location;
	}

	FNavLocation NavLocation;
	if (NavSystem->GetRandomPointInNavigableRadius(Location, Radius, NavLocation))
	{
		return NavLocation.Location;
	}
	return Location;
}

void ASquadController::EnsureSquadUnitsValid()
{
	M_TSquadUnits.RemoveAllSwap([](ASquadUnit* U) { return !IsValid(U); });
}

FVector ASquadController::FindIdealSpawnLocation()
{
	// Use the next grid point as the initial location
	const FVector InitialLocation = FindIdealSpawnLocation_GetNextGridPoint();
	FVector IdealSpawnLocation = InitialLocation;

	// Attempt to project the initial location onto the navmesh within a 200x200x200 radius
	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld());
	if (NavSys)
	{
		FNavLocation ProjectedLocation;
		const FVector ProjectionExtent(20.f, 20.f, 200.f);

		if (NavSys->ProjectPointToNavigation(InitialLocation, ProjectedLocation, ProjectionExtent))
		{
			// Successfully projected onto navmesh
			return ProjectedLocation.Location;
		}
		// A grid point more than 2 m from the navmesh (squad placed above or below the ground) is out of reach of the
		// tight search, and the traces below only look down to the grid point, so its units spawned in the air at the
		// fallback. Search further up and down first (2026-11-20 Shipping runs: fallback spawns 16 -> 3 over all maps).
		constexpr float WideProjectionHalfHeight = 1500.f;
		const FVector WideProjectionExtent(ProjectionExtent.X, ProjectionExtent.Y, WideProjectionHalfHeight);
		if (NavSys->ProjectPointToNavigation(InitialLocation, ProjectedLocation, WideProjectionExtent))
		{
			return ProjectedLocation.Location;
		}
	}

	// If NavMesh projection failed, perform a visibility trace from 250 units above the initial location down to the initial position
	const FVector TraceStart = InitialLocation + FVector(0.f, 0.f, 250.f);
	const FVector TraceEnd = InitialLocation;

	FHitResult HitResult;
	FCollisionQueryParams CollisionParams;
	CollisionParams.AddIgnoredActor(this);

	const bool bHit = GetWorld()->LineTraceSingleByChannel(
		HitResult,
		TraceStart,
		TraceEnd,
		ECC_Visibility,
		CollisionParams
	);

	if (bHit)
	{
		// Successfully hit something; use the hit location plus 50 units in Z
		const FVector SpawnLocation = HitResult.Location + FVector(0.f, 0.f, 50.f);
		return SpawnLocation;
	}
	RTSFunctionLibrary::PrintString(TEXT("Visibility trace failed."), FColor::Red);

	// The grid point can lie deeper under the ground than both searches reach (a spawn location set below the
	// terrain, e.g. the Soviet Mosin/PTRS squad of Ger_FirstMission 3.5 m under a hill): the fallback above it would
	// still be inside the landscape and the units would fall through the world. Stand on the landscape over it.
	FHitResult LandscapeHit;
	const FVector LandscapeTraceStart = InitialLocation + FVector(
		0.f, 0.f, SquadControllerParachuteStatics::GroundTraceHalfHeight);
	if (GetWorld()->LineTraceSingleByChannel(LandscapeHit, LandscapeTraceStart, InitialLocation,
	                                         COLLISION_TRACE_LANDSCAPE, CollisionParams))
	{
		return LandscapeHit.ImpactPoint + FVector(0.f, 0.f, 50.f);
	}

	// If both methods fail, fall back to initial location plus 100 units in Z
	IdealSpawnLocation += FVector(0.f, 0.f, 100.f);
	RTSFunctionLibrary::PrintString(TEXT("Using fallback spawn location."), FColor::Yellow);
	return IdealSpawnLocation;
}


void ASquadController::BeginReinforcementSpawnGrid(const FVector& OriginLocation)
{
	StartGeneratingSpawnLocations(OriginLocation);
}

FVector ASquadController::GetNextReinforcementSpawnLocation()
{
	return FindIdealSpawnLocation();
}

void ASquadController::RegisterReinforcedUnit(ASquadUnit* ReinforcedUnit)
{
	if (not IsValid(ReinforcedUnit))
	{
		RTSFunctionLibrary::ReportError(TEXT("Attempted to register invalid reinforced unit."
			"\nASquadController::RegisterReinforcedUnit"));
		return;
	}
	if (M_TSquadUnits.Contains(ReinforcedUnit))
	{
		return;
	}
	M_TSquadUnits.Add(ReinforcedUnit);
	ApplyVeterancyCamoToSquadUnit(ReinforcedUnit);
	UpdateReinforcementAvailability();
}

void ASquadController::AddJoiningSquadUnit(ASquadUnit& Joiner)
{
	const bool bIsSelected = GetHasSelectedSquadUnit();
	BeginReinforcementSpawnGrid(GetActorLocation());
	const FVector BesideSquad = GetNextReinforcementSpawnLocation();

	MatchSoldierToSquadOwner(&Joiner);
	Joiner.SetSquadController(this);
	Joiner.OnSquadSpawned(false, 0.f, Joiner.GetActorLocation());
	RegisterReinforcedUnit(&Joiner);
	OnSquadFullyReinforced();

	// The re-init counts the living only; the places that stay empty must still show as lost health.
	const int32 NumEmptyPlaces = IsValid(SquadReinforcement)
		                             ? SquadReinforcement->GetExpectedSquadUnitCount() - M_TSquadUnits.Num()
		                             : 0;
	if (NumEmptyPlaces > 0 && IsValid(SquadHealthComponent) && IsValid(Joiner.HealthComponent))
	{
		SquadHealthComponent->InitializeFullSquadMax(
			SquadHealthComponent->GetMaxHealth() + NumEmptyPlaces * Joiner.HealthComponent->GetMaxHealth());
	}
	UpdateSquadWeaponIcon();
	if (USelectionComponent* const Selection = Joiner.GetSelectionComponent(); bIsSelected && IsValid(Selection))
	{
		Selection->SetUnitSelected();
	}

	const EAbilityID Order = GetActiveCommandID();
	if (Order == EAbilityID::IdPDMerge)
	{
		Joiner.HoldPDMergePosition();
		return;
	}
	if (Order == EAbilityID::IdMove)
	{
		// Goes where a walking mate goes, and reports his own arrival like him.
		for (const ASquadUnit* const Mate : M_TSquadUnits)
		{
			if (Mate == &Joiner || not GetIsValidSquadUnit(Mate) || Mate->GetActiveCommand() != EAbilityID::IdMove
				|| not Mate->GetIsPathFollowingActive() || not IsValid(Mate->M_AISquadUnit)
				|| not IsValid(Mate->M_AISquadUnit->GetPathFollowingComponent()))
			{
				continue;
			}
			Joiner.ExecuteMoveToSelfPathFinding(
				Mate->M_AISquadUnit->GetPathFollowingComponent()->GetPathDestination(), EAbilityID::IdMove);
			return;
		}
	}
	if (Order != EAbilityID::IdIdle)
	{
		// He has no part in this order, so it must not wait for him; the next one includes him.
		M_UnitsCompletedCommand++;
	}
	Joiner.MoveToEvasionLocation(BesideSquad);
}

void ASquadController::ApplyVeterancyCamoToSquadUnits(const int32 Level)
{
	for (ASquadUnit* const SquadUnit : GetSquadUnitsChecked())
	{
		FRTS_VeterancyCamo::ApplyForLevel(SquadUnit, Level);
	}
}

void ASquadController::ApplyVeterancyCamoToSquadUnit(ASquadUnit* SquadUnit) const
{
	if (not IsValid(ExperienceComponent))
	{
		return;
	}
	FRTS_VeterancyCamo::ApplyForLevel(SquadUnit, ExperienceComponent->GetCurrentLevel());
}

ASquadUnit* ASquadController::SpawnHostDrivenSoldierPuppet(UClass* SoldierClass, const FVector& Location,
                                                           const uint8 OwningPlayer)
{
	const bool bIsSoldierClass = SoldierClass != nullptr && SoldierClass->IsChildOf(ASquadUnit::StaticClass());
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not bIsSoldierClass)
	{
		return nullptr;
	}
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}
	// Deferred: the soldier's own setup (BeginPlay) must already know that it is a puppet and whose it is.
	const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
	ASquadUnit* const Puppet = World->SpawnActorDeferred<ASquadUnit>(
		SoldierClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (not IsValid(Puppet))
	{
		return nullptr;
	}
	Puppet->SetIsHostDrivenPuppet(true);
	// The client's copy of the squad may not know its owner: the host named it. A soldier class that only gets
	// its owner component while it finishes spawning takes the owner right after, through the same owner change
	// a host soldier of another player's squad goes through (it moves the unit count and the collision marks).
	const bool bHasOwner = FRTSPlayers::IsValidPlayer(OwningPlayer);
	URTSComponent* const PuppetRTS = Puppet->FindComponentByClass<URTSComponent>();
	if (bHasOwner && PuppetRTS != nullptr)
	{
		PuppetRTS->SetOwningPlayerRuntime(OwningPlayer);
	}
	SpawnHostDrivenSoldierPuppet_StopOverlapEvents(*Puppet);
	Puppet->FinishSpawning(SpawnTransform);
	if (not IsValid(Puppet))
	{
		return nullptr;
	}
	if (bHasOwner)
	{
		// Does nothing when the owner was set above; a soldier whose owner component only exists now gets it here.
		FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Puppet, OwningPlayer);
	}
	// Again: the soldier's setup creates and configures bodies of its own.
	SpawnHostDrivenSoldierPuppet_StopOverlapEvents(*Puppet);
	// In the list first: what the soldier sets up for its squad asks for its place in it.
	M_TSquadUnits.Add(Puppet);
	Puppet->SetSquadController(this);
	if (FRTSNetHostEvents::Enabled(World))
	{
		InitSquadData_SetupSquadHealthAggregation();
		if (IsValid(SquadHealthComponent))
		{
			SquadHealthComponent->NetCopy_KeepHostTotals();
		}
		NetCopy_ApplyTargetIcon(*Puppet);
		if (M_NetLevel != INDEX_NONE)
		{
			FRTS_VeterancyCamo::ApplyForLevel(Puppet, M_NetLevel);
		}
		if (auto* const Weapon = Puppet->GetInfantryWeapon(); IsValid(Weapon))
		{
			Weapon->SetupOwner(Puppet);
		}
		UpdateSquadWeaponIcon();
	}
	return Puppet;
}

void ASquadController::SpawnHostDrivenSoldierPuppet_StopOverlapEvents(ASquadUnit& Puppet)
{
	// The host decides what a soldier walks into (trigger areas, pickups, crush and cover volumes). A puppet is
	// placed where the host says, so its bodies must not fire overlap handlers on the client. Cursor and
	// selection traces ask the bodies' query collision and channel responses, which stay as they are.
	TInlineComponentArray<UPrimitiveComponent*> Bodies(&Puppet);
	for (UPrimitiveComponent* const Body : Bodies)
	{
		Body->SetGenerateOverlapEvents(false);
	}
}

void ASquadController::RemoveHostDrivenSoldierPuppet(ASquadUnit* Puppet)
{
	const bool bIsPuppetOfClient = IsValid(Puppet) && Puppet->GetIsHostDrivenPuppet()
		&& FRTSNetRole::GetIsConnectedClient(*this);
	if (not bIsPuppetOfClient)
	{
		return;
	}
	NetCopy_LeaveRoster(Puppet);
	Puppet->Destroy();
}

void ASquadController::MatchSoldierToSquadOwner(ASquadUnit* Soldier) const
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	const uint8 SquadOwner = RTSComponent->GetOwningPlayer();
	if (not FRTSPlayers::IsValidPlayer(SquadOwner))
	{
		// A squad without a real owner (unset, neutral) leaves its soldiers as their Blueprint made them.
		return;
	}
	FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, SquadOwner);
}

void ASquadController::OnSquadFullyReinforced()
{
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState)
	{
		return;
	}
	FSquadData SquadData = GameState->GetSquadDataOfPlayer(
		RTSComponent->GetOwningPlayer(),
		RTSComponent->GetSubtypeAsSquadSubtype());
	M_StressTolerance = SquadData.StressTolerance;
	InitSquadData_SetValues(SquadData.MaxWalkSpeedCms,
	                        SquadData.MaxAcceleration, SquadData.MaxHealth, SquadData.VisionRadius,
	                        RTSComponent->GetSubtypeAsSquadSubtype(), SquadData.ResistancesAndDamageMlt);
	// After units are fully valid and any BP HP tweaks have run
	InitSquadData_SetupSquadHealthAggregation();
	// Lets behaviours (veterancy weapon bonuses) reach the weapons of the new soldiers.
	OnSquadReinforcementDataApplied.Broadcast();
}

namespace SquadFieldKitSoldierSettings
{
	// How often a squad that is still loading or sits inside cargo checks again whether its kit soldier can join.
	constexpr float RetryIntervalSeconds = 1.f;
}

void ASquadController::AddFieldKitSoldier(const TSoftClassPtr<ASquadUnit>& SoldierClass)
{
	if (bM_HasFieldKitSoldier)
	{
		return;
	}
	if (SoldierClass.IsNull())
	{
		RTSFunctionLibrary::ReportError(TEXT("Field kit soldier class is not set.")
			TEXT("\nASquadController::AddFieldKitSoldier"));
		return;
	}
	bM_HasFieldKitSoldier = true;
	M_FieldKitSoldierClass = SoldierClass;
	TrySpawnFieldKitSoldier();
}

void ASquadController::TrySpawnFieldKitSoldier()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	const bool bIsInsideCargo = IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
	if (not GetIsSquadFullyLoadedAndInitialized() || bIsInsideCargo)
	{
		// A soldier spawned now would stand outside the vehicle or miss the squad data; try again shortly.
		World->GetTimerManager().SetTimer(M_FieldKitSoldierTimer, this, &ASquadController::TrySpawnFieldKitSoldier,
		                                  SquadFieldKitSoldierSettings::RetryIntervalSeconds, false);
		return;
	}
	if (GetSquadUnitsCount() <= 0)
	{
		return;
	}
	if (M_FieldKitSoldierClass.IsValid())
	{
		OnFieldKitSoldierClassLoaded();
		return;
	}
	UAssetManager::GetStreamableManager().RequestAsyncLoad(
		M_FieldKitSoldierClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateUObject(this, &ASquadController::OnFieldKitSoldierClassLoaded));
}

void ASquadController::OnFieldKitSoldierClassLoaded()
{
	const TSubclassOf<ASquadUnit> SoldierClass = M_FieldKitSoldierClass.Get();
	if (not SoldierClass)
	{
		RTSFunctionLibrary::ReportError(TEXT("Field kit soldier class failed to load: ")
			+ M_FieldKitSoldierClass.ToString() + TEXT("\nASquadController::OnFieldKitSoldierClassLoaded"));
		return;
	}
	SpawnFieldKitSoldier(SoldierClass);
}

void ASquadController::SpawnFieldKitSoldier(const TSubclassOf<ASquadUnit> SoldierClass)
{
	UWorld* World = GetWorld();
	if (not World || GetSquadUnitsCount() <= 0)
	{
		return;
	}
	const bool bIsInsideCargo = IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
	if (bIsInsideCargo)
	{
		// The squad boarded while the class loaded.
		TrySpawnFieldKitSoldier();
		return;
	}
	BeginReinforcementSpawnGrid(GetActorLocation());
	const FVector SpawnLocation = GetNextReinforcementSpawnLocation();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ASquadUnit* Soldier = World->SpawnActor<ASquadUnit>(SoldierClass, SpawnLocation, GetActorRotation(),
	                                                    SpawnParameters);
	if (not IsValid(Soldier))
	{
		RTSFunctionLibrary::ReportError(TEXT("Failed to spawn the field kit soldier.")
			TEXT("\nASquadController::SpawnFieldKitSoldier"));
		return;
	}
	MatchSoldierToSquadOwner(Soldier);
	Soldier->SetSquadController(this);
	Soldier->OnSquadSpawned(false, 0.f, SpawnLocation);
	RegisterReinforcedUnit(Soldier);
	if (GetIsValidSquadReinforcementComponent())
	{
		// Without this the roster still counts the old size: the kit soldier would never be reinforced.
		SquadReinforcement->AddExpectedSquadUnitClass(SoldierClass);
	}
	OnSquadFullyReinforced();
}

TObjectPtr<USquadReinforcementComponent> ASquadController::GetSquadReinforcementComponent() const
{
	if (not GetIsValidSquadReinforcementComponent())
	{
		return nullptr;
	}
	return SquadReinforcement;
}

bool ASquadController::GetIsValidGrenadeComponent() const
{
	if (IsValid(M_GrenadeComponent))
	{
		return true;
	}

	return false;
}


void ASquadController::StartGeneratingSpawnLocations(const FVector& GridOriginLocation)
{
	M_SpawnIndex = 0;
	M_GridOriginLocation = GridOriginLocation;
	M_GridSize = 250.0f;

	const float HalfGridSize = M_GridSize / 2.0f;
	const float MaxRandomOffset = M_GridSize * 0.33f;

	// Base offsets for the grid points
	const TArray<FVector> BaseOffsets = {
		FVector(-HalfGridSize, -HalfGridSize, 0.0f), // Bottom Left
		FVector(-HalfGridSize, HalfGridSize, 0.0f), // Top Left
		FVector(HalfGridSize, -HalfGridSize, 0.0f), // Bottom Right
		FVector(HalfGridSize, HalfGridSize, 0.0f), // Top Right
		FVector(0.0f, -HalfGridSize, 0.0f), // Middle Bottom
		FVector(-HalfGridSize, 0.0f, 0.0f), // Middle Left
		FVector(0.0f, HalfGridSize, 0.0f), // Middle Top
		FVector(HalfGridSize, 0.0f, 0.0f) // Middle Right
	};

	// Initialize M_Offsets with randomness
	M_Offsets.Empty();
	M_Offsets.Reserve(BaseOffsets.Num());

	for (const FVector& Offset : BaseOffsets)
	{
		FVector RandomizedOffset = Offset;

		// Add random offset to X and Y components
		const float RandomX = FMath::FRandRange(-MaxRandomOffset, MaxRandomOffset);
		const float RandomY = FMath::FRandRange(-MaxRandomOffset, MaxRandomOffset);

		RandomizedOffset.X += RandomX;
		RandomizedOffset.Y += RandomY;

		M_Offsets.Add(RandomizedOffset);
	}
}

FVector ASquadController::GetSpawnLocationForSquad() const
{
	if (M_SquadSpawnLocation.bIsSetByTrainer)
	{
		return M_SquadSpawnLocation.SpawnLocation;
	}
	return GetActorLocation();
}


FVector ASquadController::FindIdealSpawnLocation_GetNextGridPoint()
{
	if (not M_Offsets.IsValidIndex(M_SpawnIndex))
	{
		// Squads larger than the 8-point grid (and spawns before a grid exists) used to stack every remaining soldier
		// on the grid origin; they get points on a ring outside the grid instead.
		constexpr float GoldenAngleRadians = 2.39996323f;
		constexpr float ExtraRingRadiusFactor = 1.1f;
		const int32 ExtraIndex = FMath::Max(0, M_SpawnIndex - M_Offsets.Num());
		M_SpawnIndex++;
		const float Angle = ExtraIndex * GoldenAngleRadians;
		const float Radius = FMath::Max(M_GridSize, 1.f) * ExtraRingRadiusFactor;
		return M_GridOriginLocation + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
	}

	// Get the next offset from the precomputed offsets
	const FVector NextOffset = M_Offsets[M_SpawnIndex];
	M_SpawnIndex++;

	// Calculate the next grid point by adding the offset to the grid origin
	const FVector NextPoint = M_GridOriginLocation + NextOffset;
	return NextPoint;
}


FVector ASquadController::ProjectLocationOnNavMesh(const FVector& Location, const float Radius,
                                                   const bool bProjectInZDirection) const
{
	const float ProjectionRadius = Radius > 0 ? Radius : 200.f;
	const float ZDirectionRadius = bProjectInZDirection ? ProjectionRadius : 5.f;
	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld());
	if (not NavSys)
	{
		return Location;
	}
	FNavLocation ProjectedLocation;
	const FVector ProjectionExtent(ProjectionRadius, ProjectionRadius, ZDirectionRadius);

	if (NavSys->ProjectPointToNavigation(Location, ProjectedLocation, ProjectionExtent))
	{
		// Successfully projected onto navmesh
		return ProjectedLocation.Location;
	}
	return Location;
}

void ASquadController::UpdateControllerPositionToAverage()
{
	if (not GetIsSquadFullyLoaded())
	{
		return;
	}
	// Calculate the average position of all valid squad units
	FVector AveragePosition = FVector::ZeroVector;
	int32 ValidUnitCount = 0;

	for (const ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (IsValid(SquadUnit))
		{
			AveragePosition += SquadUnit->GetActorLocation();
			ValidUnitCount++;
		}
	}

	if (ValidUnitCount > 0)
	{
		AveragePosition /= ValidUnitCount;
		// Move the controller to the average position of the squad units
		SetActorLocation(AveragePosition);
	}
}

namespace SquadHealthBarAnchorSettings
{
	// Time the bar takes to glide to the next soldier when its soldier dies or is hidden.
	constexpr float SwitchBlendSeconds = 0.2f;
	// Below this distance (cm) the bar is not moved again.
	constexpr float MinMoveDistanceCm = 0.5f;
}

bool ASquadController::GetShouldAnchorHealthBarToSoldier() const
{
	return true;
}

void ASquadController::UpdateHealthBarAnchor(const float DeltaSeconds)
{
	if (not IsValid(SquadHealthComponent))
	{
		return;
	}
	UWidgetComponent* const HealthBarWidget = SquadHealthComponent->GetHealthBarWidgetComp();
	if (not IsValid(HealthBarWidget))
	{
		return;
	}
	if (not M_HealthBarAnchor.bM_HasCapturedOffset)
	{
		M_HealthBarAnchor.M_BarOffset = HealthBarWidget->GetRelativeLocation();
		M_HealthBarAnchor.bM_HasCapturedOffset = true;
	}
	// A guest's squad never finishes loading; this only runs there once the host's soldiers stand.
	const bool bHasSoldiers = GetIsSquadFullyLoaded() || FRTSNetRole::GetIsConnectedClient(*this);
	if (not GetShouldAnchorHealthBarToSoldier() || not bHasSoldiers)
	{
		ReleaseHealthBarAnchor(*HealthBarWidget);
		return;
	}
	if (not GetIsValidHealthBarAnchor(M_HealthBarAnchor.M_AnchorUnit.Get()))
	{
		SwitchHealthBarAnchor();
	}
	const ASquadUnit* const AnchorUnit = M_HealthBarAnchor.M_AnchorUnit.Get();
	if (not IsValid(AnchorUnit))
	{
		// Every soldier is hidden: the bar goes back to the squad centre.
		ReleaseHealthBarAnchor(*HealthBarWidget);
		return;
	}
	const FVector TargetLocation = AnchorUnit->GetActorLocation() + M_HealthBarAnchor.M_BarOffset;
	const FVector BarLocation = GetBlendedHealthBarLocation(TargetLocation, DeltaSeconds);
	M_HealthBarAnchor.M_LastBarLocation = BarLocation;
	M_HealthBarAnchor.bM_IsAnchored = true;
	// The controller moved this tick and carried the bar along; only skip when the bar already sits on its spot.
	if (HealthBarWidget->GetComponentLocation().Equals(BarLocation, SquadHealthBarAnchorSettings::MinMoveDistanceCm))
	{
		return;
	}
	HealthBarWidget->SetWorldLocation(BarLocation);
}

void ASquadController::SwitchHealthBarAnchor()
{
	ASquadUnit* const NewAnchor = FindHealthBarAnchorCandidate();
	M_HealthBarAnchor.M_AnchorUnit = NewAnchor;
	// Only glide when the bar was standing on a soldier; the first placement after spawning is immediate.
	if (not M_HealthBarAnchor.bM_IsAnchored || not IsValid(NewAnchor))
	{
		M_HealthBarAnchor.bM_IsBlending = false;
		return;
	}
	M_HealthBarAnchor.M_BlendStartLocation = M_HealthBarAnchor.M_LastBarLocation;
	M_HealthBarAnchor.M_BlendElapsedSeconds = 0.f;
	M_HealthBarAnchor.bM_IsBlending = true;
}

void ASquadController::ReleaseHealthBarAnchor(UWidgetComponent& HealthBarWidget)
{
	M_HealthBarAnchor.M_AnchorUnit = nullptr;
	M_HealthBarAnchor.bM_IsBlending = false;
	if (not M_HealthBarAnchor.bM_IsAnchored)
	{
		return;
	}
	M_HealthBarAnchor.bM_IsAnchored = false;
	HealthBarWidget.SetRelativeLocation(M_HealthBarAnchor.M_BarOffset);
}

bool ASquadController::GetIsValidHealthBarAnchor(const ASquadUnit* Candidate) const
{
	return IsValid(Candidate) && not Candidate->IsHidden() && M_TSquadUnits.Contains(Candidate);
}

ASquadUnit* ASquadController::FindHealthBarAnchorCandidate() const
{
	// The controller already stands on the squad centre this tick.
	const FVector SquadCentre = GetActorLocation();
	ASquadUnit* ClosestUnit = nullptr;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (not GetIsValidHealthBarAnchor(SquadUnit))
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared(SquadUnit->GetActorLocation(), SquadCentre);
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestUnit = SquadUnit;
		}
	}
	return ClosestUnit;
}

FVector ASquadController::GetBlendedHealthBarLocation(const FVector& TargetLocation, const float DeltaSeconds)
{
	if (not M_HealthBarAnchor.bM_IsBlending)
	{
		return TargetLocation;
	}
	M_HealthBarAnchor.M_BlendElapsedSeconds += DeltaSeconds;
	const float Alpha = M_HealthBarAnchor.M_BlendElapsedSeconds / SquadHealthBarAnchorSettings::SwitchBlendSeconds;
	if (Alpha >= 1.f)
	{
		M_HealthBarAnchor.bM_IsBlending = false;
		return TargetLocation;
	}
	return FMath::Lerp(M_HealthBarAnchor.M_BlendStartLocation, TargetLocation, FMath::SmoothStep(0.f, 1.f, Alpha));
}

void ASquadController::Debug_Scavenging(const FString& DebugMessage) const
{
	if constexpr (DeveloperSettings::Debugging::GScavenging_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(DebugMessage);
	}
}


void ASquadController::Debug_ItemPickup(const FString& DebugMessage) const
{
	if constexpr (DeveloperSettings::Debugging::GSquadUnit_SwitchPickUp_Weapons_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(DebugMessage);
	}
}

void ASquadController::InitSquadData()
{
	if (not M_SquadLoadingStatus.bM_HasFinishedLoading || M_SquadLoadingStatus.bM_HasInitializedData || not
		GetIsValidRTSComponent())
	{
		const FString RTSValid = GetIsValidRTSComponent() ? "true" : "false";
		RTSFunctionLibrary::ReportError("Attempting to initialize squad data before squad units have finished loading!"
			"Or data was already set or no valid rts comp!"
			"\n RTS Component valid: " + RTSValid +
			"\n SquadController: " + GetName());
		return;
	}
	EnsureSquadUnitsValid();
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState)
	{
		return;
	}
	FSquadData SquadData = GameState->GetSquadDataOfPlayer(
		RTSComponent->GetOwningPlayer(),
		RTSComponent->GetSubtypeAsSquadSubtype());
	M_StressTolerance = SquadData.StressTolerance;
	InitSquadData_SetValues(SquadData.MaxWalkSpeedCms,
	                        SquadData.MaxAcceleration, SquadData.MaxHealth, SquadData.VisionRadius,
	                        RTSComponent->GetSubtypeAsSquadSubtype(), SquadData.ResistancesAndDamageMlt);
	InitSquadData_SetAbilities(SquadData.Abilities);
	if (SquadData.Abilities.ContainsByPredicate([](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == EAbilityID::IdGrapple;
	}) && not FindComponentByClass<UGrappleComponent>())
	{
		NewObject<UGrappleComponent>(this)->RegisterComponent();
	}
	InitSquadData_InitExperienceComponent();
	// After units are fully valid and any BP HP tweaks have run
	InitSquadData_SetupSquadHealthAggregation();
	DamageSquadGameStart.ApplyStartDamageToSquad(M_TSquadUnits);
	// Notify callbacks set and future ones that the blueprint data is loaded on the squad controller.
	SquadDataCallbacks.SetDataLoaded(true);
	SquadDataCallbacks.OnSquadDataReady.Broadcast();
	M_SquadLoadingStatus.bM_HasInitializedData = true;
	CheckForUpgrades();
	if (not bM_HasBroadcastSquadFullyLoaded)
	{
		bM_HasBroadcastSquadFullyLoaded = true;
		OnSquadFullyLoaded.Broadcast(this);
	}
}

void ASquadController::InitSquadData_SetValues(const float MaxWalkSpeed, const float MaxAcceleration,
                                               const float MaxHealth, const float VisionRadius,
                                               const ESquadSubtype SquadSubtype,
                                               const FResistanceAndDamageReductionData& ResistanceData)
{
	EnsureSquadUnitsValid();
	// Researched health technologies and veterancy scale the data value; see M_TechMaxHealthMultiplier and
	// M_ExperienceMaxHealthMultiplier.
	const float TechAdjustedMaxHealth = MaxHealth * M_TechMaxHealthMultiplier * M_ExperienceMaxHealthMultiplier;
	const float ExperienceAdjustedWalkSpeed = MaxWalkSpeed * M_ExperienceWalkSpeedMultiplier;
	for (const auto EachSqUnit : M_TSquadUnits)
	{
		// Keeps a retreat, sprint, march or stress that is on the soldier right now.
		EachSqUnit->SetBaseMovementSpeed(ExperienceAdjustedWalkSpeed, MaxAcceleration);
		if (IsValid(EachSqUnit->HealthComponent))
		{
			EachSqUnit->HealthComponent->InitHealthAndResistance(ResistanceData, TechAdjustedMaxHealth);
			EachSqUnit->OnSquadInitsData_OverwriteArmorAndResistance(TechAdjustedMaxHealth);
		}
		if (IsValid(EachSqUnit->GetRTSComponent()))
		{
			EachSqUnit->GetRTSComponent()->SetUnitSubtype(ENomadicSubtype::Nomadic_None, ETankSubtype::Tank_None,
			                                              SquadSubtype);
			EachSqUnit->GetRTSComponent()->SetUnitType(EAllUnitType::UNType_Squad);
			// The soldier registered itself with the unit manager before it had this subtype.
			if (UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this))
			{
				GameUnitManager->RecountSquadUnitSubtype(EachSqUnit);
			}
		}
	}

	if (IsValid(SquadHealthComponent))
	{
		// Sets TargetTypeIcon (and stores resist data) so the squad bar matches its members.
		SquadHealthComponent->InitHealthAndResistance(ResistanceData, TechAdjustedMaxHealth);
	}

	SetSquadVisionRange(VisionRadius * M_ExperienceVisionMultiplier);
}

void ASquadController::InitSquadData_SetAbilities(const TArray<FUnitAbilityEntry>& Abilities)
{
	InitAbilityArray(Abilities);
}

void ASquadController::OnRepairUnitNotValidForRepairs()
{
	if (GetActiveCommandID() != EAbilityID::IdRepair)
	{
		const FString NameOfActiveCommand = Global_GetAbilityIDAsString(GetActiveCommandID());
		RTSFunctionLibrary::ReportError("The squad controller is told by repair component of one of the units"
			"that the target to repair is not valid for repairs,"
			"however there is no repair ability active!"
			"\n Active command: " + NameOfActiveCommand);
		return;
	}
	DoneExecutingCommand(EAbilityID::IdRepair);
}

void ASquadController::OnRepairTargetFullyRepaired(AActor* RepairTarget)
{
	if (not RepairTarget || RepairTarget != M_RepairState.M_TargetRepairObject)
	{
		const FString TargetName = IsValid(RepairTarget) ? RepairTarget->GetName() : "null";
		const FString ControllerTargetName = IsValid(M_RepairState.M_TargetRepairObject)
			                                     ? M_RepairState.M_TargetRepairObject->GetName()
			                                     : "null";
		RTSFunctionLibrary::ReportError("A repair component told squad controller that the target: " + TargetName +
			" is fully repaired but it does not match the target at the controller"
			"\n Controller Repair Target: " + ControllerTargetName);
	}
	DoneExecutingCommand(EAbilityID::IdRepair);
}

void ASquadController::UpdateSquadWeaponIcon()
{
	EnsureSquadUnitsValid();
	EWeaponName WeaponWithHighestValue = EWeaponName::DEFAULT_WEAPON;
	int32 HighestWeaponValue = -1;
	for (auto EachSqUnit : M_TSquadUnits)
	{
		if (not EachSqUnit->GetWeaponState())
		{
			continue;
		}
		const EWeaponName WeaponNameOfUnit = EachSqUnit->GetWeaponState()->GetRawWeaponData().WeaponName;
		const int32 WeaponValue = Global_GetWeaponValue(WeaponNameOfUnit);
		if (WeaponValue > HighestWeaponValue)
		{
			HighestWeaponValue = WeaponValue;
			WeaponWithHighestValue = WeaponNameOfUnit;
		}
	}
	SetWeaponIcon(WeaponWithHighestValue);
}

void ASquadController::SetWeaponIcon(const EWeaponName HighestValuedWeapon)
{
	ESquadWeaponIcon SquadWeaponIcon = Global_GetWeaponIconForWeapon(HighestValuedWeapon);
	if (not GetIsValidSquadHealthComponent())
	{
		return;
	}
	FSquadWeaponIconDisplaySettings WeaponIconSettings;
	const bool bNotNone = SquadWeaponIcon != ESquadWeaponIcon::None;
	if (const USquadWeaponIconSettings* Settings = USquadWeaponIconSettings::Get(); Settings && bNotNone)
	{
		const bool bHasSettings = Settings->TryGetWeaponIconSettings(SquadWeaponIcon, WeaponIconSettings);
		if (not bHasSettings)
		{
			const FString SquadWeaponIconStringFromUEnum = UEnum::GetValueAsString(SquadWeaponIcon);
			RTSFunctionLibrary::ReportError(
				"Squad controller wanted to set weapon icon with non null squad weapon icon of type:"
				+ SquadWeaponIconStringFromUEnum
				+ "\n but no icon settings were found in the USquadWeaponIconSettings! Does the mapping entry exist?");
			return;
		}
	}
	SquadHealthComponent->UpdateSquadWeaponIcon(WeaponIconSettings);
}

void ASquadController::PlayAnnouncerLineNotEnoughSquadMembersToCapture()
{
	if (not GetIsValidPlayerController())
	{
		return;
	}
	if (FRTSPlayers::HasMatchRoles()
		&& not RTSNoticeRouting::RouteUnitAnnouncer(*this, EAnnouncerVoiceLineType::NotEnoughSquadUnitsToCapture))
	{
		return;
	}
	PlayerController->PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::NotEnoughSquadUnitsToCapture, true, false);
}

void ASquadController::OnLevelUp_UpdateHealthbarRankIcon(const int32 Level, const EVeterancyIconSet IconSetUsed) const
{
	if (not GetIsValidSquadHealthComponent())
	{
		return;
	}
	SquadHealthComponent->UpdateRankIcon(Level, IconSetUsed);
}

bool ASquadController::GetIsValidSquadUnit(const ASquadUnit* Unit) const
{
	if (not IsValid(Unit))
	{
		RTSFunctionLibrary::ReportError("Squad Unit is null when trying to accesss from array in SquadController!");
		return false;
	}
	return true;
}

bool ASquadController::GetIsValidSquadReinforcementComponent() const
{
	if (IsValid(SquadReinforcement))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this,
	                                                      "SquadReinforcement",
	                                                      "ASquadController::GetIsValidSquadReinforcementComponent",
	                                                      this);
	return false;
}

void ASquadController::UpdateReinforcementAvailability()
{
	if (not GetIsValidSquadReinforcementComponent())
	{
		return;
	}
	SquadReinforcement->NotifySquadMembershipChanged();
}

bool ASquadController::GetIsValidPlayerController()
{
	if (IsValid(PlayerController))
	{
		return true;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		PlayerController = FRTS_Statics::GetRTSController(this);
		return IsValid(PlayerController);
	}
	// The pre-game hangar (unit and ability previews) has no ACPPController; callers skip their player feedback.
	if (FRTS_Statics::GetIsInPreGameHangar(this))
	{
		return false;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this, "PlayerController",
	                                             "ASquadController::GetIsValidPlayerController"
	                                             "\n attempting repair...");
	if (const UWorld* World = GetWorld())
	{
		APlayerController* Controller = World->GetFirstPlayerController();
		if (IsValid(Controller))
		{
			this->PlayerController = Cast<ACPPController>(Controller);
			return true;
		}
	}
	return false;
}

void ASquadController::BeginPlay_SetupPlayerController()
{
	PlayerController = FRTS_Statics::GetRTSController(this);
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		(void)GetIsValidPlayerController();
	}
}

void ASquadController::SetShouldSkipInitialSquadUnitLoad(const bool bShouldSkipInitialLoad)
{
	bM_ShouldSkipInitialSquadUnitLoad = bShouldSkipInitialLoad;
}

void ASquadController::LoadSquadUnitsAsync()
{
	if (TryLoadSquadUnitsFromMapSetup())
	{
		return;
	}

	// Create a StreamableManager to manage async loading
	FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
	// Starts the grid generation at the actor location of the squad, later used at OnSquadUnitClassLoaded for the grid location.
	StartGeneratingSpawnLocations(GetActorLocation());
	M_SquadLoadingStatus.bM_HasFinishedLoading = false;
	const int32 EmptySlots = SquadUnitClasses.FilterByPredicate([](const TSoftClassPtr<ASquadUnit>& SoftClass)
	{
		return SoftClass.IsNull();
	}).Num();
	// An empty slot never loads and never calls back: the squad would wait for it forever and never get its data.
	if (EmptySlots > 0)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Squad %s has %d empty entries in SquadUnitClasses;"
			" fix its Blueprint. The squad loads without them."), *GetName(), EmptySlots));
	}
	M_SquadLoadingStatus.M_AmountOfSquadUnitsToLoad = SquadUnitClasses.Num() - EmptySlots;
	if (M_SquadLoadingStatus.M_AmountOfSquadUnitsToLoad <= 0)
	{
		OnAllSquadUnitsLoaded();
		return;
	}

	// Loop through each soft class reference and start async loading
	for (TSoftClassPtr<ASquadUnit> SoftClass : SquadUnitClasses)
	{
		if (SoftClass.IsNull())
		{
			continue;
		}
		if (SoftClass.IsValid())
		{
			// Already loaded
			OnSquadUnitClassLoaded(SoftClass);
			continue;
		}
		// Asynchronously load the class
		StreamableManager.RequestAsyncLoad(SoftClass.ToSoftObjectPath(),
		                                   FStreamableDelegate::CreateUObject(
			                                   this, &ASquadController::OnSquadUnitClassLoaded, SoftClass));
	}
}

bool ASquadController::TryLoadSquadUnitsFromMapSetup()
{
	return false;
}

void ASquadController::OnSquadUnitClassLoaded(TSoftClassPtr<ASquadUnit> LoadedClass)
{
	FString ErrorMessage;

	if (!LoadedClass.IsValid())
	{
		ErrorMessage = "Invalid Loaded Class.";
	}
	else
	{
		// Ensure the class is loaded
		UClass* UnitClass = LoadedClass.Get();

		if (UnitClass)
		{
			// Uses the grid initialized around the squad controller earlier;
			FVector Spawnlocation = FindIdealSpawnLocation();
			Spawnlocation.Z += 50;

			// Spawn the unit
			ASquadUnit* SpawnedUnit = SpawnSquadUnitOfClass(UnitClass, Spawnlocation);
			if (IsValid(SpawnedUnit))
			{
				// The soldier belongs to the player of its squad, whatever owner its own Blueprint has.
				MatchSoldierToSquadOwner(SpawnedUnit);
				// Set the squad controller reference on the unit
				SpawnedUnit->SetSquadController(this);
				M_TSquadUnits.Add(SpawnedUnit);
				// A squad that is already veteran when its soldiers load (map setup, carried over) shows its camo.
				ApplyVeterancyCamoToSquadUnit(SpawnedUnit);
				if (bM_IsInParachuteDrop)
				{
					ParachuteDrop_HideUnit(SpawnedUnit);
				}
				if (bM_IsHeldHiddenForTraining)
				{
					SpawnedUnit->HoldHiddenForTraining();
				}
			}
			else
			{
				ErrorMessage = "Unable to spawn valid squad unit.";
			}
		}
		else
		{
			ErrorMessage = "Unable to find valid navigation system.";
		}
	}

	// Report the collected error message if any
	if (!ErrorMessage.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(ErrorMessage + "\n for squad:" + GetName());
	}
	M_SquadLoadingStatus.M_AmountOfSquadUnitsToLoad--;
	if (M_SquadLoadingStatus.M_AmountOfSquadUnitsToLoad <= 0)
	{
		// All squad units have been loaded
		OnAllSquadUnitsLoaded();
	}
}

ASquadUnit* ASquadController::SpawnSquadUnitOfClass(UClass* UnitClass, const FVector& SpawnLocation)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || UnitClass == nullptr)
	{
		return nullptr;
	}
	constexpr ESpawnActorCollisionHandlingMethod CollisionHandling =
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);
	if (not bM_IsHeldHiddenForTraining)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = CollisionHandling;
		return World->SpawnActor<ASquadUnit>(UnitClass, SpawnTransform, SpawnParameters);
	}
	// Deferred: a soldier that spawns with collision gets its begin-overlaps (mission trigger areas) in the spawn call.
	ASquadUnit* DeferredUnit = World->SpawnActorDeferred<ASquadUnit>(
		UnitClass, SpawnTransform, nullptr, nullptr, CollisionHandling);
	if (not IsValid(DeferredUnit))
	{
		return nullptr;
	}
	DeferredUnit->SetActorHiddenInGame(true);
	DeferredUnit->SetActorEnableCollision(false);
	DeferredUnit->FinishSpawning(SpawnTransform);
	return IsValid(DeferredUnit) ? DeferredUnit : nullptr;
}

void ASquadController::OnAllSquadUnitsLoaded()
{
	M_SquadLoadingStatus.bM_HasFinishedLoading = true;
	UpdateSquadWeaponIcon();
	// Did the squad type not get set yet? Then wait till Bp calls on when it is and the data will be initialized at
	// OnSquadSubtypeSet
	if (not GetIsValidRTSComponent() || RTSComponent->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_None)
	{
		return;
	}
	if (not M_SquadLoadingStatus.bM_HasInitializedData)
	{
		InitSquadData();
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this) && ensure(GetIsValidTargetAcquisition()))
	{
		M_TargetAcquisition->ActivateAcquisition();
	}
}

void ASquadController::CheckForUpgrades()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	RTSComponent->OnSquadInitializedLookingForUpgrades(this);
}

void ASquadController::UnitInSquadDied_HandleGrenadeComp(ASquadUnit* UnitDied) const
{
	UGrenadeComponent* GrenadeComponent = FAbilityHelpers::GetGrenadeAbilityCompOfType(
		M_ActiveGrenadeAbilityType, this);
	if (not IsValid(GrenadeComponent))
	{
		return;
	}

	GrenadeComponent->OnSquadUnitDied(UnitDied);
}
