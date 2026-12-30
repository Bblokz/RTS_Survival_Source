// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Weapons/BulletStream/EmplacedDShK.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateMultiHitLaser.h"
#include "RTS_Survival/Weapons/WeaponAIState/WeaponAIState.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/MultiTraceWeapon/WeaponStateMultiTrace.h"
UHullWeaponComponent::UHullWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	bM_IsPendingTargetSearch = false;
}
void UHullWeaponComponent::SetOwningPlayer(const int32 PlayerIndex)
{
	// Weapon setup passes the owner of its init struct, which Blueprints may leave at 0: the weapon then fights for
	// the player of the unit it is mounted on.
	M_OwningPlayer = FRTSWeaponHelpers::ResolveWeaponOwningPlayer(PlayerIndex, GetOwner());
	M_TargetingData.InitTargetStruct(M_OwningPlayer, GetWorld());
}
void UHullWeaponComponent::SetTargetPreference(const ETargetPreference NewTargetPreference)
{
	if (TargetPreference == ETargetPreference::Aircraft)
	{
		// Special case used to identify that this turret can attack air; no change possible.	
		return;
	}
	TargetPreference = NewTargetPreference;
}
void UHullWeaponComponent::SetAutoEngageTargets(const bool bUseLastTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const ATankMaster* TankOwner = Cast<ATankMaster>(TurretOwner.GetObject());
	if ((IsValid(TankOwner) && TankOwner->GetHasMountedWeaponLock()) || GetIsEngagementBlockedByOwner())
	{
		return;
	}
	M_WeaponAIState = EWeaponAIState::AutoEngage;
	if (not bUseLastTarget)
	{
		M_TargetingData.ResetTarget();
	}
	AllWeaponsStopFire(false, false);
	InitiateAutoEngageTimers();
}
void UHullWeaponComponent::SetEngageSpecificTarget(AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const ATankMaster* TankOwner = Cast<ATankMaster>(TurretOwner.GetObject());
	if ((IsValid(TankOwner) && TankOwner->GetHasMountedWeaponLock()) || GetIsEngagementBlockedByOwner())
	{
		return;
	}
	if (Target && M_TargetingData.GetTargetActor() == Target)
	{
		// Already targeting this actor.
		return;
	}
	M_WeaponAIState = EWeaponAIState::AutoEngage;
	AllWeaponsStopFire(false, false);
	M_TargetingData.SetTargetActor(Target);
	InitiateSpecificEngageTimers();
}
void UHullWeaponComponent::SetEngageGroundLocation(const FVector& GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const ATankMaster* TankOwner = Cast<ATankMaster>(TurretOwner.GetObject());
	if ((IsValid(TankOwner) && TankOwner->GetHasMountedWeaponLock()) || GetIsEngagementBlockedByOwner())
	{
		return;
	}
	AllWeaponsStopFire(/*bStopReload*/false, /*bStopCoolDown*/false);
	M_WeaponAIState = EWeaponAIState::AutoEngage;
	// Push the ground aim into the target struct.
	M_TargetingData.SetTargetGround(GroundLocation);
	InitiateSpecificEngageTimers();
}
void UHullWeaponComponent::DisableHullWeapon()
{
	if (EnsureWorldIsValid() && M_WeaponSearchHandle.IsValid())
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	}
	DisableAllWeapons();
}
void UHullWeaponComponent::InitHullWeaponComponent(UMeshComponent* HullWeaponMesh, const FHullWeaponSettings Settings)
{
	if (not IsValid(HullWeaponMesh))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "HullMeshComponent", "InitHullWeaponComponent");
		return;
	}
	M_HullWeaponMesh = HullWeaponMesh;
	M_HullWeaponSettings = Settings;
	if (GetIsValidHullWeaponMesh())
	{
		// Store our current relative rotation (offset from parent socket). Often identity, which is fine.
		M_BaseRelativeQuat = M_HullWeaponMesh->GetRelativeTransform().GetRotation();
		bM_BaseInit = true;
		M_TargetDirectionVectorWorldSpace = M_HullWeaponMesh->GetForwardVector(); // default
	}
	FRTS_CollisionSetup::SetupCollisionForHullMountedWeapon(HullWeaponMesh);
}
void UHullWeaponComponent::BeginPlay()
{
	bM_NetHullWeaponComponentClient = FRTSNetRole::GetIsConnectedClient(*this);
	Super::BeginPlay();
	BeginPlay_InitTurretOwner(GetOwner());
	BeginPlay_BindToOwningPlayerChanges();
	BeginPlay_SetupCallbackToProjectileManager();
	BeginPlay_SetupGameUnitManager();
	BeginPlay_SetupMeshOrientationTimer();
}
void UHullWeaponComponent::OnWeaponAdded(const int32 WeaponIndex, UWeaponState* Weapon)
{
}
void UHullWeaponComponent::OnWeaponBehaviourChangesRange(const UWeaponState* ReportingWeaponState, const float NewRange)
{
	UpdateHullWeaponRangeBasedOnWeapons();
}
void UHullWeaponComponent::RegisterIgnoreActor(AActor* ActorToIgnore, const bool bRegister)
{
	if(not RTSFunctionLibrary::RTSIsValid(ActorToIgnore))
	{
		return;
	}
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->RegisterActorToIgnore(ActorToIgnore, bRegister);
	}
}
float UHullWeaponComponent::GetTurretYawLimit() const
{
	return M_HullWeaponSettings.MinMaxYaw.Y;
}
FVector& UHullWeaponComponent::GetFireDirection(const int32 WeaponIndex)
{
	return M_TargetDirectionVectorWorldSpace;
}
FVector& UHullWeaponComponent::GetTargetLocation(const int32 WeaponIndex)
{
	return M_TargetingData.GetActiveTargetLocation();
}
AActor* UHullWeaponComponent::GetTargetActor(const int32 WeaponIndex) const
{
	(void)WeaponIndex;
	return M_TargetingData.GetTargetActor();
}
bool UHullWeaponComponent::AllowWeaponToReload(const int32 WeaponIndex) const
{
	return true;
}
void UHullWeaponComponent::OnWeaponKilledActor(const int32 WeaponIndex, AActor* KilledActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not M_TargetingData.WasKilledActorCurrentTarget(KilledActor))
	{
		return;
	}
	if (TurretOwner)
	{
		// Owner will dictate turret behaviour after this.
		TurretOwner.GetInterface()->OnMountedWeaponTargetDestroyed(nullptr, this, M_TargetingData.GetTargetActor(),
		                                                           true);
	}
	else
	{
		SetAutoEngageTargets(false);
	}
}
void UHullWeaponComponent::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode, const int32 WeaponCalibre)
{
	// No animations for hull components. A shot still puts the owner in combat, as a turret shot does
	// (ACPPTurretsMaster::PlayWeaponAnimation -> OnFireWeapon); hull-armed units otherwise never counted as fighting.
	const AActor* Owner = GetOwner();
	URTSComponent* RTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(RTSComponent))
	{
		return;
	}
	RTSComponent->SetUnitInCombat(true);
}
void UHullWeaponComponent::OnProjectileHit(const bool bBounced)
{
}
void UHullWeaponComponent::OnReloadStart(const int32 WeaponIndex, const float ReloadTime)
{
	// No reload animations for hull components.
}
void UHullWeaponComponent::OnReloadFinished(const int32 WeaponIndex)
{
	// no reload animations for hull components.
}
void UHullWeaponComponent::ForceSetAllWeaponsFullyReloaded()
{
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->ForceInstantReload();
	}
}
void UHullWeaponComponent::SetupDirectHitWeapon(FInitWeaponStateDirectHit DirectHitWeaponParameters)
{
	SetOwningPlayer(DirectHitWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateDirectHit* DirectHit = NewObject<UWeaponStateDirectHit>(this);
	DirectHit->InitDirectHitWeapon(
		DirectHitWeaponParameters.OwningPlayer,
		WeaponIndex,
		DirectHitWeaponParameters.GetWeaponNameEnum(),
		DirectHitWeaponParameters.WeaponBurstMode,
		DirectHitWeaponParameters.WeaponOwner,
		DirectHitWeaponParameters.MeshComponent,
		DirectHitWeaponParameters.FireSocketName,
		M_WorldSpawnedIn,
		DirectHitWeaponParameters.WeaponVFX,
		DirectHitWeaponParameters.WeaponShellCase,
		DirectHitWeaponParameters.BurstCooldown,
		DirectHitWeaponParameters.SingleBurstAmountMaxBurstAmount,
		DirectHitWeaponParameters.MinBurstAmount,
		DirectHitWeaponParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(DirectHit);
	UpdateHullWeaponRangeBasedOnWeapons();
}

namespace
{
	// The IS Blueprints register the roof pintle as a hull weapon, independently of the main turret.
	bool IsISRoofDShK(const EWeaponName WeaponName, const AActor* Owner)
	{
		if (WeaponName != EWeaponName::DShk_12_7MM)
		{
			return false;
		}
		const ATankMaster* Tank = Cast<ATankMaster>(Owner);
		const URTSComponent* RTS = IsValid(Tank) ? Tank->GetRTSComponent() : nullptr;
		if (not IsValid(RTS))
		{
			return false;
		}
		const ETankSubtype Type = RTS->GetSubtypeAsTankSubtype();
		return Type == ETankSubtype::Tank_IS_1 || Type == ETankSubtype::Tank_IS_2
			|| Type == ETankSubtype::Tank_IS_3 || Type == ETankSubtype::Tank_IS_3_Flame
			|| Type == ETankSubtype::Tank_IS6;
	}
}

UWeaponStateTrace* UHullWeaponComponent::CreateTraceState()
{
	const FName UniqueName = MakeUniqueObjectName(this, UWeaponStateTrace::StaticClass());
	return NewObject<UWeaponStateTrace>(this, UniqueName);
}

void UHullWeaponComponent::SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters)
{
	SetOwningPlayer(TraceWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	// Command tanks: hull MG 34 -> overloaded MG 42 stream (the coax MG 34s stay trace weapons, see the turret).
	const bool bCommanderMG42 = UWeaponStateBulletStream::TryResolveCommanderHullMG42(TraceWeaponParameters, GetOwner());
	const EWeaponName WeaponName = UWeaponStateBulletStream::ResolveVehicleWeapon(TraceWeaponParameters, GetOwner());
	if (WeaponName == EWeaponName::Ger_TankMG_42 || IsISRoofDShK(WeaponName, GetOwner()))
	{
		if (not IsValid(TraceWeaponParameters.MeshComponent))
		{
			RTSFunctionLibrary::ReportError("Missing vehicle machine gun mesh on " + GetNameSafe(GetOwner()));
			return;
		}
		if (WeaponName == EWeaponName::Ger_TankMG_42)
		{
			UWeaponStateBulletStream::ApplyVehicleMG42Setup(TraceWeaponParameters);
		}
		UWeaponStateBulletStream* Stream = NewObject<UWeaponStateBulletStream>(this);
		Stream->InitStream(TraceWeaponParameters, WeaponIndex, *M_WorldSpawnedIn, bCommanderMG42);
		M_TWeapons.Add(Stream);
		UpdateHullWeaponRangeBasedOnWeapons();
		return;
	}
	UWeaponStateTrace* Trace = nullptr;
	if (WeaponName == EWeaponName::DShk_12_7MM && Cast<ABuildingExpansion>(GetOwner()))
	{
		UEmplacedDShK* Gun = NewObject<UEmplacedDShK>(this);
		Gun->SetupPresentation(TraceWeaponParameters);
		Trace = Gun;
	}
	else
	{
		Trace = CreateTraceState();
	}
	Trace->InitTraceWeapon(
		TraceWeaponParameters.OwningPlayer,
		WeaponIndex,
		WeaponName,
		TraceWeaponParameters.WeaponBurstMode,
		TraceWeaponParameters.WeaponOwner,
		TraceWeaponParameters.MeshComponent,
		TraceWeaponParameters.FireSocketName,
		M_WorldSpawnedIn,
		TraceWeaponParameters.WeaponVFX,
		TraceWeaponParameters.WeaponShellCase,
		TraceWeaponParameters.BurstCooldown,
		TraceWeaponParameters.SingleBurstAmountMaxBurstAmount,
		TraceWeaponParameters.MinBurstAmount,
		TraceWeaponParameters.CreateShellCasingOnEveryRandomBurst,
		TraceWeaponParameters.TraceProjectileType);
	M_TWeapons.Add(Trace);
	UpdateHullWeaponRangeBasedOnWeapons();
	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(Trace, M_ProjectileManager.Get());
	}
}
void UHullWeaponComponent::SetupMultiTraceWeapon(FInitWeaponStateMultiTrace MultiTraceWeaponParameters)
{
	SetOwningPlayer(MultiTraceWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateMultiTrace* MultiTrace = NewObject<UWeaponStateMultiTrace>(this);
	MultiTrace->InitMultiTraceWeapon(
		MultiTraceWeaponParameters.OwningPlayer,
		WeaponIndex,
		MultiTraceWeaponParameters.GetWeaponNameEnum(),
		MultiTraceWeaponParameters.WeaponBurstMode,
		MultiTraceWeaponParameters.WeaponOwner,
		MultiTraceWeaponParameters.MeshComponent,
		M_WorldSpawnedIn,
		MultiTraceWeaponParameters.FireSocketNames,
		MultiTraceWeaponParameters.bUseOwnerFireDirection,
		MultiTraceWeaponParameters.WeaponVFX,
		MultiTraceWeaponParameters.WeaponShellCase,
		MultiTraceWeaponParameters.BurstCooldown,
		MultiTraceWeaponParameters.SingleBurstAmountMaxBurstAmount,
		MultiTraceWeaponParameters.MinBurstAmount,
		MultiTraceWeaponParameters.CreateShellCasingOnEveryRandomBurst,
		MultiTraceWeaponParameters.TraceProjectileType);
	M_TWeapons.Add(MultiTrace);
	UpdateHullWeaponRangeBasedOnWeapons();
	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(MultiTrace, M_ProjectileManager.Get());
	}
}
void UHullWeaponComponent::SetupLaserWeapon(const FInitWeaponStateLaser& LaserWeaponParameters)
{
	SetOwningPlayer(LaserWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateLaser* LaserWeapon = NewObject<UWeaponStateLaser>(this);
	LaserWeapon->InitLaserWeapon(
		LaserWeaponParameters.OwningPlayer,
		WeaponIndex,
		LaserWeaponParameters.GetWeaponNameEnum(),
		LaserWeaponParameters.WeaponOwner,
		LaserWeaponParameters.MeshComponent,
		LaserWeaponParameters.FireSocketName,
		GetWorld(),
		LaserWeaponParameters.LaserWeaponSettings);


	M_TWeapons.Add(LaserWeapon);
	UpdateHullWeaponRangeBasedOnWeapons();
}

void UHullWeaponComponent::SetupMultiHitLaserWeapon(const FInitWeaponStateMultiHitLaser& LaserWeaponParameters)
{
	SetOwningPlayer(LaserWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateMultiHitLaser* LaserWeapon = NewObject<UWeaponStateMultiHitLaser>(this);
	LaserWeapon->InitMultiHitLaserWeapon(
		LaserWeaponParameters.OwningPlayer,
		WeaponIndex,
		LaserWeaponParameters.GetWeaponNameEnum(),
		LaserWeaponParameters.WeaponOwner,
		LaserWeaponParameters.MeshComponent,
		LaserWeaponParameters.FireSocketName,
		GetWorld(),
		LaserWeaponParameters.LaserWeaponSettings);

	M_TWeapons.Add(LaserWeapon);
	UpdateHullWeaponRangeBasedOnWeapons();
}

void UHullWeaponComponent::SetupFlameThrowerWeapon(const FInitWeaponStateFlameThrower& FlameWeaponParameters)
{
	SetOwningPlayer(FlameWeaponParameters.OwningPlayer);

	if (!EnsureWorldIsValid())
	{
		return;
	}

	const int32 WeaponIndex = M_TWeapons.Num();

	UWeaponStateFlameThrower* FlameWeapon = NewObject<UWeaponStateFlameThrower>(this);
	FlameWeapon->InitFlameThrowerWeapon(
		FlameWeaponParameters.OwningPlayer,
		WeaponIndex,
		FlameWeaponParameters.GetWeaponNameEnum(),
		FlameWeaponParameters.WeaponOwner,
		FlameWeaponParameters.MeshComponent,
		FlameWeaponParameters.FireSocketName,
		GetWorld(),
		FlameWeaponParameters.FlameSettings);

	M_TWeapons.Add(FlameWeapon);
	UpdateHullWeaponRangeBasedOnWeapons();
}


void UHullWeaponComponent::SetupProjectileWeapon(FInitWeaponStateProjectile ProjectileWeaponParameters)
{
	SetOwningPlayer(ProjectileWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateProjectile* Projectile = NewObject<UWeaponStateProjectile>(this);
	Projectile->InitProjectileWeapon(
		ProjectileWeaponParameters.OwningPlayer,
		WeaponIndex,
		ProjectileWeaponParameters.GetWeaponNameEnum(),
		ProjectileWeaponParameters.WeaponBurstMode,
		ProjectileWeaponParameters.WeaponOwner,
		ProjectileWeaponParameters.MeshComponent,
		ProjectileWeaponParameters.FireSocketName,
		M_WorldSpawnedIn,
		ProjectileWeaponParameters.ProjectileSystem,
		ProjectileWeaponParameters.WeaponVFX,
		ProjectileWeaponParameters.WeaponShellCase,
		ProjectileWeaponParameters.BurstCooldown,
		ProjectileWeaponParameters.SingleBurstAmountMaxBurstAmount,
		ProjectileWeaponParameters.MinBurstAmount,
		ProjectileWeaponParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(Projectile);
	UpdateHullWeaponRangeBasedOnWeapons();

	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(Projectile, M_ProjectileManager.Get());
	}
}

void UHullWeaponComponent::SetupRailgunWeapon(FInitWeaponStateRailgun RailgunWeaponParameters)
{
	SetOwningPlayer(RailgunWeaponParameters.ProjectileWeaponParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}

	const int32 WeaponIndex = M_TWeapons.Num();
	URailgunWeaponState* RailgunWeapon = NewObject<URailgunWeaponState>(this);
	RailgunWeapon->InitRailgunWeapon(WeaponIndex, M_WorldSpawnedIn, RailgunWeaponParameters);
	M_TWeapons.Add(RailgunWeapon);
	UpdateHullWeaponRangeBasedOnWeapons();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RailgunWeapon, M_ProjectileManager.Get());
	}
}

void UHullWeaponComponent::SetupRocketProjectileWeapon(FInitWeaponStateRocketProjectile RocketProjectileParameters)
{
	SetOwningPlayer(RocketProjectileParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateRocketProjectile* RocketProjectile = NewObject<UWeaponStateRocketProjectile>(this);
	RocketProjectile->InitRocketProjectileWeapon(
		RocketProjectileParameters.OwningPlayer,
		WeaponIndex,
		RocketProjectileParameters.GetWeaponNameEnum(),
		RocketProjectileParameters.WeaponBurstMode,
		RocketProjectileParameters.WeaponOwner,
		RocketProjectileParameters.MeshComponent,
		RocketProjectileParameters.FireSocketName,
		M_WorldSpawnedIn,
		RocketProjectileParameters.ProjectileSystem,
		RocketProjectileParameters.WeaponVFX,
		RocketProjectileParameters.WeaponShellCase,
		RocketProjectileParameters.RocketSettings,
		RocketProjectileParameters.BurstCooldown,
		RocketProjectileParameters.SingleBurstAmountMaxBurstAmount,
		RocketProjectileParameters.MinBurstAmount,
		RocketProjectileParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(RocketProjectile);
	UpdateHullWeaponRangeBasedOnWeapons();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RocketProjectile, M_ProjectileManager.Get());
	}
}

void UHullWeaponComponent::SetupMultiProjectileWeapon(FInitWeaponStateMultiProjectile MultiProjectileState)
{
	SetOwningPlayer(MultiProjectileState.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (!World)
	{
		RTSFunctionLibrary::ReportError("World is null for hull weapon: " + GetName());
		return;
	}
	UWeaponStateMultiProjectile* MultiProjectile = NewObject<UWeaponStateMultiProjectile>(this);
	MultiProjectile->InitMultiProjectileWeapon(
		M_OwningPlayer,
		WeaponIndex,
		MultiProjectileState.GetWeaponNameEnum(),
		MultiProjectileState.WeaponBurstMode,
		MultiProjectileState.WeaponOwner,
		MultiProjectileState.MeshComponent,
		World,
		MultiProjectileState.FireSocketNames,
		MultiProjectileState.ProjectileSystem,
		MultiProjectileState.WeaponVFX,
		MultiProjectileState.WeaponShellCase,
		MultiProjectileState.BurstCooldown,
		MultiProjectileState.SingleBurstAmountMaxBurstAmount,
		MultiProjectileState.MinBurstAmount,
		MultiProjectileState.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(MultiProjectile);
	UpdateHullWeaponRangeBasedOnWeapons();
	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(MultiProjectile, M_ProjectileManager.Get());
	}
}


void UHullWeaponComponent::SetupHomingMissileWeapon(FInitWeaponStateHomingMissile HomingMissileParameters)
{
	SetOwningPlayer(HomingMissileParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateHomingMissile* HomingMissile = NewObject<UWeaponStateHomingMissile>(this);
	HomingMissile->InitHomingMissileWeapon(
		HomingMissileParameters.OwningPlayer,
		WeaponIndex,
		HomingMissileParameters.GetWeaponNameEnum(),
		HomingMissileParameters.WeaponBurstMode,
		HomingMissileParameters.WeaponOwner,
		HomingMissileParameters.MeshComponent,
		HomingMissileParameters.FireSocketName,
		M_WorldSpawnedIn,
		HomingMissileParameters.ProjectileSystem,
		HomingMissileParameters.WeaponVFX,
		HomingMissileParameters.WeaponShellCase,
		HomingMissileParameters.HomingMissileSettings,
		HomingMissileParameters.BurstCooldown,
		HomingMissileParameters.SingleBurstAmountMaxBurstAmount,
		HomingMissileParameters.MinBurstAmount,
		HomingMissileParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(HomingMissile);
	UpdateHullWeaponRangeBasedOnWeapons();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(HomingMissile, M_ProjectileManager.Get());
	}
}

void UHullWeaponComponent::SetupRailRocketWeapon(FInitWeaponStateRailRocket RailRocketParameters)
{
	SetOwningPlayer(RailRocketParameters.OwningPlayer);
	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	URailRocketWeaponState* RailRocket = NewObject<URailRocketWeaponState>(this);
	RailRocket->InitRailRocketWeapon(
		RailRocketParameters.OwningPlayer,
		WeaponIndex,
		RailRocketParameters.GetWeaponNameEnum(),
		RailRocketParameters.WeaponBurstMode,
		RailRocketParameters.WeaponOwner,
		RailRocketParameters.MeshComponent,
		RailRocketParameters.FireSocketName,
		M_WorldSpawnedIn,
		RailRocketParameters.ProjectileSystem,
		RailRocketParameters.WeaponVFX,
		RailRocketParameters.WeaponShellCase,
		RailRocketParameters.RailRocketSettings,
		RailRocketParameters.BurstCooldown,
		RailRocketParameters.SingleBurstAmountMaxBurstAmount,
		RailRocketParameters.MinBurstAmount,
		RailRocketParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(RailRocket);
	UpdateHullWeaponRangeBasedOnWeapons();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RailRocket, M_ProjectileManager.Get());
	}
}

void UHullWeaponComponent::SetupVerticalRocketProjectileWeapon(
	FInitWeaponStateVerticalRocketProjectile VerticalRocketProjectileParameters)
{
	SetOwningPlayer(VerticalRocketProjectileParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for hull weapon: " + GetName());
		return;
	}
	UVerticalRocketWeaponState* VerticalRocketProjectile = NewObject<UVerticalRocketWeaponState>(this);
	VerticalRocketProjectile->InitVerticalRocketWeapon(
		VerticalRocketProjectileParameters.OwningPlayer,
		WeaponIndex,
		VerticalRocketProjectileParameters.GetWeaponNameEnum(),
		VerticalRocketProjectileParameters.WeaponBurstMode,
		VerticalRocketProjectileParameters.WeaponOwner,
		VerticalRocketProjectileParameters.MeshComponent,
		VerticalRocketProjectileParameters.FireSocketName,
		World,
		VerticalRocketProjectileParameters.ProjectileSystem,
		VerticalRocketProjectileParameters.WeaponVFX,
		VerticalRocketProjectileParameters.WeaponShellCase,
		VerticalRocketProjectileParameters.VerticalRocketSettings,
		VerticalRocketProjectileParameters.BurstCooldown,
		VerticalRocketProjectileParameters.SingleBurstAmountMaxBurstAmount,
		VerticalRocketProjectileParameters.MinBurstAmount,
		VerticalRocketProjectileParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(VerticalRocketProjectile);
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(VerticalRocketProjectile, M_ProjectileManager.Get());
	}
}

void UHullWeaponComponent::SetupArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
        RTSFunctionLibrary::ReportError("ArchProjectile weapons are not supported for HullWeaponComponent: " + GetName());
}

void UHullWeaponComponent::SetupPooledArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
        SetupArchProjectileWeapon(ArchProjParameters);
}

bool UHullWeaponComponent::EnsureWorldIsValid()
{
	if (IsValid(M_WorldSpawnedIn))
	{
		return true;
	}
	M_WorldSpawnedIn = GetWorld();
	return IsValid(M_WorldSpawnedIn);
}

bool UHullWeaponComponent::GetIsEngagementBlockedByOwner() const
{
	const ITurretOwner* const OwnerInterface = TurretOwner.GetInterface();
	if (OwnerInterface == nullptr || not IsValid(TurretOwner.GetObject()))
	{
		return false;
	}
	return not OwnerInterface->GetCanMountedWeaponsEngage();
}

bool UHullWeaponComponent::GetIsValidTurretOwner() const
{
	if (IsValid(TurretOwner.GetObject()))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("TurretOwner is not valid for HullWeaponComponent: " + GetName());
	return false;
}


void UHullWeaponComponent::SetupSplitterArchProjectileWeapon(
	FInitWeaponStateSplitterArchProjectile SplitterArchProjParameters)
{
	RTSFunctionLibrary::ReportError("SplitterArchProjectile weapons are not supported for HullWeaponComponent: " + GetName());
}

void UHullWeaponComponent::InitiateAutoEngageTimers()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not EnsureWorldIsValid())
	{
		return;
	}
	M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	M_WeaponSearchDel.BindUObject(this, &UHullWeaponComponent::AutoEngage);
	M_WorldSpawnedIn->GetTimerManager().SetTimer(M_WeaponSearchHandle, M_WeaponSearchDel, M_WeaponSearchTimeInterval,
	                                             true);
}


