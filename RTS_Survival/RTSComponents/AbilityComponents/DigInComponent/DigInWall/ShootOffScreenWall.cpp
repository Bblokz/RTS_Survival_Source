// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShootOffScreenWall.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/FoldingWingRowComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace ShootOffScreenWallPrivate
{
	constexpr TCHAR CollisionTagFormat[] = TEXT("WingScreen%d");
	const TCHAR* const CollisionTagStart = TEXT("WingScreen");
	// "cargo" is the name part the cover finder reads as trench cover (ERTSCoverType::TrenchStandUp).
	constexpr TCHAR CoverSocketNameFormat[] = TEXT("cargo_%d");
	constexpr bool bSnapSoldiersToStands = true;

	bool GetIsPlateMesh(const UStaticMeshComponent& Mesh)
	{
		return Mesh.ComponentTags.ContainsByPredicate([](const FName& Tag)
		{
			return Tag.ToString().StartsWith(CollisionTagStart);
		});
	}
}

AScreenWingCoverAnchor::AScreenWingCoverAnchor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AShootOffScreenWall::AShootOffScreenWall(const FObjectInitializer& ObjectInitializer):
	Super(ObjectInitializer)
{
}

void AShootOffScreenWall::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PostInitializeComponents_FindUntaggedWallMesh();
	// Here and not in StartBuildingWall: the clients' copies never run that.
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh != WallMeshComponent)
		{
			Mesh->SetHiddenInGame(true);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

void AShootOffScreenWall::PostInitializeComponents_FindUntaggedWallMesh()
{
	if (not IsValid(WallMeshComponent) || not ShootOffScreenWallPrivate::GetIsPlateMesh(*WallMeshComponent))
	{
		return;
	}
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh) && not ShootOffScreenWallPrivate::GetIsPlateMesh(*Mesh))
		{
			WallMeshComponent = Mesh;
			WallMeshComponent->SetHiddenInGame(true);
			return;
		}
	}
	RTSFunctionLibrary::ReportError("AShootOffScreenWall: needs one static mesh without a WingScreen tag on " + GetName());
}

void AShootOffScreenWall::StartBuildingWall(const float NewMaxHealth, const float BuildTime, const uint8 OwningPlayer,
                                            UDigInComponent* OwningDigInComponent, const FVector& ScalingFactor)
{
	Super::StartBuildingWall(NewMaxHealth, BuildTime, OwningPlayer, OwningDigInComponent, ScalingFactor);
	if (not IsUnitAlive())
	{
		return;
	}
	M_WingRow = UFoldingWingRowComponent::FindDigInRow(GetOwner());
	if (not GetIsValidWingRow())
	{
		DestroyWall();
		return;
	}
	M_ScreenWings.SetNum(M_WingRow->GetWings().Num());
	FindScreenCollision(OwningPlayer);
	M_WingIntactHandle = M_WingRow->GetOnWingIntactChanged().AddUObject(
		this, &AShootOffScreenWall::OnWingIntactChanged);
}

bool AShootOffScreenWall::GetIsValidWingRow() const
{
	if (M_WingRow.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, "M_WingRow", "AShootOffScreenWall::GetIsValidWingRow", this);
	return false;
}

void AShootOffScreenWall::FindScreenCollision(const uint8 OwningPlayer)
{
	for (int32 WingIndex = 0; WingIndex < M_ScreenWings.Num(); ++WingIndex)
	{
		const FName CollisionTag(*FString::Printf(ShootOffScreenWallPrivate::CollisionTagFormat, WingIndex));
		UStaticMeshComponent* const Collision = FindComponentByTag<UStaticMeshComponent>(CollisionTag);
		if (not IsValid(Collision))
		{
			RTSFunctionLibrary::ReportError("AShootOffScreenWall: no mesh with tag " + CollisionTag.ToString()
				+ " on " + GetName());
			continue;
		}
		FRTS_CollisionSetup::SetupWallActorMeshCollision(Collision, true, OwningPlayer);
		// The wings are still swinging: nothing stands there yet that could stop a shot.
		Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Collision->SetHiddenInGame(true);
		M_ScreenWings[WingIndex].Collision = Collision;
	}
}

