// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbilityComponent.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

namespace PDAbilityComponentStatics
{
	constexpr float ApproachCheckSeconds = 0.2f;
}

UPDAbilityComponent::UPDAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UPDAbilityComponent* UPDAbilityComponent::FindOn(const AActor* Actor, const EPDAbility Ability)
{
	if (not IsValid(Actor))
	{
		return nullptr;
	}
	TInlineComponentArray<UPDAbilityComponent*> Components(Actor);
	for (UPDAbilityComponent* Component : Components)
	{
		if (Component->GetAbility() == Ability)
		{
			return Component;
		}
	}
	return nullptr;
}

void UPDAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopApproach();
	StopAbility();
	Super::EndPlay(EndPlayReason);
}

ICommands* UPDAbilityComponent::GetOwnerCommands() const
{
	return Cast<ICommands>(GetOwner());
}

uint8 UPDAbilityComponent::GetOwnerPlayer() const
{
	const AActor* Owner = GetOwner();
	const URTSComponent* RTS = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	return RTS ? RTS->GetOwningPlayer() : 0;
}

bool UPDAbilityComponent::GetIsReady() const
{
	ICommands* Commands = GetOwnerCommands();
	const UCommandData* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
	if (not IsValid(Data))
	{
		return false;
	}
	const int32 Subtype = static_cast<int32>(GetAbility());
	for (const FUnitAbilityEntry& Entry : Data->GetAbilities())
	{
		if (Entry.AbilityId == EAbilityID::IdPDAbility && Entry.CustomType == Subtype)
		{
			return Entry.CooldownRemaining <= 0;
		}
	}
	return false;
}

bool UPDAbilityComponent::TryUse(const FVector& Point, AActor* Target)
{
	if (bM_IsActive && GetTargeting() == EPDAbilityTarget::Toggle)
	{
		StopAbility();
		return true;
	}
	StopApproach();
	if (not GetIsReady() || not CanActivate(Point, Target))
	{
		return false;
	}
	if (GetIsInRange(Point, Target))
	{
		return ActivateAndStartCooldown(Point, Target);
	}
	StartApproach(Point, Target);
	return M_ApproachTimer.IsValid();
}

void UPDAbilityComponent::StopAbility()
{
	if (not bM_IsActive)
	{
		return;
	}
	bM_IsActive = false;
	OnDeactivated();
}

bool UPDAbilityComponent::GetIsInRange(const FVector& Point, const AActor* Target) const
{
	const float Range = GetRangeCm();
	const AActor* Owner = GetOwner();
	if (Range <= 0.f || not IsValid(Owner))
	{
		return true;
	}
	const FVector Goal = IsValid(Target) ? Target->GetActorLocation() : Point;
	return FVector::DistSquared2D(Owner->GetActorLocation(), Goal) <= FMath::Square(Range);
}

bool UPDAbilityComponent::ActivateAndStartCooldown(const FVector& Point, AActor* Target)
{
	if (not DoAbility(Point, Target))
	{
		return false;
	}
	ICommands* Commands = GetOwnerCommands();
	if (UCommandData* Data = Commands ? Commands->GetIsValidCommandData() : nullptr; IsValid(Data))
	{
		Data->StartCooldownOnAbility(EAbilityID::IdPDAbility, static_cast<int32>(GetAbility()));
	}
	return true;
}

void UPDAbilityComponent::StartApproach(const FVector& Point, AActor* Target)
{
	ICommands* Commands = GetOwnerCommands();
	UWorld* World = GetWorld();
	const FVector Goal = IsValid(Target) ? Target->GetActorLocation() : Point;
	if (Commands == nullptr || World == nullptr
		|| Commands->MoveToLocation(Goal, true, FRotator::ZeroRotator) != ECommandQueueError::NoError)
	{
		return;
	}
	M_ApproachPoint = Point;
	M_ApproachTarget = Target;
	bM_ApproachHadTarget = IsValid(Target);
	World->GetTimerManager().SetTimer(M_ApproachTimer, this, &UPDAbilityComponent::UpdateApproach,
	                                  PDAbilityComponentStatics::ApproachCheckSeconds, true);
}

void UPDAbilityComponent::UpdateApproach()
{
	ICommands* Commands = GetOwnerCommands();
	AActor* Target = M_ApproachTarget.Get();
	if (Commands == nullptr || (bM_ApproachHadTarget && not IsValid(Target)))
	{
		StopApproach();
		return;
	}
	if (GetIsInRange(M_ApproachPoint, Target))
	{
		StopApproach();
		Commands->SetUnitToIdle();
		if (GetIsReady() && CanActivate(M_ApproachPoint, Target))
		{
			ActivateAndStartCooldown(M_ApproachPoint, Target);
		}
		return;
	}
	// Any other order, or an arrival that did not get close enough, ends the attempt.
	if (Commands->GetActiveCommandID() != EAbilityID::IdMove)
	{
		StopApproach();
	}
}

void UPDAbilityComponent::StopApproach()
{
	if (UWorld* World = GetWorld(); World && M_ApproachTimer.IsValid())
	{
		World->GetTimerManager().ClearTimer(M_ApproachTimer);
	}
	M_ApproachTimer.Invalidate();
}
