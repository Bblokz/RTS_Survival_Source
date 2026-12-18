// Copyright (C) Bas Blokzijl - All rights reserved. 

#include "RTS_Survival/RTSComponents/RepairComponent/RepairComponent.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairHelpers/RepairHelpers.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairPostComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"


URepairComponent::URepairComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URepairComponent::SetSquadOwner(ASquadUnit* OwnerUnit)
{
	M_OwnerSquadUnit = OwnerUnit;
	// Debugging.
	(void)GetIsValidOwnerSquadUnit();	
}

void URepairComponent::ExecuteRepair(AActor* RepairableActor, const FVector& RepairOffset)
{
	if (not GetIsValidOwnerSquadUnit())
	{
		return;
	}
	if (not FRTSRepairHelpers::GetIsUnitValidForRepairs(RepairableActor))
	{
		OnRepairUnitNotValidForRepairs();
		return;
	}
	M_RepairTarget = RepairableActor;
	M_RepairOffset = RepairOffset;
	RepairAcceptanceRadius = EnsureValidAcceptanceRadius();
	// checkf(FMath::IsNearlyZero(M_RepairOffset.Dot(FVector::OneVector)), *CheckRepairOffsetValidText());
	// Sets status and calls back on this component once mvt is complete.
	MoveToRepairableActor_SetStatus(RepairableActor);
}

void URepairComponent::TerminateRepair()
{
	M_RepairTarget = nullptr;
	M_RepairOffset = FVector::ZeroVector;
	M_RepairState = ERepairState::None;
	StopRepairTimer();
	RemoveRepairEquipment();
	StopRepairAnimation();
}


void URepairComponent::ApplyRepairMultiplier(const float RepairMultiplier)
{
	RepairMlt *= RepairMultiplier;
}

void URepairComponent::OnFinishedMovementForRepairAbility()
{
	if (not FRTSRepairHelpers::GetIsUnitValidForRepairs(M_RepairTarget) || not GetIsValidOwnerSquadUnit())
	{
		OnRepairUnitNotValidForRepairs();
		return;
	}
	// Did we finish the move-to-actor command?
	if (M_RepairState == ERepairState::MovingToRepairableActor)
	{
		MoveToRepairLocation_SetStatus();
		return;
	}
	// If not, then we arrived at the repair location.
	FRTSRepairHelpers::Debug_Repair("repair unit finished moving to repair location (callback) and will now"
		" start repairing");
	StartRepairTarget();
}


void URepairComponent::BeginPlay()
{
	Super::BeginPlay();
}


void URepairComponent::AddRepairEquipment()
{
	if (not GetIsValidOwnerSquadUnit())
	{
		return;
	}

	ASquadUnit* OwnerUnit = M_OwnerSquadUnit;

	// Hide infantry weapon if valid
	SetSquadUnitWeaponDisabled(true);

	// Create and attach the static mesh component
	UStaticMeshComponent* EquipComp = NewObject<UStaticMeshComponent>(OwnerUnit);
	if (not EquipComp)
	{
		RTSFunctionLibrary::ReportError("Failed to create repair equipment!");
		SetSquadUnitWeaponDisabled(false);
		return;
	}
	EquipComp->SetStaticMesh(RepairEquipment);
	EquipComp->AttachToComponent(
		OwnerUnit->GetMesh(),
		FAttachmentTransformRules::SnapToTargetIncludingScale,
		RepairEquipmentSocketName
	);
	EquipComp->RegisterComponent();
	EquipComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquipComp->SetCanEverAffectNavigation(false);

	M_RepairEquipment = EquipComp;

	// Spawn & attach the Niagara effect to the equipment mesh
	if (IsValid(RepairEffect))
	{
		UNiagaraComponent* FX = UNiagaraFunctionLibrary::SpawnSystemAttached(
			RepairEffect,
			EquipComp,
			RepairEffectSocketName,
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			EAttachLocation::KeepRelativeOffset,
			true
		);
		if (FX)
		{
			FX->SetAutoDestroy(true);
			M_RepairEffectComponent = FX;
		}
	}
}

