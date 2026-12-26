#include "RTS_Survival/Weapons/BombComponent/BombActor/BombActor.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Weapons/Net/Warheads.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "RTS_Survival/Audio/FarLaunch/FarLaunchAudioSubsystem.h"
#include "RTS_Survival/Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Physics/FRTS_PhysicsHelper.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSAircraftRocket, Log, All);

namespace AircraftRocketPrivate
{
	// Each rocket lands within this circle around the target, wider for every point of accuracy below 100.
	constexpr float ScatterRadiusCm = 100.f;
	constexpr float ScatterRadiusPerMissingAccuracyCm = 4.f;
	// A rocket that does not go through the armour still shakes the vehicle.
	constexpr float BouncedDamageShare = 0.25f;
	// Longer than any dive's distance takes: a rocket that met nothing by then is gone.
	constexpr float MaxFlightSeconds = 4.f;
}

ABombActor::ABombActor()
{
	// Only while a rocket flies.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	M_BombMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BombMesh"));
	M_BombMeshComp->SetMobility(EComponentMobility::Movable);
	M_BombMeshComp->SetSimulatePhysics(false);
	M_BombMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision); // we use traces instead
	RootComponent = M_BombMeshComp;

	M_ProjectileMovementComp = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	M_ProjectileMovementComp->UpdatedComponent = M_BombMeshComp;
	M_ProjectileMovementComp->bRotationFollowsVelocity = true;
	M_ProjectileMovementComp->bShouldBounce = false;
	M_ProjectileMovementComp->ProjectileGravityScale = M_GravityFallSpeedMlt;
	M_ProjectileMovementComp->bAutoActivate = false; // activate when we drop
}
void ABombActor::BeginPlay()
{
	Super::BeginPlay();
	// start hidden/inactive
	SetBombDormant();
}

void ABombActor::InitBombActor(const FWeaponData& NewWeaponData,
                               const uint8 OwningPlayer,
                               UStaticMesh* BombMesh,
                               UBombComponent* OwningComponent,
                               const float GravitySpeedMlt, const float InitialSpeed, const FBombFXSettings& BombSettings)
{
	if (OwningPlayer <= 0)
	{
		RTSFunctionLibrary::ReportError("Invalid owning player provided to init bomb with!"
			"\n OwningPlayer: <=0");
	}
	if (!M_BombMeshComp)
	{
		RTSFunctionLibrary::ReportError("No bomb mesh component on: " + GetName());
		return;
	}

	M_WeaponData = NewWeaponData;
#if RTS_WITH_MAP_TESTS
	if (BombSettings.bM_IsRocket)
	{
		FParse::Value(FCommandLine::Get(), TEXT("AircraftRocketDamage="), M_WeaponData.BaseDamage);
	}
#endif
	M_OwningPlayer = OwningPlayer;
	M_Owner = OwningComponent;
	M_BombSettings = BombSettings;

	if (!BombMesh)
	{
		RTSFunctionLibrary::ReportError("Invalid BombMesh on init of: " + GetName());
	}
	else
	{
		M_BombMeshComp->SetStaticMesh(BombMesh);
	}

	(void)EnsureOwnerIsValid();

	if (GravitySpeedMlt > 0.f)
	{
		M_GravityFallSpeedMlt = GravitySpeedMlt;
		M_ProjectileMovementComp->ProjectileGravityScale = M_GravityFallSpeedMlt;
	}
	M_InitialSpeed = InitialSpeed;

	// Only half of the filter: PreformAsyncLineTrace adds the ignore mask of the owner to every trace.
	M_TraceChannel = FRTSPlayerCollision::GetWeaponTraceChannel(OwningPlayer);
}

