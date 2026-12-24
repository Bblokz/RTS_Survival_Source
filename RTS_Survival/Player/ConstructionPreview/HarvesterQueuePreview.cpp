// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CPPConstructionPreview.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UObject/ConstructorHelpers.h"

void ACPPConstructionPreview::CreateQueueDots()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RallyMaterial(TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint/M_RallyPointLine.M_RallyPointLine"));
	M_QueueDots = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("HarvesterQueueDots"));
	M_QueueDots->SetupAttachment(PreviewMesh);
	M_QueueDots->SetAbsolute(true, true, true);
	M_QueueDots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_QueueDots->SetCanEverAffectNavigation(false);
	M_QueueDots->SetGenerateOverlapEvents(false);
	M_QueueDots->SetCastShadow(false);
	M_QueueDots->SetReceivesDecals(false);
	M_QueueDots->bSelectable = false;
	M_QueueDots->SetStaticMesh(Plane.Object);
	M_QueueDots->SetMaterial(0, RallyMaterial.Object);
}

bool ACPPConstructionPreview::GetIsValidQueueDots() const
{
	if (IsValid(M_QueueDots))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_QueueDots", "GetIsValidQueueDots", this);
	return false;
}

void ACPPConstructionPreview::HideHarvesterQueue()
{
	if (M_QueuePath.IsEmpty())
	{
		return;
	}
	M_QueueMarker.Hide();
	M_QueuePath.Reset();
	if (GetIsValidQueueDots())
	{
		M_QueueDots->ClearInstances();
	}
}

namespace HarvesterQueuePreview
{
int32 FindWaitingBay(const AResourceUnloadStation& Station, const FVector& FirstWaiter)
{
	// There is no reservation yet. Mirror TryReserveBay's nearest pick point for the head of the FIFO.
	int32 ClosestBay = 0;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Station.GetBaySettings().Num(); ++Index)
	{
		const double Distance = FVector::DistSquared2D(FirstWaiter, Station.GetBayPickWorldLocation(Index));
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			ClosestBay = Index;
		}
	}
	return ClosestBay;
}
}

void ACPPConstructionPreview::ShowHarvesterQueue(const AResourceUnloadStation& Station, const int32 ReservedBay,
                                                const FVector& HarvesterLocation)
{
	const bool bReserved = ReservedBay != INDEX_NONE;
	TArray<FVector> Path = bReserved ? TArray<FVector>{HarvesterLocation} : Station.GetWaitingHarvesterLocations();
	if (Path.IsEmpty() || Station.GetBaySettings().IsEmpty() || not EnsureIsValidPreviewMesh()
		|| not GetIsValidQueueDots() || not GetIsValidPlayerController()
		|| (bReserved && not Station.GetBaySettings().IsValidIndex(ReservedBay)))
	{
		HideHarvesterQueue();
		return;
	}

	const int32 BayIndex = bReserved ? ReservedBay : HarvesterQueuePreview::FindWaitingBay(Station, Path[0]);
	Path.Insert(Station.GetBayPickWorldLocation(BayIndex), 0);
	const bool bReservationChanged = bM_ShowingReservedBay != bReserved;
	if (bReservationChanged || M_QueuePath.IsEmpty() || M_QueuePath[0] != Path[0])
	{
		ShowQueueBay(Station, BayIndex);
	}
	const APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager.Get();
	if (IsValid(CameraManager))
	{
		M_QueueMarker.FaceLabelsToCamera(CameraManager->GetCameraRotation());
	}
	if (bReservationChanged || M_QueuePath != Path)
	{
		bM_ShowingReservedBay = bReserved;
		M_QueuePath = MoveTemp(Path);
		DrawQueuePath();
	}
}

