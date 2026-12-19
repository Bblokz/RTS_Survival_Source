// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAirPatrolBase.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

#include "EngineUtils.h"
#include "EnemyAirPatrolData.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/UnitGroupMiniMapMarker.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogEnemyAirPatrol, Log, All);

namespace EnemyAirPatrolConstants
{
	constexpr float FormationOffsetMultiplier = 1.f;
	constexpr int32 MinPatrolPoints = 2;
	// Stagger between the planes of one flight so they do not land at the same moment.
	constexpr float PadStaggerSeconds = 4.f;
	constexpr float MinIntervalSeconds = 10.f;

	// Editor drawing.
	constexpr float PadRadius = 1050.f;
	constexpr float PadRingThickness = 8.f;
	constexpr float PointRadius = 90.f;
	constexpr float PathLiftZ = 60.f;
	constexpr float PatrolDashSize = 120.f;
	constexpr float OriginLinkThickness = 1.5f;
	constexpr float PlaneStemHeight = 2500.f;
	// Fixed approach: length of the drawn approach line from each pad (the planes start at the map edge beyond it).
	constexpr float ApproachLineLength = 15000.f;
	constexpr float ApproachDashSize = 400.f;
}

namespace
{
	FVector LiftAirPatrolPoint(const FVector& Point)
	{
		return Point + FVector(0.f, 0.f, EnemyAirPatrolConstants::PathLiftZ);
	}
}

AEnemyAirPatrolBase::AEnemyAirPatrolBase()
{
	// A 2 x 2 pad field and a triangle patrol in front of it; drag both into place.
	LandingPoints = {FVector(-2500.f, -2500.f, 0.f), FVector(-2500.f, 2500.f, 0.f),
	                 FVector(2500.f, -2500.f, 0.f), FVector(2500.f, 2500.f, 0.f)};
	PatrolPoints = {FVector(8000.f, 0.f, 0.f), FVector(12000.f, 6000.f, 0.f), FVector(12000.f, -6000.f, 0.f)};
	Minimap.bShowOnMinimap = true;
#if WITH_EDITORONLY_DATA
	struct FConstructorStatics
	{
		ConstructorHelpers::FObjectFinderOptional<UTexture2D> AirPatrolSprite;

		FConstructorStatics()
			: AirPatrolSprite(TEXT("/Engine/EditorResources/S_SkyAtmosphere"))
		{
		}
	};
	static FConstructorStatics ConstructorStatics;
	M_AirPatrolSprite = ConstructorStatics.AirPatrolSprite.Get();
#endif
}

void AEnemyAirPatrolBase::BeginPlay()
{
	Super::BeginPlay();
	if (bStartOnBeginPlay)
	{
		StartAirPatrols();
	}
}

void AEnemyAirPatrolBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_NextFlightTimerHandle);
		World->GetTimerManager().ClearTimer(M_MinimapTimerHandle);
	}
	RemoveMinimapMarker();
	M_ActiveDrops.Empty();
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------
// Start / stop / alarm
// ------------------------------------------------------------------

void AEnemyAirPatrolBase::StartAirPatrols()
{
	if (bM_IsRunning || not GetIsValidPatrolData())
	{
		return;
	}
	bM_IsRunning = true;
	WaitForEnemyAI(PatrolData->FirstPatrolDelaySeconds);
}

void AEnemyAirPatrolBase::StopAirPatrols()
{
	bM_IsRunning = false;
	CancelWaitForEnemyAI();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_NextFlightTimerHandle);
	}
}

int32 AEnemyAirPatrolBase::SendPatrolsToAttack(const FVector TargetLocation)
{
	bM_IsAttacking = true;
	M_AttackTarget = TargetLocation;
	if (bM_FlightInProgress)
	{
		// The group gets its attack order once the last plane has unloaded.
		return 0;
	}
	return OrderAttack(GetLivingPatrolUnits());
}

int32 AEnemyAirPatrolBase::SendAllAirPatrolsToAttack(const UObject* WorldContextObject, const FVector TargetLocation)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return 0;
	}
	int32 UnitsSent = 0;
	for (TActorIterator<AEnemyAirPatrolBase> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			UnitsSent += It->SendPatrolsToAttack(TargetLocation);
		}
	}
	return UnitsSent;
}

int32 AEnemyAirPatrolBase::GetLivingPatrolUnitCount() const
{
	return GetLivingPatrolUnits().Num();
}

// ------------------------------------------------------------------
// Flights
// ------------------------------------------------------------------

