// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedBayWreck.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailMedBaySettings.h"
#include "TimerManager.h"

namespace ShieldRailMedBayWreckPrivate
{
	constexpr float LookSeconds = 1.f;
	constexpr double SamePlaceCentimetres = 200.0;
	constexpr float FireShare = 0.7f;
}

AShieldRailMedBayWreck::AShieldRailMedBayWreck()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wreck"));
	M_Mesh->SetMobility(EComponentMobility::Movable);
	// The place has to stay free for a new bay.
	M_Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Mesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_Mesh);
}

AShieldRailMedBayWreck* AShieldRailMedBayWreck::Leave(UWorld& World, const FTransform& Place)
{
	const UShieldRailMedBaySettings& Settings = *GetDefault<UShieldRailMedBaySettings>();
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailMedBayWreck* Wreck = World.SpawnActor<AShieldRailMedBayWreck>(StaticClass(), Place, Parameters);
	if (not IsValid(Wreck))
	{
		return nullptr;
	}
	Wreck->M_Mesh->SetStaticMesh(Settings.Wreck.LoadSynchronous());
	Wreck->SetLifeSpan(Settings.WreckSeconds);
	Wreck->Burn();
	World.GetTimerManager().SetTimer(Wreck->M_LookTimer, Wreck, &AShieldRailMedBayWreck::LookWhetherBuiltOver,
	                                 ShieldRailMedBayWreckPrivate::LookSeconds, true);
	return Wreck;
}

void AShieldRailMedBayWreck::Burn() const
{
	const FTransform Place = GetActorTransform();
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	if (UGameExplosionsManager* Explosions = IsValid(GameState) ? GameState->GetGameExplosionManager() : nullptr)
	{
		Explosions->SpawnRTSExplosionAtLocation(
			ERTS_ExplosionType::Medium, Place.TransformPositionNoScale(FVector(-200.0, 0.0, 100.0)), true);
	}
	if (URTSFireSubsystem* Fires = GetWorld()->GetSubsystem<URTSFireSubsystem>())
	{
		const float Seconds = GetDefault<UShieldRailMedBaySettings>()->WreckSeconds
			* ShieldRailMedBayWreckPrivate::FireShare;
		Fires->SpawnFireAtLocation(ERTSFireType::Medium, Seconds, Place.TransformPositionNoScale(FVector(-190.0, 0.0, 60.0)),
		                           FVector(1.2), FRTSFireEffectParams());
	}
}

void AShieldRailMedBayWreck::LookWhetherBuiltOver()
{
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		const bool bIsHere = FVector::Dist2D(Building->GetActorLocation(), GetActorLocation())
			< ShieldRailMedBayWreckPrivate::SamePlaceCentimetres;
		const UStaticMeshComponent* Mesh = Building->GetBuildingMeshComponent();
		if (bIsHere && RTSFunctionLibrary::RTSIsValid(*Building) && Building->GetIsStanding() && IsValid(Mesh)
			&& IsValid(Mesh->GetStaticMesh()))
		{
			Destroy();
			return;
		}
	}
}
