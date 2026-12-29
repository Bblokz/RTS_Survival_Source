// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisEnemyPlan.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "CoopParisEnemyController.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace CoopParisEnemyPlanPrivate
{
	// The players are left some air until they hold this many crowns.
	constexpr int32 CrownsForFullPressure = 2;
	constexpr int32 SmallestGroup = 2;
	constexpr int32 EasedGroupLoss = 1;
	constexpr float EasedCounterattackFactor = 1.5f;
	constexpr float EasedArmyShare = 0.75f;

	int32 Scale(const int32 Units, const float Strength)
	{
		return FMath::Max(FMath::RoundToInt32(Units * Strength), Units > 0 ? 1 : 0);
	}

	FTrainingOption MakeTank(const ETankSubtype Tank)
	{
		return FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank));
	}

	FTrainingOption MakeSquad(const ESquadSubtype Squad)
	{
		return FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(Squad));
	}

	// A group waits this long for all its units.
	constexpr double FullGroupWaitSeconds = 40.0;

	// Outside gun range of most units that stand in the circle.
	constexpr double AssemblyDistanceCm = 5500.0;
	constexpr double WayOutDistancesCm[] = {2000.0, 4000.0, 7000.0, 12000.0};
	constexpr int32 Directions = 12;

	/** Horizontal directions, the wanted one first and then alternating to its left and right. */
	TArray<FVector> ListDirections(const FVector& Wanted)
	{
		const FVector First = Wanted.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		constexpr double StepDegrees = 360.0 / Directions;
		TArray<FVector> Result;
		Result.Reserve(Directions);
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const int32 Steps = (Index + 1) / 2;
			const double Side = Index % 2 == 0 ? 1.0 : -1.0;
			Result.Add(First.RotateAngleAxis(Side * Steps * StepDegrees, FVector::UpVector));
		}
		return Result;
	}
}

FCoopParisEnemyPace FCoopParisEnemyPlan::MakePace(const FCoopParisSovietNumbers& Numbers, const FCoopParisLevel& Level,
                                                  const FCoopParisEnemyView& View)
{
	using namespace CoopParisEnemyPlanPrivate;
	const bool bIsEased = View.PlayerCrowns < CrownsForFullPressure;
	const int32 OpenNests = FMath::Clamp(View.NestsOpened, 0, CoopParis::CrownCount);
	const bool bIsLastStand = OpenNests == CoopParis::CrownCount;
	const int32 Wanted = bIsLastStand ? Numbers.LastCounterattack : Numbers.Counterattack + Numbers.MorePerNest * OpenNests;
	const int32 FullSize = Scale(Wanted, Level.SovietStrength);

	FCoopParisEnemyPace Pace;
	Pace.GroupSize = FMath::Max(FullSize - (bIsEased ? EasedGroupLoss : 0), FMath::Min(FullSize, SmallestGroup));
	Pace.HomeGarrison = Scale(Numbers.HomeGarrison, Level.SovietStrength);
	Pace.TowerGarrison = Scale(Numbers.TowerGarrison, Level.SovietStrength);
	Pace.MetroGuards = Scale(Numbers.MetroGuards, Level.SovietStrength);
	Pace.CounterattackSeconds = Numbers.CounterattackSeconds * Level.SovietPauses * (bIsEased ? EasedCounterattackFactor : 1.f);
	Pace.RaidSize = Scale(Numbers.Raid, Level.SovietStrength);
	Pace.RaidSeconds = Numbers.RaidSeconds * Level.SovietPauses;
	Pace.ArmyLimit = FMath::Max(FMath::RoundToInt32(Level.SovietArmyLimit * (bIsEased ? EasedArmyShare : 1.f)), 1);
	return Pace;
}

FTrainingOption FCoopParisEnemyPlan::GetAttackOption(const int32 Index)
{
	using namespace CoopParisEnemyPlanPrivate;
	const FTrainingOption Kinds[] = {
		MakeTank(ETankSubtype::Tank_T34_76), MakeSquad(ESquadSubtype::Squad_Rus_Mosin), MakeTank(ETankSubtype::Tank_T70),
		MakeSquad(ESquadSubtype::Squad_Rus_Okhotnik), MakeTank(ETankSubtype::Tank_T34_85),
		MakeSquad(ESquadSubtype::Squad_Rus_Mosin)};
	return Kinds[Index % UE_ARRAY_COUNT(Kinds)];
}

