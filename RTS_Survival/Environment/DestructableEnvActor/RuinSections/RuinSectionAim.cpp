// Copyright (C) Bas Blokzijl - All rights reserved.
// Where a gun aims to bring a ruin down.

#include "RuinSectionComponent.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RuinFallSubsystem.h"
#include "RuinSectionSet.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinAim, Log, All);

namespace RuinSectionAimConstants
{
	constexpr int32 MaxAimPoints = 4;
	// Arcing guns (Panzer IV F1) let a shell burst where it was sent, up to 1.9 m beside the aim point. Aimed at the wall
	// itself, half of them burst in front of it. Straight shells meet the wall on their way to a place behind it.
	constexpr double BehindWall = 200.;
	// A shot along the wall needs a longer way to get as deep behind it; never more than twice as long.
	constexpr double SmallestCosine = 0.5;
	// They come down at about 33 degrees, so they meet the wall up to this much above the aim point.
	constexpr double ArcRise = 260.;
	constexpr double AboveHullFoot = 40.;
	// So long the points stay the same for everyone who asks.
	constexpr double KeepSeconds = 1.;

	/** @return The biggest solid part of a wall: the middle of the box around a corner or a broken wall is often air. */
	const FKConvexElem* FindBiggestHull(const FRuinSectionRow& Row)
	{
		const UBodySetup* const Body = IsValid(Row.Mesh) ? Row.Mesh->GetBodySetup() : nullptr;
		const FKConvexElem* Biggest = nullptr;
		for (int32 Index = 0; Body != nullptr && Index < Body->AggGeom.ConvexElems.Num(); ++Index)
		{
			const FKConvexElem& Hull = Body->AggGeom.ConvexElems[Index];
			const bool bBigger = Biggest == nullptr || Hull.ElemBox.GetVolume() > Biggest->ElemBox.GetVolume();
			Biggest = bBigger && not Hull.VertexData.IsEmpty() ? &Hull : Biggest;
		}
		return Biggest;
	}

	/** @return A place inside the wall, low enough that an arcing shell sent behind it does not pass over the wall. */
	FVector GetSolidPlace(const FRuinSectionRow& Row)
	{
		const FKConvexElem* const Hull = FindBiggestHull(Row);
		const FBox Box = Hull != nullptr ? Hull->ElemBox : Row.GetBounds();
		FVector Place = Box.GetCenter();
		if (Hull != nullptr)
		{
			// The middle of its corners lies inside a convex shape, wherever the box around it reaches.
			Place = FVector::ZeroVector;
			for (const FVector& Corner : Hull->VertexData)
			{
				Place += Corner / Hull->VertexData.Num();
			}
		}
		Place.Z = FMath::Min(Place.Z, FMath::Max(Box.Min.Z + AboveHullFoot, Row.GetBounds().Max.Z - ArcRise));
		return Place;
	}

	/** @brief Behind the wall for whoever shoots: the line from the gun to this place leads through the solid part. */
	FVector GetPlaceBehind(const FRuinSectionRow& Row, const FVector* const Shooter)
	{
		const FVector Solid = GetSolidPlace(Row);
		const FVector Outward = Row.Outward.GetSafeNormal2D();
		const FVector Flight = Shooter != nullptr ? (Solid - *Shooter).GetSafeNormal2D() : -Outward;
		if (Outward.IsNearlyZero())
		{
			return Solid + Flight * BehindWall;
		}
		return Solid + Flight * (BehindWall / FMath::Max(FMath::Abs(Flight | Outward), SmallestCosine));
	}

	/** @return The nearest turret with this target; the aim interface does not say who asks. */
	const ACPPTurretsMaster* FindShooter(const AActor& House, int32& OutTurrets)
	{
		OutTurrets = 0;
		const ACPPTurretsMaster* Best = nullptr;
		double BestDistance = TNumericLimits<double>::Max();
		for (TActorIterator<ACPPTurretsMaster> It(House.GetWorld()); It; ++It)
		{
			++OutTurrets;
			if (It->GetCurrentTargetActor() != &House)
			{
				continue;
			}
			const double Distance = FVector::DistSquared(It->GetActorLocation(), House.GetActorLocation());
			if (Distance < BestDistance)
			{
				Best = *It;
				BestDistance = Distance;
			}
		}
		return Best;
	}
}

void URuinSectionComponent::RefreshAim(const UWorld& World) const
{
	double Seconds = 0.;
	int32 Turrets = 0;
	{
		const FScopedDurationTimer Clock(Seconds);
		const ACPPTurretsMaster* const Turret = RuinSectionAimConstants::FindShooter(*M_Owner, Turrets);
		const FVector Gun = Turret != nullptr ? Turret->GetActorLocation() : FVector::ZeroVector;
		(void)GetAimPointsFrom(Turret != nullptr ? &Gun : nullptr, M_Aim.Points);
	}
	M_Aim.Until = World.GetTimeSeconds() + RuinSectionAimConstants::KeepSeconds;
	if (URuinFallSubsystem* const Subsystem = World.GetSubsystem<URuinFallSubsystem>())
	{
		Subsystem->GetCostSeconds() += Seconds;
	}
	UE_LOG(LogRuinAim, Verbose, TEXT("RTS_RUINFALL AIM house=%s turrets=%d microseconds=%.1f"), *GetNameSafe(M_Owner), Turrets, Seconds * 1.e6);
}

bool URuinSectionComponent::GetAimPoints(TArray<FVector>& OutLocalPoints) const
{
	const UWorld* const World = GetWorld();
	if (not bM_DoAimPointsFollow || World == nullptr || not IsValid(M_Owner) || not M_Model.GetHasStandingWall())
	{
		return false;
	}
	int32 Standing = 0;
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		Standing += M_Model.GetIsWallStanding(Section) ? 1 : 0;
	}
	if (Standing != M_Aim.Standing || World->GetTimeSeconds() > M_Aim.Until)
	{
		RefreshAim(*World);
		M_Aim.Standing = Standing;
	}
	OutLocalPoints = M_Aim.Points;
	return true;
}

bool URuinSectionComponent::GetAimPointsFrom(const FVector* const Shooter, TArray<FVector>& OutLocalPoints) const
{
	if (not GetIsUsable() || not M_Model.GetHasStandingWall() || not IsValid(M_Owner))
	{
		return false;
	}
	TArray<int32> Standing;
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (M_Model.GetIsWallStanding(Section))
		{
			Standing.Add(Section);
		}
	}
	Standing.StableSort([this](const int32 A, const int32 B) { return GetRow(A).WallArea > GetRow(B).WallArea; });
	OutLocalPoints.Reset();
	const FTransform House = GetHouseTransform();
	const FTransform ToOwner = House.GetRelativeTransform(M_Owner->GetActorTransform());
	const FVector LocalShooter = Shooter != nullptr ? House.InverseTransformPosition(*Shooter) : FVector::ZeroVector;
	for (int32 Index = 0; Index < RuinSectionAimConstants::MaxAimPoints; ++Index)
	{
		// All of them, over and over: a weapon fills missing points with its own, which lie in the middle of the house.
		const FRuinSectionRow& Row = GetRow(Standing[Index % Standing.Num()]);
		OutLocalPoints.Add(ToOwner.TransformPosition(RuinSectionAimConstants::GetPlaceBehind(Row, Shooter != nullptr ? &LocalShooter : nullptr)));
	}
	return true;
}
