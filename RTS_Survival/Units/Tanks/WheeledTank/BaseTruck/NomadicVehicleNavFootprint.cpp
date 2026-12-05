// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "NomadicVehicleNavFootprint.h"

#include "Components/StaticMeshComponent.h"
#include "NomadicVehicle.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"

namespace NomadicVehicleNavFootprintPrivate
{
	// The heavy vehicle navmesh grows both sides by 200 cm; this leaves it a 140 cm wide corridor.
	constexpr float LaneHalfWidth = 270.f;
	// A trained hull spawns centred on the socket: the blocked part behind it, grown by 200 cm, must stay off it.
	constexpr float LaneStartBehindPoint = 300.f;
	// The lane runs on past its end so the rally point never sits on a grown edge.
	constexpr float LaneEndPastPoint = 300.f;
	// Spawn and rally point closer than this give no direction; the lane then takes the nearest side.
	constexpr float MinTrainingLaneLength = 100.f;
	// A lane to the nearest side runs at least this far, so a point at or past that side still gets a direction.
	constexpr float MinSideLaneLength = 100.f;
	// An unload bay stays open ground from behind the grab point (the docked hull's rear, and room for the heavy
	// navmesh's 200 cm) to past the approach point where the harvester lines up.
	constexpr float BayLaneBehindPick = 300.f;
	// The docked hull's centre sits up to ~300 cm ahead of its hopper; the approach is measured from that centre.
	constexpr float BayLaneBeyondApproach = 600.f;
	// Wide enough that a medium harvester's navmesh keeps a 340 cm corridor while it reverses in.
	constexpr float BayLaneHalfWidth = 330.f;

	FRTSNavKeepClearLane MakeLane(const FVector& From, const FVector& To)
	{
		const FVector2D From2D(From);
		const FVector2D To2D(To);
		const FVector2D Direction = (To2D - From2D).GetSafeNormal();
		FRTSNavKeepClearLane Lane;
		Lane.Start = From2D - Direction * LaneStartBehindPoint;
		Lane.End = To2D + Direction * LaneEndPastPoint;
		Lane.HalfWidth = LaneHalfWidth;
		return Lane;
	}

	bool GetIsInsideMeshBounds2D(const UStaticMeshComponent& BuildingMesh, const FVector& Point)
	{
		const FBox LocalBox = BuildingMesh.CalcLocalBounds().GetBox();
		if (not LocalBox.IsValid)
		{
			return false;
		}
		const FVector LocalPoint = BuildingMesh.GetComponentTransform().InverseTransformPosition(Point);
		return LocalPoint.X > LocalBox.Min.X && LocalPoint.X < LocalBox.Max.X
			&& LocalPoint.Y > LocalBox.Min.Y && LocalPoint.Y < LocalBox.Max.Y;
	}

	void AddTrainingLane(ANomadicVehicle& Nomadic, TArray<FRTSNavKeepClearLane>& OutLanes)
	{
		const UTrainerComponent* Trainer = Nomadic.GetTrainerComponent();
		if (not IsValid(Trainer))
		{
			return;
		}
		const FTrainerSettings Settings = Trainer->GetTrainerSettings();
		const UMeshComponent* TrainingMesh = Settings.TrainingMesh;
		if (not IsValid(TrainingMesh) || not TrainingMesh->DoesSocketExist(Settings.SpawnSocketName))
		{
			return;
		}
		const FVector SpawnLocation = TrainingMesh->GetSocketLocation(Settings.SpawnSocketName);
		const bool bHasWayPoint = TrainingMesh->DoesSocketExist(Settings.DefaultWayPointSocketName);
		const FVector WayPoint = bHasWayPoint
			                         ? TrainingMesh->GetSocketLocation(Settings.DefaultWayPointSocketName)
			                         : SpawnLocation;
		const UStaticMeshComponent* BuildingMesh = Nomadic.GetAttachToMeshComponent();
		if (FVector::Dist2D(SpawnLocation, WayPoint) >= MinTrainingLaneLength)
		{
			OutLanes.Add(MakeLane(SpawnLocation, WayPoint));
		}
		else if (IsValid(BuildingMesh))
		{
			OutLanes.Add(FNomadicVehicleNavFootprint::MakeLaneToNearestSide(*BuildingMesh, SpawnLocation));
			return;
		}
		// A rally point inside the building (a factory yard) would leave the trained unit in a closed pocket.
		if (IsValid(BuildingMesh) && GetIsInsideMeshBounds2D(*BuildingMesh, WayPoint))
		{
			OutLanes.Add(FNomadicVehicleNavFootprint::MakeLaneToNearestSide(*BuildingMesh, WayPoint));
		}
	}

