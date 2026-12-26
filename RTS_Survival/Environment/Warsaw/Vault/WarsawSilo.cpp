// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawSilo.h"

#include "NiagaraComponent.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawSiloConstants
{
	// Custom primitive data slots of M_WAR_Vault.
	constexpr int32 BurnLineDataIndex = 0;
	constexpr int32 HeatDataIndex = 1;

	// Height of the soot line in cm when nothing and when everything has burnt.
	constexpr float BurnLineBottom = 0.f;
	constexpr float BurnLineTop = 1900.f;
	// The soot reaches the roof a little before the fire is over.
	constexpr float BurnLineLead = 1.2f;

	constexpr float StepSeconds = 0.25f;

	constexpr float RoofFallSeconds = 0.9f;
	constexpr float RoofFallGravity = 2100.f;
	constexpr float RoofFallTilt = 38.f;

	constexpr float HeatFresh = 1.f;
	constexpr float HeatRest = 0.4f;
	constexpr float CoolSeconds = 75.f;

	constexpr float SoundFadeSeconds = 1.5f;
}

AWarsawSilo::AWarsawSilo(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	// Only while the roof falls.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SiloRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SiloRoot"));
	SetRootComponent(SiloRoot);
	WholeMesh = FWarsawVaultProps::CreateMesh(*this, SiloRoot, TEXT("WholeMesh"));
	RoofMesh = FWarsawVaultProps::CreateMesh(*this, SiloRoot, TEXT("RoofMesh"));
	NumberMesh = FWarsawVaultProps::CreateMesh(*this, SiloRoot, TEXT("NumberMesh"));
	SpoutMesh = FWarsawVaultProps::CreateMesh(*this, SiloRoot, TEXT("SpoutMesh"));
	BurntMesh = FWarsawVaultProps::CreateMesh(*this, SiloRoot, TEXT("BurntMesh"));
	RoofMesh->SetMobility(EComponentMobility::Movable);
}

void AWarsawSilo::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMeshes();
	ShowState();
	SetBurnLook(M_BurnProgress, M_Heat);
}

void AWarsawSilo::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(bM_IsRoofFalling);
	ShowState();
	SetBurnLook(M_BurnProgress, M_Heat);
	if (not bM_AreLoopsPending)
	{
		return;
	}
	bM_AreLoopsPending = false;
	if (M_State == EWarsawSiloState::Burnt)
	{
		StartSmoulder();
		return;
	}
	for (int32 LoopIndex = 0; LoopIndex < FireLoops.Num(); ++LoopIndex)
	{
		StartFireLoop(LoopIndex);
	}
}

void AWarsawSilo::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearRunning();
	Super::EndPlay(EndPlayReason);
}

void AWarsawSilo::SetBurnSeconds(const float NewBurnSeconds)
{
	BurnSeconds = FMath::Max(NewBurnSeconds, WarsawSiloConstants::StepSeconds);
}

void AWarsawSilo::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EWarsawSiloState::Whole) || State > static_cast<int32>(EWarsawSiloState::Burnt))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Silo %s has no state %d."), *GetName(), State));
		return;
	}
	const EWarsawSiloState NewState = static_cast<EWarsawSiloState>(State);
	if (NewState == M_State)
	{
		return;
	}
	ClearRunning();
	M_State = NewState;
	// Before BeginPlay there is nothing to play yet: a checkpoint sets the end look.
	const bool bShowEndLook = bInstant || not HasActorBegunPlay();
	switch (M_State)
	{
	case EWarsawSiloState::Burning:
		StartBurning(bShowEndLook);
		return;
	case EWarsawSiloState::Burnt:
		StartBurnt(bShowEndLook);
		return;
	case EWarsawSiloState::Whole:
	default:
		StartWhole();
	}
}

