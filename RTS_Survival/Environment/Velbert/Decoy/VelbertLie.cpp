// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertLie.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "NiagaraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace VelbertLieConstants
{
	constexpr int32 MaxParts = 24;
	constexpr int32 MaxLamps = 8;
	constexpr float StepSeconds = 0.05f;
	constexpr float LightSeconds = 1.8f;
	// All lamps go out in the first second of the fall.
	constexpr float LampsOutSeconds = 0.9f;
	constexpr float TipSeconds = 2.4f;
	constexpr float TipDegrees = 84.f;
	constexpr float HeatFallen = 0.5f;
	// Pieces that stay after the fall are black from the fire.
	constexpr float SootFallen = 0.45f;
}

AVelbertLie::AVelbertLie(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	LieRoot = CreateDefaultSubobject<USceneComponent>(TEXT("LieRoot"));
	SetRootComponent(LieRoot);
	for (int32 Index = 0; Index < VelbertLieConstants::MaxParts; ++Index)
	{
		Meshes.Add(FVelbertDecoyProps::CreateMesh(*this, LieRoot, *FString::Printf(TEXT("Part%d"), Index)));
		FallenMeshes.Add(FVelbertDecoyProps::CreateMesh(*this, LieRoot, *FString::Printf(TEXT("FallenPart%d"), Index)));
	}
	for (int32 Index = 0; Index < VelbertLieConstants::MaxLamps; ++Index)
	{
		Lights.Add(FVelbertDecoyProps::CreateLamp(*this, LieRoot, *FString::Printf(TEXT("Lamp%d"), Index)));
	}
	FWarsawVaultProps::CreateNavBoxes(*this, LieRoot, NavBoxes);
}

void AVelbertLie::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (Parts.Num() > VelbertLieConstants::MaxParts)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Lie %s has %d parts, only %d fit."), *GetName(), Parts.Num(), VelbertLieConstants::MaxParts));
	}
	for (int32 Index = 0; Index < Meshes.Num(); ++Index)
	{
		const FVelbertLiePart* const Part = Parts.IsValidIndex(Index) ? &Parts[Index] : nullptr;
		Meshes[Index]->SetStaticMesh(Part ? Part->Mesh.Get() : nullptr);
		FallenMeshes[Index]->SetStaticMesh(Part ? Part->FallenMesh.Get() : nullptr);
		if (not Part)
		{
			continue;
		}
		for (UStaticMeshComponent* const Mesh : {Meshes[Index].Get(), FallenMeshes[Index].Get()})
		{
			Mesh->SetRelativeLocationAndRotation(Part->Place, FRotator(0.f, Part->Yaw, 0.f));
			Mesh->SetCastShadow(Part->bCastsShadow);
		}
	}
	WriteFixedLook();
	FVelbertDecoyProps::ApplyLamps(Lamps, Lights);
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	ShowRest();
}

void AVelbertLie::BeginPlay()
{
	Super::BeginPlay();
	WriteFixedLook();
	SetupCollision();
	ShowRest();
	if (M_State == EVelbertLieState::Fallen)
	{
		StartSmoulder();
	}
}

void AVelbertLie::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChange();
	FWarsawVaultProps::StopLoops(M_Loops);
	Super::EndPlay(EndPlayReason);
}

void AVelbertLie::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertLieState::Dark) || State > static_cast<int32>(EVelbertLieState::Fallen))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Lie %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertLieState NewState = static_cast<EVelbertLieState>(State);
	if (NewState == M_State)
	{
		return;
	}
	const bool bRisesAgain = M_State == EVelbertLieState::Fallen;
	StopChange();
	FWarsawVaultProps::StopLoops(M_Loops);
	M_State = NewState;
	const bool bAtOnce = bInstant || bRisesAgain || not HasActorBegunPlay();
	if (HasActorBegunPlay())
	{
		SetupCollision();
	}
	if (bAtOnce)
	{
		ShowRest();
		if (NewState == EVelbertLieState::Fallen && HasActorBegunPlay())
		{
			StartSmoulder();
		}
	}
	else
	{
		StartChange();
	}
	OnVelbertStateChanged.Broadcast(M_State, bAtOnce);
}

void AVelbertLie::WriteFixedLook()
{
	constexpr float PhaseStep = 0.37f;
	const float Phase = FVelbertDecoyProps::GetPhase(*this);
	for (int32 Index = 0; Index < FMath::Min(Parts.Num(), Meshes.Num()); ++Index)
	{
		FVelbertDecoyProps::WriteFixedData(*Meshes[Index], Wear, FMath::Frac(Phase + Index * PhaseStep));
		FVelbertDecoyProps::WriteFixedData(*FallenMeshes[Index], Wear, FMath::Frac(Phase + Index * PhaseStep));
	}
}

void AVelbertLie::ShowRest()
{
	const bool bHasFallen = M_State == EVelbertLieState::Fallen;
	WriteGlow(M_State == EVelbertLieState::Lit ? 1.f : 0.f);
	for (int32 Index = 0; Index < FMath::Min(Parts.Num(), Meshes.Num()); ++Index)
	{
		ShowPart(Index, bHasFallen ? 1.f : 0.f);
	}
}

