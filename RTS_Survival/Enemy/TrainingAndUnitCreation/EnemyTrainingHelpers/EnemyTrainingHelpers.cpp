#include "EnemyTrainingHelpers.h"

#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyAITechLevel/EnemyAITechLevel.h"
#include "RTS_Survival/GameUI/ActionUI/ActionUIManager/ActionUIManager.h"

int32 EnemyTrainingHelpers::GetSquadTrainingPointCost(const ESquadSubtype SquadType)
{
	switch (SquadType)
	{
	case ESquadSubtype::Squad_Rus_Zis_57MM:
		return 10;
	case ESquadSubtype::Squad_Rus_53K_45MM:
		return 8;
	case ESquadSubtype::Squad_Rus_BS3_100MM:
		return 22;
	case ESquadSubtype::Squad_Rus_Zis_76MM:
	case ESquadSubtype::Squad_Rus_Bofors:
		return 15;
	case ESquadSubtype::Squad_Rus_KS30_130MM:
	case ESquadSubtype::Squad_Rus_M1938_122mm:
		return 35;
	case ESquadSubtype::Squad_Rus_B4_203mm:
		return 45;
	case ESquadSubtype::Squad_Rus_ML20_152mm:
		return 38;
	case ESquadSubtype::Squad_Rus_80mm_Mortar:
		return 10;
	case ESquadSubtype::Squad_Rus_120mm_Mortar:
		return 12;
	case ESquadSubtype::Squad_Rus_Maxim:
	case ESquadSubtype::Squad_Rus_DShK:
		return 8;
	case ESquadSubtype::Squad_Rus_Mosin:
		return 3;
	case ESquadSubtype::Squad_Rus_Dyakonov:
		return 5;
	case ESquadSubtype::Squad_Rus_KorovinAssault:
		return 7;
	case ESquadSubtype::Squad_Rus_ROKS3_PPSH:
		return 6;
	case ESquadSubtype::Squad_Rus_HazmatEngineers:
	case ESquadSubtype::Squad_Rus_HazmatBazooka:
	case ESquadSubtype::Squad_Rus_Okhotnik:
		return 4;
	case ESquadSubtype::Squad_Rus_LargePTRS:
	case ESquadSubtype::Squad_Rus_LargeMixBasic:
	case ESquadSubtype::Squad_Rus_RedHammer:
		return 10;
	case ESquadSubtype::Squad_Rus_RedHamerPTRS:
	case ESquadSubtype::Squad_Rus_LargeMixT2:
		return 12;
	case ESquadSubtype::Squad_Rus_ToxicGuard:
	case ESquadSubtype::Squad_Rus_GhostsOfStalingrad:
		return 15;
	case ESquadSubtype::Squad_Rus_Kvarc77:
	case ESquadSubtype::Squad_Rus_Tucha12T:
		return 25;
	case ESquadSubtype::Squad_Rus_CortexOfficer:
		return 30;
	default:
		break;
	}
	RTSFunctionLibrary::ReportError(TEXT(
		"GetSquadTrainingPointCost was called with an invalid squad type. Returning 10 cost."
		"\n type: " + UEnum::GetValueAsString(SquadType)));
	return 10;
}

