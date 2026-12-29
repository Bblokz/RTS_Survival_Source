// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertEvacuation.h"

#include "Components/BoxComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Environment/Velbert/Workshop/VelbertWorkshopParts.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertEvacuationConstants
{
	// In the order of EVelbertEvacuationState.
	const FName LookTags[] = {TEXT("UnderRepair"), TEXT("Ready"), TEXT("Gone")};
	// The front follows a point ahead and the back one behind, so a vehicle turns through a corner instead of snapping.
	constexpr float HalfWheelBase = 220.f;
	// Slowest share of the speed at the ends of a way; at zero it would never leave.
	constexpr float CreepShare = 0.12f;
	// Farther from the camera than any view of the game or its films reaches; there a drive only counts its way.
	constexpr double PoseDistance = 20000.;
}

AVelbertEvacuation::AVelbertEvacuation(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	YardRoot = CreateDefaultSubobject<USceneComponent>(TEXT("YardRoot"));
	SetRootComponent(YardRoot);
	FWarsawVaultProps::CreateNavBoxes(*this, YardRoot, NavBoxes);
}

void AVelbertEvacuation::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	constexpr bool bInstant = true;
	ShowState(bInstant);
	PlaceVehicles();
}

void AVelbertEvacuation::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(false);
	constexpr bool bInstant = true;
	ShowState(bInstant);
	PlaceVehicles();
}

void AVelbertEvacuation::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	M_Drives.RemoveAll([this, DeltaSeconds](FDrive& Drive)
	{
		return AdvanceDrive(Drive, DeltaSeconds);
	});
	if (M_Drives.IsEmpty())
	{
		SetActorTickEnabled(false);
	}
}

void AVelbertEvacuation::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertEvacuationState::UnderRepair) || State > static_cast<int32>(EVelbertEvacuationState::Gone))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Velbert evacuation %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertEvacuationState NewState = static_cast<EVelbertEvacuationState>(State);
	if (NewState == M_State)
	{
		return;
	}
	// Only the next step is a drive; back or over a step is a jump.
	const bool bIsNextStep = static_cast<int32>(NewState) == static_cast<int32>(M_State) + 1;
	// Needs the old state: a new order may stop a drive nobody watched, whose vehicle still shows an older pose.
	PlaceDrivingVehicles();
	M_State = NewState;
	ShowState(bInstant);
	M_Drives.Reset();
	if (bInstant || not bIsNextStep || not HasActorBegunPlay())
	{
		SetActorTickEnabled(false);
		PlaceVehicles();
	}
	else
	{
		StartDrives();
	}
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}

TArray<FTransform> AVelbertEvacuation::GetPoints(const FName PointTag) const
{
	return FVelbertWorkshopParts::GetPoints(*this, PointTag);
}

const TArray<FVector>& AVelbertEvacuation::GetWay(const FVelbertEvacuationVehicle& Vehicle) const
{
	return M_State == EVelbertEvacuationState::Gone ? Vehicle.WayOut : Vehicle.WayToColumn;
}

USceneComponent* AVelbertEvacuation::FindVehicle(const FVelbertEvacuationVehicle& Vehicle) const
{
	const TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->GetFName() == Vehicle.ComponentName)
		{
			return Mesh;
		}
	}
	RTSFunctionLibrary::ReportError(FString::Printf(TEXT("%s has no vehicle component %s."), *GetName(),
	                                                *Vehicle.ComponentName.ToString()));
	return nullptr;
}

void AVelbertEvacuation::ShowState(const bool bInstant) const
{
	FVelbertWorkshopParts::ShowLook(*this, VelbertEvacuationConstants::LookTags, static_cast<int32>(M_State), bInstant);
}

void AVelbertEvacuation::PlaceVehicles() const
{
	const bool bIsGone = M_State == EVelbertEvacuationState::Gone;
	for (const FVelbertEvacuationVehicle& Vehicle : Vehicles)
	{
		USceneComponent* const VehicleMesh = FindVehicle(Vehicle);
		if (not IsValid(VehicleMesh))
		{
			continue;
		}
		constexpr bool bWithChildren = true;
		VehicleMesh->SetVisibility(not bIsGone, bWithChildren);
		if (bIsGone)
		{
			continue;
		}
		const float Distance = M_State == EVelbertEvacuationState::Ready ? GetLength(Vehicle.WayToColumn) : 0.f;
		PlaceOnWay(*VehicleMesh, Vehicle.WayToColumn, Distance, Vehicle.MeshYaw);
	}
}

void AVelbertEvacuation::PlaceDrivingVehicles() const
{
	for (const FDrive& Drive : M_Drives)
	{
		USceneComponent* const VehicleMesh = Drive.VehicleMesh.Get();
		if (not IsValid(VehicleMesh))
		{
			continue;
		}
		const FVelbertEvacuationVehicle& Vehicle = Vehicles[Drive.VehicleIndex];
		PlaceOnWay(*VehicleMesh, GetWay(Vehicle), Drive.Distance, Vehicle.MeshYaw);
	}
}

