// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehaviourSquadMovement.h"

#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace BehaviourSquadMovementConstants
{
        constexpr int32 DefaultMovementStackCount = 10;
        // A multiplier is taken out again by dividing, so it can not be zero.
        constexpr float MinimumMovementMultiplier = 0.01f;
}

UBehaviourSquadMovement::UBehaviourSquadMovement()
{
        BehaviourStackRule = EBehaviourStackRule::Stack;
        M_MaxStackCount = BehaviourSquadMovementConstants::DefaultMovementStackCount;
}

void UBehaviourSquadMovement::OnAdded(AActor* BehaviourOwner)
{
        bM_IsBehaviourActive = true;
        SetupInitializationForOwner();
        // Make sure to call the bp event.
        Super::OnAdded(BehaviourOwner);
}

void UBehaviourSquadMovement::OnRemoved(AActor* BehaviourOwner)
{
        RemoveBehaviourFromSquadUnits();
        ClearTrackedUnits();
        bM_IsBehaviourActive = false;
        // Make sure to call the bp event.
        Super::OnRemoved(BehaviourOwner);
}

void UBehaviourSquadMovement::OnStack(UBehaviour* StackedBehaviour)
{
        static_cast<void>(StackedBehaviour);

        // The stacked instance puts its own multipliers on the squad when it is added; this one only takes in the
        // soldiers that joined since. Applying here as well made every stack count three times.
        SetupInitializationForOwner();
}

void UBehaviourSquadMovement::SetupInitializationForOwner()
{
        ASquadController* SquadController = nullptr;
        if (not TryGetSquadController(SquadController))
        {
                return;
        }

        if (SquadController->GetIsSquadFullyLoaded())
        {
                HandleSquadDataLoaded();
                return;
        }

        RegisterSquadFullyLoadedCallback(SquadController);
}

void UBehaviourSquadMovement::RegisterSquadFullyLoadedCallback(ASquadController* SquadController)
{
        if (bM_HasRegisteredSquadLoadedCallback)
        {
                return;
        }

        if (SquadController == nullptr)
        {
                return;
        }

        TWeakObjectPtr<UBehaviourSquadMovement> WeakThis(this);
        const TFunction<void()> SquadLoadedCallback = [WeakThis]()
        {
                if (not WeakThis.IsValid())
                {
                        return;
                }

                UBehaviourSquadMovement* StrongThis = WeakThis.Get();
                StrongThis->HandleSquadDataLoaded();
        };

        SquadController->SquadDataCallbacks.CallbackOnSquadDataLoaded(SquadLoadedCallback, this);
        bM_HasRegisteredSquadLoadedCallback = true;
}

void UBehaviourSquadMovement::HandleSquadDataLoaded()
{
        if (not bM_IsBehaviourActive)
        {
                return;
        }

        if (not GetIsValidSquadController())
        {
                return;
        }

        ApplyBehaviourToSquad();
}

void UBehaviourSquadMovement::ApplyBehaviourToSquad()
{
        TArray<ASquadUnit*> SquadUnits;
        if (not TryGetSquadUnits(SquadUnits))
        {
                return;
        }

        for (ASquadUnit* SquadUnit : SquadUnits)
        {
                ApplyBehaviourToSquadUnit(SquadUnit);
        }
}

void UBehaviourSquadMovement::ApplyBehaviourToSquadUnit(ASquadUnit* SquadUnit)
{
        if (SquadUnit == nullptr)
        {
                return;
        }

        UCharacterMovementComponent* CharacterMovementComponent = SquadUnit->GetCharacterMovement();
        if (CharacterMovementComponent == nullptr)
        {
                return;
        }

        const TWeakObjectPtr<ASquadUnit> SquadUnitPtr = SquadUnit;
        // One instance changes a soldier once; a second pass would multiply his speed again.
        if (M_MovementCachePerSquadUnit.Contains(SquadUnitPtr))
        {
                return;
        }

        FBehaviourSquadMovementSettingsCache& MovementCache = M_MovementCachePerSquadUnit.Add(SquadUnitPtr);
        ApplyMovementToSquadUnit(*SquadUnit, *CharacterMovementComponent, MovementCache);
        M_AffectedSquadUnits.AddUnique(SquadUnitPtr);
}

void UBehaviourSquadMovement::RemoveBehaviourFromSquadUnits()
{
        for (const TWeakObjectPtr<ASquadUnit>& SquadUnitPtr : M_AffectedSquadUnits)
        {
                if (not SquadUnitPtr.IsValid())
                {
                        M_MovementCachePerSquadUnit.Remove(SquadUnitPtr);
                        continue;
                }

                RestoreMovementForUnit(SquadUnitPtr.Get());
        }
}

void UBehaviourSquadMovement::CacheOriginalSettings(UCharacterMovementComponent* MovementComponent,
        FBehaviourSquadMovementSettingsCache& Cache) const
{
        if (MovementComponent == nullptr)
        {
                return;
        }

        if (Cache.bHasCachedValues)
        {
                return;
        }

        Cache.BaseMaxWalkSpeed = MovementComponent->MaxWalkSpeed;
        Cache.BaseMaxAcceleration = MovementComponent->MaxAcceleration;
        Cache.BaseBrakingDecelerationWalking = MovementComponent->BrakingDecelerationWalking;
        Cache.BaseGroundFriction = MovementComponent->GroundFriction;
        Cache.BaseBrakingFrictionFactor = MovementComponent->BrakingFrictionFactor;
        Cache.BaseRotationRate = MovementComponent->RotationRate;
        Cache.bHasCachedValues = true;
}