void AEnemyAirPatrolBase::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	M_EnemyController = EnemyController;
	M_Difficulty = Difficulty;
	OnFlightDue();
}

void AEnemyAirPatrolBase::OnEnemyAINeverReady()
{
	bM_IsRunning = false;
}

void AEnemyAirPatrolBase::OnFlightDue()
{
	if (not bM_IsRunning)
	{
		return;
	}
	if (not GetAreFlightsAllowed())
	{
		UE_LOG(LogEnemyAirPatrol, Display, TEXT("AIR_PATROL %s: its airfield is gone, no more flights."),
		       *AirPatrolId.ToString());
		StopAirPatrols();
		return;
	}
	if (bM_FlightInProgress || GetIsPreviousPatrolAlive())
	{
		UE_LOG(LogEnemyAirPatrol, Display, TEXT("AIR_PATROL %s: flight skipped, the previous patrol still has %d "
			       "units."), *AirPatrolId.ToString(), GetLivingPatrolUnitCount());
		ScheduleNextFlight();
		return;
	}
	LaunchFlight();
	ScheduleNextFlight();
}

void AEnemyAirPatrolBase::ScheduleNextFlight()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not bM_IsRunning || not GetIsValidPatrolData())
	{
		return;
	}
	const float Variance = PatrolData->IntervalVarianceFraction;
	const float Interval = FMath::Max(EnemyAirPatrolConstants::MinIntervalSeconds,
	                                  PatrolData->PatrolIntervalSeconds * FMath::FRandRange(1.f - Variance,
		                                  1.f + Variance));
	TWeakObjectPtr<AEnemyAirPatrolBase> WeakThis(this);
	World->GetTimerManager().SetTimer(M_NextFlightTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnFlightDue();
		}
	}), Interval, false);
}

void AEnemyAirPatrolBase::LaunchFlight()
{
	const TArray<FVector> WorldPads = GetWorldPoints(LandingPoints);
	if (WorldPads.IsEmpty() || not GetIsValidPatrolData())
	{
		return;
	}
	const TArray<FEnemyAirDropUnits> UnitsPerPad = SplitUnitsOverPads(WorldPads);
	M_PatrolUnits.Empty();
	M_ExpectedUnits = 0;
	M_ActiveDrops.Empty();
	bM_FlightInProgress = true;
	for (int32 PadIndex = 0; PadIndex < WorldPads.Num(); ++PadIndex)
	{
		if (UnitsPerPad[PadIndex].BaseUnits.IsEmpty())
		{
			continue;
		}
		if (SpawnPadDrop(WorldPads[PadIndex], UnitsPerPad[PadIndex], PadIndex))
		{
			M_ExpectedUnits += UnitsPerPad[PadIndex].BaseUnits.Num();
		}
	}
	if (M_ActiveDrops.IsEmpty())
	{
		bM_FlightInProgress = false;
		RTSFunctionLibrary::ReportError("Air patrol base " + GetName() + " has no units for this difficulty in its "
			"data asset, or no air drop could spawn.");
		return;
	}
	M_FlightCount++;
	UE_LOG(LogEnemyAirPatrol, Display, TEXT("AIR_PATROL %s: flight %d with %d units on %d pads"),
	       *AirPatrolId.ToString(), M_FlightCount, M_ExpectedUnits, M_ActiveDrops.Num());
}

TArray<FEnemyAirDropUnits> AEnemyAirPatrolBase::SplitUnitsOverPads(const TArray<FVector>& WorldPads) const
{
	TArray<FEnemyAirDropUnits> UnitsPerPad;
	UnitsPerPad.SetNum(WorldPads.Num());
	int32 NextPad = 0;
	for (const FEnemyAirDropUnitEntry& Entry : PatrolData->GetPatrolUnitsForDifficulty(M_Difficulty))
	{
		for (int32 UnitIndex = 0; UnitIndex < Entry.Count; ++UnitIndex)
		{
			// One entry per unit, so each pad's drop carries its own share (each unit still picks an option).
			FEnemyAirDropUnitEntry& Single = UnitsPerPad[NextPad].BaseUnits.AddDefaulted_GetRef();
			Single.UnitOptions = Entry.UnitOptions;
			Single.Count = 1;
			NextPad = (NextPad + 1) % WorldPads.Num();
		}
	}
	return UnitsPerPad;
}

