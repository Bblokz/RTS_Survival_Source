// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisSovietUnits.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "CoopParisEnemyController.h"
#include "CoopParisSetDown.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopParisSovietUnitsPrivate
{
	const FVector NavExtent(600.0, 600.0, 2000.0);
	constexpr double LiftCm = 50.0;
	constexpr double GateDistanceCm = 5500.0;
	constexpr double SpreadCm = 900.0;
	// The golden angle spreads units without two of them on one spot.
	constexpr double SpreadDegrees = 137.5;

	FVector FindSpot(const UWorld& World, const bool bIsOnFoot, const FVector& Place, const FVector& Goal)
	{
		if (const TOptional<FVector> Ground = FCoopParisSetDown(World, bIsOnFoot, Goal).Find(Place); Ground.IsSet())
		{
			return Ground.GetValue();
		}
		UE_LOG(LogTemp, Warning, TEXT("RTS_PARIS set_down found no ground with a way out near (%.0f,%.0f)"), Place.X, Place.Y);
		// Better a unit on the nearest ground than none: the match counts on it.
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Found;
		const bool bIsFound = IsValid(Navigation) && Navigation->ProjectPointToNavigation(Place, Found, NavExtent);
		return bIsFound ? Found.Location : Place;
	}

	void OnCalledIn(const ACoopParisEnemyController& Controller, AActor* const Unit, const TFunction<void(AActor&)>& OnReady)
	{
		if (not IsValid(Unit))
		{
			RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a Soviet unit did not appear."));
			return;
		}
		CoopParisSovietUnits::HideUntilSeen(*Unit);
		if (ASquadController* const Squad = Cast<ASquadController>(Unit);
			Squad && not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			Squad->OnSquadFullyLoaded.AddWeakLambda(&Controller, [](ASquadController* const Loaded)
			{
				if (IsValid(Loaded))
				{
					CoopParisSovietUnits::HideUntilSeen(*Loaded);
				}
			});
		}
		OnReady(*Unit);
	}
}

TArray<AActor*> CoopParisSovietUnits::ListMobile(const UObject& Context, const int32 Player)
{
	TArray<AActor*> Units;
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Context);
	if (not IsValid(Manager))
	{
		return Units;
	}
	for (ATankMaster* const Tank : Manager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
	{
		const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Tank);
		const bool bIsBuilding = IsValid(Nomadic) && Nomadic->GetNomadicStatus() != ENomadStatus::Truck;
		if (RTSFunctionLibrary::RTSIsValid(Tank) && not bIsBuilding)
		{
			Units.Add(Tank);
		}
	}
	TSet<AActor*> Squads;
	for (const ASquadUnit* const Soldier : Manager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
	{
		ASquadController* const Squad = IsValid(Soldier) ? Soldier->GetSquadControllerChecked().Get() : nullptr;
		if (RTSFunctionLibrary::RTSIsValid(Squad))
		{
			Squads.Add(Squad);
		}
	}
	Units.Append(Squads.Array());
	return Units;
}

ANomadicVehicle* CoopParisSovietUnits::FindHeadquarters(const UObject& Context, const int32 Player)
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Context);
	if (not IsValid(Manager))
	{
		return nullptr;
	}
	for (ATankMaster* const Tank : Manager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
	{
		ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Tank);
		const URTSComponent* const Identity = IsValid(Nomadic) ? Nomadic->GetRTSComponent() : nullptr;
		if (RTSFunctionLibrary::RTSIsValid(Nomadic) && IsValid(Identity)
			&& Identity->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_RusHq)
		{
			return Nomadic;
		}
	}
	return nullptr;
}

void CoopParisSovietUnits::HideUntilSeen(AActor& Unit)
{
	TArray<AActor*> Actors = {&Unit};
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		Actors.Append(Squad->GetSquadUnitsChecked());
	}
	for (const AActor* const Actor : Actors)
	{
		if (UFowComp* const Fog = IsValid(Actor) ? Actor->FindComponentByClass<UFowComp>() : nullptr)
		{
			Fog->StartFowNowHiddenUntilSeen();
		}
	}
}

