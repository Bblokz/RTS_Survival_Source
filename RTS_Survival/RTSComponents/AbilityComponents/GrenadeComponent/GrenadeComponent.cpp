// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/OverlapResult.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "NiagaraFunctionLibrary.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "TimerManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/FlashbangComponent.h"

namespace GrenadeComponentConstants
{
	constexpr float ThrowTime = 2.f;
	constexpr float ThrowInterpInterval = 0.02f;
	constexpr float ArcHeight = 200.f;
	// Lobbed grenades (LaunchPitchDegrees > 0) fly a true ballistic arc under this gravity.
	constexpr float LobGravityCmPerSecondSquared = 980.f;
	constexpr float MinLobFlightSeconds = 0.6f;
	// A lobbed arc blocked by a wall is raised in steps up to the height of an 80 degree launch.
	constexpr float MaxLobPitchDegrees = 80.f;
	constexpr float LobRaiseFactor = 1.2f;
	constexpr int32 MaxLobRaiseSteps = 10;
	constexpr int32 LobArcCheckSegments = 16;
	// The ends of the arc are left out of the check: the thrower's own cover and the ground at the target.
	constexpr float LobArcCheckStartAlpha = 0.04f;
	constexpr float LobArcCheckEndAlpha = 0.94f;
	// Soldiers and vehicles on the path are not cover the arc must clear: they are skipped, up to this many.
	constexpr int32 MaxLobArcIgnoredUnits = 8;
	const FName GrenadeSocketName = TEXT("grenade");
	// Socket on the grenade static mesh that carries the attached effect (molotov rag flame).
	const FName GrenadeEffectSocketName = TEXT("GrenadeEffect");
	// A sticky grenade attaches to a vehicle hull within this distance of its landing spot.
	constexpr float StickToVehicleSearchRadius = 150.f;
	// A sticky grenade ordered at a point this close to an enemy vehicle hull is thrown at that vehicle.
	constexpr float TargetVehicleSearchRadius = 300.f;
	// Ordinary sticky grenades stop tracking distant vehicles. The vehicle Molotov commits at cast time.
	constexpr float MaxTrackedVehicleRangeMultiplier = 2.f;
	// Fire grenades (molotovs) hit soldiers this much harder, on the impact and on every burn tick. Vehicles and
	// buildings keep the authored values.
	constexpr float FireGrenadeInfantryDamageMlt = 3.f;
	float GetInfantryDamageMlt(const ERTSDamageType DamageType)
	{
		return DamageType == ERTSDamageType::Fire ? FireGrenadeInfantryDamageMlt : 1.f;
	}
	/**
	 * @brief Closest hull of an armored vehicle the thrower fights around a location.
	 * @param World World to search.
	 * @param Location Search center.
	 * @param SearchRadius Search radius.
	 * @param ThrowingPlayer Player that throws the grenade; only vehicles hostile to it count.
	 * @param IgnoredActor Actor to leave out (the grenade itself).
	 * @return The hull component, or null when no armored vehicle is that close.
	 */
	UPrimitiveComponent* FindClosestVehicleHull(UWorld& World, const FVector& Location, const float SearchRadius,
	                                            const int32 ThrowingPlayer, const AActor* IgnoredActor)
	{
		FCollisionObjectQueryParams ObjectQueryParams;
		FRTSPlayerCollision::AddObjectTypesForOverlapLogic(
			ObjectQueryParams, FRTSPlayerCollision::GetOverlapLogicForHostilesOf(ThrowingPlayer));
		const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GrenadeFindVehicleHull), false, IgnoredActor);
		TArray<FOverlapResult> Overlaps;
		World.OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, ObjectQueryParams,
		                               FCollisionShape::MakeSphere(SearchRadius), QueryParams);
		UPrimitiveComponent* ClosestHull = nullptr;
		float ClosestDistance = TNumericLimits<float>::Max();
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* OverlapActor = Overlap.GetActor();
			UPrimitiveComponent* OverlapComponent = Overlap.GetComponent();
			// Only armored vehicles take a sticky grenade; soldiers and buildings do not.
			if (not IsValid(OverlapActor) || not IsValid(OverlapComponent) ||
				not IsValid(OverlapActor->FindComponentByClass<UArmorCalculation>()))
			{
				continue;
			}
			// Allied AI vehicles share the object channel of hostile ones.
			if (not FRTSPlayerCollision::IsHitDamageableByPlayer(OverlapActor, OverlapComponent, ThrowingPlayer))
			{
				continue;
			}
			EAoeDistanceSource DistanceSource = EAoeDistanceSource::ActorOrigin;
			const float Distance = FRTS_AOE::GetFalloffDistance(*OverlapActor, OverlapComponent, Location,
			                                                    DistanceSource);
			if (Distance < ClosestDistance)
			{
				ClosestDistance = Distance;
				ClosestHull = OverlapComponent;
			}
		}
		return ClosestHull;
	}
	constexpr float GroundSettleTraceUp = 100.f;
	// Parameters of the fuse warning material (M_GrenadeFuseWarning); it fills itself from the game time.
	const FName FuseWarningStartTimeParameter = TEXT("FuseStartTime");
	const FName FuseWarningDurationParameter = TEXT("FuseDuration");
	const FName FuseWarningIsEnemyParameter = TEXT("IsEnemyGrenade");
	// The pool hides the warning a moment after the fuse ends in case the explosion never comes.
	constexpr float FuseWarningLifetimeMargin = 0.5f;
	constexpr float GroundSettleTraceDown = 2000.f;
	// Right-hand bone names of the skeletons in the project, tried when a mesh has no grenade socket.
	const FName RightHandBoneNames[] = {TEXT("hand_r"), TEXT("Hand_R"), TEXT("RightHand"), TEXT("r_hand")};
	// Not const: USkinnedMeshComponent::GetBoneNames is not.
	FName FindRightHandBone(USkeletalMeshComponent& MeshComponent)
	{
		for (const FName& BoneName : RightHandBoneNames)
		{
			if (MeshComponent.GetBoneIndex(BoneName) != INDEX_NONE)
			{
				return BoneName;
			}
		}
		TArray<FName> BoneNames;
		MeshComponent.GetBoneNames(BoneNames);
		for (const FName& BoneName : BoneNames)
		{
			const FString Name = BoneName.ToString().ToLower();
			const bool bIsRightHand = Name.Contains(TEXT("hand")) && (Name.Contains(TEXT("right")) ||
				Name.EndsWith(TEXT("_r")) || Name.StartsWith(TEXT("r_")));
			if (bIsRightHand)
			{
				return BoneName;
			}
		}
		return NAME_None;
	}
	/**
	 * @brief Where a thrower holds and releases the grenade: the grenade socket, else the right hand.
	 * A skeleton without the socket (SK_Ger_HeavilyArmored had none) used to cancel every throw of its squad.
	 */
	FName GetGrenadeHoldPoint(USkeletalMeshComponent& MeshComponent)
	{
		if (MeshComponent.DoesSocketExist(GrenadeSocketName))
		{
			return GrenadeSocketName;
		}
		const FName RightHand = FindRightHandBone(MeshComponent);
		const USkeletalMesh* SkeletalMesh = MeshComponent.GetSkeletalMeshAsset();
		static TSet<FString> MeshesReported;
		const FString MeshName = IsValid(SkeletalMesh) ? SkeletalMesh->GetPathName() : TEXT("no mesh");
		if (not MeshesReported.Contains(MeshName))
		{
			MeshesReported.Add(MeshName);
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("Skeletal mesh %s has no \"%s\" socket; its soldiers hold grenades at %s instead."
					" Add the socket to its skeleton for the right grip."),
				*MeshName, *GrenadeSocketName.ToString(),
				RightHand.IsNone() ? TEXT("the mesh origin") : *RightHand.ToString()));
		}
		return RightHand;
	}
}

AGrenadeActor::AGrenadeActor()
{
	PrimaryActorTick.bCanEverTick = false;
	M_StaticMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GrenadeMesh"));
	M_StaticMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(M_StaticMeshComponent);
	M_AttachedEffectComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AttachedGrenadeEffect"));
	M_AttachedEffectComponent->SetupAttachment(M_StaticMeshComponent, GrenadeComponentConstants::GrenadeEffectSocketName);
	M_AttachedEffectComponent->SetAutoActivate(false);
	// Flames burn upwards whatever angle the hand or the flight holds the grenade at.
	M_AttachedEffectComponent->SetUsingAbsoluteRotation(true);
	M_AttachedEffectComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_ExplosionEffectScale = FVector::OneVector;
	M_ThrowDuration = GrenadeComponentConstants::ThrowTime;
	M_ArcHeight = GrenadeComponentConstants::ArcHeight;
}

void AGrenadeActor::BeginPlay()
{
	Super::BeginPlay();
	SetActorHiddenInGame(true);
	if (FRTSNetRole::GetIsConnectedClient(*this) && GetIsValidStaticMeshComponent() && GetIsValidAttachedEffectComponent())
	{
		M_StaticMeshComponent->SetGenerateOverlapEvents(false);
		M_StaticMeshComponent->SetCanEverAffectNavigation(false);
		M_AttachedEffectComponent->SetGenerateOverlapEvents(false);
		M_AttachedEffectComponent->SetCanEverAffectNavigation(false);
	}
}

void AGrenadeActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearThrowTimers();
	HideFuseWarning();
	StopBurnArea();
	Super::EndPlay(EndPlayReason);
}

void AGrenadeActor::ThrowAndExplode(const FGrenadeComponentSettings& DamageParams, const FVector& StartLocation,
                                    const FVector& EndLocation, const int32 OwningPlayer, UStaticMesh* OverrideMesh)
{
	CacheEffectData(DamageParams);
	M_ThrowSettings = DamageParams;
	M_ThrowOwningPlayer = OwningPlayer;
	M_StartLocation = StartLocation;
	M_EndLocation = EndLocation;
	M_TrackedVehicle = nullptr;
	M_State = EGrenadeActorState::Flying;
	SetupFlightArc(DamageParams);
	SetGrenadeMesh(OverrideMesh);
	SetActorLocation(StartLocation);
	if (DamageParams.bOrientAlongFlight)
	{
		SetActorRotation(CalculateArcDirection(0.f).Rotation());
	}
	SetActorHiddenInGame(false);
	if (DamageParams.GrenadeAbility == EGrenadeAbilityType::BreachCharge)
	{
		OnLanded();
		return;
	}
	StartThrowTimer();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			M_LandingTimerHandle,
			this,
			&AGrenadeActor::OnLanded,
			M_ThrowDuration,
			false);
	}
}

void AGrenadeActor::TrackVehicle(AActor* Vehicle, const FVector& LocalTargetOffset)
{
	M_TrackedVehicle = Vehicle;
	M_TrackedLocalOffset = LocalTargetOffset;
#if RTS_WITH_MAP_TESTS
	M_VehicleLocalRelease = IsValid(Vehicle)
		? Vehicle->GetActorTransform().InverseTransformPositionNoScale(M_StartLocation) : FVector::ZeroVector;
#endif
}

void AGrenadeActor::SetInHand()
{
	M_State = EGrenadeActorState::InHand;
}

void AGrenadeActor::ResetGrenade()
{
	M_NetThrowId = 0;
	M_NetVehicle.Reset();
	ClearThrowTimers();
	HideFuseWarning();
	M_TrackedVehicle = nullptr;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	DeactivateAttachedEffect();
	SetActorHiddenInGame(true);
	M_State = M_BurnState.TicksRemaining > 0 ? EGrenadeActorState::Burning : EGrenadeActorState::Idle;
}

void AGrenadeActor::ClearThrowTimers()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_ThrowTimerHandle);
	World->GetTimerManager().ClearTimer(M_LandingTimerHandle);
	World->GetTimerManager().ClearTimer(M_FuseTimerHandle);
	World->GetTimerManager().ClearTimer(M_NetExpireTimerHandle);
	World->GetTimerManager().ClearTimer(M_ChargeCountdownTimer);
}

void AGrenadeActor::ActivateAttachedEffect(UNiagaraSystem* AttachedEffect, const FVector& EffectScale)
{
	if (not GetIsValidAttachedEffectComponent())
	{
		return;
	}
	if (not AttachedEffect)
	{
		DeactivateAttachedEffect();
		return;
	}
	// Re-attach so the socket of the mesh set for this throw is used.
	M_AttachedEffectComponent->AttachToComponent(
		M_StaticMeshComponent,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		GrenadeComponentConstants::GrenadeEffectSocketName);
	M_AttachedEffectComponent->SetRelativeScale3D(EffectScale);
	if (M_AttachedEffectComponent->GetAsset() != AttachedEffect)
	{
		M_AttachedEffectComponent->SetAsset(AttachedEffect);
	}
	M_AttachedEffectComponent->Activate(true);
}

void AGrenadeActor::DeactivateAttachedEffect()
{
	if (not GetIsValidAttachedEffectComponent())
	{
		return;
	}
	M_AttachedEffectComponent->DeactivateImmediate();
}

bool AGrenadeActor::GetIsAvailableForThrow() const
{
	return M_State == EGrenadeActorState::Idle && not bM_DestroyWhenDone;
}

void AGrenadeActor::ReleaseFromPool()
{
	const bool bIsBusy = M_State == EGrenadeActorState::Flying || M_State == EGrenadeActorState::Fusing ||
		M_State == EGrenadeActorState::Burning;
	if (bIsBusy)
	{
		bM_DestroyWhenDone = true;
		return;
	}
	Destroy();
}

void AGrenadeActor::DestroyIfReleased()
{
	if (bM_DestroyWhenDone && M_State == EGrenadeActorState::Idle)
	{
		Destroy();
	}
}

void AGrenadeActor::SetGrenadeMesh(UStaticMesh* OverrideMesh)
{
	if (not GetIsValidStaticMeshComponent())
	{
		return;
	}
	if (OverrideMesh)
	{
		M_StaticMeshComponent->SetStaticMesh(OverrideMesh);
	}
}

bool AGrenadeActor::GetIsValidStaticMeshComponent() const
{
	if (IsValid(M_StaticMeshComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_StaticMeshComponent", __func__, this);
	return false;
}

bool AGrenadeActor::GetIsValidAttachedEffectComponent() const
{
	if (IsValid(M_AttachedEffectComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_AttachedEffectComponent", __func__, this);
	return false;
}

void AGrenadeActor::CacheEffectData(const FGrenadeComponentSettings& DamageParams)
{
	M_ExplosionEffect = DamageParams.ExplosionEffect;
	M_ExplosionSound = DamageParams.ExplosionSound;
	M_ExplosionSoundAttenuation = DamageParams.ExplosionSoundAttenuation;
	M_ExplosionSoundConcurrency = DamageParams.ExplosionSoundConcurrency;
	M_ExplosionEffectScale = DamageParams.ExplosionEffectScale;
}

void AGrenadeActor::StartThrowTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			M_ThrowTimerHandle,
			this,
			&AGrenadeActor::OnTickThrow,
			GrenadeComponentConstants::ThrowInterpInterval,
			true);
	}
}

void AGrenadeActor::OnTickThrow()
{
	if (not GetIsValidStaticMeshComponent())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		// Nullable by design: only sticky grenades thrown at a vehicle follow one.
		if (M_TrackedVehicle.IsValid())
		{
			M_EndLocation = M_TrackedVehicle->GetActorTransform().TransformPosition(M_TrackedLocalOffset);
		}
		const float Elapsed = World->GetTimerManager().GetTimerElapsed(M_LandingTimerHandle);
		const float Alpha = FMath::Clamp(Elapsed / M_ThrowDuration, 0.f, 1.f);
		const FVector NewLocation = CalculateArcLocation(Alpha);
		if (M_ThrowSettings.bOrientAlongFlight)
		{
			SetActorLocationAndRotation(NewLocation, CalculateArcDirection(Alpha).Rotation());
			return;
		}
		SetActorLocation(NewLocation);
	}
}

void AGrenadeActor::SetupFlightArc(const FGrenadeComponentSettings& DamageParams)
{
	using namespace GrenadeComponentConstants;
	M_ArcHeight = ArcHeight;
	M_ThrowDuration = ThrowTime;
	if (DamageParams.LaunchPitchDegrees <= 0.f)
	{
		return;
	}
	// A parabola that leaves at the launch pitch peaks at a quarter of the distance times tan(pitch) above the
	// release-to-target line; gravity then sets how long the climb and the fall take.
	const float Distance = FVector::Dist2D(M_StartLocation, M_EndLocation);
	const float LaunchPitchRadians = FMath::DegreesToRadians(DamageParams.LaunchPitchDegrees);
	M_ArcHeight = Distance * FMath::Tan(LaunchPitchRadians) * 0.25f;
	RaiseArcOverObstacles(Distance);
	const float SecondsToApex = FMath::Sqrt(2.f * M_ArcHeight / LobGravityCmPerSecondSquared);
	M_ThrowDuration = FMath::Max(MinLobFlightSeconds, 2.f * SecondsToApex);
}

void AGrenadeActor::RaiseArcOverObstacles(const float Distance)
{
	using namespace GrenadeComponentConstants;
	const float MaxArcHeight = Distance * FMath::Tan(FMath::DegreesToRadians(MaxLobPitchDegrees)) * 0.25f;
#if RTS_WITH_MAP_TESTS
	M_LastArcBlocker.Reset();
#endif
	for (int32 Step = 0; Step < MaxLobRaiseSteps && M_ArcHeight < MaxArcHeight && GetIsArcBlocked(); ++Step)
	{
		M_ArcHeight = FMath::Min(MaxArcHeight, M_ArcHeight * LobRaiseFactor);
	}
}

bool AGrenadeActor::GetIsArcBlocked() const
{
	using namespace GrenadeComponentConstants;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FCollisionQueryParams Params(TEXT("GrenadeLobArc"), false, this);
	int32 IgnoredUnits = 0;
	FVector Previous = CalculateArcLocation(LobArcCheckStartAlpha);
	for (int32 Segment = 1; Segment <= LobArcCheckSegments; ++Segment)
	{
		const float Alpha = FMath::Lerp(LobArcCheckStartAlpha, LobArcCheckEndAlpha,
		                                static_cast<float>(Segment) / LobArcCheckSegments);
		const FVector Next = CalculateArcLocation(Alpha);
		if (GetIsArcSegmentBlocked(*World, Previous, Next, Params, IgnoredUnits))
		{
			return true;
		}
		Previous = Next;
	}
	return false;
}

