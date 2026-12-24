#include "FNomadicPreviewAttachments.h"

#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace NomadicPreviewMarkerAreas
{
	// A docked harvester's hull runs along the dock yaw from behind its hopper (on the bay's pick point; the bucket
	// elevator docks the rear bumper there) to ~600 cm ahead of it (see NomadicVehicleNavFootprint's bay lanes).
	// Measured in -VehicleBaseNavValidate: a docked Panzer I's rear is ~175 cm behind the pick point at HQ and refinery.
	constexpr float BayBehindPickPoint = 260.f;
	constexpr float BayAheadOfPickPoint = 620.f;
	// A medium harvester hull is ~300 cm wide; a little margin keeps the outline off the tracks.
	constexpr float BayWidth = 380.f;
	// Without a crane the harvester drives onto the drop-off socket and stops within a few metres of it.
	constexpr float SocketAreaSize = 600.f;
	// Spawn and rally point closer than this give no direction; the exit then takes the nearest side of the mesh.
	constexpr float MinExitDirectionLength = 100.f;
	// Open ground between the mesh bounds and the arrow tail when the spawn socket is inside the building.
	constexpr float ExitArrowGapPastBounds = 60.f;
}

namespace NomadicPreviewMarkerExit
{
	/** @return The outward normal of the side of the box closest to the point (2D). */
	FVector2D GetNearestSideNormal(const FBox2D& Box, const FVector2D& Point)
	{
		const float ToMinX = FMath::Abs(Point.X - Box.Min.X);
		const float ToMaxX = FMath::Abs(Box.Max.X - Point.X);
		const float ToMinY = FMath::Abs(Point.Y - Box.Min.Y);
		const float ToMaxY = FMath::Abs(Box.Max.Y - Point.Y);
		const float Nearest = FMath::Min(FMath::Min(ToMinX, ToMaxX), FMath::Min(ToMinY, ToMaxY));
		if (Nearest == ToMaxX)
		{
			return FVector2D(1.f, 0.f);
		}
		if (Nearest == ToMinX)
		{
			return FVector2D(-1.f, 0.f);
		}
		return Nearest == ToMaxY ? FVector2D(0.f, 1.f) : FVector2D(0.f, -1.f);
	}

	/** @return How far along the (unit) direction a ray from a point inside the box leaves it. */
	float GetDistanceToLeaveBox(const FBox2D& Box, const FVector2D& Start, const FVector2D& Direction)
	{
		float Distance = TNumericLimits<float>::Max();
		if (not FMath::IsNearlyZero(Direction.X))
		{
			const float SideX = Direction.X > 0.f ? Box.Max.X : Box.Min.X;
			Distance = FMath::Min(Distance, (SideX - Start.X) / Direction.X);
		}
		if (not FMath::IsNearlyZero(Direction.Y))
		{
			const float SideY = Direction.Y > 0.f ? Box.Max.Y : Box.Min.Y;
			Distance = FMath::Min(Distance, (SideY - Start.Y) / Direction.Y);
		}
		return FMath::Max(0.f, Distance);
	}
}

void FNomadicPreviewAttachments::AddBuildingMarkers(const ANomadicVehicle& Nomadic,
                                                    FNomadicPreviewAttachments& OutAttachments)
{
	OutAttachments.DropOffAreas.Reset();
	OutAttachments.TrainingExit = FNomadicPreviewTrainingExit();
	const UStaticMesh* BuildingMesh = Nomadic.GetBuildingStaticMesh();
	if (not IsValid(BuildingMesh))
	{
		return;
	}
	AddDropOffAreas(Nomadic, *BuildingMesh, OutAttachments);
	SetTrainingExit(Nomadic, *BuildingMesh, OutAttachments);
	ShiftByBuildingMeshOffset(Nomadic, OutAttachments);
}

void FNomadicPreviewAttachments::ShiftByBuildingMeshOffset(const ANomadicVehicle& Nomadic,
                                                           FNomadicPreviewAttachments& OutAttachments)
{
	// The preview pivot becomes the truck's root on deploy and the building mesh keeps its offset from that root
	// (88, -31 cm on the HQ trucks); its yaw is set to the preview's, so only the offset moves the markers.
	const UStaticMeshComponent* BuildingMeshComponent = Nomadic.GetAttachToMeshComponent();
	if (not IsValid(BuildingMeshComponent))
	{
		return;
	}
	const FTransform RootTransform(FRotator(0.f, Nomadic.GetActorRotation().Yaw, 0.f), Nomadic.GetActorLocation());
	const FVector2D MeshOffset(RootTransform.InverseTransformPositionNoScale(
		BuildingMeshComponent->GetComponentLocation()));
	for (FNomadicPreviewDropOffArea& Area : OutAttachments.DropOffAreas)
	{
		Area.Center += MeshOffset;
	}
	FNomadicPreviewTrainingExit& Exit = OutAttachments.TrainingExit;
	if (not Exit.bIsSet)
	{
		return;
	}
	Exit.SpawnPoint += MeshOffset;
	Exit.ArrowTail += MeshOffset;
}

