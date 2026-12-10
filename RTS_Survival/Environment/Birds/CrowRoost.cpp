// Copyright (C) Bas Blokzijl - All rights reserved.


#include "CrowRoost.h"

#include "BirdFlock.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "AudioDevice.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace CrowRoostConstants
{
	constexpr float GroundTraceUp = 5000.f;
	constexpr float GroundTraceDown = 20000.f;

	// Instances that are not shown stay in their instanced mesh (so instance index == crow index) at this scale.
	constexpr float HiddenInstanceScale = 0.001f;

	// A retired hit body lives on this long: the weapon that killed the crow still uses the actor in the same frame.
	constexpr float RetiredProxyLifeSpan = 1.f;
	// Returned from TakeDamage when the damage amount itself is zero; weapons read 0 as "killed a unit".
	constexpr float MinReportedDamage = 1.f;
	// Weapons cycle through up to four aim points on a target.
	constexpr int32 AimPointCount = 4;

	constexpr float TakeOffSpeed = 300.f;
	// Upward share of the take-off direction, next to the horizontal flee direction.
	constexpr float TakeOffClimb = 0.9f;
	constexpr float Acceleration = 2600.f;
	// A fleeing crow starts circling this close to its flee target, or when the flight took this much longer than
	// the straight line would.
	constexpr float FleeArriveDistance = 350.f;
	constexpr float FleeTimeOutFactor = 1.6f;
	constexpr float FleeDistanceVariation = 0.25f;
	constexpr float OrbitRadiusVariation = 0.2f;
	// How far ahead on its circle a circling crow aims, in radians.
	constexpr float OrbitLeadRadians = 0.6f;
	constexpr float CirclingJinkScale = 0.3f;
	// Vertical weave relative to the sideways weave, and its frequency relative to it (out of step on purpose).
	constexpr float JinkVerticalShare = 0.5f;
	constexpr float JinkVerticalFrequencyScale = 1.37f;

	// Height the approach keeps above the perch per cm of horizontal distance: a glide down onto the perch.
	constexpr float ReturnGlideSlope = 0.4f;
	// Speed per cm left to the perch, so a returning crow brakes into its landing and cannot orbit the perch.
	constexpr float ReturnSpeedPerCm = 1.3f;
	constexpr float LandingSpeed = 230.f;
	constexpr float LandDistance = 70.f;
	constexpr float ReturnTurnRateScale = 2.f;
	// A crow that has not reached its perch after this long is put on it.
	constexpr float ReturnTimeOutSeconds = 14.f;

	constexpr float BankPerTurnRate = 0.25f;
	constexpr float BankFollowSpeed = 5.f;
	constexpr float MaxPitchDegrees = 45.f;

	constexpr float Gravity = 980.f;
	// Share of its flight velocity a shot crow keeps while it drops.
	constexpr float DeadVelocityShare = 0.35f;
	constexpr float DeadTumbleDegreesPerSecond = 420.f;

	// Large phase range so wing beats are never in sync between crows.
	constexpr float MaxWingPhaseSeconds = 100.f;
	constexpr float WingPlayRateVariation = 0.12f;
}

// ----------------------------------------------- ACrowHitProxy -----------------------------------------------

ACrowHitProxy::ACrowHitProxy()
{
	PrimaryActorTick.bCanEverTick = false;

	M_HitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("HitSphere"));
	RootComponent = M_HitSphere;
	M_HitSphere->SetMobility(EComponentMobility::Movable);
	// Hittable only after InitHitProxy.
	M_HitSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_HitSphere->SetCanEverAffectNavigation(false);
	M_HitSphere->SetGenerateOverlapEvents(false);
}

void ACrowHitProxy::InitHitProxy(ACrowRoost* Roost, const int32 CrowIndex, const float HitRadius,
                                 const float ClickRadius, const bool bFoundByAreaDamage)
{
	M_Roost = Roost;
	M_CrowIndex = CrowIndex;
	M_ClickRadius = FMath::Max(ClickRadius, 0.f);
	if (not GetIsValidHitSphere())
	{
		return;
	}
	M_HitSphere->SetSphereRadius(HitRadius, false);
	// Area damage sweeps for destructible objects (FRTS_AOE::BuildObjectQueryParams). The projectile object channel
	// is queried by nothing, which keeps a body that explosions must not find out of every object-type query.
	M_HitSphere->SetCollisionObjectType(bFoundByAreaDamage ? ECC_Destructible : COLLISION_OBJ_PROJECTILE);
	// Ignores units, vehicles, the camera, visibility (FindCrowOnRay takes the cursor), building placement and
	// the landscape trace.
	M_HitSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	M_HitSphere->SetCollisionResponseToChannel(COLLISION_OBJ_PROJECTILE, ECR_Block);
	// Shells and hitscan weapons of every player trace on the two weapon channels.
	FRTSPlayerCollision::SetWeaponHitResponsesForAllPlayers(M_HitSphere);
	M_HitSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void ACrowHitProxy::RetireHitProxy()
{
	if (GetIsValidHitSphere())
	{
		M_HitSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	bM_Retired = true;
	// Not SetUnitDying: a shell whose trace already found this body skips a dying actor and would then fly on
	// without ever going back to its pool. The roost ignores damage to a dead crow instead.
	// Hidden: units ordered to attack this crow see an invisible target and end the attack at once, instead of
	// firing at the retired body until its life span runs out.
	SetActorHiddenInGame(true);
	SetLifeSpan(CrowRoostConstants::RetiredProxyLifeSpan);
}

void ACrowHitProxy::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	// The body is one small sphere: every aim point is its centre.
	OutLocalOffsets.Init(FVector::ZeroVector, CrowRoostConstants::AimPointCount);
}

float ACrowHitProxy::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                                AController* EventInstigator, AActor* DamageCauser)
{
	const float ReportedDamage = FMath::Max(DamageAmount, CrowRoostConstants::MinReportedDamage);
	ACrowRoost* Roost = M_Roost.Get();
	if (DamageAmount <= 0.f || not IsValid(Roost))
	{
		return ReportedDamage;
	}
	Roost->OnCrowBodyDamaged(M_CrowIndex, DamageEvent, DamageCauser);
	return ReportedDamage;
}