void ABombActor::ActivateBomb(const FTransform& LaunchTransform, const TWeakObjectPtr<AActor> TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (!M_bIsDormant)
	{
		RTSFunctionLibrary::ReportError("ActivateBomb called but already active: " + GetName());
		return;
	}

	SetActorTransform(LaunchTransform);
	SetActorScale3D(M_BombSettings.M_BombScale);

	M_bIsDormant = false;
	SetActorHiddenInGame(false);

	// Ensure movement is ready and fresh
	if (M_ProjectileMovementComp)
	{
		M_ProjectileMovementComp->SetUpdatedComponent(M_BombMeshComp);
		M_ProjectileMovementComp->ProjectileGravityScale = M_GravityFallSpeedMlt;
		M_ProjectileMovementComp->StopMovementImmediately();
		M_ProjectileMovementComp->InitialSpeed = M_InitialSpeed;
		M_ProjectileMovementComp->MaxSpeed = 0.f; // no cap
		M_ProjectileMovementComp->Activate(true);

		// OPTION B: forward release (keep plane forward speed + gravity)
		const FVector ForwardVel = GetActorForwardVector() * M_InitialSpeed;

		// If we have a target, nudge the XY direction toward it; otherwise keep forward
		const FVector StartLoc = GetActorLocation();
		const FVector ChosenVel = TargetActor.IsValid()
			? ComputeNudgedVelocityXY(ForwardVel, StartLoc, TargetActor)
			: ForwardVel;

		M_ProjectileMovementComp->Velocity = ChosenVel;
	}

	// Start tracing slightly later to avoid immediate self-hits / zero-length sweeps
	if (const UWorld* W = GetWorld())
	{
		M_LastTraceTime = W->GetTimeSeconds();
		W->GetTimerManager().SetTimer(
			M_TraceTimerHandle,
			this,
			&ABombActor::PreformAsyncLineTrace,
			0.2f,     // interval
			true,     // looping
			0.05f     // initial delay
		);
	}
}

void ABombActor::ActivateBombAtLocation(const FTransform& LaunchTransform, const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not M_bIsDormant)
	{
		RTSFunctionLibrary::ReportError("ActivateBombAtLocation called but already active: " + GetName());
		return;
	}

	SetActorTransform(LaunchTransform);
	SetActorScale3D(M_BombSettings.M_BombScale);

	M_bIsDormant = false;
	SetIsShown(true);

	if (M_ProjectileMovementComp)
	{
		M_ProjectileMovementComp->SetUpdatedComponent(M_BombMeshComp);
		M_ProjectileMovementComp->ProjectileGravityScale = M_GravityFallSpeedMlt;
		M_ProjectileMovementComp->StopMovementImmediately();
		M_ProjectileMovementComp->InitialSpeed = M_InitialSpeed;
		M_ProjectileMovementComp->MaxSpeed = 0.f;
		M_ProjectileMovementComp->Activate(true);

		const FVector ForwardVel = GetActorForwardVector() * M_InitialSpeed;
		M_ProjectileMovementComp->Velocity = M_BombSettings.bM_IsRocket
			                                     ? GetRocketVelocity(TargetLocation)
			                                     : ComputeNudgedVelocityXYToLocation(
				                                     ForwardVel,
				                                     GetActorLocation(),
				                                     TargetLocation);
	}

	if (M_BombSettings.bM_IsRocket)
	{
		StartRocketFlight();
		return;
	}

	if (const UWorld* W = GetWorld())
	{
		M_LastTraceTime = W->GetTimeSeconds();
		W->GetTimerManager().SetTimer(
			M_TraceTimerHandle,
			this,
			&ABombActor::PreformAsyncLineTrace,
			0.2f,
			true,
			0.05f
		);
	}
}

FVector ABombActor::GetRocketVelocity(const FVector& TargetLocation) const
{
	using namespace AircraftRocketPrivate;
	const float MissingAccuracy = FMath::Clamp(100.f - M_WeaponData.Accuracy, 0.f, 100.f);
	const FVector2D Scatter = FMath::RandPointInCircle(
		ScatterRadiusCm + MissingAccuracy * ScatterRadiusPerMissingAccuracyCm);
	return (TargetLocation + FVector(Scatter, 0.f) - GetActorLocation()).GetSafeNormal() * M_InitialSpeed;
}

