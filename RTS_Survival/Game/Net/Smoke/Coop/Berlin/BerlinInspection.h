#pragma once

#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
/** @brief Read private policy counters only in integrated map-test builds. */
struct FBerlinInspection
{
	static const FCoopEnemyStats* Stats(const FCoopEnemyPolicy& Enemy)
	{
		return &Enemy.M_Stats;
	}

	static const FCoopUnitClaims* Claims(const FCoopEnemyPolicy& Enemy)
	{
		return &Enemy.M_Claims;
	}

	static TSharedPtr<const FCoopScriptJob> Battalion(const FCoopEnemyPolicy& Enemy)
	{
		for (const auto& Entry : Enemy.M_Jobs)
		{
			if (Entry.Value && Entry.Value->Spec.Kind == ECoopSource::Muster)
			{
				return Entry.Value;
			}
		}
		return nullptr;
	}

	static bool BuildingsAtHome(const FCoopEnemyPolicy& Enemy)
	{
		for (const auto& Entry : Enemy.M_Buildings)
		{
			const auto* Building = Entry.Key.Get();
			if (Building && Entry.Value != INDEX_NONE && not Enemy.M_Map.Buildings.Contains(Entry.Key)
				&& not Enemy.Local(Building->GetActorLocation()))
			{
				return false;
			}
		}
		return true;
	}
};
#endif
