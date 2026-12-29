// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairWreck.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailRepairSettings.h"

namespace ShieldRailRepairWreckPrivate
{
	constexpr float LookSeconds = 1.f;
	constexpr float FireSeconds = 25.f;
	// Another building this near stands on the same place.
	constexpr double SamePlace = 500.0;
	const FVector Explosions[] = {FVector(-450.0, -470.0, 200.0), FVector(0.0, 0.0, 250.0), FVector(200.0, 420.0, 150.0)};
	const FVector FireScale(1.3);
}

AShieldRailRepairWreck::AShieldRailRepairWreck()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wreck"));
	M_Mesh->SetMobility(EComponentMobility::Movable);
	M_Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Mesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_Mesh);
}

AShieldRailRepairWreck* AShieldRailRepairWreck::BlowUp(UWorld& World, const FTransform& Place)
{
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailRepairWreck* Wreck = World.SpawnActor<AShieldRailRepairWreck>(StaticClass(), Place, Parameters);
	if (IsValid(Wreck))
	{
		Wreck->M_Mesh->SetStaticMesh(GetDefault<UShieldRailRepairSettings>()->Wreck.LoadSynchronous());
		Wreck->Burn();
	}
	return Wreck;
}

void AShieldRailRepairWreck::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(GetDefault<UShieldRailRepairSettings>()->WreckSeconds);
	GetWorldTimerManager().SetTimer(M_LookTimer, this, &AShieldRailRepairWreck::LookWhetherNeeded,
	                                ShieldRailRepairWreckPrivate::LookSeconds, true);
}

void AShieldRailRepairWreck::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_LookTimer);
	Super::EndPlay(EndPlayReason);
}

void AShieldRailRepairWreck::Burn() const
{
	using namespace ShieldRailRepairWreckPrivate;
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	UGameExplosionsManager* Manager = IsValid(GameState) ? GameState->GetGameExplosionManager() : nullptr;
	URTSFireSubsystem* Fires = GetWorld()->GetSubsystem<URTSFireSubsystem>();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Explosions); ++Index)
	{
		const FVector Place = GetActorTransform().TransformPositionNoScale(Explosions[Index]);
		if (IsValid(Manager))
		{
			Manager->SpawnRTSExplosionAtLocation(ERTS_ExplosionType::Medium, Place, Index == 0, 0.25f * Index);
		}
		if (IsValid(Fires))
		{
			Fires->SpawnFireAtLocation(
				ERTSFireType::Medium, FireSeconds, Place - FVector(0.0, 0.0, 100.0), FireScale, FRTSFireEffectParams());
		}
	}
}

void AShieldRailRepairWreck::LookWhetherNeeded()
{
	for (TActorIterator<ABuildingExpansion> It(GetWorld()); It; ++It)
	{
		if (RTSFunctionLibrary::RTSIsValid(*It) && It->GetStatus() != EBuildingExpansionStatus::BXS_LookingForPlacement
			&& FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < ShieldRailRepairWreckPrivate::SamePlace)
		{
			Destroy();
			return;
		}
	}
}