void AVelbertEvacuation::StartDrives()
{
	const bool bIsExit = M_State == EVelbertEvacuationState::Gone;
	for (int32 VehicleIndex = 0; VehicleIndex < Vehicles.Num(); ++VehicleIndex)
	{
		const FVelbertEvacuationVehicle& Vehicle = Vehicles[VehicleIndex];
		USceneComponent* const VehicleMesh = FindVehicle(Vehicle);
		if (not IsValid(VehicleMesh))
		{
			continue;
		}
		FDrive Drive;
		Drive.VehicleMesh = VehicleMesh;
		Drive.VehicleIndex = VehicleIndex;
		Drive.SecondsToWait = bIsExit ? Vehicle.ExitDelay : Vehicle.ColumnDelay;
		Drive.Length = GetLength(GetWay(Vehicle));
		M_Drives.Add(Drive);
	}
	SetActorTickEnabled(true);
}

bool AVelbertEvacuation::AdvanceDrive(FDrive& Drive, const float DeltaSeconds) const
{
	const FVelbertEvacuationVehicle& Vehicle = Vehicles[Drive.VehicleIndex];
	USceneComponent* const VehicleMesh = Drive.VehicleMesh.Get();
	if (not IsValid(VehicleMesh))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("%s lost the vehicle component %s during its drive."), *GetName(),
		                                                *Vehicle.ComponentName.ToString()));
		return true;
	}
	if (Drive.SecondsToWait > 0.f)
	{
		Drive.SecondsToWait -= DeltaSeconds;
		if (Drive.SecondsToWait > 0.f)
		{
			return false;
		}
	}
	const bool bIsStarting = Drive.Distance <= 0.f;
	if (bIsStarting)
	{
		FWarsawPropEffect Start = Vehicle.EngineStart;
		Start.Offset += VehicleMesh->GetRelativeLocation();
		FWarsawVaultProps::PlayOnce(*this, Start, SoundAttenuation, SoundConcurrency);
	}
	const bool bLeavesTheMap = M_State == EVelbertEvacuationState::Gone;
	const float ToEnd = bLeavesTheMap ? EaseDistance : Drive.Length - Drive.Distance;
	const float Ease = FMath::Clamp(FMath::Min(Drive.Distance, ToEnd) / EaseDistance, VelbertEvacuationConstants::CreepShare, 1.f);
	Drive.Distance = FMath::Min(Drive.Distance + DriveSpeed * Ease * DeltaSeconds, Drive.Length);
	const TArray<FVector>& Way = GetWay(Vehicle);
	const bool bHasArrived = Drive.Distance >= Drive.Length;
	// The pose follows from the distance alone, so skipped frames leave nothing to catch up; the last one is never skipped.
	if (bHasArrived || GetIsNearCamera(GetPointAt(Way, Drive.Distance)))
	{
		PlaceOnWay(*VehicleMesh, Way, Drive.Distance, Vehicle.MeshYaw);
	}
	if (not bHasArrived)
	{
		return false;
	}
	if (bLeavesTheMap)
	{
		constexpr bool bShow = false;
		constexpr bool bWithChildren = true;
		VehicleMesh->SetVisibility(bShow, bWithChildren);
	}
	return true;
}

bool AVelbertEvacuation::GetIsNearCamera(const FVector& PlaceInYard) const
{
	const UWorld* const World = GetWorld();
	const APlayerController* const Player = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	if (not IsValid(Player) || not IsValid(Player->PlayerCameraManager))
	{
		return true;
	}
	const FVector Place = GetActorTransform().TransformPosition(PlaceInYard);
	return FVector::DistSquared(Player->PlayerCameraManager->GetCameraLocation(), Place)
		< FMath::Square(VelbertEvacuationConstants::PoseDistance);
}

void AVelbertEvacuation::PlaceOnWay(USceneComponent& VehicleMesh, const TArray<FVector>& Way, const float Distance,
                                    const float MeshYaw) const
{
	if (Way.Num() < 2)
	{
		return;
	}
	using VelbertEvacuationConstants::HalfWheelBase;
	const float Length = GetLength(Way);
	// Near an end both points slide inside, so a vehicle stands straight on the first and last piece of its way.
	const float Middle = FMath::Clamp(Distance, HalfWheelBase, FMath::Max(HalfWheelBase, Length - HalfWheelBase));
	const FVector Ahead = GetPointAt(Way, Middle + HalfWheelBase);
	const FVector Behind = GetPointAt(Way, Middle - HalfWheelBase);
	const FRotator Rotation = (Ahead - Behind).Rotation();
	const FQuat Turn = Rotation.Quaternion() * FRotator(0.f, MeshYaw, 0.f).Quaternion();
	VehicleMesh.SetRelativeLocationAndRotation(GetPointAt(Way, Distance), Turn);
}

float AVelbertEvacuation::GetLength(const TArray<FVector>& Way)
{
	float Length = 0.f;
	for (int32 PointIndex = 1; PointIndex < Way.Num(); ++PointIndex)
	{
		Length += FVector::Dist(Way[PointIndex - 1], Way[PointIndex]);
	}
	return Length;
}

FVector AVelbertEvacuation::GetPointAt(const TArray<FVector>& Way, const float Distance)
{
	if (Way.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	float Rest = FMath::Max(0.f, Distance);
	for (int32 PointIndex = 1; PointIndex < Way.Num(); ++PointIndex)
	{
		const float Piece = FVector::Dist(Way[PointIndex - 1], Way[PointIndex]);
		if (Rest <= Piece && Piece > 0.f)
		{
			return FMath::Lerp(Way[PointIndex - 1], Way[PointIndex], Rest / Piece);
		}
		Rest -= Piece;
	}
	return Way.Last();
}