void UHullWeaponComponent::InitiateSpecificEngageTimers()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not EnsureWorldIsValid())
	{
		return;
	}
	M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	M_WeaponSearchDel.BindUObject(this, &UHullWeaponComponent::SpecificEngage);
	M_WorldSpawnedIn->GetTimerManager().SetTimer(M_WeaponSearchHandle, M_WeaponSearchDel, M_WeaponSearchTimeInterval,
	                                             true);
}

bool UHullWeaponComponent::GetIsValidHullWeaponMesh() const
{
	if (M_HullWeaponMesh.IsValid())
	{
		return true;
	}
	const FString OwnerName = IsValid(GetOwner()) ? GetOwner()->GetName() : "nullptr";
	RTSFunctionLibrary::ReportError("HullWeaponMesh is not valid for HullWeaponComponent: " + GetName() +
		"\n Owner: " + OwnerName);
	return false;
}

void UHullWeaponComponent::BeginPlay_InitTurretOwner(AActor* NewTurretOwner)
{
	if (not NewTurretOwner->Implements<UTurretOwner>())
	{
		const FString OwnerName = IsValid(NewTurretOwner) ? NewTurretOwner->GetName() : "nullptr";
		RTSFunctionLibrary::ReportError(
			"Owner provided for HullWeapon does not implement Turret owner interface: " + OwnerName);
		return;
	}
	TurretOwner.SetInterface(Cast<ITurretOwner>(NewTurretOwner));
	TurretOwner.SetObject(NewTurretOwner);
}