bool CoopParisSovietUnits::GetIsIdle(AActor& Unit)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	return Commands && Commands->GetIsUnitIdle();
}

bool CoopParisSovietUnits::GetIsEngineers(const AActor& Unit)
{
	const URTSComponent* const Identity = Unit.FindComponentByClass<URTSComponent>();
	return IsValid(Identity) && Identity->GetUnitType() == EAllUnitType::UNType_Squad
		&& static_cast<ESquadSubtype>(Identity->GetUnitSubType()) == ESquadSubtype::Squad_Rus_HazmatEngineers;
}

FVector CoopParisSovietUnits::GetGate(const FVector& Base, const FVector& Target)
{
	return Base + (Target - Base).GetSafeNormal2D() * CoopParisSovietUnitsPrivate::GateDistanceCm;
}

FVector CoopParisSovietUnits::Spread(const FVector& Centre, const int32 Index)
{
	using namespace CoopParisSovietUnitsPrivate;
	const double RadiusCm = Index == 0 ? 0.0 : SpreadCm;
	return Centre + FRotator(0.0, SpreadDegrees * Index, 0.0).Vector() * RadiusCm;
}

bool CoopParisSovietUnits::CallIn(ACoopParisEnemyController& Controller, const FTrainingOption& Option,
                                  const FVector& Place, const FVector& Facing, const FVector& Goal,
                                  TFunction<void(AActor&)> OnReady)
{
	using namespace CoopParisSovietUnitsPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
	if (not IsValid(Spawner))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: no Soviet unit can come, the spawner is missing."));
		return false;
	}
	const bool bIsOnFoot = Option.UnitType == EAllUnitType::UNType_Squad;
	const FVector Spot = FindSpot(*Controller.GetWorld(), bIsOnFoot, Place, Goal) + FVector(0.0, 0.0, LiftCm);
	const int32 Player = Controller.GetControlledPlayer();
	constexpr int32 NoId = 0;
	const TWeakObjectPtr<ACoopParisEnemyController> WeakController(&Controller);
	const bool bIsStarted = Spawner->AsyncSpawnOptionForPlayer(
		Player, Option, Spot, WeakController, NoId,
		[WeakController, OnReady = MoveTemp(OnReady)](const FTrainingOption&, AActor* const Unit, int32)
		{
			if (WeakController.IsValid())
			{
				OnCalledIn(*WeakController, Unit, OnReady);
			}
		}, Facing.GetSafeNormal2D().Rotation(), Controller.GetSpawnOwnerOverride());
	if (not bIsStarted)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a Soviet unit could not be made."));
	}
	return bIsStarted;
}

void CoopParisSovietUnits::GiveToPool(const ACoopParisEnemyController& Controller, AActor& Unit)
{
	Unit.Tags.Remove(SkirmishSupplyCapture::CapturerTag);
	if (UEnemyStrategicAIComponent* const Strategy = Controller.GetEnemyStrategicAIComponent())
	{
		// Also right for a squad whose soldiers still load.
		Strategy->RegisterDroppedUnitWithBlackboardWhenReady(&Unit);
	}
}

bool CoopParisSovietUnits::TryTakeFromPool(const ACoopParisEnemyController& Controller, const int32 Fewest,
                                           const int32 Most, TArray<AActor*>& OutUnits)
{
	UEnemyDirectControlComponent* const Pool = Controller.GetEnemyDirectControlComponent();
	const auto GetCanFight = [](AActor& Unit)
	{
		return SkirmishUnitOrders::GetIsCombatUnit(Unit) && not GetIsEngineers(Unit);
	};
	if (not IsValid(Pool) || not SkirmishUnitOrders::TryTakeMatchingGroupFromPool(
		*Pool, Controller.GetControlledPlayer(), Fewest, Most, GetCanFight, OutUnits))
	{
		return false;
	}
	for (AActor* const Unit : OutUnits)
	{
		Unit->Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	}
	return true;
}

int32 CoopParisSovietUnits::CountFighters(const ACoopParisEnemyController& Controller)
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Controller);
	return IsValid(Manager)
		? SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Controller.GetControlledPlayer()).Num() : 0;
}
