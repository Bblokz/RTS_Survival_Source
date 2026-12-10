#include "SkirmishSiteChecks.h"

#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace
{
	// The lane units take out of a training exit: long and wide enough for a heavy tank to clear the door and turn.
	constexpr double VehicleLaneLength = 1500.;
	constexpr double VehicleLaneHalfWidth = 380.;
	constexpr double InfantryLaneLength = 900.;
	constexpr double InfantryLaneHalfWidth = 250.;
	// The lane starts this far out, past the door frame of the own building.
	constexpr double LaneStartOffset = 100.;
	constexpr double LaneHalfHeight = 300.;

	const UEnemyBuildingTrainerComponent* FindTrainerTemplate(UClass& BuildingClass)
	{
		if (const AActor* Default = Cast<AActor>(BuildingClass.GetDefaultObject()))
		{
			if (const UEnemyBuildingTrainerComponent* Native = Default->FindComponentByClass<UEnemyBuildingTrainerComponent>())
			{
				return Native;
			}
		}
		for (const UBlueprintGeneratedClass* Class = Cast<UBlueprintGeneratedClass>(&BuildingClass); Class;
		     Class = Cast<UBlueprintGeneratedClass>(Class->GetSuperClass()))
		{
			if (not IsValid(Class->SimpleConstructionScript))
			{
				continue;
			}
			for (const USCS_Node* Node : Class->SimpleConstructionScript->GetAllNodes())
			{
				if (const auto* Trainer = Node ? Cast<UEnemyBuildingTrainerComponent>(Node->ComponentTemplate) : nullptr)
				{
					return Trainer;
				}
			}
		}
		return nullptr;
	}

	/** @return The exit component's transform relative to the actor, through its parents in the construction script. */
	TOptional<FTransform> FindScsComponentLocal(UClass& BuildingClass, const FName ComponentName)
	{
		for (const UBlueprintGeneratedClass* Class = Cast<UBlueprintGeneratedClass>(&BuildingClass); Class;
		     Class = Cast<UBlueprintGeneratedClass>(Class->GetSuperClass()))
		{
			const USimpleConstructionScript* Script = Class->SimpleConstructionScript;
			if (not IsValid(Script))
			{
				continue;
			}
			const USCS_Node* Node = Script->FindSCSNode(ComponentName);
			const USceneComponent* Template = Node ? Cast<USceneComponent>(Node->ComponentTemplate) : nullptr;
			if (not IsValid(Template))
			{
				continue;
			}
			FTransform Local = Template->GetRelativeTransform();
			// Up the chain of construction script parents; the native root sits on the actor origin.
			for (const USCS_Node* Parent = Script->FindParentNode(const_cast<USCS_Node*>(Node)); Parent;
			     Parent = Script->FindParentNode(const_cast<USCS_Node*>(Parent)))
			{
				if (const USceneComponent* ParentTemplate = Cast<USceneComponent>(Parent->ComponentTemplate))
				{
					Local = Local * ParentTemplate->GetRelativeTransform();
				}
			}
			return Local;
		}
		return {};
	}
}

bool SkirmishSiteChecks::TraceGround(const UWorld& World, const FVector& Location, FHitResult& Hit)
{
	const FVector VerticalTrace(0.f, 0.f, 4500.f);
	return World.LineTraceSingleByChannel(Hit, Location + VerticalTrace, Location - VerticalTrace,
	                                     COLLISION_TRACE_LANDSCAPE);
}

bool SkirmishSiteChecks::CanSeatBuilding(const UWorld& World, const FTransform& Transform, const FVector2D& HalfExtent)
{
	constexpr double MaxGrade = 0.0875; // tan(5 degrees)
	constexpr double MaxDeviation = 70.0;
	const FVector Location = Transform.GetLocation();
	for (const double X : {-HalfExtent.X, 0.0, HalfExtent.X})
	{
		for (const double Y : {-HalfExtent.Y, 0.0, HalfExtent.Y})
		{
			const FVector Sample = Transform.TransformPosition(FVector(X, Y, 0));
			FHitResult Hit;
			const double AllowedHeightChange = FVector::Dist2D(Sample, Location) * MaxGrade + MaxDeviation;
			if (not TraceGround(World, Sample, Hit) || FMath::Abs(Hit.ImpactPoint.Z - Location.Z) > AllowedHeightChange
				|| Hit.ImpactNormal.Z < FMath::Cos(FMath::DegreesToRadians(5.0)))
			{
				return false;
			}
		}
	}
	return true;
}

