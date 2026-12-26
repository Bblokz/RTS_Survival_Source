// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftDrop/GA_AircraftDrop.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace GA_AircraftDropFilePrivate
{
	constexpr float AircraftDropSpacing = 450.0f;
	constexpr int32 AircraftFormationWidth = 2;
	constexpr int32 MaxAircraftFormationProjectionAttempts = 64;
	constexpr float AircraftDropProjectionScale = 7.0f;
	constexpr float AircraftExecuteLocationDuplicateToleranceSquared = 1.0f;
	// Longest fixed approach; the edge point is normally the map edge plus the manager's margin, well within this.
	constexpr float MaxFixedApproachDistance = 500000.0f;
}

void UGA_AircraftDrop::ExecuteAbilityAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	ResetAbilityEndedBroadcast();
	bM_IsDropAborted = false;

	if (not GetIsValidGlobalAbilityManager())
	{
		return;
	}

	// Not reset here: an earlier execution's aircraft may still be flying, and their destruction is counted too.
	const TSoftClassPtr<AAircraftMaster> AircraftClassToLoad = M_AircraftDropSettings.AircraftClass;
	if (AircraftClassToLoad.IsNull())
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_AircraftDrop has no aircraft class configured."));
		BroadcastDropFinishedIfNeeded();
		return;
	}

	TWeakObjectPtr<UGA_AircraftDrop> WeakThis(this);
	// Counted before the request: an already loaded class can complete inside RequestAsyncLoad.
	++M_PendingAircraftClassLoads;
	const TSharedPtr<FStreamableHandle> LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		AircraftClassToLoad.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, AircraftClassToLoad, TargetLocation]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->OnAircraftClassLoaded(AircraftClassToLoad, TargetLocation);
		}));
	if (LoadHandle.IsValid() && not LoadHandle->HasLoadCompleted())
	{
		M_AircraftClassLoadHandles.Add(LoadHandle);
	}
	Super::ExecuteAbilityAtLocation(TargetLocation);
	
}

bool UGA_AircraftDrop::AbortUndeliveredDrop()
{
	bM_IsDropAborted = true;
	for (const TSharedPtr<FStreamableHandle>& Handle : M_AircraftClassLoadHandles)
	{
		if (Handle.IsValid())
		{
			Handle->CancelHandle();
		}
	}
	M_AircraftClassLoadHandles.Reset();
	M_PendingAircraftClassLoads = 0;

	bool bHasReleased = false;
	// Copied: an aircraft removed at once calls back into this ability.
	const TArray<TWeakObjectPtr<AAircraftMaster>> Aircraft = M_SpawnedAircraft;
	for (const TWeakObjectPtr<AAircraftMaster>& WeakAircraft : Aircraft)
	{
		if (AAircraftMaster* const Flying = WeakAircraft.Get())
		{
			bHasReleased |= Flying->AbortAircraftDrop();
		}
	}
	BroadcastDropFinishedIfNeeded();
	return bHasReleased;
}

void UGA_AircraftDrop::SetDropPayload(const TArray<ETankSubtype>& TankSubtypes,
                                      const TArray<ESquadSubtype>& SquadSubtypes)
{
	// The template's own vehicle was tuned under its aircraft; other vehicles hang at the same height.
	const FAircraftDropTankWithOffset TemplateTank = M_AircraftDropSettings.TanksWithOffsets.IsEmpty()
		                                                 ? FAircraftDropTankWithOffset()
		                                                 : M_AircraftDropSettings.TanksWithOffsets[0];
	M_AircraftDropSettings.TanksWithOffsets.Reset();
	for (const ETankSubtype TankSubtype : TankSubtypes)
	{
		FAircraftDropTankWithOffset& Entry = M_AircraftDropSettings.TanksWithOffsets.AddDefaulted_GetRef();
		Entry.TankSubtype = TankSubtype;
		Entry.TankAttachZOffset = TemplateTank.TankAttachZOffset;
	}
	M_AircraftDropSettings.SquadSubtypes = SquadSubtypes;
}

