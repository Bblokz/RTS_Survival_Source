// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RefineryTwinCraneUnloadStation.h"

#include "Components/StaticMeshComponent.h"

namespace RefineryTwinCranePrivate
{
	// Bays side by side in front of the nose, 5.36 m apart (hopper points; the hull is 3.6 m wide over the tracks).
	const FVector KnuckleHopper(611.f, -255.f, 0.f);
	const FVector LuffHopper(611.f, 281.f, 0.f);
	// The knuckle drops on the bin socket (-176, 13); the luffing crane 1.14 m further back on the bed.
	const FVector LuffDropPoint(-290.f, 13.f, 0.f);
	// 3 m above the knuckle's tip: the lowest beak that clears it everywhere (2.5 m touches; build_twin_cranes.py).
	constexpr float LuffRailHeightOffset = 300.f;
	// The raised grab hoists about 3.5 times as far per trip as the knuckle's; this winch keeps the two bays' unloads
	// equally long (test: knuckle 17.4 s, luffing 17.6 s per full load; 27.7 s at 1x and 4 m, 15.4 s at 2.6x).
	constexpr float LuffHoistSpeedMultiplier = 1.9f;

	// Knuckle tip path after its hopper: polar round the slew pivot (deg, cm), folded in over the gap between the
	// bays, then the built rig's path from the open +Y side to the bed. Same as build_twin_cranes.py.
	constexpr int32 KnucklePathPointCount = 7;
	constexpr float KnucklePathAngles[KnucklePathPointCount] = {0.f, 30.f, 60.f, 90.f, 120.f, 150.f, 180.f};
	constexpr float KnucklePathReaches[KnucklePathPointCount] = {330.f, 290.f, 270.f, 255.f, 300.f, 365.f, 396.f};
	// Luffing beak path: from its bed drop to its hopper, slewing over the nose 3 m above the knuckle.
	constexpr int32 LuffPathSegments = 5;

	// Half of each bay's run: the idle knuckle waits folded up over the cab, the idle jib over the nose.
	constexpr float KnuckleParkOffset = 630.f;
	constexpr float LuffParkOffset = 530.f;

	FVector PolarPoint(const FVector& Centre, const float Degrees, const float Reach)
	{
		const float Radians = FMath::DegreesToRadians(Degrees);
		return FVector(Centre.X + Reach * FMath::Cos(Radians), Centre.Y + Reach * FMath::Sin(Radians), 0.f);
	}

	float PolarAngle(const FVector& Centre, const FVector& Point)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Point.Y - Centre.Y, Point.X - Centre.X));
	}
}

ARefineryTwinCraneUnloadStation::ARefineryTwinCraneUnloadStation()
{
	BuildTwinDefaults();
}

void ARefineryTwinCraneUnloadStation::BuildTwinDefaults()
{
	using namespace RefineryTwinCranePrivate;
	// One open rail: knuckle hopper -> knuckle bed drop -> luffing bed drop -> luffing hopper.
	RailControlPoints.Reset();
	RailControlPoints.Add(KnuckleHopper);
	for (int32 Index = 0; Index < KnucklePathPointCount; ++Index)
	{
		RailControlPoints.Add(PolarPoint(SlewPivot, KnucklePathAngles[Index], KnucklePathReaches[Index]));
	}
	const float LuffDropAngle = PolarAngle(LuffSlewAxis, LuffDropPoint);
	const float LuffHopperAngle = PolarAngle(LuffSlewAxis, LuffHopper);
	const float LuffDropReach = FVector::Dist2D(LuffSlewAxis, LuffDropPoint);
	const float LuffHopperReach = FVector::Dist2D(LuffSlewAxis, LuffHopper);
	for (int32 Index = 0; Index <= LuffPathSegments; ++Index)
	{
		const float Alpha = static_cast<float>(Index) / LuffPathSegments;
		RailControlPoints.Add(PolarPoint(LuffSlewAxis, FMath::Lerp(LuffDropAngle, LuffHopperAngle, Alpha),
		                                 FMath::Lerp(LuffDropReach, LuffHopperReach, Alpha)));
	}
	bRailIsClosedLoop = false;

	FUnloadBaySettings KnuckleBay;
	KnuckleBay.PickPoint = KnuckleHopper;
	KnuckleBay.DockYaw = 0.f;
	KnuckleBay.RunDirection = EUnloadTrolleyRunDirection::AlongRail;
	KnuckleBay.ParkOffset = KnuckleParkOffset;

	FUnloadBaySettings LuffBay;
	LuffBay.PickPoint = LuffHopper;
	LuffBay.DockYaw = 0.f;
	LuffBay.RunDirection = EUnloadTrolleyRunDirection::AgainstRail;
	LuffBay.ParkOffset = LuffParkOffset;
	LuffBay.bUseDropPoint = true;
	LuffBay.DropPoint = LuffDropPoint;
	LuffBay.RailHeightOffset = LuffRailHeightOffset;
	LuffBay.HoistSpeedMultiplier = LuffHoistSpeedMultiplier;
	BaySettings = {KnuckleBay, LuffBay};
}

