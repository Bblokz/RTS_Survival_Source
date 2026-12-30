// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_ChargeWorld.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "LandscapeProxy.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "PDAbility_ChargeNumbers.h"
#include "PDAbility_ChargeRoll.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace PDAbilityChargeWorldStatics
{
	// For a hull whose collision is not there yet.
	constexpr float UnknownHalfLengthCm = 300.f;
	constexpr float UnknownHalfWidthCm = 170.f;
	constexpr float UnknownHalfHeightCm = 120.f;
	constexpr float GroundSearchUpCm = 600.f;
	constexpr float GroundSearchDownCm = 900.f;
	const FVector NavExtent(40.f, 40.f, 250.f);
	// A parked vehicle cuts the navmesh a good way round its hull; it stands on ground one can drive on all the same.
	constexpr float NavCutMarginCm = 220.f;
	// Height above the ground at which walls are looked for; what is lower is driven and rolled over.
	constexpr float WallLookHeightCm = 150.f;
	constexpr float BoxAboveGroundCm = 60.f;
	constexpr float RushStepCm = 100.f;
	constexpr float LargestStepRiseCm = 100.f;
	constexpr float SoldierRoomCm = 60.f;
	// Vehicles further off than this cannot touch a place.
	constexpr float NearVehicleCm = 2500.f;

	struct FBoxSizes
	{
		FVector Center = FVector::ZeroVector;
		FVector Extent = FVector(UnknownHalfLengthCm, UnknownHalfWidthCm, UnknownHalfHeightCm);
	};

	FBoxSizes MeasureBox(const ATankMaster& Vehicle)
	{
		FBoxSizes Result;
		const USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
		if (not IsValid(Mesh))
		{
			return Result;
		}
		const FTransform ScaleOnly(FQuat::Identity, FVector::ZeroVector, Mesh->GetComponentScale());
		const FBox Box = RTSVehicleFootprint::GetChassisCollisionBox(Mesh, ScaleOnly);
		if (Box.IsValid)
		{
			Result.Center = Box.GetCenter();
			Result.Extent = Box.GetExtent();
		}
		return Result;
	}

	/** A nomadic truck that stands as a building is one. */
	bool GetIsBuilding(const ATankMaster& Vehicle)
	{
		const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(&Vehicle);
		return IsValid(Nomadic) && not Nomadic->GetIsInTruckMode();
	}

	/** Vehicles are asked about separately; a wall trace must not stop at them. */
	FCollisionQueryParams MakeObstacleParams(const UWorld& World)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDRamCharge), false);
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			if (GetIsBuilding(**It))
			{
				continue;
			}
			Params.AddIgnoredActor(*It);
			TArray<AActor*> Attached;
			It->GetAttachedActors(Attached, true, true);
			Params.AddIgnoredActors(Attached);
		}
		return Params;
	}

	/**
	 * Buildings have the object type of their owner's side, so every type is asked for and sorted out here: walls that
	 * can be broken, and whatever a hull would stop at. The ground itself and soldiers are not obstacles.
	 */
	bool GetIsObstacle(const UPrimitiveComponent* Component, const ECollisionChannel HullChannel)
	{
		if (not IsValid(Component))
		{
			return false;
		}
		const AActor* const Owner = Component->GetOwner();
		if (IsValid(Owner) && (Owner->IsA<ACharacter>() || Owner->IsA<ALandscapeProxy>()))
		{
			return false;
		}
		return Component->GetCollisionObjectType() == ECC_Destructible
			|| Component->GetCollisionResponseToChannel(HullChannel) == ECR_Block;
	}

	ECollisionChannel GetHullChannel(const ATankMaster& Vehicle)
	{
		const USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
		return IsValid(Mesh) ? Mesh->GetCollisionObjectType() : ECC_Vehicle;
	}

	bool GetIsWallBetween(const UWorld& World, const FVector& From, const FVector& To,
	                      const ECollisionChannel HullChannel, const FCollisionQueryParams& Params)
	{
		TArray<FHitResult> Hits;
		World.LineTraceMultiByObjectType(Hits, From, To,
		                                 FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), Params);
		return Hits.ContainsByPredicate([HullChannel](const FHitResult& Hit)
		{
			return GetIsObstacle(Hit.GetComponent(), HullChannel);
		});
	}

	/** Looks along the middle and both flanks of a hull that goes from one place to another. */
	bool GetIsWallInTheWay(const UWorld& World, const FVector& From, const FVector& To, const float HalfWidth,
	                       const ECollisionChannel HullChannel, const FCollisionQueryParams& Params)
	{
		const FVector Way = (To - From).GetSafeNormal2D();
		const FVector Side(-Way.Y * HalfWidth, Way.X * HalfWidth, 0.f);
		const FVector Up(0.f, 0.f, WallLookHeightCm);
		for (const float Flank : {0.f, 0.9f, -0.9f})
		{
			if (GetIsWallBetween(World, From + Side * Flank + Up, To + Side * Flank + Up, HullChannel, Params))
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsBoxBlocked(const UWorld& World, const FVector& Ground, const FQuat& Rotation, const FVector& Extent,
	                     const ECollisionChannel HullChannel, const FCollisionQueryParams& Params)
	{
		// Turned with the ground, so that a slope under it is not taken for an obstacle.
		const FVector Center = Ground + Rotation.GetUpVector() * (BoxAboveGroundCm + Extent.Z);
		TArray<FOverlapResult> Overlaps;
		World.OverlapMultiByObjectType(Overlaps, Center, Rotation,
		                               FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
		                               FCollisionShape::MakeBox(Extent), Params);
		return Overlaps.ContainsByPredicate([HullChannel](const FOverlapResult& Overlap)
		{
			return GetIsObstacle(Overlap.GetComponent(), HullChannel);
		});
	}

	/** The navmesh of the vehicle's own size; on the one of soldiers houses count as ground. */
	struct FVehicleNav
	{
		const UNavigationSystemV1* System = nullptr;
		const ANavigationData* Data = nullptr;
		// Ground under hulls that stand now.
		TArray<FPDRamRect> Stood;

		explicit FVehicleNav(const ATankMaster& Vehicle)
		{
			UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Vehicle.GetWorld());
			System = Navigation;
			Data = Navigation != nullptr
				       ? Navigation->GetNavDataForProps(Vehicle.GetNavAgentPropertiesRef(), Vehicle.GetActorLocation())
				       : nullptr;
		}

		bool GetIsDrivable(const FVector& Place) const
		{
			if (System == nullptr || Data == nullptr)
			{
				return false;
			}
			const FVector2D Flat(Place);
			if (Stood.ContainsByPredicate([&Flat](const FPDRamRect& Rect) { return Rect.GetContains(Flat); }))
			{
				return true;
			}
			FNavLocation OnMesh;
			return System->ProjectPointToNavigation(Place, OnMesh, NavExtent, Data);
		}

		/** @return Whether the middle and the corners of the hull are all on ground it can drive on. */
		bool GetIsDrivable(const FPDRamRect& Hull, const float Height) const
		{
			const FVector2D Ahead = Hull.Forward * Hull.HalfLength * 0.8f;
			const FVector2D Aside = FVector2D(-Hull.Forward.Y, Hull.Forward.X) * Hull.HalfWidth * 0.8f;
			for (const FVector2D& Point : {Hull.Center, Hull.Center + Ahead + Aside, Hull.Center + Ahead - Aside,
			                               Hull.Center - Ahead + Aside, Hull.Center - Ahead - Aside})
			{
				if (not GetIsDrivable(FVector(Point.X, Point.Y, Height)))
				{
					return false;
				}
			}
			return true;
		}
	};

	bool GetIsFreeOfVehicles(const UWorld& World, const FPDRamRect& Hull, const ATankMaster& Ignored,
	                         const float Height)
	{
		for (TActorIterator<ATankMaster> It(&World); It; ++It)
		{
			ATankMaster* const Other = *It;
			if (Other == &Ignored || not Other->IsUnitAlive() || not Other->GetIsOnGround()
				|| Other->GetAttachParentActor() != nullptr || not Other->GetActorEnableCollision())
			{
				continue;
			}
			const FVector Location = Other->GetActorLocation();
			if (FVector2D::DistSquared(FVector2D(Location), Hull.Center) > FMath::Square(NearVehicleCm)
				|| FMath::Abs(Location.Z - Height) > 2.f * PDAbilityChargeNumbers::LargestHeightDifferenceCm)
			{
				continue;
			}
			if (Hull.GetOverlaps(PDAbilityChargeWorld::GetTakenRect(*Other)))
			{
				return false;
			}
		}
		return true;
	}

	bool GetIsFreeOfSoldiers(const UWorld& World, const FPDRamRect& Hull, const float Height)
	{
		const FPDRamRect Room = Hull.Expanded(SoldierRoomCm);
		for (TActorIterator<ASquadUnit> It(&World); It; ++It)
		{
			const FVector Location = It->GetActorLocation();
			if (It->IsUnitAlive() && It->GetAttachParentActor() == nullptr && not It->IsHidden()
				&& FMath::Abs(Location.Z - Height) <= PDAbilityChargeNumbers::LargestHeightDifferenceCm
				&& Room.GetContains(FVector2D(Location)))
			{
				return false;
			}
		}
		return true;
	}
}