void UGA_AircraftDrop::SetDropPayloadClassOverrides(const TArray<TSoftClassPtr<ATankMaster>>& ClassOverrides)
{
	TArray<FAircraftDropTankWithOffset>& Tanks = M_AircraftDropSettings.TanksWithOffsets;
	const int32 Count = FMath::Min(Tanks.Num(), ClassOverrides.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (not ClassOverrides[Index].IsNull())
		{
			Tanks[Index].TankClassOverride = ClassOverrides[Index];
		}
	}
}

void UGA_AircraftDrop::SetFixedApproachFromYaw(const float ApproachFromYaw)
{
	M_FixedApproachFromDirection = FRotator(0.f, ApproachFromYaw, 0.f).Vector().GetSafeNormal2D();
}

FVector UGA_AircraftDrop::BuildFixedApproachEdgeLocation(const FVector& ExecuteLocation,
                                                         const int32 AircraftIndex) const
{
	const FVector FromDirection = M_FixedApproachFromDirection.GetValue();
	// GetStraightFlightSpawnLocation walks back against the flight direction to the map edge plus its margin.
	FVector EdgeLocation = GetGlobalAbilityManager()->GetStraightFlightSpawnLocation(
		ExecuteLocation, -FromDirection, GA_AircraftDropFilePrivate::MaxFixedApproachDistance);
	const FVector Sideways(-FromDirection.Y, FromDirection.X, 0.f);
	EdgeLocation += Sideways * GA_AircraftDropFilePrivate::AircraftDropSpacing * static_cast<float>(AircraftIndex);
	return EdgeLocation;
}

void UGA_AircraftDrop::FaceFixedApproachLandingPoint(AAircraftMaster* Aircraft, const FVector& ExecuteLocation) const
{
	if (not M_FixedApproachFromDirection.IsSet() || not IsValid(Aircraft))
	{
		return;
	}
	FVector ToLandingPoint = ExecuteLocation - Aircraft->GetActorLocation();
	ToLandingPoint.Z = 0.f;
	if (ToLandingPoint.Normalize())
	{
		Aircraft->SetActorRotation(ToLandingPoint.Rotation());
	}
}

void UGA_AircraftDrop::BeginDestroy()
{
	M_AircraftClassLoadHandles.Reset();
	M_PendingAircraftClassLoads = 0;
	Super::BeginDestroy();
}

void UGA_AircraftDrop::OnAircraftClassLoaded(
	const TSoftClassPtr<AAircraftMaster> AircraftClassToLoad,
	const FVector TargetLocation)
{
	M_PendingAircraftClassLoads = FMath::Max(0, M_PendingAircraftClassLoads - 1);
	M_AircraftClassLoadHandles.RemoveAll([](const TSharedPtr<FStreamableHandle>& Handle)
	{
		return not Handle.IsValid() || Handle->HasLoadCompleted() || Handle->WasCanceled();
	});
	if (bM_IsDropAborted)
	{
		BroadcastDropFinishedIfNeeded();
		return;
	}
	UClass* AircraftClass = AircraftClassToLoad.Get();
	if (not IsValid(AircraftClass))
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_AircraftDrop failed to async load a valid aircraft class."));
		BroadcastDropFinishedIfNeeded();
		return;
	}
	// The caster (and with it the manager) can be gone by the time the class is loaded.
	if (not GetIsValidGlobalAbilityManager())
	{
		BroadcastDropFinishedIfNeeded();
		return;
	}

	int32 AircraftIndex = 0;
	TArray<FVector> UsedExecuteLocations;
	for (const FAircraftDropTankWithOffset& TankWithOffset : M_AircraftDropSettings.TanksWithOffsets)
	{
		if (TankWithOffset.TankSubtype == ETankSubtype::Tank_None)
		{
			continue;
		}

		const FVector ExecuteLocation = BuildAircraftExecuteLocation(TargetLocation, AircraftIndex, UsedExecuteLocations);
		SpawnTankDropAircraft(AircraftClass, ExecuteLocation, TankWithOffset, AircraftIndex);
		++AircraftIndex;
	}

	const int32 InfantryPerAircraft = FMath::Max(1, M_AircraftDropSettings.AmountInfantryPerAircraft);
	for (int32 SquadIndex = 0;
		SquadIndex < M_AircraftDropSettings.SquadSubtypes.Num();
		SquadIndex += InfantryPerAircraft)
	{
		TArray<ESquadSubtype> SquadsForAircraft;
		const int32 LastSquadIndex = FMath::Min(
			SquadIndex + InfantryPerAircraft,
			M_AircraftDropSettings.SquadSubtypes.Num());
		for (int32 InnerSquadIndex = SquadIndex; InnerSquadIndex < LastSquadIndex; ++InnerSquadIndex)
		{
			if (M_AircraftDropSettings.SquadSubtypes[InnerSquadIndex] != ESquadSubtype::Squad_None)
			{
				SquadsForAircraft.Add(M_AircraftDropSettings.SquadSubtypes[InnerSquadIndex]);
			}
		}

		if (SquadsForAircraft.IsEmpty())
		{
			continue;
		}

		const FVector ExecuteLocation = BuildAircraftExecuteLocation(TargetLocation, AircraftIndex, UsedExecuteLocations);
		SpawnSquadDropAircraft(AircraftClass, ExecuteLocation, SquadsForAircraft, AircraftIndex);
		++AircraftIndex;
	}

	BroadcastDropFinishedIfNeeded();
}