void UHullWeaponComponent::BeginPlay_BindToOwningPlayerChanges()
{
	const AActor* OwnerActor = GetOwner();
	URTSComponent* OwnerRTSComponent = IsValid(OwnerActor)
		                                   ? OwnerActor->FindComponentByClass<URTSComponent>()
		                                   : nullptr;
	if (not IsValid(OwnerRTSComponent))
	{
		return;
	}
	OwnerRTSComponent->OnOwningPlayerChanged.AddUObject(this, &UHullWeaponComponent::OnOwnerChangedPlayer);
}

void UHullWeaponComponent::OnOwnerChangedPlayer(const uint8 /*OldOwningPlayer*/, const uint8 NewOwningPlayer)
{
	SetOwningPlayer(NewOwningPlayer);
	for (UWeaponState* Weapon : M_TWeapons)
	{
		if (IsValid(Weapon) && Weapon->GetOwningPlayer() != NewOwningPlayer)
		{
			Weapon->ChangeOwningPlayer(NewOwningPlayer);
		}
	}
}

bool UHullWeaponComponent::GetIsValidWeapon(const UWeaponState* Weapon) const
{
	if (IsValid(Weapon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Invalid weapon state on HullWeaponComponent : " + GetName());
	return false;
}

void UHullWeaponComponent::AllWeaponsStopFire(const bool bStopReload, const bool bStopCoolDown)
{
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->StopFire(bStopReload, bStopCoolDown);
	}
}

void UHullWeaponComponent::AllWeaponsFire()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	AActor* TgtActor = M_TargetingData.GetTargetActor(); // may be null for Ground
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->Fire(M_TargetingData.GetActiveTargetLocation());
	}
}