bool SkirmishSiteChecks::IsSiteClear(const UWorld& World, const FTransform& Transform, const FVector2D& HalfExtent,
                                     const TArray<const AActor*>& IgnoredActors)
{
	constexpr double HalfHeight = 425.0;
	constexpr double BuildingSpacing = 260.0;
	const FCollisionShape Box = FCollisionShape::MakeBox(
		FVector(HalfExtent.X + BuildingSpacing, HalfExtent.Y + BuildingSpacing, HalfHeight));
	const FVector Center = Transform.GetLocation() + FVector(0, 0, HalfHeight + 20.0);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_BUILDING_PLACEMENT);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SkirmishPlacement), false);
	for (const AActor* Ignored : IgnoredActors)
	{
		if (IsValid(Ignored))
		{
			QueryParams.AddIgnoredActor(Ignored);
		}
	}
	return not World.OverlapAnyTestByObjectType(Center, Transform.GetRotation(), Objects, Box, QueryParams);
}

bool SkirmishSiteChecks::HasNavigableApron(UWorld& World, const FTransform& Transform, const FVector& LocalApron)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Navigation))
	{
		return false;
	}
	const FVector Apron = Transform.TransformPosition(LocalApron);
	FNavLocation Projected;
	return Navigation->ProjectPointToNavigation(Apron, Projected, FVector(275, 275, 400));
}

TOptional<SkirmishSiteChecks::FTrainingExitPose> SkirmishSiteChecks::FindTrainingExitPose(UClass* BuildingClass,
                                                                                         const double FallbackForwardCm)
{
	if (not IsValid(BuildingClass))
	{
		return {};
	}
	// Keyed by path, not by pointer: a class can be unloaded and another loaded at the same address.
	static TMap<FName, TOptional<FTrainingExitPose>> Cache;
	const FName Key(*BuildingClass->GetPathName());
	if (const TOptional<FTrainingExitPose>* Cached = Cache.Find(Key))
	{
		return *Cached;
	}
	TOptional<FTrainingExitPose> Pose;
	if (const UEnemyBuildingTrainerComponent* Trainer = FindTrainerTemplate(*BuildingClass))
	{
		FTrainingExitPose& Found = Pose.Emplace();
		Found.bVehicle = Trainer->TrainerKind != EEnemyBuildingTrainerKind::Infantry;
		const TOptional<FTransform> Local = FindScsComponentLocal(*BuildingClass, Trainer->ExitPointComponentName);
		Found.Transform = Local.IsSet() ? Local.GetValue() : FTransform(FVector(FallbackForwardCm, 0., 0.));
	}
	Cache.Add(Key, Pose);
	return Pose;
}

TOptional<SkirmishSiteChecks::FTrainingExitPose> SkirmishSiteChecks::FindBuiltTrainingExit(const AActor& Building)
{
	const UEnemyBuildingTrainerComponent* Trainer = Building.FindComponentByClass<UEnemyBuildingTrainerComponent>();
	if (not IsValid(Trainer))
	{
		return {};
	}
	FTrainingExitPose Pose;
	Pose.Transform = Trainer->GetExitTransform();
	Pose.bVehicle = Trainer->TrainerKind != EEnemyBuildingTrainerKind::Infantry;
	return Pose;
}

FTransform SkirmishSiteChecks::FExitLane::ToTransform(const double GroundZ) const
{
	return FTransform(FRotator(0., FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)), 0.), FVector(Centre, GroundZ));
}

SkirmishSiteChecks::FExitLane SkirmishSiteChecks::MakeExitLane(const FTransform& WorldExit, const bool bVehicle)
{
	FExitLane Lane;
	const double Length = bVehicle ? VehicleLaneLength : InfantryLaneLength;
	Lane.Forward = FVector2D(WorldExit.GetRotation().GetForwardVector()).GetSafeNormal();
	if (Lane.Forward.IsNearlyZero())
	{
		Lane.Forward = FVector2D(1., 0.);
	}
	Lane.HalfLength = Length * 0.5;
	Lane.HalfWidth = bVehicle ? VehicleLaneHalfWidth : InfantryLaneHalfWidth;
	Lane.Centre = FVector2D(WorldExit.GetLocation()) + Lane.Forward * (LaneStartOffset + Lane.HalfLength);
	return Lane;
}