void UGA_AircraftDrop::SpawnTankDropAircraft(
	UClass* AircraftClass,
	const FVector& ExecuteLocation,
	const FAircraftDropTankWithOffset& TankWithOffset,
	const int32 AircraftIndex)
{
	FAircraftDropRequest DropRequest = BuildBaseDropRequest(
		ExecuteLocation,
		EAircraftDropPayloadType::Tank,
		AircraftIndex);
	DropRequest.TankAttachZOffset = TankWithOffset.TankAttachZOffset;
	FVector SpawnLocation = BuildAircraftSpawnLocation(ExecuteLocation, AircraftIndex);
	if (M_AircraftDropSettings.bRopeSlungTanks)
	{
		DropRequest.TankAttachZOffset = -AircraftRopeSling::DefaultHangDistance;
		DropRequest.bRopeSlungPayload = true;
		// The vehicle spawns hanging below the aircraft: start high enough that it is not spawned into the ground.
		SpawnLocation.Z = FMath::Max(SpawnLocation.Z,
		                             AircraftRopeSling::GetMinCruiseZ(ExecuteLocation.Z,
		                                                              AircraftRopeSling::DefaultHangDistance));
	}

	AAircraftMaster* SpawnedAircraft = GlobalAbilityHelpers::SpawnAircraftAtLocation(
		this,
		AircraftClass,
		SpawnLocation);
	if (not IsValid(SpawnedAircraft))
	{
		return;
	}

	++M_ActiveAircraftCount;
	M_SpawnedAircraft.Add(SpawnedAircraft);
	FaceFixedApproachLandingPoint(SpawnedAircraft, ExecuteLocation);
	SpawnedAircraft->OnDestroyed.AddUniqueDynamic(this, &UGA_AircraftDrop::OnSpawnedAircraftDestroyed);
	SpawnedAircraft->SetUnitSelectable(false);
	BindAircraftReleaseEvents(SpawnedAircraft);

	ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_AircraftDrop failed to find ARTSAsyncSpawner for tank drop."));
		SpawnedAircraft->Destroy();
		return;
	}

	const FTrainingOption TankTrainingOption(
		EAllUnitType::UNType_Tank,
		static_cast<uint8>(TankWithOffset.TankSubtype));
	TWeakObjectPtr<AAircraftMaster> WeakAircraft(SpawnedAircraft);
	const FVector TankSpawnLocation = SpawnLocation + FVector(0.0f, 0.0f, DropRequest.TankAttachZOffset);
	const auto OnTankSpawned = [WeakAircraft, DropRequest](const FTrainingOption&, AActor* SpawnedActor, const int32)
	{
		if (not WeakAircraft.IsValid())
		{
			return;
		}

		ATankMaster* SpawnedTank = Cast<ATankMaster>(SpawnedActor);
		if (not IsValid(SpawnedTank))
		{
			WeakAircraft->Destroy();
			return;
		}

		FAircraftDropRequest RequestWithTank = DropRequest;
		RequestWithTank.AttachedTank = SpawnedTank;
		WeakAircraft->OrderAircraftDrop(RequestWithTank);
	};

	const int32 OwnerOverride = GlobalAirDelivery::SpawnOverride(GetOwningPlayer(), FRTSPlayers::HasMatchRoles());
	const bool bIsSpawnQueued = TankWithOffset.TankClassOverride.IsNull()
		                            ? AsyncSpawner->AsyncSpawnOptionForPlayer(
			                            GetOwningPlayer(),
			                            TankTrainingOption,
			                            TankSpawnLocation,
			                            const_cast<UGA_AircraftDrop*>(this),
			                            AircraftIndex,
			                            OnTankSpawned,
			                            FRotator::ZeroRotator, OwnerOverride)
		                            : AsyncSpawner->AsyncSpawnClassAtLocation(
			                            TSoftClassPtr<AActor>(TankWithOffset.TankClassOverride.ToSoftObjectPath()),
			                            TankTrainingOption,
			                            TankSpawnLocation,
			                            const_cast<UGA_AircraftDrop*>(this),
			                            AircraftIndex,
			                            OnTankSpawned,
			                            FRotator::ZeroRotator, OwnerOverride);
	// A failed load request already ran the callback, which destroyed it.
	if (not bIsSpawnQueued && IsValid(SpawnedAircraft))
	{
		// The spawner reported why (e.g. no class for the tank subtype). Without a tank the aircraft never gets a drop
		// order and would circle forever, keeping the ability running: it goes, which also ends the ability.
		SpawnedAircraft->Destroy();
	}
}