void UHullWeaponComponent::DisableAllWeapons()
{
	for (auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->DisableWeapon();
	}
}

void UHullWeaponComponent::BeginPlay_SetupMeshOrientationTimer()
{
	if (not EnsureWorldIsValid())
	{
		return;
	}
	M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponMeshOrientationHandle);
	M_WorldSpawnedIn->GetTimerManager().SetTimer(M_WeaponMeshOrientationHandle, this,
	                                             &UHullWeaponComponent::OnUpdateMeshOrientation, 0.33, true);
}

void UHullWeaponComponent::OnUpdateMeshOrientation()
{
	if (const AActor* const Goal = bM_NetHullWeaponComponentClient ? M_NetAimActor.Get() : nullptr)
	{
		M_TargetingData.SetTargetGround(Goal->GetActorLocation());
	}
	if (not bM_BaseInit)
	{
		// About 5 s of the 0.33 s timer: the owner's Blueprint has had its BeginPlay.
		constexpr int32 TicksBeforeReportingMissingInit = 15;
		++M_OrientationTicksWithoutInit;
		if (not bM_HasReportedMissingInit && M_OrientationTicksWithoutInit >= TicksBeforeReportingMissingInit)
		{
			bM_HasReportedMissingInit = true;
			RTSFunctionLibrary::ReportError("HullWeaponComponent " + GetName() + " on " +
				(GetOwner() ? GetOwner()->GetName() : FString("no owner")) +
				" was never initialised (InitHullWeaponComponent not called): it cannot aim or fire.");
		}
		return;
	}
	if (!EnsureWorldIsValid() || !GetIsValidHullWeaponMesh())
	{
		return;
	}

	const bool bHasAnyTarget = M_TargetingData.GetIsTargetValid();

	if (!bHasAnyTarget)
	{
		FTransform ParentSocketWorld;
		if (!GetParentSocketWorldTransform(ParentSocketWorld))
		{
			return;
		}
		M_DesiredWorldQuat = ParentSocketWorld.GetRotation() * M_BaseRelativeQuat;
		M_HullWeaponMesh->SetWorldRotation(M_DesiredWorldQuat);
		M_TargetDirectionVectorWorldSpace = M_DesiredWorldQuat.GetAxisX();
		return;
	}

	// Tick aim selection before reading location (may rotate to next point).
	M_TargetingData.TickAimSelection();

	FQuat DesiredQuat;
	double OutYawDeg = 0.0, OutPitchDeg = 0.0;
	const FVector TargetLoc = M_TargetingData.GetActiveTargetLocation();

	if (ComputeDesiredAim(TargetLoc, DesiredQuat, OutYawDeg, OutPitchDeg))
	{
		M_DesiredWorldQuat = DesiredQuat;
		M_HullWeaponMesh->SetWorldRotation(M_DesiredWorldQuat);
		M_TargetDirectionVectorWorldSpace = M_DesiredWorldQuat.GetAxisX();
	}
}


