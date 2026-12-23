// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldScreenWall.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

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
	// Behind the plates, two per wing. More than the cover finder's point spacing (90 cm) apart, or it drops one.
	M_CoverStands = {
		FTransform(FRotator(0.f, -16.7f, 0.f), FVector(-130.f, -131.f, 0.f)),
		FTransform(FRotator(0.f, -16.7f, 0.f), FVector(-152.f, -221.f, 0.f)),
		FTransform(FRotator(0.f, 16.7f, 0.f), FVector(-130.f, 131.f, 0.f)),
		FTransform(FRotator(0.f, 16.7f, 0.f), FVector(-152.f, 221.f, 0.f)),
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
	NetCopy_ShowBuilt();
	RegisterTrenchCover();
}

void AShieldScreenWall::NetCopy_ShowBuilt()
{
	if (bM_ShowWallMeshWhenBuilt && IsValid(WallMeshComponent))
	{
		WallMeshComponent->SetHiddenInGame(false);
	}
}

float AShieldScreenWall::GetBuildUpdateInterval() const
{
	return M_BuildStepSeconds > 0.f ? M_BuildStepSeconds : Super::GetBuildUpdateInterval();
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

void AShieldScreenWall::GetUsableCoverSockets(TArray<FRTSActorCoverSocket>& OutCoverSockets) const
{
	if (not bM_AreRaisedStandsUsable)
	{
		return;
	}
	if (M_CoverStands.Num() != M_StandApproaches.Num())
	{
		RTSFunctionLibrary::ReportError("Raised stands need one approach per cover stand: " + GetName());
		return;
	}
	for (int32 StandIndex = 0; StandIndex < M_CoverStands.Num(); ++StandIndex)
	{
		FRTSActorCoverSocket& CoverSocket = OutCoverSockets.AddDefaulted_GetRef();
		CoverSocket.SocketName = FName(*FString::Printf(
			ShieldScreenWallPrivate::CoverSocketNameFormat, StandIndex + 1));
		CoverSocket.WorldTransform = M_CoverStands[StandIndex] * GetActorTransform();
		CoverSocket.ApproachLocation = GetActorTransform().TransformPosition(M_StandApproaches[StandIndex]);
	}
}

void AShieldScreenWall::SetRaisedStandsUsable(const bool bAreUsable)
{
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverFinder =
		IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (bM_AreRaisedStandsUsable == bAreUsable || not IsValid(CoverFinder))
	{
		return;
	}
	bM_AreRaisedStandsUsable = bAreUsable;
	// Reads GetUsableCoverSockets again; an empty answer revokes the points.
	CoverFinder->RefreshCoverSocketsOfActor(this);
}

void AShieldScreenWall::RegisterTrenchCover()
{
	if (not M_StandApproaches.IsEmpty())
	{
		SetRaisedStandsUsable(true);
		return;
	}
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
	if (not M_StandApproaches.IsEmpty())
	{
		SetRaisedStandsUsable(false);
		return;
	}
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