void AShootOffScreenWall::OnWallBuilt()
{
	bM_IsBuilt = true;
	if (GetIsValidHealthComponent() && not M_ScreenWings.IsEmpty())
	{
		M_HealthPerWing = HealthComponent->GetMaxHealth() / M_ScreenWings.Num();
	}
	// Registers the cover through RegisterTrenchCover below.
	Super::OnWallBuilt();
	if (IsValid(WallMeshComponent))
	{
		// The plates' own meshes stop the shots; this one only satisfies ADigInWall.
		WallMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (not GetHasStandingWing())
	{
		// Every plate was shot off before or while opening.
		DestroyWall();
		return;
	}
	ShowSummedHealth();
}

void AShootOffScreenWall::RegisterTrenchCover()
{
	if (not GetIsValidWingRow())
	{
		return;
	}
	for (int32 WingIndex = 0; WingIndex < M_ScreenWings.Num(); ++WingIndex)
	{
		if (M_WingRow->GetIsWingIntact(WingIndex))
		{
			RaiseWing(WingIndex);
		}
	}
}

void AShootOffScreenWall::RemoveTrenchCover()
{
	for (FScreenWing& Wing : M_ScreenWings)
	{
		RevokeWingCover(Wing);
	}
}

void AShootOffScreenWall::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_WingRow.IsValid())
	{
		M_WingRow->GetOnWingIntactChanged().Remove(M_WingIntactHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AShootOffScreenWall::OnWingIntactChanged(const int32 WingIndex, const bool bIsIntact)
{
	// While the plates swing out there is no cover yet; OnWallBuilt reads which plates are left.
	if (not bM_IsBuilt || not IsUnitAlive() || not M_ScreenWings.IsValidIndex(WingIndex))
	{
		return;
	}
	if (bIsIntact)
	{
		// Repaired while deployed.
		RaiseWing(WingIndex);
		ShowSummedHealth();
		return;
	}
	DropWing(WingIndex);
	if (not GetHasStandingWing())
	{
		DestroyWall();
		return;
	}
	ShowSummedHealth();
}

void AShootOffScreenWall::RaiseWing(const int32 WingIndex)
{
	FScreenWing& Wing = M_ScreenWings[WingIndex];
	if (Wing.bIsStanding)
	{
		return;
	}
	Wing.bIsStanding = true;
	Wing.Health = M_HealthPerWing;
	if (IsValid(Wing.Collision))
	{
		Wing.Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	RegisterWingCover(WingIndex);
}

void AShootOffScreenWall::DropWing(const int32 WingIndex)
{
	FScreenWing& Wing = M_ScreenWings[WingIndex];
	if (not Wing.bIsStanding)
	{
		return;
	}
	Wing.bIsStanding = false;
	Wing.Health = 0.f;
	RevokeWingCover(Wing);
	if (IsValid(Wing.Collision))
	{
		Wing.Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AShootOffScreenWall::RegisterWingCover(const int32 WingIndex)
{
	UWorld* const World = GetWorld();
	URTSCoverFinderWorldSubsystem* const CoverFinder =
		IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (not IsValid(CoverFinder) || not GetIsValidWingRow())
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AScreenWingCoverAnchor* const Anchor =
		World->SpawnActor<AScreenWingCoverAnchor>(GetActorLocation(), GetActorRotation(), SpawnParameters);
	if (not IsValid(Anchor))
	{
		RTSFunctionLibrary::ReportError("AShootOffScreenWall: no cover anchor spawned for " + GetName());
		return;
	}
	TArray<FRTSSpawnedCoverSocket> CoverSockets;
	for (const FTransform& Stand : M_WingRow->GetWings()[WingIndex].CoverStands)
	{
		FRTSSpawnedCoverSocket& CoverSocket = CoverSockets.AddDefaulted_GetRef();
		CoverSocket.SocketName = FName(*FString::Printf(
			ShootOffScreenWallPrivate::CoverSocketNameFormat, CoverSockets.Num()));
		CoverSocket.WorldTransform = Stand * M_WingRow->GetOwner()->GetActorTransform();
	}
	M_ScreenWings[WingIndex].CoverAnchor = Anchor;
	CoverFinder->RegisterSocketCoverOfSpawnedActor(
		Anchor, CoverSockets, ShootOffScreenWallPrivate::bSnapSoldiersToStands);
}

void AShootOffScreenWall::RevokeWingCover(FScreenWing& Wing)
{
	AScreenWingCoverAnchor* const Anchor = Wing.CoverAnchor;
	Wing.CoverAnchor = nullptr;
	if (not IsValid(Anchor))
	{
		return;
	}
	const UWorld* const World = GetWorld();
	URTSCoverFinderWorldSubsystem* const CoverFinder =
		IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (IsValid(CoverFinder))
	{
		// Registering an empty list is what revokes the points and sends the soldiers away; unregistering alone does not.
		CoverFinder->RegisterSocketCoverOfSpawnedActor(Anchor, TArray<FRTSSpawnedCoverSocket>());
		CoverFinder->UnregisterSocketCoverOfActor(Anchor);
	}
	Anchor->Destroy();
}

float AShootOffScreenWall::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                                      AController* EventInstigator, AActor* DamageCauser)
{
	if (not bM_IsBuilt || not GetHasStandingWing())
	{
		return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}
	// Same guard and return values as AHPActorObjectsMaster::TakeDamage: 1 alive, 0 when this hit killed it.
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return 1.f;
	}
	GotHit(DamageEvent);
	FVector HitLocation = FVector::ZeroVector;
	FVector ShotDirection = FVector::ZeroVector;
	bool bIsDirectHit = false;
	const bool bHasLocation = WallDamageShared::ResolveHitLocation(
		DamageEvent, DamageCauser, HitLocation, ShotDirection, bIsDirectHit);
	const int32 WingIndex =
		bHasLocation && GetIsValidWingRow() ? M_WingRow->FindIntactWingClosestTo(HitLocation) : INDEX_NONE;
	if (WingIndex == INDEX_NONE)
	{
		DamageAllWings(DamageAmount);
	}
	else
	{
		DamageWing(WingIndex, DamageAmount);
	}
	return IsUnitAlive() ? 1.f : 0.f;
}

void AShootOffScreenWall::DamageWing(const int32 WingIndex, const float DamageAmount)
{
	if (not GetIsWingStanding(WingIndex))
	{
		return;
	}
	FScreenWing& Wing = M_ScreenWings[WingIndex];
	Wing.Health = FMath::Max(0.f, Wing.Health - DamageAmount);
	if (Wing.Health > 0.f)
	{
		ShowSummedHealth();
		return;
	}
	if (GetIsValidWingRow())
	{
		// Comes back through OnWingIntactChanged, which drops the plate and ends an empty screen.
		M_WingRow->KnockOffWing(WingIndex);
	}
	if (GetIsWingStanding(WingIndex))
	{
		// The armour refused (a wing without a panel): the plate must not outlive its health.
		OnWingIntactChanged(WingIndex, false);
	}
}

void AShootOffScreenWall::DamageAllWings(const float DamageAmount)
{
	int32 StandingWings = 0;
	for (const FScreenWing& Wing : M_ScreenWings)
	{
		StandingWings += Wing.bIsStanding ? 1 : 0;
	}
	if (StandingWings == 0)
	{
		return;
	}
	for (int32 WingIndex = 0; WingIndex < M_ScreenWings.Num(); ++WingIndex)
	{
		DamageWing(WingIndex, DamageAmount / StandingWings);
	}
}

void AShootOffScreenWall::ShowSummedHealth() const
{
	if (not GetIsValidHealthComponent())
	{
		return;
	}
	float SummedHealth = 0.f;
	for (const FScreenWing& Wing : M_ScreenWings)
	{
		SummedHealth += Wing.Health;
	}
	HealthComponent->SetCurrentHealth(SummedHealth);
}

bool AShootOffScreenWall::GetIsWingStanding(const int32 WingIndex) const
{
	return M_ScreenWings.IsValidIndex(WingIndex) && M_ScreenWings[WingIndex].bIsStanding;
}

bool AShootOffScreenWall::GetHasStandingWing() const
{
	return M_ScreenWings.ContainsByPredicate([](const FScreenWing& Wing) { return Wing.bIsStanding; });
}