FPDRamRect PDAbilityChargeWorld::GetHullRectAt(const ATankMaster& Vehicle, const FTransform& At)
{
	using namespace PDAbilityChargeWorldStatics;
	const FRTSVehicleFootprint Footprint = RTSVehicleFootprint::BuildFromChassisMesh(Vehicle.GetTankMesh());
	FPDRamRect Result;
	Result.Forward = FVector2D(At.GetRotation().GetForwardVector()).GetSafeNormal();
	Result.Center = Footprint.GetWorldCenter(FVector2D(At.GetLocation()), Result.Forward);
	Result.HalfLength = Footprint.GetIsValid() ? Footprint.HalfLength : UnknownHalfLengthCm;
	Result.HalfWidth = Footprint.GetIsValid() ? Footprint.HalfWidth : UnknownHalfWidthCm;
	return Result;
}

FPDRamRect PDAbilityChargeWorld::GetTakenRect(const ATankMaster& Vehicle)
{
	const UPDAbility_ChargeRoll* const Roll = UPDAbility_ChargeRoll::FindOn(Vehicle);
	const FTransform At = Roll != nullptr ? PDAbilityChargeRules::GetRollTransform(Roll->GetPath(), 1.f)
		                      : Vehicle.GetActorTransform();
	return GetHullRectAt(Vehicle, At);
}

