// Copyright (C) Bas Blokzijl - All rights reserved.

#include "InfantryKnockdown.h"

#include "BehSquadKnockedDown.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilityReads.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace InfantryKnockdownPrivate
{
	// World seconds until which each squad that stood up from a knockdown cannot be knocked down again. Keyed weakly:
	// destroyed squads (and those of an ended PIE session) are pruned when a new window starts.
	TMap<TWeakObjectPtr<const ASquadController>, double> RecoveryEndsAtSeconds;

	double GetWorldSeconds(const ASquadController& Squad)
	{
		const UWorld* World = Squad.GetWorld();
		return IsValid(World) ? World->GetTimeSeconds() : 0.0;
	}
}

bool FInfantryKnockdown::GetIsSoldierInTheOpen(const ASquadUnit& Soldier)
{
	// Riding on or inside a vehicle, garrisoned out of sight, or with no body to hit.
	// With one human player "hidden" includes the fog of player 1, as it always did; see GetIsHiddenFromBodyContact.
	if (FRTSHostVisibilityReads::GetIsHiddenFromBodyContact(Soldier) || IsValid(Soldier.GetAttachParentActor())
		|| Soldier.GetIsSquadInsideCargo())
	{
		return false;
	}
	const UCapsuleComponent* Capsule = Soldier.GetCapsuleComponent();
	return IsValid(Capsule) && Capsule->IsCollisionEnabled();
}

int32 FInfantryKnockdown::KnockDownSquads(const TMap<ASquadController*, TArray<ASquadUnit*>>& SurvivorsBySquad,
                                          const FVector& Epicenter)
{
	int32 KnockedDownCount = 0;
	for (const TPair<ASquadController*, TArray<ASquadUnit*>>& SquadSurvivors : SurvivorsBySquad)
	{
		ASquadController* Squad = SquadSurvivors.Key;
		// Already down (suppressed, or a crew in shock that owns the FullBody slot), or just up again from a knockdown:
		// the blast's damage is enough.
		if (not IsValid(Squad) || UBehSquadSuppressed::GetIsSquadSuppressed(*Squad) || GetIsInRecoveryWindow(*Squad))
		{
			continue;
		}
		if (not UBehSquadSuppressed::SuppressSquadOf(Squad, UBehSquadKnockedDown::StaticClass()))
		{
			continue;
		}
		const UBehaviourComp* BehaviourComp = Squad->GetBehaviourComponentOfSquad();
		UBehSquadKnockedDown* KnockedDown = IsValid(BehaviourComp)
			                                    ? Cast<UBehSquadKnockedDown>(BehaviourComp->GetBehaviourByClass(
				                                    UBehSquadKnockedDown::StaticClass()))
			                                    : nullptr;
		if (not IsValid(KnockedDown))
		{
			continue;
		}
		for (ASquadUnit* Soldier : SquadSurvivors.Value)
		{
			KnockedDown->KnockDownSoldier(Soldier, Epicenter);
		}
		KnockedDownCount += KnockedDown->GetKnockedDownCount();
	}
	return KnockedDownCount;
}

void FInfantryKnockdown::StartRecoveryWindow(const ASquadController& Squad)
{
	using namespace InfantryKnockdownPrivate;
	const double NowSeconds = GetWorldSeconds(Squad);
	for (auto It = RecoveryEndsAtSeconds.CreateIterator(); It; ++It)
	{
		const ASquadController* OtherSquad = It.Key().Get();
		if (not IsValid(OtherSquad) || It.Value() <= GetWorldSeconds(*OtherSquad))
		{
			It.RemoveCurrent();
		}
	}
	RecoveryEndsAtSeconds.Add(&Squad, NowSeconds + UBehSquadKnockedDown::GetRecoveryWindowSeconds());
}

bool FInfantryKnockdown::GetIsInRecoveryWindow(const ASquadController& Squad)
{
	using namespace InfantryKnockdownPrivate;
	const double* EndsAtSeconds = RecoveryEndsAtSeconds.Find(&Squad);
	return EndsAtSeconds != nullptr && GetWorldSeconds(Squad) < *EndsAtSeconds;
}
