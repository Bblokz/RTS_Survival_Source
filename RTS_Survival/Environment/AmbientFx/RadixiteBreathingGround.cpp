// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RadixiteBreathingGround.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace RadixiteBreath
{
	constexpr float DustDuration = 4.4f;
	constexpr float TileDuration = 3.8f;
	constexpr float TileSpacing = 86.0f;
	constexpr float TileRestHeight = 1.4f;
	constexpr float TileStartTime = 0.35f;
	constexpr float TileStepDelay = 0.36f;
	constexpr float TileRaiseTime = 0.73f;
	constexpr float TileLandTime = 1.08f;
	const FName AmountParam(TEXT("Amount"));
	const FName ClockParam(TEXT("BreathTime"));

	float Ramp(const float From, const float To, const float Time)
	{
		return FMath::SmoothStep(From, To, Time);
	}

	bool IsAmbientFxEnabled()
	{
		const IConsoleVariable* Setting = IConsoleManager::Get().FindConsoleVariable(TEXT("rts.AmbientFx"));
		return not Setting || Setting->GetInt() > 0;
	}
}

ARadixiteBreathingGround::ARadixiteBreathingGround()
{
	using namespace RadixiteBreath;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	M_Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("GroundAnchor"));
	SetRootComponent(M_Anchor);
	M_Fissure = CreateVisual(TEXT("Fissure"), FVector(0, 0, 1.8), FVector(4.0, 1.5, 1.0));
	M_Vapor = CreateVisual(TEXT("Vapor"), FVector(0, 0, 9.0), FVector(4.1, 2.0, 1.0));
	M_Vapor->SetCastShadow(false);
	M_Fissure->SetCastShadow(false);
	M_Drain = CreateVisual(TEXT("Drain"), FVector(0, -49, 0), FVector::OneVector);

	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const float Center = (Index - (TileCount - 1) * 0.5f) * TileSpacing;
		const FName TileName(*FString::Printf(TEXT("PressureTile%d"), Index + 1));
		const FName SeamName(*FString::Printf(TEXT("PressureSeam%d"), Index + 1));
		M_Tiles.Add(CreateVisual(TileName, FVector(Center, 0, TileRestHeight), FVector::OneVector));
		UStaticMeshComponent* Seam = CreateVisual(SeamName, FVector(Center, 0, 0.9), FVector(0.94, 0.74, 1.0));
		Seam->SetCastShadow(false);
		M_Seams.Add(Seam);
	}
}

UStaticMeshComponent* ARadixiteBreathingGround::CreateVisual(
	const FName Name, const FVector& Position, const FVector& Scale)
{
	UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Mesh->SetupAttachment(M_Anchor);
	Mesh->SetRelativeLocation(Position);
	Mesh->SetRelativeScale3D(Scale);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	return Mesh;
}

void ARadixiteBreathingGround::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const bool bDust = M_Style == ERadixiteBreathStyle::DustSigh;
	M_Fissure->SetStaticMesh(bDust ? M_SurfaceCardMesh.Get() : nullptr);
	M_Fissure->SetMaterial(0, bDust ? M_SurfaceMaterial.Get() : nullptr);
	M_Vapor->SetStaticMesh(M_SurfaceCardMesh);
	M_Vapor->SetMaterial(0, M_VaporMaterial);
	M_Drain->SetStaticMesh(bDust ? nullptr : M_DrainMesh.Get());
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		M_Tiles[Index]->SetStaticMesh(bDust ? nullptr : M_TileMesh.Get());
		M_Seams[Index]->SetStaticMesh(bDust ? nullptr : M_SurfaceCardMesh.Get());
		M_Seams[Index]->SetMaterial(0, bDust ? nullptr : M_SurfaceMaterial.Get());
	}
}

void ARadixiteBreathingGround::BeginPlay()
{
	Super::BeginPlay();
	if (IsNetMode(NM_DedicatedServer) || not GetHasRequiredAssets())
	{
		return;
	}

	BeginPlay_CreateMaterialInstances();
	ScheduleBreath(M_FirstDelay);
}

bool ARadixiteBreathingGround::GetHasRequiredAssets() const
{
	const bool bCommonReady = M_SurfaceCardMesh && M_SurfaceMaterial && M_VaporMaterial;
	const bool bStyleReady = M_Style == ERadixiteBreathStyle::DustSigh || (M_TileMesh && M_DrainMesh);
	if (bCommonReady && bStyleReady)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("Breathing ground Blueprint assets"),
		TEXT("GetHasRequiredAssets"), this);
	return false;
}