bool PDAbilityChargeWorld::TraceGround(const AActor& Asker, const FVector& Place, FVector& OutPoint,
                                       FVector& OutNormal)
{
	using namespace PDAbilityChargeWorldStatics;
	const UWorld* const World = Asker.GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	FHitResult Hit;
	const FCollisionQueryParams Params = MakeObstacleParams(*World);
	if (not World->LineTraceSingleByChannel(Hit, Place + FVector(0.f, 0.f, GroundSearchUpCm),
	                                        Place - FVector(0.f, 0.f, GroundSearchDownCm),
	                                        COLLISION_TRACE_LANDSCAPE, Params))
	{
		return false;
	}
	OutPoint = Hit.ImpactPoint;
	OutNormal = Hit.ImpactNormal;
	return true;
}

float PDAbilityChargeWorld::GetClearRushCm(ATankMaster& Ram, const FVector& Direction, const float WantedCm)
{
	using namespace PDAbilityChargeWorldStatics;
	const UWorld* const World = Ram.GetWorld();
	if (World == nullptr)
	{
		return 0.f;
	}
	FVehicleNav Nav(Ram);
	for (TActorIterator<ATankMaster> It(World); It; ++It)
	{
		if (GetIsBuilding(**It))
		{
			continue;
		}
		Nav.Stood.Add(GetHullRectAt(**It, It->GetActorTransform()).Expanded(NavCutMarginCm));
	}
	const FPDRamRect Hull = GetHullRectAt(Ram, Ram.GetActorTransform());
	const FCollisionQueryParams Params = MakeObstacleParams(*World);
	const ECollisionChannel HullChannel = GetHullChannel(Ram);
	const FVector Start = Ram.GetActorLocation();
	FVector LastGround;
	FVector Normal;
	if (not TraceGround(Ram, Start, LastGround, Normal))
	{
		return 0.f;
	}
	float Clear = 0.f;
	while (Clear < WantedCm)
	{
		const float Next = FMath::Min(Clear + RushStepCm, WantedCm);
		const FVector Place = Start + Direction * Next;
		FVector Ground;
		if (not TraceGround(Ram, FVector(Place.X, Place.Y, LastGround.Z), Ground, Normal)
			|| FMath::Abs(Ground.Z - LastGround.Z) > LargestStepRiseCm
			|| not Nav.GetIsDrivable(Ground))
		{
			break;
		}
		const FVector Nose = Direction * Hull.HalfLength;
		if (GetIsWallInTheWay(*World, LastGround + Nose, Ground + Nose, Hull.HalfWidth, HullChannel, Params))
		{
			break;
		}
		LastGround = Ground;
		Clear = Next;
	}
	return Clear;
}

