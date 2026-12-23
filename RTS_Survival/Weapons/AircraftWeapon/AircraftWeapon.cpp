// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Audio/AircraftGuns/AircraftGunAudioPlayer.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateMultiHitLaser.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/MultiTraceWeapon/WeaponStateMultiTrace.h"
#include "RTS_Survival/Weapons/WeaponData/MultiProjectileWeapon/UWeaponStateMultiProjectile.h"
UAircraftWeapon::UAircraftWeapon()
	: M_OwningPlayer(0)
	, M_WorldSpawnedIn(nullptr)
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	M_LandedState = EAircraftLandingState::Landed;
}
void UAircraftWeapon::SetTargetPreference(const ETargetPreference NewTargetPreference)
{
	if (TargetPreference == ETargetPreference::Aircraft)
	{
		// Special case used to identify that this turret can attack air; no change possible.	
		return;
	}
	TargetPreference = NewTargetPreference;
}
void UAircraftWeapon::InitAircraftWeaponComponent(AAircraftMaster* AircraftOwner, UMeshComponent* AircraftWeaponMesh)
{
	M_AircraftOwner = AircraftOwner;
	M_AircraftWeaponMesh = AircraftWeaponMesh;
	(void)EnsureAircraftOwnerIsValid();
	(void)EnsureAircraftWeaponMeshIsValid();
	// Initialize the targeting struct with the aircraft owner’s player if available later via Setup* calls.
	M_TargetingData.InitTargetStruct(M_OwningPlayer, GetWorld());
}
void UAircraftWeapon::SetOwningPlayer(const int32 PlayerIndex)
{
	// Weapon setup passes the owner of its init struct, which several aircraft Blueprints leave at 0: the weapon
	// then fights for the player of the aircraft, not for the neutral owner (who fights nobody).
	const int32 ResolvedPlayer = FRTSWeaponHelpers::ResolveWeaponOwningPlayer(PlayerIndex, GetOwner());
	// Update any already-built weapon states. An owner that is still no player (the aircraft's own is not known yet)
	// is not handed on: the states keep the player they resolved themselves.
	const bool bIsResolvedToPlayer = FRTSPlayers::IsValidPlayer(ResolvedPlayer);
	for (UWeaponState* WS : M_TWeapons)
	{
		if (bIsResolvedToPlayer && IsValid(WS) && WS->GetOwningPlayer() != ResolvedPlayer)
		{
			WS->ChangeOwningPlayer(ResolvedPlayer);
		}
	}
	M_OwningPlayer = ResolvedPlayer;
	M_TargetingData.InitTargetStruct(M_OwningPlayer, GetWorld());
}
void UAircraftWeapon::OnAircraftChangedPlayer(const uint8 /*OldOwningPlayer*/, const uint8 NewOwningPlayer)
{
	SetOwningPlayer(NewOwningPlayer);
}
void UAircraftWeapon::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupCallbackToProjectileManager();
	const AActor* AircraftActor = GetOwner();
	URTSComponent* AircraftRTSComponent = IsValid(AircraftActor)
		                                      ? AircraftActor->FindComponentByClass<URTSComponent>()
		                                      : nullptr;
	if (IsValid(AircraftRTSComponent))
	{
		AircraftRTSComponent->OnOwningPlayerChanged.AddUObject(this, &UAircraftWeapon::OnAircraftChangedPlayer);
	}
}
void UAircraftWeapon::OnWeaponAdded(const int32 WeaponIndex, UWeaponState* Weapon)
{
}
void UAircraftWeapon::OnWeaponBehaviourChangesRange(const UWeaponState* ReportingWeaponState, const float NewRange)
{
	UpdateRangeBasedOnWeapons();
}

void UAircraftWeapon::RegisterIgnoreActor(AActor* ActorToIgnore, const bool bRegister)
{
	if(not RTSFunctionLibrary::RTSIsValid(ActorToIgnore))
	{
		return;
	}
	for(const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
			EachWeapon->RegisterActorToIgnore(ActorToIgnore, bRegister);
	}
}