bool ACrowHitProxy::GetIsValidHitSphere() const
{
	if (IsValid(M_HitSphere))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_HitSphere", "GetIsValidHitSphere", this);
	return false;
}

ACrowHitProxy* ACrowHitProxy::FindCrowOnRay(const UWorld* World, const FVector& RayStart,
                                            const FVector& RayDirection, const float MaxRayDistance)
{
	const FVector Direction = RayDirection.GetSafeNormal();
	if (not IsValid(World) || Direction.IsNearlyZero())
	{
		return nullptr;
	}
	ACrowHitProxy* NearestCrow = nullptr;
	float NearestRayDistance = MaxRayDistance;
	// Runs on an attack click only, so walking every crow body is cheap enough.
	for (TActorIterator<ACrowHitProxy> CrowIterator(World); CrowIterator; ++CrowIterator)
	{
		ACrowHitProxy* const EachCrow = *CrowIterator;
		if (not IsValid(EachCrow) || EachCrow->bM_Retired || EachCrow->M_ClickRadius <= 0.f)
		{
			continue;
		}
		const FVector ToCrow = EachCrow->GetActorLocation() - RayStart;
		const float RayDistance = FVector::DotProduct(ToCrow, Direction);
		if (RayDistance < 0.f || RayDistance - EachCrow->M_ClickRadius > NearestRayDistance)
		{
			continue;
		}
		const float DistanceFromRaySquared = (ToCrow - Direction * RayDistance).SizeSquared();
		if (DistanceFromRaySquared > FMath::Square(EachCrow->M_ClickRadius))
		{
			continue;
		}
		// The body sits up to one click radius past the point where the ray first comes near it.
		NearestRayDistance = FMath::Max(RayDistance - EachCrow->M_ClickRadius, 0.f);
		NearestCrow = EachCrow;
	}
	return NearestCrow;
}

// ------------------------------------------------- ACrowRoost -------------------------------------------------

ACrowRoost::ACrowRoost()
{
	PrimaryActorTick.bCanEverTick = true;
	// Only ticks while a crow is in the air or falling.
	PrimaryActorTick.bStartWithTickEnabled = false;

	RoostRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RoostRoot"));
	RootComponent = RoostRoot;
	RoostRoot->SetMobility(EComponentMobility::Movable);

	PerchedInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PerchedInstances"));
	FlyingInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FlyingInstances"));
	DeadInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DeadInstances"));
	for (UInstancedStaticMeshComponent* InstancedMesh : {PerchedInstances.Get(), FlyingInstances.Get(),
	                                                     DeadInstances.Get()})
	{
		InstancedMesh->SetupAttachment(RoostRoot);
		InstancedMesh->SetMobility(EComponentMobility::Movable);
		// The crows are hit through their ACrowHitProxy; the drawn instances never collide with anything.
		InstancedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		InstancedMesh->SetCanEverAffectNavigation(false);
		InstancedMesh->SetGenerateOverlapEvents(false);
		InstancedMesh->SetCastShadow(true);
	}
}

void ACrowRoost::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildRoost();
}

void ACrowRoost::BeginPlay()
{
	Super::BeginPlay();
	BuildRoost();
	BeginPlay_SpawnHitProxies();
	BeginPlay_StartUnitPolling();
}

void ACrowRoost::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PollTimer);
	}
	for (FCrowRoostCrow& Crow : M_Crows)
	{
		if (ACrowHitProxy* HitProxy = Crow.HitProxy.Get())
		{
			HitProxy->Destroy();
		}
		Crow.HitProxy.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ACrowRoost::BeginPlay_SpawnHitProxies()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 CrowIndex = 0; CrowIndex < M_Crows.Num(); ++CrowIndex)
	{
		FCrowRoostCrow& Crow = M_Crows[CrowIndex];
		ACrowHitProxy* HitProxy = World->SpawnActor<ACrowHitProxy>(
			ACrowHitProxy::StaticClass(), FTransform(GetPerchedBodyLocation(Crow)), SpawnParameters);
		if (not IsValid(HitProxy))
		{
			continue;
		}
		HitProxy->InitHitProxy(this, CrowIndex, HitRadius, ClickRadius, bKilledByAreaDamage);
		Crow.HitProxy = HitProxy;
	}
}

void ACrowRoost::BeginPlay_StartUnitPolling()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || M_Crows.IsEmpty())
	{
		return;
	}
	const float Interval = FMath::Max(TriggerSettings.PollInterval, 0.05f);
	// A random first delay spreads the checks of all roosts over the interval.
	const float FirstDelay = FMath::FRandRange(0.05f, 0.05f + Interval);
	World->GetTimerManager().SetTimer(M_PollTimer, this, &ACrowRoost::PollForUnits, Interval, true, FirstDelay);
}

// ---------------------------------------------------- Build ----------------------------------------------------

