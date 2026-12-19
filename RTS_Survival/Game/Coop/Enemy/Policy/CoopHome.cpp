#include "CoopEnemyPolicy.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"

namespace CoopHome
{
	using ESite = EBuildingExpansionType;

	bool Armed(const int32 Type)
	{
		if (Type == INDEX_NONE)
		{
			return true;
		}
		switch (static_cast<ESite>(Type))
		{
		case ESite::BTX_Rus53KPit:
		case ESite::BTX_RusDShKPit:
		case ESite::BTX_Rus120MortarPit:
		case ESite::BTX_RusBS3Pit:
		case ESite::BTX_RusBunkerMG:
		case ESite::BTX_RusDomeBunker:
		case ESite::BTX_RusBoforsPosition:
		case ESite::BTX_RusColdMortar:
			return true;
		default:
			return false;
		}
	}

	bool Singleton(const ESite Type)
	{
		return Type == ESite::BTX_RusIndustrialRefinery || Type == ESite::BTX_RusConstructionCrane
			|| Type == ESite::BTX_RusResearchCenter;
	}
}

void FCoopEnemyPolicy::RecordBuilding(AActor& Building)
{
	if (auto* Site = Cast<ABuildingExpansion>(&Building))
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(Site) != CoopEnemy::Soviet)
		{
			M_Map.Fault(Site->GetFName(),TEXT("Invalid Soviet building owner"));
			return;
		}
		M_Buildings.Add(Site,static_cast<int32>(Site->GetBuildingExpansionType()));
		if (not M_Map.Buildings.Contains(&Building))
		{
			++M_Stats.Built;
			return;
		}
		auto* Manager = FRTS_Statics::GetGameUnitManager(Site);
		if (IsValid(Manager) && not Manager->GetPlayerBxps(CoopEnemy::Soviet).Contains(Site))
		{
			Manager->AddBxpForPlayer(Site,CoopEnemy::Soviet);
		}
	}
}

void FCoopEnemyPolicy::RecordMount(AActor& Turret)
{
	M_Buildings.Add(&Turret,INDEX_NONE);
}

bool FCoopEnemyPolicy::AllowSite(const FVector Point, const int32 Type) const
{
	if (War())
	{
		return true;
	}
	const auto Site = static_cast<EBuildingExpansionType>(Type);
	if (not Quiet() || not Local(Point) || Site == EBuildingExpansionType::BTX_RusLongCamoBunker)
	{
		return false;
	}
	int32 Armed = 0;
	for (const auto& Entry : M_Buildings)
	{
		auto* Unit = Entry.Key.Get();
		if (not IsValid(Unit) || not Unit->IsUnitAlive() || FRTSPlayers::GetOwningPlayerOfActor(Unit) != CoopEnemy::Soviet)
		{
			continue;
		}
		if (Entry.Value == Type && CoopHome::Singleton(Site))
		{
			return false;
		}
		Armed += CoopHome::Armed(Entry.Value);
	}
	return not CoopHome::Armed(Type) || Armed < M_Limits.Positions();
}