bool AGrenadeActor::GetIsArcSegmentBlocked(const UWorld& World, const FVector& From, const FVector& To,
                                           FCollisionQueryParams& Params, int32& InOutIgnoredUnits) const
{
	using namespace GrenadeComponentConstants;
	FHitResult Hit;
	while (World.LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
	{
		AActor* HitActor = Hit.GetActor();
		if (not IsValid(HitActor) || not HitActor->IsA<APawn>() || InOutIgnoredUnits >= MaxLobArcIgnoredUnits)
		{
#if RTS_WITH_MAP_TESTS
			M_LastArcBlocker = IsValid(HitActor) ? HitActor->GetName() : TEXT("no actor");
#endif
			return true;
		}
		Params.AddIgnoredActor(HitActor);
		++InOutIgnoredUnits;
	}
	return false;
}

void AGrenadeActor::OnLanded()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThrowTimerHandle);
	}
	if (M_TrackedVehicle.IsValid())
	{
		M_EndLocation = M_TrackedVehicle->GetActorTransform().TransformPosition(M_TrackedLocalOffset);
	}
	AActor* Vehicle = M_TrackedVehicle.Get();
	M_TrackedVehicle = nullptr;
	SetActorLocation(M_EndLocation);
	if (bM_VehicleReplay)
	{
		// Only the host knows which moving vehicle was hit. Wait for its impact without a local target query.
		M_State = EGrenadeActorState::Fusing;
		SetActorHiddenInGame(true);
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		NetCopy_Landed();
		return;
	}
	if (M_ThrowSettings.GrenadeAbility == EGrenadeAbilityType::RusVehicleMolotov)
	{
		OnGrenadeLanded.Broadcast(this, Vehicle);
		ApplyVehicleMolotovImpact(Vehicle);
		Explode();
		return;
	}
	AActor* StuckToVehicle = M_ThrowSettings.bStickToVehicles ? TryStickToVehicle() : nullptr;
	if (not IsValid(StuckToVehicle))
	{
		SettleOnGround();
	}
	OnGrenadeLanded.Broadcast(this, StuckToVehicle);
	const float FuseSeconds = M_ThrowSettings.FuseSecondsAfterLanding;
	UWorld* World = GetWorld();
	if (FuseSeconds <= 0.f || not IsValid(World))
	{
		Explode();
		return;
	}
	M_State = EGrenadeActorState::Fusing;
	ShowFuseWarning(FuseSeconds, IsValid(StuckToVehicle));
	World->GetTimerManager().SetTimer(M_FuseTimerHandle, this, &AGrenadeActor::Explode, FuseSeconds, false);
	if (M_ThrowSettings.GrenadeAbility == EGrenadeAbilityType::BreachCharge)
	{
		StartChargeCountdown();
	}
}

void AGrenadeActor::ApplyVehicleMolotovImpact(AActor* Vehicle)
{
	if (not IsValid(Vehicle) || not FRTSPlayerCollision::IsHitDamageableByPlayer(Vehicle, nullptr, M_ThrowOwningPlayer))
	{
		return;
	}
	UArmorCalculation* Armor = Vehicle->FindComponentByClass<UArmorCalculation>();
	const UHealthComponent* Health = Vehicle->FindComponentByClass<UHealthComponent>();
	if (not IsValid(Armor) || not IsValid(Health) || Health->GetIsInvulnerable())
	{
		return;
	}
	RTS_MAPTEST_DAMAGE_ATTACKER_SCOPE(M_ThrowOwningPlayer);
	constexpr int32 EngineId = VehicleModuleBalance::SlotOffset::Engine;
	const FVehicleModuleSnapshot Engine = Armor->GetModuleSnapshot(EngineId);
	constexpr float DamagedFraction = 0.5f;
	if (Engine.Type == EVehicleModuleTypes::Engine && Engine.State == EVehicleModuleState::Healthy)
	{
		Armor->DamageModule(EngineId, Engine.MaxHp * DamagedFraction);
	}
	// Module damage may already have ignited the engine. A damaged engine gets no new module roll.
	ATankMaster* Tank = Cast<ATankMaster>(Vehicle);
	if (Engine.Type == EVehicleModuleTypes::Engine && IsValid(Tank))
	{
		Tank->IgniteEngineIfUnlit();
	}
	// The direct impact is independent of fire resistance and the engine's own fire roll.
	Vehicle->TakeDamage(M_ThrowSettings.Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic),
	                    GetInstigatorController(), this);
}

AActor* AGrenadeActor::TryStickToVehicle()
{
	using namespace GrenadeComponentConstants;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	const FVector LandingLocation = GetActorLocation();
	UPrimitiveComponent* ClosestHull = FindClosestVehicleHull(
		*World, LandingLocation, StickToVehicleSearchRadius, M_ThrowOwningPlayer, this);
	if (not IsValid(ClosestHull))
	{
		return nullptr;
	}

	FVector PointOnHull;
	if (ClosestHull->GetClosestPointOnCollision(LandingLocation, PointOnHull) < 0.f)
	{
		PointOnHull = ClosestHull->Bounds.GetBox().GetClosestPointTo(LandingLocation);
	}
	SetActorLocation(PointOnHull);
	// Keeps the grenade on the hull while the vehicle drives on; the explosion happens where it is then.
	AttachToComponent(ClosestHull, FAttachmentTransformRules::KeepWorldTransform);
	return ClosestHull->GetOwner();
}

void AGrenadeActor::SettleOnGround()
{
	using namespace GrenadeComponentConstants;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// The target can be a vehicle top that drove away during the flight; drop onto the ground below.
	const FVector From = GetActorLocation() + FVector(0.f, 0.f, GroundSettleTraceUp);
	const FVector To = GetActorLocation() - FVector(0.f, 0.f, GroundSettleTraceDown);
	FHitResult GroundHit;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GrenadeSettleOnGround), false, this);
	if (World->LineTraceSingleByObjectType(GroundHit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic),
	                                       QueryParams))
	{
		SetActorLocation(GroundHit.ImpactPoint);
	}
}

void AGrenadeActor::ShowFuseWarning(const float FuseSeconds, const bool bIsStuckToVehicle)
{
	using namespace GrenadeComponentConstants;
	HideFuseWarning();
	UWorld* World = GetWorld();
	URTSRadiusPoolSubsystem* RadiusPool = IsValid(World) ? World->GetSubsystem<URTSRadiusPoolSubsystem>() : nullptr;
	if (not IsValid(RadiusPool))
	{
		return;
	}
	M_FuseWarningRadiusId = RadiusPool->CreateRTSRadius(GetActorLocation(), M_ThrowSettings.AoeRange,
	                                                    ERTSRadiusType::FullCircle_GrenadeFuse,
	                                                    FuseSeconds + FuseWarningLifetimeMargin);
	if (M_FuseWarningRadiusId == INDEX_NONE)
	{
		return;
	}
	RadiusPool->SetRTSRadiusScalarParameter(M_FuseWarningRadiusId, FuseWarningStartTimeParameter,
	                                        World->GetTimeSeconds());
	RadiusPool->SetRTSRadiusScalarParameter(M_FuseWarningRadiusId, FuseWarningDurationParameter, FuseSeconds);
	// Player grenades show in a calmer colour than the enemy's.
	const bool bHostileGrenade = FRTSPlayers::HasMatchRoles()
		? FRTSPlayers::AreHostile(FRTSPlayerStates::GetLocalPlayer(this), M_ThrowOwningPlayer)
		: not FRTSPlayers::IsHumanPlayer(M_ThrowOwningPlayer);
	RadiusPool->SetRTSRadiusScalarParameter(M_FuseWarningRadiusId, FuseWarningIsEnemyParameter,
	                                        bHostileGrenade ? 1.f : 0.f);
	if (bIsStuckToVehicle)
	{
		RadiusPool->AttachRTSRadiusToActorYawOnly(M_FuseWarningRadiusId, this, FVector::ZeroVector);
	}
}

void AGrenadeActor::HideFuseWarning()
{
	if (M_FuseWarningRadiusId == INDEX_NONE)
	{
		return;
	}
	UWorld* World = GetWorld();
	URTSRadiusPoolSubsystem* RadiusPool = IsValid(World) ? World->GetSubsystem<URTSRadiusPoolSubsystem>() : nullptr;
	// The pool may already have recycled it (lifetime expired or pool exhausted); only hide what is still ours.
	if (IsValid(RadiusPool) && RadiusPool->GetIsRTSRadiusIdActive(M_FuseWarningRadiusId))
	{
		RadiusPool->HideRTSRadiusById(M_FuseWarningRadiusId);
	}
	M_FuseWarningRadiusId = INDEX_NONE;
}