void ABombActor::StartRocketFlight()
{
	SetActorRotation(M_ProjectileMovementComp->Velocity.Rotation());
	M_LastRocketLocation = GetActorLocation();
	M_RocketFlightSeconds = 0.f;
	for (UNiagaraSystem* const Trail : M_BombSettings.M_RocketTrails)
	{
		UNiagaraComponent* const Component = UNiagaraFunctionLibrary::SpawnSystemAttached(
			Trail, M_BombMeshComp, NAME_None, FVector::ZeroVector, M_BombSettings.M_RocketTrailRotation,
			EAttachLocation::SnapToTarget, true);
		if (IsValid(Component))
		{
			Component->SetWorldScale3D(M_BombSettings.M_RocketTrailScale);
			M_RocketTrailComponents.Add(Component);
		}
	}
	SetActorTickEnabled(true);
	UE_LOG(LogRTSAircraftRocket, Verbose, TEXT("RTS_ROCKET_LAUNCH rocket=%s at=%s velocity=%s trails=%d"), *GetName(),
	       *GetActorLocation().ToCompactString(), *M_ProjectileMovementComp->Velocity.ToCompactString(),
	       M_RocketTrailComponents.Num());
}

void ABombActor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* const World = GetWorld();
	if (M_bIsDormant || not M_BombSettings.bM_IsRocket || not IsValid(World))
	{
		return;
	}
	M_RocketFlightSeconds += DeltaSeconds;
	if (M_RocketFlightSeconds > AircraftRocketPrivate::MaxFlightSeconds)
	{
		SetBombDormant();
		return;
	}
	// A guest's copy explodes where the host says it did.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const FVector Location = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AircraftRocketTrace), false, this);
	Params.bReturnPhysicalMaterial = true;
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Params, M_OwningPlayer);
	FHitResult Hit;
	const bool bHasHit = World->LineTraceSingleByChannel(Hit, M_LastRocketLocation, Location, M_TraceChannel, Params);
	M_LastRocketLocation = Location;
	if (bHasHit)
	{
		OnHit(Hit);
	}
}

float ABombActor::GetRocketDamageShare(const FHitResult& Hit) const
{
	AActor* Receiver = nullptr;
	UArmorCalculation* const Armor = FRTSWeaponHelpers::GetArmorAndActorOrParentFromHit(Hit, Receiver);
	if (not IsValid(Armor))
	{
		return 1.f;
	}
	float RawArmor = 0.f;
	float ArmorPen = M_WeaponData.ArmorPen;
	EArmorPlate Plate = EArmorPlate::Plate_Front;
	const float EffectiveArmor = Armor->GetEffectiveArmorOnHit(
		Hit.Component, Hit.Location, Hit.TraceEnd - Hit.TraceStart, Hit.ImpactNormal, RawArmor, ArmorPen, Plate);
	return EffectiveArmor < ArmorPen ? 1.f : AircraftRocketPrivate::BouncedDamageShare;
}

void ABombActor::StopRocketTrails()
{
	for (UNiagaraComponent* const Trail : M_RocketTrailComponents)
	{
		if (IsValid(Trail))
		{
			Trail->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Trail->Deactivate();
		}
	}
	M_RocketTrailComponents.Reset();
}

void ABombActor::SetIsShown(const bool bIsShown)
{
	if (not M_BombSettings.bM_IsRocket)
	{
		SetActorHiddenInGame(not bIsShown);
		return;
	}
	SetActorHiddenInGame(false);
	M_BombMeshComp->SetHiddenInGame(not bIsShown);
}

