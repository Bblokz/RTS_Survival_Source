// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackSuspensionSubsystem.h"

#include "Async/ParallelFor.h"
#include "Framework/Threading.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "TrackSuspensionComponent.h"

namespace TrackSuspensionSubsystemPrivate
{
	// Fewer vehicles than this per task cost more to hand out than to work out.
	constexpr int32 MinVehiclesPerTask = 8;

	TAutoConsoleVariable<int32> CVarPoseSavings(
		TEXT("RTS.LiveTracks.PoseSavings"),
		1,
		TEXT("1: live tracks leave out the second pose of the engine after the physics. 0: they do not."));

	// Asking whether a hull is awake takes the lock of the physics scene, so not every vehicle in every frame.
	constexpr int32 FramesPerBlendingCheck = 8;
}

void UTrackSuspensionSubsystem::RegisterSuspension(UTrackSuspensionComponent* Suspension)
{
	FScopeLock ScopeLock(&M_Lock);
	M_Suspensions.AddUnique(Suspension);
}

void UTrackSuspensionSubsystem::UnregisterSuspension(UTrackSuspensionComponent* Suspension)
{
	FScopeLock ScopeLock(&M_Lock);
	M_Suspensions.RemoveSingleSwap(Suspension);
}

void UTrackSuspensionSubsystem::SolveAll_PhysicsThread(const float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TrackSuspension_SolveAll);
	QUICK_SCOPE_CYCLE_COUNTER(STAT_TrackSuspension_SolveAll);
	FScopeLock ScopeLock(&M_Lock);
	ParallelFor(
		TEXT("TrackSuspension"),
		M_Suspensions.Num(),
		TrackSuspensionSubsystemPrivate::MinVehiclesPerTask,
		[this, DeltaTime](const int32 SuspensionIndex)
		{
#if PHYSICS_THREAD_CONTEXT
			// The physics step waits for this loop, so its tasks may read the bodies like the step itself.
			// Only a debug check of the engine; the type does not exist in Shipping.
			Chaos::FPhysicsThreadContextScope PhysicsScope(true);
#endif
			M_Suspensions[SuspensionIndex]->Solve_AnyThread(DeltaTime);
		});
}

void UTrackSuspensionSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		UpdateVehiclesPlacedByHost(DeltaTime);
	}
	const bool bLeavesOutBlending = TrackSuspensionSubsystemPrivate::CVarPoseSavings.GetValueOnGameThread() != 0;
	constexpr int32 Stride = TrackSuspensionSubsystemPrivate::FramesPerBlendingCheck;
	for (int32 SuspensionIndex = GFrameCounter % Stride; SuspensionIndex < M_Suspensions.Num(); SuspensionIndex += Stride)
	{
		M_Suspensions[SuspensionIndex]->UpdatePhysicsBlending(bLeavesOutBlending);
	}
}

void UTrackSuspensionSubsystem::UpdateVehiclesPlacedByHost(const float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TrackSuspension_PlacedByHost);
	QUICK_SCOPE_CYCLE_COUNTER(STAT_TrackSuspension_PlacedByHost);
	TArray<UTrackSuspensionComponent*> PlacedVehicles;
	PlacedVehicles.Reserve(M_Suspensions.Num());
	for (UTrackSuspensionComponent* const Suspension : M_Suspensions)
	{
		const bool bIsPlaced = Suspension->GetIsPlacedByHostNow();
		if (bIsPlaced != Suspension->GetIsPlacedByHost())
		{
			// Waits for a running batch of the physics thread, which leaves the vehicle alone from then on.
			FScopeLock ScopeLock(&M_Lock);
			Suspension->SetIsPlacedByHost(bIsPlaced);
		}
		if (bIsPlaced)
		{
			Suspension->ReadPlacedHull();
			PlacedVehicles.Add(Suspension);
		}
	}
	ParallelFor(
		TEXT("TrackSuspensionPlacedByHost"),
		PlacedVehicles.Num(),
		TrackSuspensionSubsystemPrivate::MinVehiclesPerTask,
		[&PlacedVehicles, DeltaTime](const int32 VehicleIndex)
		{
			PlacedVehicles[VehicleIndex]->RefreshGroundOfPlacedHull_AnyThread(DeltaTime);
		});
	for (UTrackSuspensionComponent* const Suspension : PlacedVehicles)
	{
		Suspension->LeanPlacedHull(DeltaTime);
	}
}

TStatId UTrackSuspensionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrackSuspensionSubsystem, STATGROUP_Tickables);
}
