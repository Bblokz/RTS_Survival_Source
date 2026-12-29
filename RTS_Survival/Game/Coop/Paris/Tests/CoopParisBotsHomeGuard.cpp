// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBots.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SlateWrapperTypes.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisHomeGuard, Log, All);

namespace CoopParisBotsHomeGuardPrivate
{
	constexpr int32 Guards = 2;
	// It is quiet when nothing has hit the headquarters for so long.
	constexpr double QuietSeconds = 20.0;
	constexpr double ThreatCm = 9000.0;

	double GetDistance(AActor& Unit, const FVector& Place)
	{
		return FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Place);
	}

	template <typename UnitType>
	void FindNearestSoviets(const UWorld& World, const FVector& Home, const uint8 Player, AActor*& Nearest)
	{
		for (TActorIterator<UnitType> It(&World); It; ++It)
		{
			const bool bCounts = RTSFunctionLibrary::RTSIsValid(*It)
				&& FRTSPlayers::GetOwningPlayerOfActor(*It) == FRTSMatchSlots::Soviet
				&& GetDistance(**It, Home) < ThreatCm && RTSFunctionLibrary::RTSIsVisibleTarget(*It, Player);
			Nearest = bCounts && (Nearest == nullptr || GetDistance(**It, Home) < GetDistance(*Nearest, Home)) ? *It : Nearest;
		}
	}
}

void FCoopParisBots::StepHomeGuard(const UWorld& World, const FVector& Home, const uint8 Player)
{
	using namespace CoopParisBotsHomeGuardPrivate;
	FSide& Side = M_Sides[Player - 1];
	const ANomadicVehicle* const Headquarters = EnemyMissionPlayers::LivingHQ(&World, Player);
	const UHealthComponent* const Health = IsValid(Headquarters) ? Headquarters->GetHealthComponent() : nullptr;
	const float Share = IsValid(Health) ? Health->GetHealthPercentage() : 0.f;
	Side.HomeHitAt = Share < Side.HomeHealth ? M_Seconds : Side.HomeHitAt;
	Side.HomeHealth = Share;
	const bool bIsAlarmed = Side.HomeHitAt > 0.0 && M_Seconds - Side.HomeHitAt < QuietSeconds;
	if (bIsAlarmed != Side.bIsHomeAlarmed)
	{
		Side.bIsHomeAlarmed = bIsAlarmed;
		UE_LOG(LogCoopParisHomeGuard, Display, TEXT("RTS_PARIS_GUARD t=%.0f %s %s hq=%.2f"), M_Seconds,
		       Player == FRTSMatchSlots::Host ? TEXT("south") : TEXT("north"), bIsAlarmed ? TEXT("called") : TEXT("quiet"), Share);
	}
	ChooseHomeGuards(Home, Player);
}

void FCoopParisBots::ChooseHomeGuards(const FVector& Home, const uint8 Player)
{
	using namespace CoopParisBotsHomeGuardPrivate;
	FSide& Side = M_Sides[Player - 1];
	int32 Called = 0;
	for (TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : Side.Units)
	{
		Entry.Value.bDefendsHome &= Side.bIsHomeAlarmed;
		Called += Entry.Value.bDefendsHome && RTSFunctionLibrary::RTSIsValid(Entry.Key.Get()) ? 1 : 0;
	}
	while (Side.bIsHomeAlarmed && Called < Guards)
	{
		FSoldierJob* Best = nullptr;
		double BestDistance = TNumericLimits<double>::Max();
		for (TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : Side.Units)
		{
			AActor* const Unit = Entry.Key.Get();
			const bool bCounts = RTSFunctionLibrary::RTSIsValid(Unit) && not Entry.Value.bDefendsHome
				&& Entry.Value.Job != EJob::Mechanic && not Entry.Value.bIsMending;
			if (bCounts && GetDistance(*Unit, Home) < BestDistance)
			{
				Best = &Entry.Value;
				BestDistance = GetDistance(*Unit, Home);
			}
		}
		if (Best == nullptr)
		{
			return;
		}
		Best->bDefendsHome = true;
		++Called;
	}
}

FCoopParisBots::FGoal FCoopParisBots::FindHomeGoal(const UWorld& World, const FVector& Home, const uint8 Player)
{
	using namespace CoopParisBotsHomeGuardPrivate;
	constexpr double GuardStandCm = 1500.0;
	AActor* Nearest = nullptr;
	FindNearestSoviets<ASquadController>(World, Home, Player, Nearest);
	FindNearestSoviets<ATankMaster>(World, Home, Player, Nearest);
	FGoal Goal;
	// The name changes with the enemy, so the guards get a new order for each one.
	Goal.Name = Nearest ? TEXT("Guard_") + Nearest->GetName() : FString(TEXT("Guard_home"));
	Goal.Place = Nearest ? SkirmishUnitOrders::GetUnitLocation(*Nearest) : Home;
	Goal.StandCm = GuardStandCm;
	return Goal;
}
#endif
