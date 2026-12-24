// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RollingShield.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RollingShieldConstants
{
	// "cargo" in the name makes it trench cover, the kind the Zaslon screen uses.
	constexpr TCHAR CoverSocketNameFormat[] = TEXT("cargo_%d");
	constexpr bool bSnapSoldiersToStands = true;
	constexpr float MinimumHealth = 1.f;
}

ARollingShield::ARollingShield(const FObjectInitializer& ObjectInitializer)
	: AHPActorObjectsMaster(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bDoNotUseRTSComponent = true;
}

void ARollingShield::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	M_ShieldMesh = FindComponentByClass<UStaticMeshComponent>();
	(void)GetIsValidShieldMesh();
}

void ARollingShield::InitRollingShield(const float MaxHealth, const float CurrentHealth, const uint8 OwningPlayer)
{
	if (not GetIsValidShieldMesh() || not GetIsValidHealthComponent())
	{
		return;
	}
	FRTS_CollisionSetup::SetupWallActorMeshCollision(M_ShieldMesh, true, OwningPlayer);
	HealthComponent->SetMaxHealth(MaxHealth);
	HealthComponent->SetCurrentHealth(FMath::Clamp(CurrentHealth, RollingShieldConstants::MinimumHealth, MaxHealth));
	RegisterCover();
}

void ARollingShield::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveCover();
	Super::EndPlay(EndPlayReason);
}

void ARollingShield::NetCopy_PlayDeath(const FRTSNetDeathLook&, const float)
{
	SetUnitDying();
	SetActorEnableCollision(false);
	BP_OnUnitDies();
}

void ARollingShield::TakeUp()
{
	RemoveCover();
	Destroy();
}

float ARollingShield::GetShieldHealth() const
{
	if (not GetIsValidHealthComponent())
	{
		return 0.f;
	}
	return HealthComponent->GetCurrentHealth();
}

void ARollingShield::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// Same order as ADigInWall::UnitDies, so a guest sees the shield fall too.
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld()))
	{
		FRTSNetDeathLook Look;
		Look.Flags = static_cast<uint8>(DeathType);
		FRTSNetEventNotes::NoteDeath(*this, Look);
	}
	SetUnitDying();
	SetActorEnableCollision(false);
	RemoveCover();
	OnUnitDies.Broadcast();
	BP_OnUnitDies();
}

bool ARollingShield::GetIsValidShieldMesh() const
{
	if (IsValid(M_ShieldMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_ShieldMesh", "GetIsValidShieldMesh", this);
	return false;
}

void ARollingShield::RegisterCover()
{
	UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverFinder = World ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (not IsValid(CoverFinder))
	{
		return;
	}
	TArray<FRTSSpawnedCoverSocket> CoverSockets;
	for (int32 StandIndex = 0; StandIndex < M_StandOffsets.Num(); ++StandIndex)
	{
		FRTSSpawnedCoverSocket& CoverSocket = CoverSockets.AddDefaulted_GetRef();
		CoverSocket.SocketName = FName(*FString::Printf(RollingShieldConstants::CoverSocketNameFormat, StandIndex + 1));
		CoverSocket.WorldTransform = M_StandOffsets[StandIndex] * GetActorTransform();
	}
	CoverFinder->RegisterSocketCoverOfSpawnedActor(
		this, CoverSockets, RollingShieldConstants::bSnapSoldiersToStands);
	bM_HasRegisteredCover = true;
}

void ARollingShield::RemoveCover()
{
	if (not bM_HasRegisteredCover)
	{
		return;
	}
	bM_HasRegisteredCover = false;
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverFinder = World ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (not IsValid(CoverFinder))
	{
		return;
	}
	// Registering an empty list is what revokes the points; unregistering alone does not.
	CoverFinder->RegisterSocketCoverOfSpawnedActor(this, TArray<FRTSSpawnedCoverSocket>());
	CoverFinder->UnregisterSocketCoverOfActor(this);
}