float UAircraftWeapon::GetTurretYawLimit() const
{
	return 0.f;
}

FVector& UAircraftWeapon::GetFireDirection(const int32 WeaponIndex)
{
	M_FireDir = FVector::ForwardVector;

	if (not EnsureAircraftOwnerIsValid())
	{
		return M_FireDir;
	}

	// Validate mesh/socket mapping for this weapon index.
	const bool bIndexValid = M_TWeapons.IsValidIndex(WeaponIndex);
	const bool bMeshValid = EnsureAircraftWeaponMeshIsValid();
	const bool bSocketExists =
		bIndexValid && bMeshValid &&
		M_AircraftWeaponMesh->DoesSocketExist(M_TWeapons[WeaponIndex]->GetWeaponSocket()) &&
		M_WeaponIndexToSocket.Contains(WeaponIndex);

	// Tick aim selection once per fire-direction read (supports 4-point cycling on actors).
	if (M_TargetingData.GetIsTargetValid())
	{
		M_TargetingData.TickAimSelection();
	}

	// Choose start location for the ray/vector
	const FVector StartLocation =
		bSocketExists ? M_AircraftWeaponMesh->GetSocketLocation(M_WeaponIndexToSocket[WeaponIndex])
		              : M_AircraftOwner->GetActorLocation();

	// Resolve target location (actor aimpoint or fallback)
	if (M_TargetingData.GetIsTargetValid())
	{
		const FVector TargetLoc = M_TargetingData.GetActiveTargetLocation();
		M_FireDir = GetDirectionVectorToTarget(TargetLoc, StartLocation);
	}
	else
	{
		// If no valid target (actor/ground) -> keep forward vector of aircraft
		M_FireDir = M_AircraftOwner->GetActorForwardVector();
	}
	return M_FireDir;
}

FVector& UAircraftWeapon::GetTargetLocation(const int32 WeaponIndex)
{
	return M_TargetingData.GetActiveTargetLocation();	
}


AActor* UAircraftWeapon::GetTargetActor(const int32 WeaponIndex) const
{
	(void)WeaponIndex;
	return M_TargetingData.GetTargetActor();
}

bool UAircraftWeapon::AllowWeaponToReload(const int32 /*WeaponIndex*/) const
{
	if (M_LandedState == EAircraftLandingState::Landed)
	{
		FRTSAircraftHelpers::AircraftDebug("RELOADING aircraft weapon!");
		return true;
	}
	FRTSAircraftHelpers::AircraftDebug("Cannot reload as not landed!");
	return false;
}

void UAircraftWeapon::OnWeaponKilledActor(const int32 /*WeaponIndex*/, AActor* KilledActor)
{
	// Refactored check using the targeting struct helper.
	if (!M_TargetingData.WasKilledActorCurrentTarget(KilledActor))
	{
		return;
	}
	// Clear target; external owner (aircraft) can decide next behavior.
	M_TargetingData.ResetTarget();
}

void UAircraftWeapon::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode, const int32 WeaponCalibre)
{
	if(not EnsureAircraftOwnerIsValid())
	{
		return;
	}
	M_AircraftOwner->BP_OnPlayWeaponAnimation(WeaponIndex, FireMode);
}

void UAircraftWeapon::OnReloadStart(const int32 WeaponIndex, const float ReloadTime)
{
}

void UAircraftWeapon::OnReloadFinished(const int32 WeaponIndex)
{
}

void UAircraftWeapon::OnProjectileHit(const bool bBounced)
{
}

void UAircraftWeapon::SetupDirectHitWeapon(FInitWeaponStateDirectHit DirectHitWeaponParameters)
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
	DirectHit->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, DirectHitWeaponParameters.FireSocketName);
}

