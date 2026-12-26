// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisRetreat.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "CoopParisEnemyController.h"
#include "CoopParisSovietUnits.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairPostComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopParisRetreatPrivate
{
	constexpr double ArrivalCm = 1500.0;
	constexpr double LongestRetreatSeconds = 240.0;
	constexpr double OrderAgainSeconds = 5.0;
	// Every order searches a route across the map; more in one frame would be felt.
	constexpr int32 MostOrdersPerStep = 5;
	constexpr double LegExtentCm = 1500.0;
	// A leg point nearer than this has been reached.
	constexpr double LegReachedCm = 1500.0;
}

void FCoopParisRetreat::Begin(ACoopParisEnemyController& Controller, const FVector& Destination)
{
	bM_HasBegun = true;
	M_Destination = Destination;
	StopProducers(Controller);

	const TArray<AActor*> Units = CoopParisSovietUnits::ListMobile(Controller, Controller.GetControlledPlayer());
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	for (AActor* const Unit : Units)
	{
		if (ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			Squads.Add(Squad);
		}
		if (ATankMaster* const Tank = Cast<ATankMaster>(Unit))
		{
			Tanks.Add(Tank);
		}
	}
	if (UEnemyFormationController* const Formations = Controller.GetEnemyFormationController())
	{
		// Before the stop: a formation takes a unit that goes idle for one that arrived and sends it on.
		Formations->RemoveUnitsFromAnyFormation(Squads, Tanks);
	}
	for (AActor* const Unit : Units)
	{
		ICommands* const Commands = Cast<ICommands>(Unit);
		if (Commands && SkirmishUnitOrders::GetIsCombatUnit(*Unit))
		{
			// The route follows within seconds; until then nobody attacks on.
			Commands->StopCommand();
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS retreat squads=%d vehicles=%d"), Squads.Num(), Tanks.Num());
}

bool FCoopParisRetreat::GetMustRemove(const double DistanceCm, const double SecondsSinceSeen)
{
	using namespace CoopParisRetreatPrivate;
	return DistanceCm <= ArrivalCm || SecondsSinceSeen >= LongestRetreatSeconds;
}

void FCoopParisRetreat::Step(ACoopParisEnemyController& Controller)
{
	if (not bM_HasBegun)
	{
		return;
	}
	StopProducers(Controller);
	const double Now = Controller.GetWorld()->GetTimeSeconds();
	int32 Orders = 0;
	TArray<AActor*> Gone;
	for (AActor* const Unit : CoopParisSovietUnits::ListMobile(Controller, Controller.GetControlledPlayer()))
	{
		FLeaver& Leaver = M_Leavers.FindOrAdd(Unit, FLeaver{Now, {}});
		const double Distance = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), M_Destination);
		if (GetMustRemove(Distance, Now - Leaver.SeenAt))
		{
			Gone.Add(Unit);
			continue;
		}
		if (Orders < CoopParisRetreatPrivate::MostOrdersPerStep && SendOff(*Unit, Leaver, Now))
		{
			++Orders;
		}
	}
	for (AActor* const Unit : Gone)
	{
		M_Leavers.Remove(Unit);
		// As UEnemyRetreatController does: no death, and a squad takes its soldiers along. The guest is told by the net layer.
		if (IsValid(Unit) && Unit->Destroy())
		{
			++M_RemovedUnits;
		}
	}
}

bool FCoopParisRetreat::SendOff(AActor& Unit, FLeaver& Leaver, const double Now) const
{
	using namespace CoopParisRetreatPrivate;
	const bool bIsWaiting = Leaver.OrderedAt.IsSet()
		&& (Now - Leaver.OrderedAt.GetValue() < OrderAgainSeconds || not CoopParisSovietUnits::GetIsIdle(Unit));
	const ASquadController* const Squad = Cast<ASquadController>(&Unit);
	const bool bIsLoading = IsValid(Squad) && not Squad->GetIsSquadFullyLoadedAndInitialized();
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (bIsWaiting || bIsLoading || not Commands)
	{
		return false;
	}
	Leaver.OrderedAt = Now;
	const UCargoSquad* const Cargo = IsValid(Squad) ? Squad->FindComponentByClass<UCargoSquad>() : nullptr;
	if (IsValid(Cargo) && Cargo->GetIsInsideCargo())
	{
		constexpr bool bReplacesOrders = true;
		Commands->ExitCargo(bReplacesOrders);
		return false;
	}
	const FVector From = SkirmishUnitOrders::GetUnitLocation(Unit);
	constexpr float NoStaging = 0.f;
	const TArray<FVector> Route = FEnemyAttackRoute::BuildLeggedRoute(
		&Unit, From, M_Destination, EnemyAttackRouteConstants::DefaultMaxLegLength, NoStaging);
	const FVector* const Next = Route.FindByPredicate([&From](const FVector& Point)
	{
		return FVector::Dist2D(From, Point) > LegReachedCm;
	});
	SkirmishUnitOrders::IssueMove(Unit, Next ? *Next : M_Destination, LegExtentCm);
	return true;
}

void FCoopParisRetreat::StopProducers(ACoopParisEnemyController& Controller)
{
	FTimerManager& Timers = Controller.GetWorldTimerManager();
	TInlineComponentArray<UActorComponent*> Parts(&Controller);
	for (UActorComponent* const Part : Parts)
	{
		// Construction, walls, waves, scouts, escorts and abilities all think on timers of their own.
		Timers.ClearAllTimersForObject(Part);
	}
	if (UEnemyStrategicAIComponent* const Strategy = Controller.GetEnemyStrategicAIComponent())
	{
		FEnemyAIMissionSettings& Settings = Strategy->GetEditableStrategicAIBlackboard().StrategicAIMissionSettings;
		Settings.bAllowUnitTraining = false;
		Settings.bAllowBuilding = false;
	}
	if (UEnemyDirectControlComponent* const Pool = Controller.GetEnemyDirectControlComponent())
	{
		Pool->ClearDirectControlUnits();
	}
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&Controller);
	if (not IsValid(Units))
	{
		return;
	}
	const uint8 Player = static_cast<uint8>(Controller.GetControlledPlayer());
	for (const ABuildingExpansion* const Expansion : Units->GetPlayerBxps(Player))
	{
		if (IsValid(Expansion))
		{
			StopBuilding(*Expansion);
		}
	}
	for (const ATankMaster* const Tank : Units->GetTanksOfPlayerView(Player))
	{
		if (IsValid(Tank) && Tank->IsA<ANomadicVehicle>())
		{
			StopBuilding(*Tank);
		}
	}
}

void FCoopParisRetreat::StopBuilding(const AActor& Building)
{
	FTimerManager& Timers = Building.GetWorldTimerManager();
	TInlineComponentArray<UActorComponent*> Parts(&Building);
	for (UActorComponent* const Part : Parts)
	{
		if (UEnemyBuildingTrainerComponent* const Trainer = Cast<UEnemyBuildingTrainerComponent>(Part))
		{
			Trainer->CancelAllTraining();
			Trainer->SetIsPaused(true);
			continue;
		}
		// Only what sends units: the guns of the base keep firing.
		if (Part->IsA<USovietRefineryComponent>() || Part->IsA<UAirDropFieldComponent>()
			|| Part->IsA<UFuelDeliveryDepotComponent>() || Part->IsA<URepairPostComponent>())
		{
			Timers.ClearAllTimersForObject(Part);
		}
	}
}
