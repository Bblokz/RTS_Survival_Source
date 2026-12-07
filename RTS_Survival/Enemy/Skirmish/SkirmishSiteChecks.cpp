#include "SkirmishSiteChecks.h"

#include "Engine/World.h"
#include "NavigationSystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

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

bool SkirmishSiteChecks::HasNavigableApron(UWorld& World, const FTransform& Transform, const FVector2D& HalfExtent)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Navigation))
	{
		return false;
	}
	const FVector Apron = Transform.TransformPosition(FVector(0, HalfExtent.Y + 400.0, 0));
	FNavLocation Projected;
	return Navigation->ProjectPointToNavigation(Apron, Projected, FVector(275, 275, 400));
}
