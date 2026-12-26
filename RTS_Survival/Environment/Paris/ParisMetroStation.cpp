// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ParisMetroStation.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"

namespace ParisMetroStationConstants
{
	constexpr float ClosedAmount = 0.f;
	constexpr float OpenedAmount = 1.f;
	constexpr float EaseExponent = 2.f;
	constexpr int32 LampMaterialSlot = 0;
	constexpr float SoundVolume = 1.f;
	constexpr float SoundPitch = 1.f;
	constexpr float SoundStartTime = 0.f;
	const FVector DefaultNavBlockExtent(60.f, 180.f, 80.f);
}

AParisMetroStation::AParisMetroStation(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	StationRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot"));
	SetRootComponent(StationRoot);

	StationMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StationMesh"));
	StationMesh->SetupAttachment(StationRoot);
	StationMesh->SetCanEverAffectNavigation(false);

	BarricadeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BarricadeMesh"));
	BarricadeMesh->SetupAttachment(StationRoot);
	BarricadeMesh->SetMobility(EComponentMobility::Movable);
	BarricadeMesh->SetCanEverAffectNavigation(false);

	SignalLampMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SignalLampMesh"));
	SignalLampMesh->SetupAttachment(StationRoot);
	SignalLampMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SignalLampMesh->SetCanEverAffectNavigation(false);

	SignalLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SignalLight"));
	SignalLight->SetupAttachment(SignalLampMesh);
	SignalLight->SetMobility(EComponentMobility::Movable);
	SignalLight->SetCastShadows(false);

	BarricadeNavBlock = CreateDefaultSubobject<UBoxComponent>(TEXT("BarricadeNavBlock"));
	BarricadeNavBlock->SetupAttachment(StationRoot);
	BarricadeNavBlock->SetBoxExtent(ParisMetroStationConstants::DefaultNavBlockExtent);
	BarricadeNavBlock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BarricadeNavBlock->SetGenerateOverlapEvents(false);
	BarricadeNavBlock->SetHiddenInGame(true);
	BarricadeNavBlock->bDynamicObstacle = true;
	BarricadeNavBlock->SetAreaClassOverride(UNavArea_Null::StaticClass());

	RescueExit = CreateDefaultSubobject<USceneComponent>(TEXT("RescueExit"));
	RescueExit->SetupAttachment(StationRoot);

	RescueInside = CreateDefaultSubobject<USceneComponent>(TEXT("RescueInside"));
	RescueInside->SetupAttachment(StationRoot);
}

void AParisMetroStation::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupCollision();
	BeginPlay_RememberClosedLook();
	if (not bM_IsOpened)
	{
		return;
	}
	M_OpenAmount = ParisMetroStationConstants::OpenedAmount;
	ApplyBarricadePose();
	ApplyLamp();
	ApplyNavigation();
}

void AParisMetroStation::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Target = bM_IsOpened
		                     ? ParisMetroStationConstants::OpenedAmount
		                     : ParisMetroStationConstants::ClosedAmount;
	const float Step = DeltaTime / FMath::Max(OpenedLook.MoveSeconds, UE_KINDA_SMALL_NUMBER);
	M_OpenAmount = FMath::FInterpConstantTo(M_OpenAmount, Target, Step, 1.f);
	ApplyBarricadePose();
	if (FMath::IsNearlyEqual(M_OpenAmount, Target))
	{
		SetActorTickEnabled(false);
	}
}

void AParisMetroStation::SetOpened(const bool bOpened)
{
	if (bM_IsOpened == bOpened)
	{
		return;
	}
	bM_IsOpened = bOpened;
	if (not HasActorBegunPlay())
	{
		return;
	}
	ApplyLamp();
	ApplyNavigation();
	PlayMoveSound();
	SetActorTickEnabled(true);
}

FVector AParisMetroStation::GetRescueExitLocation() const
{
	return IsValid(RescueExit) ? RescueExit->GetComponentLocation() : GetActorLocation();
}

FVector AParisMetroStation::GetRescueInsideLocation() const
{
	return IsValid(RescueInside) ? RescueInside->GetComponentLocation() : GetActorLocation();
}

void AParisMetroStation::BeginPlay_SetupCollision() const
{
	for (UStaticMeshComponent* const Mesh : {StationMesh.Get(), BarricadeMesh.Get()})
	{
		constexpr bool bOverlapTanks = false;
		FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(Mesh, bOverlapTanks);
		// The station is no target: clicks must reach the ground inside it, so squads can be ordered there.
		Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	}
}

void AParisMetroStation::BeginPlay_RememberClosedLook()
{
	M_ClosedBarricadeTransform = BarricadeMesh->GetRelativeTransform();
	M_ClosedLampColor = SignalLight->GetLightColor();
	M_ClosedLampMaterial = SignalLampMesh->GetMaterial(ParisMetroStationConstants::LampMaterialSlot);
}

void AParisMetroStation::ApplyLamp() const
{
	SignalLight->SetLightColor(bM_IsOpened ? OpenedLook.LampColor : M_ClosedLampColor);
	UMaterialInterface* const LampMaterial = bM_IsOpened ? OpenedLook.LampMaterial.Get() : M_ClosedLampMaterial.Get();
	if (IsValid(LampMaterial))
	{
		SignalLampMesh->SetMaterial(ParisMetroStationConstants::LampMaterialSlot, LampMaterial);
	}
}

void AParisMetroStation::ApplyNavigation() const
{
	BarricadeNavBlock->SetCanEverAffectNavigation(not bM_IsOpened);
}

void AParisMetroStation::ApplyBarricadePose() const
{
	const float Eased = FMath::InterpEaseInOut(ParisMetroStationConstants::ClosedAmount,
	                                          ParisMetroStationConstants::OpenedAmount, M_OpenAmount,
	                                          ParisMetroStationConstants::EaseExponent);
	FTransform Offset;
	Offset.Blend(FTransform::Identity, OpenedLook.BarricadeOffset, Eased);
	BarricadeMesh->SetRelativeTransform(Offset * M_ClosedBarricadeTransform);
}

void AParisMetroStation::PlayMoveSound() const
{
	if (not IsValid(OpenedLook.MoveSound))
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(this, OpenedLook.MoveSound, BarricadeMesh->GetComponentLocation(),
	                                      FRotator::ZeroRotator, ParisMetroStationConstants::SoundVolume,
	                                      ParisMetroStationConstants::SoundPitch,
	                                      ParisMetroStationConstants::SoundStartTime,
	                                      OpenedLook.SoundAttenuation, OpenedLook.SoundConcurrency);
}