namespace BehaviourSquadMovementHelpers
{
        float GetDivisibleMultiplier(const float Multiplier)
        {
                return FMath::Max(Multiplier, BehaviourSquadMovementConstants::MinimumMovementMultiplier);
        }

        FBehaviourSquadMovementMultipliers GetDivisibleMultipliers(const FBehaviourSquadMovementMultipliers& Configured)
        {
                FBehaviourSquadMovementMultipliers Result;
                Result.MaxWalkSpeedMultiplier = GetDivisibleMultiplier(Configured.MaxWalkSpeedMultiplier);
                Result.MaxAccelerationMultiplier = GetDivisibleMultiplier(Configured.MaxAccelerationMultiplier);
                Result.BrakingDecelerationWalkingMultiplier =
                        GetDivisibleMultiplier(Configured.BrakingDecelerationWalkingMultiplier);
                Result.GroundFrictionMultiplier = GetDivisibleMultiplier(Configured.GroundFrictionMultiplier);
                Result.BrakingFrictionFactorMultiplier = GetDivisibleMultiplier(Configured.BrakingFrictionFactorMultiplier);
                Result.RotationRateYawMultiplier = GetDivisibleMultiplier(Configured.RotationRateYawMultiplier);
                return Result;
        }
}

void UBehaviourSquadMovement::ApplyMovementToSquadUnit(ASquadUnit& SquadUnit,
        UCharacterMovementComponent& MovementComponent, FBehaviourSquadMovementSettingsCache& Cache) const
{
        CacheOriginalSettings(&MovementComponent, Cache);

        Cache.CurrentAppliedMultiplier = BehaviourSquadMovementHelpers::GetDivisibleMultipliers(BehaviourMovementMultipliers);
        const FBehaviourSquadMovementMultipliers& Applied = Cache.CurrentAppliedMultiplier;

        // Walk speed and acceleration go through the soldier: his march and stress change them too.
        SquadUnit.ScaleMovementSpeed(Applied.MaxWalkSpeedMultiplier, Applied.MaxAccelerationMultiplier);
        MovementComponent.BrakingDecelerationWalking *= Applied.BrakingDecelerationWalkingMultiplier;
        MovementComponent.GroundFriction *= Applied.GroundFrictionMultiplier;
        MovementComponent.BrakingFrictionFactor *= Applied.BrakingFrictionFactorMultiplier;
        MovementComponent.RotationRate.Yaw *= Applied.RotationRateYawMultiplier;
}

void UBehaviourSquadMovement::RestoreMovementForUnit(ASquadUnit* SquadUnit)
{
        if (SquadUnit == nullptr)
        {
                return;
        }

        UCharacterMovementComponent* CharacterMovementComponent = SquadUnit->GetCharacterMovement();
        if (CharacterMovementComponent == nullptr)
        {
                return;
        }

        const TWeakObjectPtr<ASquadUnit> SquadUnitPtr = SquadUnit;
        FBehaviourSquadMovementSettingsCache* MovementCache = M_MovementCachePerSquadUnit.Find(SquadUnitPtr);
        if (MovementCache == nullptr)
        {
                return;
        }

        if (MovementCache->bHasCachedValues)
        {
                // Divided out and not set back to the cached values: the speed at the start may have held a stress
                // or march bonus that ended since, and setting it back made that bonus permanent.
                const FBehaviourSquadMovementMultipliers& Applied = MovementCache->CurrentAppliedMultiplier;
                SquadUnit->ScaleMovementSpeed(1.0f / Applied.MaxWalkSpeedMultiplier,
                                              1.0f / Applied.MaxAccelerationMultiplier);
                CharacterMovementComponent->BrakingDecelerationWalking /= Applied.BrakingDecelerationWalkingMultiplier;
                CharacterMovementComponent->GroundFriction /= Applied.GroundFrictionMultiplier;
                CharacterMovementComponent->BrakingFrictionFactor /= Applied.BrakingFrictionFactorMultiplier;
                CharacterMovementComponent->RotationRate.Yaw /= Applied.RotationRateYawMultiplier;
        }

        M_MovementCachePerSquadUnit.Remove(SquadUnitPtr);
}

void UBehaviourSquadMovement::ClearTrackedUnits()
{
        M_AffectedSquadUnits.Empty();
        M_MovementCachePerSquadUnit.Empty();
        M_SquadController.Reset();
        bM_HasRegisteredSquadLoadedCallback = false;
}

bool UBehaviourSquadMovement::TryGetSquadUnits(TArray<ASquadUnit*>& OutSquadUnits)
{
        OutSquadUnits.Reset();

        ASquadController* SquadController = nullptr;
        if (not TryGetSquadController(SquadController))
        {
                return false;
        }

        if (not SquadController->GetIsSquadFullyLoaded())
        {
                return false;
        }

        OutSquadUnits = SquadController->GetSquadUnitsChecked();
        return OutSquadUnits.Num() > 0;
}

bool UBehaviourSquadMovement::TryGetSquadController(ASquadController*& OutSquadController)
{
        OutSquadController = M_SquadController.Get();
        if (OutSquadController != nullptr)
        {
                return true;
        }

        OutSquadController = Cast<ASquadController>(GetOwningActor());
        if (OutSquadController == nullptr)
        {
                return false;
        }

        M_SquadController = OutSquadController;
        return true;
}

bool UBehaviourSquadMovement::GetIsValidSquadController() const
{
        if (not M_SquadController.IsValid())
        {
                RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_SquadController") 
                        TEXT("GetIsValidSquadController"), __func__);
                return false;
        }

        return true;
}