float ABombActor::ComputeNudgeAlpha(const float PlanarDist) const
{
	// Max possible alpha (hard cap)
	constexpr float K_MaxAlpha = 0.95f;

	// How much of alpha comes from distance vs. accuracy
	constexpr float K_DistanceFrac = 0.80f;               // 80% from distance
	constexpr float K_AccuracyFrac = 1.0f - K_DistanceFrac; // 20% from accuracy

	// Distance scaling: reach full distance contribution at this range
	constexpr float K_FullDistUU = 4000.0f;

	// Accuracy determined by weapon data.
	const float WeaponDataAcc  = FMath::Clamp(M_WeaponData.Accuracy / 100.0f, 0.0f, 1.0f);
	
	if(M_WeaponData.Accuracy >=90 || PlanarDist <= 1500)
	{
		return K_MaxAlpha * WeaponDataAcc;
	}

	// Normalize terms to [0,1]
	const float DistFactor  = FMath::Clamp(PlanarDist / K_FullDistUU, 0.0f, 1.0f);

	// Weighted contributions
	const float DistAlpha      = DistFactor * K_DistanceFrac;   // up to 0.80
	const float AccuracyAlpha  = WeaponDataAcc * K_AccuracyFrac;   // up to 0.20 at 100 accuracy

	// Combine and apply cap
	const float Alpha01 = FMath::Clamp(DistAlpha + AccuracyAlpha, 0.0f, 1.0f);
	return Alpha01 * K_MaxAlpha; // max is 0.95
}


FVector ABombActor::ComputeNudgedVelocityXY(const FVector& BaseVel, const FVector& StartLoc, const TWeakObjectPtr<AActor> TargetActor) const
{
	if (not TargetActor.IsValid())
	{
		return BaseVel;
	}

	const FVector TargetLoc = TargetActor->GetActorLocation();
	return ComputeNudgedVelocityXYToLocation(BaseVel, StartLoc, TargetLoc);
}

FVector ABombActor::ComputeNudgedVelocityXYToLocation(const FVector& BaseVel, const FVector& StartLoc,
                                                      const FVector& TargetLoc) const
{
	// Each bomb aims at its own random point around the target so a salvo disperses instead of stacking.
	const FVector ScatteredTargetLoc = ApplyBombScatter(TargetLoc, BaseVel);
	return ComputeVelocityTowardAimPoint(BaseVel, StartLoc, ScatteredTargetLoc);
}

FVector ABombActor::ApplyBombScatter(const FVector& TargetLoc, const FVector& BaseVel) const
{
	// Scatter radius at 100 accuracy, plus this much per accuracy point below 100 (bombs sit at 70-90).
	constexpr float BombScatterBaseRadiusUU = 400.f;
	constexpr float BombScatterRadiusPerMissingAccuracyUU = 30.f;
	// Bombs spread further along the flight path than across it.
	constexpr float BombScatterAlongTrackMlt = 1.3f;

	const float MissingAccuracy = FMath::Clamp(100.f - M_WeaponData.Accuracy, 0.f, 100.f);
	const float CrossTrackRadius = BombScatterBaseRadiusUU + MissingAccuracy * BombScatterRadiusPerMissingAccuracyUU;
	const float AlongTrackRadius = CrossTrackRadius * BombScatterAlongTrackMlt;

	FVector AlongTrack = BaseVel.GetSafeNormal2D();
	if (AlongTrack.IsNearlyZero())
	{
		AlongTrack = FVector::ForwardVector;
	}
	const FVector CrossTrack(-AlongTrack.Y, AlongTrack.X, 0.f);

	// Uniform point in the ellipse.
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const float RadiusFraction = FMath::Sqrt(FMath::FRand());
	const FVector Offset = AlongTrack * (FMath::Cos(Angle) * RadiusFraction * AlongTrackRadius)
		+ CrossTrack * (FMath::Sin(Angle) * RadiusFraction * CrossTrackRadius);
	return TargetLoc + Offset;
}