void ACPPConstructionPreview::ShowQueueBay(const AResourceUnloadStation& Station, const int32 BayIndex)
{
	FNomadicPreviewAttachments Site;
	FNomadicPreviewDropOffArea Area = FNomadicPreviewAttachments::GetBayArea(Station.GetBaySettings()[BayIndex]);
	const float Yaw = Station.GetActorRotation().Yaw;
	Area.Center = FVector2D(Station.GetActorLocation()) + Area.Center.GetRotated(Yaw);
	Area.Yaw += Yaw;
	Site.DropOffAreas.Add(Area);
	M_QueueMarker.Show(*this, *PreviewMesh, Site);
	M_QueueMarker.AnchorToWorld({Station.GetActorLocation().Z});
	M_QueueMarker.FollowGround([this](const FVector2D& Location, const float Height, FVector& Ground)
	{
		return TraceFieldDefenseGroundSample(Location, Height, Ground);
	});
}

void ACPPConstructionPreview::DrawQueuePath()
{
	M_QueueDots->ClearInstances();
	UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(M_QueueDots->GetMaterial(0));
	if (not IsValid(Material))
	{
		Material = M_QueueDots->CreateDynamicMaterialInstance(0);
		if (not IsValid(Material))
		{
			RTSFunctionLibrary::ReportError("Missing rally line material for the harvester queue.");
			return;
		}
		constexpr float OutlinePixels = 1.25f;
		Material->SetScalarParameterValue(TEXT("OutlinePixels"), OutlinePixels);
	}
	Material->SetVectorParameterValue(TEXT("Color"), bM_ShowingReservedBay ? FLinearColor::Blue : FLinearColor::Red);
	TArray<FTransform> Instances;
	for (int32 Index = 1; Index < M_QueuePath.Num(); ++Index)
	{
		AppendQueueLink(M_QueuePath[Index], M_QueuePath[Index - 1], Instances);
	}
	M_QueueDots->AddInstances(Instances, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true, /*bUpdateNavigation=*/false);
}

FVector ACPPConstructionPreview::GetQueueGroundPoint(const FVector& Location) const
{
	constexpr float GroundClearance = 55.f;
	FVector Ground = Location;
	TraceFieldDefenseGroundSample(FVector2D(Location), Location.Z, Ground);
	return Ground + FVector::UpVector * GroundClearance;
}

void ACPPConstructionPreview::AppendQueueLink(const FVector& Start, const FVector& Target,
                                              TArray<FTransform>& Instances) const
{
	constexpr double PlaneSize = 100.0;
	constexpr double DotSize = 42.0;
	constexpr double Spacing = 95.0;
	constexpr double HullClearance = 260.0;
	constexpr double WingLength = 100.0;
	constexpr double WingWidth = 34.0;
	constexpr double WingAngle = 35.0;
	constexpr int32 MaxDots = 96;
	const double Length = FVector::Dist2D(Start, Target);
	if (Length < DotSize)
	{
		return;
	}
	const FVector Direction = (Target - Start).GetSafeNormal2D();
	const double Clearance = FMath::Min(HullClearance, Length * 0.3);
	const double Run = Length - Clearance * 2.0;
	const int32 Count = FMath::Clamp(FMath::CeilToInt32(Run / Spacing), 1, MaxDots);
	const FVector DotScale(DotSize / PlaneSize, DotSize / PlaneSize, 1.0);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Fraction = (Clearance + Run * Index / Count) / Length;
		const FVector Point = GetQueueGroundPoint(FMath::Lerp(Start, Target, Fraction));
		Instances.Emplace(Direction.Rotation(), Point, DotScale);
	}
	// A chevron keeps the order readable even when a later arrival parks in a vacated slot near the crane.
	const FVector TipLocation = FMath::Lerp(Start, Target, 1.0 - Clearance / Length);
	const FVector Tip = GetQueueGroundPoint(TipLocation);
	for (const double Angle : {-WingAngle, WingAngle})
	{
		const FVector Wing = Direction.RotateAngleAxis(Angle, FVector::UpVector) * FMath::Min(WingLength, Run);
		const FVector Tail = GetQueueGroundPoint(TipLocation - Wing);
		const FVector Along = Tip - Tail;
		Instances.Emplace(Along.Rotation(), (Tip + Tail) * 0.5, FVector(Along.Size() / PlaneSize, WingWidth / PlaneSize, 1.0));
	}
}
