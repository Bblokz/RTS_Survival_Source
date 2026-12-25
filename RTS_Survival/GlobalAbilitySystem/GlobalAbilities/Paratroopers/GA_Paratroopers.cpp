// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "TimerManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/ParachuteJumperProxy.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
namespace ParatroopersConstants
{
	constexpr int32 PlayerOwner = 1;
	// The controller spawns its gun exactly at its own location; anything this close to a waiting squad is its gun.
	constexpr float TeamWeaponSpawnMatchDistance = 100.0f;
	// Per unit of cargo canopy scale: about half the height of the soldier parachute.
	constexpr float CargoCanopyClearancePerScale = 400.0f;
	// Spacing of the landing spiral: soldier N lands about sqrt(N) * this far from the target.
	constexpr float LandingSpiralSpacing = 150.0f;
	constexpr float GoldenAngleRadians = 2.39996323f;
	constexpr float JumpBehindAircraftOffset = 200.0f;
	constexpr float LandscapeTraceDepth = 200000.0f;
	const FVector NavProjectionExtentScale(2.0f, 2.0f, 2.0f);
	// A landscape trace starts this far above the point it looks under.
	constexpr float LandscapeTraceHeightAbove = 100000.0f;
	/**
	 * @brief A drop aimed near the map edge spreads its squads and jumpers past the landscape; a unit put where no
	 * landscape is falls out of the world. Finds the landscape under a point.
	 * @return False when there is no landscape below (or above) the point.
	 */
	bool TryFindLandscapeBelow(const UWorld* World, const FVector& Location, const AActor* IgnoredActor,
	                           FVector& OutGround)
	{
		if (not IsValid(World))
		{
			return false;
		}
		const FVector TraceStart(Location.X, Location.Y, Location.Z + LandscapeTraceHeightAbove);
		const FVector TraceEnd = TraceStart - FVector(0.0f, 0.0f, LandscapeTraceDepth);
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ParatrooperLandscapeBelow), false);
		if (IgnoredActor)
		{
			QueryParams.AddIgnoredActor(IgnoredActor);
		}
		FHitResult LandscapeHit;
		if (not World->LineTraceSingleByChannel(LandscapeHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
		{
			return false;
		}
		OutGround = LandscapeHit.ImpactPoint;
		return true;
	}
}
void UGA_Paratroopers::ExecuteAbilityAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	StartDrop(TargetLocation, TOptional<FVector>());
}

void UGA_Paratroopers::ExecuteCinematicDrop(const FVector& TargetLocation, const FVector& AircraftStartLocation)
{
	StartDrop(TargetLocation, AircraftStartLocation);
}

void UGA_Paratroopers::StartDrop(const FVector& TargetLocation, const TOptional<FVector>& AircraftStartOverride)
{
	ResetAbilityEndedBroadcast();
	if (not GetIsValidGlobalAbilityManager())
	{
		return;
	}
	const TSoftClassPtr<AAircraftMaster> AircraftClassToLoad = M_ParatroopersSettings.AircraftClass;
	if (AircraftClassToLoad.IsNull())
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_Paratroopers has no aircraft class configured."));
		BroadcastParatroopersFinishedIfNeeded();
		return;
	}
	FParatrooperDropRun NewRun;
	NewRun.RunId = M_NextRunId++;
	NewRun.TargetLocation = TargetLocation;
	NewRun.AircraftStartOverride = AircraftStartOverride;
	const int32 RunId = NewRun.RunId;
	M_DropRuns.Add(MoveTemp(NewRun));
	if (AircraftStartOverride.IsSet())
	{
		// A cinematic must have its aircraft ready on the first visible frame.
		M_ParatroopersSettings.AircraftClass.LoadSynchronous();
		OnAircraftClassLoaded(RunId);
		return;
	}
	TWeakObjectPtr<UGA_Paratroopers> WeakThis(this);
	M_AircraftClassLoadHandles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(
		AircraftClassToLoad.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, RunId]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->OnAircraftClassLoaded(RunId);
		})));
	Super::ExecuteAbilityAtLocation(TargetLocation);
}

void UGA_Paratroopers::BeginDestroy()
{
	M_AircraftClassLoadHandles.Reset();
	if (UWorld* World = GetWorld())
	{
		for (FParatrooperDropRun& Run : M_DropRuns)
		{
			World->GetTimerManager().ClearTimer(Run.JumpTimerHandle);
			DestroyJumperProxies(Run);
		}
		if (M_ActorSpawnedHandle.IsValid())
		{
			World->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
			M_ActorSpawnedHandle.Reset();
		}
	}
	M_DropRuns.Reset();
	Super::BeginDestroy();
}

AAircraftMaster* UGA_Paratroopers::GetActiveDropAircraft() const
{
	for (const FParatrooperDropRun& Run : M_DropRuns)
	{
		if (AAircraftMaster* Aircraft = Run.Aircraft.Get())
		{
			return Aircraft;
		}
	}
	return nullptr;
}

TArray<TWeakObjectPtr<AAircraftMaster>> UGA_Paratroopers::GetActiveDropAircrafts() const
{
	TArray<TWeakObjectPtr<AAircraftMaster>> AircraftFormation;
	for (const FParatrooperDropRun& Run : M_DropRuns)
	{
		if (Run.Aircraft.IsValid())
		{
			AircraftFormation.Add(Run.Aircraft);
		}
	}
	return AircraftFormation;
}

void UGA_Paratroopers::SetCinematicLandingTrailLength(const float TrailLength)
{
	M_CinematicLandingTrailLength = FMath::Max(0.f, TrailLength);
}