void ACrowRoost::BuildRoost()
{
	if (not GetIsValidPerchedInstances() || not GetIsValidFlyingInstances() || not GetIsValidDeadInstances())
	{
		return;
	}
	BuildRoost_SetupInstancedMesh(PerchedInstances, Visuals.PerchedMesh, 0);
	BuildRoost_SetupInstancedMesh(FlyingInstances, Visuals.FlyingMesh, BirdFlockInstanceData::NumFloats);
	BuildRoost_SetupInstancedMesh(DeadInstances, Visuals.DeadCrowMesh, 0);
	M_Crows.Reset();

	FRandomStream Random(Seed);
	for (int32 CrowIndex = 0; CrowIndex < CrowCount; ++CrowIndex)
	{
		const FCrowRoostCrow Crow = MakeCrow(Random, CrowIndex);
		M_Crows.Add(Crow);
		if (Visuals.PerchedMesh)
		{
			PerchedInstances->AddInstance(GetPerchedTransform(Crow), true);
		}
		if (Visuals.DeadCrowMesh)
		{
			DeadInstances->AddInstance(GetHiddenTransform(Crow), true);
		}
		// The random values below are drawn for every crow, mesh or not, so placement does not depend on the meshes.
		const float WingPhase = Random.FRandRange(0.f, CrowRoostConstants::MaxWingPhaseSeconds);
		const float WingPlayRate = 1.f + Random.FRandRange(-CrowRoostConstants::WingPlayRateVariation,
		                                                   CrowRoostConstants::WingPlayRateVariation);
		if (not Visuals.FlyingMesh)
		{
			continue;
		}
		const int32 InstanceIndex = FlyingInstances->AddInstance(GetHiddenTransform(Crow), true);
		FlyingInstances->SetCustomDataValue(InstanceIndex, BirdFlockInstanceData::PhaseSeconds, WingPhase);
		FlyingInstances->SetCustomDataValue(InstanceIndex, BirdFlockInstanceData::PlayRate, WingPlayRate);
	}
	M_FlyingTransforms.SetNum(M_Crows.Num());
}

void ACrowRoost::BuildRoost_SetupInstancedMesh(UInstancedStaticMeshComponent* InstancedMesh, UStaticMesh* Mesh,
                                               const int32 NumCustomDataFloats) const
{
	InstancedMesh->ClearInstances();
	InstancedMesh->SetStaticMesh(Mesh);
	// Must be set before adding instances so each instance gets its custom data slots.
	InstancedMesh->SetNumCustomDataFloats(NumCustomDataFloats);
}

FCrowRoostCrow ACrowRoost::MakeCrow(FRandomStream& Random, const int32 CrowIndex) const
{
	FCrowRoostCrow Crow;
	const FVector ActorLocation = GetActorLocation();
	// Drawn for every crow, perch point or not, so adding a perch point does not move the other crows.
	const float GroundAngle = Random.FRandRange(0.f, UE_TWO_PI);
	// Square root: even spread over the disc instead of a cluster in the middle.
	const float GroundDistance = GroundRadius * FMath::Sqrt(Random.FRand());
	if (PerchPoints.IsValidIndex(CrowIndex))
	{
		Crow.PerchLocation = GetActorTransform().TransformPosition(PerchPoints[CrowIndex]);
	}
	else
	{
		Crow.PerchLocation = ActorLocation + FVector(FMath::Cos(GroundAngle), FMath::Sin(GroundAngle), 0.f) *
			GroundDistance;
		Crow.PerchLocation.Z = TraceGroundHeight(Crow.PerchLocation, ActorLocation.Z);
	}
	Crow.PerchYaw = Random.FRandRange(0.f, 360.f);
	Crow.Scale = 1.f + Random.FRandRange(-Visuals.ScaleVariation, Visuals.ScaleVariation);
	Crow.JinkPhase = Random.FRandRange(0.f, UE_TWO_PI);
	Crow.OrbitDirection = Random.FRand() < 0.5f ? 1.f : -1.f;
	Crow.Location = Crow.PerchLocation;
	Crow.RestZ = Crow.PerchLocation.Z;
	return Crow;
}

void ACrowRoost::SetPerchPointsFromWorldLocations(const TArray<FVector>& WorldLocations)
{
	const FTransform ActorTransform = GetActorTransform();
	PerchPoints.Reset(WorldLocations.Num());
	for (const FVector& WorldLocation : WorldLocations)
	{
		PerchPoints.Add(ActorTransform.InverseTransformPosition(WorldLocation));
	}
	// In a running game the hit bodies already sit on the old perches; the points then apply to the next start.
	if (not HasActorBegunPlay())
	{
		BuildRoost();
	}
}

// ---------------------------------------------------- Queries ----------------------------------------------------

bool ACrowRoost::GetIsCrowDead(const FCrowRoostCrow& Crow)
{
	return Crow.State == ECrowRoostCrowState::FallingDead || Crow.State == ECrowRoostCrowState::DeadOnGround ||
		Crow.State == ECrowRoostCrowState::Gone;
}

bool ACrowRoost::GetIsCrowInFlight(const FCrowRoostCrow& Crow)
{
	return Crow.State == ECrowRoostCrowState::Fleeing || Crow.State == ECrowRoostCrowState::Circling ||
		Crow.State == ECrowRoostCrowState::Returning;
}

int32 ACrowRoost::GetLivingCrowCount() const
{
	int32 Count = 0;
	for (const FCrowRoostCrow& Crow : M_Crows)
	{
		Count += GetIsCrowDead(Crow) ? 0 : 1;
	}
	return Count;
}

int32 ACrowRoost::GetPerchedCrowCount() const
{
	int32 Count = 0;
	for (const FCrowRoostCrow& Crow : M_Crows)
	{
		Count += Crow.State == ECrowRoostCrowState::Perched ? 1 : 0;
	}
	return Count;
}

int32 ACrowRoost::GetAirborneCrowCount() const
{
	return GetLivingCrowCount() - GetPerchedCrowCount();
}