void AGrenadeActor::Explode()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	ClearThrowTimers();
	HideFuseWarning();
	const FVector ExplosionLocation = GetActorLocation();
	if (const auto* const Vehicle = M_NetVehicle.Get())
	{
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::VehicleGrenadeExplode;
		Cue.Amount = M_NetThrowId;
		Cue.Point = ExplosionLocation;
		FRTSNetCues::Note(*Vehicle, Cue, ERTSNetCueAudience::Seers);
	}
	// A dead launcher has no address. Only the already announced shot id and visible impact may survive it.
	else if (M_NetThrowId && FRTSNetRole::GetIsNetworkedMatch(GetWorld())
		&& (not M_NetVehicle.IsStale() || FRTSNetFeedback::Allowed(this)))
	{
		FRTSNetEventNotes::NoteGrenadeExplode(*this, M_NetThrowId, ExplosionLocation);
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	const FGrenadeComponentSettings& DamageParams = M_ThrowSettings;
	if (DamageParams.GrenadeAbility == EGrenadeAbilityType::BreachCharge)
	{
		ApplyChargeShock(ExplosionLocation);
	}
	else if (DamageParams.GrenadeAbility == EGrenadeAbilityType::Flashbang)
	{
		UFlashbangComponent::Detonate(*GetWorld(), ExplosionLocation, DamageParams.AoeRange, M_ThrowOwningPlayer);
	}
	UNiagaraComponent* ImpactEffect = PlayExplosionFX(ExplosionLocation);
	if (DamageParams.GrenadeAbility == EGrenadeAbilityType::RusVehicleMolotov && IsValid(ImpactEffect))
	{
		constexpr float FlameSeconds = 0.8f;
		FTimerHandle FlameTimer;
		ImpactEffect->GetWorld()->GetTimerManager().SetTimer(FlameTimer, ImpactEffect,
			&UNiagaraComponent::Deactivate, FlameSeconds, false);
	}
	if (DamageParams.AoeRange > 0.f && DamageParams.Damage > 0.f)
	{
		const TArray<TWeakObjectPtr<AActor>> ActorsToIgnore;
		// Measured to each victim's hull: a grenade on a tank's engine deck is inside the radius of that tank.
		constexpr EAoeFalloffDistance FalloffDistance = EAoeFalloffDistance::ClosestCollision;
		FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
			this,
			ExplosionLocation,
			DamageParams.AoeRange,
			DamageParams.Damage,
			DamageParams.AoeDamageExponentReduction,
			DamageParams.FullArmorPen,
			DamageParams.ArmorPenFallOff,
			DamageParams.MaxArmorPen,
			DamageParams.DamageType,
			FAoeInstigator::HostilesOf(M_ThrowOwningPlayer),
			EShieldDamageSource::Shrapnel,
			ActorsToIgnore,
			EVehicleModuleSplashPolicy::DamageExternalModules,
			static_cast<EWeaponShellType>(0),
			FalloffDistance,
			GrenadeComponentConstants::GetInfantryDamageMlt(DamageParams.DamageType));
	}
	StartBurnArea(DamageParams, ExplosionLocation, M_ThrowOwningPlayer, ImpactEffect);
	OnGrenadeExploded.Broadcast(this, ExplosionLocation);
	ResetGrenade();
	DestroyIfReleased();
}

bool AGrenadeActor::StartBurnArea(const FGrenadeComponentSettings& DamageParams, const FVector& BurnLocation,
                                  const int32 OwningPlayer, UNiagaraComponent* ImpactEffect)
{
	StopBurnArea();
	const FGrenadeBurnAreaSettings& BurnSettings = DamageParams.BurnArea;
	if (not BurnSettings.GetIsBurnAreaEnabled())
	{
		// No burn area: the impact effect plays out on its own.
		return false;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	M_BurnImpactEffectComponent = ImpactEffect;
	M_BurnState.BurnLocation = BurnLocation;
	M_BurnState.TicksRemaining = FMath::Max(
		1, FMath::FloorToInt(BurnSettings.BurnDuration / BurnSettings.BurnTickInterval));
	M_BurnState.DamagePerTick = BurnSettings.BurnDamagePerTick;
	M_BurnState.Radius = BurnSettings.BurnRadius > 0.f ? BurnSettings.BurnRadius : DamageParams.AoeRange;
	M_BurnState.DamageFalloffExponent = DamageParams.AoeDamageExponentReduction;
	M_BurnState.FullArmorPen = DamageParams.FullArmorPen;
	M_BurnState.ArmorPenFallOff = DamageParams.ArmorPenFallOff;
	M_BurnState.MaxArmorPen = DamageParams.MaxArmorPen;
	M_BurnState.DamageType = DamageParams.DamageType;
	M_BurnState.OwningPlayer = OwningPlayer;

	World->GetTimerManager().SetTimer(
		M_BurnState.BurnTickTimerHandle,
		this,
		&AGrenadeActor::OnBurnTick,
		BurnSettings.BurnTickInterval,
		true);
	return true;
}

void AGrenadeActor::OnBurnTick()
{
	if (M_BurnState.TicksRemaining <= 0)
	{
		StopBurnArea();
		return;
	}

	const TArray<TWeakObjectPtr<AActor>> ActorsToIgnore;
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		this,
		M_BurnState.BurnLocation,
		M_BurnState.Radius,
		M_BurnState.DamagePerTick,
		M_BurnState.DamageFalloffExponent,
		M_BurnState.FullArmorPen,
		M_BurnState.ArmorPenFallOff,
		M_BurnState.MaxArmorPen,
		M_BurnState.DamageType,
		// Asked on every tick: whoever became allied with the thrower meanwhile stops burning.
		FAoeInstigator::HostilesOf(M_BurnState.OwningPlayer),
		EShieldDamageSource::Flamethrower,
		ActorsToIgnore,
		EVehicleModuleSplashPolicy::Ignore,
		static_cast<EWeaponShellType>(0),
		EAoeFalloffDistance::ClosestCollision,
		GrenadeComponentConstants::GetInfantryDamageMlt(M_BurnState.DamageType));

	--M_BurnState.TicksRemaining;
	if (M_BurnState.TicksRemaining <= 0)
	{
		StopBurnArea();
	}
}

void AGrenadeActor::StopBurnArea()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_BurnState.BurnTickTimerHandle);
	}
	M_BurnState.TicksRemaining = 0;

	// Stop spawning new flames; live particles finish and the auto-destroying component cleans itself up.
	if (M_BurnImpactEffectComponent.IsValid())
	{
		M_BurnImpactEffectComponent->Deactivate();
	}
	M_BurnImpactEffectComponent = nullptr;
	if (M_State == EGrenadeActorState::Burning)
	{
		M_State = EGrenadeActorState::Idle;
		DestroyIfReleased();
	}
}

UNiagaraComponent* AGrenadeActor::PlayExplosionFX(const FVector& ExplosionLocation) const
{
	if (M_ExplosionSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			M_ExplosionSound,
			ExplosionLocation,
			FRotator::ZeroRotator,
			1.f,
			1.f,
			0.f,
			M_ExplosionSoundAttenuation,
			M_ExplosionSoundConcurrency);
	}
	if (M_ExplosionEffect)
	{
		return UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this,
			M_ExplosionEffect,
			ExplosionLocation,
			FRotator::ZeroRotator,
			M_ExplosionEffectScale);
	}
	return nullptr;
}

FVector AGrenadeActor::CalculateArcLocation(const float Alpha) const
{
	const FVector FlatLerp = FMath::Lerp(M_StartLocation, M_EndLocation, Alpha);
	const float Parabola = -4 * M_ArcHeight * FMath::Square(Alpha - 0.5f) + M_ArcHeight;
	FVector Offset = FlatLerp;
	Offset.Z += Parabola;
	return Offset;
}

FVector AGrenadeActor::CalculateArcDirection(const float Alpha) const
{
	// Derivative of CalculateArcLocation over Alpha: the straight line plus the parabola's slope.
	FVector Direction = M_EndLocation - M_StartLocation;
	Direction.Z += -8.f * M_ArcHeight * (Alpha - 0.5f);
	return Direction.GetSafeNormal();
}

UGrenadeComponent::UGrenadeComponent()
	: M_AbilityState(EGrenadeAbilityState::NotActive)
	  , M_GrenadesRemaining(0)
	  , M_OwningPlayer(INDEX_NONE)
{
	PrimaryComponentTick.bCanEverTick = false;
}

float UGrenadeComponent::GetGrenadeAoeRange() const
{
	return M_Settings.AoeRange;
}

float UGrenadeComponent::GetThrowRange() const
{
	return M_Settings.ThrowRange;
}

void UGrenadeComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_CacheOwningPlayer();
	BeginPlay_CreateGrenadePool();
	M_GrenadesRemaining = M_Settings.GrenadesPerSquad;
}

void UGrenadeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Not in BeginDestroy: destroying actors during garbage collection is unsafe.
	DestroyGrenadePool();
	Super::EndPlay(EndPlayReason);
}

void UGrenadeComponent::Init(ASquadController* SquadController)
{
	M_SquadController = SquadController;
	if (not GetIsValidSquadController())
	{
		return;
	}
	Init_SetAbilityWhenSquadDataLoaded();
}

void UGrenadeComponent::ExecuteThrowGrenade(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not CanUseGrenades())
	{
		// Nothing to throw: finish the order, so it does not block the queue.
		if (GetIsValidSquadController())
		{
			M_SquadController->DoneExecutingCommand(EAbilityID::IdThrowGrenade);
		}
		return;
	}
	ResetThrowSequenceState();
	ExecuteThrowGrenade_MoveOrThrow(TargetLocation);
}

void UGrenadeComponent::TerminateThrowGrenade()
{
	// A running throw finishes, and resupplying ends with the cooldown: neither is undone by a new order.
	if (M_AbilityState == EGrenadeAbilityState::Throwing ||
		M_AbilityState == EGrenadeAbilityState::ResupplyingGrenades)
	{
		return;
	}
	const bool bWasMovingToThrow = M_AbilityState == EGrenadeAbilityState::MovingToThrowPosition;
	// Leave the walk before stopping it: the stop reports the aborted move as an arrival, which would start the
	// throw (and its cooldown) inside this cancel.
	M_AbilityState = EGrenadeAbilityState::NotActive;
	if (bWasMovingToThrow)
	{
		ResetThrowSequenceState();
		if (GetIsValidSquadController())
		{
			M_SquadController->StopMovement();
		}
	}
	SetAbilityToThrowGrenade();
}

