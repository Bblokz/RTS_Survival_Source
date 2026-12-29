#include "../Resolve/CoopEncounter.h"

#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyTrainingHelpers/EnemyTrainingHelpers.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace CoopEncounter
{
	struct FPriceBuilder
	{
		TArray<FCoopPrice> Rows;
		void Add(const TCHAR* Type, const int32 Points, const int32 Numerator,
			const int32 Denominator, const bool bEstimated, const bool bCombat, const bool bComparison)
		{
			FCoopPrice& Price = Rows.AddDefaulted_GetRef();
			Price.Type = Type;
			Price.Points = Points;
			Price.Numerator = Numerator;
			Price.Denominator = Denominator;
			Price.Value = (Points * Numerator + Denominator / 2) / Denominator;
			Price.bEstimated = bEstimated;
			Price.bCombat = bCombat;
			Price.bComparison = bComparison;
		}

		void Squads()
		{
			Add(TEXT("Squad_Rus_Zis_57MM"), 10, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_53K_45MM"), 8, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_BS3_100MM"), 22, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Zis_76MM"), 15, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Bofors"), 15, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_KS30_130MM"), 35, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_M1938_122mm"), 35, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_B4_203mm"), 45, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_ML20_152mm"), 38, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_80mm_Mortar"), 10, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_120mm_Mortar"), 12, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Maxim"), 8, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_DShK"), 8, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Mosin"), 3, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Dyakonov"), 5, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_KorovinAssault"), 7, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_ROKS3_PPSH"), 6, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_HazmatEngineers"), 4, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_HazmatBazooka"), 4, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Okhotnik"), 4, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_LargePTRS"), 10, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_LargeMixBasic"), 10, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_RedHammer"), 10, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_RedHamerPTRS"), 12, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_LargeMixT2"), 12, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_ToxicGuard"), 15, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_GhostsOfStalingrad"), 15, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Kvarc77"), 25, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_Tucha12T"), 25, 1, 1, false, true, false);
			Add(TEXT("Squad_Rus_CortexOfficer"), 30, 1, 1, false, false, false);
		}

		void Vehicles()
		{
			Add(TEXT("Tank_Ba12"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_Ba14"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_ZilAmmo"), 10, 1, 5, false, false, false);
			Add(TEXT("Tank_ZilFuel"), 10, 1, 5, false, false, false);
			Add(TEXT("Tank_SovietTanker"), 10, 1, 5, false, false, false);
			Add(TEXT("Tank_BT7"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_T26"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_BT7_4"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_T26_OxTeam"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_T26_Weevils"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_GAZMM_72K"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_MS1"), 8, 1, 1, false, true, false);
			Add(TEXT("Tank_T70"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_T70F"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_76"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_76_Burdock"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_76_Stork"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_T70_CropDuster"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_T70_SeedDrill"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_BT7_Runner"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_T50"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_BTR152A"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_ZiS42"), 10, 1, 1, false, false, false);
			Add(TEXT("Tank_ZiS42_AA"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_M3_Halftrack"), 10, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_57"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_M17"), 12, 1, 1, false, true, false);
			Add(TEXT("Tank_T28"), 15, 1, 1, false, true, false);
			Add(TEXT("Tank_T28F"), 15, 1, 1, false, true, false);
			Add(TEXT("Tank_T28_Cheshuya"), 15, 1, 1, false, true, false);
			Add(TEXT("Tank_T28_Domna"), 15, 1, 1, false, true, false);
			Add(TEXT("Tank_T28_Harvest_ThreeSisters"), 15, 1, 1, false, true, false);
			Add(TEXT("Tank_T28_Harvest_ColdStore"), 15, 1, 1, false, true, false);
			Add(TEXT("Tank_T34_76"), 20, 1, 1, false, true, false);
			Add(TEXT("Tank_T34_AA"), 20, 1, 1, false, true, false);
			Add(TEXT("Tank_T34_76_Pastukh"), 26, 1, 1, false, true, false);
			Add(TEXT("Tank_T34E"), 25, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_122"), 25, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_122_Rezak"), 25, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_122_Kovsh"), 25, 1, 1, false, true, false);
			Add(TEXT("Tank_BM13"), 25, 1, 1, false, true, false);
			Add(TEXT("Tank_T34_85"), 28, 1, 1, false, true, false);
			Add(TEXT("Tank_T34_76_L"), 28, 1, 1, false, true, false);
			Add(TEXT("Tank_T34_100"), 30, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_85_L"), 30, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_85"), 28, 1, 1, false, true, false);
			Add(TEXT("Tank_T35"), 28, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_1"), 28, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_IS"), 28, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_1_Homestead"), 34, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_100"), 35, 1, 1, false, true, false);
			Add(TEXT("Tank_T44_100L"), 45, 1, 1, false, true, false);
			Add(TEXT("Tank_T44_155"), 42, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_2"), 40, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_1E"), 40, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_1_Arc"), 40, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_1_Garden"), 40, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_2_Kletka"), 40, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_2_Kuvalda"), 40, 1, 1, false, true, false);
			Add(TEXT("Tank_IS_1"), 50, 1, 1, false, true, false);
			Add(TEXT("Tank_IS_2"), 55, 1, 1, false, true, false);
			Add(TEXT("Tank_SU_152"), 55, 1, 1, false, true, false);
			Add(TEXT("Tank_ISU_152"), 55, 1, 1, false, true, false);
			Add(TEXT("Tank_ISU_130"), 60, 1, 1, false, true, false);
			Add(TEXT("Tank_KV3"), 60, 1, 1, false, true, false);
			Add(TEXT("Tank_IS6"), 75, 1, 1, false, true, false);
			Add(TEXT("Tank_SMK"), 70, 1, 1, false, true, false);
			Add(TEXT("Tank_IS_3"), 100, 1, 1, false, true, false);
			Add(TEXT("Tank_IS_3_Flame"), 100, 1, 1, false, true, false);
			Add(TEXT("Tank_KV_5"), 100, 1, 1, false, true, false);
		}

		void Supplemental()
		{
			Add(TEXT("Squad_Rus_ArmoredMosin"), 5, 1, 1, true, true, false);
			Add(TEXT("Squad_Rus_Medic"), 4, 1, 2, true, false, false);
			Add(TEXT("Squad_Rus_TankCrew"), 3, 0, 1, true, false, false);
			Add(TEXT("Tank_T34_Harvester"), 0, 1, 1, false, false, false);
			Add(TEXT("ZIL_Radio"), 0, 1, 1, false, false, false);
			Add(TEXT("UnarmedTransport"), 0, 1, 1, false, false, false);
			Add(TEXT("Aircraft_PE8"), 0, 1, 1, false, false, false);
			Add(TEXT("Aircraft_Sturmovic"), 20, 1, 1, true, true, false);
			Add(TEXT("Aircraft_Su2"), 20, 1, 1, true, true, false);
			Add(TEXT("Aircraft_Su2Attack"), 20, 1, 1, true, true, false);
			Add(TEXT("Aircraft_PE2"), 20, 1, 1, true, true, false);
			Add(TEXT("Aircraft_Yak"), 12, 1, 1, true, true, false);
			Add(TEXT("Aircraft_MiG21"), 12, 1, 1, true, true, false);
			Add(TEXT("Aircraft_PE8_Bombing"), 40, 1, 1, true, true, false);
			Add(TEXT("Aircraft_PE8_4x1000"), 40, 1, 1, true, true, false);
			Add(TEXT("Aircraft_PE8_1x3000"), 40, 1, 1, true, true, false);
			Add(TEXT("Tank_PzIII_J"), 9, 2, 1, false, false, true);
			Add(TEXT("Tank_PzIII_J_Commander"), 11, 2, 1, true, false, true);
			Add(TEXT("Tank_PzIV_F1_Commander"), 11, 2, 1, true, false, true);
			Add(TEXT("Tank_PzIV_F1"), 9, 2, 1, true, false, true);
			Add(TEXT("Tank_Wespe"), 8, 2, 1, true, false, true);
			Add(TEXT("Tank_Sdkfz251_Mortar"), 6, 2, 1, true, false, true);
			Add(TEXT("Tank_PzIV_70"), 14, 2, 1, true, false, true);
			Add(TEXT("Squad_Ger_PaK38"), 10, 1, 1, true, false, true);
			Add(TEXT("Squad_Ger_Scavengers"), 3, 1, 1, true, false, true);
			Add(TEXT("Tank_PzI_Harvester"), 0, 1, 1, false, false, true);
			Add(TEXT("DeployedHQ"), 0, 1, 1, false, false, true);
		}
	};

	static const TArray<FCoopPrice>& Catalogue()
	{
		static const TArray<FCoopPrice> Table = []()
		{
			FPriceBuilder Builder;
			Builder.Squads();
			Builder.Vehicles();
			Builder.Supplemental();
			return MoveTemp(Builder.Rows);
		}();
		return Table;
	}

	TArray<FCoopPrice> Prices()
	{
		return Catalogue();
	}

	const FCoopPrice* PriceFor(const FString& Type)
	{
		return Catalogue().FindByPredicate([&Type](const FCoopPrice& Price)
		{
			return Price.Type.Equals(Type, ESearchCase::CaseSensitive);
		});
	}

	int32 Value(const FString& Type)
	{
		const FCoopPrice* Price = PriceFor(Type);
		return Price ? Price->Value : INDEX_NONE;
	}

	bool VerifyCosts(FString& Error)
	{
		for (const FCoopPrice& Price : Catalogue())
		{
			if (Price.bEstimated || Price.bComparison || Price.Points == 0)
			{
				continue;
			}
			const bool bSquad = Price.Type.StartsWith(TEXT("Squad_"));
			const UEnum* Enum = bSquad ? StaticEnum<ESquadSubtype>() : StaticEnum<ETankSubtype>();
			const int64 Key = Enum->GetValueByNameString(Price.Type);
			if (Key == INDEX_NONE || Price.Points != (bSquad
				? EnemyTrainingHelpers::GetSquadTrainingPointCost(static_cast<ESquadSubtype>(Key))
				: EnemyTrainingHelpers::GetTankTrainingPointsCost(static_cast<ETankSubtype>(Key))))
			{
				Error = TEXT("TrainingCost:") + Price.Type;
				return false;
			}
		}
		return true;
	}
}
