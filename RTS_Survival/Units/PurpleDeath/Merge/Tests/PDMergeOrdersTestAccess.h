#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

/** @brief Sets up an asset-free squad and inserts offers through the actual queue. */
struct FPDMergeOrdersTestAccess
{
	static int32 QueueMerge(UCommandData& Queue, AActor& Target, const FPDMergeOffer& Offer = {})
	{
		const int32 OfferId = PDMergeOrders::StoreOffer(Queue, Offer);
		if (Queue.AddAbilityToTCommands(EAbilityID::IdPDMerge, FVector::ZeroVector, &Target,
			FRotator::ZeroRotator, OfferId) == ECommandQueueError::NoError)
		{
			return OfferId;
		}
		PDMergeOrders::DropOffer(Queue, OfferId);
		return INDEX_NONE;
	}

	static void Clear(UCommandData& Queue)
	{
		Queue.ClearCommands(ECommandQueueClearReason::OwnerDestroyed);
	}

	static void Advance(UCommandData& Queue)
	{
		Queue.ExecuteCommand(false);
	}

	static UCommandData& SeedPack(ASquadController& Squad, UPlayerResourceManager& Resources,
		const TArray<ASquadUnit*>& Members)
	{
		Squad.M_TSquadUnits = Members;
		Squad.M_UnitCommandData = NewObject<UCommandData>(&Squad);
		UCommandData& Data = *Squad.M_UnitCommandData;
		Data.InitCommandData(&Squad);
		Data.SetPlayerResourceManger(&Resources);
		Data.SetAbilities({FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdPDMerge),
			FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdMove)});
		USquadReinforcementComponent* Reinforcement = Squad.GetSquadReinforcementComponent();
		Reinforcement->M_SquadController = &Squad;
		for (ASquadUnit* Member : Members)
		{
			Member->M_SquadController = &Squad;
			Member->HealthComponent = NewObject<USquadUnitHealthComponent>(Member);
			Member->HealthComponent->SetMaxHealth(100.f);
			Member->HealthComponent->SetCurrentHealth(100.f);
			Reinforcement->AddExpectedSquadUnitClass(Member->GetClass());
		}
		return Data;
	}

	static int32 Missing(const ASquadController& Squad)
	{
		TArray<TSubclassOf<ASquadUnit>> Classes;
		Squad.GetSquadReinforcementComponent()->GetMissingUnitClasses(Classes);
		return Classes.Num();
	}

	static int32 Completed(const ASquadController& Squad)
	{
		return Squad.M_UnitsCompletedCommand;
	}
};

#endif
