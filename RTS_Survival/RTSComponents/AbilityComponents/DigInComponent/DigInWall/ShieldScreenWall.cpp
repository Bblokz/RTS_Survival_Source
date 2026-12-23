// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldScreenWall.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

namespace ShieldScreenWallPrivate
{
	// "cargo" is the name part the cover finder reads as trench cover (ERTSCoverType::TrenchStandUp).
	constexpr TCHAR CoverSocketNameFormat[] = TEXT("cargo_%d");
	// The soldier is put exactly on the stand; the walkable spot next to it may lie outside the hull's nav area.
	constexpr bool bSnapSoldiersToStands = true;
}

AShieldScreenWall::AShieldScreenWall(const FObjectInitializer& ObjectInitializer):
	Super(ObjectInitializer)
{
	// data/zaslon.json, cover_ue_cm: 75 cm behind the plates, two per wing, 66 cm apart.
	M_CoverStands = {
		FTransform(FRotator(0.f, -16.7f, 0.f), FVector(-130.5f, -150.f, 0.f)),
		FTransform(FRotator(0.f, -16.7f, 0.f), FVector(-149.5f, -213.2f, 0.f)),
		FTransform(FRotator(0.f, 16.7f, 0.f), FVector(-130.5f, 150.f, 0.f)),
		FTransform(FRotator(0.f, 16.7f, 0.f), FVector(-149.5f, 213.2f, 0.f)),
	};
}

void AShieldScreenWall::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (not IsValid(WallMeshComponent))
	{
		return;
	}
	// Here and not in StartBuildingWall: the clients' copies never run that.
	WallMeshComponent->SetHiddenInGame(true);
}

void AShieldScreenWall::StartBuildingWall(const float NewMaxHealth, const float BuildTime, const uint8 OwningPlayer,
                                          UDigInComponent* OwningDigInComponent, const FVector& ScalingFactor)
{
	Super::StartBuildingWall(NewMaxHealth, BuildTime, OwningPlayer, OwningDigInComponent, ScalingFactor);
	if (not IsUnitAlive() || not IsValid(WallMeshComponent))
	{
		return;
	}
	// The wings are still swinging: nothing stands there yet that could stop a shot.
	WallMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ListenForOwnerChange();
}

void AShieldScreenWall::OnWallBuilt()
{
	Super::OnWallBuilt();
	if (IsValid(WallMeshComponent))
	{
		WallMeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	RegisterTrenchCover();
}

void AShieldScreenWall::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive())
	{
		return;
	}
	// Before Super: the Blueprint destroys the actor there.
	RemoveTrenchCover();
	Super::UnitDies(DeathType);
}

void AShieldScreenWall::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		RemoveTrenchCover();
	}
	Super::EndPlay(EndPlayReason);
}

void AShieldScreenWall::RegisterTrenchCover()
{
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverFinder =
		IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (not IsValid(CoverFinder))
	{
		return;
	}
	TArray<FRTSSpawnedCoverSocket> CoverSockets;
	CoverSockets.Reserve(M_CoverStands.Num());
	for (const FTransform& Stand : M_CoverStands)
	{
		FRTSSpawnedCoverSocket& CoverSocket = CoverSockets.AddDefaulted_GetRef();
		CoverSocket.SocketName = FName(*FString::Printf(
			ShieldScreenWallPrivate::CoverSocketNameFormat, CoverSockets.Num()));
		CoverSocket.WorldTransform = Stand * GetActorTransform();
	}
	CoverFinder->RegisterSocketCoverOfSpawnedActor(
		this, CoverSockets, ShieldScreenWallPrivate::bSnapSoldiersToStands);
}

void AShieldScreenWall::RemoveTrenchCover()
{
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverFinder =
		IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (not IsValid(CoverFinder))
	{
		return;
	}
	// Registering an empty list is what revokes the old points; unregistering alone does not.
	CoverFinder->RegisterSocketCoverOfSpawnedActor(this, TArray<FRTSSpawnedCoverSocket>());
	CoverFinder->UnregisterSocketCoverOfActor(this);
}

void AShieldScreenWall::ListenForOwnerChange()
{
	const AActor* Vehicle = GetOwner();
	URTSComponent* VehicleRTSComponent = IsValid(Vehicle) ? Vehicle->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(VehicleRTSComponent))
	{
		return;
	}
	VehicleRTSComponent->OnOwningPlayerChanged.AddUObject(this, &AShieldScreenWall::OnVehicleOwnerChanged);
}

void AShieldScreenWall::OnVehicleOwnerChanged(const uint8 OldOwner, const uint8 NewOwner)
{
	if (OldOwner == NewOwner)
	{
		return;
	}
	// As when it is shot off: the component then makes the vehicle fold in under its new owner.
	DestroyWall();
}