FVector ABombActor::ComputeVelocityTowardAimPoint(const FVector& BaseVel, const FVector& StartLoc,
                                                  const FVector& TargetLoc) const
{
	const float PlanarDist  = FVector::Dist2D(StartLoc, TargetLoc);
	if (PlanarDist < 1.f)
	{
		// nearly overhead → no nudge
		return BaseVel;
	}
	const float Alpha = ComputeNudgeAlpha(PlanarDist);

	// Effective gravity from world and projectile settings (UE gravity is negative Z)
	const float GravityZ = (GetWorld() ? GetWorld()->GetGravityZ() : -980.f) *
		(M_ProjectileMovementComp ? M_ProjectileMovementComp->ProjectileGravityScale : 1.f);

	// 1) First try: closed-form ballistic that hits using current InitialSpeed (low arc)
	bool bSolvedWithFixedSpeed = false;
	FVector IdealVel = SolveBallisticVelocity_FixedSpeed(
		StartLoc, TargetLoc, M_InitialSpeed, GravityZ, /*bPreferLowArc=*/true, bSolvedWithFixedSpeed);

	// 2) Fallback: exact time-based solution (adjusts speed as needed) → guaranteed hit path
	if (not bSolvedWithFixedSpeed)
	{
		const float t = SuggestFlightTime(StartLoc, TargetLoc, M_InitialSpeed);
		IdealVel = SolveBallisticVelocity_ByTime(StartLoc, TargetLoc, t, GravityZ);
	}
	// 3) Blend base forward-release toward the ideal “hit” velocity using alpha
	return BlendVelocityByAlpha(BaseVel, IdealVel, Alpha);
}



void ABombActor::SetBombDormant()
{
	if (M_bIsDormant)
	{
		RTSFunctionLibrary::ReportError("SetBombDormant called but already dormant: " + GetName());
		return;
	}

	M_bIsDormant = true;
	SetIsShown(false);
	StopRocketTrails();
	SetActorTickEnabled(false);

	if (M_ProjectileMovementComp)
	{
		M_ProjectileMovementComp->StopMovementImmediately();
		M_ProjectileMovementComp->Deactivate();
	}

	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_TraceTimerHandle);
	}
}


bool ABombActor::EnsureOwnerIsValid() const
{
	if (!M_Owner.IsValid())
	{
		RTSFunctionLibrary::ReportError("Bomb owner invalid for: " + GetName());
		return false;
	}
	return true;
}

void ABombActor::PreformAsyncLineTrace()
{
	if (!GetWorld())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const double DeltaTime = Now - M_LastTraceTime;
	M_LastTraceTime = Now;

	const FVector StartLoc = GetActorLocation();
	const FVector Vel = M_ProjectileMovementComp->Velocity;
	const FVector EndLoc = StartLoc + Vel * DeltaTime * 1.1f; // margin

	FCollisionQueryParams Params(FName(TEXT("BombTrace")), false, this);
	Params.bTraceComplex = false;
	Params.bReturnPhysicalMaterial = true;
	// The bomb falls through the units of its owner and its allies.
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Params, M_OwningPlayer);

	FTraceDelegate TraceDel;
	TraceDel.BindUObject(this, &ABombActor::OnAsyncTraceComplete);

	GetWorld()->AsyncLineTraceByChannel(
		EAsyncTraceType::Single,
		StartLoc,
		EndLoc,
		M_TraceChannel,
		Params,
		FCollisionResponseParams::DefaultResponseParam,
		&TraceDel
	);
}

void ABombActor::OnAsyncTraceComplete(const FTraceHandle& /*Handle*/, FTraceDatum& Datum)
{
	if (Datum.OutHits.Num() <= 0)

	{
		return;
	}
	OnHit(Datum.OutHits[0]);
}

void ABombActor::OnHit(const FHitResult& Result)
{
	const ERTSSurfaceType HitSurfaceType = FRTS_PhysicsHelper::GetRTSSurfaceType(Result.PhysMaterial);
	if (M_NetShot)
	{
		RTSWeaponReplay::NoteWarhead(*this, M_NetShot, Result, uint8(HitSurfaceType));
		M_NetShot = 0;
	}
	RequestCrater(Result.ImpactPoint, Result.ImpactNormal, Result.GetActor());
	// Before the damage: a dead target takes its armour with it.
	const float DamageShare = M_BombSettings.bM_IsRocket ? GetRocketDamageShare(Result) : 1.f;
	if (M_BombSettings.bM_IsRocket)
	{
		UE_LOG(LogRTSAircraftRocket, Verbose, TEXT("RTS_ROCKET_HIT rocket=%s target=%s component=%s share=%.2f at=%s"),
		       *GetName(), *GetNameSafe(Result.GetActor()), *GetNameSafe(Result.GetComponent()), DamageShare,
		       *Result.ImpactPoint.ToCompactString());
	}
	OnHitActor(Result.GetActor(), Result.Location, HitSurfaceType, DamageShare);
	SetBombDormant();
}