void UHullWeaponComponent::AutoEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidHullWeaponMesh() || not IsValid(M_HullWeaponMesh->GetAttachParent()))
	{
		return;
	}
	if (not M_TargetingData.GetIsTargetValid())
	{
		OnTargetInvalidOrOutOfReach();
		return;
	}

	const FVector MeshLocation = M_HullWeaponMesh->GetComponentLocation();
	M_TargetingData.TickAimSelection();
	const FVector TargetLocation = M_TargetingData.GetActiveTargetLocation();

	if (not GetIsTargetInRange(TargetLocation, MeshLocation))
	{
		OnTargetInvalidOrOutOfReach();
		return;
	}

	if constexpr (DeveloperSettings::Debugging::GHull_Weapons_Compile_DebugSymbols)
	{
		DrawDebugLine(GetWorld(), MeshLocation,
		              MeshLocation + M_TargetDirectionVectorWorldSpace * 100, FColor::Purple, false, 0.33, 1, 5);
	}

	if (not GetIsTargetWithinYaw())
	{
		Debug_HullWeapons("Target not within yaw", FColor::Red);
		AllWeaponsStopFire(false, false);
		return;
	}
	AllWeaponsFire();
}

void UHullWeaponComponent::SpecificEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidTurretOwner())
	{
		return;
	}
	if (not M_TargetingData.GetIsTargetValid())
	{
		SpecificEngage_OnTargetInvalid();
		return;
	}

	M_TargetingData.TickAimSelection();
	const FVector TargetLocation = M_TargetingData.GetActiveTargetLocation();
	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	const bool bIsInRange = GetIsTargetInRange(TargetLocation, OwnerLocation);
	if (not bIsInRange)
	{
		AllWeaponsStopFire(false, false);
		TurretOwner.GetInterface()->OnHullWeaponOutOfRange(TargetLocation, this);
		return;
	}

	TurretOwner.GetInterface()->OnHullWeaponInRange(this);

	if (not GetIsTargetWithinYaw())
	{
		Debug_HullWeapons("Target not within yaw or range", FColor::Red);
		AllWeaponsStopFire(false, false);
		return;
	}
	AllWeaponsFire();
}

