// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyWaterRescueSubsystem.h"

#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "NavigationData.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "TimerManager.h"

namespace EnemyWaterRescueConstants
{
	constexpr float CheckIntervalSeconds = 4.f;
	// Only flat sheets of water count, not a bucket or a pump with water in its name.
	constexpr double MaxPlaneThicknessCm = 50.;
	constexpr double MinPlaneSizeCm = 1000.;
	// The bank must be this far above the surface, or the tank stands in the shallows again.
	constexpr double BankAboveSurfaceCm = 50.;
	const FString WaterInName(TEXT("Water"));

	/** @return Where the tank was driving to; unset when it has no path. */
	TOptional<FVector> GetDestination(const ATankMaster& Tank)
	{
		const auto* const Controller = Cast<AAIController>(Tank.GetController());
		const auto* const Follower = IsValid(Controller) ? Controller->GetPathFollowingComponent() : nullptr;
		const FNavPathSharedPtr Path = IsValid(Follower) ? Follower->GetPath() : nullptr;
		return Path.IsValid() ? TOptional<FVector>(Path->GetQueryData().EndLocation) : TOptional<FVector>();
	}
}

bool UEnemyWaterRescueSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UEnemyWaterRescueSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client)
	{
		return;
	}
	CollectWaterPlanes(InWorld);
	if (M_WaterPlanes.IsEmpty())
	{
		return;
	}
	constexpr bool bLoop = true;
	InWorld.GetTimerManager().SetTimer(M_CheckTimerHandle, this, &UEnemyWaterRescueSubsystem::CheckTanks,
	                                   EnemyWaterRescueConstants::CheckIntervalSeconds, bLoop);
}

void UEnemyWaterRescueSubsystem::Deinitialize()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimerHandle);
	}
	Super::Deinitialize();
}

void UEnemyWaterRescueSubsystem::CollectWaterPlanes(const UWorld& World)
{
	using namespace EnemyWaterRescueConstants;
	for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
	{
		const auto* const Surface = It->GetStaticMeshComponent();
		const auto* const Material = IsValid(Surface) ? Surface->GetMaterial(0) : nullptr;
		if (not IsValid(Material) || not Material->GetName().Contains(WaterInName))
		{
			continue;
		}
		const FBox Bounds = Surface->Bounds.GetBox();
		const FVector Size = Bounds.GetSize();
		if (Size.Z <= MaxPlaneThicknessCm && FMath::Min(Size.X, Size.Y) >= MinPlaneSizeCm)
		{
			M_WaterPlanes.Add(Bounds);
		}
	}
}

bool UEnemyWaterRescueSubsystem::GetIsUnderWater(const FVector& Place, double& OutSurfaceZ) const
{
	for (const FBox& Plane : M_WaterPlanes)
	{
		if (Plane.IsInsideXY(Place) && Place.Z < Plane.Max.Z)
		{
			OutSurfaceZ = Plane.Max.Z;
			return true;
		}
	}
	return false;
}

void UEnemyWaterRescueSubsystem::CheckTanks()
{
	TArray<TPair<ATankMaster*, double>> InWater;
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const auto* const Component = It->GetRTSComponent();
		double SurfaceZ = 0.;
		if (IsValid(Component) && not FRTSPlayers::IsHumanPlayer(Component->GetOwningPlayer()) && It->IsUnitAlive()
			&& GetIsUnderWater(It->GetActorLocation(), SurfaceZ))
		{
			InWater.Emplace(*It, SurfaceZ);
		}
	}
	for (const auto& Entry : InWater)
	{
		BringAshore(*Entry.Key, Entry.Value);
	}
}

void UEnemyWaterRescueSubsystem::BringAshore(ATankMaster& Tank, const double SurfaceZ)
{
	FVector PlayerHQ;
	if (not FEnemyAttackRoute::FindPlayerHQLocation(this, PlayerHQ, 0, Tank.GetRTSComponent()->GetOwningPlayer()))
	{
		return;
	}
	// Read before the move: the path is gone after it.
	const TOptional<FVector> Destination = EnemyWaterRescueConstants::GetDestination(Tank);
	const FVector Before = Tank.GetActorLocation();
	int32& Tries = M_Tries.FindOrAdd(&Tank);
	const bool bAshore = FCoopVehicleRescue::LiftOut(Tank, PlayerHQ,
	                                                 SurfaceZ + EnemyWaterRescueConstants::BankAboveSurfaceCm, Tries);
	++Tries;
	UE_LOG(LogTemp, Display, TEXT("ENEMY_WATER_RESCUE %s try=%d ashore=%d from=%s to=%s"), *Tank.GetName(), Tries,
	       bAshore, *Before.ToCompactString(), *Tank.GetActorLocation().ToCompactString());
	if (not bAshore)
	{
		return;
	}
	M_Tries.Remove(&Tank);
	// Its old path leads back over the bed, so it gets the same order again from here.
	auto* const Orders = Cast<ICommands>(&Tank);
	if (Orders && Destination.IsSet())
	{
		constexpr bool bSetUnitToIdle = true;
		Orders->MoveToLocation(Destination.GetValue(), bSetUnitToIdle, Tank.GetActorRotation());
	}
}
