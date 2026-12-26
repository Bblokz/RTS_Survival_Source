// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMagazineWreck.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldTypes.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "ShieldRailMagazineLayout.h"
#include "ShieldRailMagazineSettings.h"
#include "TimerManager.h"

namespace ShieldRailMagazineWreckPrivate
{
	constexpr float LookSeconds = 1.f;
	constexpr float SecondsBetweenShafts = 0.35f;
	// A column of fire is high and narrow.
	const FVector ColumnScale(2.2, 2.2, 5.0);
	const FVector HighestFireScale(1.5, 1.5, 3.0);
}

AShieldRailMagazineWreck::AShieldRailMagazineWreck()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wreck"));
	M_Mesh->SetMobility(EComponentMobility::Movable);
	// The place has to stay free for a new building.
	M_Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Mesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_Mesh);
}

AShieldRailMagazineWreck* AShieldRailMagazineWreck::BlowUp(
	AShieldRailBase& Base, const int32 RegionId, const FTransform& Place)
{
	UWorld* World = Base.GetWorld();
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailMagazineWreck* Wreck = IsValid(World)
		? World->SpawnActor<AShieldRailMagazineWreck>(StaticClass(), Place, Parameters)
		: nullptr;
	if (not IsValid(Wreck))
	{
		return nullptr;
	}
	Wreck->M_Base = &Base;
	Wreck->M_RegionId = RegionId;
	Wreck->M_Mesh->SetStaticMesh(GetDefault<UShieldRailMagazineSettings>()->Wreck.LoadSynchronous());
	Wreck->BurstShaft(0);
	for (int32 Shaft = 1; Shaft < ShieldRailMagazineLayout::KindCount; ++Shaft)
	{
		FTimerHandle Timer;
		World->GetTimerManager().SetTimer(
			Timer, FTimerDelegate::CreateUObject(Wreck, &AShieldRailMagazineWreck::BurstShaft, Shaft),
			Shaft * ShieldRailMagazineWreckPrivate::SecondsBetweenShafts, false);
	}
	return Wreck;
}

void AShieldRailMagazineWreck::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(M_LookTimer, this, &AShieldRailMagazineWreck::LookWhetherNeeded,
	                                ShieldRailMagazineWreckPrivate::LookSeconds, true);
}

void AShieldRailMagazineWreck::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_LookTimer);
	Super::EndPlay(EndPlayReason);
}

void AShieldRailMagazineWreck::BurstShaft(const int32 Shaft) const
{
	using namespace ShieldRailMagazineWreckPrivate;
	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	const FVector Hatch = GetActorTransform().TransformPositionNoScale(FVector(
		ShieldRailMagazineLayout::WellX[Shaft], ShieldRailMagazineLayout::WellY, ShieldRailMagazineLayout::PlateTop + 80.0));
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	if (UGameExplosionsManager* Explosions = IsValid(GameState) ? GameState->GetGameExplosionManager() : nullptr)
	{
		const FVector Above(0.0, 0.0, 350.0);
		Explosions->SpawnRTSExplosionAtLocation(ERTS_ExplosionType::Tank_Large, Hatch, true);
		Explosions->SpawnRTSExplosionAtLocation(ERTS_ExplosionType::Medium, Hatch + Above, false, 0.12f);
		Explosions->SpawnRTSExplosionAtLocation(ERTS_ExplosionType::Small, Hatch + Above * 2.0, false, 0.24f);
	}
	if (URTSFireSubsystem* Fires = GetWorld()->GetSubsystem<URTSFireSubsystem>())
	{
		Fires->SpawnFireAtLocation(
			ERTSFireType::AmmoCookOffInf, Settings.FireSeconds * 0.4f, Hatch, ColumnScale, FRTSFireEffectParams());
		Fires->SpawnFireAtLocation(
			ERTSFireType::Medium, Settings.FireSeconds, Hatch, HighestFireScale, FRTSFireEffectParams());
	}
	const int32 Player = M_Base.IsValid() ? M_Base->GetOwningPlayer() : 0;
	FRTS_AOE::DealDamageInRadiusAsync(
		const_cast<AShieldRailMagazineWreck*>(this), Hatch, Settings.BlastRadiusMetres * 100.f, Settings.BlastDamage, 1.f,
		ERTSDamageType::Kinetic, FAoeInstigator{Player, EAoeTargets::HostilesAndAllies}, EShieldDamageSource::AreaOfEffect);
}

void AShieldRailMagazineWreck::LookWhetherNeeded()
{
	const AShieldRailBase* Base = M_Base.Get();
	const bool bIsBuiltOver = IsValid(Base) && Base->GetTenants().ContainsByPredicate([this](const FShieldRailTenant& Tenant)
	{
		return Tenant.RegionId == M_RegionId && Tenant.Building.IsValid();
	});
	// A little later than the building itself, which takes a moment to go.
	const bool bIsYoung = GetGameTimeSinceCreation() < 10.f;
	if (not IsValid(Base) || Base->GetState().FindPlatform(M_RegionId) == nullptr || (bIsBuiltOver && not bIsYoung))
	{
		Destroy();
	}
}
