// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawWeighStation.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawWeighStationConstants
{
	constexpr float BarrierShut = 0.f;
	constexpr float BarrierOpen = 72.f;
	// An idle arm hangs, the arm of the next road stands out level.
	constexpr float ArmIdle = -62.f;
	constexpr float ArmShown = 0.f;
	constexpr float DegreesPerSecond = 65.f;
	constexpr float AngleTolerance = 0.1f;
}

AWarsawWeighStation::AWarsawWeighStation(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	// Only while an arm or the barrier moves.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	StationRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot"));
	SetRootComponent(StationRoot);
	BaseMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("BaseMesh"));
	HarvestMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("HarvestMesh"));
	CapturedMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("CapturedMesh"));
	BarrierMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("BarrierMesh"));
	SouthArmMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("SouthArmMesh"));
	RiverArmMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("RiverArmMesh"));
	SouthLampsMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("SouthLampsMesh"));
	RiverLampsMesh = FWarsawVaultProps::CreateMesh(*this, StationRoot, TEXT("RiverLampsMesh"));
	for (UStaticMeshComponent* const MovingPart : {BarrierMesh.Get(), SouthArmMesh.Get(), RiverArmMesh.Get()})
	{
		MovingPart->SetMobility(EComponentMobility::Movable);
	}
	FWarsawVaultProps::CreateNavBoxes(*this, StationRoot, NavBoxes);
}

void AWarsawWeighStation::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMeshes();
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	ShowMarks();
	ShowLamps();
	SnapToTargets();
}

void AWarsawWeighStation::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(false);
	ShowMarks();
	ShowLamps();
	SnapToTargets();
}

void AWarsawWeighStation::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EWarsawWeighState::Harvest) || State > static_cast<int32>(EWarsawWeighState::NextRiverRoad))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Weigh station %s has no state %d."), *GetName(), State));
		return;
	}
	const EWarsawWeighState NewState = static_cast<EWarsawWeighState>(State);
	if (NewState == M_State)
	{
		return;
	}
	M_State = NewState;
	ShowMarks();
	ShowLamps();
	if (bInstant || not HasActorBegunPlay())
	{
		SnapToTargets();
		return;
	}
	FWarsawVaultProps::PlayOnce(*this, SwitchEffect, SwitchAttenuation, SwitchConcurrency);
	bM_IsAtRest = false;
	SetActorTickEnabled(true);
}

void AWarsawWeighStation::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	constexpr float Speed = WarsawWeighStationConstants::DegreesPerSecond;
	M_BarrierAngle = FMath::FInterpConstantTo(M_BarrierAngle, GetBarrierTarget(), DeltaTime, Speed);
	M_SouthArmAngle = FMath::FInterpConstantTo(M_SouthArmAngle, GetSouthArmTarget(), DeltaTime, Speed);
	M_RiverArmAngle = FMath::FInterpConstantTo(M_RiverArmAngle, GetRiverArmTarget(), DeltaTime, Speed);
	PoseMovingParts();
	constexpr float Tolerance = WarsawWeighStationConstants::AngleTolerance;
	bM_IsAtRest = FMath::IsNearlyEqual(M_BarrierAngle, GetBarrierTarget(), Tolerance)
		&& FMath::IsNearlyEqual(M_SouthArmAngle, GetSouthArmTarget(), Tolerance)
		&& FMath::IsNearlyEqual(M_RiverArmAngle, GetRiverArmTarget(), Tolerance);
	if (bM_IsAtRest)
	{
		SetActorTickEnabled(false);
	}
}

void AWarsawWeighStation::ApplyMeshes()
{
	BaseMesh->SetStaticMesh(BaseAsset);
	HarvestMesh->SetStaticMesh(HarvestAsset);
	CapturedMesh->SetStaticMesh(CapturedAsset);
	BarrierMesh->SetStaticMesh(BarrierAsset);
	SouthArmMesh->SetStaticMesh(ArmAsset);
	RiverArmMesh->SetStaticMesh(ArmAsset);
	SouthLampsMesh->SetStaticMesh(SouthLampsAsset);
	RiverLampsMesh->SetStaticMesh(RiverLampsAsset);
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	FWarsawVaultProps::SetupBlockerCollision(BaseMesh);
}

void AWarsawWeighStation::ShowMarks()
{
	const bool bIsHarvest = M_State == EWarsawWeighState::Harvest;
	HarvestMesh->SetVisibility(bIsHarvest);
	CapturedMesh->SetVisibility(not bIsHarvest);
}

void AWarsawWeighStation::ShowLamps()
{
	SouthLampsMesh->SetVisibility(M_State == EWarsawWeighState::NextSouthRoad);
	RiverLampsMesh->SetVisibility(M_State == EWarsawWeighState::NextRiverRoad);
}

void AWarsawWeighStation::SnapToTargets()
{
	M_BarrierAngle = GetBarrierTarget();
	M_SouthArmAngle = GetSouthArmTarget();
	M_RiverArmAngle = GetRiverArmTarget();
	bM_IsAtRest = true;
	SetActorTickEnabled(false);
	PoseMovingParts();
}

void AWarsawWeighStation::PoseMovingParts()
{
	// The parts lie along local Y; a negative roll lifts that end.
	BarrierMesh->SetRelativeLocationAndRotation(BarrierHinge, FRotator(0.f, 0.f, -M_BarrierAngle));
	SouthArmMesh->SetRelativeLocationAndRotation(SouthArmPivot, FRotator(0.f, 0.f, -M_SouthArmAngle));
	RiverArmMesh->SetRelativeLocationAndRotation(RiverArmPivot, FRotator(0.f, 0.f, -M_RiverArmAngle));
}

float AWarsawWeighStation::GetBarrierTarget() const
{
	return M_State == EWarsawWeighState::Harvest ? WarsawWeighStationConstants::BarrierShut : WarsawWeighStationConstants::BarrierOpen;
}

float AWarsawWeighStation::GetSouthArmTarget() const
{
	return M_State == EWarsawWeighState::NextSouthRoad ? WarsawWeighStationConstants::ArmShown : WarsawWeighStationConstants::ArmIdle;
}

float AWarsawWeighStation::GetRiverArmTarget() const
{
	return M_State == EWarsawWeighState::NextRiverRoad ? WarsawWeighStationConstants::ArmShown : WarsawWeighStationConstants::ArmIdle;
}