bool ACrowRoost::GetLivingCrowBodyLocation(const int32 CrowIndex, FVector& OutLocation) const
{
	if (not M_Crows.IsValidIndex(CrowIndex) || GetIsCrowDead(M_Crows[CrowIndex]))
	{
		return false;
	}
	const FCrowRoostCrow& Crow = M_Crows[CrowIndex];
	OutLocation = GetIsCrowInFlight(Crow) ? Crow.Location : GetPerchedBodyLocation(Crow);
	return true;
}

bool ACrowRoost::GetIsCrowFlying(const int32 CrowIndex) const
{
	return M_Crows.IsValidIndex(CrowIndex) && GetIsCrowInFlight(M_Crows[CrowIndex]);
}

namespace CrowRoostSound
{
	/** Last crow sound of any roost, per world (PIE runs several worlds in one process). */
	struct FWorldCrowSound
	{
		TWeakObjectPtr<const UWorld> World;
		float LastSoundSeconds = 0.f;
		int32 LastSoundIndex = INDEX_NONE;
	};

	TArray<FWorldCrowSound> WorldCrowSounds;

	FWorldCrowSound& GetWorldCrowSound(const UWorld* World)
	{
		WorldCrowSounds.RemoveAllSwap([](const FWorldCrowSound& Entry) { return not Entry.World.IsValid(); });
		for (FWorldCrowSound& Entry : WorldCrowSounds)
		{
			if (Entry.World.Get() == World)
			{
				return Entry;
			}
		}
		FWorldCrowSound& NewEntry = WorldCrowSounds.AddDefaulted_GetRef();
		NewEntry.World = World;
		NewEntry.LastSoundSeconds = -TNumericLimits<float>::Max();
		return NewEntry;
	}
}

// ---------------------------------------------------- Sound ----------------------------------------------------

void ACrowRoost::TryPlayScatterSound(const FVector& WorldLocation)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || Sounds.ScatterSounds.IsEmpty())
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	if (M_LastSoundSeconds >= 0.f && Now - M_LastSoundSeconds < Sounds.RoostCooldownSeconds)
	{
		return;
	}
	CrowRoostSound::FWorldCrowSound& WorldSound = CrowRoostSound::GetWorldCrowSound(World);
	if (Now - WorldSound.LastSoundSeconds < Sounds.WorldMinGapSeconds || not GetIsScatterSoundAudible(WorldLocation))
	{
		return;
	}
	TArray<int32, TInlineAllocator<4>> Candidates;
	for (int32 SoundIndex = 0; SoundIndex < Sounds.ScatterSounds.Num(); ++SoundIndex)
	{
		if (IsValid(Sounds.ScatterSounds[SoundIndex]) && SoundIndex != WorldSound.LastSoundIndex)
		{
			Candidates.Add(SoundIndex);
		}
	}
	// Only the last played one is valid: repeating it beats silence.
	if (Candidates.IsEmpty() && Sounds.ScatterSounds.IsValidIndex(WorldSound.LastSoundIndex) &&
		IsValid(Sounds.ScatterSounds[WorldSound.LastSoundIndex]))
	{
		Candidates.Add(WorldSound.LastSoundIndex);
	}
	if (Candidates.IsEmpty())
	{
		return;
	}
	const int32 SoundIndex = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	const float Pitch = FMath::FRandRange(Sounds.PitchMin, FMath::Max(Sounds.PitchMin, Sounds.PitchMax));
	UGameplayStatics::PlaySoundAtLocation(this, Sounds.ScatterSounds[SoundIndex], WorldLocation,
	                                      FRotator::ZeroRotator, Sounds.Volume, Pitch, 0.f,
	                                      Sounds.Attenuation, Sounds.Concurrency);
	M_LastSoundSeconds = Now;
	++M_ScatterSoundPlayCount;
	WorldSound.LastSoundSeconds = Now;
	WorldSound.LastSoundIndex = SoundIndex;
}

float ACrowRoost::GetSecondsSinceWorldScatterSound(const UWorld* World)
{
	if (not IsValid(World))
	{
		return TNumericLimits<float>::Max();
	}
	const float LastSoundSeconds = CrowRoostSound::GetWorldCrowSound(World).LastSoundSeconds;
	return LastSoundSeconds <= -TNumericLimits<float>::Max()
		       ? TNumericLimits<float>::Max()
		       : World->GetTimeSeconds() - LastSoundSeconds;
}

bool ACrowRoost::GetIsScatterSoundAudible(const FVector& WorldLocation) const
{
	const UWorld* World = GetWorld();
	FAudioDevice* AudioDevice = IsValid(World) ? World->GetAudioDeviceRaw() : nullptr;
	// No attenuation = a 2D sound heard everywhere; no audio device (-nosound) = count it as played.
	if (not IsValid(Sounds.Attenuation) || AudioDevice == nullptr)
	{
		return true;
	}
	// Measured from the listener's attenuation point, which the ground ear overrides.
	return AudioDevice->LocationIsAudible(WorldLocation, Sounds.Attenuation->Attenuation.GetMaxDimension());
}

// ---------------------------------------------------- Trigger ----------------------------------------------------

void ACrowRoost::PollForUnits()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (GetLivingCrowCount() == 0)
	{
		World->GetTimerManager().ClearTimer(M_PollTimer);
		return;
	}
	FVector UnitLocation = FVector::ZeroVector;
	if (TryFindUnitInTriggerRadius(UnitLocation))
	{
		ScatterFrom(UnitLocation);
		return;
	}
	if (bM_ReturnRequested || GetAirborneCrowCount() == 0)
	{
		return;
	}
	if (World->GetTimeSeconds() - M_LastThreatSeconds >= TriggerSettings.CalmSeconds)
	{
		RequestReturn();
	}
}