void UGrenadeComponent::CancelThrowGrenade()
{
	if (M_AbilityState != EGrenadeAbilityState::Throwing)
	{
		TerminateThrowGrenade();
		return;
	}
	const bool bHasReleasedGrenade = M_ThrowSequenceState.bM_HasReleasedGrenade;
	CancelThrowSequence();
	if (bHasReleasedGrenade)
	{
		M_AbilityState = EGrenadeAbilityState::ResupplyingGrenades;
		return;
	}
	RefundCancelledThrow();
}

EGrenadeAbilityType UGrenadeComponent::GetGrenadeAbilityType() const
{
	return M_Settings.GrenadeAbility;
}

bool UGrenadeComponent::GetIsValidSquadController() const
{
	if (M_SquadController.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_SquadController", __func__, GetOwner());
	return false;
}

void UGrenadeComponent::OnSquadUnitArrivedAtThrowLocation(ASquadUnit* SquadUnit)
{
	if (M_AbilityState != EGrenadeAbilityState::MovingToThrowPosition)
	{
		return;
	}

	if (M_ThrowSequenceState.bM_HasStarted)
	{
		return;
	}

	if (not M_ThrowSequenceState.bM_IsWaitingForArrival)
	{
		return;
	}

	if (not IsValid(SquadUnit))
	{
		return;
	}

	StartThrowSequence();
}

void UGrenadeComponent::OnSquadUnitDied(ASquadUnit* DeadUnit)
{
	if (M_AbilityState != EGrenadeAbilityState::Throwing || not IsValid(DeadUnit))
	{
		return;
	}

	FGrenadeThrowerState* ThrowerState = FindThrowerState(DeadUnit);
	if (not ThrowerState)
	{
		return;
	}

#if RTS_WITH_MAP_TESTS
	const auto* const Held = ThrowerState->M_AttachedGrenade.Get();
	FRTSNetLaunchTrace::ThrowerDied(Held ? Held->M_NetThrowId : 0);
#endif
	ResetThrowerState(*ThrowerState);
	ThrowerState->M_GrenadesRemaining = 0;
	ThrowerState->M_SquadUnit = nullptr;

	if (not HasPendingThrows())
	{
		OnThrowFinished();
	}
}

bool UGrenadeComponent::GetIsValidRTSComponent() const
{
	if (not M_RTSComponent.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_RTSComponent", __func__, GetOwner());
		return false;
	}
	return true;
}

void UGrenadeComponent::BeginPlay_CacheOwningPlayer()
{
	if (not GetIsValidSquadController())
	{
		return;
	}
	M_RTSComponent = M_SquadController->GetRTSComponent();
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	M_OwningPlayer = M_RTSComponent->GetOwningPlayer();
}

void UGrenadeComponent::Init_SetAbilityWhenSquadDataLoaded()
{
	TWeakObjectPtr<UGrenadeComponent> WeakThis(this);
	auto ApplyLambda = [WeakThis]() -> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->SetAbilityToThrowGrenade();
		if (WeakThis->GetGrenadeAbilityType() != EGrenadeAbilityType::BreachCharge)
		{
			WeakThis->AddVehicleMolotovIfEligible();
		}
	};

	M_SquadController->SquadDataCallbacks.CallbackOnSquadDataLoaded(ApplyLambda, WeakThis);
}

AActor* UGrenadeComponent::FindOrderedTargetVehicle(UWorld& World, const FVector& Location, const int32 OwningPlayer,
                                                   const AActor* IgnoredActor)
{
	using namespace GrenadeComponentConstants;
	const UPrimitiveComponent* TargetHull = FindClosestVehicleHull(
		World, Location, TargetVehicleSearchRadius, OwningPlayer, IgnoredActor);
	return IsValid(TargetHull) ? TargetHull->GetOwner() : nullptr;
}

void UGrenadeComponent::AddVehicleMolotovIfEligible()
{
	if (GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov || not GetIsValidSquadController())
	{
		return;
	}
	// The Mosin PTRS shares its gameplay subtype with other squads. Match the authored classes and their children.
	static const TSet<FName> EligibleClasses = {
		TEXT("Rus_Squad_Mosin_C"), TEXT("Rus_Squad_MosinPTRS_C"), TEXT("Rus_Squad_LargeMixBasic_C")
	};
	const UClass* SquadClass = M_SquadController->GetClass();
	while (SquadClass && not EligibleClasses.Contains(SquadClass->GetFName()))
	{
		SquadClass = SquadClass->GetSuperClass();
	}
	if (not SquadClass || FAbilityHelpers::GetGrenadeAbilityCompOfType(
		EGrenadeAbilityType::RusVehicleMolotov, M_SquadController.Get()))
	{
		return;
	}

	UGrenadeComponent* Extra = NewObject<UGrenadeComponent>(M_SquadController.Get());
	Extra->ConfigureVehicleMolotov();
	Extra->M_SquadController = M_SquadController;
	Extra->RegisterComponent();
	Extra->SetAbilityToThrowGrenade();
}

void UGrenadeComponent::ConfigureVehicleMolotov()
{
	FGrenadeComponentSettings& Settings = M_Settings;
	Settings.GrenadeAbility = EGrenadeAbilityType::RusVehicleMolotov;
	Settings.Cooldown = 60.f;
	Settings.ThrowRange = 900.f;
	Settings.Damage = 100.f;
	Settings.AoeRange = 0.f;
	Settings.bStickToVehicles = true;
	Settings.GrenadeMesh = LoadObject<UStaticMesh>(nullptr,
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/Molotov/SM_Molotov.SM_Molotov"));
	Settings.AttachedGrenadeEffect = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/RTS_Survival/SpecialEffects/Molotov/NS_Molotov_RagFlame.NS_Molotov_RagFlame"));
	Settings.AttachedGrenadeEffectScale = FVector(2.5);
	Settings.ExplosionEffect = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/RTS_Survival/SpecialEffects/Fire/N_RTS_FIre01_DitherAA.N_RTS_FIre01_DitherAA"));
	Settings.ExplosionEffectScale = FVector::OneVector;
}

void UGrenadeComponent::BeginPlay_CreateGrenadePool()
{
	const int32 GrenadesNeeded = M_Settings.SquadUnitsThrowing * M_Settings.GrenadesPerSquad;
	if (GrenadesNeeded <= 0)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		for (int32 i = 0; i < GrenadesNeeded; ++i)
		{
			AGrenadeActor* NewGrenade = World->SpawnActor<AGrenadeActor>();
			if (IsValid(NewGrenade))
			{
				M_GrenadePool.Add(NewGrenade);
				continue;
			}

			RTSFunctionLibrary::ReportError("Failed to spawn grenade actor during pool creation.");
		}
	}
}

namespace GrenadeComponentConstants
{
	bool IsInVehicleRearCone(const FTransform& Vehicle, const FVector& Origin)
	{
		const FVector Offset = Origin - Vehicle.GetLocation();
		const FVector Rear = -Vehicle.GetRotation().GetForwardVector().GetSafeNormal2D();
		constexpr double HalfAngleDegrees = 30.0;
		const double MinimumDot = FMath::Cos(FMath::DegreesToRadians(HalfAngleDegrees));
		return FVector::DotProduct(Offset.GetSafeNormal2D(), Rear) >= MinimumDot - UE_DOUBLE_SMALL_NUMBER;
	}
}

bool UGrenadeComponent::IsVehicleMolotovPosition(const FTransform& Vehicle, const FVector& Origin, const float Range)
{
	return FVector::DistSquared2D(Origin, Vehicle.GetLocation()) <= FMath::Square(Range)
		&& GrenadeComponentConstants::IsInVehicleRearCone(Vehicle, Origin);
}

FVector UGrenadeComponent::GetVehicleMolotovApproach(const FTransform& Vehicle, const float Range)
{
	// Leave room for the formation and the throwing hand inside the range limit.
	constexpr float ApproachFraction = 0.75f;
	return Vehicle.GetLocation() - Vehicle.GetRotation().GetForwardVector().GetSafeNormal2D() * Range * ApproachFraction;
}

bool UGrenadeComponent::CanReleaseAtVehicle(const FVector& Origin) const
{
	const AActor* Vehicle = M_ThrowSequenceState.TargetVehicle.Get();
	return IsValid(Vehicle) && FRTSPlayerCollision::IsHitDamageableByPlayer(Vehicle, nullptr, M_OwningPlayer)
		// Once ordered, driving away during the flank or montage must not invalidate the cast.
		&& GrenadeComponentConstants::IsInVehicleRearCone(Vehicle->GetActorTransform(), Origin);
}

