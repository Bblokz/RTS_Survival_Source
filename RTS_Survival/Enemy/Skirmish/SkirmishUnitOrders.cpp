#include "SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Algo/RandomShuffle.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "SkirmishAttackJudgement.h"
#include "SkirmishSiteChecks.h"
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
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"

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

	/** @return False when the point, or the ground a group spreads over around it, lies off the map's landscape. */
	bool GetIsGatherGroundOnLandscape(UWorld& World, const FVector& Location)
	{
		// A map without a landscape has only its navmesh to go by.
		if (not static_cast<bool>(TActorIterator<ALandscapeProxy>(&World)))
		{
			return true;
		}
		constexpr double GroupSpreadCm = 600.0;
		const FVector Offsets[] = {
			FVector::ZeroVector, FVector(GroupSpreadCm, 0.0, 0.0), FVector(-GroupSpreadCm, 0.0, 0.0),
			FVector(0.0, GroupSpreadCm, 0.0), FVector(0.0, -GroupSpreadCm, 0.0)
		};
		for (const FVector& Offset : Offsets)
		{
			FVector Surface;
			if (not FRTSUnitGroundRecovery::TryFindLandscapeSurface(World, Location + Offset, Surface))
			{
				return false;
			}
		}
		return true;
	}

	/** @return True when a full path (not a partial one) joins the two navmesh points. */
	bool GetHasFullPathForGathering(UWorld& World, AActor& Unit, const FVector& From, const FVector& To)
	{
		UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(Navigation))
		{
			return false;
		}
		const ANavigationData* const UnitNavData = GetNavigationOfUnit(&World, Unit);
		const ANavigationData* const NavData = IsValid(UnitNavData)
			                                       ? UnitNavData
			                                       : Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate);
		if (not IsValid(NavData))
		{
			return false;
		}
		// Staged: one search is cut short by its node budget on a long way, and that is no dead end.
		bool bIsPartial = true;
		const TArray<FVector> PathPoints = SkirmishSiteChecks::FindStagedPath(World, NavData, From, To, bIsPartial);
		return PathPoints.Num() > 1 && not bIsPartial;
	}

	bool GetIsHazmatEngineers(const AActor& Unit)
	{
		const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent) && RTSComponent->GetUnitType() == EAllUnitType::UNType_Squad
			&& static_cast<ESquadSubtype>(RTSComponent->GetUnitSubType()) == ESquadSubtype::Squad_Rus_HazmatEngineers;
	}
}

bool FCoopEnemyPolicy::LocalPath(AActor& Unit, const FVector Destination) const
{
	UWorld* World = Unit.GetWorld();
	if (not IsValid(World) || not Local(Destination))
	{
		return false;
	}
	const auto* Navigation = GetNavigationOfUnit(World,Unit);
	if (not IsValid(Navigation))
	{
		return false;
	}
	bool bPartial = true;
	const FVector Origin = SkirmishUnitOrders::GetUnitLocation(Unit);
	const auto Points = SkirmishSiteChecks::FindStagedPath(*World,Navigation,Origin,Destination,bPartial);
	return not bPartial && not Points.IsEmpty() && not Points.ContainsByPredicate([this](const FVector& Point)
	{
		return not Local(Point);
	});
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
	if (FCoopEnemyPolicy::AppliesTo(&Unit) && not FCoopEnemyPolicy::Active->Order(Unit,Destination,false))
	{
		return ESkirmishOrderResult::CommandRefused;
	}
	const FRotator Facing = (Destination - GetUnitLocation(Unit)).Rotation();
	return Commands->AttackMoveToLocation(Destination, bSetUnitToIdle, Facing) == ECommandQueueError::NoError
		       ? ESkirmishOrderResult::Issued
		       : ESkirmishOrderResult::CommandRefused;
}