#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent_SpecificEngage_OnTargetInvalid.inl"
bool UHullWeaponComponent::GetIsTargetInRange(const FVector& TargetLocation, const FVector& WeaponLocation) const
{
	const float DistanceSquared = FVector::DistSquared(TargetLocation, WeaponLocation);
	const float MaxRangeSquared = M_WeaponRangeData.GetMaxRangeSquaredForTarget(M_TargetingData.GetIsAircraftTarget());
	Debug_HullWeapons("Distance squared to target: " + FString::SanitizeFloat(DistanceSquared)
	                  + "\n Squared range: " + FString::SanitizeFloat(MaxRangeSquared),
	                  FColor::Blue);
	if (DistanceSquared > MaxRangeSquared)
	{
		return false;
	}
	return true;
}

bool UHullWeaponComponent::GetIsTargetWithinYaw()
{
	if (not GetIsValidHullWeaponMesh())
	{
		return false;
	}
	const bool bHasAnyTarget = M_TargetingData.GetIsTargetValid();
	if (not bHasAnyTarget)
	{
		return false;
	}

	FTransform ParentSocketWorld;
	if (!GetParentSocketWorldTransform(ParentSocketWorld))
	{
		return false;
	}

	const FQuat BaseWorldQuat = ParentSocketWorld.GetRotation() * M_BaseRelativeQuat;
	const FVector BaseFwd = SafePlaneProject(BaseWorldQuat.GetAxisX(), BaseWorldQuat.GetAxisZ());
	const FVector UpAxis = BaseWorldQuat.GetAxisZ();

	const FVector ToTarget = (M_TargetingData.GetActiveTargetLocation() - M_HullWeaponMesh->GetComponentLocation()).
		GetSafeNormal();
	const FVector TgtFlat = SafePlaneProject(ToTarget, UpAxis);

	const double YawDeg = SignedAngleDegAroundAxis(BaseFwd, TgtFlat, UpAxis);

	double MinYaw = M_HullWeaponSettings.MinMaxYaw.X;
	double MaxYaw = M_HullWeaponSettings.MinMaxYaw.Y;
	if (MinYaw > MaxYaw) { Swap(MinYaw, MaxYaw); }

	// (0,0) means "no limit"
	if (FMath::IsNearlyZero(MinYaw) && FMath::IsNearlyZero(MaxYaw))
	{
		return true;
	}

	return (YawDeg >= MinYaw) && (YawDeg <= MaxYaw);
}