void AWarsawSilo::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (not bM_IsRoofFalling)
	{
		SetActorTickEnabled(false);
		return;
	}
	M_RoofFallSeconds += DeltaTime;
	if (M_RoofFallSeconds >= WarsawSiloConstants::RoofFallSeconds)
	{
		bM_IsRoofFalling = false;
		SetActorTickEnabled(false);
		ShowBurntSilo(WarsawSiloConstants::HeatFresh);
		constexpr bool bLoop = true;
		GetWorldTimerManager().SetTimer(M_StepTimer, this, &AWarsawSilo::OnCoolStep, WarsawSiloConstants::StepSeconds, bLoop);
		return;
	}
	const float Drop = 0.5f * WarsawSiloConstants::RoofFallGravity * FMath::Square(M_RoofFallSeconds);
	const float Tilt = WarsawSiloConstants::RoofFallTilt * M_RoofFallSeconds / WarsawSiloConstants::RoofFallSeconds;
	RoofMesh->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -Drop), FRotator(Tilt * 0.4f, 0.f, Tilt * 0.15f));
}

void AWarsawSilo::ApplyMeshes()
{
	WholeMesh->SetStaticMesh(WholeAsset);
	RoofMesh->SetStaticMesh(RoofAsset);
	SpoutMesh->SetStaticMesh(SpoutAsset);
	BurntMesh->SetStaticMesh(BurntAsset);
	const int32 NumberIndex = SiloNumber - 1;
	NumberMesh->SetStaticMesh(NumberAssets.IsValidIndex(NumberIndex) ? NumberAssets[NumberIndex].Get() : nullptr);
}

void AWarsawSilo::ShowState()
{
	const bool bIsBurnt = M_State == EWarsawSiloState::Burnt && not bM_IsRoofFalling;
	for (UStaticMeshComponent* const Mesh : {WholeMesh.Get(), RoofMesh.Get(), NumberMesh.Get(), SpoutMesh.Get()})
	{
		Mesh->SetVisibility(not bIsBurnt);
		// Plates and spout are no cover.
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	BurntMesh->SetVisibility(bIsBurnt);
	BurntMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FWarsawVaultProps::SetupBlockerCollision(bIsBurnt ? BurntMesh : WholeMesh);
	if (not bM_IsRoofFalling)
	{
		RoofMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	}
}

void AWarsawSilo::ClearRunning()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimer);
	}
	FWarsawVaultProps::StopLoops(M_Loops);
	if (IsValid(M_FireSound))
	{
		constexpr float SilentVolume = 0.f;
		M_FireSound->FadeOut(WarsawSiloConstants::SoundFadeSeconds, SilentVolume);
	}
	M_FireSound = nullptr;
	M_NextFireLoop = 0;
	bM_AreLoopsPending = false;
	bM_IsRoofFalling = false;
	SetActorTickEnabled(false);
}

void AWarsawSilo::StartWhole()
{
	constexpr float NothingBurnt = 0.f;
	constexpr float NoHeat = 0.f;
	SetBurnLook(NothingBurnt, NoHeat);
	ShowState();
}

void AWarsawSilo::StartBurning(const bool bInstant)
{
	ShowState();
	constexpr float NothingBurnt = 0.f;
	constexpr float AllBurnt = 1.f;
	SetBurnLook(bInstant ? AllBurnt : NothingBurnt, WarsawSiloConstants::HeatFresh);
	if (bInstant)
	{
		if (not HasActorBegunPlay())
		{
			bM_AreLoopsPending = true;
			return;
		}
		for (int32 LoopIndex = 0; LoopIndex < FireLoops.Num(); ++LoopIndex)
		{
			StartFireLoop(LoopIndex);
		}
		return;
	}
	FWarsawVaultProps::PlayOnce(*this, IgniteEffect, CollapseAttenuation, CollapseConcurrency);
	StartFireSound();
	constexpr bool bLoop = true;
	GetWorldTimerManager().SetTimer(M_StepTimer, this, &AWarsawSilo::OnBurnStep, WarsawSiloConstants::StepSeconds, bLoop);
	OnBurnStep();
}