	/** The drop-off point and the crane's overflow point are where harvesters unload. */
	void AddDropOffLanes(const ANomadicVehicle& Nomadic, TArray<FRTSNavKeepClearLane>& OutLanes)
	{
		const UResourceDropOff* DropOff = Nomadic.FindComponentByClass<UResourceDropOff>();
		const UStaticMeshComponent* BuildingMesh = Nomadic.GetAttachToMeshComponent();
		if (not IsValid(DropOff) || not IsValid(BuildingMesh))
		{
			return;
		}
		OutLanes.Add(FNomadicVehicleNavFootprint::MakeLaneToNearestSide(
			*BuildingMesh, DropOff->GetDropOffLocationNotThreadSafe()));

		// The crane spawns after the footprint is built: its class defaults give the overflow point.
		const TSubclassOf<AResourceUnloadStation> StationClass = Nomadic.GetUnloadStationClass();
		const AResourceUnloadStation* Station = StationClass
			                                        ? StationClass->GetDefaultObject<AResourceUnloadStation>()
			                                        : nullptr;
		FVector OverflowLocal;
		if (not IsValid(Station) || not Station->GetOverflowDropOffPointLocal(OverflowLocal))
		{
			return;
		}
		const FTransform StationTransform = FNomadicVehicleNavFootprint::GetUnloadStationTransform(*BuildingMesh);
		OutLanes.Add(FNomadicVehicleNavFootprint::MakeLaneToNearestSide(
			*BuildingMesh, StationTransform.TransformPosition(OverflowLocal)));
	}

	/** Every bay of the building's unload crane: from the docked hull out to past the approach. */
	void AddUnloadBayLanes(const ANomadicVehicle& Nomadic, TArray<FRTSNavKeepClearLane>& OutLanes)
	{
		const UStaticMeshComponent* BuildingMesh = Nomadic.GetAttachToMeshComponent();
		const TSubclassOf<AResourceUnloadStation> StationClass = Nomadic.GetUnloadStationClass();
		if (not IsValid(BuildingMesh) || not StationClass)
		{
			return;
		}
		const AResourceUnloadStation* Station = StationClass->GetDefaultObject<AResourceUnloadStation>();
		if (not IsValid(Station))
		{
			return;
		}
		const FTransform StationTransform = FNomadicVehicleNavFootprint::GetUnloadStationTransform(*BuildingMesh);
		for (const FUnloadBaySettings& Bay : Station->GetBaySettings())
		{
			const FVector PickWorld = StationTransform.TransformPosition(Bay.PickPoint);
			const FVector Ahead = StationTransform.TransformVectorNoScale(
				FRotator(0.f, Bay.DockYaw, 0.f).Vector()).GetSafeNormal2D();
			FRTSNavKeepClearLane Lane;
			Lane.Start = FVector2D(PickWorld - Ahead * BayLaneBehindPick);
			Lane.End = FVector2D(PickWorld + Ahead * (Bay.ApproachDistance + BayLaneBeyondApproach));
			Lane.HalfWidth = BayLaneHalfWidth;
			OutLanes.Add(Lane);
		}
	}
}