void UGA_Paratroopers::SetCinematicJumpInterval(const float IntervalSeconds)
{
	if (IntervalSeconds <= 0.f)
	{
		return;
	}
	constexpr float MinimumJumpIntervalSeconds = 0.05f;
	M_ParatroopersSettings.DropIntervalPerUnit = FMath::Max(MinimumJumpIntervalSeconds, IntervalSeconds);
}

void UGA_Paratroopers::SetCinematicSquadSubtypes(const TArray<ESquadSubtype>& SquadSubtypes)
{
	if (SquadSubtypes.IsEmpty())
	{
		return;
	}
	M_ParatroopersSettings.SquadSubtypes = SquadSubtypes;
}

TArray<TWeakObjectPtr<ASquadController>> UGA_Paratroopers::GetActiveDropSquads() const
{
	TArray<TWeakObjectPtr<ASquadController>> Squads;
	for (const FParatrooperDropRun& Run : M_DropRuns)
	{
		for (const FParatrooperSquadInDrop& SquadInDrop : Run.SquadsInDrop)
		{
			Squads.AddUnique(SquadInDrop.Squad);
		}
	}
	return Squads;
}

bool UGA_Paratroopers::GetHasActiveDrop() const
{
	return not M_DropRuns.IsEmpty();
}

void UGA_Paratroopers::CancelActiveDrops()
{
	// Remove the runs before destroying aircraft: their destruction delegates can re-enter this ability.
	TArray<FParatrooperDropRun> CancelledRuns = MoveTemp(M_DropRuns);
	M_DropRuns.Reset();
	UpdateActorSpawnedHandler();
	for (FParatrooperDropRun& Run : CancelledRuns)
	{
		DestroyJumperProxies(Run);
		if (UWorld* World = GetWorld())
		{
			FTimerHandle JumpTimerHandle = Run.JumpTimerHandle;
			World->GetTimerManager().ClearTimer(JumpTimerHandle);
		}
		if (AAircraftMaster* Aircraft = Run.Aircraft.Get())
		{
			Aircraft->Destroy();
		}
	}
	M_AircraftClassLoadHandles.Reset();
}

UGA_Paratroopers::FParatrooperDropRun* UGA_Paratroopers::FindRun(const int32 RunId)
{
	return M_DropRuns.FindByPredicate([RunId](const FParatrooperDropRun& Run)
	{
		return Run.RunId == RunId;
	});
}

void UGA_Paratroopers::OnAircraftClassLoaded(const int32 RunId)
{
	UClass* AircraftClass = M_ParatroopersSettings.AircraftClass.Get();
	FParatrooperDropRun* Run = FindRun(RunId);
	if (not Run || not IsValid(AircraftClass) || not GetIsValidGlobalAbilityManager())
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_Paratroopers failed to async load a valid aircraft class."));
		FinishRunIfDone(RunId);
		return;
	}
	FVector StartLocation = Run->AircraftStartOverride.IsSet()
		? Run->AircraftStartOverride.GetValue()
		: GetGlobalAbilityManager()->GetAircraftBombingSpawnLocation(this, Run->TargetLocation);
	if (not Run->AircraftStartOverride.IsSet() && M_ParatroopersSettings.MinFlightHeightAboveTarget > 0.0f)
	{
		StartLocation.Z = FMath::Max(StartLocation.Z,
		                             Run->TargetLocation.Z + M_ParatroopersSettings.MinFlightHeightAboveTarget);
	}
	Run->PassOverLocation = FVector(Run->TargetLocation.X, Run->TargetLocation.Y, StartLocation.Z);
	const FVector EndLocation = BuildRunEndLocation(StartLocation, Run->PassOverLocation);
	Run->RunDirection = (EndLocation - StartLocation).GetSafeNormal2D();
	AAircraftMaster* SpawnedAircraft = GlobalAbilityHelpers::SpawnAircraftAtLocation(this, AircraftClass, StartLocation);
	if (not IsValid(SpawnedAircraft))
	{
		FinishRunIfDone(RunId);
		return;
	}
	Run->Aircraft = SpawnedAircraft;
	SpawnedAircraft->SetActorRotation(Run->RunDirection.Rotation());
	SpawnedAircraft->SetUnitSelectable(false);
	SpawnedAircraft->OnDestroyed.AddUniqueDynamic(this, &UGA_Paratroopers::OnSpawnedAircraftDestroyed);
	SpawnedAircraft->OnStraightRunPassedPoint.AddWeakLambda(this, [this, RunId](AAircraftMaster*)
	{
		OnAircraftOverTarget(RunId);
	});
	QueueStraightRunForNextFrame(SpawnedAircraft, RunId, EndLocation);
}

void UGA_Paratroopers::QueueStraightRunForNextFrame(
	AAircraftMaster* SpawnedAircraft,
	const int32 RunId,
	const FVector& EndLocation)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TWeakObjectPtr<UGA_Paratroopers> WeakThis(this);
	TWeakObjectPtr<AAircraftMaster> WeakAircraft(SpawnedAircraft);
	// Same as the other aircraft abilities: the aircraft finishes its BeginPlay setup before it gets an order.
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda(
		[WeakThis, WeakAircraft, RunId, EndLocation]()
		{
			if (not WeakThis.IsValid() || not WeakAircraft.IsValid())
			{
				return;
			}
			const FParatrooperDropRun* Run = WeakThis->FindRun(RunId);
			if (not Run)
			{
				return;
			}
			WeakAircraft->OrderStraightFlightRun(Run->PassOverLocation, EndLocation);
			WeakAircraft->SetStraightRunHoldAtEnd(true);
		}));
}