void ABombActor::RequestCrater(const FVector& Location, const FVector& Normal, const AActor* HitActor) const
{
	// Bombs on a landscape leave a bomb crater sized by their explosive weight (their calibre is only TNT / 10, which
	// would pick a 25 mm shell crater for a 250 kg bomb); a bomb without a charge falls back to its calibre. A rocket's
	// charge is in grams, not kilograms: it leaves the crater of a shell of its calibre.
	if (M_WeaponData.TNTExplosiveGrams > 0.f && not M_BombSettings.bM_IsRocket)
	{
		UPurpleDeathGrowthSubsystem::NoteBomb(this, Location, M_WeaponData.TNTExplosiveGrams);
		ULandscapeImpactDecalSubsystem::RequestBombImpactDecal(this, M_WeaponData.WeaponName,
		                                                       M_WeaponData.TNTExplosiveGrams,
		                                                       Location, Normal, HitActor);
		return;
	}
	UPurpleDeathGrowthSubsystem::NoteExplosion(this, Location, M_WeaponData.WeaponCalibre);
	ULandscapeImpactDecalSubsystem::RequestImpactDecal(this, M_WeaponData.WeaponCalibre, Location, Normal, HitActor);
}

void ABombActor::OnHitActor(
	AActor* HitActor,
	const FVector& HitLocation,
	const ERTSSurfaceType HitSurface,
	const float DamageShare)
{
	SpawnExplosion(HitLocation, HitSurface);
	HitActor = FRTSWeaponHelpers::GetHitActorAdjustedForChildActorComponents(HitActor);
	HandleAoe(HitLocation, HitActor);
	if (not HitActor)
	{
		return;
	}

	const float FluxRatio = M_WeaponData.DamageFlux / 100;
	M_DamageEvent.HitInfo.Location = HitLocation;
	const float FullDamage = DamageShare * M_WeaponData.BaseDamage * (1 + FMath::RandRange(-FluxRatio, FluxRatio));
	RTS_MAPTEST_DAMAGE_ATTACKER_SCOPE(M_OwningPlayer);
	if (HitActor->TakeDamage(FullDamage, M_DamageEvent, nullptr, this) == 0)
	{
		if (M_Owner.IsValid())
		{
			M_Owner->OnBombKilledActor(HitActor);
		}
	}
}


namespace BombActorFilePrivate
{
	// Aircraft bombs blast soldiers in the open: splash on squad units is multiplied by this on top of the bomb's
	// shrapnel damage. Vehicles and buildings keep the plain splash.
	constexpr float BombAoeInfantryDamageMlt = 2.5f;
}

void ABombActor::HandleAoe(const FVector& HitLocation, AActor* PrimaryHitActor)
{
	if (M_WeaponData.ShrapnelRange <= 0.0f)
	{
		return;
	}

	TArray<TWeakObjectPtr<AActor>> ActorsToIgnore;
	if (IsValid(PrimaryHitActor))
	{
		ActorsToIgnore.Add(PrimaryHitActor);
	}

	using namespace DeveloperSettings::GameBalance::Weapons::ImpactAOE;
	const float MaxArmorDamaged = M_WeaponData.ShrapnelPen * 1.5f;
	const float DamageFallOff = FRTSWeaponHelpers::GetAoEFalloffExponentFromShrapnelParticles(
		M_WeaponData.ShrapnelParticles,
		AOEMaxParticlesScaleDamageFallOffExponent,
		AOEMinParticlesScaleDamageFallOffExponent);
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		this,
		HitLocation,
		M_WeaponData.ShrapnelRange,
		M_WeaponData.ShrapnelDamage,
		DamageFallOff,
		M_WeaponData.ShrapnelPen,
		1.0f,
		MaxArmorDamaged,
		M_WeaponData.DamageType,
		FAoeInstigator::HostilesOf(M_OwningPlayer),
		EShieldDamageSource::AreaOfEffect,
		ActorsToIgnore,
		EVehicleModuleSplashPolicy::Ignore,
		static_cast<EWeaponShellType>(0),
		EAoeFalloffDistance::ActorOrigin,
		M_BombSettings.bM_IsRocket ? 1.f : BombActorFilePrivate::BombAoeInfantryDamageMlt);
}