void UGA_AircraftDrop::SpawnSquadDropAircraft(
	UClass* AircraftClass,
	const FVector& ExecuteLocation,
	const TArray<ESquadSubtype>& Squads,
	const int32 AircraftIndex)
{
	FAircraftDropRequest DropRequest = BuildBaseDropRequest(
		ExecuteLocation,
		EAircraftDropPayloadType::Infantry,
		AircraftIndex);
	DropRequest.SquadSubtypes = Squads;

	const FVector SpawnLocation = BuildAircraftSpawnLocation(ExecuteLocation, AircraftIndex);
	AAircraftMaster* SpawnedAircraft = GlobalAbilityHelpers::SpawnAircraftAtLocation(
		this,
		AircraftClass,
		SpawnLocation);
	if (not IsValid(SpawnedAircraft))
	{
		return;
	}
	++M_ActiveAircraftCount;
	M_SpawnedAircraft.Add(SpawnedAircraft);
	FaceFixedApproachLandingPoint(SpawnedAircraft, ExecuteLocation);
	SpawnedAircraft->OnDestroyed.AddUniqueDynamic(this, &UGA_AircraftDrop::OnSpawnedAircraftDestroyed);
	SpawnedAircraft->SetUnitSelectable(false);
	BindAircraftReleaseEvents(SpawnedAircraft);
	SpawnedAircraft->OrderAircraftDrop(DropRequest);
}

void UGA_AircraftDrop::BindAircraftReleaseEvents(AAircraftMaster* Aircraft)
{
	if (not IsValid(Aircraft))
	{
		return;
	}
	TWeakObjectPtr<UGA_AircraftDrop> WeakThis(this);
	Aircraft->OnAircraftDropPayloadReleased.AddLambda([WeakThis](AAircraftMaster*, ATankMaster* ReleasedTank)
	{
		if (WeakThis.IsValid() && IsValid(ReleasedTank))
		{
			WeakThis->OnUnitReleased.Broadcast(WeakThis.Get(), ReleasedTank);
		}
	});
	Aircraft->OnAircraftDropSquadReleased.AddLambda([WeakThis](AAircraftMaster*, AActor* ReleasedSquad)
	{
		if (WeakThis.IsValid() && IsValid(ReleasedSquad))
		{
			WeakThis->OnUnitReleased.Broadcast(WeakThis.Get(), ReleasedSquad);
		}
	});
}

