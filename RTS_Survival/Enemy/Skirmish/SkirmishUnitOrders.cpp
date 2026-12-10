#include "SkirmishUnitOrders.h"

// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Algo/RandomShuffle.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyTrainedUnitStandSpots.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace
{
	/** The navmesh of the unit's own agent; null for a squad whose soldiers are not there yet. */
	const ANavigationData* GetNavigationOfUnit(UWorld* World, AActor& Unit)
	{
		ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not IsValid(Squad))
		{
			return EnemyTrainedUnitStandSpots::GetNavDataForUnit(World, &Unit);
		}
		const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
		for (const ASquadUnit* Soldier : Soldiers)
		{
			if (IsValid(Soldier))
			{
				return EnemyTrainedUnitStandSpots::GetNavDataForUnit(World, Soldier);
			}
		}
		return nullptr;
	}

	bool GetIsHazmatEngineers(const AActor& Unit)
	{
		const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent) && RTSComponent->GetUnitType() == EAllUnitType::UNType_Squad
			&& static_cast<ESquadSubtype>(RTSComponent->GetUnitSubType()) == ESquadSubtype::Squad_Rus_HazmatEngineers;
	}
}

const TCHAR* SkirmishUnitOrders::ToString(const ESkirmishOrderResult Result)
{
	switch (Result)
	{
	case ESkirmishOrderResult::Issued:
		return TEXT("issued");
	case ESkirmishOrderResult::NoCommandInterface:
		return TEXT("no_commands");
	case ESkirmishOrderResult::UnitBusy:
		return TEXT("busy");
	case ESkirmishOrderResult::CannotAttack:
		return TEXT("cannot_attack");
	case ESkirmishOrderResult::OffNavmesh:
		return TEXT("off_navmesh");
	default:
		return TEXT("command_refused");
	}
}

FVector SkirmishUnitOrders::GetUnitLocation(AActor& Unit)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	return IsValid(Squad) ? Squad->GetSquadLocation() : Unit.GetActorLocation();
}

bool SkirmishUnitOrders::GetIsFreeForOrders(AActor& Unit)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (not Commands)
	{
		return false;
	}
	return Commands->GetIsUnitIdle() || Commands->GetActiveCommandID() == EAbilityID::IdMove;
}

bool SkirmishUnitOrders::GetIsCombatUnit(AActor& Unit)
{
	if (not RTSFunctionLibrary::RTSIsValid(&Unit) || FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(&Unit))
	{
		return false;
	}
	// Trucks pack up for nothing and a deployed gun already covers its arc: neither joins a mobile group.
	if (Unit.IsA<ANomadicVehicle>() || Unit.IsA<ATeamWeaponController>())
	{
		return false;
	}
	ICommands* const Commands = Cast<ICommands>(&Unit);
	return Commands && Commands->HasAbility(EAbilityID::IdAttack);
}

bool SkirmishUnitOrders::TryProjectForUnit(AActor& Unit, const FVector& Location, const double Extent,
	FVector& OutLocation)
{
	UWorld* const World = Unit.GetWorld();
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (not IsValid(Navigation))
	{
		return false;
	}
	// Null (a squad still loading its soldiers) projects onto the default navmesh.
	const ANavigationData* const NavData = GetNavigationOfUnit(World, Unit);
	FNavLocation Projected;
	if (not Navigation->ProjectPointToNavigation(Location, Projected, FVector(Extent), NavData))
	{
		return false;
	}
	OutLocation = Projected.Location;
	return true;
}