// Keep the original vehicle and local impact point. Only unwind the interrupted windup.
void UGrenadeComponent::RepositionForVehicleMolotov()
{
	const uint64 OrderSerial = M_ThrowSequenceState.VehicleOrderSerial;
	if (not GetIsValidSquadController() ||
		not M_SquadController->GetDoesCurrentCommandExecutionMatch(EAbilityID::IdThrowGrenade, OrderSerial))
	{
		CancelThrowSequence();
		RefundCancelledThrow();
		return;
	}
	if (M_ThrowSequenceState.bM_HasStarted)
	{
		for (FGrenadeThrowerState& Thrower : M_ThrowerStates)
		{
			CancelThrowerState(Thrower);
		}
		M_ThrowerStates.Reset();
		RefundCancelledThrow();
		SetAbilityToCancel();
	}
	M_AbilityState = EGrenadeAbilityState::MovingToThrowPosition;
	M_ThrowSequenceState.bM_HasStarted = false;
	M_ThrowSequenceState.bM_IsWaitingForArrival = false;
	// Replacing paths inside an arrival callback can synchronously report the old paths as aborted.
	GetWorld()->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UGrenadeComponent::MoveToUpdatedRear, OrderSerial));
}

void UGrenadeComponent::MoveToUpdatedRear(const uint64 OrderSerial)
{
	if (M_AbilityState != EGrenadeAbilityState::MovingToThrowPosition || not GetIsValidSquadController() ||
		not M_SquadController->GetDoesCurrentCommandExecutionMatch(EAbilityID::IdThrowGrenade, OrderSerial))
	{
		return;
	}
	const AActor* Vehicle = M_ThrowSequenceState.TargetVehicle.Get();
	if (not IsValid(Vehicle) || not FRTSPlayerCollision::IsHitDamageableByPlayer(Vehicle, nullptr, M_OwningPlayer))
	{
		AbortUnreleasedThrow();
		return;
	}
	const FVector Destination = GetVehicleMolotovApproach(Vehicle->GetActorTransform(), M_Settings.ThrowRange);
	// A repeated partial path to an unchanged destination must not keep the command queue stuck.
	if (M_ThrowSequenceState.bM_HasRepositioned && Destination.Equals(M_ThrowSequenceState.ThrowLocation, 1.f))
	{
		AbortUnreleasedThrow();
		return;
	}
	M_ThrowSequenceState.bM_HasRepositioned = true;
	M_ThrowSequenceState.ThrowLocation = Destination;
	M_SquadController->RequestSquadMoveForAbility(Destination, EAbilityID::IdThrowGrenade);
	M_ThrowSequenceState.bM_IsWaitingForArrival = true;
}

void UGrenadeComponent::AbortUnreleasedThrow()
{
	CancelThrowSequence();
	RefundCancelledThrow();
	if (GetIsValidSquadController())
	{
		M_SquadController->DoneExecutingCommand(EAbilityID::IdThrowGrenade);
	}
}

#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent_ExecuteThrowGrenade_MoveOrThrow.inl"
bool UGrenadeComponent::GetMustMoveToThrow(const FVector& TargetLocation, FVector& OutThrowLocation) const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}
	if (GetGrenadeAbilityType() == EGrenadeAbilityType::BreachCharge)
	{
		OutThrowLocation = TargetLocation;
		return not HasPlanterAt(TargetLocation);
	}
	const float DistanceToTarget = FVector::Dist(M_SquadController->GetActorLocation(), TargetLocation);
	if (DistanceToTarget <= M_Settings.ThrowRange)
	{
		return false;
	}
	OutThrowLocation = CalculateThrowMoveLocation(TargetLocation);
	return true;
}

FVector UGrenadeComponent::CalculateThrowMoveLocation(const FVector& TargetLocation) const
{
	if (not GetIsValidSquadController())
	{
		return TargetLocation;
	}
	const FVector SquadLocation = M_SquadController->GetActorLocation();
	const FVector DirectionFromTarget = (SquadLocation - TargetLocation).GetSafeNormal();
	if (DirectionFromTarget.IsNearlyZero())
	{
		return SquadLocation;
	}
	return TargetLocation + (DirectionFromTarget * M_Settings.ThrowRange);
}

void UGrenadeComponent::CacheThrowSequenceLocations(const FVector& TargetLocation)
{
	M_ThrowSequenceState.TargetLocation = TargetLocation;
	M_ThrowSequenceState.ThrowLocation = GetGrenadeAbilityType() == EGrenadeAbilityType::BreachCharge
		? TargetLocation : CalculateThrowMoveLocation(TargetLocation);
	M_ThrowSequenceState.bM_IsWaitingForArrival = false;
	M_ThrowSequenceState.bM_HasStarted = false;
	CacheTargetVehicle(TargetLocation);
}

void UGrenadeComponent::CacheTargetVehicle(const FVector& TargetLocation)
{
	using namespace GrenadeComponentConstants;
	M_ThrowSequenceState.TargetVehicle = nullptr;
	UWorld* World = GetWorld();
	if (not M_Settings.bStickToVehicles || not IsValid(World))
	{
		return;
	}
	AActor* TargetVehicle = FindOrderedTargetVehicle(*World, TargetLocation, M_OwningPlayer, GetOwner());
	if (not IsValid(TargetVehicle))
	{
		return;
	}
	// A vehicle drives on during the walk, the throw animation and the flight; aim at the clicked spot on it.
	M_ThrowSequenceState.TargetVehicle = TargetVehicle;
	const ATankMaster* Tank = Cast<ATankMaster>(TargetVehicle);
	const FVector ImpactPoint = GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov && IsValid(Tank)
		                            ? Tank->GetEngineWorldLocation() : TargetLocation;
	M_ThrowSequenceState.TargetVehicleLocalOffset =
		TargetVehicle->GetActorTransform().InverseTransformPosition(ImpactPoint);
}

void UGrenadeComponent::TrackTargetVehicle(AGrenadeActor& Grenade, const FVector& ThrowStartLocation) const
{
	using namespace GrenadeComponentConstants;
	// Nullable by design: only sticky grenades ordered at a vehicle have one.
	if (not M_ThrowSequenceState.TargetVehicle.IsValid())
	{
		return;
	}
	AActor* TargetVehicle = M_ThrowSequenceState.TargetVehicle.Get();
	const FVector VehicleTarget = TargetVehicle->GetActorTransform().TransformPosition(
		M_ThrowSequenceState.TargetVehicleLocalOffset);
	if (GetGrenadeAbilityType() != EGrenadeAbilityType::RusVehicleMolotov
		&& FVector::Dist2D(ThrowStartLocation, VehicleTarget) > M_Settings.ThrowRange * MaxTrackedVehicleRangeMultiplier)
	{
		return;
	}
	Grenade.TrackVehicle(TargetVehicle, M_ThrowSequenceState.TargetVehicleLocalOffset);
}

void UGrenadeComponent::StartThrowSequence()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (M_AbilityState == EGrenadeAbilityState::Throwing)
	{
		ReportIllegalStateTransition(TEXT("Throwing"), TEXT("Throwing"));
		return;
	}
	if (GetGrenadeAbilityType() == EGrenadeAbilityType::BreachCharge)
	{
		PlaceBreachCharge();
		return;
	}
	if (GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov)
	{
		BuildThrowerStates();
		if (M_ThrowerStates.IsEmpty())
		{
			RepositionForVehicleMolotov();
			return;
		}
		M_ThrowSequenceState.TargetLocation = M_ThrowSequenceState.TargetVehicle->GetActorLocation();
	}
	M_ThrowSequenceState.bM_HasStarted = true;
	M_ThrowSequenceState.bM_IsWaitingForArrival = false;
	M_AbilityState = EGrenadeAbilityState::Throwing;
	SetAbilityToResupplying();
	StartCooldown();
	M_GrenadesRemaining = FMath::Max(0, M_GrenadesRemaining - 1);
	if (M_OwningPlayer == INDEX_NONE)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Owning player not cached before grenade throw. at function: StartThrowSequence"));
	}
	if (GetGrenadeAbilityType() != EGrenadeAbilityType::RusVehicleMolotov)
	{
		BuildThrowerStates();
	}
	if (M_ThrowerStates.Num() <= 0)
	{
		OnThrowFinished();
		return;
	}
	for (FGrenadeThrowerState& ThrowerState : M_ThrowerStates)
	{
		StartThrowForThrower(ThrowerState);
	}
}

void UGrenadeComponent::BuildThrowerStates()
{
	M_ThrowerStates.Reset();
	if (not GetIsValidSquadController())
	{
		return;
	}
	if (M_Settings.SquadUnitsThrowing <= 0 || M_Settings.GrenadesPerSquad <= 0)
	{
		return;
	}
	const TArray<ASquadUnit*> SquadUnits = M_SquadController->GetSquadUnitsChecked();
	int32 UnitsAdded = 0;
	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}
		if (GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov
			&& not CanReleaseAtVehicle(SquadUnit->GetActorLocation()))
		{
			continue;
		}
		if (not GetCanUnitThrow(*SquadUnit))
		{
			continue;
		}
		FGrenadeThrowerState ThrowerState;
		ThrowerState.M_SquadUnit = SquadUnit;
		ThrowerState.M_GrenadesRemaining = M_Settings.GrenadesPerSquad;
		M_ThrowerStates.Add(ThrowerState);
		UnitsAdded++;
		if (UnitsAdded >= M_Settings.SquadUnitsThrowing)
		{
			break;
		}
	}
}