FVector UGA_Paratroopers::BuildRunEndLocation(const FVector& StartLocation, const FVector& PassOverLocation) const
{
	const float ExitDistance = M_ParatroopersSettings.ExitDistanceAfterTarget > 0.0f
		                           ? M_ParatroopersSettings.ExitDistanceAfterTarget
		                           : FVector::Dist2D(StartLocation, PassOverLocation);
	return GlobalAbilityHelpers::BuildAircraftRunEndLocationFromDirection(
		PassOverLocation,
		StartLocation,
		PassOverLocation,
		ExitDistance);
}

void UGA_Paratroopers::OnAircraftOverTarget(const int32 RunId)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	if (not Run || Run->bM_HasReachedTarget)
	{
		return;
	}
	Run->bM_HasReachedTarget = true;
	const TArray<ESquadSubtype> SquadSubtypes = M_ParatroopersSettings.SquadSubtypes;
	for (int32 SquadIndex = 0; SquadIndex < SquadSubtypes.Num(); ++SquadIndex)
	{
		SpawnSquadForRun(RunId, SquadSubtypes[SquadIndex], SquadIndex);
	}
	UWorld* World = GetWorld();
	Run = FindRun(RunId);
	if (not Run || not IsValid(World))
	{
		return;
	}
	TWeakObjectPtr<UGA_Paratroopers> WeakThis(this);
	World->GetTimerManager().SetTimer(
		Run->JumpTimerHandle,
		FTimerDelegate::CreateLambda([WeakThis, RunId]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->OnJumpTimer(RunId);
		}),
		M_ParatroopersSettings.DropIntervalPerUnit,
		true);
}

void UGA_Paratroopers::SpawnSquadForRun(const int32 RunId, const ESquadSubtype SquadSubtype, const int32 SquadIndex)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not Run || SquadSubtype == ESquadSubtype::Squad_None)
	{
		return;
	}
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_Paratroopers failed to find ARTSAsyncSpawner for a squad drop."));
		return;
	}
	const FVector SpawnLocation = GetProjectedSquadSpawnLocation(
		Run->TargetLocation,
		SquadIndex,
		M_ParatroopersSettings.SquadSubtypes.Num());
	++Run->PendingSquadSpawns;
	TWeakObjectPtr<UGA_Paratroopers> WeakThis(this);
	// The ability's player picks the director squad class (the human has none and gets the spawner's class).
	const bool bRequested = AsyncSpawner->AsyncSpawnOptionForPlayer(
		GetOwningPlayer(),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(SquadSubtype)),
		SpawnLocation,
		this,
		SquadIndex,
		[WeakThis, RunId](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->OnSquadSpawned(RunId, SpawnedActor);
		},
		FRotator::ZeroRotator,
		// A later AI player's paratroopers are spawned for it; the human's and the first AI player's keep the
		// owner of their Blueprint.
		FRTSUnitOwnerSpawning::GetOwnerOverrideForAIPlayer(GetOwningPlayer()));
	if (bRequested)
	{
		return;
	}
	Run = FindRun(RunId);
	if (Run)
	{
		Run->PendingSquadSpawns = FMath::Max(0, Run->PendingSquadSpawns - 1);
	}
}

FVector UGA_Paratroopers::GetProjectedSquadSpawnLocation(
	const FVector& TargetLocation,
	const int32 SquadIndex,
	const int32 SquadCount) const
{
	const float Angle = static_cast<float>(SquadIndex) * UE_TWO_PI / FMath::Max(1, SquadCount);
	const FVector DesiredLocation = TargetLocation + FVector(
		FMath::Cos(Angle) * M_ParatroopersSettings.SquadSpawnRingRadius,
		FMath::Sin(Angle) * M_ParatroopersSettings.SquadSpawnRingRadius,
		0.0f);
	bool bWasProjected = false;
	const FVector Projected = URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(
		this,
		DesiredLocation,
		ParatroopersConstants::NavProjectionExtentScale,
		bWasProjected);
	FVector Ground;
	if (ParatroopersConstants::TryFindLandscapeBelow(GetWorld(), Projected, nullptr, Ground))
	{
		// Off the navmesh (cliffs, the map edge) the ring point keeps the aim point's height, which can lie under the
		// landscape there: the hidden squad would spawn inside the ground and fall through the world while it waits.
		return bWasProjected ? Projected : Ground;
	}
	// The ring point is past the landscape edge (a drop aimed at the map edge): the squad waits at the target instead
	// of where it would fall out of the world while hidden.
	return ParatroopersConstants::TryFindLandscapeBelow(GetWorld(), TargetLocation, nullptr, Ground) ? Ground : TargetLocation;
}

void UGA_Paratroopers::OnSquadSpawned(const int32 RunId, AActor* SpawnedActor)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	if (not Run)
	{
		return;
	}
	Run->PendingSquadSpawns = FMath::Max(0, Run->PendingSquadSpawns - 1);
	ASquadController* Squad = Cast<ASquadController>(SpawnedActor);
	if (not IsValid(Squad))
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_Paratroopers spawned something that is not a squad."));
		FinishRunIfDone(RunId);
		return;
	}

	// Hide at once: the spawner has just placed and shown the squad on the ground.
	Squad->BeginParachuteDrop();
	FParatrooperSquadInDrop SquadInDrop;
	SquadInDrop.Squad = Squad;
	ATeamWeaponController* TeamWeaponSquad = Cast<ATeamWeaponController>(Squad);
	SquadInDrop.bM_IsTeamWeaponSquad = IsValid(TeamWeaponSquad);
	Run->SquadsInDrop.Add(SquadInDrop);
	if (IsValid(TeamWeaponSquad))
	{
		// Usually the gun spawns later, when the crew has loaded; the spawn handler hides it on its first frame.
		HideTeamWeaponForDrop(TeamWeaponSquad->GetControlledTeamWeaponNoReport());
		UpdateActorSpawnedHandler();
	}
	if (Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		OnSquadReadyToJump(RunId, Squad);
		return;
	}
	Squad->OnSquadFullyLoaded.AddWeakLambda(this, [this, RunId](ASquadController* LoadedSquad)
	{
		OnSquadReadyToJump(RunId, LoadedSquad);
	});
}