FTrainingOption FCoopParisEnemyPlan::GetGarrisonOption(const ECoopParisCrown Crown, const int32 Index)
{
	using namespace CoopParisEnemyPlanPrivate;
	if (Crown == ECoopParisCrown::Invalides)
	{
		// A walled court with one gate: soldiers behind low cover and one gun.
		const FTrainingOption Court[] = {
			MakeSquad(ESquadSubtype::Squad_Rus_Mosin), MakeSquad(ESquadSubtype::Squad_Rus_Zis_76MM),
			MakeSquad(ESquadSubtype::Squad_Rus_Okhotnik), MakeSquad(ESquadSubtype::Squad_Rus_Mosin),
			MakeSquad(ESquadSubtype::Squad_Rus_Mosin), MakeSquad(ESquadSubtype::Squad_Rus_Okhotnik)};
		return Court[Index % UE_ARRAY_COUNT(Court)];
	}
	const FTrainingOption Kinds[] = {
		MakeSquad(ESquadSubtype::Squad_Rus_Mosin), MakeSquad(ESquadSubtype::Squad_Rus_Zis_76MM),
		MakeTank(ETankSubtype::Tank_T34_76), MakeSquad(ESquadSubtype::Squad_Rus_Okhotnik),
		MakeTank(ETankSubtype::Tank_T70), MakeTank(ETankSubtype::Tank_T34_85),
		MakeSquad(ESquadSubtype::Squad_Rus_53K_45MM), MakeSquad(ESquadSubtype::Squad_Rus_Mosin)};
	return Kinds[Index % UE_ARRAY_COUNT(Kinds)];
}

int32 FCoopParisEnemyPlan::GetSmallestGroup(const int32 GroupSize, const double SecondsOverdue)
{
	if (SecondsOverdue < CoopParisEnemyPlanPrivate::FullGroupWaitSeconds)
	{
		return GroupSize;
	}
	return FMath::Max(FMath::DivideAndRoundUp(GroupSize, 2), 1);
}

bool FCoopParisEnemyPlan::GetIsNearNest(const FVector& Location, const uint8 Nests, const FCoopParisEnemyPlaces& Places)
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const bool bIsLiving = (Nests & CoopParis::Bit(CoopParis::CrownAt(Index))) != 0;
		if (bIsLiving && FVector::Dist2D(Location, Places.Nests[Index]) < Places.NestReachCm)
		{
			return true;
		}
	}
	return false;
}

TOptional<ECoopParisCrown> FCoopParisEnemyPlan::GetSparedCrown(const FCoopParisEnemyView& View)
{
	const uint8 Counted = View.PlayerFlags & ~View.Swallowed;
	for (int32 Index = 0; View.bHasHoldFallen && Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		if (Counted == CoopParis::Bit(Crown))
		{
			return Crown;
		}
	}
	return {};
}

TOptional<ECoopParisCrown> FCoopParisEnemyPlan::PickTarget(const FCoopParisEnemyView& View, const uint8 Busy,
	const TConstArrayView<int32> Attacks, const FCoopParisEnemyPlaces& Places)
{
	const TOptional<ECoopParisCrown> Spared = GetSparedCrown(View);
	TOptional<ECoopParisCrown> Best;
	TTuple<bool, int32, double> BestRank;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		if (((View.SovietFlags | View.Swallowed | Busy) & CoopParis::Bit(Crown)) != 0 || Spared == Crown)
		{
			continue;
		}
		const TTuple<bool, int32, double> Rank(GetIsNearNest(Places.Crowns[Index], View.Nests, Places),
		                                      Attacks[Index],
		                                      FVector::Dist2D(Places.Crowns[Index], Places.Base));
		if (not Best.IsSet() || Rank < BestRank)
		{
			Best = Crown;
			BestRank = Rank;
		}
	}
	return Best;
}

TArray<FVector> FCoopParisEnemyPlan::ListAssemblies(const ECoopParisCrown Crown, const uint8 Nests,
	const FCoopParisEnemyPlaces& Places)
{
	using namespace CoopParisEnemyPlanPrivate;
	const FVector& Centre = Places.Crowns[static_cast<int32>(Crown)];
	TArray<FVector> Result;
	for (const FVector& Direction : ListDirections(Places.Base - Centre))
	{
		const FVector Place = Centre + Direction * AssemblyDistanceCm;
		if (not GetIsNearNest(Place, Nests, Places))
		{
			Result.Add(Place);
		}
	}
	return Result;
}

TArray<FVector> FCoopParisEnemyPlan::ListWaysOut(const FVector& From, const uint8 Nests,
	const FCoopParisEnemyPlaces& Places)
{
	using namespace CoopParisEnemyPlanPrivate;
	const TArray<FVector> WaysToGo = ListDirections(Places.Base - From);
	TArray<FVector> Result;
	for (const double Distance : WayOutDistancesCm)
	{
		for (const FVector& Direction : WaysToGo)
		{
			const FVector Place = From + Direction * Distance;
			if (not GetIsNearNest(Place, Nests, Places))
			{
				Result.Add(Place);
			}
		}
	}
	Result.Add(Places.Base);
	return Result;
}