FAircraftDropRequest UGA_AircraftDrop::BuildBaseDropRequest(
	const FVector& TargetLocation,
	const EAircraftDropPayloadType PayloadType,
	const int32 AircraftIndex) const
{
	FAircraftDropRequest DropRequest;
	DropRequest.State = EAircraftDropRequestState::MovingToDropLocation;
	DropRequest.PayloadType = PayloadType;
	DropRequest.OwningPlayer = GetOwningPlayer();
	DropRequest.ExecuteLocation = TargetLocation;
	if (M_FixedApproachFromDirection.IsSet())
	{
		// Leaves the way it came, so the exit keeps clear of the same area as the approach.
		DropRequest.RetreatLocation = BuildFixedApproachEdgeLocation(TargetLocation, AircraftIndex);
	}
	else
	{
		DropRequest.RetreatLocation = GetGlobalAbilityManager()->GetAircraftBombingRetreatLocation(this, TargetLocation);
		DropRequest.RetreatLocation.Y += GA_AircraftDropFilePrivate::AircraftDropSpacing * static_cast<float>(AircraftIndex);
	}
	DropRequest.HowLongStayLanded = PayloadType == EAircraftDropPayloadType::Tank
		? M_AircraftDropSettings.HowLongStayLandedTankDrop
		: M_AircraftDropSettings.HowLongStayLanded;
	DropRequest.RadiusSpawnSquads = M_AircraftDropSettings.RadiusSpawnSquads;
	DropRequest.bSquadsWalkOutOfCargoDoor = M_AircraftDropSettings.bSquadsWalkOutOfCargoDoor;
	DropRequest.bHandPayloadToEnemyAI = bM_HandPayloadToEnemyAI;
	DropRequest.DropOffSound = M_AircraftDropSettings.DropOffSound;
	DropRequest.DropOffSoundAttenuation = M_AircraftDropSettings.DropOffSoundAttenuation;
	DropRequest.DropOffSoundConcurrency = M_AircraftDropSettings.DropOffSoundConcurrency;
	return DropRequest;
}

FVector UGA_AircraftDrop::BuildAircraftSpawnLocation(const FVector& TargetLocation, const int32 AircraftIndex) const
{
	if (M_FixedApproachFromDirection.IsSet())
	{
		return BuildFixedApproachEdgeLocation(TargetLocation, AircraftIndex);
	}
	FVector SpawnLocation = GetGlobalAbilityManager()->GetAircraftBombingSpawnLocation(this, TargetLocation);
	SpawnLocation.Y += GA_AircraftDropFilePrivate::AircraftDropSpacing * static_cast<float>(AircraftIndex);
	return SpawnLocation;
}

FVector UGA_AircraftDrop::BuildAircraftExecuteLocation(
	const FVector& TargetLocation,
	const int32 AircraftIndex,
	TArray<FVector>& UsedExecuteLocations) const
{
	if (M_BuildingClearanceRadius > 0.f)
	{
		return BuildBuildingFreeExecuteLocation(TargetLocation, AircraftIndex, UsedExecuteLocations);
	}
	if (AircraftIndex == 0)
	{
		UsedExecuteLocations.Add(TargetLocation);
		return TargetLocation;
	}

	const int32 FirstFormationIndex = AircraftIndex - 1;
	for (int32 AttemptIndex = 0; AttemptIndex < GA_AircraftDropFilePrivate::MaxAircraftFormationProjectionAttempts; ++AttemptIndex)
	{
		const FVector CandidateLocation = BuildAircraftRectangleFormationLocation(
			TargetLocation,
			FirstFormationIndex + AttemptIndex);
		bool bProjectionSucceeded = false;
		const FVector ProjectedLocation = RTSFunctionLibrary::GetLocationProjected(
			this,
			CandidateLocation,
			true,
			bProjectionSucceeded,
			GA_AircraftDropFilePrivate::AircraftDropProjectionScale);

		if (not bProjectionSucceeded || GetIsExecuteLocationAlreadyUsed(ProjectedLocation, UsedExecuteLocations))
		{
			continue;
		}

		UsedExecuteLocations.Add(ProjectedLocation);
		return ProjectedLocation;
	}

	RTSFunctionLibrary::ReportError(TEXT("UGA_AircraftDrop failed to project a unique aircraft drop location."));
	UsedExecuteLocations.Add(TargetLocation);
	return TargetLocation;
}