void AWarsawSilo::OnBurnStep()
{
	constexpr float AllBurnt = 1.f;
	const float Progress = FMath::Min(M_BurnProgress + WarsawSiloConstants::StepSeconds / BurnSeconds, AllBurnt);
	SetBurnLook(Progress, WarsawSiloConstants::HeatFresh);
	while (FireLoops.IsValidIndex(M_NextFireLoop) && FireLoops[M_NextFireLoop].Delay <= Progress)
	{
		StartFireLoop(M_NextFireLoop);
		++M_NextFireLoop;
	}
	if (Progress >= AllBurnt)
	{
		GetWorldTimerManager().ClearTimer(M_StepTimer);
	}
}

void AWarsawSilo::StartBurnt(const bool bInstant)
{
	if (bInstant)
	{
		ShowBurntSilo(WarsawSiloConstants::HeatRest);
		return;
	}
	for (const FWarsawPropEffect& Effect : CollapseEffects)
	{
		FWarsawVaultProps::PlayOnce(*this, Effect, CollapseAttenuation, CollapseConcurrency);
	}
	M_RoofFallSeconds = 0.f;
	bM_IsRoofFalling = true;
	SetActorTickEnabled(true);
}

void AWarsawSilo::ShowBurntSilo(const float Heat)
{
	constexpr float AllBurnt = 1.f;
	SetBurnLook(AllBurnt, Heat);
	ShowState();
	if (not HasActorBegunPlay())
	{
		bM_AreLoopsPending = true;
		return;
	}
	StartSmoulder();
}

void AWarsawSilo::OnCoolStep()
{
	const float HeatPerStep = (WarsawSiloConstants::HeatFresh - WarsawSiloConstants::HeatRest)
		* WarsawSiloConstants::StepSeconds / WarsawSiloConstants::CoolSeconds;
	const float Heat = FMath::Max(M_Heat - HeatPerStep, WarsawSiloConstants::HeatRest);
	SetBurnLook(M_BurnProgress, Heat);
	if (Heat <= WarsawSiloConstants::HeatRest)
	{
		GetWorldTimerManager().ClearTimer(M_StepTimer);
	}
}

void AWarsawSilo::StartFireLoop(const int32 LoopIndex)
{
	if (UNiagaraComponent* const Loop = FWarsawVaultProps::StartLoop(FireLoops[LoopIndex], SiloRoot))
	{
		M_Loops.Add(Loop);
	}
}

void AWarsawSilo::StartSmoulder()
{
	for (const FWarsawPropEffect& Effect : SmoulderLoops)
	{
		if (UNiagaraComponent* const Loop = FWarsawVaultProps::StartLoop(Effect, SiloRoot))
		{
			M_Loops.Add(Loop);
		}
	}
}

void AWarsawSilo::StartFireSound()
{
	if (not IsValid(FireSound))
	{
		return;
	}
	constexpr bool bStopWhenAttachedToDestroyed = true;
	constexpr float Volume = 1.f;
	constexpr float Pitch = 1.f;
	constexpr float StartTime = 0.f;
	const FVector MiddleOfSilo(0.f, 0.f, WarsawSiloConstants::BurnLineTop * 0.5f);
	M_FireSound = UGameplayStatics::SpawnSoundAttached(
		FireSound, SiloRoot, NAME_None, MiddleOfSilo, EAttachLocation::KeepRelativeOffset, bStopWhenAttachedToDestroyed, Volume, Pitch,
		StartTime, FireAttenuation, FireConcurrency);
}

void AWarsawSilo::SetBurnLook(const float Progress, const float Heat)
{
	M_BurnProgress = Progress;
	M_Heat = Heat;
	const float Climbed = FMath::Min(Progress * WarsawSiloConstants::BurnLineLead, 1.f);
	const float BurnLine = FMath::Lerp(WarsawSiloConstants::BurnLineBottom, WarsawSiloConstants::BurnLineTop, Climbed);
	for (UStaticMeshComponent* const Mesh : {WholeMesh.Get(), RoofMesh.Get(), NumberMesh.Get(), SpoutMesh.Get(), BurntMesh.Get()})
	{
		Mesh->SetCustomPrimitiveDataFloat(WarsawSiloConstants::BurnLineDataIndex, BurnLine);
		Mesh->SetCustomPrimitiveDataFloat(WarsawSiloConstants::HeatDataIndex, Heat);
	}
}