void FNomadicVehicleNavFootprint::SetFootprintEnabled(ANomadicVehicle& Nomadic, const bool bEnable)
{
	UStaticMeshComponent* BuildingMesh = Nomadic.GetAttachToMeshComponent();
	if (not IsValid(BuildingMesh))
	{
		return;
	}
	URTSVehicleNavFootprintComponent* Footprint = bEnable
		                                              ? URTSVehicleNavFootprintComponent::FindOrCreate(Nomadic)
		                                              : Nomadic.FindComponentByClass<
			                                              URTSVehicleNavFootprintComponent>();
	if (not IsValid(Footprint))
	{
		return;
	}
	if (not bEnable)
	{
		Footprint->SetFootprintEnabled(false);
		return;
	}
	Footprint->SetSourceComponents({BuildingMesh});
	Footprint->SetKeepClearLanes(BuildKeepClearLanes(Nomadic));
	Footprint->SetFootprintEnabled(true);
}

TArray<FRTSNavKeepClearLane> FNomadicVehicleNavFootprint::BuildKeepClearLanes(ANomadicVehicle& Nomadic)
{
	using namespace NomadicVehicleNavFootprintPrivate;
	TArray<FRTSNavKeepClearLane> Lanes;
	AddTrainingLane(Nomadic, Lanes);
	AddDropOffLanes(Nomadic, Lanes);
	AddUnloadBayLanes(Nomadic, Lanes);
	return Lanes;
}

FTransform FNomadicVehicleNavFootprint::GetUnloadStationTransform(const UStaticMeshComponent& BuildingMesh)
{
	// ANomadicVehicle::CreateUnloadStation snaps the station to the mesh without its scale.
	const FTransform& MeshTransform = BuildingMesh.GetComponentTransform();
	return FTransform(MeshTransform.GetRotation(), MeshTransform.GetLocation());
}

FRTSNavKeepClearLane FNomadicVehicleNavFootprint::MakeLaneToNearestSide(
	const UStaticMeshComponent& BuildingMesh,
	const FVector& Point)
{
	using namespace NomadicVehicleNavFootprintPrivate;
	const FBox LocalBox = BuildingMesh.CalcLocalBounds().GetBox();
	if (not LocalBox.IsValid)
	{
		return FRTSNavKeepClearLane();
	}
	const FTransform& MeshTransform = BuildingMesh.GetComponentTransform();
	const FVector LocalPoint = MeshTransform.InverseTransformPosition(Point);
	const FVector Scale = MeshTransform.GetScale3D().GetAbs();
	// Distance (in world units) from the point to each side of the box, along the mesh's own axes.
	const float Distances[4] = {
		static_cast<float>((LocalBox.Max.X - LocalPoint.X) * Scale.X),
		static_cast<float>((LocalPoint.X - LocalBox.Min.X) * Scale.X),
		static_cast<float>((LocalBox.Max.Y - LocalPoint.Y) * Scale.Y),
		static_cast<float>((LocalPoint.Y - LocalBox.Min.Y) * Scale.Y),
	};
	const FVector LocalDirections[4] = {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector,
	                                    -FVector::RightVector};
	int32 NearestSide = 0;
	for (int32 SideIndex = 1; SideIndex < 4; ++SideIndex)
	{
		if (Distances[SideIndex] < Distances[NearestSide])
		{
			NearestSide = SideIndex;
		}
	}
	const FVector WorldDirection = MeshTransform.TransformVectorNoScale(LocalDirections[NearestSide]).GetSafeNormal2D();
	// A point outside the bounds (a drop-off in front of the nose) still lies in the footprint's padding: its lane
	// runs outwards from it.
	const FVector SidePoint = Point + WorldDirection * FMath::Max(MinSideLaneLength, Distances[NearestSide]);
	return MakeLane(Point, SidePoint);
}
