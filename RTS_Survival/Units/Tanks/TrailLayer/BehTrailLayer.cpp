// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/TrailLayer/BehTrailLayer.h"

#include "RTS_Survival/Units/Tanks/TrailLayer/TowedTrailLayerComponent.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BehTrailLayerConstants
{
	// The behaviour component ticks every 2 s by default, which would end the ability up to 2 s late.
	constexpr float ComponentTickIntervalSeconds = 0.2f;
}

UBehTrailLayer::UBehTrailLayer()
{
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	// A second activation while one runs is dropped.
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	bM_UsesTick = true;
	M_ComponentTickIntervalSeconds = BehTrailLayerConstants::ComponentTickIntervalSeconds;
	M_BuffType = EBuffDebuffType::Buff;
}

bool UBehTrailLayer::GetIsValidTrailLayer() const
{
	if (M_TrailLayer.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_TrailLayer", "GetIsValidTrailLayer", this);
	return false;
}

void UBehTrailLayer::OnAdded(AActor* BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	M_TrailLayer = IsValid(BehaviourOwner)
		               ? BehaviourOwner->FindComponentByClass<UTowedTrailLayerComponent>()
		               : nullptr;
	if (not GetIsValidTrailLayer())
	{
		return;
	}
	M_TrailLayer->StartLaying();
}

void UBehTrailLayer::OnRemoved(AActor* BehaviourOwner)
{
	// Silent when gone: the owner may be tearing down.
	if (M_TrailLayer.IsValid())
	{
		M_TrailLayer->StopLaying();
	}
	Super::OnRemoved(BehaviourOwner);
}

void UBehTrailLayer::OnTick(const float DeltaTime)
{
	Super::OnTick(DeltaTime);
	if (not M_TrailLayer.IsValid() || not M_TrailLayer->GetIsLoadUsedUp())
	{
		return;
	}
	UBehaviourComp* BehaviourComponent = GetOwningBehaviourComp();
	if (not IsValid(BehaviourComponent))
	{
		return;
	}
	// Queued by the component while it ticks.
	BehaviourComponent->RemoveBehaviour(GetClass());
}