void UAircraftWeapon::SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters)
{
	SetOwningPlayer(TraceWeaponParameters.OwningPlayer);

	if (not EnsureWorldIsValid())
	{
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateTrace* Trace = NewObject<UWeaponStateTrace>(this);
	Trace->InitTraceWeapon(
		TraceWeaponParameters.OwningPlayer,
		WeaponIndex,
		TraceWeaponParameters.GetWeaponNameEnum(),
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
	Trace->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, TraceWeaponParameters.FireSocketName);
	// Ensures valid projectile manager. If not valid yet, it will be set by callback and retrospectively set
	// the reference on the weapon state.
	if(GetIsProjectileManagerLoaded())
	{
		Trace->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupProjectileWeapon(FInitWeaponStateProjectile ProjectileWeaponParameters)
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
	Projectile->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, ProjectileWeaponParameters.FireSocketName);
	// Ensures valid projectile manager. If not valid yet, it will be set by callback and retrospectively set
	// the reference on the weapon state.
	if(GetIsProjectileManagerLoaded())
	{
		Projectile->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupRailgunWeapon(FInitWeaponStateRailgun RailgunWeaponParameters)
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
	RailgunWeapon->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, RailgunWeaponParameters.ProjectileWeaponParameters.FireSocketName);
	if (GetIsProjectileManagerLoaded())
	{
		RailgunWeapon->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupRocketProjectileWeapon(FInitWeaponStateRocketProjectile RocketProjectileParameters)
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
	RocketProjectile->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, RocketProjectileParameters.FireSocketName);
	if (GetIsProjectileManagerLoaded())
	{
		RocketProjectile->SetupProjectileManager(M_ProjectileManager.Get());
	}
}


void UAircraftWeapon::SetupHomingMissileWeapon(FInitWeaponStateHomingMissile HomingMissileParameters)
{
	SetOwningPlayer(HomingMissileParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for homing missile weapon: " + GetName());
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
		World,
		HomingMissileParameters.ProjectileSystem,
		HomingMissileParameters.WeaponVFX,
		HomingMissileParameters.WeaponShellCase,
		HomingMissileParameters.HomingMissileSettings,
		HomingMissileParameters.BurstCooldown,
		HomingMissileParameters.SingleBurstAmountMaxBurstAmount,
		HomingMissileParameters.MinBurstAmount,
		HomingMissileParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(HomingMissile);
	HomingMissile->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, HomingMissileParameters.FireSocketName);

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(HomingMissile, M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupRailRocketWeapon(FInitWeaponStateRailRocket RailRocketParameters)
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
	RailRocket->SetIsAircraftWeapon(true);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, RailRocketParameters.FireSocketName);
	if (GetIsProjectileManagerLoaded())
	{
		RailRocket->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupVerticalRocketProjectileWeapon(
	FInitWeaponStateVerticalRocketProjectile VerticalRocketProjectileParameters)
{
	SetOwningPlayer(VerticalRocketProjectileParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for aircraft weapon: " + GetName());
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
	VerticalRocketProjectile->SetIsAircraftWeapon(true);
	M_WeaponIndexToSocket.Add(WeaponIndex, VerticalRocketProjectileParameters.FireSocketName);
	if (M_ProjectileManager.IsValid())
	{
		VerticalRocketProjectile->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
        RTSFunctionLibrary::ReportError(
                "ArchProjectile weapons are not supported for aircraft weapon component: " + GetName());
}

void UAircraftWeapon::SetupPooledArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
        SetupArchProjectileWeapon(ArchProjParameters);
}


void UAircraftWeapon::SetupSplitterArchProjectileWeapon(
	FInitWeaponStateSplitterArchProjectile SplitterArchProjParameters)
{
	RTSFunctionLibrary::ReportError(
		"SplitterArchProjectile weapons are not supported for aircraft weapon component: " + GetName());
}

void UAircraftWeapon::SetupMultiTraceWeapon(FInitWeaponStateMultiTrace MultiTraceWeaponParameters)
{
	SetOwningPlayer(MultiTraceWeaponParameters.OwningPlayer);

	if (not EnsureWorldIsValid())
	{
		return;
	}

	const int32 WeaponIndex = M_TWeapons.Num();

	// A strafe cannon set up in the Blueprint as a multi trace weapon (the Il-2's VYa-23) fires like one set up as a
	// projectile gun: along the nose, with the cannon tracer.
	if (UWeaponStateAircraftStrafeGun::GetIsStrafeCannon(MultiTraceWeaponParameters.GetWeaponNameEnum())
		&& not UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested())
	{
		MultiTraceWeaponParameters.bUseOwnerFireDirection = true;
		MultiTraceWeaponParameters.TraceProjectileType = UWeaponStateAircraftStrafeGun::StrafeCannonTracerType;
		// Does nothing for a strafe cannon that is no tank killer.
		UWeaponStateAircraftStrafeGun::ApplyTankKillerFireMode(MultiTraceWeaponParameters);
	}

	// Every multi-socket aircraft MG is a strafe gun: fire along the nose into a walking beaten zone, impacts timed
	// to the tracers. -AircraftStrafeLegacyGuns brings back the plain multi-trace weapon for comparisons.
	UWeaponStateMultiTrace* MultiTrace = UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested()
		                                     ? NewObject<UWeaponStateMultiTrace>(this)
		                                     : NewObject<UWeaponStateAircraftStrafeGun>(this);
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
	MultiTrace->SetIsAircraftWeapon(true);
	if (UWeaponStateAircraftStrafeGun* const StrafeGun = Cast<UWeaponStateAircraftStrafeGun>(MultiTrace))
	{
		StrafeGun->InitGunAudio();
		StrafeGun->InitCannonStream();
		FireAllGunsWithTankKiller();
	}
	UpdateRangeBasedOnWeapons();
	// A weapon set up without sockets fires from the origin of its mesh.
	M_WeaponIndexToSocket.Add(WeaponIndex, MultiTraceWeaponParameters.FireSocketNames.IsEmpty()
		                                       ? NAME_None
		                                       : MultiTraceWeaponParameters.FireSocketNames[0]);
	// Ensures valid projectile manager. If not valid yet, it will be set by callback and retrospectively set
	// the reference on the weapon state.
	if(GetIsProjectileManagerLoaded())
	{
		MultiTrace->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::FireAllGunsWithTankKiller() const
{
	float VolleyIntervalSeconds = 0.f;
	for (const UWeaponState* const Weapon : M_TWeapons)
	{
		const FTankKillerCannon* const Cannon = IsValid(Weapon) && Weapon->IsA<UWeaponStateAircraftStrafeGun>()
			                                        ? UWeaponStateAircraftStrafeGun::FindTankKillerCannon(
				                                        Weapon->GetRawWeaponData().WeaponName)
			                                        : nullptr;
		if (Cannon != nullptr)
		{
			VolleyIntervalSeconds = FMath::Max(VolleyIntervalSeconds, Cannon->OtherGunsVolleyIntervalSeconds);
		}
	}
	if (VolleyIntervalSeconds <= 0.f)
	{
		return;
	}
	for (UWeaponState* const Weapon : M_TWeapons)
	{
		UWeaponStateAircraftStrafeGun* const StrafeGun = Cast<UWeaponStateAircraftStrafeGun>(Weapon);
		if (IsValid(StrafeGun)
			&& not UWeaponStateAircraftStrafeGun::GetIsTankKillerCannon(StrafeGun->GetRawWeaponData().WeaponName))
		{
			StrafeGun->FireThroughWholeDive(VolleyIntervalSeconds);
		}
	}
}

void UAircraftWeapon::SetupLaserWeapon(const FInitWeaponStateLaser& LaserWeaponParameters)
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

	LaserWeapon->SetIsAircraftWeapon(true);
	M_TWeapons.Add(LaserWeapon);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, LaserWeaponParameters.FireSocketName);
}

void UAircraftWeapon::SetupMultiHitLaserWeapon(const FInitWeaponStateMultiHitLaser& LaserWeaponParameters)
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

	LaserWeapon->SetIsAircraftWeapon(true);
	M_TWeapons.Add(LaserWeapon);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, LaserWeaponParameters.FireSocketName);
}

void UAircraftWeapon::SetupFlameThrowerWeapon(const FInitWeaponStateFlameThrower& FlameWeaponParameters)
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

	FlameWeapon->SetIsAircraftWeapon(true);
	M_TWeapons.Add(FlameWeapon);
	UpdateRangeBasedOnWeapons();
	M_WeaponIndexToSocket.Add(WeaponIndex, FlameWeaponParameters.FireSocketName);
}

void UAircraftWeapon::SetupMultiProjectileWeapon(FInitWeaponStateMultiProjectile MultiProjectileState)
{
	SetOwningPlayer(MultiProjectileState.OwningPlayer);

	// Strafe cannons (the Ho 229's MK 108): set up in the Blueprint as projectile guns, fired as strafe guns like the
	// MGs (beaten zone, timed impacts, fire loop + impact churn). -AircraftStrafeLegacyGuns keeps the projectiles.
	if (UWeaponStateAircraftStrafeGun::GetIsStrafeCannon(MultiProjectileState.GetWeaponNameEnum())
		&& not UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested())
	{
		FInitWeaponStateMultiTrace StrafeCannonState;
		static_cast<FInitWeaponStateDirectHit&>(StrafeCannonState) =
			static_cast<const FInitWeaponStateDirectHit&>(MultiProjectileState);
		StrafeCannonState.FireSocketNames = MultiProjectileState.FireSocketNames;
		StrafeCannonState.bUseOwnerFireDirection = true;
		StrafeCannonState.TraceProjectileType = UWeaponStateAircraftStrafeGun::StrafeCannonTracerType;
		SetupMultiTraceWeapon(StrafeCannonState);
		return;
	}

	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (!World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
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
	MultiProjectile->SetIsAircraftWeapon(true);
	SetupAircraftCannonAudio(*MultiProjectile, MultiProjectileState.MeshComponent);
	UpdateRangeBasedOnWeapons();
	// A weapon set up without sockets fires from the origin of its mesh.
	M_WeaponIndexToSocket.Add(WeaponIndex, MultiProjectileState.FireSocketNames.IsEmpty()
		                                       ? NAME_None
		                                       : MultiProjectileState.FireSocketNames[0]);
	// Ensures valid projectile manager. If not valid yet, it will be set by callback and retrospectively set
	// the reference on the weapon state.
	if(GetIsProjectileManagerLoaded())
	{
		MultiProjectile->SetupProjectileManager(M_ProjectileManager.Get());
	}
}

void UAircraftWeapon::SetupAircraftCannonAudio(UWeaponStateMultiProjectile& Cannon, UMeshComponent* MeshComponent)
{
	// 15-25 mm aircraft cannons (the MG 151/20) get the cannon fire loop and a 20 mm ground impact per projectile; other
	// projectile weapons (bombs, the MK 108, the BK 5) keep their Blueprint sounds.
	const UAircraftGunAudioDataAsset* const Data = UAircraftGunAudioDataAsset::Get();
	if (Data == nullptr || not Data->GetIsCannonCalibre(Cannon.GetRawWeaponData().WeaponCalibre))
	{
		return;
	}
	Cannon.SetAircraftGunAudio(UAircraftGunAudioPlayer::Create(
		&Cannon, EAircraftGunAudioKind::Cannon, MeshComponent, Cannon.GetProjectileCount(),
		GetNameSafe(GetOwner()) + TEXT(".") + Cannon.GetName()));
}

void UAircraftWeapon::ForceInstantReloadAllWeapons()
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

void UAircraftWeapon::ForceSetAllWeaponsFullyReloaded()
{
	ForceInstantReloadAllWeapons();
}

void UAircraftWeapon::AllWeaponsStopFire(const bool bStopReload, const bool bStopCoolDown)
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

void UAircraftWeapon::AllWeaponsFire(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_TargetingData.SetTargetActor(TargetActor);

	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->Fire(M_TargetingData.GetActiveTargetLocation());
	}
}

void UAircraftWeapon::AllWeaponsFireAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_TargetingData.SetTargetGround(TargetLocation);

	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		EachWeapon->Fire(M_TargetingData.GetActiveTargetLocation());
	}
}

