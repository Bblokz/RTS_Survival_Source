// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertGunPlace.h"

#include "NavAreas/NavArea_Null.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Environment/Velbert/Guns/VelbertGunsProps.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertGunPlaceConstants
{
	// Every piece of wall round three pads needs its own turned box.
	constexpr int32 MaxNavBoxes = 48;
}

AVelbertGunPlace::AVelbertGunPlace(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PlaceRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PlaceRoot"));
	SetRootComponent(PlaceRoot);
	BaseMesh = FWarsawVaultProps::CreateMesh(*this, PlaceRoot, TEXT("BaseMesh"));
	BanksMesh = FWarsawVaultProps::CreateMesh(*this, PlaceRoot, TEXT("BanksMesh"));
	SoundMesh = FWarsawVaultProps::CreateMesh(*this, PlaceRoot, TEXT("SoundMesh"));
	EmptyMesh = FWarsawVaultProps::CreateMesh(*this, PlaceRoot, TEXT("EmptyMesh"));
	InUseMesh = FWarsawVaultProps::CreateMesh(*this, PlaceRoot, TEXT("InUseMesh"));
	DestroyedMesh = FWarsawVaultProps::CreateMesh(*this, PlaceRoot, TEXT("DestroyedMesh"));
	StoreLamp = FVelbertGunsProps::CreateLamp(*this, PlaceRoot, TEXT("StoreLamp"));
	TableLamp = FVelbertGunsProps::CreateLamp(*this, PlaceRoot, TEXT("TableLamp"));
	for (int32 Index = 0; Index < VelbertGunPlaceConstants::MaxNavBoxes; ++Index)
	{
		UBoxComponent* const Box = CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("NavBlock%d"), Index));
		Box->SetupAttachment(PlaceRoot);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		Box->bDynamicObstacle = true;
		Box->SetAreaClassOverride(UNavArea_Null::StaticClass());
		Box->SetVisibility(false);
		Box->SetHiddenInGame(true);
		NavBoxes.Add(Box);
	}
}

void AVelbertGunPlace::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyLook();
}

void AVelbertGunPlace::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ApplyLook();
}

void AVelbertGunPlace::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertGunPlaceState::Empty) || State > static_cast<int32>(EVelbertGunPlaceState::Destroyed))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Gun place %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertGunPlaceState NewState = static_cast<EVelbertGunPlaceState>(State);
	if (NewState == M_State)
	{
		return;
	}
	M_State = NewState;
	ShowState();
}

TArray<FTransform> AVelbertGunPlace::GetPadTransforms() const
{
	TArray<FTransform> Pads;
	for (const FTransform& Pad : PadsInPlaceSpace)
	{
		Pads.Add(Pad * GetActorTransform());
	}
	return Pads;
}

void AVelbertGunPlace::ApplyLook()
{
	if (NavBlocks.Num() > NavBoxes.Num())
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Gun place %s has %d navigation blocks, only %d fit."), *GetName(),
		                                                NavBlocks.Num(), NavBoxes.Num()));
	}
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	FVelbertGunsProps::ShowPart(BaseMesh, true);
	if (IsValid(BanksMesh))
	{
		BanksMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	ShowState();
}

void AVelbertGunPlace::ShowState() const
{
	const bool bIsInUse = M_State == EVelbertGunPlaceState::InUse;
	FVelbertGunsProps::ShowPart(SoundMesh, M_State != EVelbertGunPlaceState::Destroyed);
	FVelbertGunsProps::ShowPart(EmptyMesh, M_State == EVelbertGunPlaceState::Empty);
	FVelbertGunsProps::ShowPart(InUseMesh, bIsInUse);
	FVelbertGunsProps::ShowPart(DestroyedMesh, M_State == EVelbertGunPlaceState::Destroyed);
	FVelbertGunsProps::SetLampLit(StoreLamp, bIsInUse);
	FVelbertGunsProps::SetLampLit(TableLamp, bIsInUse);
}