void AVelbertLie::ShowPart(const int32 PartIndex, const float FallAlpha)
{
	using namespace VelbertLieConstants;
	const FVelbertLiePart& Part = Parts[PartIndex];
	UStaticMeshComponent& Mesh = *Meshes[PartIndex];
	UStaticMeshComponent& Fallen = *FallenMeshes[PartIndex];
	const bool bIsDown = FallAlpha >= 1.f;
	const bool bIsReplaced = bIsDown && IsValid(Part.FallenMesh);
	Mesh.SetVisibility(not bIsReplaced);
	Fallen.SetVisibility(bIsReplaced);

	const bool bChangesShape = IsValid(Part.FallenMesh) && FallAlpha > 0.f && not bIsDown;
	const bool bTips = bChangesShape && Part.TipYaw >= 0.f;
	FQuat Turn = FRotator(0.f, Part.Yaw, 0.f).Quaternion();
	if (bTips)
	{
		// Slow at first, then like a felled tree.
		const float Angle = FMath::DegreesToRadians(TipDegrees * FMath::Pow(FallAlpha, 2.6f));
		const FVector Towards = FRotator(0.f, Part.TipYaw, 0.f).Vector();
		Turn = FQuat(FVector::CrossProduct(FVector::UpVector, Towards), Angle) * Turn;
	}
	Mesh.SetRelativeRotation(Turn);
	FVelbertDecoyProps::SetShadowsFollow(Mesh, bChangesShape && not bTips);

	FVelbertDecoyLook Look;
	Look.Glow = M_Glow;
	Look.Fold = bChangesShape && not bTips ? FMath::Square(FallAlpha) : 0.f;
	Look.Burn = bChangesShape ? FallAlpha : 0.f;
	Look.Heat = FallAlpha > 0.f ? HeatFallen : 0.f;
	FVelbertDecoyProps::WriteLook(Mesh, Look);
	const bool bStaysBlack = FallAlpha > 0.f && not IsValid(Part.FallenMesh);
	Mesh.SetCustomPrimitiveDataFloat(VelbertDecoySlots::Wear, bStaysBlack ? FMath::Min(1.f + SootFallen * FallAlpha, 2.f) : Wear);
	FVelbertDecoyLook DownLook;
	DownLook.Heat = HeatFallen;
	FVelbertDecoyProps::WriteLook(Fallen, DownLook);
}

void AVelbertLie::StopChange()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimer);
	}
	bM_IsChanging = false;
}

void AVelbertLie::StartChange()
{
	bM_IsChanging = true;
	M_ChangeTime = 0.f;
	M_GlowFrom = M_Glow;
	M_NextFallEffect = 0;
	if (M_State != EVelbertLieState::Fallen)
	{
		FWarsawVaultProps::PlayOnce(*this, SwitchEffect, SoundAttenuation, SoundConcurrency);
	}
	constexpr bool bLoop = true;
	GetWorldTimerManager().SetTimer(M_StepTimer, this, &AVelbertLie::OnChangeStep, VelbertLieConstants::StepSeconds, bLoop);
	OnChangeStep();
}

void AVelbertLie::OnChangeStep()
{
	const bool bIsDone = M_State == EVelbertLieState::Fallen ? StepFall() : StepLight();
	M_ChangeTime += VelbertLieConstants::StepSeconds;
	if (not bIsDone)
	{
		return;
	}
	StopChange();
	ShowRest();
	if (M_State == EVelbertLieState::Fallen)
	{
		StartSmoulder();
	}
}

bool AVelbertLie::StepLight()
{
	const float Alpha = FMath::Min(M_ChangeTime / VelbertLieConstants::LightSeconds, 1.f);
	constexpr float Phase = 0.3f;
	const float Glow = M_State == EVelbertLieState::Lit
		                   ? FMath::Max(M_GlowFrom, FVelbertDecoyProps::GetFlicker(Alpha, Phase))
		                   : M_GlowFrom * FMath::Square(1.f - Alpha);
	WriteGlow(Glow);
	return Alpha >= 1.f;
}

bool AVelbertLie::StepFall()
{
	using namespace VelbertLieConstants;
	WriteGlow(M_GlowFrom * FMath::Max(0.f, 1.f - M_ChangeTime / LampsOutSeconds));
	bool bIsDone = M_ChangeTime >= LampsOutSeconds;
	for (int32 Index = 0; Index < FMath::Min(Parts.Num(), Meshes.Num()); ++Index)
	{
		const float Alpha = FMath::Clamp((M_ChangeTime - Parts[Index].FallDelay) / TipSeconds, 0.f, 1.f);
		ShowPart(Index, Alpha);
		bIsDone &= Alpha >= 1.f;
	}
	while (FallEffects.IsValidIndex(M_NextFallEffect) && FallEffects[M_NextFallEffect].Delay <= M_ChangeTime)
	{
		FWarsawVaultProps::PlayOnce(*this, FallEffects[M_NextFallEffect], SoundAttenuation, SoundConcurrency);
		++M_NextFallEffect;
	}
	return bIsDone && not FallEffects.IsValidIndex(M_NextFallEffect);
}

void AVelbertLie::WriteGlow(const float Glow)
{
	M_Glow = Glow;
	for (int32 Index = 0; Index < FMath::Min(Parts.Num(), Meshes.Num()); ++Index)
	{
		Meshes[Index]->SetCustomPrimitiveDataFloat(VelbertDecoySlots::Glow, Glow);
	}
	FVelbertDecoyProps::DimLamps(Lamps, Lights, Glow);
}

void AVelbertLie::SetupCollision()
{
	const bool bHasFallen = M_State == EVelbertLieState::Fallen;
	for (int32 Index = 0; Index < FMath::Min(Parts.Num(), Meshes.Num()); ++Index)
	{
		if (Parts[Index].bStopsShells && not bHasFallen)
		{
			FWarsawVaultProps::SetupBlockerCollision(Meshes[Index]);
			continue;
		}
		Meshes[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AVelbertLie::StartSmoulder()
{
	for (const FWarsawPropEffect& Effect : SmoulderLoops)
	{
		if (UNiagaraComponent* const Loop = FWarsawVaultProps::StartLoop(Effect, LieRoot))
		{
			M_Loops.Add(Loop);
		}
	}
}