ESkirmishOrderResult SkirmishUnitOrders::IssueAttackOnTarget(AActor& Unit, AActor* VisibleTarget,
	const FVector& LastSeenLocation, const double ProjectionExtent)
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
	constexpr bool bSetUnitToIdle = true;
	if (FCoopEnemyPolicy::AppliesTo(&Unit) && not FCoopEnemyPolicy::Active->Order(Unit,LastSeenLocation,true))
	{
		return ESkirmishOrderResult::CommandRefused;
	}
	if (IsValid(VisibleTarget) && Commands->AttackActor(VisibleTarget, bSetUnitToIdle) == ECommandQueueError::NoError)
	{
		return ESkirmishOrderResult::Issued;
	}
	return IssueAttackMove(Unit, LastSeenLocation, ProjectionExtent);
}

bool SkirmishUnitOrders::TryFindGatherPoint(AActor& Unit, const FVector& WantedLocation, const double Extent,
	const FVector& ConnectedTo, FVector& OutLocation)
{
	UWorld* const World = Unit.GetWorld();
	FVector GatherPoint = FVector::ZeroVector;
	FVector ConnectedPoint = FVector::ZeroVector;
	if (not IsValid(World) || not TryProjectForUnit(Unit, WantedLocation, Extent, GatherPoint)
		|| not TryProjectForUnit(Unit, ConnectedTo, Extent, ConnectedPoint))
	{
		return false;
	}
	if (not GetIsGatherGroundOnLandscape(*World, GatherPoint) || not GetHasFullPathForGathering(*World, Unit, GatherPoint, ConnectedPoint))
	{
		return false;
	}
	OutLocation = GatherPoint;
	return true;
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
			|| RetreatingUnits.Contains(PoolUnit) || (FCoopEnemyPolicy::AppliesTo(PoolUnit) && not FCoopEnemyPolicy::Active->Army(PoolUnit)))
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

bool SkirmishUnitOrders::GetIsRaidVehicle(const AActor& Unit)
{
	const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
	return Unit.IsA<ATankMaster>() && IsValid(RTSComponent)
		&& RTSComponent->GetUnitType() == EAllUnitType::UNType_Tank
		&& SkirmishAttackJudgement::GetIsRaidVehicle(RTSComponent->GetSubtypeAsTankSubtype());
}

bool SkirmishUnitOrders::TryTakeGroupFromPool(UEnemyDirectControlComponent& DirectControl, const int32 Player,
	const int32 MinimumUnits, const int32 MaximumUnits, TArray<AActor*>& OutGroup, const bool bTakeRaidVehiclesLast)
{
	OutGroup.Reset();
	TArray<AActor*> FreeUnits = GetFreePoolUnits(DirectControl, Player);
	if (FreeUnits.Num() < FMath::Max(1, MinimumUnits))
	{
		return false;
	}
	Algo::RandomShuffle(FreeUnits);
	// Engineers repair and build: a group takes them only when nothing else is free. Raid vehicles, when kept back,
	// go just before them.
	const auto GetTakeOrder = [bTakeRaidVehiclesLast](const AActor& Unit)
	{
		constexpr int32 TakenFirst = 0;
		constexpr int32 TakenBeforeEngineers = 1;
		constexpr int32 TakenLast = 2;
		if (GetIsHazmatEngineers(Unit))
		{
			return TakenLast;
		}
		return bTakeRaidVehiclesLast && GetIsRaidVehicle(Unit) ? TakenBeforeEngineers : TakenFirst;
	};
	FreeUnits.StableSort([&GetTakeOrder](const AActor& First, const AActor& Second)
	{
		return GetTakeOrder(First) < GetTakeOrder(Second);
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

ESkirmishOrderResult SkirmishUnitOrders::IssueMove(AActor& Unit, const FVector& Location, const double ProjectionExtent)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (not Commands)
	{
		return ESkirmishOrderResult::NoCommandInterface;
	}
	FVector Destination = FVector::ZeroVector;
	if (not TryProjectForUnit(Unit, Location, ProjectionExtent, Destination))
	{
		return ESkirmishOrderResult::OffNavmesh;
	}
	constexpr bool bSetUnitToIdle = true;
	if (FCoopEnemyPolicy::AppliesTo(&Unit) && not FCoopEnemyPolicy::Active->Order(Unit,Destination,false))
	{
		return ESkirmishOrderResult::CommandRefused;
	}
	const FRotator Facing = (Destination - GetUnitLocation(Unit)).Rotation();
	return Commands->MoveToLocation(Destination, bSetUnitToIdle, Facing) == ECommandQueueError::NoError
		       ? ESkirmishOrderResult::Issued
		       : ESkirmishOrderResult::CommandRefused;
}

ESkirmishOrderResult SkirmishUnitOrders::IssueRetreatHome(AActor& Unit, const FVector& Location,
	const double ProjectionExtent, bool& bOutUsedRetreat)
{
	bOutUsedRetreat = false;
	// Only squads carry out IdRetreat; on a tank the base command does nothing and would never complete.
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad) || not Squad->HasAbility(EAbilityID::IdRetreat))
	{
		return IssueMove(Unit, Location, ProjectionExtent);
	}
	FVector Destination = FVector::ZeroVector;
	if (not TryProjectForUnit(Unit, Location, ProjectionExtent, Destination))
	{
		return ESkirmishOrderResult::OffNavmesh;
	}
	constexpr bool bSetUnitToIdle = true;
	if (Squad->RetreatToLocation(Destination, bSetUnitToIdle) == ECommandQueueError::NoError)
	{
		bOutUsedRetreat = true;
		return ESkirmishOrderResult::Issued;
	}
	// On cooldown or refused: a plain move still gets the squad out.
	return IssueMove(Unit, Location, ProjectionExtent);
}