bool ACrowRoost::TryFindUnitInTriggerRadius(FVector& OutUnitLocation) const
{
	// Silent: a world without a game state (main menu backdrops) has no units.
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return false;
	}
	const FVector2D RoostLocation(GetActorLocation());
	const float RadiusSquared = FMath::Square(TriggerSettings.TriggerRadius);
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		for (ASquadUnit* const Soldier : UnitManager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
		{
			if (IsValid(Soldier) && Soldier->IsUnitAlive() &&
				FVector2D::DistSquared(FVector2D(Soldier->GetActorLocation()), RoostLocation) <= RadiusSquared)
			{
				OutUnitLocation = Soldier->GetActorLocation();
				return true;
			}
		}
		for (ATankMaster* const Vehicle : UnitManager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
		{
			if (IsValid(Vehicle) && Vehicle->IsUnitAlive() &&
				FVector2D::DistSquared(FVector2D(Vehicle->GetActorLocation()), RoostLocation) <= RadiusSquared)
			{
				OutUnitLocation = Vehicle->GetActorLocation();
				return true;
			}
		}
	}
	return false;
}

void ACrowRoost::ScatterFrom(const FVector& ThreatLocation)
{
	const UWorld* World = GetWorld();
	M_LastThreatSeconds = World ? World->GetTimeSeconds() : 0.f;
	bM_ReturnRequested = false;
	bool bAnyCrowStarted = false;
	bool bAnyCrowTurned = false;
	for (FCrowRoostCrow& Crow : M_Crows)
	{
		if (Crow.State == ECrowRoostCrowState::Perched)
		{
			PlanFlight(Crow, ThreatLocation);
			Crow.State = ECrowRoostCrowState::WaitingForTakeOff;
			Crow.StateSecondsLeft = FMath::FRandRange(0.f, TriggerSettings.MaxTakeOffDelay);
			bAnyCrowStarted = true;
		}
		else if (Crow.State == ECrowRoostCrowState::Returning)
		{
			// Already in the air: turns around at once.
			PlanFlight(Crow, ThreatLocation);
			Crow.State = ECrowRoostCrowState::Fleeing;
			Crow.StateSecondsLeft = GetFleeSeconds(Crow);
			bAnyCrowTurned = true;
		}
	}
	if (bAnyCrowStarted)
	{
		SetActorTickEnabled(true);
	}
	// The poll calls this every interval while a unit stays near: only crows that are newly scared caw.
	if (bAnyCrowStarted || bAnyCrowTurned)
	{
		TryPlayScatterSound(GetActorLocation());
	}
}

void ACrowRoost::RequestReturn()
{
	bM_ReturnRequested = true;
	for (FCrowRoostCrow& Crow : M_Crows)
	{
		if (Crow.State == ECrowRoostCrowState::Circling)
		{
			Crow.StateSecondsLeft = FMath::FRandRange(0.f, TriggerSettings.MaxReturnDelay);
		}
	}
}

void ACrowRoost::PlanFlight(FCrowRoostCrow& Crow, const FVector& ThreatLocation) const
{
	FVector AwayDirection = (Crow.Location - ThreatLocation).GetSafeNormal2D();
	if (AwayDirection.IsNearlyZero())
	{
		AwayDirection = FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector);
	}
	const float SpreadAngle = FMath::FRandRange(-FlightSettings.FleeSpreadDegrees, FlightSettings.FleeSpreadDegrees);
	AwayDirection = AwayDirection.RotateAngleAxis(SpreadAngle, FVector::UpVector);

	using namespace CrowRoostConstants;
	Crow.FlightZ = GetActorLocation().Z + FMath::FRandRange(
		FlightSettings.FlightHeightMin, FMath::Max(FlightSettings.FlightHeightMin, FlightSettings.FlightHeightMax));
	Crow.FleeTarget = Crow.Location + AwayDirection * FlightSettings.FleeDistance *
		FMath::FRandRange(1.f - FleeDistanceVariation, 1.f + FleeDistanceVariation);
	Crow.FleeTarget.Z = Crow.FlightZ;
	Crow.FleeSpeed = FMath::FRandRange(
		FlightSettings.FleeSpeedMin, FMath::Max(FlightSettings.FleeSpeedMin, FlightSettings.FleeSpeedMax));
	Crow.OrbitRadius = FlightSettings.CircleRadius *
		FMath::FRandRange(1.f - OrbitRadiusVariation, 1.f + OrbitRadiusVariation);
}

float ACrowRoost::GetFleeSeconds(const FCrowRoostCrow& Crow) const
{
	return CrowRoostConstants::FleeTimeOutFactor * FlightSettings.FleeDistance / FMath::Max(Crow.FleeSpeed, 1.f);
}

void ACrowRoost::TakeOff(FCrowRoostCrow& Crow, const int32 CrowIndex)
{
	Crow.State = ECrowRoostCrowState::Fleeing;
	Crow.StateSecondsLeft = GetFleeSeconds(Crow);
	Crow.Location = GetPerchedBodyLocation(Crow);
	const FVector FleeDirection = (Crow.FleeTarget - Crow.Location).GetSafeNormal2D();
	Crow.Direction = (FleeDirection + FVector::UpVector * CrowRoostConstants::TakeOffClimb).GetSafeNormal();
	Crow.Speed = CrowRoostConstants::TakeOffSpeed;
	Crow.Roll = 0.f;
	SetInstanceTransform(PerchedInstances, CrowIndex, GetHiddenTransform(Crow));
}

