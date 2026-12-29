// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertCapturePost.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/Velbert/Guns/VelbertGunsProps.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertCapturePostConstants
{
	// More than any squad has.
	constexpr int32 LockedCaptureUnitsNeeded = 999;
	constexpr int32 DefaultCaptureUnitsNeeded = 2;
	constexpr float DefaultCaptureSeconds = 15.f;
	// Shells leave holes, but the mission needs the post: it never falls.
	constexpr float PostHealth = 1.0e7f;
}

AVelbertCapturePost::AVelbertCapturePost(const FObjectInitializer& ObjectInitializer)
	: ACaptureActor(ObjectInitializer)
{
	PostRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PostRoot"));
	SetRootComponent(PostRoot);
	BodyMesh = FWarsawVaultProps::CreateMesh(*this, PostRoot, TEXT("BodyMesh"));
	BanksMesh = FWarsawVaultProps::CreateMesh(*this, PostRoot, TEXT("BanksMesh"));
	ShieldMesh = FWarsawVaultProps::CreateMesh(*this, PostRoot, TEXT("ShieldMesh"));
	OursMesh = FWarsawVaultProps::CreateMesh(*this, PostRoot, TEXT("OursMesh"));
	DoorLamp = FVelbertGunsProps::CreateLamp(*this, PostRoot, TEXT("DoorLamp"));
	RoomLamp = FVelbertGunsProps::CreateLamp(*this, PostRoot, TEXT("RoomLamp"));
	FWarsawVaultProps::CreateNavBoxes(*this, PostRoot, NavBoxes);

	Health = VelbertCapturePostConstants::PostHealth;
	CaptureSettings.AmountCaptureUnitsNeeded = VelbertCapturePostConstants::DefaultCaptureUnitsNeeded;
	CaptureSettings.CaptureDuration = VelbertCapturePostConstants::DefaultCaptureSeconds;
	CaptureProgressText = NSLOCTEXT("Velbert", "CapturePost", "Taking the post...");
}

void AVelbertCapturePost::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	SetupCollision();
	ShowState();
}

void AVelbertCapturePost::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	SetupCollision();
	ShowState();
}

void AVelbertCapturePost::BeginPlay()
{
	Super::BeginPlay();
	SetupCollision();
	SetupCaptureLocations(BodyMesh, EntranceSocketFilter);
	KeepHolesAtZeroHealth();
	// A checkpoint may have set the state before this.
	ShowState();
}

void AVelbertCapturePost::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_CaptureDoneTimer);
	Super::EndPlay(EndPlayReason);
}

void AVelbertCapturePost::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State != static_cast<int32>(EVelbertPostState::Shield) && State != static_cast<int32>(EVelbertPostState::Ours))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Velbert post %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertPostState NewState = static_cast<EVelbertPostState>(State);
	if (NewState == M_State)
	{
		return;
	}
	M_State = NewState;
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CaptureDoneTimer);
	}
	bM_IsCaptureLocked = M_State == EVelbertPostState::Ours;
	ShowState();
}

int32 AVelbertCapturePost::GetCaptureUnitAmountNeeded() const
{
	return bM_IsCaptureLocked ? VelbertCapturePostConstants::LockedCaptureUnitsNeeded : Super::GetCaptureUnitAmountNeeded();
}

void AVelbertCapturePost::OnCaptureByPlayer(const int32 Player)
{
	// A client starts no capture: the capture and its result come from the host.
	if (bM_IsCaptureLocked || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	bM_IsCaptureLocked = true;
	Super::OnCaptureByPlayer(Player);
	if (CaptureSettings.CaptureDuration <= 0.f)
	{
		OnCaptureDone(Player);
		return;
	}
	constexpr bool bLoop = false;
	GetWorldTimerManager().SetTimer(M_CaptureDoneTimer, FTimerDelegate::CreateUObject(this, &AVelbertCapturePost::OnCaptureDone, Player),
	                                CaptureSettings.CaptureDuration, bLoop);
}

void AVelbertCapturePost::OnCaptureDone(const int32 Player)
{
	constexpr bool bInstant = false;
	Execute_SetVelbertState(this, static_cast<int32>(EVelbertPostState::Ours), bInstant);
	OnPostCaptured.Broadcast(this, Player);
}

void AVelbertCapturePost::SetupCollision() const
{
	if (IsValid(BodyMesh))
	{
		constexpr bool bOverlapTanks = false;
		FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(BodyMesh, bOverlapTanks);
		BodyMesh->SetCanEverAffectNavigation(false);
	}
	if (IsValid(BanksMesh))
	{
		BanksMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AVelbertCapturePost::ShowState() const
{
	const bool bIsOurs = M_State == EVelbertPostState::Ours;
	FVelbertGunsProps::ShowPart(ShieldMesh, not bIsOurs);
	FVelbertGunsProps::ShowPart(OursMesh, bIsOurs);
	FVelbertGunsProps::SetLampLit(DoorLamp, bIsOurs);
	FVelbertGunsProps::SetLampLit(RoomLamp, bIsOurs);
}

void AVelbertCapturePost::KeepHolesAtZeroHealth() const
{
	TInlineComponentArray<UWallHoleDamageComponent*> HoleComponents(this);
	for (UWallHoleDamageComponent* const HoleComponent : HoleComponents)
	{
		constexpr bool bKeep = true;
		HoleComponent->SetKeepDamageOnOwnerDeath(bKeep);
	}
}