void UGA_Paratroopers::OnSquadReadyToJump(const int32 RunId, ASquadController* Squad)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	if (not Run || not IsValid(Squad))
	{
		return;
	}
	FParatrooperSquadInDrop* SquadInDrop = Run->SquadsInDrop.FindByPredicate(
		[Squad](const FParatrooperSquadInDrop& Entry)
		{
			return Entry.Squad.Get() == Squad;
		});
	if (not SquadInDrop || SquadInDrop->bM_HasQueuedUnits)
	{
		return;
	}
	if (SquadInDrop->bM_IsTeamWeaponSquad)
	{
		UWorld* World = GetWorld();
		if (not IsValid(World))
		{
			return;
		}
		TWeakObjectPtr<UGA_Paratroopers> WeakThis(this);
		TWeakObjectPtr<ATeamWeaponController> WeakSquad(Cast<ATeamWeaponController>(Squad));
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([WeakThis, RunId, WeakSquad]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->QueueTeamWeaponSquad(RunId, WeakSquad);
			}
		}));
		return;
	}

	SquadInDrop->bM_HasQueuedUnits = true;
	for (ASquadUnit* SquadUnit : Squad->GetSquadUnitsChecked())
	{
		FParatrooperWaitingToJump WaitingUnit;
		WaitingUnit.SquadUnit = SquadUnit;
		WaitingUnit.Squad = Squad;
		Run->UnitsWaitingToJump.Add(WaitingUnit);
		++Run->QueuedUnitCount;
		++SquadInDrop->UnitsNotLanded;
	}
}

void UGA_Paratroopers::OnJumpTimer(const int32 RunId)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	if (not Run)
	{
		return;
	}
	if (not Run->UnitsWaitingToJump.IsEmpty())
	{
		JumpNextUnit(*Run);
	}
	ReleaseAircraftHoldIfAllJumped(*Run);
	FinishRunIfDone(RunId);
}

void UGA_Paratroopers::JumpNextUnit(FParatrooperDropRun& Run)
{
	const FParatrooperWaitingToJump WaitingUnit = Run.UnitsWaitingToJump[0];
	Run.UnitsWaitingToJump.RemoveAt(0);
	switch (WaitingUnit.Kind)
	{
	case EParatrooperJumpKind::TeamWeaponCargo:
		JumpTeamWeaponCargo(Run, WaitingUnit);
		return;
	case EParatrooperJumpKind::CrewProxy:
		JumpCrewProxy(Run, WaitingUnit);
		return;
	case EParatrooperJumpKind::Soldier:
		JumpSoldier(Run, WaitingUnit);
		return;
	}
}

void UGA_Paratroopers::JumpSoldier(FParatrooperDropRun& Run, const FParatrooperWaitingToJump& WaitingUnit)
{
	ASquadUnit* SquadUnit = WaitingUnit.SquadUnit.Get();
	if (not IsValid(SquadUnit) || not SquadUnit->IsUnitAlive())
	{
		MarkUnitDone(Run, WaitingUnit.Squad);
		return;
	}

	UParachuteDescentComponent* DescentComponent = NewObject<UParachuteDescentComponent>(SquadUnit);
	DescentComponent->RegisterComponent();
	const int32 RunId = Run.RunId;
	const TWeakObjectPtr<ASquadController> WeakSquad = WaitingUnit.Squad;
	DescentComponent->OnDescentFinished.BindWeakLambda(this, [this, RunId, WeakSquad](ASquadUnit* Soldier, const bool bLanded)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_PARATROOPER_DOWN run=%d unit=%s landed=%d"), RunId, *GetNameSafe(Soldier), bLanded);
		OnParatrooperDescentFinished(RunId, WeakSquad);
	});
	const FVector LandingLocation = GetLandingLocation(Run, SquadUnit, Run.JumpedUnitCount);
	const FVector StartLocation = GetJumpStartLocation(Run);
	const AAircraftMaster* Aircraft = Run.Aircraft.Get();
	UE_LOG(LogTemp, Display, TEXT("RTS_PARATROOPER_JUMP run=%d index=%d unit=%s source=%s past_target_cm=%.0f start=%s landing=%s"),
		Run.RunId, Run.JumpedUnitCount, *SquadUnit->GetName(), IsValid(Aircraft) ? TEXT("aircraft") : TEXT("fallback"),
		IsValid(Aircraft)
			? FVector::DotProduct(Aircraft->GetActorLocation() - Run.PassOverLocation, Run.RunDirection)
			: 0.0f, *StartLocation.ToString(), *LandingLocation.ToString());
	++Run.JumpedUnitCount;
	// May finish synchronously (invalid owner) and re-enter through OnParatrooperDescentFinished: Run is not used after.
	DescentComponent->StartDescent(
		M_ParatroopersSettings.DescentSettings,
		StartLocation,
		LandingLocation,
		Run.RunDirection.Rotation().Yaw);
}