void UGrenadeComponent::StartThrowForThrower(FGrenadeThrowerState& ThrowerState)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (ThrowerState.M_GrenadesRemaining <= 0)
	{
		return;
	}
	if (not ThrowerState.M_SquadUnit.IsValid())
	{
		ThrowerState.M_GrenadesRemaining = 0;
		return;
	}
	ASquadUnit* SquadUnit = ThrowerState.M_SquadUnit.Get();
	DisableThrowerWeapon(ThrowerState);
	const FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
		SquadUnit->GetActorLocation(),
		M_ThrowSequenceState.TargetLocation);
	SquadUnit->SetActorRotation(LookAtRotation);
	PlayThrowAnimation(*SquadUnit);
	AGrenadeActor* Grenade = AcquireGrenade();
	if (not IsValid(Grenade))
	{
		Grenade = SpawnFallbackGrenade();
	}
	if (not IsValid(Grenade))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("No grenade available to throw after attempting fallback spawn."));
		ThrowerState.M_GrenadesRemaining = 0;
		EnableThrowerWeapon(ThrowerState);
		return;
	}
	AttachGrenadeToThrower(ThrowerState, Grenade);
	if (not ThrowerState.M_AttachedGrenade.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("Failed to attach grenade to squad unit before throwing."));
		ThrowerState.M_GrenadesRemaining = 0;
		EnableThrowerWeapon(ThrowerState);
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		NetCopy_NoteThrow(*SquadUnit, *Grenade);
	}
	StartThrowTimer(ThrowerState);
}

void UGrenadeComponent::DisableThrowerWeapon(const FGrenadeThrowerState& ThrowerState) const
{
	if (not ThrowerState.M_SquadUnit.IsValid())
	{
		return;
	}
	ASquadUnit* SquadUnit = ThrowerState.M_SquadUnit.Get();
	if (not SquadUnit->GetIsValidWeapon())
	{
		return;
	}
	AInfantryWeaponMaster* InfantryWeapon = SquadUnit->GetInfantryWeapon();
	InfantryWeapon->DisableWeaponSearch(true, GetHidesWeaponWhileThrowing());
}

void UGrenadeComponent::PlayThrowAnimation(ASquadUnit& Thrower) const
{
	USquadUnitAnimInstance* AnimInstance = Thrower.GetAnimBP_SquadUnit();
	if (not IsValid(AnimInstance))
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("Invalid anim instance for grenade throw on unit %s."), *Thrower.GetName()));
		return;
	}
	AnimInstance->StopAllMontages();
	AnimInstance->PlayGrenadeThrowMontage(M_Settings.GrenadeThrowMontageDuration);
}

USceneComponent* UGrenadeComponent::GetGrenadeAttachParent(const ASquadUnit& Thrower, FName& OutSocketName) const
{
	USkeletalMeshComponent* MeshComponent = Thrower.GetMesh();
	if (not IsValid(MeshComponent))
	{
		return nullptr;
	}
	OutSocketName = GrenadeComponentConstants::GetGrenadeHoldPoint(*MeshComponent);
	return MeshComponent;
}

void UGrenadeComponent::EnableThrowerWeaponAfterRelease(const FGrenadeThrowerState& ThrowerState)
{
	const float HoldSeconds = GetPostReleaseHoldSeconds();
	UWorld* World = GetWorld();
	if (HoldSeconds <= 0.f || not IsValid(World))
	{
		EnableThrowerWeapon(ThrowerState);
		return;
	}
	const TWeakObjectPtr<ASquadUnit> WeakSquadUnit = ThrowerState.M_SquadUnit;
	FTimerHandle HoldTimer;
	World->GetTimerManager().SetTimer(HoldTimer, FTimerDelegate::CreateWeakLambda(this, [WeakSquadUnit]()
	{
		EnableWeaponOfUnit(WeakSquadUnit.Get());
	}), HoldSeconds, false);
}

void UGrenadeComponent::EnableWeaponOfUnit(ASquadUnit* SquadUnit)
{
	if (not IsValid(SquadUnit) || FRTSNetRole::BlockClientFire(SquadUnit)
		|| not SquadUnit->IsUnitAlive() || not SquadUnit->GetIsValidWeapon())
	{
		return;
	}
	SquadUnit->GetInfantryWeapon()->SetAutoEngageTargets(true);
}

void UGrenadeComponent::EnableThrowerWeapon(const FGrenadeThrowerState& ThrowerState) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not ThrowerState.M_SquadUnit.IsValid())
	{
		return;
	}
	ASquadUnit* SquadUnit = ThrowerState.M_SquadUnit.Get();
	if (not SquadUnit->GetIsValidWeapon())
	{
		return;
	}
	AInfantryWeaponMaster* InfantryWeapon = SquadUnit->GetInfantryWeapon();
	InfantryWeapon->SetAutoEngageTargets(true);
}

void UGrenadeComponent::CancelThrowSequence()
{
	for (FGrenadeThrowerState& ThrowerState : M_ThrowerStates)
	{
		CancelThrowerState(ThrowerState);
	}
	M_ThrowerStates.Reset();
	M_ThrowSequenceState = FGrenadeThrowSequenceState();
}

void UGrenadeComponent::CancelThrowerState(FGrenadeThrowerState& ThrowerState)
{
	ClearThrowTimer(ThrowerState);
	EnableThrowerWeapon(ThrowerState);
	if (ThrowerState.M_AttachedGrenade.IsValid())
	{
		DetachGrenadeFromThrower(ThrowerState);
		ThrowerState.M_AttachedGrenade->ResetGrenade();
	}
	ThrowerState.M_AttachedGrenade = nullptr;
	ThrowerState.M_AttachedGrenadeScale = FVector::OneVector;
}

void UGrenadeComponent::StartThrowTimer(FGrenadeThrowerState& ThrowerState)
{
	if (not ThrowerState.M_SquadUnit.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	ClearThrowTimer(ThrowerState);
	const TWeakObjectPtr<ASquadUnit> WeakSquadUnit = ThrowerState.M_SquadUnit;
	World->GetTimerManager().SetTimer(
		ThrowerState.M_ThrowTimerHandle,
		FTimerDelegate::CreateUObject(this, &UGrenadeComponent::OnThrowMontageFinished, WeakSquadUnit),
		GetReleaseDelaySeconds(),
		false);
}

void UGrenadeComponent::OnThrowMontageFinished(TWeakObjectPtr<ASquadUnit> SquadUnit)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	FGrenadeThrowerState* ThrowerState = FindThrowerState(SquadUnit);
	if (not ThrowerState)
	{
		return;
	}

	ClearThrowTimer(*ThrowerState);
	EnableThrowerWeaponAfterRelease(*ThrowerState);

	if (not ThrowerState->M_AttachedGrenade.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("Grenade missing when throw montage finished."));
		ThrowerState->M_GrenadesRemaining = 0;
		if (not HasPendingThrows())
		{
			OnThrowFinished();
		}
		return;
	}

	if (not ThrowerState->M_SquadUnit.IsValid())
	{
		ResetThrowerState(*ThrowerState);
		if (not HasPendingThrows())
		{
			OnThrowFinished();
		}
		return;
	}

	const FVector StartLocation = GetThrowStartLocation(*ThrowerState);
	if (GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov && not CanReleaseAtVehicle(StartLocation))
	{
		RepositionForVehicleMolotov();
		return;
	}
	AGrenadeActor* Grenade = ThrowerState->M_AttachedGrenade.Get();
	DetachGrenadeFromThrower(*ThrowerState);
	const FGrenadeComponentSettings LaunchSettings = GetLaunchSettings();
	Grenade->ThrowAndExplode(LaunchSettings, StartLocation, M_ThrowSequenceState.TargetLocation,
	                         M_OwningPlayer, LaunchSettings.GrenadeMesh);
	TrackTargetVehicle(*Grenade, StartLocation);
	PresentGrenadeLaunch(*ThrowerState->M_SquadUnit.Get(), StartLocation, *Grenade);
	M_ThrowSequenceState.bM_HasReleasedGrenade = true;
	ThrowerState->M_AttachedGrenade = nullptr;
	ThrowerState->M_AttachedGrenadeScale = FVector::OneVector;
	ThrowerState->M_GrenadesRemaining = FMath::Max(0, ThrowerState->M_GrenadesRemaining - 1);

	if (ThrowerState->M_GrenadesRemaining > 0)
	{
		StartThrowForThrower(*ThrowerState);
		return;
	}

	if (not HasPendingThrows())
	{
		OnThrowFinished();
	}
}

void UGrenadeComponent::ClearThrowTimer(FGrenadeThrowerState& ThrowerState)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ThrowerState.M_ThrowTimerHandle);
	}
}

void UGrenadeComponent::ResetThrowerState(FGrenadeThrowerState& ThrowerState)
{
	ClearThrowTimer(ThrowerState);

	if (ThrowerState.M_AttachedGrenade.IsValid())
	{
		DetachGrenadeFromThrower(ThrowerState);
		ThrowerState.M_AttachedGrenade->ResetGrenade();
	}

	ThrowerState.M_AttachedGrenade = nullptr;
	ThrowerState.M_AttachedGrenadeScale = FVector::OneVector;
}