bool PDAbilityChargeWorld::FindRollPath(ATankMaster& Victim, const ATankMaster& Ram, const FVector& RushDirection,
                                        const FPDRamRect& Way, FPDRamRollPath& OutPath)
{
	using namespace PDAbilityChargeWorldStatics;
	using namespace PDAbilityChargeNumbers;
	const UWorld* const World = Victim.GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	// A nomadic truck keeps another kind of subtype in the same place.
	const URTSComponent* const RTS = Victim.GetRTSComponent();
	const EPDRamWeight Weight = Victim.IsA<ANomadicVehicle>() || not IsValid(RTS)
		                            ? EPDRamWeight::Medium
		                            : PDAbilityChargeRules::GetWeight(RTS->GetSubtypeAsTankSubtype());

	const FBoxSizes Box = MeasureBox(Victim);
	const FTransform Start = Victim.GetActorTransform();
	const FVector StartCenter = Start.GetLocation() + Start.GetRotation().RotateVector(Box.Center);
	FVector StartGround;
	FVector Normal;
	if (not TraceGround(Victim, StartCenter, StartGround, Normal))
	{
		return false;
	}
	const FVector Facing = Start.GetRotation().GetForwardVector().GetSafeNormal2D();
	const FPDRamRect StartHull = GetHullRectAt(Victim, Start);
	const FPDRamRect RamHull = GetHullRectAt(Ram, Ram.GetActorTransform());
	const FCollisionQueryParams Params = MakeObstacleParams(*World);
	const ECollisionChannel HullChannel = GetHullChannel(Victim);
	FVehicleNav Nav(Victim);
	// Only its own cut: every other hull is kept clear of anyway.
	Nav.Stood.Add(StartHull.Expanded(NavCutMarginCm));
	Nav.Stood.Add(RamHull.Expanded(NavCutMarginCm));

	FVector LandingGround = StartGround;
	FQuat LandingRotation = FQuat::Identity;
	const auto IsGood = [&](const FVector2D& Place, const bool bMustClearPath)
	{
		FVector Ground;
		FVector GroundNormal;
		if (not TraceGround(Victim, FVector(Place.X, Place.Y, StartGround.Z), Ground, GroundNormal)
			|| FMath::Abs(Ground.Z - StartGround.Z) > LargestHeightDifferenceCm
			|| GroundNormal.Z < SteepestLandingNormalZ)
		{
			return false;
		}
		// The footprint's middle need not be the middle of the collision box; they are close enough to share a place.
		FPDRamRect Hull = StartHull;
		Hull.Center = Place;
		const FPDRamRect Room = Hull.Expanded(LandingMarginCm);
		if (Room.GetOverlaps(RamHull) || (bMustClearPath && Room.GetOverlaps(Way))
			|| not GetIsFreeOfVehicles(*World, Room, Victim, Ground.Z)
			|| not GetIsFreeOfSoldiers(*World, Hull, Ground.Z)
			|| not Nav.GetIsDrivable(Hull, Ground.Z)
			|| GetIsWallInTheWay(*World, StartGround, Ground, StartHull.HalfWidth, HullChannel, Params))
		{
			return false;
		}
		const FQuat Rotation = FRotationMatrix::MakeFromZX(GroundNormal, Facing).ToQuat();
		if (GetIsBoxBlocked(*World, Ground, Rotation, Box.Extent, HullChannel, Params))
		{
			return false;
		}
		LandingGround = Ground;
		LandingRotation = Rotation;
		return true;
	};

	const FVector2D FlatStart(StartCenter);
	const FVector2D FlatRush(RushDirection);
	const float Side = PDAbilityChargeRules::GetSideSign(FVector2D(Ram.GetActorLocation()), FlatRush, FlatStart);
	const TOptional<FVector2D> Place = PDAbilityChargeRules::ChooseLanding(FlatStart, FlatRush, Side, Weight, IsGood);
	if (not Place.IsSet())
	{
		return false;
	}
	OutPath.StartCenter = StartCenter;
	OutPath.EndCenter = FVector(Place->X, Place->Y, LandingGround.Z + (StartCenter.Z - StartGround.Z));
	OutPath.StartRotation = Start.GetRotation();
	OutPath.EndRotation = LandingRotation;
	OutPath.RollAxis = Facing;
	OutPath.RollSign = PDAbilityChargeRules::GetRollSign(Facing, Place.GetValue() - FlatStart);
	OutPath.LocalCenter = Box.Center;
	OutPath.Scale = Start.GetScale3D();
	OutPath.HalfWidth = Box.Extent.Y;
	OutPath.HalfHeight = Box.Extent.Z;
	OutPath.HopCm = RollHopCm;
	return true;
}