int32 EnemyTrainingHelpers::GetTankTrainingPointsCost(const ETankSubtype TankType)
{
	switch (TankType)
	{
	case ETankSubtype::Tank_Ba12:
	case ETankSubtype::Tank_Ba14:
	case ETankSubtype::Tank_ZilAmmo:
	case ETankSubtype::Tank_ZilFuel:
	case ETankSubtype::Tank_SovietTanker:
	case ETankSubtype::Tank_BT7:
	case ETankSubtype::Tank_T26:
	case ETankSubtype::Tank_BT7_4:
	case ETankSubtype::Tank_T26_OxTeam:
	case ETankSubtype::Tank_T26_Weevils:
	// Unarmoured truck with a single 25mm AA gun: priced with the light trucks and armoured cars.
	case ETankSubtype::Tank_GAZMM_72K:
	case ETankSubtype::Tank_ZiS42:
	case ETankSubtype::Tank_M3_Halftrack:
		return 10;
	// The cheapest, weakest Soviet tank.
	case ETankSubtype::Tank_MS1:
		return 8;
	case ETankSubtype::Tank_T70:
	case ETankSubtype::Tank_T70F:
	case ETankSubtype::Tank_SU_76:
	case ETankSubtype::Tank_SU_76_Burdock:
	case ETankSubtype::Tank_SU_76_Stork:
	case ETankSubtype::Tank_T70_CropDuster:
	case ETankSubtype::Tank_T70_SeedDrill:
	case ETankSubtype::Tank_BT7_Runner:
	// Better armoured and faster than the T-70 with the same 45mm gun.
	case ETankSubtype::Tank_T50:
	// Thin armoured car, but the twin KPV shreds infantry and aircraft.
	case ETankSubtype::Tank_BTR152A:
	case ETankSubtype::Tank_ZiS42_AA:
	case ETankSubtype::Tank_SU_57:
	case ETankSubtype::Tank_M17:
		return 12;
	case ETankSubtype::Tank_T28:
	case ETankSubtype::Tank_T28F:
	case ETankSubtype::Tank_T28_Cheshuya:
	case ETankSubtype::Tank_T28_Domna:
	case ETankSubtype::Tank_T28_Harvest_ThreeSisters:
	case ETankSubtype::Tank_T28_Harvest_ColdStore:
		return 15;

	case ETankSubtype::Tank_T34_76:
	case ETankSubtype::Tank_T34_AA:
		return 20;

	case ETankSubtype::Tank_T34_76_Pastukh:
		return 26;

	case ETankSubtype::Tank_T34E:
	case ETankSubtype::Tank_SU_122:
	case ETankSubtype::Tank_SU_122_Rezak:
	case ETankSubtype::Tank_SU_122_Kovsh:
	// Fragile truck, but a full rocket salvo is worth a mid-tier artillery piece.
	case ETankSubtype::Tank_BM13:
		return 25;

	case ETankSubtype::Tank_T34_85:
	case ETankSubtype::Tank_T34_85_Karusel:
	case ETankSubtype::Tank_T34_85_Yozh:
	case ETankSubtype::Tank_T34_85_Rubin:
	case ETankSubtype::Tank_T34_76_L:
		return 28;
	case ETankSubtype::Tank_T34_100:
	case ETankSubtype::Tank_T34_100_Yozh:
	case ETankSubtype::Tank_T34_100_Nakal:
	case ETankSubtype::Tank_SU_85_L:
		return 30;
	case ETankSubtype::Tank_SU_85:
	case ETankSubtype::Tank_T35:
	case ETankSubtype::Tank_KV_1:
	case ETankSubtype::Tank_KV_IS:
		return 28;
	case ETankSubtype::Tank_KV_1_Homestead:
		return 34;
	case ETankSubtype::Tank_SU_100:
	case ETankSubtype::Tank_SU_100_Thresher:
	case ETankSubtype::Tank_SU_100_RedSickle:
		return 35;
	case ETankSubtype::Tank_T44_100L:
		return 45;
	case ETankSubtype::Tank_T44_155:
		return 42;
	case ETankSubtype::Tank_KV_2:
	case ETankSubtype::Tank_KV_1E:
	case ETankSubtype::Tank_KV_1_Arc:
	case ETankSubtype::Tank_KV_1_Garden:
	case ETankSubtype::Tank_KV_2_Kletka:
	case ETankSubtype::Tank_KV_2_Kuvalda:
		return 40;
	case ETankSubtype::Tank_IS_1:
		return 50;
	case ETankSubtype::Tank_IS_2:
	case ETankSubtype::Tank_SU_152:
	case ETankSubtype::Tank_ISU_152:
		return 55;
	case ETankSubtype::Tank_ISU_130:
	case ETankSubtype::Tank_KV3:
		return 60;
	case ETankSubtype::Tank_IS6:
		return 75;
	case ETankSubtype::Tank_SMK:
		return 70;
	case ETankSubtype::Tank_IS_3:
	case ETankSubtype::Tank_IS_3_Flame:
	case ETankSubtype::Tank_KV_5:
		return 100;
	default:
		break;
	}
	RTSFunctionLibrary::ReportError(TEXT(
		"GetTankTrainingPointsCost was called with an invalid tank type. Returning 10 cost."
		"\n type: " + UEnum::GetValueAsString(TankType)));
	return 10;
}

bool EnemyTrainingHelpers::GetIsTechLevelUnlockedByBxpCounts(
	const FEnemyTrainingOptionsForTechLevel& TrainingOptions,
	const TMap<EBuildingExpansionType, int32>& BxpCountsByType)
{
	if (TrainingOptions.TypesUnlockingThisLevel.IsEmpty())
	{
		return false;
	}
	const bool bRequireAll = TrainingOptions.bRequireAllTypesUnlockingThisLevel;
	for (const EBuildingExpansionType RequiredBxpType : TrainingOptions.TypesUnlockingThisLevel)
	{
		const int32* const BxpCount = BxpCountsByType.Find(RequiredBxpType);
		const bool bHasType = BxpCount != nullptr && *BxpCount > 0;
		if (bHasType && not bRequireAll)
		{
			return true;
		}
		if (not bHasType && bRequireAll)
		{
			return false;
		}
	}
	// Any-of: none was found. All-of: every one was found.
	return bRequireAll;
}

void EnemyTrainingHelpers::UpdateTechLevelUnlockedMapForOptions(
	TMap<EEnemyAITechLevel, bool>& TechLevelUnlockedMap,
	const FEnemyTrainingOptionsForTechLevel& TrainingOptions,
	const TMap<EBuildingExpansionType, int32>& BxpCountsByType)
{
	TechLevelUnlockedMap.Add(
		TrainingOptions.TechLevel,
		GetIsTechLevelUnlockedByBxpCounts(TrainingOptions, BxpCountsByType));
}