bool AEnemyAirPatrolBase::SpawnPadDrop(const FVector& PadLocation, const FEnemyAirDropUnits& PadUnits,
                                       const int32 PadIndex)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FTransform SpawnTransform(PadLocation);
	AEnemyAirDrop* AirDrop = World->SpawnActorDeferred<AEnemyAirDrop>(
		AEnemyAirDrop::StaticClass(), SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(AirDrop))
	{
		return false;
	}
	FEnemyAirDropDeliverySettings Delivery;
	Delivery.Delivery = EEnemyAirDropDelivery::CargoPlane;
	Delivery.CargoPlaneAbility = PatrolData->CargoPlaneAbility;
	// Only the first plane warns, so one flight is one announcement.
	Delivery.bWarnPlayer = PatrolData->bWarnPlayer && M_ActiveDrops.IsEmpty();
	// This base gives the orders.
	Delivery.bHandUnitsToEnemyAI = false;
	Delivery.bUseFixedApproach = PatrolData->bUseFixedApproach;
	Delivery.ApproachFromYaw = PatrolData->ApproachFromYaw;
	const FName DropId(*FString::Printf(TEXT("%s_Flight%d_Pad%d"), *GetPlacementId().ToString(), M_FlightCount + 1,
	                                    PadIndex));
	AirDrop->EnemyPlayer = EnemyPlayer;
	AirDrop->InitRuntimeAirDrop(DropId, PadUnits, Delivery, M_ActiveDrops.Num() * EnemyAirPatrolConstants::PadStaggerSeconds);
	AirDrop->OnUnitDelivered.AddUObject(this, &AEnemyAirPatrolBase::HandleUnitDelivered);
	AirDrop->OnAirDropFinished.AddDynamic(this, &AEnemyAirPatrolBase::HandleAirDropFinished);
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		M_ActiveDrops.Add(AirDrop);
		AirDrop->FinishSpawning(SpawnTransform);
		return true;
	}
	AirDrop->FinishSpawning(SpawnTransform);
	M_ActiveDrops.Add(AirDrop);
	return true;
}

void AEnemyAirPatrolBase::HandleUnitDelivered(AEnemyAirDrop* AirDrop, AActor* Unit)
{
	if (not IsValid(Unit) || not M_ActiveDrops.Contains(AirDrop))
	{
		return;
	}
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->AirDelivered(Unit))
	{
		return;
	}
	M_PatrolUnits.AddUnique(Unit);
	if (bM_FlightInProgress && M_PatrolUnits.Num() >= M_ExpectedUnits)
	{
		DispatchPatrol();
	}
}

void AEnemyAirPatrolBase::HandleAirDropFinished(AEnemyAirDrop* AirDrop)
{
	M_ActiveDrops.Remove(AirDrop);
	if (IsValid(AirDrop))
	{
		AirDrop->SetLifeSpan(1.f);
	}
	if (FCoopEnemyPolicy::AppliesTo(this) && M_ActiveDrops.IsEmpty())
	{
		FCoopEnemyPolicy::Active->AirFinished();
	}
	if (M_ActiveDrops.IsEmpty() && bM_FlightInProgress)
	{
		// A plane was shot down with its cargo: the rest goes out without it.
		DispatchPatrol();
	}
}

// ------------------------------------------------------------------
// Orders
// ------------------------------------------------------------------

void AEnemyAirPatrolBase::DispatchPatrol()
{
	bM_FlightInProgress = false;
	if (FCoopEnemyPolicy::AppliesTo(this) && FCoopEnemyPolicy::Active->AirReleased())
	{
		return;
	}
	const TArray<AActor*> Units = GetLivingPatrolUnits();
	if (Units.IsEmpty())
	{
		return;
	}
	if (PatrolData->bInfantryFleesWhenVehiclesLost)
	{
		if (UEnemyFallbackSubsystem* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this))
		{
			Fallback->WatchVehicleEscortedGroup(Units);
		}
	}
	if (bM_IsAttacking)
	{
		OrderAttack(Units);
	}
	else
	{
		OrderPatrol(Units);
	}
	if (Minimap.bShowOnMinimap)
	{
		StartMinimapMarker(Units);
	}
	UE_LOG(LogEnemyAirPatrol, Display, TEXT("AIR_PATROL %s: %d units landed and %s"), *AirPatrolId.ToString(),
	       Units.Num(), bM_IsAttacking ? TEXT("attack the player base") : TEXT("patrol"));
	OnPatrolLanded.Broadcast(this, Units);
}

TArray<AActor*> AEnemyAirPatrolBase::GetLivingPatrolUnits() const
{
	TArray<AActor*> LivingUnits;
	for (const TWeakObjectPtr<AActor>& Unit : M_PatrolUnits)
	{
		if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit.Get()))
		{
			LivingUnits.Add(Unit.Get());
		}
	}
	return LivingUnits;
}