void UHullWeaponComponent::OnTargetInvalidOrOutOfReach()
{
	AllWeaponsStopFire(false, false);
	ResetTarget();
	GetClosestTarget();
}

void UHullWeaponComponent::GetClosestTarget()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidOwner() || bM_IsPendingTargetSearch || not GetIsValidGameUnitManager())
	{
		return;
	}
	TWeakObjectPtr<UHullWeaponComponent> WeakThis(this);
	const FVector SearchLocation = GetOwner()->GetActorLocation();
	const float SearchRadius = M_WeaponRangeData.M_WeaponSearchRadius;
	const int32 NumTargets = 3;
	bM_IsPendingTargetSearch = true;

	// Request targets from the game unit manager
	M_GameUnitManager->RequestClosestTargets(
		SearchLocation,
		SearchRadius,
		NumTargets,
		M_OwningPlayer,
		TargetPreference,
		[WeakThis](const TArray<AActor*>& Targets)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnTargetsFound(Targets);
			}
		});
}

void UHullWeaponComponent::ResetTarget()
{
	M_TargetingData.ResetTarget();
}

void UHullWeaponComponent::OnTargetsFound(const TArray<AActor*>& Targets)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	bM_IsPendingTargetSearch = false;
	for (AActor* Target : Targets)
	{
		// Clings to the hull of this weapon: out of its reach, for others to shoot off.
		const bool bIsOnOwnHull = IsValid(Target) && Target->GetAttachParentActor() == GetOwner();
		if (not bIsOnOwnHull && RTSFunctionLibrary::RTSIsVisibleTarget(Target, M_OwningPlayer))
		{
			M_TargetingData.SetTargetActor(Target);
			return;
		}
	}
}


void UHullWeaponComponent::BeginPlay_SetupCallbackToProjectileManager()
{
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState)
	{
		return;
	}
	TWeakObjectPtr<UHullWeaponComponent> WeakThis(this);
	auto Callback = [WeakThis](const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager)-> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnProjectileManagerLoaded(ProjectileManager);
	};
	GameState->RegisterCallbackForSmallArmsProjectileMgr(
		Callback, this);
}

void UHullWeaponComponent::OnProjectileManagerLoaded(const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager)
{
	if (not IsValid(ProjectileManager))
	{
		RTSFunctionLibrary::ReportError("OnProjectileManagerLoaded: ProjectileManager is not valid"
			"\n For HullWeaponComponent: " + GetName());
	}
	M_ProjectileManager = ProjectileManager;
	for (auto EachWeapon : M_TWeapons)
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(EachWeapon, ProjectileManager);
	}
}