void UGrenadeComponent::AttachGrenadeToThrower(FGrenadeThrowerState& ThrowerState, AGrenadeActor* Grenade)
{
	if (not IsValid(Grenade))
	{
		return;
	}

	if (not ThrowerState.M_SquadUnit.IsValid())
	{
		return;
	}

	ASquadUnit* SquadUnit = ThrowerState.M_SquadUnit.Get();
	FName HoldPoint = NAME_None;
	USceneComponent* AttachParent = GetGrenadeAttachParent(*SquadUnit, HoldPoint);
	if (not IsValid(AttachParent))
	{
		return;
	}

	ThrowerState.M_AttachedGrenade = Grenade;
	ThrowerState.M_AttachedGrenadeScale = Grenade->GetActorScale3D();
	Grenade->SetGrenadeMesh(M_Settings.GrenadeMesh);
	Grenade->SetInHand();
	Grenade->ActivateAttachedEffect(M_Settings.AttachedGrenadeEffect, M_Settings.AttachedGrenadeEffectScale);
	Grenade->AttachToComponent(
		AttachParent,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		HoldPoint);
	Grenade->SetActorScale3D(ThrowerState.M_AttachedGrenadeScale);
	Grenade->SetActorHiddenInGame(false);
}

void UGrenadeComponent::DetachGrenadeFromThrower(FGrenadeThrowerState& ThrowerState)
{
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && ThrowerState.M_SquadUnit.IsValid())
	{
		ThrowerState.M_SquadUnit->NetCopy_SetThrowing(false);
	}
	if (not ThrowerState.M_AttachedGrenade.IsValid())
	{
		return;
	}

	AGrenadeActor* Grenade = ThrowerState.M_AttachedGrenade.Get();
	Grenade->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Grenade->SetActorScale3D(ThrowerState.M_AttachedGrenadeScale);
}

FVector UGrenadeComponent::GetThrowStartLocation(const FGrenadeThrowerState& ThrowerState) const
{
	if (not ThrowerState.M_SquadUnit.IsValid())
	{
		return FVector::ZeroVector;
	}

	const ASquadUnit* SquadUnit = ThrowerState.M_SquadUnit.Get();
	if (GetLaunchesFromAttachedPoint() && ThrowerState.M_AttachedGrenade.IsValid())
	{
		return ThrowerState.M_AttachedGrenade->GetActorLocation();
	}
	USkeletalMeshComponent* MeshComponent = SquadUnit->GetMesh();
	if (not IsValid(MeshComponent))
	{
		return SquadUnit->GetActorLocation();
	}

	const FName HoldPoint = GrenadeComponentConstants::GetGrenadeHoldPoint(*MeshComponent);
	return HoldPoint.IsNone() ? MeshComponent->GetComponentLocation() : MeshComponent->GetSocketLocation(HoldPoint);
}

UGrenadeComponent::FGrenadeThrowerState* UGrenadeComponent::FindThrowerState(
	const TWeakObjectPtr<ASquadUnit>& SquadUnit)
{
	for (FGrenadeThrowerState& ThrowerState : M_ThrowerStates)
	{
		if (ThrowerState.M_SquadUnit == SquadUnit)
		{
			return &ThrowerState;
		}
	}
	return nullptr;
}

bool UGrenadeComponent::HasPendingThrows() const
{
	for (const FGrenadeThrowerState& ThrowerState : M_ThrowerStates)
	{
		if (ThrowerState.M_SquadUnit.IsValid() && ThrowerState.M_GrenadesRemaining > 0)
		{
			return true;
		}
	}
	return false;
}

void UGrenadeComponent::ResetThrowSequenceState()
{
	for (FGrenadeThrowerState& ThrowerState : M_ThrowerStates)
	{
		ResetThrowerState(ThrowerState);
	}

	M_ThrowerStates.Reset();
	M_ThrowSequenceState = FGrenadeThrowSequenceState();
}

void UGrenadeComponent::OnThrowFinished()
{
	if (M_AbilityState != EGrenadeAbilityState::Throwing)
	{
		ReportIllegalStateTransition(UEnum::GetValueAsString(M_AbilityState), TEXT("ResupplyingGrenades"));
	}

	ResetThrowSequenceState();
	M_AbilityState = EGrenadeAbilityState::ResupplyingGrenades;
	if (GetIsValidSquadController())
	{
		M_SquadController->DoneExecutingCommand(EAbilityID::IdThrowGrenade);
	}
}

void UGrenadeComponent::StartCooldown()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			M_CooldownTimerHandle,
			this,
			&UGrenadeComponent::ResetCooldown,
			M_Settings.Cooldown,
			false);
	}
}

void UGrenadeComponent::ResetCooldown()
{
	if (M_AbilityState == EGrenadeAbilityState::MovingToThrowPosition)
	{
		ReportIllegalStateTransition(TEXT("MovingToThrowPosition"), TEXT("NotActive"));
	}
	if (M_AbilityState == EGrenadeAbilityState::Throwing)
	{
		ReportIllegalStateTransition(TEXT("Throwing"), TEXT("NotActive"));
	}

	M_GrenadesRemaining = M_Settings.GrenadesPerSquad;
	M_AbilityState = EGrenadeAbilityState::NotActive;
	SetAbilityToThrowGrenade();
}

void UGrenadeComponent::RefundCancelledThrow()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CooldownTimerHandle);
	}
	M_GrenadesRemaining = FMath::Min(M_GrenadesRemaining + 1, M_Settings.GrenadesPerSquad);
	M_AbilityState = EGrenadeAbilityState::NotActive;
	SetAbilityToThrowGrenade();
}

bool UGrenadeComponent::CanUseGrenades() const
{
	if (M_AbilityState == EGrenadeAbilityState::Throwing || M_AbilityState == EGrenadeAbilityState::ResupplyingGrenades)
	{
		return false;
	}
	return M_GrenadesRemaining > 0;
}

AGrenadeActor* UGrenadeComponent::AcquireGrenade()
{
	bool bIsAnyGrenadeStillBurning = false;
	for (TObjectPtr<AGrenadeActor>& Grenade : M_GrenadePool)
	{
		if (not IsValid(Grenade))
		{
			continue;
		}
		if (Grenade->GetIsAvailableForThrow())
		{
			return Grenade.Get();
		}
		bIsAnyGrenadeStillBurning |= Grenade->GetGrenadeState() == EGrenadeActorState::Burning ||
			Grenade->GetGrenadeState() == EGrenadeActorState::Fusing ||
			Grenade->GetGrenadeState() == EGrenadeActorState::Flying;
	}

	// Grenades still flying, on their fuse or burning are busy on purpose; the caller spawns a fallback grenade.
	if (not bIsAnyGrenadeStillBurning)
	{
		RTSFunctionLibrary::ReportError(
			"Grenade pool exhausted or invalid when attempting to acquire a grenade at function AquireGrenade");
	}
	return nullptr;
}

AGrenadeActor* UGrenadeComponent::SpawnFallbackGrenade()
{
	if (UWorld* World = GetWorld())
	{
		AGrenadeActor* FallbackGrenade = World->SpawnActor<AGrenadeActor>();
		if (IsValid(FallbackGrenade))
		{
			M_GrenadePool.Add(FallbackGrenade);
			return FallbackGrenade;
		}
	}

	RTSFunctionLibrary::ReportError("Failed to spawn fallback grenade actor. SpawnFallBackGrenade");
	return nullptr;
}

void UGrenadeComponent::DestroyGrenadePool()
{
	for (TObjectPtr<AGrenadeActor>& Grenade : M_GrenadePool)
	{
		if (IsValid(Grenade))
		{
			// Thrown grenades still explode; their thrower's squad dying does not defuse them.
			Grenade->ReleaseFromPool();
		}
	}
	M_GrenadePool.Empty();
}

FUnitAbilityEntry UGrenadeComponent::CreateGrenadeAbilityEntry(const EAbilityID AbilityId) const
{
	FUnitAbilityEntry AbilityEntry;
	AbilityEntry.AbilityId = AbilityId;
	AbilityEntry.CustomType = static_cast<int32>(M_Settings.GrenadeAbility);
	if (AbilityId == EAbilityID::IdThrowGrenade)
	{
		AbilityEntry.CooldownDuration = M_Settings.Cooldown;
	}
	return AbilityEntry;
}

void UGrenadeComponent::SetAbilityToResupplying()
{
	if (not GetIsValidSquadController())
	{
		return;
	}

	const FUnitAbilityEntry GrenadeAbilityEntry = CreateGrenadeAbilityEntry(EAbilityID::IdGrenadesResupplying);
	if (not M_SquadController->SwapAbility(EAbilityID::IdCancelThrowGrenade, GrenadeAbilityEntry.CustomType,
	                                      GrenadeAbilityEntry))
	{
		M_SquadController->SwapAbility(EAbilityID::IdThrowGrenade, GrenadeAbilityEntry.CustomType, GrenadeAbilityEntry);
	}
}

#include "GrenadeComponent_ThrowCard.inl"

void UGrenadeComponent::SetAbilityToCancel()
{
	if (not GetIsValidSquadController())
	{
		return;
	}

	const FUnitAbilityEntry GrenadeAbilityEntry = CreateGrenadeAbilityEntry(EAbilityID::IdCancelThrowGrenade);
	M_SquadController->SwapAbility(EAbilityID::IdThrowGrenade, GrenadeAbilityEntry.CustomType, GrenadeAbilityEntry);
}

void UGrenadeComponent::ReportIllegalStateTransition(const FString& FromState, const FString& ToState) const
{
	const FString Message = FString::Printf(TEXT("Illegal grenade state transition: %s to %s"), *FromState, *ToState);
	RTSFunctionLibrary::ReportError(Message);
}