void AEnemyAirPatrolBase::OrderPatrol(const TArray<AActor*>& Units) const
{
	const TArray<FVector> WorldPatrolPoints = GetWorldPoints(PatrolPoints);
	if (not GetIsValidEnemyController() || WorldPatrolPoints.Num() < EnemyAirPatrolConstants::MinPatrolPoints)
	{
		return;
	}
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	FVector LocationSum = FVector::ZeroVector;
	for (AActor* Unit : Units)
	{
		if (ASquadController* Squad = Cast<ASquadController>(Unit))
		{
			Squads.Add(Squad);
		}
		else if (ATankMaster* Tank = Cast<ATankMaster>(Unit))
		{
			Tanks.Add(Tank);
		}
		LocationSum += Unit->GetActorLocation();
	}
	if (UEnemyDirectControlComponent* DirectControl = M_EnemyController->GetEnemyDirectControlComponent())
	{
		DirectControl->DeregisterDirectControlUnits(Units);
	}
	const FRandomPatrolWithAttackMoveSettings& Settings = PatrolData->PatrolSettings;
	M_EnemyController->MoveRandomPatrolWithAttackMoveFormation(
		Squads, Tanks, WorldPatrolPoints, Settings.OverrideFirstPatrolPointIndex, Settings.AmountIterationsAtPatrolPoint,
		Settings.GuardTimePerPatrolPointIteration, Settings.GuardSphereRadius, PatrolData->MaxFormationWidth,
		EnemyAirPatrolConstants::FormationOffsetMultiplier, Settings.AttackMoveSettings, LocationSum / Units.Num());
}

int32 AEnemyAirPatrolBase::OrderAttack(const TArray<AActor*>& Units) const
{
	if (Units.IsEmpty() || not GetIsValidEnemyController() || not GetIsValidPatrolData())
	{
		return 0;
	}
	return M_EnemyController->SendUnitsToAttackLocation(Units, M_AttackTarget, PatrolData->AttackSettings,
	                                                    PatrolData->MaxFormationWidth,
	                                                    EnemyAirPatrolConstants::FormationOffsetMultiplier);
}

// ------------------------------------------------------------------
// Checks
// ------------------------------------------------------------------

bool AEnemyAirPatrolBase::GetIsValidEnemyController() const
{
	if (M_EnemyController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_EnemyController", "GetIsValidEnemyController", this);
	return false;
}

bool AEnemyAirPatrolBase::GetIsValidPatrolData() const
{
	if (IsValid(PatrolData))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "PatrolData", "GetIsValidPatrolData", this);
	return false;
}

bool AEnemyAirPatrolBase::GetIsPreviousPatrolAlive() const
{
	return not GetLivingPatrolUnits().IsEmpty();
}

bool AEnemyAirPatrolBase::GetAreFlightsAllowed() const
{
	// A destroyed actor is nulled by garbage collection, so "not set" and "destroyed" look the same once collected.
	if (FlightsOnlyWhileAlive == nullptr)
	{
		return true;
	}
	return RTSFunctionLibrary::RTSIsValid(FlightsOnlyWhileAlive);
}

// ------------------------------------------------------------------
// Minimap
// ------------------------------------------------------------------

void AEnemyAirPatrolBase::StartMinimapMarker(const TArray<AActor*>& Units)
{
	RemoveMinimapMarker();
	FEnemyWaveSpawnerMinimapMarker Marker;
	for (AActor* Unit : Units)
	{
		Marker.Units.Add(Unit);
	}
	if (not RTSUnitGroupMiniMapMarker::UpdateFromUnits(Marker.Units, Marker.Location, Marker.HeadingAnchor,
	                                                   Marker.HeadingYaw))
	{
		return;
	}
	Marker.HeadingAnchor = Marker.Location;
	const FString IdBase = AirPatrolId.IsNone() ? GetName() : AirPatrolId.ToString();
	Marker.IconId = FName(*FString::Printf(TEXT("AirPatrol_%s_%d"), *IdBase, M_FlightCount));
	RTSUnitGroupMiniMapMarker::AddIcons(this, Marker.IconId, Marker.Location, Marker.HeadingYaw, Minimap.HeadingIcon,
	                                    Minimap.BadgeIcon);
	M_Marker = Marker;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TWeakObjectPtr<AEnemyAirPatrolBase> WeakThis(this);
	World->GetTimerManager().SetTimer(M_MinimapTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->UpdateMinimapMarker();
		}
	}), RTSUnitGroupMiniMapMarker::UpdateIntervalSeconds, true);
}

