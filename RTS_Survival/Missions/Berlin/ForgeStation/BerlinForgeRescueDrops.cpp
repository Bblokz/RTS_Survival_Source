// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BerlinForgeRescueDrops.h"

#include "BerlinForgeRescueDropData.h"
#include "BerlinForgeStation.h"
#include "Engine/World.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BerlinForgeRescueDropsPrivate
{
	const FName CoopSource(TEXT("ForgeStation"));

	/** @brief The tank holds the station: it fights its way to a post between its landing point and the middle. */
	void PostTank(AActor& Unit, const FVector& Center)
	{
		constexpr double PostDistanceCm = 1300.;
		constexpr double ProjectionExtentCm = 900.;
		constexpr bool bSetUnitToIdle = true;
		if (FCoopEnemyPolicy::AppliesTo(&Unit))
		{
			const auto* const Component = Unit.FindComponentByClass<URTSComponent>();
			// The co-op enemy only counts and commands units it knows; a post keeps it out of the waves.
			if (not IsValid(Component) || not FCoopEnemyPolicy::Active->BindPlaced(CoopSource, &Unit,
				FTrainingOption(Component->GetUnitType(), static_cast<uint8>(Component->GetUnitSubType())),
				ECoopIssuer::FixedPost))
			{
				UE_LOG(LogTemp, Warning, TEXT("BERLIN_FORGE_RESCUE %s is not known to the co-op enemy"), *Unit.GetName());
			}
		}
		const FVector Outward = (Unit.GetActorLocation() - Center).GetSafeNormal2D();
		// The order goes straight to the unit: in co-op the skirmish helpers only serve the base's own army.
		auto* const Orders = Cast<ICommands>(&Unit);
		FVector Post = FVector::ZeroVector;
		const bool bOrdered = Orders && SkirmishUnitOrders::TryProjectForUnit(Unit, Center + Outward * PostDistanceCm,
			ProjectionExtentCm, Post)
			&& Orders->AttackMoveToLocation(Post, bSetUnitToIdle, Outward.Rotation()) == ECommandQueueError::NoError;
		UE_LOG(LogTemp, Display, TEXT("BERLIN_FORGE_RESCUE landed unit=%s at=%s order=%s"), *Unit.GetName(),
			*Unit.GetActorLocation().ToCompactString(), bOrdered ? TEXT("issued") : TEXT("refused"));
	}

	bool LaunchTank(ABerlinForgeStation& Station, const FVector& Center, const FVector& LandingPoint,
	                const ETankSubtype Vehicle, const UBerlinForgeRescueDropData& Data, const int32 Index)
	{
		const FTransform SpawnTransform(LandingPoint);
		AEnemyAirDrop* const AirDrop = Station.GetWorld()->SpawnActorDeferred<AEnemyAirDrop>(
			AEnemyAirDrop::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(AirDrop))
		{
			return false;
		}
		FEnemyAirDropUnits Units;
		Units.BaseUnits.AddDefaulted_GetRef().UnitOptions.Add(FEnemyPlacementUnit::MakeVehicle(Vehicle));
		FEnemyAirDropDeliverySettings Delivery;
		Delivery.Delivery = EEnemyAirDropDelivery::CargoPlane;
		Delivery.CargoPlaneAbility = Data.CargoPlaneAbility;
		// The crew's own call for help is the warning.
		Delivery.bWarnPlayer = false;
		Delivery.bHandUnitsToEnemyAI = false;
		Delivery.bUseFixedApproach = true;
		Delivery.ApproachFromYaw = Data.ApproachFromYaw;
		const FName DropId(*FString::Printf(TEXT("ForgeRescue_%d"), Index + 1));
		AirDrop->InitRuntimeAirDrop(DropId, Units, Delivery,
			Data.FirstDropDelaySeconds + Index * Data.SecondsBetweenDrops);
		AirDrop->SetDestroyWhenFinished(true);
		AirDrop->OnUnitDelivered.AddWeakLambda(&Station, [Landed = &Station, Center](AEnemyAirDrop*, AActor* Unit)
		{
			if (IsValid(Unit))
			{
				Landed->OnRescueTankLanded();
				PostTank(*Unit, Center);
			}
		});
		AirDrop->FinishSpawning(SpawnTransform);
		return true;
	}
}

TArray<FVector> FBerlinForgeRescueDrops::FindLandingPoints(UWorld& World, const FVector& Center,
	const TArray<FVector2D>& Offsets, const int32 Count)
{
	constexpr float ClearanceCm = 600.f;
	constexpr double SpacingCm = 900.;
	TArray<FVector> Points;
	for (int32 Index = 0; Index < Count && not Offsets.IsEmpty(); ++Index)
	{
		const FVector Wanted = Center + FVector(Offsets[Index % Offsets.Num()], 0.);
		FVector Point = Wanted;
		FBuildingFreeDropSpots::FindBuildingFreeSpot(&World, Wanted, ClearanceCm, [&Points](const FVector& Candidate)
		{
			return not Points.ContainsByPredicate([&Candidate](const FVector& Taken)
			{
				return FVector::Dist2D(Taken, Candidate) < SpacingCm;
			});
		}, Point);
		Points.Add(Point);
	}
	return Points;
}

int32 FBerlinForgeRescueDrops::Launch(ABerlinForgeStation& Station, const FVector& Center,
	const UBerlinForgeRescueDropData& Data)
{
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
	if (not EnemyPlacement::TryGetGameDifficulty(&Station, Difficulty))
	{
		RTSFunctionLibrary::ReportError("Forge station rescue drop: no game difficulty yet; it uses Normal.");
	}
	const TArray<ETankSubtype> Vehicles = Data.GetLevelForDifficulty(Difficulty).GetVehicleList();
	const TArray<FVector> Points = FindLandingPoints(*Station.GetWorld(), Center, Data.LandingOffsets, Vehicles.Num());
	int32 Launched = 0;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		Launched += BerlinForgeRescueDropsPrivate::LaunchTank(Station, Center, Points[Index], Vehicles[Index], Data,
			Index);
	}
	UE_LOG(LogTemp, Display, TEXT("BERLIN_FORGE_RESCUE called difficulty=%s tanks=%d aircraft=%d"),
		*UEnum::GetValueAsString(Difficulty), Vehicles.Num(), Launched);
	return Launched;
}