void UHullWeaponComponent::UpdateHullWeaponRangeBasedOnWeapons()
{
	float FlameThrowerRange = 0.f;
	// Check if we have a flamethrower, if so set range to the range of that weapon.
	if (FRTSWeaponHelpers::GetAdjustedRangeIfFlameThrowerPresent(M_TWeapons, FlameThrowerRange))
	{
		M_WeaponRangeData.ForceSetRange(FlameThrowerRange);
		return;
	}
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not IsValid(EachWeapon))
		{
			RTSFunctionLibrary::ReportError(
				"Invalid weapon for hull weapon component: " + GetName() +
				" at function: UHullWeaponComponent::UpdateHullWeaponRangeBasedOnWeapons");
		}
	}
	M_WeaponRangeData.RecalculateRangeFromWeapons(M_TWeapons);
}

void UHullWeaponComponent::BeginPlay_SetupGameUnitManager()
{
	const auto GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not GameUnitManager)
	{
		return;
	}
	M_GameUnitManager = GameUnitManager;
}

bool UHullWeaponComponent::GetIsValidGameUnitManager() const
{
	if (M_GameUnitManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(
		"GameUnitManager is not initialized Properly for HullWeaponComponent: " + GetName());
	return false;
}

bool UHullWeaponComponent::GetIsValidOwner() const
{
	if (IsValid(GetOwner()))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Owner is not valid for HullWeaponComponent: " + GetName());
	return false;
}


bool UHullWeaponComponent::GetParentSocketWorldTransform(FTransform& OutParentSocketWorld) const
{
	if (!GetIsValidHullWeaponMesh()) return false;

	const USceneComponent* Parent = M_HullWeaponMesh->GetAttachParent();
	if (!Parent)
	{
		OutParentSocketWorld = M_HullWeaponMesh->GetComponentTransform();
		return true;
	}

	const FName SocketName = M_HullWeaponMesh->GetAttachSocketName();
	// GetSocketTransform is safe; for components without sockets it returns component transform.
	OutParentSocketWorld = Parent->GetSocketTransform(SocketName, RTS_World);
	return true;
}

FVector UHullWeaponComponent::SafePlaneProject(const FVector& V, const FVector& PlaneNormal)
{
	const FVector P = FVector::VectorPlaneProject(V, PlaneNormal);
	return P.IsNearlyZero() ? V.GetSafeNormal() : P.GetSafeNormal();
}

double UHullWeaponComponent::SignedAngleDegAroundAxis(const FVector& From, const FVector& To, const FVector& Axis) const
{
	// atan2( sign * |cross| , dot ) gives signed angle in [-180, 180]
	const FVector F = From.GetSafeNormal();
	const FVector T = To.GetSafeNormal();
	const FVector C = FVector::CrossProduct(F, T);
	const double d = FMath::Clamp(FVector::DotProduct(F, T), -1.0, 1.0);
	const double s = FVector::DotProduct(Axis.GetSafeNormal(), C);
	const double AngleRad = FMath::Atan2(s, d);
	return FMath::RadiansToDegrees(AngleRad);
}

bool UHullWeaponComponent::ComputeDesiredAim(const FVector& TargetWorld, FQuat& OutDesiredQuat, double& OutYawDeg,
                                             double& OutPitchDeg) const
{
	if (!GetIsValidHullWeaponMesh()) return false;

	//  Get parent socket world transform so the "base" travels with the vehicle.
	FTransform ParentSocketWorld;
	if (!GetParentSocketWorldTransform(ParentSocketWorld)) return false;

	//  Base world orientation: current socket * our initial relative offset
	const FQuat BaseWorldQuat = ParentSocketWorld.GetRotation() * M_BaseRelativeQuat;

	//  Define axes from the base orientation.
	const FVector BaseFwd = BaseWorldQuat.GetAxisX();
	const FVector BaseUp = BaseWorldQuat.GetAxisZ();

	//  Direction to target
	const FVector FromPos = M_HullWeaponMesh->GetComponentLocation();
	const FVector ToTarget = (TargetWorld - FromPos).GetSafeNormal();
	if (!ToTarget.IsNearlyZero())
	{
		const FVector FwdFlat = SafePlaneProject(BaseFwd, BaseUp);
		const FVector TgtFlat = SafePlaneProject(ToTarget, BaseUp);

		double DesiredYawDeg = SignedAngleDegAroundAxis(FwdFlat, TgtFlat, BaseUp);

		double MinYaw = M_HullWeaponSettings.MinMaxYaw.X;
		double MaxYaw = M_HullWeaponSettings.MinMaxYaw.Y;

		double ClampedYawDeg = FMath::Clamp(DesiredYawDeg, MinYaw, MaxYaw);

		//  Apply yaw about BaseUp to build a yaw-only orientation.
		const FQuat YawQuat(BaseUp, FMath::DegreesToRadians(ClampedYawDeg));
		FQuat YawWorldQuat = YawQuat * BaseWorldQuat;

		// PITCH: now measure around the *current right* axis after yaw
		const FVector YawFwd = YawWorldQuat.GetAxisX();
		const FVector YawRight = YawWorldQuat.GetAxisY();

		// Signed pitch from yaw-aligned forward to full target, around Right
		double DesiredPitchDeg = SignedAngleDegAroundAxis(YawFwd, ToTarget, YawRight);


		double MinPitch = M_HullWeaponSettings.MinMaxPitch.X;
		double MaxPitch = M_HullWeaponSettings.MinMaxPitch.Y;
		double ClampedPitchDeg = FMath::Clamp(DesiredPitchDeg, MinPitch, MaxPitch);

		// 8) Apply pitch about Right
		const FQuat PitchQuat(YawRight, FMath::DegreesToRadians(ClampedPitchDeg));
		OutDesiredQuat = PitchQuat * YawWorldQuat;

		OutYawDeg = ClampedYawDeg;
		OutPitchDeg = ClampedPitchDeg;
		return true;
	}
	return false;
}


void UHullWeaponComponent::Debug_HullWeapons(const FString& DebugMessage, const FColor& Color) const
{
	if constexpr (DeveloperSettings::Debugging::GHull_Weapons_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(DebugMessage, Color);
	}
}
