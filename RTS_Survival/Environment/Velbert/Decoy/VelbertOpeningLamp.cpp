// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertOpeningLamp.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertOpeningLampConstants
{
	constexpr float SwitchSeconds = 1.6f;
	constexpr float WearOfPole = 0.7f;
	constexpr float Phase = 0.6f;
	// A lamp on 65 cm of chain, and the slower gusts that push it.
	constexpr float SwingSpeed = 3.6f;
	constexpr float GustSpeed = 0.53f;
	constexpr float SideShare = 0.45f;
	constexpr float SideSpeed = 3.1f;
}

AVelbertOpeningLamp::AVelbertOpeningLamp(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	LampRoot = CreateDefaultSubobject<USceneComponent>(TEXT("LampRoot"));
	SetRootComponent(LampRoot);
	PoleMesh = FVelbertDecoyProps::CreateMesh(*this, LampRoot, TEXT("PoleMesh"));
	SwingMesh = FVelbertDecoyProps::CreateMesh(*this, LampRoot, TEXT("SwingMesh"));
	Light = FVelbertDecoyProps::CreateLamp(*this, SwingMesh, TEXT("Light"));
}

void AVelbertOpeningLamp::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	PoleMesh->SetStaticMesh(PoleAsset);
	SwingMesh->SetStaticMesh(SwingAsset);
	SwingMesh->SetRelativeLocation(Hook);
	FVelbertDecoyProps::ApplyLamps({Lamp}, {Light});
	WriteFixedLook();
	ShowRest();
}

void AVelbertOpeningLamp::BeginPlay()
{
	Super::BeginPlay();
	WriteFixedLook();
	ShowRest();
}

void AVelbertOpeningLamp::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace VelbertOpeningLampConstants;
	M_SwingTime += DeltaTime;
	const float Gust = 0.55f + 0.45f * FMath::PerlinNoise1D(M_SwingTime * GustSpeed);
	const float Along = SwingDegrees * Gust * FMath::Sin(M_SwingTime * SwingSpeed);
	const float Across = SwingDegrees * SideShare * Gust * FMath::Sin(M_SwingTime * SideSpeed + Phase);
	SwingMesh->SetRelativeRotation(FRotator(Along, 0.f, Across));
	if (M_SwitchTime >= SwitchSeconds)
	{
		return;
	}
	M_SwitchTime += DeltaTime;
	const float Alpha = FMath::Min(M_SwitchTime / SwitchSeconds, 1.f);
	ShowGlow(M_State == EVelbertLampState::Lit ? FVelbertDecoyProps::GetFlicker(Alpha, Phase) : FMath::Square(1.f - Alpha));
}

void AVelbertOpeningLamp::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertLampState::Dark) || State > static_cast<int32>(EVelbertLampState::Gone))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Opening lamp %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertLampState NewState = static_cast<EVelbertLampState>(State);
	if (NewState == M_State)
	{
		return;
	}
	const bool bAtOnce = bInstant || not HasActorBegunPlay() || NewState == EVelbertLampState::Gone || M_State == EVelbertLampState::Gone;
	M_State = NewState;
	ShowRest();
	if (bAtOnce)
	{
		return;
	}
	M_SwitchTime = 0.f;
	ShowGlow(NewState == EVelbertLampState::Lit ? 0.f : 1.f);
}

void AVelbertOpeningLamp::WriteFixedLook()
{
	using namespace VelbertOpeningLampConstants;
	FVelbertDecoyProps::WriteFixedData(*PoleMesh, WearOfPole, Phase);
	FVelbertDecoyProps::WriteFixedData(*SwingMesh, WearOfPole, Phase);
}

void AVelbertOpeningLamp::ShowGlow(const float Glow)
{
	M_Glow = Glow;
	FVelbertDecoyLook Look;
	Look.Glow = Glow;
	FVelbertDecoyProps::WriteLook(*SwingMesh, Look);
	// The knobs on the pole are glazed porcelain, not lamps.
	Look.Glow = 0.f;
	FVelbertDecoyProps::WriteLook(*PoleMesh, Look);
	FVelbertDecoyProps::DimLamps({Lamp}, {Light}, Glow);
}

void AVelbertOpeningLamp::ShowRest()
{
	M_SwitchTime = VelbertOpeningLampConstants::SwitchSeconds;
	const bool bIsGone = M_State == EVelbertLampState::Gone;
	PoleMesh->SetVisibility(not bIsGone);
	SwingMesh->SetVisibility(not bIsGone);
	SetActorTickEnabled(not bIsGone);
	ShowGlow(M_State == EVelbertLampState::Lit ? 1.f : 0.f);
}