void ABombActor::SpawnExplosion(const FVector& Location, const ERTSSurfaceType HitSurface) const
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	if (M_BombSettings.M_ImpactVfx.Contains(HitSurface))
	{
		const FRTSSurfaceImpactData Data = M_BombSettings.M_ImpactVfx.FindRef(HitSurface);
		USoundCue* Sound = Data.ImpactSound;
		UNiagaraSystem* Vfx = Data.ImpactEffect;
		if (IsValid(Vfx))
		{
			// Spawn the explosion effect
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Vfx, Location,
			                                               FRotator(1.f), M_BombSettings.M_ImpactScale);
		}
		if (IsValid(Sound))
		{
			UFarLaunchAudioSubsystem::PlayImpactSoundAtLocation(World, Sound, Location,
			                                                    M_BombSettings.M_ImpactAttenuation,
			                                                    M_BombSettings.M_ImpactConcurrency);
		}
		return;
	}
	const FString SurfaceString = FRTS_PhysicsHelper::GetSurfaceTypeString(HitSurface);
	RTSFunctionLibrary::ReportError(
		"The impact vfx for bomb: " + GetName() + " does not contain a surface: " +
		SurfaceString + " in the impact vfx map.");
}

FVector ABombActor::SolveBallisticVelocity_FixedSpeed(
	const FVector& Start, const FVector& Target,
	const float Speed, const float GravityZ, const bool bPreferLowArc, bool& bOutSolved) const
{
	bOutSolved = false;

	const FVector Delta   = Target - Start;
	const FVector DeltaXY = FVector(Delta.X, Delta.Y, 0.f);
	const float   d       = DeltaXY.Size();
	const float   Dz      = Delta.Z;

	const float g = -GravityZ; // positive magnitude
	if (g <= KINDA_SMALL_NUMBER || Speed <= KINDA_SMALL_NUMBER || d <= KINDA_SMALL_NUMBER)
	{
		return FVector::ZeroVector;
	}

	const float S2 = Speed * Speed;
	const float S4 = S2 * S2;

	// Discriminant for existence of fixed-speed ballistic solution
	const float RootTerm = S4 - g * (g * d * d + 2.f * Dz * S2);
	if (RootTerm < 0.f)
	{
		return FVector::ZeroVector; // no solution with this speed
	}

	const float SqrtTerm = FMath::Sqrt(FMath::Max(0.f, RootTerm));

	// tan(theta) solutions
	const float Denom = g * d;
	const float TanThetaLow  = (S2 - SqrtTerm) / Denom;
	const float TanThetaHigh = (S2 + SqrtTerm) / Denom;
	const float TanTheta     = bPreferLowArc ? TanThetaLow : TanThetaHigh;

	const float CosTheta = 1.f / FMath::Sqrt(1.f + TanTheta * TanTheta);
	const float SinTheta = TanTheta * CosTheta;

	const FVector DirXY = d > KINDA_SMALL_NUMBER ? (DeltaXY / d) : FVector(1, 0, 0);

	// v0 = s*(cosθ * dirXY + sinθ * ẑ)
	const FVector V0 = Speed * (DirXY * CosTheta + FVector(0, 0, 1) * SinTheta);
	bOutSolved = true;
	return V0;
}

FVector ABombActor::SolveBallisticVelocity_ByTime(
	const FVector& Start, const FVector& Target,
	const float Time, const float GravityZ) const
{
	// v0 = (Δ - 0.5*g*t^2) / t
	const FVector Delta = Target - Start;
	const FVector g(0.f, 0.f, GravityZ);
	return (Delta - 0.5f * g * Time * Time) / Time;
}

