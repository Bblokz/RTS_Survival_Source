// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertBrokenBridge.h"

#include "NavAreas/NavArea_Null.h"
#include "TimerManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertBrokenBridgeConstants
{
	constexpr int32 MaxNavBoxes = 16;
	constexpr int32 RepairStages = 3;
	// Walked and driven on, no building ground.
	const FName DeckProfile = TEXT("GroundNoBuilding");
}

AVelbertBrokenBridge::AVelbertBrokenBridge(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	BridgeRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BridgeRoot"));
	BridgeRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(BridgeRoot);
	BodyMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("BodyMesh"));
	DeckMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("DeckMesh"));
	BanksMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("BanksMesh"));
	RubbleMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("RubbleMesh"));
	BarrierMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("BarrierMesh"));
	TrestlesMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("TrestlesMesh"));
	BeamsMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("BeamsMesh"));
	PlanksMesh = FWarsawVaultProps::CreateMesh(*this, BridgeRoot, TEXT("PlanksMesh"));
	CreateNavBoxComponents();
	SetupCollision();
}

void AVelbertBrokenBridge::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SetupCollision();
	PlaceNavBoxes();
	SnapToState();
}

void AVelbertBrokenBridge::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SnapToState();
}

void AVelbertBrokenBridge::BeginPlay()
{
	Super::BeginPlay();
	SwitchNavBoxes();
}

void AVelbertBrokenBridge::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_StageTimer);
	Super::EndPlay(EndPlayReason);
}

void AVelbertBrokenBridge::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertBridgeState::Broken) || State > static_cast<int32>(EVelbertBridgeState::Mended))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Broken bridge %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertBridgeState NewState = static_cast<EVelbertBridgeState>(State);
	if (NewState == M_State)
	{
		return;
	}
	M_State = NewState;
	if (bInstant || not HasActorBegunPlay() || M_State == EVelbertBridgeState::Broken)
	{
		SnapToState();
		return;
	}
	bM_IsAtRest = false;
	M_BuiltStages = 0;
	BuildNextStage();
}

void AVelbertBrokenBridge::CreateNavBoxComponents()
{
	for (int32 Index = 0; Index < VelbertBrokenBridgeConstants::MaxNavBoxes; ++Index)
	{
		UBoxComponent* const Box = CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("NavBox%d"), Index));
		Box->SetMobility(EComponentMobility::Static);
		Box->SetupAttachment(BridgeRoot);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		Box->bDynamicObstacle = true;
		Box->SetAreaClassOverride(UNavArea_Null::StaticClass());
		Box->SetVisibility(false);
		Box->SetHiddenInGame(true);
		NavBoxComponents.Add(Box);
	}
}

void AVelbertBrokenBridge::SetupCollision()
{
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		Mesh->SetMobility(EComponentMobility::Static);
		const bool bIsWalked = Mesh == DeckMesh || Mesh == PlanksMesh;
		if (bIsWalked)
		{
			Mesh->SetCollisionProfileName(VelbertBrokenBridgeConstants::DeckProfile);
			Mesh->SetCanEverAffectNavigation(true);
			continue;
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AVelbertBrokenBridge::SnapToState()
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(M_StageTimer);
	}
	M_BuiltStages = M_State == EVelbertBridgeState::Mended ? VelbertBrokenBridgeConstants::RepairStages : 0;
	ShowStages(M_BuiltStages);
	SwitchNavBoxes();
	bM_IsAtRest = true;
}

void AVelbertBrokenBridge::ShowStages(const int32 VisibleStages)
{
	const TArray<UStaticMeshComponent*, TInlineAllocator<VelbertBrokenBridgeConstants::RepairStages>> Stages =
		{TrestlesMesh.Get(), BeamsMesh.Get(), PlanksMesh.Get()};
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		if (IsValid(Stages[Index]))
		{
			Stages[Index]->SetVisibility(Index < VisibleStages);
		}
	}
	if (IsValid(BarrierMesh))
	{
		BarrierMesh->SetVisibility(VisibleStages < VelbertBrokenBridgeConstants::RepairStages);
	}
}

bool AVelbertBrokenBridge::GetHasNavBoxSetup(const int32 Index) const
{
	return NavBoxes.IsValidIndex(Index) && not NavBoxes[Index].HalfSize.IsNearlyZero();
}

void AVelbertBrokenBridge::PlaceNavBoxes()
{
	if (NavBoxes.Num() > NavBoxComponents.Num())
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Broken bridge %s has more navigation boxes than components."), *GetName()));
	}
	for (int32 Index = 0; Index < NavBoxComponents.Num(); ++Index)
	{
		UBoxComponent* const Box = NavBoxComponents[Index];
		if (not IsValid(Box) || not GetHasNavBoxSetup(Index))
		{
			continue;
		}
		const FVelbertBridgeNavBox& Setup = NavBoxes[Index];
		Box->SetRelativeLocationAndRotation(Setup.Center, FRotator(0.f, Setup.Yaw, 0.f));
		Box->SetBoxExtent(Setup.HalfSize, false);
		const TSubclassOf<UNavArea> Closed = UNavArea_Null::StaticClass();
		Box->SetAreaClassOverride(IsValid(Setup.AreaClass) ? Setup.AreaClass : Closed);
	}
}

void AVelbertBrokenBridge::SwitchNavBoxes()
{
	const bool bUseMended = M_State == EVelbertBridgeState::Mended || not HasActorBegunPlay();
	for (int32 Index = 0; Index < NavBoxComponents.Num(); ++Index)
	{
		UBoxComponent* const Box = NavBoxComponents[Index];
		if (not IsValid(Box))
		{
			continue;
		}
		if (not GetHasNavBoxSetup(Index))
		{
			Box->SetCanEverAffectNavigation(false);
			continue;
		}
		Box->SetCanEverAffectNavigation(bUseMended ? NavBoxes[Index].bIsUsedWhenMended : NavBoxes[Index].bIsUsedWhenBroken);
	}
}

void AVelbertBrokenBridge::BuildNextStage()
{
	PlayStageEffect(M_BuiltStages);
	++M_BuiltStages;
	ShowStages(M_BuiltStages);
	if (M_BuiltStages >= VelbertBrokenBridgeConstants::RepairStages)
	{
		// The planks lie: only now may the tanks come.
		SnapToState();
		return;
	}
	constexpr bool bLoop = false;
	TWeakObjectPtr<AVelbertBrokenBridge> WeakThis(this);
	GetWorldTimerManager().SetTimer(M_StageTimer, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->BuildNextStage();
	}), SecondsPerStage, bLoop);
}

void AVelbertBrokenBridge::PlayStageEffect(const int32 StageIndex) const
{
	if (not StageEffects.IsValidIndex(StageIndex))
	{
		return;
	}
	FWarsawVaultProps::PlayOnce(*this, StageEffects[StageIndex], StageAttenuation, StageConcurrency);
}
