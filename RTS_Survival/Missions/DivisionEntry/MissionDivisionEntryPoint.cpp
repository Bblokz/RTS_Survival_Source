// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionDivisionEntryPoint.h"

#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyDivisionArmySpawner.h"
#include "RTS_Survival/Enemy/ItemSites/EnemyItemSiteTypes.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace MissionDivisionEntryPointConstants
{
	// Dark orange: enemy reinforcements from outside the map, apart from the red attack waves.
	const FColor PlacementColor(255, 140, 20);
	constexpr float EntryRingRadius = 900.f;
	constexpr float WaypointRadius = 250.f;
	constexpr float PathLift = 150.f;
	constexpr float PathThickness = 6.f;
	constexpr float StemHeight = 1200.f;
	constexpr float FormationOffsetMultiplier = 1.f;
}

AMissionDivisionEntryPoint::AMissionDivisionEntryPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	ConvoyTruck = FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_ZilAmmo);
	// A formation that waits for one unit stuck in rubble would hold the whole division at its entry.
	AttackMoveSettings.MaxStragglerWaitSeconds = 20.f;
}

void AMissionDivisionEntryPoint::BeginPlay()
{
	Super::BeginPlay();
	WaitForEnemyAI(0.f);
}

void AMissionDivisionEntryPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	M_QueuedEntries.Empty();
	Super::EndPlay(EndPlayReason);
}

void AMissionDivisionEntryPoint::BeginDivisionEntry(const FWorldMissionEnteringDivision& Division,
                                                   FOnMissionDivisionEntryFinished OnFinished)
{
	FMissionDivisionQueuedEntry Entry;
	Entry.Division = Division;
	Entry.OnFinished = MoveTemp(OnFinished);
	if (bM_HasEnemyAIFailed)
	{
		Entry.OnFinished.ExecuteIfBound(0, nullptr);
		return;
	}

	if (not bM_IsEnemyAIReady)
	{
		M_QueuedEntries.Add(MoveTemp(Entry));
		return;
	}

	StartDivisionEntry(Entry);
}

void AMissionDivisionEntryPoint::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	M_EnemyController = EnemyController;
	bM_IsEnemyAIReady = true;
	StartQueuedEntries();
}

void AMissionDivisionEntryPoint::OnEnemyAINeverReady()
{
	bM_HasEnemyAIFailed = true;
	// Copy first: a callback may hand this entry point another division.
	const TArray<FMissionDivisionQueuedEntry> FailedEntries = MoveTemp(M_QueuedEntries);
	M_QueuedEntries.Empty();
	for (const FMissionDivisionQueuedEntry& Entry : FailedEntries)
	{
		Entry.OnFinished.ExecuteIfBound(0, nullptr);
	}
}

void AMissionDivisionEntryPoint::StartQueuedEntries()
{
	const TArray<FMissionDivisionQueuedEntry> EntriesToStart = MoveTemp(M_QueuedEntries);
	M_QueuedEntries.Empty();
	for (const FMissionDivisionQueuedEntry& Entry : EntriesToStart)
	{
		StartDivisionEntry(Entry);
	}
}

void AMissionDivisionEntryPoint::StartDivisionEntry(const FMissionDivisionQueuedEntry& Entry)
{
	UEnemyDivisionArmySpawner* ArmySpawner = CreateArmySpawner();
	if (not IsValid(ArmySpawner))
	{
		Entry.OnFinished.ExecuteIfBound(0, nullptr);
		return;
	}

	FEnemyDivisionArmySettings Settings;
	// This actor sends the units on itself once they all stand; the spawner must not hand them over first.
	Settings.DefaultOrders = EEnemyDivisionArmyOrders::HoldStart;
	Settings.ConvoyTruck = ConvoyTruck;
	Settings.UnitSpacingMultiplier = UnitSpacingMultiplier;

	const TWeakObjectPtr<UEnemyDivisionArmySpawner> WeakSpawner(ArmySpawner);
	const FOnMissionDivisionEntryFinished OnFinished = Entry.OnFinished;
	ArmySpawner->OnArmySpawned.AddWeakLambda(this, [this, WeakSpawner, OnFinished](int32)
	{
		HandleArmySpawned(WeakSpawner, OnFinished);
	});

	UE_LOG(LogTemp, Display, TEXT("RTS_DIVISION_ENTRY entering at=%s division=%s units=%d"), *GetName(),
	       *Entry.Division.GetDisplayNameOrTypeName().ToString(), Entry.Division.Army.GetUnitCount());
	ArmySpawner->StartSpawningArmy(Entry.Division.Army, Settings, GetEnemyPlayer());
}

UEnemyDivisionArmySpawner* AMissionDivisionEntryPoint::CreateArmySpawner()
{
	UEnemyDivisionArmySpawner* ArmySpawner = NewObject<UEnemyDivisionArmySpawner>(this);
	if (not IsValid(ArmySpawner))
	{
		RTSFunctionLibrary::ReportError("Division entry point " + GetName() + " could not create an army spawner.");
		return nullptr;
	}

	ArmySpawner->RegisterComponent();
	M_ArmySpawners.Add(ArmySpawner);
	return ArmySpawner;
}

void AMissionDivisionEntryPoint::HandleArmySpawned(const TWeakObjectPtr<UEnemyDivisionArmySpawner> WeakSpawner,
                                                   const FOnMissionDivisionEntryFinished OnFinished)
{
	UEnemyDivisionArmySpawner* ArmySpawner = WeakSpawner.Get();
	if (not IsValid(ArmySpawner))
	{
		OnFinished.ExecuteIfBound(0, nullptr);
		return;
	}

	const TArray<AActor*> Units = ArmySpawner->GetLivingUnits();
	SendArmyOn(Units);
	OnFinished.ExecuteIfBound(Units.Num(), ArmySpawner);
}