void URepairComponent::PlayRepairAnimation() const
{
	if (not GetIsValidRepairTarget() || not GetIsValidOwnerSquadUnit())
	{
		return;
	}
	FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
		M_OwnerSquadUnit->GetActorLocation(),
		M_RepairTarget->GetActorLocation()
	);
	LookAtRotation.Pitch = 0.0f;
	LookAtRotation.Roll = 0.0f;
	M_OwnerSquadUnit->SetActorRotation(LookAtRotation);
	USquadUnitAnimInstance* AnimInstance = M_OwnerSquadUnit->AnimBp_SquadUnit;
	if(AnimInstance)
	{
		AnimInstance->PlayWeldingMontage();
	}
	
}

void URepairComponent::StopRepairAnimation() const
{
	if (not GetIsValidOwnerSquadUnit())
	{
		return;
	}
	
	USquadUnitAnimInstance* AnimInstance = M_OwnerSquadUnit->AnimBp_SquadUnit;
	if(AnimInstance)
	{
		AnimInstance->StopAllMontages();
	}
}

void URepairComponent::RemoveRepairEquipment()
{
	if (not GetIsValidOwnerSquadUnit())
	{
		return;
	}

	ASquadUnit* OwnerUnit = M_OwnerSquadUnit;

	// Show infantry weapon again
	SetSquadUnitWeaponDisabled(false);

	// Destroy Niagara effect
	if (M_RepairEffectComponent)
	{
		M_RepairEffectComponent->DestroyComponent();
		M_RepairEffectComponent = nullptr;
	}

	// Destroy equipment mesh
	if (M_RepairEquipment)
	{
		M_RepairEquipment->DestroyComponent();
		M_RepairEquipment = nullptr;
	}
}


void URepairComponent::MoveToRepairableActor_SetStatus(AActor* RepairableActor)
{
	M_RepairState = ERepairState::MovingToRepairableActor;
	// A deployed HQ blocks navigation to its origin. Approach the facing edge instead of crossing the hall
	// to reach the squad's rotating offset. A worker already within welding reach can begin immediately.
	ANomadicVehicle* Building = Cast<ANomadicVehicle>(RepairableActor);
	const ASquadController* Squad = M_OwnerSquadUnit->GetSquadControllerChecked();
	if (IsValid(Building) && not Building->GetIsInTruckMode() && IsValid(Squad)
		&& Squad->ActorHasTag(URepairPostComponent::WorkerTag))
	{
		if (GetIsRepairTargetInRange())
		{
			StartRepairTarget();
			return;
		}
		const FVector Approach = M_OwnerSquadUnit->GetActorLocation() - Building->GetActorLocation();
		M_RepairOffset = Approach.GetSafeNormal2D() * (Building->GetUnitRepairRadius() + RepairAcceptanceRadius);
		MoveToRepairLocation_SetStatus();
		return;
	}
	// First move to the repairable actor; Offset is only used for individual repair locations post reach.
	// Calls back from the unit once movement is Finished; see OnFinishedMovementForRepairAbility.
	M_OwnerSquadUnit->MoveToActorAndBindOnCompleted(RepairableActor, RepairAcceptanceRadius, EAbilityID::IdRepair);
}

void URepairComponent::MoveToRepairLocation_SetStatus()
{
	FRTSRepairHelpers::Debug_Repair("Unit finished move to repairable actor!");
	bool bIsValidLocation = false;
	const FVector RepairLocation = GetRepairLocation(bIsValidLocation);
	if (not bIsValidLocation)
	{
		RTSFunctionLibrary::ReportError("Could not get a valid projected repair location;"
			"starting repairs from current location");
		StartRepairTarget();
	}
	else
	{
		FRTSRepairHelpers::Debug_Repair("Repair unit arrived at repairable actor and will now move to"
			"repair location");
		M_RepairState = ERepairState::MovingToRepairLocation;
		M_OwnerSquadUnit->ExecuteMoveToSelfPathFinding(RepairLocation,
		                                               EAbilityID::IdRepair, true);
	}
}

bool URepairComponent::GetIsValidOwnerSquadUnit() const
{
	if (IsValid(M_OwnerSquadUnit))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_OwnerSquadUnit",
		"GetIsValidOwnerSquadUnit",
		this
	);

	return false;
}

