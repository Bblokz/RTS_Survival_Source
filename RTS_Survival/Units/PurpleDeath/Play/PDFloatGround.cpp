// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFloatGround.h"

#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "PDFloatMotion.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace PDFloatGroundStatics
{
	// Between two looks along a straight line.
	constexpr float StepCm = 150.f;
	// A rise of this much a step is still a slope (34 degrees); more is a wall.
	constexpr float SteepestStepCm = 100.f;
	// How far below the last ground it still finds the next.
	constexpr float DropCm = 3000.f;
	// Longest shortcut across a bend of the vehicles' way; each point of it is looked at.
	constexpr float LongestShortcutCm = 3000.f;
	// Half the width of the Carrier with its pack, and about what it cuts of a bend.
	constexpr float WiderBendCm = 220.f;
	const FVector NavExtent(400.f, 400.f, 1500.f);

	FCollisionObjectQueryParams MakeSolidThings()
	{
		FCollisionObjectQueryParams Things;
		for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_Destructible, COLLISION_OBJ_PLAYER, COLLISION_OBJ_ENEMY})
		{
			Things.AddObjectTypesToQuery(Channel);
		}
		return Things;
	}

	/** @return Whether it stands there: triggers and effects are nothing, and units are no ground. */
	bool GetIsSolid(const UPrimitiveComponent& Thing)
	{
		if (Thing.GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block)
		{
			return false;
		}
		const ECollisionChannel Type = Thing.GetCollisionObjectType();
		const bool bIsOfUnit = Type == COLLISION_OBJ_PLAYER || Type == COLLISION_OBJ_ENEMY;
		// FRTS_CollisionSetup lets the big buildings block that channel, and no hull or soldier.
		return not bIsOfUnit || Thing.GetCollisionResponseToChannel(ECC_Destructible) == ECR_Block;
	}
}

void FPDFloatGround::Setup(const AActor& Owner, const float ClearanceCm, const float RadiusCm)
{
	M_Owner = &Owner;
	M_Clearance = ClearanceCm;
	M_Radius = RadiusCm;
}

bool FPDFloatGround::Look(const FVector& Place, const float Floor, float& OutTop) const
{
	using namespace PDFloatGroundStatics;
	OutTop = Floor;
	const AActor* const Owner = M_Owner.Get();
	const UWorld* const World = IsValid(Owner) ? Owner->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Above(Place.X, Place.Y, Floor + M_Clearance + M_Radius);
	const FVector Below(Place.X, Place.Y, Floor - DropCm);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PurpleDeathFloatGround), false, Owner);
	const FCollisionShape Ball = FCollisionShape::MakeSphere(M_Radius);
	// Everything on the way down, because units in it do not count.
	TArray<FHitResult> Hits;
	(void)World->SweepMultiByObjectType(Hits, Above, Below, FQuat::Identity, MakeSolidThings(), Ball, Params);
	float Top = -TNumericLimits<float>::Max();
	for (const FHitResult& Hit : Hits)
	{
		const UPrimitiveComponent* const Thing = Hit.GetComponent();
		if (Thing == nullptr || not GetIsSolid(*Thing))
		{
			continue;
		}
		if (Hit.bStartPenetrating)
		{
			return false;
		}
		Top = FMath::Max(Top, static_cast<float>(Hit.ImpactPoint.Z));
	}
	OutTop = Top > Floor - DropCm ? Top : Floor;
	return true;
}

bool FPDFloatGround::GetIsLineFree(const FVector& From, const FVector& To, const float LongestCm) const
{
	using namespace PDFloatGroundStatics;
	const float Length = FVector::Dist2D(From, To);
	if (Length > LongestCm)
	{
		return false;
	}
	const int32 NumSteps = FMath::Max(1, FMath::CeilToInt(Length / StepCm));
	FPDFloatFloor Floor(From.Z, SteepestStepCm);
	for (int32 Step = 1; Step <= NumSteps; ++Step)
	{
		float Top = 0.f;
		if (not Look(FMath::Lerp(From, To, static_cast<float>(Step) / NumSteps), Floor.GetHeight(), Top))
		{
			return false;
		}
		Floor.Step(Top);
	}
	return true;
}

TArray<FVector> FPDFloatGround::FindWay(const FVector& From, const FVector& To) const
{
	if (GetIsFree(From, To))
	{
		return {To};
	}
	const APawn* const Owner = Cast<APawn>(M_Owner.Get());
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(
		IsValid(Owner) ? Owner->GetWorld() : nullptr);
	if (not IsValid(Navigation))
	{
		return {};
	}
	const ANavigationData* const Paths = Navigation->GetNavDataForProps(Owner->GetNavAgentPropertiesRef(), From);
	FNavLocation Start;
	FNavLocation Goal;
	if (Paths == nullptr
		|| not Navigation->ProjectPointToNavigation(From, Start, PDFloatGroundStatics::NavExtent, Paths)
		|| not Navigation->ProjectPointToNavigation(To, Goal, PDFloatGroundStatics::NavExtent, Paths))
	{
		return {};
	}
	FPathFindingQuery Query(Owner, *Paths, Start.Location, Goal.Location);
	Query.SetAllowPartialPaths(true);
	const FPathFindingResult Found = Navigation->FindPathSync(Query);
	if (not Found.IsSuccessful() || not Found.Path.IsValid())
	{
		return {};
	}
	TArray<FVector> Way;
	for (const FNavPathPoint& Point : Found.Path->GetPathPoints())
	{
		Way.Add(Point.Location);
	}
	if (Way.Num() > 0 && GetIsFree(Way.Last(), To))
	{
		Way.Add(To);
	}
	TArray<FVector> Short = Straighten(From, Way);
	Widen(From, Short);
	return Short;
}

FVector FPDFloatGround::PushOut(const FVector& Before, const FVector& Bend, const FVector& After, const float DistanceCm)
{
	const FVector Outside = (Bend - Before).GetSafeNormal2D() - (After - Bend).GetSafeNormal2D();
	constexpr float StraightOn = 0.05f;
	return Outside.Size() < StraightOn ? Bend : Bend + Outside.GetSafeNormal() * DistanceCm;
}

void FPDFloatGround::Widen(const FVector& From, TArray<FVector>& Way) const
{
	using namespace PDFloatGroundStatics;
	for (int32 Index = 0; Index < Way.Num() - 1; ++Index)
	{
		const FVector& Before = Index == 0 ? From : Way[Index - 1];
		const FVector Wider = PushOut(Before, Way[Index], Way[Index + 1], WiderBendCm);
		if (GetIsFree(Before, Wider) && GetIsFree(Wider, Way[Index + 1]))
		{
			Way[Index] = Wider;
		}
	}
}

TArray<FVector> FPDFloatGround::Straighten(const FVector& From, const TArray<FVector>& Way) const
{
	TArray<FVector> Short;
	FVector Last = From;
	for (int32 Index = 0; Index < Way.Num(); ++Index)
	{
		const bool bIsEnd = Index == Way.Num() - 1;
		if (bIsEnd || not GetIsLineFree(Last, Way[Index + 1], PDFloatGroundStatics::LongestShortcutCm))
		{
			Short.Add(Way[Index]);
			Last = Way[Index];
		}
	}
	return Short;
}