void UGA_Paratroopers::QueueTeamWeaponSquad(const int32 RunId, const TWeakObjectPtr<ATeamWeaponController> WeakSquad)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	ATeamWeaponController* Squad = WeakSquad.Get();
	if (not Run || not IsValid(Squad))
	{
		return;
	}
	FParatrooperSquadInDrop* SquadInDrop = Run->SquadsInDrop.FindByPredicate(
		[Squad](const FParatrooperSquadInDrop& Entry)
		{
			return Entry.Squad.Get() == Squad;
		});
	if (not SquadInDrop || SquadInDrop->bM_HasQueuedUnits)
	{
		return;
	}
	SquadInDrop->bM_HasQueuedUnits = true;

	ATeamWeapon* TeamWeapon = Squad->GetControlledTeamWeaponNoReport();
	if (IsValid(TeamWeapon))
	{
		HideTeamWeaponForDrop(TeamWeapon);
		// The gun goes first: heavy cargo leaves the aircraft before its crew and falls faster.
		FParatrooperWaitingToJump Cargo;
		Cargo.Squad = Squad;
		Cargo.Kind = EParatrooperJumpKind::TeamWeaponCargo;
		Cargo.TeamWeapon = TeamWeapon;
		Cargo.LandingTransform = TeamWeapon->GetActorTransform();
		Run->UnitsWaitingToJump.Add(Cargo);
		++Run->QueuedUnitCount;
		++SquadInDrop->UnitsNotLanded;
	}
	else
	{
		RTSFunctionLibrary::ReportError(TEXT("UGA_Paratroopers: a team weapon squad has no gun after loading; its crew "
			"jumps without one.\n Squad: ") + Squad->GetName());
	}
	for (ASquadUnit* SquadUnit : Squad->GetSquadUnitsChecked())
	{
		FParatrooperWaitingToJump Crewman;
		Crewman.SquadUnit = SquadUnit;
		Crewman.Squad = Squad;
		Crewman.Kind = EParatrooperJumpKind::CrewProxy;
		Run->UnitsWaitingToJump.Add(Crewman);
		++Run->QueuedUnitCount;
		++SquadInDrop->UnitsNotLanded;
	}
	UpdateActorSpawnedHandler();
}

void UGA_Paratroopers::OnActorSpawnedDuringDrop(AActor* SpawnedActor)
{
	ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(SpawnedActor);
	if (not IsValid(TeamWeapon))
	{
		return;
	}
	for (const FParatrooperDropRun& Run : M_DropRuns)
	{
		for (const FParatrooperSquadInDrop& SquadInDrop : Run.SquadsInDrop)
		{
			const ASquadController* Squad = SquadInDrop.Squad.Get();
			if (not SquadInDrop.bM_IsTeamWeaponSquad || SquadInDrop.bM_HasQueuedUnits || not IsValid(Squad))
			{
				continue;
			}
			if (FVector::Dist2D(Squad->GetActorLocation(), TeamWeapon->GetActorLocation()) <=
				ParatroopersConstants::TeamWeaponSpawnMatchDistance)
			{
				HideTeamWeaponForDrop(TeamWeapon);
				return;
			}
		}
	}
}

void UGA_Paratroopers::UpdateActorSpawnedHandler()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const bool bNeedsHandler = GetHasTeamWeaponSquadWithoutGun();
	if (bNeedsHandler && not M_ActorSpawnedHandle.IsValid())
	{
		M_ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
			FOnActorSpawned::FDelegate::CreateUObject(this, &UGA_Paratroopers::OnActorSpawnedDuringDrop));
		return;
	}
	if (not bNeedsHandler && M_ActorSpawnedHandle.IsValid())
	{
		World->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
		M_ActorSpawnedHandle.Reset();
	}
}

bool UGA_Paratroopers::GetHasTeamWeaponSquadWithoutGun() const
{
	for (const FParatrooperDropRun& Run : M_DropRuns)
	{
		for (const FParatrooperSquadInDrop& SquadInDrop : Run.SquadsInDrop)
		{
			if (SquadInDrop.bM_IsTeamWeaponSquad && not SquadInDrop.bM_HasQueuedUnits && SquadInDrop.Squad.IsValid())
			{
				return true;
			}
		}
	}
	return false;
}

void UGA_Paratroopers::HideTeamWeaponForDrop(ATeamWeapon* TeamWeapon)
{
	if (not IsValid(TeamWeapon))
	{
		return;
	}
	TeamWeapon->SetActorHiddenInGame(true);
	TeamWeapon->SetActorEnableCollision(false);
	TeamWeapon->DisableTurret();
}

void UGA_Paratroopers::JumpTeamWeaponCargo(FParatrooperDropRun& Run, const FParatrooperWaitingToJump& WaitingUnit)
{
	ATeamWeapon* TeamWeapon = WaitingUnit.TeamWeapon.Get();
	if (not IsValid(TeamWeapon) || not TeamWeapon->IsUnitAlive())
	{
		MarkUnitDone(Run, WaitingUnit.Squad);
		return;
	}
	// The cargo canopy is far bigger than a soldier's: open it clear of the aircraft.
	const float CanopyClearance = ParatroopersConstants::CargoCanopyClearancePerScale *
		M_ParatroopersSettings.TeamWeaponCargoDescent.CanopyScale;
	const FVector StartLocation = GetJumpStartLocation(Run) - FVector(0.0f, 0.0f, CanopyClearance);
	UE_LOG(LogTemp, Display, TEXT("RTS_PARATROOPER_JUMP run=%d index=%d cargo=%s start=%s landing=%s"),
	       Run.RunId, Run.JumpedUnitCount, *TeamWeapon->GetName(), *StartLocation.ToString(),
	       *WaitingUnit.LandingTransform.GetLocation().ToString());
	++Run.JumpedUnitCount;

	UCargoParachuteDescentComponent* DescentComponent = NewObject<UCargoParachuteDescentComponent>(TeamWeapon);
	DescentComponent->RegisterComponent();
	const int32 RunId = Run.RunId;
	const TWeakObjectPtr<ASquadController> WeakSquad = WaitingUnit.Squad;
	DescentComponent->OnDescentFinished.BindWeakLambda(this, [this, RunId, WeakSquad](AActor* Load, const bool bLanded)
	{
		OnTeamWeaponCargoLanded(RunId, WeakSquad, Load, bLanded);
	});
	// Visible from here on; collision stays off until it is on the ground.
	TeamWeapon->SetActorHiddenInGame(false);
	// May finish synchronously and re-enter through OnTeamWeaponCargoLanded: Run is not used after.
	DescentComponent->StartDescent(
		M_ParatroopersSettings.TeamWeaponCargoDescent,
		M_ParatroopersSettings.DescentSettings.ParachuteMesh,
		StartLocation,
		WaitingUnit.LandingTransform);
}