bool URepairComponent::GetIsValidRepairTarget() const
{
	if (IsValid(M_RepairTarget))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_RepairTarget",
		"GetIsValidRepairTarget",
		this
	);

	return false;
}

void URepairComponent::OnRepairUnitNotValidForRepairs()
{
	FRTSRepairHelpers::Debug_Repair("Repair component found that unit target for repair is no longer valid"
		"and calls for termination on the squad controller");
	if (not GetIsValidOwnerSquadUnit())
	{
		// No unit left to report through; stop the tick so it does not come back here every interval.
		StopRepairTimer();
		M_RepairTarget = nullptr;
		M_RepairState = ERepairState::None;
		return;
	}
	ASquadController* SquadController = M_OwnerSquadUnit->GetSquadControllerChecked();
	if (not SquadController)
	{
		// Nobody can finish the command for this unit, so it ends its own repair.
		TerminateRepair();
		return;
	}
	// Calls done with repair id command which in turn triggers the terminate on all squad units.
	SquadController->OnRepairUnitNotValidForRepairs();
}

FString URepairComponent::CheckRepairOffsetValidText() const
{
	const FString OwnerName = GetIsValidOwnerSquadUnit()
		                          ? M_OwnerSquadUnit->GetName()
		                          : "Unknown Squad Unit";
	const FString Message = "Repair offset is nearly zero for"
		"\n Squad unit: " + OwnerName;
	return Message;
}

float URepairComponent::EnsureValidAcceptanceRadius()
{
	if (RepairAcceptanceRadius <= KINDA_SMALL_NUMBER)
	{
		const FString OwenerName = GetIsValidOwnerSquadUnit()
			                           ? M_OwnerSquadUnit->GetName()
			                           : "Unknown Squad Unit";
		RTSFunctionLibrary::ReportError(
			"Repair Acceptance Radius is not set or is too small for squad unit: " + OwenerName +
			"\n Setting to default value of 100.0f");
		RepairAcceptanceRadius = 100.0f;
	}
	return RepairAcceptanceRadius;
}

FVector URepairComponent::GetRepairLocation(bool& OutValidPosition) const
{
	OutValidPosition = false;
	const FVector RepairLocation = RTSFunctionLibrary::GetLocationProjected(this,
	                                                                        M_RepairTarget->GetActorLocation() +
	                                                                        M_RepairOffset, true,
	                                                                        OutValidPosition, 1);
	return RepairLocation;
}

void URepairComponent::StartRepairTarget()
{
	// A client repairs nothing: health comes from the host.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not FRTSRepairHelpers::GetIsUnitValidForRepairs(M_RepairTarget))
	{
		OnRepairUnitNotValidForRepairs();
		return;
	}
	if (M_RepairState == ERepairState::Repairing)
	{
		RTSFunctionLibrary::ReportError("Repair component already repairing target, ignoring start repair call");
		return;
	}
	AddRepairEquipment();
	PlayRepairAnimation();
	M_RepairState = ERepairState::Repairing;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RepairTickHandle);
		TWeakObjectPtr<URepairComponent> WeakThis(this);
		auto RepairLambda = [WeakThis]()-> void
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->RepairTick();
		};
		const float Rate = GetRepairTickIntervalForTarget();
		World->GetTimerManager().SetTimer(M_RepairTickHandle, RepairLambda, Rate, true);
	}
}

void URepairComponent::RepairTick()
{
	if (not RTSFunctionLibrary::RTSIsValid(M_RepairTarget) || not GetIsValidOwnerSquadUnit())
	{
		OnRepairUnitNotValidForRepairs();
		return;
	}
	UHealthComponent* HealthComponent = M_RepairTarget->FindComponentByClass<UHealthComponent>();
	if (not IsValid(HealthComponent))
	{
		RTSFunctionLibrary::ReportError("Repair target does not have a valid health component!"
			"\n On RepairTick");
		OnRepairUnitNotValidForRepairs();
		return;
	}
	if (not GetIsRepairTargetInRange())
	{
		OnRepairTargetOutOfRange();
		return;
	}
	const float RepairAmount = GetRepairAmountPerTickForTarget() * RepairMlt;
	FRTSRepairHelpers::Debug_Repair("Repairing for " + FString::SanitizeFloat(RepairAmount) + " HP");
	const bool bIsRepaired = HealthComponent->Heal(RepairAmount);
	if (bIsRepaired)
	{
		OnRepairTargetFullyRepaired();
	}
}