void ACrowRoost::Land(FCrowRoostCrow& Crow, const int32 CrowIndex)
{
	Crow.State = ECrowRoostCrowState::Perched;
	Crow.Location = Crow.PerchLocation;
	Crow.Speed = 0.f;
	Crow.Roll = 0.f;
	SetInstanceTransform(PerchedInstances, CrowIndex, GetPerchedTransform(Crow));
	if (ACrowHitProxy* HitProxy = Crow.HitProxy.Get())
	{
		HitProxy->SetActorLocation(GetPerchedBodyLocation(Crow));
	}
}

// ---------------------------------------------------- Damage ----------------------------------------------------

void ACrowRoost::OnCrowBodyDamaged(const int32 CrowIndex, const FDamageEvent& DamageEvent,
                                   const AActor* DamageCauser)
{
	// A late hit on a crow that is already dead (two shells in one frame, a slow splash callback) changes nothing.
	if (not M_Crows.IsValidIndex(CrowIndex) || GetIsCrowDead(M_Crows[CrowIndex]))
	{
		return;
	}
	// The others burst away from where their neighbour died, or from the explosion that killed it.
	FVector BodyLocation = GetActorLocation();
	GetLivingCrowBodyLocation(CrowIndex, BodyLocation);
	FVector ThreatLocation = BodyLocation;
	if (DamageEvent.IsOfType(FRTSBlastDamageEvent::ClassID))
	{
		ThreatLocation = static_cast<const FRTSBlastDamageEvent&>(DamageEvent).Epicenter;
	}
	// Caws where the crow was hit, even when it was the last one; the scatter below then finds the cooldown taken.
	TryPlayScatterSound(BodyLocation);
	KillCrow(CrowIndex);
	ScatterFrom(ThreatLocation);
}

void ACrowRoost::KillCrow(const int32 CrowIndex)
{
	if (not M_Crows.IsValidIndex(CrowIndex) || GetIsCrowDead(M_Crows[CrowIndex]))
	{
		return;
	}
	FCrowRoostCrow& Crow = M_Crows[CrowIndex];
	const bool bWasInFlight = GetIsCrowInFlight(Crow);
	if (ACrowHitProxy* HitProxy = Crow.HitProxy.Get())
	{
		HitProxy->RetireHitProxy();
	}
	Crow.HitProxy.Reset();

	const FVector DeathLocation = bWasInFlight ? Crow.Location : GetPerchedBodyLocation(Crow);
	if (Visuals.FeatherPuff)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Visuals.FeatherPuff, DeathLocation);
	}
	SetInstanceTransform(PerchedInstances, CrowIndex, GetHiddenTransform(Crow));

	// One more tick also takes the flying instance away and, if nothing else is in the air, stops ticking again.
	SetActorTickEnabled(true);
	if (not Visuals.DeadCrowMesh)
	{
		Crow.State = ECrowRoostCrowState::Gone;
		return;
	}
	Crow.State = ECrowRoostCrowState::FallingDead;
	Crow.FallVelocity = bWasInFlight
		                    ? Crow.Direction * Crow.Speed * CrowRoostConstants::DeadVelocityShare
		                    : FVector::ZeroVector;
	// A crow shot on its perch stays there (the tomb lid it sat on is not the landscape); one shot in the air
	// drops to the ground below it.
	Crow.RestZ = bWasInFlight ? TraceGroundHeight(Crow.Location, GetActorLocation().Z) : Crow.PerchLocation.Z;
	Crow.Location = bWasInFlight ? Crow.Location : Crow.PerchLocation;
}

// ----------------------------------------------------- Tick -----------------------------------------------------

void ACrowRoost::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (M_Crows.IsEmpty())
	{
		SetActorTickEnabled(false);
		return;
	}
	const UWorld* World = GetWorld();
	const float WorldTime = World ? World->GetTimeSeconds() : 0.f;
	bool bAnyCrowActive = false;
	M_FlyingTransforms.SetNum(M_Crows.Num());
	for (int32 CrowIndex = 0; CrowIndex < M_Crows.Num(); ++CrowIndex)
	{
		FCrowRoostCrow& Crow = M_Crows[CrowIndex];
		TickCrow(Crow, CrowIndex, DeltaSeconds, WorldTime);
		const bool bIsInFlight = GetIsCrowInFlight(Crow);
		M_FlyingTransforms[CrowIndex] = bIsInFlight ? GetFlyingTransform(Crow) : GetHiddenTransform(Crow);
		ACrowHitProxy* HitProxy = Crow.HitProxy.Get();
		if (bIsInFlight && HitProxy != nullptr)
		{
			HitProxy->SetActorLocation(Crow.Location);
		}
		bAnyCrowActive |= bIsInFlight || Crow.State == ECrowRoostCrowState::WaitingForTakeOff ||
			Crow.State == ECrowRoostCrowState::FallingDead;
	}
	if (GetIsValidFlyingInstances() && FlyingInstances->GetInstanceCount() == M_FlyingTransforms.Num())
	{
		FlyingInstances->BatchUpdateInstancesTransforms(0, M_FlyingTransforms, true, true);
	}
	if (not bAnyCrowActive)
	{
		SetActorTickEnabled(false);
	}
}

void ACrowRoost::TickCrow(FCrowRoostCrow& Crow, const int32 CrowIndex, const float DeltaSeconds,
                          const float WorldTime)
{
	switch (Crow.State)
	{
	case ECrowRoostCrowState::WaitingForTakeOff:
		TickWaitingForTakeOff(Crow, CrowIndex, DeltaSeconds);
		return;
	case ECrowRoostCrowState::Fleeing:
		TickFleeing(Crow, DeltaSeconds, WorldTime);
		return;
	case ECrowRoostCrowState::Circling:
		TickCircling(Crow, DeltaSeconds, WorldTime);
		return;
	case ECrowRoostCrowState::Returning:
		TickReturning(Crow, CrowIndex, DeltaSeconds, WorldTime);
		return;
	case ECrowRoostCrowState::FallingDead:
		TickFalling(Crow, CrowIndex, DeltaSeconds);
		return;
	case ECrowRoostCrowState::Perched:
	case ECrowRoostCrowState::DeadOnGround:
	case ECrowRoostCrowState::Gone:
		return;
	}
}

