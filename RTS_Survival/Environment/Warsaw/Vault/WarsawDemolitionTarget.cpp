// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDemolitionTarget.h"

#include "NiagaraComponent.h"
#include "TimerManager.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/ECrushDestructionType.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/CollisionSetup/TriggerOverlapLogic.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"

namespace WarsawDemolitionTargetConstants
{
	constexpr float BlastFalloffExponent = 1.5f;
	// Reaches over uneven ground and into the crater, not up to the wreck's posts.
	constexpr float ScorchHalfDepth = 150.f;
	// Smaller on screen than this it is not drawn.
	constexpr float ScorchFadeScreenSize = 0.004f;
}

AWarsawDemolitionTarget::AWarsawDemolitionTarget(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	TargetRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TargetRoot"));
	SetRootComponent(TargetRoot);
	WholeMesh = FWarsawVaultProps::CreateMesh(*this, TargetRoot, TEXT("WholeMesh"));
	WreckMesh = FWarsawVaultProps::CreateMesh(*this, TargetRoot, TEXT("WreckMesh"));
	ScorchDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("ScorchDecal"));
	ScorchDecal->SetupAttachment(TargetRoot);
	ScorchDecal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	ScorchDecal->FadeScreenSize = WarsawDemolitionTargetConstants::ScorchFadeScreenSize;
	ScorchDecal->SetVisibility(false);
	FWarsawVaultProps::CreateNavBoxes(*this, TargetRoot, NavBoxes);
}

void AWarsawDemolitionTarget::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMeshes();
	ApplyScorch();
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	ShowMeshes();
}

void AWarsawDemolitionTarget::BeginPlay()
{
	Super::BeginPlay();
	SetupCollision();
	ShowMeshes();
	if (M_State == EWarsawDemolitionState::Destroyed)
	{
		StartWreckLoops();
	}
}

void AWarsawDemolitionTarget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	FWarsawVaultProps::StopLoops(M_Loops);
	Super::EndPlay(EndPlayReason);
}

void AWarsawDemolitionTarget::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	if (State != static_cast<int32>(EWarsawDemolitionState::Whole) && State != static_cast<int32>(EWarsawDemolitionState::Destroyed))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Demolition target %s has no state %d."), *GetName(), State));
		return;
	}
	const EWarsawDemolitionState NewState = static_cast<EWarsawDemolitionState>(State);
	if (NewState == M_State)
	{
		return;
	}
	if (NewState == EWarsawDemolitionState::Whole)
	{
		Restore();
		return;
	}
	if (bInstant || not HasActorBegunPlay())
	{
		M_State = NewState;
		// Nobody may aim at a wreck that never died from damage.
		SetUnitDying();
		ShowWreck();
		return;
	}
	// Dies like from a shell; OnUnitDies sets the state.
	OnUnitDies(ERTSDeathType::Kinetic);
}

void AWarsawDemolitionTarget::OnUnitDies(const ERTSDeathType DeathType)
{
	// Already destroyed: hits on the wreck do nothing.
	if (M_State == EWarsawDemolitionState::Destroyed)
	{
		return;
	}
	M_State = EWarsawDemolitionState::Destroyed;
	StartChain();
	Super::OnUnitDies(DeathType);
}

void AWarsawDemolitionTarget::ApplyMeshes()
{
	WholeMesh->SetStaticMesh(WholeAsset);
	WreckMesh->SetStaticMesh(WreckAsset);
}

void AWarsawDemolitionTarget::ApplyScorch()
{
	ScorchDecal->SetDecalMaterial(ScorchMaterial);
	ScorchDecal->SetRelativeLocation(ScorchCenter);
	// A decal pointing down: its Y is the target's Y, its Z the target's X.
	ScorchDecal->DecalSize = FVector(WarsawDemolitionTargetConstants::ScorchHalfDepth, ScorchHalfSize.Y, ScorchHalfSize.X);
}

void AWarsawDemolitionTarget::ShowMeshes()
{
	const bool bShowScorch = bM_IsWreckShown && IsValid(ScorchMaterial);
	ScorchDecal->SetVisibility(bShowScorch);
	WholeMesh->SetVisibility(not bM_IsWreckShown);
	WreckMesh->SetVisibility(bM_IsWreckShown);
	if (bM_IsWreckShown)
	{
		WholeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// The wreck is no target and no cover.
	WreckMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AWarsawDemolitionTarget::SetupCollision()
{
	SetupComponentCollisions({WholeMesh}, {}, bIsCrushedByTanks);
	if (not bIsCrushedByTanks)
	{
		return;
	}
	SetupCrushDestructionOverlap(WholeMesh, ECrushDestructionType::AnyTank, ECrushDeathType::RegularDeath);
}

void AWarsawDemolitionTarget::StartChain()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	constexpr bool bLoop = false;
	M_BlastTimers.Reset();
	for (int32 BlastIndex = 0; BlastIndex < Blasts.Num(); ++BlastIndex)
	{
		if (Blasts[BlastIndex].Delay <= 0.f)
		{
			PlayBlast(BlastIndex);
			continue;
		}
		FTimerHandle& Timer = M_BlastTimers.AddDefaulted_GetRef();
		const FTimerDelegate OnBlast = FTimerDelegate::CreateUObject(this, &AWarsawDemolitionTarget::PlayBlast, BlastIndex);
		World->GetTimerManager().SetTimer(Timer, OnBlast, Blasts[BlastIndex].Delay, bLoop);
	}
	if (SwapDelay <= 0.f)
	{
		OnSwap();
		return;
	}
	World->GetTimerManager().SetTimer(M_SwapTimer, this, &AWarsawDemolitionTarget::OnSwap, SwapDelay, bLoop);
}

void AWarsawDemolitionTarget::PlayBlast(const int32 BlastIndex)
{
	if (not Blasts.IsValidIndex(BlastIndex))
	{
		return;
	}
	FWarsawVaultProps::PlayOnce(*this, Blasts[BlastIndex], BlastAttenuation, BlastConcurrency);
}

void AWarsawDemolitionTarget::OnSwap()
{
	ShowWreck();
	DealBlastDamage();
}

void AWarsawDemolitionTarget::ShowWreck()
{
	bM_IsWreckShown = true;
	ShowMeshes();
	// Before BeginPlay the smoke waits for it.
	if (HasActorBegunPlay())
	{
		StartWreckLoops();
	}
}

void AWarsawDemolitionTarget::StartWreckLoops()
{
	if (not M_Loops.IsEmpty())
	{
		return;
	}
	for (const FWarsawPropEffect& Effect : WreckLoops)
	{
		if (UNiagaraComponent* const Loop = FWarsawVaultProps::StartLoop(Effect, TargetRoot))
		{
			M_Loops.Add(Loop);
		}
	}
}

void AWarsawDemolitionTarget::DealBlastDamage()
{
	if (BlastRadius <= 0.f || BlastDamage <= 0.f)
	{
		return;
	}
	AOE_DealDamageInRadiusAsync(GetActorLocation(), BlastRadius, BlastDamage, WarsawDemolitionTargetConstants::BlastFalloffExponent,
	                            ERTSDamageType::Kinetic, ETriggerOverlapLogic::OverlapBoth, {this});
}

void AWarsawDemolitionTarget::Restore()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	FWarsawVaultProps::StopLoops(M_Loops);
	M_State = EWarsawDemolitionState::Whole;
	bM_IsWreckShown = false;
	ShowMeshes();
	if (HasActorBegunPlay())
	{
		SetupCollision();
	}
}