bool SkirmishUnitOrders::TryTakeMatchingGroupFromPool(UEnemyDirectControlComponent& DirectControl, const int32 Player,
	const int32 MinimumUnits, const int32 MaximumUnits, const TFunctionRef<bool(AActor&)> Matches,
	TArray<AActor*>& OutGroup)
{
	OutGroup.Reset();
	TArray<AActor*> Candidates = GetFreePoolUnits(DirectControl, Player);
	Candidates.RemoveAll([&Matches](AActor* Unit) { return not IsValid(Unit) || not Matches(*Unit); });
	if (Candidates.Num() < FMath::Max(1, MinimumUnits))
	{
		return false;
	}
	Algo::RandomShuffle(Candidates);
	const int32 GroupSize = FMath::Min(Candidates.Num(), FMath::Max(MinimumUnits, MaximumUnits));
	for (int32 UnitIndex = 0; UnitIndex < GroupSize; ++UnitIndex)
	{
		AActor* const Unit = Candidates[UnitIndex];
		if (DirectControl.DeregisterDirectControlUnit(Unit))
		{
			OutGroup.Add(Unit);
		}
	}
	if (OutGroup.Num() >= FMath::Max(1, MinimumUnits))
	{
		return true;
	}
	// Too few left the pool after all: none of them is used, so all go straight back.
	DirectControl.RegisterDirectControlUnits(OutGroup);
	OutGroup.Reset();
	return false;
}

const FName SkirmishUnitOrders::MissionOrderTag(TEXT("MissionOrder"));

TArray<AActor*> SkirmishUnitOrders::GetCombatUnitsOfPlayer(const UGameUnitManager& UnitManager, const int32 Player)
{
	TArray<AActor*> CombatUnits;
	for (const ASquadUnit* Soldier : UnitManager.GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
	{
		ASquadController* const Squad = IsValid(Soldier) ? Soldier->GetSquadControllerChecked().Get() : nullptr;
		if (IsValid(Squad) && not CombatUnits.Contains(Squad) && GetIsCombatUnit(*Squad) && (not FCoopEnemyPolicy::AppliesTo(Squad) || FCoopEnemyPolicy::Active->Army(Squad)))
		{
			CombatUnits.Add(Squad);
		}
	}
	for (ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(static_cast<uint8>(Player)))
	{
		if (IsValid(Tank) && GetIsCombatUnit(*Tank) && (not FCoopEnemyPolicy::AppliesTo(Tank) || FCoopEnemyPolicy::Active->Army(Tank)))
		{
			CombatUnits.Add(Tank);
		}
	}
	CombatUnits.RemoveAll([](const AActor* const Unit) { return Unit->ActorHasTag(MissionOrderTag); });
	return CombatUnits;
}