void AEnemyAirPatrolBase::UpdateMinimapMarker()
{
	if (RTSUnitGroupMiniMapMarker::UpdateFromUnits(M_Marker.Units, M_Marker.Location, M_Marker.HeadingAnchor,
	                                               M_Marker.HeadingYaw))
	{
		RTSUnitGroupMiniMapMarker::MoveIcons(this, M_Marker.IconId, M_Marker.Location, M_Marker.HeadingYaw);
		return;
	}
	RemoveMinimapMarker();
}

void AEnemyAirPatrolBase::RemoveMinimapMarker()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_MinimapTimerHandle);
	}
	if (not M_Marker.IconId.IsNone())
	{
		RTSUnitGroupMiniMapMarker::RemoveIcons(this, M_Marker.IconId);
	}
	M_Marker = FEnemyWaveSpawnerMinimapMarker();
}

// ------------------------------------------------------------------
// Editor
// ------------------------------------------------------------------

FColor AEnemyAirPatrolBase::GetPlacementColor() const
{
	return EnemyPlacementColors::AirDrop;
}

FString AEnemyAirPatrolBase::GetPlacementKindName() const
{
	return TEXT("AIR PATROL");
}

UTexture2D* AEnemyAirPatrolBase::GetEditorSpriteTexture() const
{
#if WITH_EDITORONLY_DATA
	return M_AirPatrolSprite;
#else
	return nullptr;
#endif
}

FString AEnemyAirPatrolBase::GetConfigurationProblem() const
{
	if (PatrolData == nullptr)
	{
		return TEXT("no patrol data asset");
	}
	if (LandingPoints.IsEmpty())
	{
		return TEXT("no landing points");
	}
	if (PatrolPoints.Num() < EnemyAirPatrolConstants::MinPatrolPoints)
	{
		return TEXT("patrol needs 2+ points");
	}
	return FString();
}

void AEnemyAirPatrolBase::BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyAirPatrolConstants;
	const FColor Color = GetPlacementColor();
	const FColor PatrolColor = EnemyPlacementColors::PatrolWave;
	const TArray<FVector> WorldPads = GetWorldPoints(LandingPoints);
	const TArray<FVector> WorldPatrol = GetWorldPoints(PatrolPoints);
	for (const FVector& Pad : WorldPads)
	{
		// A landing ring per pad with the plane's descent above it.
		OutSummary.AddCircle(LiftAirPatrolPoint(Pad), PadRadius, Color, PadRingThickness);
		OutSummary.ArrowLines.Emplace(Pad + FVector(0.f, 0.f, PlaneStemHeight), LiftAirPatrolPoint(Pad), Color);
		OutDetail.Lines.Emplace(GetActorLocation(), Pad, Color, OriginLinkThickness);
	}
	if (IsValid(PatrolData) && PatrolData->bUseFixedApproach)
	{
		// The planes fly in along these lines from the map edge and leave back along them.
		const FVector FromDirection = FRotator(0.f, PatrolData->ApproachFromYaw, 0.f).Vector().GetSafeNormal2D();
		for (const FVector& Pad : WorldPads)
		{
			const FVector PadAir = Pad + FVector(0.f, 0.f, PlaneStemHeight);
			OutDetail.DashedLines.Emplace(PadAir + FromDirection * ApproachLineLength, PadAir, Color,
			                              ApproachDashSize);
		}
	}
	if (not WorldPads.IsEmpty() && not WorldPatrol.IsEmpty())
	{
		OutDetail.ArrowLines.Emplace(LiftAirPatrolPoint(WorldPads[0]), LiftAirPatrolPoint(WorldPatrol[0]),
		                             PatrolColor);
	}
	for (int32 PointIndex = 0; PointIndex < WorldPatrol.Num(); ++PointIndex)
	{
		const FVector& Point = WorldPatrol[PointIndex];
		const FVector& Next = WorldPatrol[(PointIndex + 1) % WorldPatrol.Num()];
		if (WorldPatrol.Num() > 1)
		{
			OutSummary.DashedLines.Emplace(LiftAirPatrolPoint(Point), LiftAirPatrolPoint(Next), PatrolColor,
			                               PatrolDashSize);
		}
		OutSummary.Spheres.Emplace(PointRadius, Point, FLinearColor(PatrolColor),
		                           FDebugRenderSceneProxy::EDrawType::WireMesh);
	}
}