void UAircraftWeapon::UpdateGroundTargetLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_TargetingData.SetTargetGround(TargetLocation);
}


float UAircraftWeapon::GetTotalReloadTimeOfWeapons()
{
	float AccumulativeReloadTime = 0.f;
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not GetIsValidWeapon(EachWeapon))
		{
			continue;
		}
		AccumulativeReloadTime += EachWeapon->GetRawWeaponData().ReloadSpeed;
	}
	return AccumulativeReloadTime;
}

bool UAircraftWeapon::GetIsValidWeapon(const UWeaponState* Weapon) const
{
	if (IsValid(Weapon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Invalid weapon state on AircraftWeapon : " + GetName());
	return false;
}

void UAircraftWeapon::BeginPlay_SetupCallbackToProjectileManager()
{
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState)
	{
		return;
	}
	TWeakObjectPtr<UAircraftWeapon> WeakThis(this);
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

void UAircraftWeapon::OnProjectileManagerLoaded(const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager)
{
	if (not IsValid(ProjectileManager))
	{
		RTSFunctionLibrary::ReportError("OnProjectileManagerLoaded: ProjectileManager is not valid"
			"\n For HullWeaponComponent: " + GetName());
	}
	for (const auto EachMountedWeapon : M_TWeapons)
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(EachMountedWeapon, ProjectileManager);
	}
	// In case the projectile manager is loaded before the weapon; we use the weak reference to set it up on
	// added weapons.
	M_ProjectileManager = ProjectileManager;
}

void UAircraftWeapon::UpdateRangeBasedOnWeapons()
{
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not IsValid(EachWeapon))
		{
			RTSFunctionLibrary::ReportError(
				"Invalid weapon for aircraft weapon: " + GetName() +
				" at function: UAircraftWeapon::UpdateRangeBasedOnWeapons");
		}
	}
	M_WeaponRangeData.RecalculateRangeFromWeapons(M_TWeapons);
}

bool UAircraftWeapon::EnsureWorldIsValid()
{
	if (IsValid(M_WorldSpawnedIn))
	{
		return true;
	}
	M_WorldSpawnedIn = GetWorld();
	return IsValid(M_WorldSpawnedIn);
}

bool UAircraftWeapon::EnsureAircraftWeaponMeshIsValid() const
{
	if (not M_AircraftWeaponMesh.IsValid())
	{
		RTSFunctionLibrary::ReportError("Invalid AircraftWeaponMesh on AircraftWeapon: " + GetName());
		return false;
	}
	return true;
}

bool UAircraftWeapon::EnsureAircraftOwnerIsValid() const
{
	if (not M_AircraftOwner.IsValid())
	{
		RTSFunctionLibrary::ReportError("Invalid AircraftOwner on AircraftWeapon: " + GetName());
		return false;
	}
	return true;
}

bool UAircraftWeapon::GetIsProjectileManagerLoaded() const
{
	return M_ProjectileManager.IsValid();
}

FVector UAircraftWeapon::GetDirectionVectorToTarget(const FVector& TargetLocation, const FVector& StartLocation) const
{
	return TargetLocation - StartLocation;
}