FVector UGA_AircraftDrop::BuildBuildingFreeExecuteLocation(
	const FVector& TargetLocation,
	const int32 AircraftIndex,
	TArray<FVector>& UsedExecuteLocations) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		UsedExecuteLocations.Add(TargetLocation);
		return TargetLocation;
	}
	// Aircraft set down at least half a formation step apart, and never closer than the building clearance.
	const float MinSpacing = FMath::Max(M_AircraftDropSettings.BetweenAircraftRectangleOffset * 0.5f,
	                                    M_BuildingClearanceRadius);
	const auto GetIsFarFromUsed = [&UsedExecuteLocations, MinSpacing](const FVector& Candidate)
	{
		for (const FVector& Used : UsedExecuteLocations)
		{
			if (FVector::Dist2D(Candidate, Used) < MinSpacing)
			{
				return false;
			}
		}
		return true;
	};
	const auto GetIsUsable = [this, World, &GetIsFarFromUsed](const FVector& Candidate)
	{
		return GetIsFarFromUsed(Candidate) &&
			FBuildingFreeDropSpots::GetIsSpotClearOfBuildings(*World, Candidate, M_BuildingClearanceRadius);
	};

	if (AircraftIndex == 0 && GetIsUsable(TargetLocation))
	{
		UsedExecuteLocations.Add(TargetLocation);
		return TargetLocation;
	}
	const int32 FirstFormationIndex = FMath::Max(0, AircraftIndex - 1);
	for (int32 AttemptIndex = 0; AttemptIndex < GA_AircraftDropFilePrivate::MaxAircraftFormationProjectionAttempts; ++AttemptIndex)
	{
		bool bProjectionSucceeded = false;
		const FVector ProjectedLocation = RTSFunctionLibrary::GetLocationProjected(
			this,
			BuildAircraftRectangleFormationLocation(TargetLocation, FirstFormationIndex + AttemptIndex),
			true,
			bProjectionSucceeded,
			GA_AircraftDropFilePrivate::AircraftDropProjectionScale);
		if (bProjectionSucceeded && GetIsUsable(ProjectedLocation))
		{
			UsedExecuteLocations.Add(ProjectedLocation);
			return ProjectedLocation;
		}
	}
	FVector RingSpot = TargetLocation;
	if (FBuildingFreeDropSpots::FindBuildingFreeSpot(this, TargetLocation, M_BuildingClearanceRadius,
	                                                 GetIsFarFromUsed, RingSpot))
	{
		UsedExecuteLocations.Add(RingSpot);
		return RingSpot;
	}
	RTSFunctionLibrary::ReportError(TEXT("UGA_AircraftDrop found no drop location clear of buildings; the aircraft "
		"uses the requested target."));
	UsedExecuteLocations.Add(TargetLocation);
	return TargetLocation;
}

FVector UGA_AircraftDrop::BuildAircraftRectangleFormationLocation(
	const FVector& TargetLocation,
	const int32 FormationIndex) const
{
	const float BetweenAircraftOffset = M_AircraftDropSettings.BetweenAircraftRectangleOffset;
	const int32 RowIndex = FormationIndex / GA_AircraftDropFilePrivate::AircraftFormationWidth + 1;
	const int32 ColumnIndex = FormationIndex % GA_AircraftDropFilePrivate::AircraftFormationWidth;
	const float ColumnSide = ColumnIndex == 0 ? -1.0f : 1.0f;

	FVector FormationLocation = TargetLocation;
	FormationLocation.X += static_cast<float>(RowIndex) * BetweenAircraftOffset;
	FormationLocation.Y += ColumnSide * BetweenAircraftOffset * 0.5f;
	return FormationLocation;
}

bool UGA_AircraftDrop::GetIsExecuteLocationAlreadyUsed(
	const FVector& ExecuteLocation,
	const TArray<FVector>& UsedExecuteLocations) const
{
	for (const FVector& UsedExecuteLocation : UsedExecuteLocations)
	{
		if (FVector::DistSquared2D(ExecuteLocation, UsedExecuteLocation) <= GA_AircraftDropFilePrivate::AircraftExecuteLocationDuplicateToleranceSquared)
		{
			return true;
		}
	}

	return false;
}

void UGA_AircraftDrop::OnSpawnedAircraftDestroyed(AActor* DestroyedActor)
{
	M_ActiveAircraftCount = FMath::Max(0, M_ActiveAircraftCount - 1);
	BroadcastDropFinishedIfNeeded();
}

void UGA_AircraftDrop::BroadcastDropFinishedIfNeeded()
{
	if (M_PendingAircraftClassLoads > 0)
	{
		return;
	}

	if (M_ActiveAircraftCount > 0)
	{
		return;
	}

	BroadcastAbilityEnded();
}
