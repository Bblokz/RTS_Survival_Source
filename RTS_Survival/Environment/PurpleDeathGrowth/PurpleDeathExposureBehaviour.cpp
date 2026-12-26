// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathExposureBehaviour.h"

#include "RTS_Survival/Behaviours/BehaviourComp.h"

UPurpleDeathExposureBehaviour::UPurpleDeathExposureBehaviour()
{
	constexpr float ShownSeconds = 2.5f;
	constexpr float CheckSeconds = 0.5f;
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	BehaviourIcon = EBehaviourIcon::RadiationDamage;
	M_BuffType = EBuffDebuffType::Debuff;
	M_LifeTimeDuration = ShownSeconds;
	M_ComponentTickIntervalSeconds = CheckSeconds;
	M_TitleText = TEXT("Purple Death");
	M_DisplayText = TEXT("Loses health until it leaves the growth");
}

void UPurpleDeathExposureBehaviour::Show(AActor* Unit)
{
	UBehaviourComp* const Behaviours = IsValid(Unit) ? Unit->FindComponentByClass<UBehaviourComp>() : nullptr;
	if (not IsValid(Behaviours))
	{
		return;
	}
	if (UBehaviour* const Shown = Behaviours->GetBehaviourByClass(StaticClass()))
	{
		Shown->RefreshLifetime();
		return;
	}
	Behaviours->AddBehaviour(StaticClass());
}