bool SkirmishSiteChecks::DoesFootprintCoverLane(const FTransform& Site, const FVector2D& HalfExtent, const FExitLane& Lane,
                                                const double Margin)
{
	// Separating axis test of two boxes in the ground plane.
	const FVector2D SiteX = FVector2D(Site.GetRotation().GetForwardVector()).GetSafeNormal();
	const FVector2D SiteY(-SiteX.Y, SiteX.X);
	const FVector2D LaneY(-Lane.Forward.Y, Lane.Forward.X);
	const FVector2D Delta = Lane.Centre - FVector2D(Site.GetLocation());
	const FVector2D SiteHalf = HalfExtent + FVector2D(Margin, Margin);
	for (const FVector2D& Axis : {SiteX, SiteY, Lane.Forward, LaneY})
	{
		const double SiteRadius = SiteHalf.X * FMath::Abs(FVector2D::DotProduct(SiteX, Axis))
			+ SiteHalf.Y * FMath::Abs(FVector2D::DotProduct(SiteY, Axis));
		const double LaneRadius = Lane.HalfLength * FMath::Abs(FVector2D::DotProduct(Lane.Forward, Axis))
			+ Lane.HalfWidth * FMath::Abs(FVector2D::DotProduct(LaneY, Axis));
		if (FMath::Abs(FVector2D::DotProduct(Delta, Axis)) >= SiteRadius + LaneRadius)
		{
			return false;
		}
	}
	return true;
}

bool SkirmishSiteChecks::IsLaneClear(const UWorld& World, const FExitLane& Lane, const double GroundZ,
                                     const TArray<const AActor*>& IgnoredActors)
{
	const FTransform LaneTransform = Lane.ToTransform(GroundZ);
	const FCollisionShape Box = FCollisionShape::MakeBox(FVector(Lane.HalfLength, Lane.HalfWidth, LaneHalfHeight));
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_BUILDING_PLACEMENT);
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SkirmishExitLane), false);
	for (const AActor* Ignored : IgnoredActors)
	{
		if (IsValid(Ignored))
		{
			QueryParams.AddIgnoredActor(Ignored);
		}
	}
	// Lifted clear of the ground it lies on, so a slope under the lane does not count as an obstacle.
	constexpr double GroundLift = 80.;
	const FVector Centre = LaneTransform.GetLocation() + FVector(0., 0., LaneHalfHeight + GroundLift);
	return not World.OverlapAnyTestByObjectType(Centre, LaneTransform.GetRotation(), Objects, Box, QueryParams);
}

const ANavigationData* SkirmishSiteChecks::FindAttackNavData(UWorld& World)
{
	static const FName AttackAgent(TEXT("MediumTank"));
	for (TActorIterator<ARecastNavMesh> NavMesh(&World); NavMesh; ++NavMesh)
	{
		if (NavMesh->GetConfig().Name == AttackAgent)
		{
			return *NavMesh;
		}
	}
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	return IsValid(Navigation) ? Navigation->GetDefaultNavDataInstance() : nullptr;
}

TArray<FVector> SkirmishSiteChecks::FindStagedPath(UWorld& World, const ANavigationData* NavData, const FVector& From,
                                                   const FVector& To, bool& bOutPartial)
{
	constexpr int32 MaxStages = 8;
	constexpr double MinStageProgress = 500.;
	TArray<FVector> Points;
	bOutPartial = true;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Navigation) || not IsValid(NavData))
	{
		return Points;
	}
	// Both ends usually stand in a building's navmesh hole (an HQ, an outpost bunker): search from the nearest navmesh.
	const FVector EndSearchExtent(3000., 3000., 1500.);
	FNavLocation ProjectedFrom;
	FNavLocation ProjectedTo;
	if (not Navigation->ProjectPointToNavigation(From, ProjectedFrom, EndSearchExtent, NavData)
		|| not Navigation->ProjectPointToNavigation(To, ProjectedTo, EndSearchExtent, NavData))
	{
		return Points;
	}
	FVector Start = ProjectedFrom.Location;
	const FVector Goal = ProjectedTo.Location;
	for (int32 Stage = 0; Stage < MaxStages; ++Stage)
	{
		const FPathFindingResult Result = Navigation->FindPathSync(
			FPathFindingQuery(nullptr, *NavData, Start, Goal, NavData->GetDefaultQueryFilter()));
		if (not Result.IsSuccessful() || not Result.Path.IsValid() || Result.Path->GetPathPoints().Num() < 2)
		{
			break;
		}
		for (const FNavPathPoint& Point : Result.Path->GetPathPoints())
		{
			if (Points.IsEmpty() || FVector::DistSquared(Points.Last(), Point.Location) > 1.)
			{
				Points.Add(Point.Location);
			}
		}
		if (not Result.IsPartial())
		{
			bOutPartial = false;
			break;
		}
		// A partial search that got no nearer is a dead end, not a budget cut.
		if (FVector::Dist2D(Start, Goal) - FVector::Dist2D(Points.Last(), Goal) < MinStageProgress)
		{
			break;
		}
		Start = Points.Last();
	}
	return Points;
}

bool SkirmishSiteChecks::GetIsRoutePlanningEnabled()
{
	static const bool bEnabled = not FParse::Param(FCommandLine::Get(), TEXT("SkirmishRoutePlanningOff"));
	return bEnabled;
}