ESkirmishOrderResult SkirmishUnitOrders::IssueAttackMove(AActor& Unit, const FVector& Location,
	const double ProjectionExtent)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (not Commands)
	{
		return ESkirmishOrderResult::NoCommandInterface;
	}
	if (not Commands->HasAbility(EAbilityID::IdAttack))
	{
		return ESkirmishOrderResult::CannotAttack;
	}
	FVector Destination = FVector::ZeroVector;
	if (not TryProjectForUnit(Unit, Location, ProjectionExtent, Destination))
	{
		return ESkirmishOrderResult::OffNavmesh;
	}
	constexpr bool bSetUnitToIdle = true;
	const FRotator Facing = (Destination - GetUnitLocation(Unit)).Rotation();
	return Commands->AttackMoveToLocation(Destination, bSetUnitToIdle, Facing) == ECommandQueueError::NoError
		       ? ESkirmishOrderResult::Issued
		       : ESkirmishOrderResult::CommandRefused;
}

void SkirmishUnitOrders::ReturnToPoolWhenDone(AActor& Unit)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (not Commands)
	{
		return;
	}
	constexpr bool bSetUnitToIdle = false;
	Commands->RegisterAsBlackboardIdle(bSetUnitToIdle);
}

TArray<AActor*> SkirmishUnitOrders::GetFreePoolUnits(const UEnemyDirectControlComponent& DirectControl,
	const int32 Player)
{
	const TArray<TWeakObjectPtr<AActor>> RetreatingUnits = DirectControl.GetRetreatGroupUnitsToExclude();
	const TArray<AActor*> PoolUnits = DirectControl.GetRegisteredDirectControlUnits();
	TArray<AActor*> FreeUnits;
	FreeUnits.Reserve(PoolUnits.Num());
	for (AActor* PoolUnit : PoolUnits)
	{
		if (not IsValid(PoolUnit) || FRTSPlayers::GetOwningPlayerOfActor(PoolUnit) != Player
			|| RetreatingUnits.Contains(PoolUnit))
		{
			continue;
		}
		ICommands* const Commands = Cast<ICommands>(PoolUnit);
		if (Commands && Commands->HasAbility(EAbilityID::IdAttack) && GetIsFreeForOrders(*PoolUnit))
		{
			FreeUnits.Add(PoolUnit);
		}
	}
	return FreeUnits;
}

bool SkirmishUnitOrders::TryTakeGroupFromPool(UEnemyDirectControlComponent& DirectControl, const int32 Player,
	const int32 MinimumUnits, const int32 MaximumUnits, TArray<AActor*>& OutGroup)
{
	OutGroup.Reset();
	TArray<AActor*> FreeUnits = GetFreePoolUnits(DirectControl, Player);
	if (FreeUnits.Num() < FMath::Max(1, MinimumUnits))
	{
		return false;
	}
	Algo::RandomShuffle(FreeUnits);
	// Engineers repair and build: a group takes them only when nothing else is free.
	FreeUnits.StableSort([](const AActor& First, const AActor& Second)
	{
		return not GetIsHazmatEngineers(First) && GetIsHazmatEngineers(Second);
	});
	const int32 GroupSize = FMath::Min(FreeUnits.Num(), FMath::RandRange(MinimumUnits, FMath::Max(MinimumUnits, MaximumUnits)));
	for (int32 UnitIndex = 0; UnitIndex < GroupSize; ++UnitIndex)
	{
		AActor* const Unit = FreeUnits[UnitIndex];
		if (DirectControl.DeregisterDirectControlUnit(Unit))
		{
			OutGroup.Add(Unit);
		}
	}
	return OutGroup.Num() > 0;
}

TArray<AActor*> SkirmishUnitOrders::GetCombatUnitsOfPlayer(const UGameUnitManager& UnitManager, const int32 Player)
{
	TArray<AActor*> CombatUnits;
	for (const ASquadUnit* Soldier : UnitManager.GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
	{
		ASquadController* const Squad = IsValid(Soldier) ? Soldier->GetSquadControllerChecked().Get() : nullptr;
		if (IsValid(Squad) && not CombatUnits.Contains(Squad) && GetIsCombatUnit(*Squad))
		{
			CombatUnits.Add(Squad);
		}
	}
	for (ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(static_cast<uint8>(Player)))
	{
		if (IsValid(Tank) && GetIsCombatUnit(*Tank))
		{
			CombatUnits.Add(Tank);
		}
	}
	return CombatUnits;
}