FNomadicPreviewDropOffArea FNomadicPreviewAttachments::GetBayArea(const FUnloadBaySettings& Bay)
{
	using namespace NomadicPreviewMarkerAreas;
	const FVector2D Ahead(FRotator(0.f, Bay.DockYaw, 0.f).Vector());
	const float CenterAlong = (BayAheadOfPickPoint - BayBehindPickPoint) * 0.5f;
	FNomadicPreviewDropOffArea Area;
	Area.Center = FVector2D(Bay.PickPoint) + Ahead * CenterAlong;
	Area.Yaw = Bay.DockYaw;
	Area.Size = FVector2D(BayAheadOfPickPoint + BayBehindPickPoint, BayWidth);
	return Area;
}

void FNomadicPreviewAttachments::AddDropOffAreas(const ANomadicVehicle& Nomadic, const UStaticMesh& BuildingMesh,
                                                 FNomadicPreviewAttachments& OutAttachments)
{
	using namespace NomadicPreviewMarkerAreas;
	const UResourceDropOff* DropOff = Nomadic.GetResourceDropOff();
	if (not IsValid(DropOff))
	{
		return;
	}
	const TSubclassOf<AResourceUnloadStation> StationClass = Nomadic.GetUnloadStationClass();
	const AResourceUnloadStation* Station = StationClass ? StationClass->GetDefaultObject<AResourceUnloadStation>() : nullptr;
	if (IsValid(Station) && Station->GetBaySettings().Num() > 0)
	{
		// The station is spawned on the building mesh without its scale: bays are building-mesh centimetres.
		for (const FUnloadBaySettings& Bay : Station->GetBaySettings())
		{
			OutAttachments.DropOffAreas.Add(GetBayArea(Bay));
		}
		return;
	}
	const UStaticMeshSocket* DropOffSocket = BuildingMesh.FindSocket(DropOff->GetDropOffSocketName());
	if (DropOffSocket == nullptr)
	{
		return;
	}
	FNomadicPreviewDropOffArea Area;
	Area.Center = FVector2D(DropOffSocket->RelativeLocation);
	Area.Yaw = DropOffSocket->RelativeRotation.Yaw;
	Area.Size = FVector2D(SocketAreaSize, SocketAreaSize);
	OutAttachments.DropOffAreas.Add(Area);
}

void FNomadicPreviewAttachments::SetTrainingExit(const ANomadicVehicle& Nomadic, const UStaticMesh& BuildingMesh,
                                                 FNomadicPreviewAttachments& OutAttachments)
{
	using namespace NomadicPreviewMarkerAreas;
	using namespace NomadicPreviewMarkerExit;
	const UTrainerComponent* Trainer = Nomadic.FindComponentByClass<UTrainerComponent>();
	if (not IsValid(Trainer))
	{
		return;
	}
	const FTrainerSettings Settings = Trainer->GetTrainerSettings();
	const UStaticMeshSocket* SpawnSocket = BuildingMesh.FindSocket(Settings.SpawnSocketName);
	if (SpawnSocket == nullptr)
	{
		return;
	}
	const FBox MeshBounds = BuildingMesh.GetBoundingBox();
	const FBox2D MeshBounds2D(FVector2D(MeshBounds.Min), FVector2D(MeshBounds.Max));
	const FVector2D SpawnPoint(SpawnSocket->RelativeLocation);
	const UStaticMeshSocket* WayPointSocket = BuildingMesh.FindSocket(Settings.DefaultWayPointSocketName);
	const FVector2D ToWayPoint = WayPointSocket != nullptr
		                             ? FVector2D(WayPointSocket->RelativeLocation) - SpawnPoint
		                             : FVector2D::ZeroVector;
	// Mirrors the trained units' keep-clear lane: towards the rally point, else out of the nearest side.
	const FVector2D Direction = ToWayPoint.Size() >= MinExitDirectionLength
		                            ? ToWayPoint.GetSafeNormal()
		                            : GetNearestSideNormal(MeshBounds2D, SpawnPoint);
	FNomadicPreviewTrainingExit& Exit = OutAttachments.TrainingExit;
	Exit.bIsSet = true;
	Exit.SpawnPoint = SpawnPoint;
	Exit.Direction = Direction;
	Exit.ArrowTail = MeshBounds2D.IsInside(SpawnPoint)
		                 ? SpawnPoint + Direction * (GetDistanceToLeaveBox(MeshBounds2D, SpawnPoint, Direction)
			                 + ExitArrowGapPastBounds)
		                 : SpawnPoint;
}
