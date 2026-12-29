// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDPoisonSubsystem.h"

#include "Engine/World.h"
#include "PDUnits.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "TimerManager.h"

namespace PDPoisonStatics
{
	constexpr float RoundSeconds = 0.5f;
	constexpr float ShownSeconds = 2.f;
}

UPDPoisonBehaviour::UPDPoisonBehaviour()
{
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	BehaviourIcon = EBehaviourIcon::RadiationDamage;
	M_BuffType = EBuffDebuffType::Debuff;
	M_LifeTimeDuration = PDPoisonStatics::ShownSeconds;
	M_ComponentTickIntervalSeconds = PDPoisonStatics::RoundSeconds;
	M_TitleText = TEXT("Crawler Venom");
	M_DisplayText = TEXT("Stung soldiers lose health for a few seconds");
}

void UPDPoisonSubsystem::PoisonSoldier(ASquadUnit& Soldier, const float DamagePerSecond, const float Seconds)
{
	if (not Soldier.IsUnitAlive() || PDUnits::GetIsOfGrowth(&Soldier) || DamagePerSecond <= 0.f)
	{
		return;
	}
	FPoison& Poison = M_Poisoned.FindOrAdd(&Soldier);
	Poison.DamagePerSecond = FMath::Max(Poison.DamagePerSecond, DamagePerSecond);
	Poison.SecondsLeft = FMath::Max(Poison.SecondsLeft, Seconds);
	StartRounds();
}

void UPDPoisonSubsystem::StartRounds()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_RoundTimer))
	{
		return;
	}
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_RoundTimer, this, &UPDPoisonSubsystem::OnRound, PDPoisonStatics::RoundSeconds,
	                                  bLoops);
}

void UPDPoisonSubsystem::OnRound()
{
	struct FHurt
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		float Damage = 0.f;
	};
	TArray<FHurt, TInlineAllocator<32>> Round;
	for (auto It = M_Poisoned.CreateIterator(); It; ++It)
	{
		FPoison& Poison = It.Value();
		const float Seconds = FMath::Min(Poison.SecondsLeft, PDPoisonStatics::RoundSeconds);
		Poison.SecondsLeft -= Seconds;
		Round.Add({It.Key(), Poison.DamagePerSecond * Seconds});
		if (Poison.SecondsLeft <= 0.f)
		{
			It.RemoveCurrent();
		}
	}
	// After the walk over the map: a death can do anything, also poison or free others.
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Radiation);
	for (const FHurt& Hurt : Round)
	{
		ASquadUnit* const Soldier = Hurt.Soldier.Get();
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			M_Poisoned.Remove(Hurt.Soldier);
			continue;
		}
		ShowOnSquad(*Soldier);
		(void)Soldier->TakeDamage(Hurt.Damage, DamageEvent, nullptr, nullptr);
	}
	if (M_Poisoned.IsEmpty() && IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_RoundTimer);
	}
}

void UPDPoisonSubsystem::ShowOnSquad(const ASquadUnit& Soldier)
{
	if (not Soldier.GetHasSquadController())
	{
		return;
	}
	const ASquadController* const Squad = Soldier.GetSquadControllerChecked();
	UBehaviourComp* const Behaviours = IsValid(Squad) ? Squad->FindComponentByClass<UBehaviourComp>() : nullptr;
	if (not IsValid(Behaviours))
	{
		return;
	}
	if (UBehaviour* const Shown = Behaviours->GetBehaviourByClass(UPDPoisonBehaviour::StaticClass()))
	{
		Shown->RefreshLifetime();
		return;
	}
	Behaviours->AddBehaviour(UPDPoisonBehaviour::StaticClass());
}