void UGA_Paratroopers::OnTeamWeaponCargoLanded(
	const int32 RunId,
	const TWeakObjectPtr<ASquadController> Squad,
	AActor* Load,
	const bool bLanded)
{
	ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(Load);
	if (bLanded && IsValid(TeamWeapon))
	{
		TeamWeapon->SetActorEnableCollision(true);
		TeamWeapon->ConformToGround(0.f, true);
		// Arms only when the controller finished deploying; the descent kept it silent until now.
		TeamWeapon->SetWeaponsEnabledForTeamWeaponState(true);
	}
	if (FParatrooperDropRun* Run = FindRun(RunId))
	{
		MarkUnitDone(*Run, Squad);
	}
}

void UGA_Paratroopers::JumpCrewProxy(FParatrooperDropRun& Run, const FParatrooperWaitingToJump& WaitingUnit)
{
	ASquadUnit* SquadUnit = WaitingUnit.SquadUnit.Get();
	if (not IsValid(SquadUnit) || not SquadUnit->IsUnitAlive() || not IsValid(SquadUnit->GetMesh()))
	{
		MarkUnitDone(Run, WaitingUnit.Squad);
		return;
	}
	const FParatrooperDescentSettings& SoldierSettings = M_ParatroopersSettings.DescentSettings;
	const UCapsuleComponent* Capsule = SquadUnit->GetCapsuleComponent();
	const float HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 0.0f;
	// The proxy's origin is the soldier's feet; the jump start is given for a soldier's capsule centre.
	const FVector StartLocation = GetJumpStartLocation(Run) - FVector(0.0f, 0.0f, HalfHeight);
	USkeletalMeshComponent* RealMesh = SquadUnit->GetMesh();
	AParachuteJumperProxy* Proxy = AParachuteJumperProxy::SpawnForSquadUnit(
		SquadUnit,
		SoldierSettings.ParachuteMesh,
		SoldierSettings.ParachuteMontage,
		StartLocation,
		RealMesh->GetComponentRotation().Yaw);
	if (not IsValid(Proxy))
	{
		// Nothing to show coming down: the crewman simply appears at his post.
		RevealCrewUnit(SquadUnit, false);
		MarkUnitDone(Run, WaitingUnit.Squad);
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARATROOPER_JUMP run=%d index=%d crew_proxy=%s start=%s landing=%s"),
	       Run.RunId, Run.JumpedUnitCount, *SquadUnit->GetName(), *StartLocation.ToString(),
	       *RealMesh->GetComponentLocation().ToString());
	++Run.JumpedUnitCount;
	Run.JumperProxies.Add(Proxy);

	FCargoParachuteDescentSettings ProxySettings;
	ProxySettings.CanopyCount = 0;
	ProxySettings.DescentSpeed = SoldierSettings.DescentSpeed;
	ProxySettings.SwayAmplitudeDegrees = SoldierSettings.SwayAmplitudeDegrees;
	ProxySettings.SwayPeriodSeconds = SoldierSettings.SwayPeriodSeconds;
	ProxySettings.SwayPivotHeight = SoldierSettings.SwayPivotHeight;
	ProxySettings.SwaySettleSeconds = SoldierSettings.SwaySettleSeconds;

	UCargoParachuteDescentComponent* DescentComponent = NewObject<UCargoParachuteDescentComponent>(Proxy);
	DescentComponent->RegisterComponent();
	const int32 RunId = Run.RunId;
	const TWeakObjectPtr<ASquadController> WeakSquad = WaitingUnit.Squad;
	const TWeakObjectPtr<ASquadUnit> WeakUnit(SquadUnit);
	DescentComponent->OnDescentFinished.BindWeakLambda(
		this, [this, RunId, WeakSquad, WeakUnit](AActor* LandedProxy, const bool bLanded)
		{
			OnCrewProxyLanded(RunId, WeakSquad, WeakUnit, LandedProxy, bLanded);
		});
	const FTransform LandingTransform(FRotator(0.0f, RealMesh->GetComponentRotation().Yaw, 0.0f),
	                                  RealMesh->GetComponentLocation());
	// The controller keeps walking guards and snapping operators while the proxy falls: land where he is then.
	DescentComponent->SetLandingTrackComponent(RealMesh);
	DescentComponent->StartDescent(ProxySettings, nullptr, StartLocation, LandingTransform);
}

