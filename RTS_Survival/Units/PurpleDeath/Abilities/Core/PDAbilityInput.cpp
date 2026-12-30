// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbilityInput.h"

#include "PDAbilityComponent.h"
#include "RTS_Survival/Player/CPPController.h"

namespace PDAbilityInputStatics
{
	// The ability that waits for its target click. There is one local player.
	TWeakObjectPtr<const ACPPController> ArmedBy;
	EPDAbility Armed = EPDAbility::None;
}

bool PDAbilityInput::Press(const ACPPController& Controller, const TArray<AActor*>& Selected, const int32 Subtype)
{
	const EPDAbility Ability = static_cast<EPDAbility>(Subtype);
	// A toggle switches the selection as one: on while anyone is still off.
	const bool bAnyOff = Selected.ContainsByPredicate([Ability](const AActor* Unit)
	{
		const UPDAbilityComponent* Component = UPDAbilityComponent::FindOn(Unit, Ability);
		return Component && not Component->GetIsAbilityActive();
	});
	for (AActor* Unit : Selected)
	{
		UPDAbilityComponent* Component = UPDAbilityComponent::FindOn(Unit, Ability);
		if (not Component)
		{
			continue;
		}
		const EPDAbilityTarget Targeting = Component->GetTargeting();
		if (Targeting == EPDAbilityTarget::Toggle && bAnyOff && Component->GetIsAbilityActive())
		{
			continue;
		}
		if (Targeting == EPDAbilityTarget::Point || Targeting == EPDAbilityTarget::Actor)
		{
			PDAbilityInputStatics::ArmedBy = &Controller;
			PDAbilityInputStatics::Armed = Ability;
			return true;
		}
		Component->TryUse(Unit->GetActorLocation(), nullptr);
	}
	return false;
}

void PDAbilityInput::Click(const ACPPController& Controller, const TArray<AActor*>& Selected, AActor* ClickedActor,
                           const FVector& ClickedLocation)
{
	if (PDAbilityInputStatics::ArmedBy.Get() != &Controller)
	{
		return;
	}
	for (const AActor* Unit : Selected)
	{
		UPDAbilityComponent* Component = UPDAbilityComponent::FindOn(Unit, PDAbilityInputStatics::Armed);
		if (not Component)
		{
			continue;
		}
		AActor* Target = Component->GetTargeting() == EPDAbilityTarget::Actor ? ClickedActor : nullptr;
		if (Component->TryUse(ClickedLocation, Target))
		{
			return;
		}
	}
}

bool PDAbilityInput::CardText(const AActor* Primary, const int32 Subtype, FText& OutTitle, FText& OutDescription)
{
	const UPDAbilityComponent* Component = UPDAbilityComponent::FindOn(Primary, static_cast<EPDAbility>(Subtype));
	if (not Component)
	{
		return false;
	}
	OutTitle = Component->GetDisplayName();
	OutDescription = Component->GetDescription();
	return true;
}
