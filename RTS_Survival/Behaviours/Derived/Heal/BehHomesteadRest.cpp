// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Behaviours/Derived/Heal/BehHomesteadRest.h"

#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

UBehHomesteadRest::UBehHomesteadRest()
{
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	bM_UsesTick = true;
	BehaviourIcon = EBehaviourIcon::Healing;
	M_BuffType = EBuffDebuffType::Buff;
	M_TitleText = TEXT("<Text_Title>Riding in the Homestead</>");
	M_DisplayText = TEXT("Each soldier recovers <Text_Exp>2 HP/s</> while the squad rides in the stalls");
}

void UBehHomesteadRest::OnTick(const float DeltaTime)
{
	Super::OnTick(DeltaTime);
	ASquadController* const SquadController = Cast<ASquadController>(GetOwningActor());
	if (not IsValid(SquadController))
	{
		return;
	}
	for (const ASquadUnit* const SquadUnit : SquadController->GetSquadUnitsChecked())
	{
		UHealthComponent* const Health = IsValid(SquadUnit) ? SquadUnit->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health))
		{
			Health->Heal(M_HealPerSecondPerSoldier * DeltaTime);
		}
	}
}