void UGA_Paratroopers::OnCrewProxyLanded(
	const int32 RunId,
	const TWeakObjectPtr<ASquadController> Squad,
	const TWeakObjectPtr<ASquadUnit> SquadUnit,
	AActor* Proxy,
	const bool bLanded)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	if (Run)
	{
		Run->JumperProxies.RemoveAll([Proxy](const TWeakObjectPtr<AParachuteJumperProxy>& Entry)
		{
			return not Entry.IsValid() || Entry.Get() == Proxy;
		});
	}
	if (IsValid(Proxy) && not Proxy->IsActorBeingDestroyed())
	{
		Proxy->Destroy();
	}
	ASquadUnit* RealUnit = SquadUnit.Get();
	if (IsValid(RealUnit) && RealUnit->IsUnitAlive())
	{
		bool bIsOperator = false;
		if (const ATeamWeaponController* TeamWeaponSquad = Cast<ATeamWeaponController>(Squad.Get()))
		{
			TArray<ASquadUnit*> Operators;
			TeamWeaponSquad->GetCrewOperators(Operators);
			bIsOperator = Operators.Contains(RealUnit);
		}
		RevealCrewUnit(RealUnit, bIsOperator);
	}
	if (Run)
	{
		MarkUnitDone(*Run, Squad);
	}
}

void UGA_Paratroopers::RevealCrewUnit(ASquadUnit* SquadUnit, const bool bIsOperator)
{
	if (not IsValid(SquadUnit))
	{
		return;
	}
	SquadUnit->SetActorHiddenInGame(false);
	SquadUnit->SetActorEnableCollision(true);
	if (USelectionComponent* SelectionComponent = SquadUnit->GetSelectionComponent())
	{
		SelectionComponent->SetCanBeSelected(true);
	}
	AInfantryWeaponMaster* InfantryWeapon = SquadUnit->GetInfantryWeapon();
	if (not IsValid(InfantryWeapon))
	{
		return;
	}
	if (bIsOperator)
	{
		// Same restriction the controller puts on operators: rifle away while they work the gun.
		InfantryWeapon->DisableWeaponSearch(false, true);
		return;
	}
	InfantryWeapon->SetAutoEngageTargets(false);
}

void UGA_Paratroopers::DestroyJumperProxies(FParatrooperDropRun& Run) const
{
	for (const TWeakObjectPtr<AParachuteJumperProxy>& Proxy : Run.JumperProxies)
	{
		if (AParachuteJumperProxy* LiveProxy = Proxy.Get())
		{
			LiveProxy->Destroy();
		}
	}
	Run.JumperProxies.Reset();
}

void UGA_Paratroopers::ReleaseAircraftHoldIfAllJumped(const FParatrooperDropRun& Run) const
{
	AAircraftMaster* Aircraft = Run.Aircraft.Get();
	if (not IsValid(Aircraft) || not GetHasEverySoldierJumped(Run))
	{
		return;
	}
	Aircraft->SetStraightRunHoldAtEnd(false);
}

bool UGA_Paratroopers::GetHasEverySoldierJumped(const FParatrooperDropRun& Run) const
{
	if (not Run.bM_HasReachedTarget || Run.PendingSquadSpawns > 0 || not Run.UnitsWaitingToJump.IsEmpty())
	{
		return false;
	}
	for (const FParatrooperSquadInDrop& SquadInDrop : Run.SquadsInDrop)
	{
		// A squad that is still loading its soldiers has not queued them yet.
		if (SquadInDrop.Squad.IsValid() && not SquadInDrop.bM_HasQueuedUnits)
		{
			return false;
		}
	}
	return true;
}

FVector UGA_Paratroopers::GetJumpStartLocation(const FParatrooperDropRun& Run) const
{
	const FVector BelowOffset(0.0f, 0.0f, M_ParatroopersSettings.JumpBelowAircraftOffset);
	AAircraftMaster* Aircraft = Run.Aircraft.Get();
	if (not IsValid(Aircraft) || not Aircraft->IsUnitAlive())
	{
		return Run.PassOverLocation - BelowOffset;
	}
	return Aircraft->GetActorLocation() - BelowOffset
		- Run.RunDirection * ParatroopersConstants::JumpBehindAircraftOffset;
}

FVector UGA_Paratroopers::GetLandingLocation(
	const FParatrooperDropRun& Run,
	const ASquadUnit* SquadUnit,
	const int32 JumpIndex) const
{
	const float SpiralRadius = FMath::Min(
		M_ParatroopersSettings.LandingSpreadRadius,
		ParatroopersConstants::LandingSpiralSpacing * FMath::Sqrt(static_cast<float>(JumpIndex) + 0.5f));
	const float SpiralAngle = static_cast<float>(JumpIndex) * ParatroopersConstants::GoldenAngleRadians;
	const FVector DesiredLocation = GetLandingTrailOrigin(Run, JumpIndex) +
		FVector(FMath::Cos(SpiralAngle), FMath::Sin(SpiralAngle), 0.0f) * SpiralRadius;
	bool bWasProjected = false;
	FVector GroundLocation = URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(
		this,
		DesiredLocation,
		ParatroopersConstants::NavProjectionExtentScale,
		bWasProjected);

	UWorld* World = GetWorld();
	if (IsValid(World))
	{
		const FVector TraceStart(GroundLocation.X, GroundLocation.Y, Run.PassOverLocation.Z);
		const FVector TraceEnd = TraceStart - FVector(0.0f, 0.0f, ParatroopersConstants::LandscapeTraceDepth);
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ParatrooperLandingTrace), false);
		QueryParams.AddIgnoredActor(SquadUnit);
		FHitResult LandscapeHit;
		if (World->LineTraceSingleByChannel(LandscapeHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
		{
			GroundLocation = LandscapeHit.ImpactPoint;
		}
		else
		{
			// The spiral point is past the landscape edge (a drop aimed at the map edge): land at the aim point
			// rather than on nothing, where the soldier would fall out of the world.
			FVector TargetGround;
			GroundLocation = ParatroopersConstants::TryFindLandscapeBelow(
				                 World, GetLandingTrailOrigin(Run, JumpIndex), SquadUnit, TargetGround)
				                 ? TargetGround
				                 : Run.TargetLocation;
		}
	}

	const UCapsuleComponent* Capsule = SquadUnit->GetCapsuleComponent();
	const float HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 0.0f;
	return GroundLocation + FVector(0.0f, 0.0f, HalfHeight);
}