float ABombActor::SuggestFlightTime(const FVector& Start, const FVector& Target, const float BaseSpeed) const
{
	// Use planar range for an intuitive time guess and clamp to keep arcs sane.
	const float d = FVector::Dist2D(Start, Target);
	const float v = FMath::Max(BaseSpeed, 10.f);

	// rough guess: time ≈ planar_distance / base_speed
	float t = d / v;

	// clamp: short hops feel snappy, long throws don’t get extreme Z
	t = FMath::Clamp(t, 0.25f, 5.0f);
	return t;
}

FVector ABombActor::BlendVelocityByAlpha(const FVector& BaseVel, const FVector& IdealVel, const float Alpha) const
{
	const float BaseSpeed  = BaseVel.Size();
	const float IdealSpeed = IdealVel.Size();

	// If the ideal is degenerate for some reason, keep base
	if (IdealSpeed < KINDA_SMALL_NUMBER)
	{
		return BaseVel;
	}

	// Blend directions (approximate slerp via normalized lerp), then blend speeds
	const FVector BaseDir  = BaseSpeed  > KINDA_SMALL_NUMBER ? (BaseVel  / BaseSpeed)  : (IdealVel / IdealSpeed);
	const FVector IdealDir = IdealVel / IdealSpeed;

	const FVector BlendedDir = (BaseDir * (1.f - Alpha) + IdealDir * Alpha).GetSafeNormal();
	const float   BlendedSpd = FMath::Lerp(BaseSpeed, IdealSpeed, Alpha);

	return BlendedDir * BlendedSpd;
}

void ABombActor::NetNoteBomb(const AActor& Aircraft, const uint8 Rack)
{
	if (not M_ProjectileMovementComp)
	{
		return;
	}
	FRTSNetShellLaunch Launch;
	Launch.Kind = ERTSNetShellKind::Bomb;
	Launch.Owner = FRTSNetEventNotes::AddressOf(Aircraft);
	Launch.Position = GetActorLocation();
	Launch.Direction = M_ProjectileMovementComp->Velocity.Rotation();
	Launch.Speed = M_ProjectileMovementComp->Velocity.Size();
	Launch.Extra[0] = Rack;
	M_NetShot = FRTSNetEventNotes::NoteShellLaunched(*this, Launch);
}

void ABombActor::NetCopy_Launch(const FRTSNetShellLaunch& Launch, UWeaponStateProjectile*, const float Late)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not M_ProjectileMovementComp || not M_BombMeshComp)
	{
		return;
	}
	const FVector Velocity = Launch.Direction.Vector() * Launch.Speed;
	const double Gravity = GetWorld()->GetGravityZ() * M_GravityFallSpeedMlt;
	SetActorLocationAndRotation(RTSWeaponReplay::Position(Launch.Position, Velocity, Gravity, Late), Launch.Direction);
	SetActorScale3D(M_BombSettings.M_BombScale);
	M_bIsDormant = false;
	SetIsShown(true);
	M_ProjectileMovementComp->SetUpdatedComponent(M_BombMeshComp);
	M_ProjectileMovementComp->ProjectileGravityScale = M_GravityFallSpeedMlt;
	M_ProjectileMovementComp->MaxSpeed = 0.f;
	M_ProjectileMovementComp->bSweepCollision = false;
	M_ProjectileMovementComp->Activate(true);
	M_ProjectileMovementComp->Velocity = Velocity + FVector::UpVector * Gravity * Late;
	if (M_BombSettings.bM_IsRocket)
	{
		StartRocketFlight();
	}
}

void ABombActor::NetCopy_Impact(const FRTSNetShellImpact& Impact, const float Late)
{
	SetActorLocation(Impact.Position);
	RequestCrater(Impact.Position, Impact.Normal, M_NetHitActor.Get());
	SpawnExplosion(Impact.Position, ERTSSurfaceType(Impact.Surface));
	// A rocket's copy may have run out of flight time already.
	if (not M_bIsDormant)
	{
		SetBombDormant();
	}
}