void ARadixiteBreathingGround::BeginPlay_CreateMaterialInstances()
{
	M_VaporInstance = M_Vapor->CreateDynamicMaterialInstance(0);
	bM_Ready = M_VaporInstance != nullptr;
	if (M_Style == ERadixiteBreathStyle::DustSigh)
	{
		M_FissureInstance = M_Fissure->CreateDynamicMaterialInstance(0);
		bM_Ready = bM_Ready && M_FissureInstance != nullptr;
		return;
	}

	for (UStaticMeshComponent* Seam : M_Seams)
	{
		UMaterialInstanceDynamic* Instance = Seam->CreateDynamicMaterialInstance(0);
		M_SeamInstances.Add(Instance);
		bM_Ready = bM_Ready && Instance != nullptr;
	}
}

void ARadixiteBreathingGround::ScheduleBreath(const FVector2D& DelayRange)
{
	if (not bM_AutoPlay || not bM_Ready)
	{
		return;
	}

	const float Lower = FMath::Max(0.1, FMath::Min(DelayRange.X, DelayRange.Y));
	const float Upper = FMath::Max(Lower, static_cast<float>(FMath::Max(DelayRange.X, DelayRange.Y)));
	GetWorldTimerManager().SetTimer(M_IdleTimer, this, &ARadixiteBreathingGround::PlayBreath,
		FMath::FRandRange(Lower, Upper), false);
}

void ARadixiteBreathingGround::PlayBreath()
{
	if (not bM_Ready || IsActorTickEnabled())
	{
		return;
	}
	if (not RadixiteBreath::IsAmbientFxEnabled())
	{
		ScheduleBreath(M_IdleDelay);
		return;
	}

	GetWorldTimerManager().ClearTimer(M_IdleTimer);
	M_Elapsed = 0.0f;
	SetActorTickEnabled(true);
	if (M_BreathSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, M_BreathSound, GetActorLocation());
	}
}

void ARadixiteBreathingGround::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	M_Elapsed += DeltaSeconds;
	const bool bDust = M_Style == ERadixiteBreathStyle::DustSigh;
	const float Duration = bDust ? RadixiteBreath::DustDuration : RadixiteBreath::TileDuration;
	if (M_Elapsed >= Duration || not RadixiteBreath::IsAmbientFxEnabled())
	{
		FinishBreath();
		return;
	}

	if (bDust)
	{
		UpdateDust(M_Elapsed);
		return;
	}
	UpdateTiles(M_Elapsed);
}

void ARadixiteBreathingGround::UpdateDust(const float Time)
{
	using namespace RadixiteBreath;
	const float Glow = Ramp(0.10f, 0.83f, Time) * (1.0f - Ramp(1.45f, DustDuration, Time));
	const float Plume = Ramp(0.57f, 1.3f, Time) * (1.0f - Ramp(1.55f, 3.5f, Time));
	const float Travel = Ramp(0.58f, 3.5f, Time);
	M_FissureInstance->SetScalarParameterValue(AmountParam, Glow);
	M_Vapor->SetRelativeLocation(FVector(0, M_DustDriftDistance * Travel, 14.0f + 9.0f * Travel));
	M_VaporInstance->SetScalarParameterValue(AmountParam, Plume);
	M_VaporInstance->SetScalarParameterValue(ClockParam, Time);
}

void ARadixiteBreathingGround::UpdateTiles(const float Time)
{
	using namespace RadixiteBreath;
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const float LocalTime = Time - TileStartTime - Index * TileStepDelay;
		const float Lift = Ramp(0.0f, TileRaiseTime, LocalTime) * (1.0f - Ramp(TileRaiseTime, TileLandTime, LocalTime));
		const float Glow = Ramp(-0.15f, 0.37f, LocalTime) * (1.0f - Ramp(0.81f, 1.65f, LocalTime));
		UStaticMeshComponent* Tile = M_Tiles[Index];
		FVector Position = Tile->GetRelativeLocation();
		Position.Z = TileRestHeight + M_TileRise * Lift;
		Tile->SetRelativeLocationAndRotation(Position, FRotator(2.0f * Lift, 0.0f, 10.0f * Lift));
		M_SeamInstances[Index]->SetScalarParameterValue(AmountParam, Glow);
	}

	const float Plume = Ramp(0.48f, 1.26f, Time) * (1.0f - Ramp(1.9f, 3.15f, Time));
	const float Travel = Ramp(0.35f, 2.4f, Time);
	M_Vapor->SetRelativeLocation(FVector(FMath::Lerp(-115.0f, 97.0f, Travel), -19.0, 23.0));
	M_Vapor->SetRelativeScale3D(FVector(2.25, 1.05, 1.0));
	M_VaporInstance->SetScalarParameterValue(AmountParam, Plume * 0.82f);
	M_VaporInstance->SetScalarParameterValue(ClockParam, Time);
}

void ARadixiteBreathingGround::FinishBreath()
{
	if (M_Style == ERadixiteBreathStyle::DustSigh)
	{
		UpdateDust(RadixiteBreath::DustDuration);
	}
	else
	{
		UpdateTiles(RadixiteBreath::TileDuration);
	}

	SetActorTickEnabled(false);
	ScheduleBreath(M_IdleDelay);
}