void ACrowRoost::TickWaitingForTakeOff(FCrowRoostCrow& Crow, const int32 CrowIndex, const float DeltaSeconds)
{
	Crow.StateSecondsLeft -= DeltaSeconds;
	if (Crow.StateSecondsLeft <= 0.f)
	{
		TakeOff(Crow, CrowIndex);
	}
}

void ACrowRoost::TickFleeing(FCrowRoostCrow& Crow, const float DeltaSeconds, const float WorldTime) const
{
	SteerCrow(Crow, Crow.FleeTarget, Crow.FleeSpeed, 1.f, DeltaSeconds, WorldTime);
	Crow.StateSecondsLeft -= DeltaSeconds;
	const bool bArrived = FVector::DistSquared2D(Crow.Location, Crow.FleeTarget) <
		FMath::Square(CrowRoostConstants::FleeArriveDistance);
	if (not bArrived && Crow.StateSecondsLeft > 0.f)
	{
		return;
	}
	Crow.State = ECrowRoostCrowState::Circling;
	// A crow that only starts circling after the roost was called back still waits its own random delay.
	Crow.StateSecondsLeft = bM_ReturnRequested ? FMath::FRandRange(0.f, TriggerSettings.MaxReturnDelay) : 0.f;
}

void ACrowRoost::TickCircling(FCrowRoostCrow& Crow, const float DeltaSeconds, const float WorldTime) const
{
	SteerCrow(Crow, GetCirclingTarget(Crow), FlightSettings.CruiseSpeed, CrowRoostConstants::CirclingJinkScale,
	          DeltaSeconds, WorldTime);
	if (not bM_ReturnRequested)
	{
		return;
	}
	Crow.StateSecondsLeft -= DeltaSeconds;
	if (Crow.StateSecondsLeft <= 0.f)
	{
		Crow.State = ECrowRoostCrowState::Returning;
		Crow.StateSecondsLeft = CrowRoostConstants::ReturnTimeOutSeconds;
	}
}

void ACrowRoost::TickReturning(FCrowRoostCrow& Crow, const int32 CrowIndex, const float DeltaSeconds,
                               const float WorldTime)
{
	using namespace CrowRoostConstants;
	const float DistanceToPerch = FVector::Dist(Crow.Location, GetPerchedBodyLocation(Crow));
	const float TargetSpeed = FMath::Clamp(DistanceToPerch * ReturnSpeedPerCm, LandingSpeed,
	                                       FMath::Max(LandingSpeed, FlightSettings.CruiseSpeed));
	SteerCrow(Crow, GetReturnTarget(Crow), TargetSpeed, 0.f, DeltaSeconds, WorldTime);
	Crow.StateSecondsLeft -= DeltaSeconds;
	if (FVector::Dist(Crow.Location, GetPerchedBodyLocation(Crow)) <= LandDistance || Crow.StateSecondsLeft <= 0.f)
	{
		Land(Crow, CrowIndex);
	}
}

void ACrowRoost::TickFalling(FCrowRoostCrow& Crow, const int32 CrowIndex, const float DeltaSeconds)
{
	Crow.FallVelocity.Z -= CrowRoostConstants::Gravity * DeltaSeconds;
	Crow.Location += Crow.FallVelocity * DeltaSeconds;
	Crow.Roll += CrowRoostConstants::DeadTumbleDegreesPerSecond * DeltaSeconds;
	if (Crow.Location.Z <= Crow.RestZ)
	{
		Crow.Location.Z = Crow.RestZ;
		Crow.Roll = 0.f;
		Crow.State = ECrowRoostCrowState::DeadOnGround;
	}
	SetInstanceTransform(DeadInstances, CrowIndex, GetDeadTransform(Crow));
}

void ACrowRoost::SteerCrow(FCrowRoostCrow& Crow, const FVector& Target, const float TargetSpeed,
                           const float JinkScale, const float DeltaSeconds, const float WorldTime) const
{
	using namespace CrowRoostConstants;
	FVector DesiredDirection = (Target - Crow.Location).GetSafeNormal();
	if (DesiredDirection.IsNearlyZero())
	{
		DesiredDirection = Crow.Direction;
	}
	const float JinkAmount = FlightSettings.JinkStrength * JinkScale;
	if (JinkAmount > 0.f)
	{
		const FVector Right = FVector::CrossProduct(FVector::UpVector, DesiredDirection).GetSafeNormal();
		const float WeaveAngle = UE_TWO_PI * FlightSettings.JinkFrequency * WorldTime + Crow.JinkPhase;
		DesiredDirection += Right * (FMath::Sin(WeaveAngle) * JinkAmount);
		DesiredDirection += FVector::UpVector *
			(FMath::Sin(WeaveAngle * JinkVerticalFrequencyScale) * JinkAmount * JinkVerticalShare);
		DesiredDirection = DesiredDirection.GetSafeNormal();
	}

	const float PreviousYaw = Crow.Direction.Rotation().Yaw;
	const float TurnRateScale = Crow.State == ECrowRoostCrowState::Returning ? ReturnTurnRateScale : 1.f;
	Crow.Direction = FMath::VInterpNormalRotationTo(Crow.Direction, DesiredDirection, DeltaSeconds,
	                                                FlightSettings.TurnRateDegrees * TurnRateScale);
	Crow.Speed = FMath::FInterpConstantTo(Crow.Speed, TargetSpeed, DeltaSeconds, Acceleration);
	Crow.Location += Crow.Direction * Crow.Speed * DeltaSeconds;

	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	// Banking into the turn: positive yaw rate turns right and positive roll drops the right wing.
	const float NewYaw = Crow.Direction.Rotation().Yaw;
	const float TurnRate = FMath::FindDeltaAngleDegrees(PreviousYaw, NewYaw) / DeltaSeconds;
	const float TargetRoll = FMath::Clamp(TurnRate * BankPerTurnRate, -FlightSettings.MaxBankDegrees,
	                                      FlightSettings.MaxBankDegrees);
	Crow.Roll = FMath::FInterpTo(Crow.Roll, TargetRoll, DeltaSeconds, BankFollowSpeed);
}