void AMissionDivisionEntryPoint::SendArmyOn(const TArray<AActor*>& Units)
{
	if (Units.IsEmpty())
	{
		return;
	}

	switch (Orders)
	{
	case EMissionDivisionEntryOrders::AttackMoveAlongWaypoints:
		AttackMoveAlongWaypoints(Units);
		return;
	case EMissionDivisionEntryOrders::EnemyAIControl:
		HandToEnemyAIControl(Units);
		return;
	case EMissionDivisionEntryOrders::HoldAtEntry:
		return;
	}
}

void AMissionDivisionEntryPoint::AttackMoveAlongWaypoints(const TArray<AActor*>& Units)
{
	const TArray<FVector> WorldWaypoints = GetWorldPoints(Waypoints);
	if (WorldWaypoints.IsEmpty() || not GetIsValidEnemyController())
	{
		HandToEnemyAIControl(Units);
		return;
	}

	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	for (AActor* Unit : Units)
	{
		if (ASquadController* Squad = Cast<ASquadController>(Unit))
		{
			Squads.Add(Squad);
			continue;
		}

		if (ATankMaster* Tank = Cast<ATankMaster>(Unit))
		{
			Tanks.Add(Tank);
		}
	}

	// Formation movement assumes the wave supply was paid for (each unit refunds one when it dies). Deliberately NOT
	// paid: a division comes from outside the map, and paying could take the supply to 0 or below, which silently
	// skips the map's scripted waves that do not top up their own supply while the division lives. The cost: each
	// dead division unit leaves the enemy one extra wave supply.
	M_EnemyController->MoveAttackMoveFormationToLocation(Squads, Tanks, WorldWaypoints,
	                                                     GetFinalWaypointDirection(WorldWaypoints), MaxFormationWidth,
	                                                     MissionDivisionEntryPointConstants::FormationOffsetMultiplier,
	                                                     AttackMoveSettings, GetActorLocation());
}

void AMissionDivisionEntryPoint::HandToEnemyAIControl(const TArray<AActor*>& Units)
{
	if (not GetIsValidEnemyController())
	{
		return;
	}

	UEnemyDirectControlComponent* DirectControl = M_EnemyController->GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		RTSFunctionLibrary::ReportError("Division entry point " + GetName() +
			": the enemy controller has no direct control component; the division holds its entry instead.");
		return;
	}

	DirectControl->RegisterDirectControlUnits(Units);
}

FRotator AMissionDivisionEntryPoint::GetFinalWaypointDirection(const TArray<FVector>& WorldWaypoints) const
{
	if (WorldWaypoints.IsEmpty())
	{
		return GetActorRotation();
	}

	const FVector PreviousPoint = WorldWaypoints.Num() > 1 ? WorldWaypoints[WorldWaypoints.Num() - 2] : GetActorLocation();
	const FVector Direction = (WorldWaypoints.Last() - PreviousPoint).GetSafeNormal2D();
	return Direction.IsNearlyZero() ? GetActorRotation() : Direction.Rotation();
}

bool AMissionDivisionEntryPoint::GetIsValidEnemyController() const
{
	if (M_EnemyController.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_EnemyController", "GetIsValidEnemyController", this);
	return false;
}

FText AMissionDivisionEntryPoint::GetEntryLabelOrName() const
{
	if (not EntryLabel.IsEmpty())
	{
		return EntryLabel;
	}

#if WITH_EDITOR
	return FText::FromString(GetActorLabel());
#else
	return FText::FromString(GetName());
#endif
}

FColor AMissionDivisionEntryPoint::GetPlacementColor() const
{
	return MissionDivisionEntryPointConstants::PlacementColor;
}

FString AMissionDivisionEntryPoint::GetConfigurationProblem() const
{
	if (Orders == EMissionDivisionEntryOrders::AttackMoveAlongWaypoints && Waypoints.IsEmpty())
	{
		return TEXT("no waypoints: divisions join the enemy AI at once");
	}

	if (EntryLabel.IsEmpty())
	{
		return TEXT("no entry label for the division timer");
	}

	return FString();
}

FString AMissionDivisionEntryPoint::GetPlacementKindName() const
{
	return TEXT("DIVISION ENTRY");
}

void AMissionDivisionEntryPoint::BuildEditorShapes(FEnemyPlacementShapes& OutSummary,
                                                   FEnemyPlacementShapes& OutDetail) const
{
	using namespace MissionDivisionEntryPointConstants;
	const FColor Color = GetPlacementColor();
	const FVector Origin = GetActorLocation();
	const FVector Lift(0.f, 0.f, PathLift);
	OutSummary.Spheres.Emplace(EntryRingRadius, Origin, FLinearColor(Color), FDebugRenderSceneProxy::EDrawType::WireMesh);
	OutSummary.Lines.Emplace(Origin, Origin + FVector(0.f, 0.f, StemHeight), Color, PathThickness);

	FVector Previous = Origin;
	for (const FVector& Waypoint : GetWorldPoints(Waypoints))
	{
		OutSummary.ArrowLines.Emplace(Previous + Lift, Waypoint + Lift, Color);
		OutSummary.Lines.Emplace(Previous + Lift, Waypoint + Lift, Color, PathThickness);
		OutDetail.Spheres.Emplace(WaypointRadius, Waypoint, FLinearColor(Color),
		                          FDebugRenderSceneProxy::EDrawType::WireMesh);
		Previous = Waypoint;
	}
}