FVector UGA_Paratroopers::GetLandingTrailOrigin(const FParatrooperDropRun& Run, const int32 JumpIndex) const
{
	if (M_CinematicLandingTrailLength <= 0.f)
	{
		return Run.TargetLocation;
	}
	const float TrailFraction = static_cast<float>(JumpIndex) / FMath::Max(1, Run.QueuedUnitCount - 1);
	return Run.TargetLocation + Run.RunDirection * M_CinematicLandingTrailLength * TrailFraction;
}

void UGA_Paratroopers::OnParatrooperDescentFinished(const int32 RunId, TWeakObjectPtr<ASquadController> Squad)
{
	FParatrooperDropRun* Run = FindRun(RunId);
	if (not Run)
	{
		return;
	}
	MarkUnitDone(*Run, Squad);
}

void UGA_Paratroopers::MarkUnitDone(FParatrooperDropRun& Run, const TWeakObjectPtr<ASquadController>& Squad)
{
	for (FParatrooperSquadInDrop& SquadInDrop : Run.SquadsInDrop)
	{
		if (SquadInDrop.Squad == Squad)
		{
			SquadInDrop.UnitsNotLanded = FMath::Max(0, SquadInDrop.UnitsNotLanded - 1);
			break;
		}
	}
	ReleaseFinishedSquads(Run);
}

void UGA_Paratroopers::ReleaseFinishedSquads(FParatrooperDropRun& Run) const
{
	// Collect first: releasing a squad sets it idle, which runs squad callbacks outside this ability.
	TArray<ASquadController*> SquadsToRelease;
	for (int32 Index = Run.SquadsInDrop.Num() - 1; Index >= 0; --Index)
	{
		const FParatrooperSquadInDrop& SquadInDrop = Run.SquadsInDrop[Index];
		ASquadController* Squad = SquadInDrop.Squad.Get();
		if (not IsValid(Squad))
		{
			Run.SquadsInDrop.RemoveAt(Index);
			continue;
		}
		if (SquadInDrop.bM_HasQueuedUnits && SquadInDrop.UnitsNotLanded <= 0)
		{
			SquadsToRelease.Add(Squad);
			Run.SquadsInDrop.RemoveAt(Index);
		}
	}
	for (ASquadController* Squad : SquadsToRelease)
	{
		ReleaseSquad(Squad);
		OnSquadLanded.Broadcast(Squad);
	}
}

void UGA_Paratroopers::ReleaseSquad(ASquadController* Squad) const
{
	if (not IsValid(Squad))
	{
		return;
	}
	Squad->EndParachuteDrop();
	if (FCoopEnemyPolicy::AppliesTo(Squad))
	{
		if (GetOwningPlayer() != CoopEnemy::Soviet)
		{
			return;
		}
		FCoopEnemyPolicy::Active->Land(const_cast<UGA_Paratroopers*>(this), Squad);
	}

	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::IsValidAIPlayer(GetOwningPlayer())
		: GetOwningPlayer() == ParatroopersConstants::PlayerOwner)
	{
		return;
	}
	// The squad lands for the AI player that owns this ability; that player's controller takes command of it.
	AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerForPlayer(this, GetOwningPlayer());
	if (not IsValid(EnemyController))
	{
		return;
	}
	if (UEnemyStrategicAIComponent* StrategicAI = EnemyController->GetEnemyStrategicAIComponent())
	{
		StrategicAI->RegisterDroppedUnitWithBlackboardWhenReady(Squad);
	}
}

bool UGA_Paratroopers::GetIsRunFinished(const FParatrooperDropRun& Run) const
{
	const bool bAircraftGone = not Run.Aircraft.IsValid();
	return bAircraftGone
		&& Run.PendingSquadSpawns <= 0
		&& Run.UnitsWaitingToJump.IsEmpty()
		&& Run.SquadsInDrop.IsEmpty();
}

void UGA_Paratroopers::FinishRunIfDone(const int32 RunId)
{
	const int32 RunIndex = M_DropRuns.IndexOfByPredicate([RunId](const FParatrooperDropRun& Run)
	{
		return Run.RunId == RunId;
	});
	if (not M_DropRuns.IsValidIndex(RunIndex))
	{
		BroadcastParatroopersFinishedIfNeeded();
		return;
	}
	ReleaseFinishedSquads(M_DropRuns[RunIndex]);
	if (not GetIsRunFinished(M_DropRuns[RunIndex]))
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DropRuns[RunIndex].JumpTimerHandle);
	}
	M_DropRuns.RemoveAt(RunIndex);
	BroadcastParatroopersFinishedIfNeeded();
}

void UGA_Paratroopers::OnSpawnedAircraftDestroyed(AActor* DestroyedActor)
{
	TArray<int32> RunIdsOfAircraft;
	for (const FParatrooperDropRun& Run : M_DropRuns)
	{
		if (Run.Aircraft.Get() == DestroyedActor)
		{
			RunIdsOfAircraft.Add(Run.RunId);
		}
	}
	for (const int32 RunId : RunIdsOfAircraft)
	{
		if (FParatrooperDropRun* Run = FindRun(RunId))
		{
			// The weak pointer still resolves during OnDestroyed; a run shot down before the target ends here.
			Run->Aircraft.Reset();
		}
		FinishRunIfDone(RunId);
	}
}

void UGA_Paratroopers::BroadcastParatroopersFinishedIfNeeded()
{
	if (not M_DropRuns.IsEmpty())
	{
		return;
	}
	BroadcastAbilityEnded();
}
