// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairPath.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "ShieldRailRepairLayout.h"

namespace ShieldRailRepairPathPrivate
{
	// Between the last track of the loop and the tail of a waiting vehicle.
	constexpr double GapToTrack = 60.0;
	// Of the way in which the wheels carry the hull.
	constexpr double WheelShare = 0.8;
	constexpr double StandGap = 75.0;
	constexpr double StandFurthest = 400.0;

	bool GetIsHullPart(const UMeshComponent& Mesh)
	{
		return Mesh.IsRegistered() && Mesh.IsVisible() && not Mesh.bHiddenInGame
			&& (Mesh.IsA<UStaticMeshComponent>() || Mesh.IsA<USkeletalMeshComponent>());
	}
}

FShieldRailRepairHull FShieldRailRepairHull::Measure(const ATankMaster& Vehicle)
{
	FShieldRailRepairHull Hull;
	// The size of the parts in the vehicle's own axes, however it stands now.
	const FTransform ToVehicle = FTransform(Vehicle.GetActorRotation(), Vehicle.GetActorLocation()).Inverse();
	TInlineComponentArray<UMeshComponent*> Meshes(&Vehicle);
	for (const UMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && ShieldRailRepairPathPrivate::GetIsHullPart(*Mesh))
		{
			const FBox Part = Mesh->CalcBounds(Mesh->GetComponentTransform() * ToVehicle).GetBox();
			// A component without a mesh has no size.
			Hull.Box += Part.GetSize().IsNearlyZero() ? FBox(ForceInit) : Part;
		}
	}
	for (const ACPPTurretsMaster* Turret : Vehicle.GetTurrets())
	{
		if (IsValid(Turret) && Hull.GetIsValid())
		{
			const double Top = Turret->GetComponentsBoundingBox(true).TransformBy(ToVehicle).Max.Z;
			Hull.TurretHeight = FMath::Max(Hull.TurretHeight, Top - Hull.Box.Min.Z);
		}
	}
	return Hull;
}

bool FShieldRailRepairHull::GetFitsRings() const
{
	using namespace ShieldRailRepairLayout;
	return GetIsValid() && 2.0 * GetHalfLength() <= HullFront - HullBack && 2.0 * GetHalfWidth() <= WidestHull
		&& GetHeight() <= HighestHull;
}

double FShieldRailRepairHull::GetParkX() const
{
	using namespace ShieldRailRepairLayout;
	return FMath::Clamp(HullMiddle, HullBack + GetHalfLength(), HullFront - GetHalfLength());
}

double FShieldRailRepairHull::GetOutsideX() const
{
	return ShieldRailRepairLayout::TrackEnd + ShieldRailRepairPathPrivate::GapToTrack + GetHalfLength();
}

double FShieldRailRepairHull::GetStandY() const
{
	using namespace ShieldRailRepairLayout;
	using namespace ShieldRailRepairPathPrivate;
	// The roof, narrower than the hull, is what comes nearest to the stand.
	const double Roof = Deck + FMath::Max(GetHeight(), TurretHeight) - Axis;
	const double Nearest = 0.5 * GetHalfWidth() + FMath::Sin(FMath::DegreesToRadians(RollDegrees)) * Roof;
	return FMath::Clamp(Nearest + StandGap, StandNearest, StandFurthest);
}

void FShieldRailRepairPath::Build(const TFunctionRef<double(double)> GetGround)
{
	M_Ground.SetNum(GroundCount);
	for (int32 Index = 0; Index < GroundCount; ++Index)
	{
		M_Ground[Index] = GetGround(ShieldRailRepairLayout::PlateEdge + (Index + 1) * GroundStep);
	}
}

double FShieldRailRepairPath::GetHeight(const double X) const
{
	using namespace ShieldRailRepairLayout;
	if (X <= RampTop)
	{
		return Deck;
	}
	if (X <= RampFoot)
	{
		return Deck * (RampFoot - X) / (RampFoot - RampTop);
	}
	if (X <= PlateEdge || M_Ground.IsEmpty())
	{
		return 0.0;
	}
	// Entry 0 is one step outside; the edge itself is the plate.
	const double Place = (X - PlateEdge) / GroundStep - 1.0;
	if (Place < 0.0)
	{
		return M_Ground[0] * (Place + 1.0);
	}
	const int32 Before = FMath::Min(FMath::FloorToInt32(Place), M_Ground.Num() - 1);
	const int32 After = FMath::Min(Before + 1, M_Ground.Num() - 1);
	return FMath::Lerp(M_Ground[Before], M_Ground[After], FMath::Clamp(Place - Before, 0.0, 1.0));
}

FTransform FShieldRailRepairPath::GetVehiclePlace(
	const FShieldRailRepairHull& Hull, const double X, const double RollDegrees) const
{
	constexpr int32 WheelPairs = 7;
	const double Reach = Hull.GetHalfLength() * ShieldRailRepairPathPrivate::WheelShare;
	const double Back = GetHeight(X - Reach);
	const double Front = GetHeight(X + Reach);
	double Lift = 0.0;
	for (int32 Wheel = 0; Wheel < WheelPairs; ++Wheel)
	{
		const double Share = static_cast<double>(Wheel) / (WheelPairs - 1);
		Lift = FMath::Max(Lift, GetHeight(FMath::Lerp(X - Reach, X + Reach, Share)) - FMath::Lerp(Back, Front, Share));
	}
	const FQuat Pitch = FRotator(FMath::RadiansToDegrees(FMath::Atan2(Front - Back, 2.0 * Reach)), 0.0, 0.0).Quaternion();
	const FVector Wheels(Hull.Box.GetCenter().X, Hull.Box.GetCenter().Y, Hull.Box.Min.Z);
	const FVector Level = FVector(X, 0.0, 0.5 * (Back + Front) + Lift) - Pitch.RotateVector(Wheels);
	const FQuat Roll = FRotator(0.0, 0.0, RollDegrees).Quaternion();
	const FVector Middle(0.0, 0.0, ShieldRailRepairLayout::Axis);
	return FTransform(Roll * Pitch, Middle + Roll.RotateVector(Level - Middle));
}