bool URepairComponent::GetIsRepairTargetInRange() const
{
	const float Distance = M_OwnerSquadUnit->GetDistanceTo(M_RepairTarget);
	bool bIsValid = false;
	const float RepairRadius = FRTSRepairHelpers::GetUnitRepairRadius(bIsValid, M_RepairTarget);
	if (Distance > RepairRadius + (1.5 * RepairAcceptanceRadius))
	{
		FRTSRepairHelpers::Debug_Repair("Repair target is out of range for repairs!"
			"\n Distance: " + FString::SanitizeFloat(Distance) +
			"\n Repair Radius: " + FString::SanitizeFloat(RepairRadius) +
			"\n Repair Acceptance Radius: " + FString::SanitizeFloat(RepairAcceptanceRadius));
		return false;
	}
	return true;
}

void URepairComponent::OnRepairTargetOutOfRange()
{
	if (not GetIsValidRepairTarget())
	{
		OnRepairUnitNotValidForRepairs();
		return;
	}
	StopRepairTimer();
	StopRepairAnimation();
	RemoveRepairEquipment();
	FRTSRepairHelpers::Debug_Repair("Repair target is out of range for repairs!"
		"\n Repair target: " + M_RepairTarget->GetName() +
		"\n Repair Acceptance Radius: " + FString::SanitizeFloat(RepairAcceptanceRadius));
	// calls back on this component once mvt is complete.
	// Must stay the last statement: the move request can report back before it returns (an aborted earlier
	// move, already at goal) and end the whole repair command, which clears M_RepairTarget and may already
	// have started the next command.
	MoveToRepairableActor_SetStatus(M_RepairTarget);
}

void URepairComponent::OnRepairTargetFullyRepaired()
{
	if (not GetIsValidOwnerSquadUnit())
	{
		StopRepairTimer();
		return;
	}
	ASquadController* SquadController = M_OwnerSquadUnit->GetSquadControllerChecked();
	if (not SquadController)
	{
		StopRepairTimer();
		return;
	}
	FRTSRepairHelpers::Debug_Repair("Repair target is fully repaired!");
	SquadController->OnRepairTargetFullyRepaired(M_RepairTarget);
}

void URepairComponent::StopRepairTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RepairTickHandle);
	}
}

void URepairComponent::SetSquadUnitWeaponDisabled(const bool bDisabled) const
{
	if (not GetIsValidOwnerSquadUnit())
	{
		return;
	}
	AInfantryWeaponMaster* InfantryWeapon = M_OwnerSquadUnit->M_InfantryWeapon;
	if (not InfantryWeapon)
	{
		return;
	}
	if (bDisabled)
	{
		InfantryWeapon->DisableWeaponSearch(true, true);
	}
	else
	{
		InfantryWeapon->SetAutoEngageTargets(true);
	}
}

float URepairComponent::GetRepairTickIntervalForTarget() const
{
	if (IsValid(M_RepairTarget) && M_RepairTarget->IsA(ATankMaster::StaticClass()))
	{
		return VehicleModuleBalance::VehicleRepairTickSeconds;
	}
	return DeveloperSettings::GameBalance::Repair::RepairTickInterval;
}

float URepairComponent::GetRepairAmountPerTickForTarget() const
{
	// Every accepted HP of vehicle healing also counts as module finishing work through UHealthComponent::Heal.
	if (IsValid(M_RepairTarget) && M_RepairTarget->IsA(ATankMaster::StaticClass()))
	{
		return VehicleModuleBalance::BaseWorkerRepairHpPerTick;
	}
	return DeveloperSettings::GameBalance::Repair::HpRepairedPerTick;
}

void URepairComponent::NetCopy_ShowRepairLook(const bool bShow)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || bShow == (M_RepairEquipment != nullptr))
	{
		return;
	}
	if (bShow)
	{
		AddRepairEquipment();
		return;
	}
	RemoveRepairEquipment();
}