void ARefineryTwinCraneUnloadStation::OnTrolleyCreated(FUnloadTrolley& Trolley)
{
	if (Trolley.BayIndex != LuffBayIndex)
	{
		Super::OnTrolleyCreated(Trolley);
		return;
	}
	// The pedestal stands in the station frame like the portal; the house slews on its ring.
	CreatePart(LuffPedestalMesh, StationRoot, TEXT("Luff_Pedestal"));
	UStaticMeshComponent* House = CreatePart(LuffHouseMesh, StationRoot, TEXT("Luff_House"));
	M_LuffRig.House = House;
	M_LuffRig.Boom = CreatePart(LuffBoomMesh, House, TEXT("Luff_Boom"));
	M_LuffRig.Jib = CreatePart(LuffJibMesh, House, TEXT("Luff_Jib"));
	M_LuffRig.Tie = CreatePart(LuffTieMesh, House, TEXT("Luff_Tie"));
}

void ARefineryTwinCraneUnloadStation::UpdateTrolleyVisuals(const FUnloadTrolley& Trolley) const
{
	if (Trolley.BayIndex != LuffBayIndex)
	{
		Super::UpdateTrolleyVisuals(Trolley);
		return;
	}
	// The plain trolley update: beak on the raised rail, rope, head and jaws below it.
	AResourceUnloadStation::UpdateTrolleyVisuals(Trolley);
	UStaticMeshComponent* Body = Trolley.Body.Get();
	if (not IsValid(Body))
	{
		return;
	}
	PoseLuffingCrane(Body->GetComponentLocation());
	// The rope pair hangs in the jib's plane, not along the path.
	if (const UStaticMeshComponent* House = M_LuffRig.House.Get())
	{
		Body->SetWorldRotation(FRotator(0.f, House->GetComponentRotation().Yaw, 0.f));
	}
}

void ARefineryTwinCraneUnloadStation::PoseLuffingCrane(const FVector& BeakWorld) const
{
	UStaticMeshComponent* House = M_LuffRig.House.Get();
	if (not IsValid(House))
	{
		return;
	}
	const FVector BeakLocal = GetActorTransform().InverseTransformPositionNoScale(BeakWorld);
	const FVector2D Offset(BeakLocal.X - LuffSlewAxis.X, BeakLocal.Y - LuffSlewAxis.Y);
	const float SlewYaw = FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X));
	House->SetRelativeLocationAndRotation(LuffSlewAxis, FRotator(0.f, SlewYaw, 0.f));

	// Two-link solve in the slew plane (X = reach from the axis, Y = height above the ring), elbow up: the boom
	// luffs and the jib keeps the beak on the level path.
	const FVector2D Beak(Offset.Size(), BeakLocal.Z - LuffSlewAxis.Z);
	const FVector2D ToBeak = Beak - LuffBoomPivot;
	const float MinReach = FMath::Abs(LuffBoomLength - LuffJibFrontLength) + 1.f;
	const float MaxReach = LuffBoomLength + LuffJibFrontLength - 1.f;
	const float Reach = FMath::Clamp(ToBeak.Size(), MinReach, MaxReach);
	const float CosInner = (LuffBoomLength * LuffBoomLength + Reach * Reach
		- LuffJibFrontLength * LuffJibFrontLength) / (2.f * LuffBoomLength * Reach);
	const float BoomRadians = FMath::Atan2(ToBeak.Y, ToBeak.X) + FMath::Acos(FMath::Clamp(CosInner, -1.f, 1.f));
	const FVector2D Elbow = LuffBoomPivot + LuffBoomLength * FVector2D(FMath::Cos(BoomRadians),
	                                                                   FMath::Sin(BoomRadians));
	const float JibRadians = FMath::Atan2(Beak.Y - Elbow.Y, Beak.X - Elbow.X);
	const FVector2D TieEye = Elbow - LuffJibRearLength * FVector2D(FMath::Cos(JibRadians), FMath::Sin(JibRadians));

	if (UStaticMeshComponent* Boom = M_LuffRig.Boom.Get())
	{
		Boom->SetRelativeLocationAndRotation(FVector(LuffBoomPivot.X, 0.f, LuffBoomPivot.Y),
		                                     FRotator(FMath::RadiansToDegrees(BoomRadians), 0.f, 0.f));
	}
	if (UStaticMeshComponent* Jib = M_LuffRig.Jib.Get())
	{
		Jib->SetRelativeLocationAndRotation(FVector(Elbow.X, 0.f, Elbow.Y),
		                                    FRotator(FMath::RadiansToDegrees(JibRadians), 0.f, 0.f));
	}
	if (UStaticMeshComponent* Tie = M_LuffRig.Tie.Get())
	{
		const FVector2D ApexToEye = TieEye - LuffTieApex;
		Tie->SetRelativeLocationAndRotation(
			FVector(LuffTieApex.X, 0.f, LuffTieApex.Y),
			FRotator(FMath::RadiansToDegrees(FMath::Atan2(ApexToEye.Y, ApexToEye.X)), 0.f, 0.f));
		Tie->SetRelativeScale3D(FVector(ApexToEye.Size() / LuffTieModelLength, 1.f, 1.f));
	}
}