FVector ACrowRoost::GetCirclingTarget(const FCrowRoostCrow& Crow) const
{
	const FVector Centre = GetActorLocation();
	const FVector Offset = Crow.Location - Centre;
	// A point ahead on the circle: the limited turn rate turns chasing it into a smooth spiral onto the circle.
	const float AheadAngle = FMath::Atan2(Offset.Y, Offset.X) +
		Crow.OrbitDirection * CrowRoostConstants::OrbitLeadRadians;
	return FVector(Centre.X + FMath::Cos(AheadAngle) * Crow.OrbitRadius,
	               Centre.Y + FMath::Sin(AheadAngle) * Crow.OrbitRadius, Crow.FlightZ);
}

FVector ACrowRoost::GetReturnTarget(const FCrowRoostCrow& Crow) const
{
	FVector Target = GetPerchedBodyLocation(Crow);
	const float HorizontalDistance = FVector::Dist2D(Crow.Location, Target);
	const float MaxApproachHeight = FMath::Max(0.f, Crow.FlightZ - static_cast<float>(Target.Z));
	Target.Z += FMath::Min(HorizontalDistance * CrowRoostConstants::ReturnGlideSlope, MaxApproachHeight);
	return Target;
}

// -------------------------------------------------- Transforms --------------------------------------------------

FTransform ACrowRoost::GetPerchedTransform(const FCrowRoostCrow& Crow) const
{
	const FRotator Rotation(0.f, Crow.PerchYaw, 0.f);
	return FTransform(Rotation, Crow.PerchLocation + Rotation.RotateVector(Visuals.PerchedMeshOffset),
	                  FVector(Visuals.PerchedScale * Crow.Scale));
}

FTransform ACrowRoost::GetFlyingTransform(const FCrowRoostCrow& Crow) const
{
	FRotator Rotation = Crow.Direction.Rotation();
	Rotation.Pitch = FMath::Clamp<double>(Rotation.Pitch, -CrowRoostConstants::MaxPitchDegrees,
	                                      CrowRoostConstants::MaxPitchDegrees);
	Rotation.Yaw += Visuals.FlyingMeshYawOffset;
	Rotation.Roll = Crow.Roll;
	return FTransform(Rotation, Crow.Location, FVector(Visuals.FlyingScale * Crow.Scale));
}

FTransform ACrowRoost::GetDeadTransform(const FCrowRoostCrow& Crow) const
{
	return FTransform(FRotator(0.f, Crow.PerchYaw, Crow.Roll), Crow.Location,
	                  FVector(Visuals.DeadScale * Crow.Scale));
}

FTransform ACrowRoost::GetHiddenTransform(const FCrowRoostCrow& Crow) const
{
	// At the perch, so hidden instances never stretch the bounds of their instanced mesh.
	return FTransform(FRotator::ZeroRotator, Crow.PerchLocation, FVector(CrowRoostConstants::HiddenInstanceScale));
}

FVector ACrowRoost::GetPerchedBodyLocation(const FCrowRoostCrow& Crow) const
{
	return Crow.PerchLocation + FVector(0.f, 0.f, PerchedHitCentreHeight);
}

void ACrowRoost::SetInstanceTransform(UInstancedStaticMeshComponent* InstancedMesh, const int32 CrowIndex,
                                      const FTransform& WorldTransform) const
{
	if (not IsValid(InstancedMesh) || CrowIndex < 0 || CrowIndex >= InstancedMesh->GetInstanceCount())
	{
		return;
	}
	InstancedMesh->UpdateInstanceTransform(CrowIndex, WorldTransform, true, true, true);
}

float ACrowRoost::TraceGroundHeight(const FVector& WorldLocation, const float FallbackHeight) const
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return FallbackHeight;
	}
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CrowRoostGround), false, this);
	FHitResult Hit;
	const FVector Start(WorldLocation.X, WorldLocation.Y, WorldLocation.Z + CrowRoostConstants::GroundTraceUp);
	const FVector End(WorldLocation.X, WorldLocation.Y, WorldLocation.Z - CrowRoostConstants::GroundTraceDown);
	if (World->LineTraceSingleByChannel(Hit, Start, End, COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		return Hit.ImpactPoint.Z;
	}
	return FallbackHeight;
}

bool ACrowRoost::GetIsValidPerchedInstances() const
{
	if (IsValid(PerchedInstances))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "PerchedInstances", "GetIsValidPerchedInstances",
	                                                      this);
	return false;
}

bool ACrowRoost::GetIsValidFlyingInstances() const
{
	if (IsValid(FlyingInstances))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "FlyingInstances", "GetIsValidFlyingInstances", this);
	return false;
}

bool ACrowRoost::GetIsValidDeadInstances() const
{
	if (IsValid(DeadInstances))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "DeadInstances", "GetIsValidDeadInstances", this);
	return false;
}
