// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWorksWreck.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailWorksSettings.h"
#include "TimerManager.h"

namespace ShieldRailWorksWreckPrivate
{
	constexpr float LookSeconds = 1.f;
	constexpr double SamePlaceCentimetres = 500.0;
	constexpr float FireShare = 0.7f;
	constexpr float BetweenExplosions = 0.25f;
	const FVector FireScale(1.4);
	const FVector Explosions[] = {
		FVector(-450.0, -250.0, 250.0), FVector(-600.0, 350.0, 300.0), FVector(350.0, 420.0, 120.0), FVector(450.0, -350.0, 120.0)
	};
}

AShieldRailWorksWreck::AShieldRailWorksWreck()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wreck"));
	M_Mesh->SetMobility(EComponentMobility::Movable);
	// The plate has to stay free for a new building.
	M_Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Mesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_Mesh);
}

AShieldRailWorksWreck* AShieldRailWorksWreck::Leave(UWorld& World, const FTransform& Place, UStaticMesh* Mesh)
{
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailWorksWreck* Wreck = World.SpawnActor<AShieldRailWorksWreck>(StaticClass(), Place, Parameters);
	if (not IsValid(Wreck))
	{
		return nullptr;
	}
	Wreck->M_Mesh->SetStaticMesh(Mesh);
	Wreck->SetLifeSpan(GetDefault<UShieldRailWorksSettings>()->WreckSeconds);
	Wreck->Burn();
	World.GetTimerManager().SetTimer(Wreck->M_LookTimer, Wreck, &AShieldRailWorksWreck::LookWhetherBuiltOver,
	                                 ShieldRailWorksWreckPrivate::LookSeconds, true);
	return Wreck;
}

void AShieldRailWorksWreck::Burn() const
{
	using namespace ShieldRailWorksWreckPrivate;
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	UGameExplosionsManager* Manager = IsValid(GameState) ? GameState->GetGameExplosionManager() : nullptr;
	URTSFireSubsystem* Fires = GetWorld()->GetSubsystem<URTSFireSubsystem>();
	const float FireSeconds = GetDefault<UShieldRailWorksSettings>()->WreckSeconds * FireShare;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Explosions); ++Index)
	{
		const FVector Place = GetActorTransform().TransformPositionNoScale(Explosions[Index]);
		if (IsValid(Manager))
		{
			Manager->SpawnRTSExplosionAtLocation(ERTS_ExplosionType::Medium, Place, Index == 0, BetweenExplosions * Index);
		}
		if (IsValid(Fires))
		{
			Fires->SpawnFireAtLocation(ERTSFireType::Medium, FireSeconds, Place - FVector(0.0, 0.0, 90.0), FireScale,
			                           FRTSFireEffectParams());
		}
	}
}

void AShieldRailWorksWreck::LookWhetherBuiltOver()
{
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		const bool bIsHere = FVector::Dist2D(Building->GetActorLocation(), GetActorLocation())
			< ShieldRailWorksWreckPrivate::SamePlaceCentimetres;
		if (bIsHere && RTSFunctionLibrary::RTSIsValid(*Building)
			&& Building->GetStatus() != EBuildingExpansionStatus::BXS_LookingForPlacement)
		{
			Destroy();
			return;
		}
	}
}
