// Copyright (C) 2020-2023 Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Components/ChildActorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedInfantryTurret.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "ComponentUtils.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/GameUI/Healthbar/AmmoHealthBar/AmmoHpBarTrackerState/FAmmoHpBarTrackerState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/RTSComponents/VehicleFireFeedbackComponent/VehicleFireFeedbackComponent.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/MultiTraceWeapon/WeaponStateMultiTrace.h"
#include "RTS_Survival/Weapons/WeaponData/MultiProjectileWeapon/UWeaponStateMultiProjectile.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateMultiHitLaser.h"
#include "Trace/Trace.h"
#include "RTS_Survival/Weapons/Turret/TurretOwner/TurretOwner.h"
DEFINE_LOG_CATEGORY_STATIC(LogRTSChargedTurret, Log, All);
DEFINE_LOG_CATEGORY_STATIC(LogRTSTurretTargetSearch, Log, All);

ACPPTurretsMaster::ACPPTurretsMaster()
	: SceneSkeletalMesh(nullptr)
	  , RotationSpeed(30)
	  , TargetPitch(0)
	  , M_WorldSpawnedIn(nullptr)
	  , M_MaxTurretPitch(0)
	  , M_MinTurretPitch(0)
{
	SetActorTickInterval(DeveloperSettings::Optimization::TurretTickInterval);
	M_WeaponAIState = EWeaponAIState::None;
	// Defaults covered by struct default members.
}
void ACPPTurretsMaster::SetTargetPreference(const ETargetPreference NewTargetPreference)
{
	if (TargetPreference == ETargetPreference::Aircraft)
	{
		// Special case used to identify that this turret can attack air; no change possible.	
		return;
	}
	TargetPreference = NewTargetPreference;
}
void ACPPTurretsMaster::SetAutoEngageTargets(const bool bUseLastTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		if (FRTSNetRole::BlockAutoEngage(*this))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(GetWorld());
#endif
	}
	const ATankMaster* TankOwner = Cast<ATankMaster>(TurretOwner.GetObject());
	if (IsValid(TankOwner) && TankOwner->GetHasMountedWeaponLock())
	{
		return;
	}
	if (GetIsEngagementBlockedByOwner())
	{
		return;
	}
	// Rebuild from the mounted weapons before target search resumes; lock-bound state changes can leave this cache stale.
	UpdateTurretRangeBasedOnWeapons();
	M_WeaponAIState = EWeaponAIState::AutoEngage;
	StopAllWeaponsFire(!bUseLastTarget);
	InitiateAutoEngageTimers();
	OnTurretActive();
}
void ACPPTurretsMaster::SetEngageSpecificTarget(AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const ATankMaster* TankOwner = Cast<ATankMaster>(TurretOwner.GetObject());
	if (IsValid(TankOwner) && TankOwner->GetHasMountedWeaponLock())
	{
		return;
	}
	if (not Target || GetIsEngagementBlockedByOwner())
	{
		return;
	}
	if (not GetFollowsOwnerAttackOrders() || not GetCanEngageTargetActor(Target))
	{
		KeepAutoEngagingInsteadOfOrder();
		return;
	}
	// If already aiming at this actor: ignore.
	if (TargetingData.GetTargetActor() == Target)
	{
		return;
	}
	M_WeaponAIState = EWeaponAIState::SpecificEngage;
	bM_IgnorePendingTargetSearch = bM_IsPendingTargetSearch;
	StopAllWeaponsFire(true);
	// Preserve turret state changes but store target in struct.
	SetTarget(Target);
	InitiateSpecificTargetTimers();
}
void ACPPTurretsMaster::SetEngageGroundLocation(const FVector& GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const ATankMaster* TankOwner = Cast<ATankMaster>(TurretOwner.GetObject());
	if (IsValid(TankOwner) && TankOwner->GetHasMountedWeaponLock())
	{
		return;
	}
	if (not EnsureWorldIsValid() || GetIsEngagementBlockedByOwner())
	{
		return;
	}
	if (not GetFollowsOwnerAttackOrders())
	{
		KeepAutoEngagingInsteadOfOrder();
		return;
	}
	M_WeaponAIState = EWeaponAIState::TargetGround;
	bM_IgnorePendingTargetSearch = bM_IsPendingTargetSearch;
	StopAllWeaponsFire(/*InvalidateTarget*/true);
	OnTurretActive();
	TargetingData.SetTargetGround(GroundLocation);
	// Aim at the ground right away, like SetTarget: otherwise a tick before the first SpecificEngage compares the
	// turret against the stale idle yaw, reports it rotated to engage and the turret fires once before it turns.
	SteeringState.M_TargetRotator = GetTargetRotation(TargetingData.GetActiveTargetLocation(),
	                                                  GetTurretTransform().GetLocation());
	bM_IsRotatedToEngage = false;
	bM_IsFullyRotatedToTarget = false;
	// Use the specific-engage loop so we get OnTurretOutOfRange / OnTurretInRange callbacks to the owner (tank).
	InitiateSpecificTargetTimers();
}
FTurretIdleAnimationState::FTurretIdleAnimationState(): M_BaseLocalYaw(0), M_TargetLocalYaw(0),
                                                        M_IdleTurretRotationType(EIdleRotation::Idle_Animate)
{
}
void ACPPTurretsMaster::Tick(float DeltaTime)
{
	if (bM_NetCPPTurretsMasterClient)
	{
		NetCopy_TrackGoal();
	}
	// 0.33 ms with 123 turrets.
	// trace_cpuprofiler_event_scope(acppturretsmaster::tick);
	if (M_LoadingPositionPhase != ELoadingPositionPhase::None)
	{
		TickLoadingPosition(DeltaTime);
	}
	if (M_LoadingPositionPhase != ELoadingPositionPhase::Holding && not bM_IsFullyRotatedToTarget)
	{
		RotateTurret(DeltaTime);
	}
}
void ACPPTurretsMaster::UpdateTargetPitchCPP(float NewPitch)
{
	TargetPitch = FMath::Clamp(NewPitch, M_MinTurretPitch, M_MaxTurretPitch);
	if (M_LoadingPositionPhase != ELoadingPositionPhase::None)
	{
		// TickLoadingPosition shows the pitch until the launcher is back on its target.
		return;
	}
	UpdateTargetPitchForAnimation(FMath::Clamp(TargetPitch, M_MinAnimationPitch, M_MaxAnimationPitch));
}
void ACPPTurretsMaster::SetAnimationPitchLimits(const float MinPitch, const float MaxPitch)
{
	if (FMath::IsNearlyEqual(M_MinAnimationPitch, MinPitch) && FMath::IsNearlyEqual(M_MaxAnimationPitch, MaxPitch))
	{
		return;
	}
	M_MinAnimationPitch = MinPitch;
	M_MaxAnimationPitch = MaxPitch;
	UpdateTargetPitchForAnimation(FMath::Clamp(TargetPitch, M_MinAnimationPitch, M_MaxAnimationPitch));
}
void ACPPTurretsMaster::InitTurretOwner(AActor* NewTurretOwner)
{
	if (NewTurretOwner->Implements<UTurretOwner>())
	{
		TurretOwner.SetInterface(Cast<ITurretOwner>(NewTurretOwner));
		TurretOwner.SetObject(NewTurretOwner);
	}
	BindToOwningPlayerChangesOf(NewTurretOwner);
	// A turret whose player is already known and that is handed to another owner (an adopted team weapon) takes
	// over the player of that owner; a new turret keeps resolving it on first use in GetOwningPlayer.
	constexpr int32 UnresolvedOwningPlayer = -1;
	if (M_OwningPlayer == UnresolvedOwningPlayer || TurretOwner.GetInterface() == nullptr)
	{
		return;
	}
	const int32 PlayerOfNewOwner = TurretOwner.GetInterface()->GetOwningPlayer();
	if (FRTSPlayers::IsValidPlayer(PlayerOfNewOwner) && PlayerOfNewOwner != M_OwningPlayer)
	{
		ApplyOwningPlayerToWeapons(PlayerOfNewOwner);
	}
}
void ACPPTurretsMaster::BindToOwningPlayerChangesOf(const AActor* NewTurretOwner)
{
	if (URTSComponent* PreviousRTSComponent = M_OwnerRTSComponentListenedTo.Get())
	{
		PreviousRTSComponent->OnOwningPlayerChanged.RemoveAll(this);
	}
	M_OwnerRTSComponentListenedTo.Reset();
	URTSComponent* OwnerRTSComponent = IsValid(NewTurretOwner)
		                                   ? NewTurretOwner->FindComponentByClass<URTSComponent>()
		                                   : nullptr;
	if (not IsValid(OwnerRTSComponent))
	{
		return;
	}
	OwnerRTSComponent->OnOwningPlayerChanged.AddUObject(this, &ACPPTurretsMaster::OnTurretOwnerChangedPlayer);
	M_OwnerRTSComponentListenedTo = OwnerRTSComponent;
}
void ACPPTurretsMaster::OnTurretOwnerChangedPlayer(const uint8 /*OldOwningPlayer*/, const uint8 NewOwningPlayer)
{
	ApplyOwningPlayerToWeapons(NewOwningPlayer);
}
void ACPPTurretsMaster::ApplyOwningPlayerToWeapons(const int32 NewOwningPlayer)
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
bool ACPPTurretsMaster::EnsureWorldIsValid()
{
	if (IsValid(M_WorldSpawnedIn))
	{
		return true;
	}
	M_WorldSpawnedIn = GetWorld();
	return IsValid(M_WorldSpawnedIn);
}
#if RTS_WITH_MAP_TESTS
bool ACPPTurretsMaster::MapTest_GetIsWeaponSearchActive() const
{
	return IsValid(M_WorldSpawnedIn) && M_WorldSpawnedIn->GetTimerManager().IsTimerActive(M_WeaponSearchHandle);
}

TOptional<bool> ACPPTurretsMaster::MapTest_GetGroundOrderSurvivesLateSearch(const FVector& Ground, AActor& FoundEnemy)
{
	if (bM_IsPendingTargetSearch)
	{
		return TOptional<bool>();
	}
	const TArray<AActor*> LateAnswer = {&FoundEnemy};
	OnTargetsFound(LateAnswer);
	const bool bTakesEnemyWithoutOrder = TargetingData.GetTargetActor() == &FoundEnemy;
	bM_IsPendingTargetSearch = true;
	SetEngageGroundLocation(Ground);
	OnTargetsFound(LateAnswer);
	if (not bTakesEnemyWithoutOrder)
	{
		return TOptional<bool>();
	}
	return TargetingData.GetTargetActor() == nullptr && TargetingData.GetIsTargetValid();
}
#endif
bool ACPPTurretsMaster::GetIsEngagementBlockedByOwner() const
{
	const ITurretOwner* const OwnerInterface = TurretOwner.GetInterface();
	if (OwnerInterface == nullptr || not IsValid(TurretOwner.GetObject()))
	{
		return false;
	}
	return not OwnerInterface->GetCanMountedWeaponsEngage();
}
void ACPPTurretsMaster::SetOwningPlayer(const int32 NewOwningPlayer)
{
	// Weapon setup passes the owner of its init struct, which Blueprints may leave at 0: the turret then fights for
	// the player of the unit it is mounted on.
	M_OwningPlayer = FRTSWeaponHelpers::ResolveWeaponOwningPlayer(NewOwningPlayer, this);
	TargetingData.InitTargetStruct(M_OwningPlayer, GetWorld());
	// Guns on the player's building expansions show the team colour like the player's vehicles; a gun handed to another
	// player loses it again.
	FRTS_TeamColor::RefreshTeamColorForOwningPlayer(this, M_OwningPlayer);
	// No unit gives a gun on an expansion its logo.
	FRTS_FactionFlags::SetupFactionFlagsForOwner(*this, M_OwningPlayer);
}
void ACPPTurretsMaster::InitiateAutoEngageTimers()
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
	M_WeaponSearchDel.BindUObject(this, &ACPPTurretsMaster::AutoEngage);
	M_WorldSpawnedIn->GetTimerManager().SetTimer(M_WeaponSearchHandle,
	                                             M_WeaponSearchDel, M_WeaponSearchTimeInterval, true);
}
void ACPPTurretsMaster::InitiateSpecificTargetTimers()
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
	M_WeaponSearchDel.BindUObject(this, &ACPPTurretsMaster::SpecificEngage);
	M_WorldSpawnedIn->GetTimerManager().SetTimer(M_WeaponSearchHandle,
	                                             M_WeaponSearchDel, M_WeaponSearchTimeInterval, true);
}
TArray<UWeaponState*> ACPPTurretsMaster::GetWeapons()
{
	TArray<UWeaponState*> Weapons;
	for (const auto EachWeapon : M_TWeapons)
	{
		if (IsValid(EachWeapon))
		{
			Weapons.Add(EachWeapon);
		}
	}
	return Weapons;
}
int32 ACPPTurretsMaster::GetOwningPlayer()
{
	if (M_OwningPlayer == -1)
	{
		SetOwningPlayer(TurretOwner.GetInterface() ? TurretOwner.GetInterface()->GetOwningPlayer() : -1);
	}
	return M_OwningPlayer;
}
void ACPPTurretsMaster::UpgradeWeaponRange(const UWeaponState* MyWeapon, const float RangeMlt)
{
	if (not IsValid(MyWeapon))
	{
		return;
	}
	for (auto EachWeapon : M_TWeapons)
	{
		if (IsValid(EachWeapon) && EachWeapon == MyWeapon)
		{
			EachWeapon->UpgradeWeaponWithRangeMlt(RangeMlt);
			UpdateTurretRangeBasedOnWeapons();
		}
	}
}
void ACPPTurretsMaster::DisableTurret()
{
	if (M_WeaponSearchHandle.IsValid())
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	}
	DisableAllWeapons();
	// reset target data.
	TargetingData.ResetTarget();
}
void ACPPTurretsMaster::ApplyMaterialToAllMeshComponents(UMaterialInterface* MaterialOverride) const
{
	if (not IsValid(MaterialOverride))
	{
		return;
	}
	TArray<UMeshComponent*> MeshComponents;
	GetComponents<UMeshComponent>(MeshComponents);
	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		if (not IsValid(MeshComponent))
		{
			continue;
		}
		const int32 MaterialCount = MeshComponent->GetNumMaterials();
		for (int32 MaterialIndex = 0; MaterialIndex < MaterialCount; MaterialIndex++)
		{
			MeshComponent->SetMaterial(MaterialIndex, MaterialOverride);
		}
	}
}
void ACPPTurretsMaster::OnSetupTurret(AActor* OwnerOfTurret)
{
	if (M_AmmoTrackingState.bIsUsingWeaponAmmoTracker)
	{
		M_AmmoTrackingState.SetActorWithAmmoWidget(OwnerOfTurret);
	}
}
float ACPPTurretsMaster::GetTurretYawLimit() const
{
	return 0.f;
}
bool ACPPTurretsMaster::GetCanTraverseToLocation(const FVector& TargetLocation) const
{
	if (not GetHasFixedTraverseArc() || not GetIsValidSceneSkeletalMesh())
	{
		return true;
	}
	// The same yaw the steering uses: a target accepted here can always be aimed at, also on a slope.
	float LocalYaw = 0.f;
	if (not GetMountLocalYaw(GetTargetRotation(TargetLocation, GetTurretTransform().GetLocation()).Yaw, LocalYaw))
	{
		return true;
	}
	return FMath::IsNearlyEqual(GetReachableLocalYaw(LocalYaw), LocalYaw);
}
bool ACPPTurretsMaster::GetHasFixedTraverseArc() const
{
	return TraverseArc.bLimitTraverseArc || M_ClosedArcHalfAngle > 0.f;
}
bool ACPPTurretsMaster::GetMountLocalYaw(const float WorldYaw, float& OutLocalYaw) const
{
	const USceneComponent* const TurretRootComponent = GetRootComponent();
	const USceneComponent* const MountComponent = IsValid(TurretRootComponent)
		                                              ? TurretRootComponent->GetAttachParent()
		                                              : nullptr;
	if (not IsValid(MountComponent))
	{
		return false;
	}
	const FQuat WorldQuat = FRotator(0.f, WorldYaw, 0.f).Quaternion();
	OutLocalYaw = (MountComponent->GetComponentQuat().Inverse() * WorldQuat).Rotator().Yaw;
	return true;
}
float ACPPTurretsMaster::GetReachableLocalYaw(const float LocalYaw) const
{
	return GetYawOutsideClosedArc(TraverseArc.GetYawInsideArc(LocalYaw));
}
float ACPPTurretsMaster::GetNextLocalYaw(const float CurrentLocalYaw, const float TargetLocalYaw,
                                         const float MaxStep) const
{
	return TraverseArc.bLimitTraverseArc
		       ? FTurretTraverseArc::StepInsideArc(CurrentLocalYaw, TargetLocalYaw, MaxStep)
		       : TurnAroundClosedArc(CurrentLocalYaw, TargetLocalYaw, MaxStep);
}
void ACPPTurretsMaster::SetClosedYawArc(const FVector& WorldDirection, const float HalfAngle)
{
	const USceneComponent* const TurretRootComponent = GetRootComponent();
	const USceneComponent* const MountComponent = IsValid(TurretRootComponent)
		                                              ? TurretRootComponent->GetAttachParent()
		                                              : nullptr;
	if (not IsValid(MountComponent))
	{
		return;
	}
	M_ClosedArcCenterLocalYaw =
		MountComponent->GetComponentTransform().InverseTransformVectorNoScale(WorldDirection).Rotation().Yaw;
	const bool bIsClosing = M_ClosedArcHalfAngle <= 0.f && HalfAngle > 0.f;
	M_ClosedArcHalfAngle = HalfAngle;
	if (bIsClosing && GetIsInClosedYawArc(TurretRootComponent->GetRelativeRotation().Yaw))
	{
		// Wakes a turret that had finished turning.
		bM_IsRotatedToEngage = false;
		bM_IsFullyRotatedToTarget = false;
	}
}
bool ACPPTurretsMaster::GetIsInClosedYawArc(const float LocalYaw) const
{
	return FMath::Abs(FMath::FindDeltaAngleDegrees(M_ClosedArcCenterLocalYaw, LocalYaw)) < M_ClosedArcHalfAngle;
}
float ACPPTurretsMaster::GetYawOutsideClosedArc(const float LocalYaw) const
{
	if (not GetIsInClosedYawArc(LocalYaw))
	{
		return LocalYaw;
	}
	const float DegreesFromCenter = FMath::FindDeltaAngleDegrees(M_ClosedArcCenterLocalYaw, LocalYaw);
	const float DegreesToEdge = DegreesFromCenter < 0.f ? -M_ClosedArcHalfAngle : M_ClosedArcHalfAngle;
	return FRotator::NormalizeAxis(M_ClosedArcCenterLocalYaw + DegreesToEdge);
}
float ACPPTurretsMaster::TurnAroundClosedArc(const float CurrentLocalYaw, const float TargetLocalYaw,
                                             const float MaxStep) const
{
	if (M_ClosedArcHalfAngle <= 0.f)
	{
		return FMath::FixedTurn(CurrentLocalYaw, TargetLocalYaw, MaxStep);
	}
	if (GetIsInClosedYawArc(CurrentLocalYaw))
	{
		return FMath::FixedTurn(CurrentLocalYaw, GetYawOutsideClosedArc(CurrentLocalYaw), MaxStep);
	}
	// Measured from the arc's middle, the open side is one range from 0 to 360 without a seam.
	const float CurrentFromCenter = FRotator::ClampAxis(CurrentLocalYaw - M_ClosedArcCenterLocalYaw);
	const float TargetFromCenter = FRotator::ClampAxis(TargetLocalYaw - M_ClosedArcCenterLocalYaw);
	const float Step = FMath::Clamp(TargetFromCenter - CurrentFromCenter, -MaxStep, MaxStep);
	return FRotator::NormalizeAxis(CurrentLocalYaw + Step);
}
float ACPPTurretsMaster::GetIdleAnimationYawTarget() const
{
	if (not TraverseArc.bLimitTraverseArc)
	{
		return PickIdleYawNearFront(GetIdleFrontYaw());
	}
	constexpr float MarginFromArcEndDegrees = 5.f;
	constexpr float MountForwardYaw = 0.f;
	const float LocalIdleYaw = PickIdleYawNearFront(MountForwardYaw, TraverseArc.MinYaw + MarginFromArcEndDegrees,
	                                                TraverseArc.MaxYaw - MarginFromArcEndDegrees);
	return FRotator::NormalizeAxis(GetIdleFrontYaw() + LocalIdleYaw);
}
float ACPPTurretsMaster::GetIdleFrontYaw() const
{
	// The root turns relative to its mount (the hull socket), so the mount's world yaw is the turret's front.
	const USceneComponent* const TurretRootComponent = GetRootComponent();
	const USceneComponent* const MountComponent = IsValid(TurretRootComponent)
		                                              ? TurretRootComponent->GetAttachParent()
		                                              : nullptr;
	if (not IsValid(MountComponent))
	{
		return GetBaseRotation().Yaw;
	}
	return MountComponent->GetComponentRotation().Yaw;
}
float ACPPTurretsMaster::PickIdleYawNearFront(const float FrontYaw)
{
	return FRotator::NormalizeAxis(
		FrontYaw + FMath::RandRange(-MaxIdleYawFromFrontDegrees, MaxIdleYawFromFrontDegrees));
}
float ACPPTurretsMaster::PickIdleYawNearFront(const float FrontYaw, const float MinLimitYaw, const float MaxLimitYaw)
{
	const float LowestIdleYaw = FMath::Max(FrontYaw - MaxIdleYawFromFrontDegrees, MinLimitYaw);
	const float HighestIdleYaw = FMath::Min(FrontYaw + MaxIdleYawFromFrontDegrees, MaxLimitYaw);
	if (LowestIdleYaw > HighestIdleYaw)
	{
		// The front lies outside the traverse arc: idle anywhere in the arc.
		return FMath::RandRange(MinLimitYaw, MaxLimitYaw);
	}
	return FMath::RandRange(LowestIdleYaw, HighestIdleYaw);
}
void ACPPTurretsMaster::BeginPlay()
{
	bM_NetCPPTurretsMasterClient = FRTSNetRole::GetIsConnectedClient(*this);
	// Calls beginplay on blueprint.
	ACPPWeaponsMaster::BeginPlay();
	SetActorTickEnabled(true);
	if (AActor* ParentActor = GetParentActor(); ParentActor && ParentActor->GetClass()->ImplementsInterface(
		UTurretOwner::StaticClass()))
	{
		InitTurretOwner(ParentActor);
		InitSelectionDelegatesOfOwner(ParentActor);
	}
	M_WorldSpawnedIn = GetWorld();
	if (ACPPController* NewPlayerController = Cast<ACPPController>(UGameplayStatics::GetPlayerController(this, 0)))
	{
		PlayerController = NewPlayerController;
	}
	else if (not FRTSNetRole::GetIsConnectedClient(*this) && not FRTS_Statics::GetIsInPreGameHangar(this))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "PlayerController", "ACPPTurretsMaster::BeginPlay");
	}
	// For trace weapons.
	SetupCallbackToProjectileManager();
#include "CPPTurretsMaster_VerifyAmmo.inl"
	BeginPlay_ScheduleVehicleModuleRegistration();
}
void ACPPTurretsMaster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndPlay_CancelVehicleModuleRegistration();
	Super::EndPlay(EndPlayReason);
}
void ACPPTurretsMaster::BeginPlay_ScheduleVehicleModuleRegistration()
{
	ATankMaster* TankOwner = Cast<ATankMaster>(GetParentActor());
	UWorld* World = GetWorld();
	if (not IsValid(TankOwner) || not IsValid(World) || not GetHasOwnVehicleModuleMount())
	{
		return;
	}
	M_ModuleRegistrationTank = TankOwner;
	TankOwner->AddPendingTurretModuleRegistration(this);
	// Blueprint BeginPlay adds the weapons, so the weapon array is only guaranteed complete next tick.
	const TWeakObjectPtr<ACPPTurretsMaster> WeakTurret(this);
	M_ModuleRegistrationTimerHandle = World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateLambda([WeakTurret]()
		{
			if (not WeakTurret.IsValid())
			{
				return;
			}
			WeakTurret->OnVehicleModuleRegistrationTimer();
		}));
}
void ACPPTurretsMaster::OnVehicleModuleRegistrationTimer()
{
	M_ModuleRegistrationTimerHandle.Invalidate();
	if (not GetIsValidModuleRegistrationTank())
	{
		return;
	}
	M_ModuleRegistrationTank->OnTurretReadyForModuleRegistration(this);
}

void ACPPTurretsMaster::EndPlay_CancelVehicleModuleRegistration()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ModuleRegistrationTimerHandle);
	}
	// No validator: the tank is commonly destroyed together with, and before, its turrets.
	ATankMaster* TankOwner = M_ModuleRegistrationTank.Get();
	M_ModuleRegistrationTank.Reset();
	if (IsValid(TankOwner))
	{
		TankOwner->CancelTurretModuleRegistration(this);
	}
}

bool ACPPTurretsMaster::GetIsValidModuleRegistrationTank() const
{
	if (M_ModuleRegistrationTank.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ModuleRegistrationTank",
		"GetIsValidModuleRegistrationTank",
		this
	);
	return false;
}

UWeaponState* ACPPTurretsMaster::GetLargestCalibreWeapon() const
{
	UWeaponState* LargestWeapon = nullptr;
	for (UWeaponState* Weapon : M_TWeapons)
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		// Strictly larger only, so equal calibres keep the first weapon in array order.
		const bool bIsLarger = not IsValid(LargestWeapon)
			|| Weapon->GetRawWeaponData().WeaponCalibre > LargestWeapon->GetRawWeaponData().WeaponCalibre;
		if (bIsLarger)
		{
			LargestWeapon = Weapon;
		}
	}
	return LargestWeapon;
}

void ACPPTurretsMaster::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	BP_PostInit();
}

int32 ACPPTurretsMaster::GetOwningPlayerForWeaponInit()
{
	if (AActor* OwnerActor = GetParentActor())
	{
		if (ITurretOwner* OwnerInterface = Cast<ITurretOwner>(OwnerActor))
		{
			return OwnerInterface->GetOwningPlayer();
		}
		RTSFunctionLibrary::ReportError("No OwnerInterface found for turret: " + GetName() +
			"\n at function: ACPPTurretsMaster::GetOwningPlayerForWeaponInit");
	}
	RTSFunctionLibrary::ReportError("No Owning Player found for turret: " + GetName()
		+ "\n at function: ACPPTurretsMaster::GetOwningPlayerForWeaponInit");
	return int32();
}

FRotator ACPPTurretsMaster::GetTargetRotation(const FVector& TargetLocation, const FVector& TurretLocation) const
{
	return UKismetMathLibrary::MakeRotator(0, 0,
	                                       UKismetMathLibrary::FindLookAtRotation(TurretLocation, TargetLocation).Yaw);
}

void ACPPTurretsMaster::SteerTowardLocationWithoutTarget(const FVector& WorldLocation)
{
	IdleAnimationState.bM_UseLocalYawTarget = false;
	IdleAnimationState.bM_IsRecentringToFront = false;
	SteeringState.M_TargetRotator = GetTargetRotation(WorldLocation, GetTurretTransform().GetLocation());
	bM_IsFullyRotatedToTarget = false;
}

FTransform ACPPTurretsMaster::GetTurretTransform() const
{
	if (not GetIsValidSceneSkeletalMesh())
	{
		if (not bM_HasReportedMissingMesh)
		{
			bM_HasReportedMissingMesh = true;
			RTSFunctionLibrary::ReportError("Turret has no mesh: call InitTurretsMaster in its Blueprint with the "
				"skeletal mesh. Turret: " + GetName() + " on " + GetNameSafe(GetParentActor()));
		}
		return GetActorTransform();
	}
	return SceneSkeletalMesh->GetComponentTransform();
}

void ACPPTurretsMaster::InitTurretsMaster(USkeletalMeshComponent* NewSceneSkeletalMesh)
{
	SceneSkeletalMesh = NewSceneSkeletalMesh;

	if (GetIsValidSceneSkeletalMesh())
	{
		// Remember the mesh’s local "forward" yaw as our base for Idle_Base
		IdleAnimationState.M_BaseLocalYaw = SceneSkeletalMesh->GetRelativeRotation().Yaw;
	}
}

void ACPPTurretsMaster::InitChildTurret(const float NewRotationSpeed,
                                        const float NewMaxPitch,
                                        const float NewMinPitch,
                                        EIdleRotation NewIdleTurretRotationType)
{
	RotationSpeed = M_RotationSpeedOverride > 0.f ? M_RotationSpeedOverride : NewRotationSpeed;
	M_MaxTurretPitch = NewMaxPitch;
	M_MinTurretPitch = NewMinPitch;
	IdleAnimationState.M_IdleTurretRotationType = NewIdleTurretRotationType;
}

float ACPPTurretsMaster::GetTurretRotationSpeed() const
{
	float TraverseMultiplier = 1.f;
	for (int32 Index = 0; Index < M_ModuleTraverseSources.Num(); ++Index)
	{
		if (M_ModuleTraverseSources[Index].IsValid() && M_ModuleTraverseMultipliers.IsValidIndex(Index))
		{
			TraverseMultiplier = FMath::Min(TraverseMultiplier, M_ModuleTraverseMultipliers[Index]);
		}
	}
	return RotationSpeed * TraverseMultiplier * M_FieldKitTraverseMultiplier;
}

UMeshComponent* ACPPTurretsMaster::GetModuleBindingMesh() const
{
	return SceneSkeletalMesh;
}

void ACPPTurretsMaster::SetModuleTraverseMultiplier(UObject* Source, const float Multiplier)
{
	if (not IsValid(Source))
	{
		return;
	}
	const int32 ExistingIndex = M_ModuleTraverseSources.IndexOfByPredicate(
		[Source](const TWeakObjectPtr<UObject>& ExistingSource)
		{
			return ExistingSource.Get() == Source;
		});
	if (ExistingIndex != INDEX_NONE)
	{
		M_ModuleTraverseMultipliers[ExistingIndex] = FMath::Clamp(Multiplier, 0.f, 1.f);
		return;
	}
	M_ModuleTraverseSources.Add(TWeakObjectPtr<UObject>(Source));
	M_ModuleTraverseMultipliers.Add(FMath::Clamp(Multiplier, 0.f, 1.f));
}

void ACPPTurretsMaster::ClearModuleTraverseMultiplier(const UObject* Source)
{
	for (int32 Index = M_ModuleTraverseSources.Num() - 1; Index >= 0; --Index)
	{
		if (M_ModuleTraverseSources[Index].IsValid() && M_ModuleTraverseSources[Index].Get() != Source)
		{
			continue;
		}
		M_ModuleTraverseSources.RemoveAt(Index);
		M_ModuleTraverseMultipliers.RemoveAt(Index);
	}
}

void ACPPTurretsMaster::RegisterIgnoreActor(AActor* ActorToIgnore, const bool bRegister)
{
	if (not RTSFunctionLibrary::RTSIsValid(ActorToIgnore))
	{
		return;
	}
	for (auto EachWeapon : M_TWeapons)
	{
		if (IsValid(EachWeapon))
		{
			EachWeapon->RegisterActorToIgnore(ActorToIgnore, bRegister);
		}
	}
}

void ACPPTurretsMaster::OnWeaponAdded(const int32 WeaponIndex, UWeaponState* Weapon)
{
	if (M_AmmoTrackingState.bIsUsingWeaponAmmoTracker)
	{
		M_AmmoTrackingState.CheckIsWeaponToTrack(WeaponIndex, Weapon);
	}

	if (GetIsValidVehicleFireFeedbackComponent())
	{
		M_VehicleFireFeedbackComponent->OnTurretWeaponAdded(WeaponIndex, Weapon);
	}
}

void ACPPTurretsMaster::OnWeaponBehaviourChangesRange(const UWeaponState* ReportingWeaponState, const float NewRange)
{
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupWeaponAmmoTracker(FAmmoTrackerInitSettings AmmoTrackingSettings)
{
	if (not AmmoTrackingSettings.EnsureIsValid())
	{
		return;
	}
	// After this the actor to look on for the widget still needs to be set.
	M_AmmoTrackingState.AmmoTrackerInitSettings = AmmoTrackingSettings;
	M_AmmoTrackingState.bIsUsingWeaponAmmoTracker = true;
	for (uint8 i = 0; i < M_TWeapons.Num(); ++i)
	{
		UWeaponState* EachWeapon = M_TWeapons[i];
		if (IsValid(EachWeapon))
		{
			M_AmmoTrackingState.CheckIsWeaponToTrack(i, EachWeapon);
		}
	}
}

FVector& ACPPTurretsMaster::GetFireDirection(const int32 /*WeaponIndex*/)
{
	return SteeringState.M_TargetDirection;
}

FVector& ACPPTurretsMaster::GetTargetLocation(const int32 WeaponIndex)
{
	return TargetingData.GetActiveTargetLocation();
}

AActor* ACPPTurretsMaster::GetTargetActor(const int32 WeaponIndex) const
{
	(void)WeaponIndex;
	return TargetingData.GetTargetActor();
}

bool ACPPTurretsMaster::AllowWeaponToReload(const int32 /*WeaponIndex*/) const
{
	return true;
}

void ACPPTurretsMaster::OnWeaponKilledActor(const int32 /*WeaponIndex*/, AActor* KilledActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not TargetingData.WasKilledActorCurrentTarget(KilledActor))
	{
		return;
	}

	if (TurretOwner)
	{
		// Owner will dictate turret behaviour after this.
		TurretOwner.GetInterface()->OnMountedWeaponTargetDestroyed(this, nullptr, TargetingData.GetTargetActor(),
		                                                           true);
	}
	else
	{
		SetAutoEngageTargets(false);
	}

	if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Turret killed specific target!");
	}
}

void ACPPTurretsMaster::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
                                            const int32 WeaponCalibre)
{
	BP_PlayWeaponAnimation(WeaponIndex, FireMode);

	if (GetIsValidVehicleFireFeedbackComponent())
	{
		M_VehicleFireFeedbackComponent->NotifyWeaponFired(
			WeaponIndex,
			WeaponCalibre,
			GetTurretRootWorldYawDegrees());
	}

	if (TurretOwner)
	{
		TurretOwner->OnFireWeapon(this);
	}
}

void ACPPTurretsMaster::SetVehicleFireFeedbackComponent(UVehicleFireFeedbackComponent* InVehicleFireFeedbackComponent)
{
	M_VehicleFireFeedbackComponent = InVehicleFireFeedbackComponent;
}

bool ACPPTurretsMaster::BGetIsInRangeOfTarget() const
{ return bM_IsInRange; }

bool ACPPTurretsMaster::GetIsValidVehicleFireFeedbackComponent() const
{
	if (M_VehicleFireFeedbackComponent.IsValid())
	{
		return true;
	}
	// NO ERROR REPORT!! not all turrets will have a component for feedback.
	return false;
}

float ACPPTurretsMaster::GetTurretRootWorldYawDegrees() const
{
	const USceneComponent* const TurretRootComponent = GetRootComponent();
	if (not IsValid(TurretRootComponent))
	{
		return GetActorRotation().Yaw;
	}

	return TurretRootComponent->GetComponentRotation().Yaw;
}

void ACPPTurretsMaster::OnProjectileHit(const bool bBounced)
{
	if (TurretOwner)
	{
		TurretOwner->OnProjectileHit(bBounced);
	}
}

void ACPPTurretsMaster::OnReloadStart(const int32 WeaponIndex, const float ReloadTime)
{
	ReloadWeapon(WeaponIndex, ReloadTime);
	StartLoadingPosition(WeaponIndex, ReloadTime);

	if (TurretOwner)
	{
		TurretOwner->OnTurretWeaponReloadStart(this, WeaponIndex, ReloadTime);
	}
}

void ACPPTurretsMaster::StartLoadingPosition(const int32 WeaponIndex, const float ReloadTime)
{
	UWorld* const World = GetWorld();
	const float HoldSeconds = ReloadTime - LoadingPosition.ReturnSeconds;
	if (not LoadingPosition.bHoldWhileReloading || WeaponIndex != LoadingPosition.WeaponIndex || not IsValid(World)
		|| HoldSeconds <= 0.f)
	{
		return;
	}
	if (M_LoadingPositionPhase == ELoadingPositionPhase::None)
	{
		M_LoadingShownPitch = FMath::Clamp(TargetPitch, M_MinAnimationPitch, M_MaxAnimationPitch);
	}
	M_LoadingPositionPhase = ELoadingPositionPhase::Holding;
	bM_IsRotatedToEngage = false;
	World->GetTimerManager().SetTimer(M_LoadingPositionTimer, this,
	                                  &ACPPTurretsMaster::StartReturnFromLoadingPosition, HoldSeconds, false);
}

void ACPPTurretsMaster::StartReturnFromLoadingPosition()
{
	M_LoadingPositionPhase = ELoadingPositionPhase::Returning;
	bM_IsFullyRotatedToTarget = false;
}

void ACPPTurretsMaster::TickLoadingPosition(const float DeltaTime)
{
	const bool bIsHolding = M_LoadingPositionPhase == ELoadingPositionPhase::Holding;
	const float WantedPitch = bIsHolding ? LoadingPosition.Pitch : TargetPitch;
	M_LoadingShownPitch = FMath::FInterpConstantTo(M_LoadingShownPitch, WantedPitch, DeltaTime,
	                                               LoadingPosition.PitchDegreesPerSecond);
	UpdateTargetPitchForAnimation(M_LoadingShownPitch);
	if (bIsHolding)
	{
		RotateToLoadingYaw(DeltaTime);
		return;
	}
	if (FMath::IsNearlyEqual(M_LoadingShownPitch, WantedPitch))
	{
		M_LoadingPositionPhase = ELoadingPositionPhase::None;
	}
}

void ACPPTurretsMaster::RotateToLoadingYaw(const float DeltaTime)
{
	USceneComponent* const TurretRootComponent = GetRootComponent();
	if (not IsValid(TurretRootComponent) || not IsValid(TurretRootComponent->GetAttachParent()))
	{
		return;
	}
	bM_IsRotatedToEngage = false;
	FRotator LocalRotation = TurretRootComponent->GetRelativeRotation();
	if (FMath::IsNearlyZero(FMath::FindDeltaAngleDegrees(LocalRotation.Yaw, LoadingPosition.LocalYaw), 0.01f))
	{
		return;
	}
	LocalRotation.Yaw = FMath::FixedTurn(LocalRotation.Yaw, LoadingPosition.LocalYaw,
	                                     GetTurretRotationSpeed() * DeltaTime);
	TurretRootComponent->SetRelativeRotation(LocalRotation.GetNormalized());
}

void ACPPTurretsMaster::OnReloadFinished(const int32 WeaponIndex)
{
	if (M_LoadingPositionPhase == ELoadingPositionPhase::Holding && WeaponIndex == LoadingPosition.WeaponIndex)
	{
		// The reload ended early (instant reload).
		StartReturnFromLoadingPosition();
	}
	BP_OnReloadFinished(WeaponIndex);
}

void ACPPTurretsMaster::ForceSetAllWeaponsFullyReloaded()
{
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not EachWeapon)
		{
			continue;
		}
		EachWeapon->ForceInstantReload();
	}
}

void ACPPTurretsMaster::RegisterNativePassengerWeapon(UWeaponState& Weapon, const int32 Player)
{
	SetOwningPlayer(Player);
	M_TWeapons.Add(&Weapon);
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupDirectHitWeapon(FInitWeaponStateDirectHit DirectHitWeaponParameters)
{
	SetOwningPlayer(DirectHitWeaponParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}
	UWeaponStateDirectHit* DirectHit = NewObject<UWeaponStateDirectHit>(this);
	DirectHit->InitDirectHitWeapon(
		DirectHitWeaponParameters.OwningPlayer,
		WeaponIndex,
		DirectHitWeaponParameters.GetWeaponNameEnum(),
		DirectHitWeaponParameters.WeaponBurstMode,
		DirectHitWeaponParameters.WeaponOwner,
		DirectHitWeaponParameters.MeshComponent,
		DirectHitWeaponParameters.FireSocketName,
		World,
		DirectHitWeaponParameters.WeaponVFX,
		DirectHitWeaponParameters.WeaponShellCase,
		DirectHitWeaponParameters.BurstCooldown,
		DirectHitWeaponParameters.SingleBurstAmountMaxBurstAmount,
		DirectHitWeaponParameters.MinBurstAmount,
		DirectHitWeaponParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(DirectHit);
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupBulletStreamWeapon(const FInitWeaponStateDirectHit& Parameters)
{
	SetOwningPlayer(Parameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World || not IsValid(Parameters.MeshComponent))
	{
		RTSFunctionLibrary::ReportError("Missing world or mesh for bullet stream on " + GetName());
		return;
	}
	UWeaponStateBulletStream* Stream = NewObject<UWeaponStateBulletStream>(this);
	Stream->InitStream(Parameters, M_TWeapons.Num(), *World);
	M_TWeapons.Add(Stream);
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters)
{
	// The HQ and the field trench share the turret Blueprint and both stream, as do opted-in turrets (MG tower).
	static const FName FrontMount(TEXT("FrontMG42"));
	const UChildActorComponent* Mount = GetParentComponent();
	const bool bIsHQFrontMount = Mount && Mount->GetFName() == FrontMount && Cast<ANomadicVehicle>(GetParentActor());
	const bool bIsTrenchMount = IsValid(Cast<ARTSTrenchModification>(GetParentActor()));
	const ATankMaster* ParentTank = Cast<ATankMaster>(GetParentActor());
	const UObject* Vehicle = IsValid(ParentTank) ? ParentTank : TurretOwner.GetObject();
	const EWeaponName WeaponName = UWeaponStateBulletStream::ResolveVehicleWeapon(TraceWeaponParameters, Vehicle);
	const bool bFieldMG42 = WeaponName == EWeaponName::Ger_PitMG42_7_92MM;
	const bool bVehicleGunner = bFieldMG42 && IsA<AEmbeddedInfantryTurret>()
		&& Cast<ATankMaster>(Vehicle);
	if (WeaponName == EWeaponName::Ger_TankMG_42 || bVehicleGunner)
	{
		UWeaponStateBulletStream::ApplyVehicleMG42Setup(TraceWeaponParameters);
		SetupBulletStreamWeapon(TraceWeaponParameters);
		return;
	}
	if (bFieldMG42 && (bIsHQFrontMount || bIsTrenchMount || bUseBulletStreamForFieldMG42))
	{
		SetupBulletStreamWeapon(TraceWeaponParameters);
		return;
	}
	SetOwningPlayer(TraceWeaponParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}
	const FName UniqueName = MakeUniqueObjectName(this, UWeaponStateTrace::StaticClass());

	UWeaponStateTrace* Trace = NewObject<UWeaponStateTrace>(this, UniqueName);
	Trace->InitTraceWeapon(
		TraceWeaponParameters.OwningPlayer,
		WeaponIndex,
		WeaponName,
		TraceWeaponParameters.WeaponBurstMode,
		TraceWeaponParameters.WeaponOwner,
		TraceWeaponParameters.MeshComponent,
		TraceWeaponParameters.FireSocketName,
		World,
		TraceWeaponParameters.WeaponVFX,
		TraceWeaponParameters.WeaponShellCase,
		TraceWeaponParameters.BurstCooldown,
		TraceWeaponParameters.SingleBurstAmountMaxBurstAmount,
		TraceWeaponParameters.MinBurstAmount,
		TraceWeaponParameters.CreateShellCasingOnEveryRandomBurst,
		TraceWeaponParameters.TraceProjectileType);
	M_TWeapons.Add(Trace);
	UpdateTurretRangeBasedOnWeapons();

	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(Trace, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupMultiTraceWeapon(FInitWeaponStateMultiTrace MultiTraceWeaponParameters)
{
	SetOwningPlayer(MultiTraceWeaponParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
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
	UpdateTurretRangeBasedOnWeapons();

	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(MultiTrace, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupLaserWeapon(const FInitWeaponStateLaser& LaserWeaponParameters)
{
	SetOwningPlayer(LaserWeaponParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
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
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupMultiHitLaserWeapon(const FInitWeaponStateMultiHitLaser& LaserWeaponParameters)
{
	SetOwningPlayer(LaserWeaponParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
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
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupFlameThrowerWeapon(const FInitWeaponStateFlameThrower& FlameWeaponParameters)
{
	SetOwningPlayer(FlameWeaponParameters.OwningPlayer);

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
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
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupProjectileWeapon(FInitWeaponStateProjectile ProjectileWeaponParameters)
{
	SetOwningPlayer(ProjectileWeaponParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}
	const bool bIsMainGun = M_MainGunIndex == INDEX_NONE;
	if (bIsMainGun && not M_MainGunNameOverride.IsNone())
	{
		ProjectileWeaponParameters.WeaponName = M_MainGunNameOverride;
	}
	if (bIsMainGun && IsValid(M_MainGunLaunchSoundOverride))
	{
		ProjectileWeaponParameters.WeaponVFX.LaunchSound = M_MainGunLaunchSoundOverride;
	}
	UWeaponStateProjectile* Projectile = NewObject<UWeaponStateProjectile>(this);
	Projectile->InitProjectileWeapon(
		ProjectileWeaponParameters.OwningPlayer,
		WeaponIndex,
		ProjectileWeaponParameters.GetWeaponNameEnum(),
		ProjectileWeaponParameters.WeaponBurstMode,
		ProjectileWeaponParameters.WeaponOwner,
		ProjectileWeaponParameters.MeshComponent,
		ProjectileWeaponParameters.FireSocketName,
		World,
		ProjectileWeaponParameters.ProjectileSystem,
		ProjectileWeaponParameters.WeaponVFX,
		ProjectileWeaponParameters.WeaponShellCase,
		ProjectileWeaponParameters.BurstCooldown,
		ProjectileWeaponParameters.SingleBurstAmountMaxBurstAmount,
		ProjectileWeaponParameters.MinBurstAmount,
		ProjectileWeaponParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(Projectile);
	UpdateTurretRangeBasedOnWeapons();
	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(Projectile, M_ProjectileManager.Get());
	}
	if (bIsMainGun)
	{
		M_MainGunIndex = WeaponIndex;
		SetupChargedGun(ProjectileWeaponParameters);
	}
}

void ACPPTurretsMaster::SetupChargedGun(const FInitWeaponStateProjectile& MainGunParameters)
{
	// The main gun was added last, so popping it frees its weapon index for the coil gun.
	if (M_ChargedWeaponName.IsNone() || IsValid(M_StowedWeapon) || M_MainGunIndex != M_TWeapons.Num() - 1)
	{
		return;
	}
	FInitWeaponStateRailgun Parameters;
	Parameters.ProjectileWeaponParameters = MainGunParameters;
	Parameters.ProjectileWeaponParameters.WeaponName = M_ChargedWeaponName;
	Parameters.ChargeUpTime = M_ChargeUpSeconds;
	// Both guns use the same weapon index, so animation and ammo reporting do not notice which one is up.
	UWeaponState* const MainGun = M_TWeapons.Pop();
	SetupRailgunWeapon(Parameters);
	if (M_TWeapons.Num() <= M_MainGunIndex)
	{
		M_TWeapons.Add(MainGun);
		return;
	}
	if (not bM_ChargedGunIsMainGun)
	{
		M_StowedWeapon = M_TWeapons.Pop();
		M_TWeapons.Add(MainGun);
	}
	UpdateTurretRangeBasedOnWeapons();
}

float ACPPTurretsMaster::GetChargedShotRange() const
{
	const UWeaponState* const Charged = bM_ChargedShotUp && M_TWeapons.IsValidIndex(M_MainGunIndex)
		                                    ? M_TWeapons[M_MainGunIndex]
		                                    : M_StowedWeapon.Get();
	return IsValid(Charged) ? Charged->GetRawWeaponData().Range : 0.f;
}

void ACPPTurretsMaster::SwapStowedWeapon()
{
	UWeaponState* const Stowed = M_StowedWeapon;
	M_StowedWeapon = M_TWeapons[M_MainGunIndex];
	M_TWeapons[M_MainGunIndex] = Stowed;
}

void ACPPTurretsMaster::OnWeaponChargeUpCancelled(const int32 WeaponIndex)
{
	if (not M_ChargedWeaponName.IsNone())
	{
		UE_LOG(LogRTSChargedTurret, Log, TEXT("RTS_CHARGE %s lost its charge on weapon %d"), *GetName(), WeaponIndex);
	}
}

UWeaponState* ACPPTurretsMaster::GetMainGun() const
{
	UWeaponState* MainGun = nullptr;
	for (UWeaponState* const Weapon : M_TWeapons)
	{
		if (IsValid(Weapon) && (MainGun == nullptr
			|| Weapon->GetRawWeaponData().WeaponCalibre > MainGun->GetRawWeaponData().WeaponCalibre))
		{
			MainGun = Weapon;
		}
	}
	return MainGun;
}

void ACPPTurretsMaster::FireChargedShot(const FVector& TargetLocation)
{
	if (not GetHasChargedShot() || bM_ChargedShotUp || not M_TWeapons.IsValidIndex(M_MainGunIndex) || not GetWorld())
	{
		return;
	}
	StopAllWeaponsFire(false);
	SwapStowedWeapon();
	bM_ChargedShotUp = true;
	bM_ChargedShotStarted = false;
	// Time to turn onto the target; a shot that never starts hands the main gun back.
	M_ChargedShotSecondsLeft = 8.f;
	M_TWeapons[M_MainGunIndex]->ForceInstantReload();
	if (M_ProjectileManager.IsValid())
	{
		if (UWeaponStateProjectile* const Charged = Cast<UWeaponStateProjectile>(M_TWeapons[M_MainGunIndex]))
		{
			FRTSWeaponHelpers::SetupProjectileManagerForWeapon(Charged, M_ProjectileManager.Get());
		}
	}
	SetEngageGroundLocation(TargetLocation);
	GetWorld()->GetTimerManager().SetTimer(M_ChargedShotTimer, this, &ACPPTurretsMaster::UpdateChargedShot, 0.1f, true);
}

void ACPPTurretsMaster::UpdateChargedShot()
{
	M_ChargedShotSecondsLeft -= 0.1f;
	const UWeaponState* const Charged =
		M_TWeapons.IsValidIndex(M_MainGunIndex) ? M_TWeapons[M_MainGunIndex] : nullptr;
	if (IsValid(Charged) && not bM_ChargedShotStarted
		&& (Charged->GetIsReloading()
			|| Charged->GetCurrentMagCapacity() < Charged->GetRawWeaponData().MagCapacity))
	{
		// The coils are charging; keep the gun up until the round has left.
		bM_ChargedShotStarted = true;
		M_ChargedShotSecondsLeft = M_ChargeUpSeconds + 0.3f;
	}
	if (M_ChargedShotSecondsLeft > 0.f)
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(M_ChargedShotTimer);
	bM_ChargedShotUp = false;
	StopAllWeaponsFire(false);
	SwapStowedWeapon();
	SetAutoEngageTargets(false);
}

void ACPPTurretsMaster::SetupRailwayCannonWeapon(FInitWeaponStateRailwayCannon RailwayCannonParameters)
{
	SetOwningPlayer(RailwayCannonParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("World is null for railway cannon turret: " + GetName());
		return;
	}

	const int32 WeaponIndex = M_TWeapons.Num();
	UWeaponStateRailwayCannon* RailwayCannon = NewObject<UWeaponStateRailwayCannon>(this);
	if (not IsValid(RailwayCannon))
	{
		RTSFunctionLibrary::ReportError("Failed to create railway cannon weapon state for turret: " + GetName());
		return;
	}

	RailwayCannon->InitRailwayCannonWeapon(WeaponIndex, World, RailwayCannonParameters);
	M_TWeapons.Add(RailwayCannon);
	UpdateTurretRangeBasedOnWeapons();
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RailwayCannon, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupRailgunWeapon(FInitWeaponStateRailgun RailgunWeaponParameters)
{
	SetOwningPlayer(RailgunWeaponParameters.ProjectileWeaponParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}

	URailgunWeaponState* RailgunWeapon = NewObject<URailgunWeaponState>(this);
	RailgunWeapon->InitRailgunWeapon(
		WeaponIndex,
		World,
		RailgunWeaponParameters);
	M_TWeapons.Add(RailgunWeapon);
	UpdateTurretRangeBasedOnWeapons();
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RailgunWeapon, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupRocketProjectileWeapon(FInitWeaponStateRocketProjectile RocketProjectileParameters)
{
	SetOwningPlayer(RocketProjectileParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}
	UWeaponStateRocketProjectile* RocketProjectile = NewObject<UWeaponStateRocketProjectile>(this);
	RocketProjectile->InitRocketProjectileWeapon(
		RocketProjectileParameters.OwningPlayer,
		WeaponIndex,
		RocketProjectileParameters.GetWeaponNameEnum(),
		RocketProjectileParameters.WeaponBurstMode,
		RocketProjectileParameters.WeaponOwner,
		RocketProjectileParameters.MeshComponent,
		RocketProjectileParameters.FireSocketName,
		World,
		RocketProjectileParameters.ProjectileSystem,
		RocketProjectileParameters.WeaponVFX,
		RocketProjectileParameters.WeaponShellCase,
		RocketProjectileParameters.RocketSettings,
		RocketProjectileParameters.BurstCooldown,
		RocketProjectileParameters.SingleBurstAmountMaxBurstAmount,
		RocketProjectileParameters.MinBurstAmount,
		RocketProjectileParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(RocketProjectile);
	UpdateTurretRangeBasedOnWeapons();
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RocketProjectile, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupHomingMissileWeapon(FInitWeaponStateHomingMissile HomingMissileParameters)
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
	UpdateTurretRangeBasedOnWeapons();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(HomingMissile, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupRailRocketWeapon(FInitWeaponStateRailRocket RailRocketParameters)
{
	SetOwningPlayer(RailRocketParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for rail rocket weapon: " + GetName());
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
		World,
		RailRocketParameters.ProjectileSystem,
		RailRocketParameters.WeaponVFX,
		RailRocketParameters.WeaponShellCase,
		RailRocketParameters.RailRocketSettings,
		RailRocketParameters.BurstCooldown,
		RailRocketParameters.SingleBurstAmountMaxBurstAmount,
		RailRocketParameters.MinBurstAmount,
		RailRocketParameters.CreateShellCasingOnEveryRandomBurst);
	M_TWeapons.Add(RailRocket);
	UpdateTurretRangeBasedOnWeapons();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(RailRocket, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupVerticalRocketProjectileWeapon(
	FInitWeaponStateVerticalRocketProjectile VerticalRocketProjectileParameters)
{
	SetOwningPlayer(VerticalRocketProjectileParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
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
	UpdateTurretRangeBasedOnWeapons();
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(VerticalRocketProjectile, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupMultiProjectileWeapon(FInitWeaponStateMultiProjectile MultiProjectileState)
{
	SetOwningPlayer(MultiProjectileState.OwningPlayer);
	if (not M_MultiProjectileFireSockets.IsEmpty())
	{
		MultiProjectileState.FireSocketNames = M_MultiProjectileFireSockets;
	}
	const EWeaponName WeaponName = MultiProjectileState.GetWeaponNameEnum();
	if (WeaponName == EWeaponName::Flakvierling38_20MM || WeaponName == EWeaponName::Flakvierling38_20MM_Emplaced)
	{
		UWorld* StreamWorld = GetWorld();
		if (not StreamWorld || not IsValid(MultiProjectileState.MeshComponent))
		{
			RTSFunctionLibrary::ReportError("Missing world or mesh for Flakvierling on " + GetName());
			return;
		}
		UWeaponStateBulletStream* Stream = NewObject<UWeaponStateBulletStream>(this);
		Stream->InitFlakvierling(MultiProjectileState, M_TWeapons.Num(), *StreamWorld);
		M_TWeapons.Add(Stream);
		UpdateTurretRangeBasedOnWeapons();
		return;
	}
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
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
	UpdateTurretRangeBasedOnWeapons();

	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(MultiProjectile, M_ProjectileManager.Get());
	}
}

void ACPPTurretsMaster::SetupArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
	SetOwningPlayer(ArchProjParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}
	UWeaponStateArchProjectile* ArchProjectile = NewObject<UWeaponStateArchProjectile>(this);
	if (ArchProjectile)
	{
		ArchProjectile->InitArchProjectileWeapon(
			ArchProjParameters.OwningPlayer,
			WeaponIndex,
			ArchProjParameters.GetWeaponNameEnum(),
			ArchProjParameters.WeaponBurstMode,
			ArchProjParameters.WeaponOwner,
			ArchProjParameters.MeshComponent,
			ArchProjParameters.FireSocketName,
			World,
			ArchProjParameters.ProjectileSystem,
			ArchProjParameters.WeaponVFX,
			ArchProjParameters.WeaponShellCase,
			ArchProjParameters.BurstCooldown,
			ArchProjParameters.SingleBurstAmountMaxBurstAmount,
			ArchProjParameters.MinBurstAmount,
			ArchProjParameters.CreateShellCasingOnEveryRandomBurst,
			ArchProjParameters.ArchSettings);
	}
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(ArchProjectile, M_ProjectileManager.Get());
	}
	M_TWeapons.Add(ArchProjectile);
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::SetupPooledArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
	SetupArchProjectileWeapon(ArchProjParameters);
}

void ACPPTurretsMaster::SetupSplitterArchProjectileWeapon(
	FInitWeaponStateSplitterArchProjectile SplitterArchProjParameters)
{
	SetOwningPlayer(SplitterArchProjParameters.OwningPlayer);
	const int32 WeaponIndex = M_TWeapons.Num();
	UWorld* SpawnWorld = GetWorld();
	if (not SpawnWorld)
	{
		RTSFunctionLibrary::ReportError("World is null for turret: " + GetName());
		return;
	}

	UWeaponStateSplitterArchProjectile* SplitterProjectile = NewObject<UWeaponStateSplitterArchProjectile>(this);
	if (not SplitterProjectile)
	{
		RTSFunctionLibrary::ReportError("Failed to create splitter arch projectile state for turret: " + GetName());
		return;
	}

	SplitterProjectile->InitSplitterArchProjectileWeapon(
		SplitterArchProjParameters.OwningPlayer,
		WeaponIndex,
		SplitterArchProjParameters.GetWeaponNameEnum(),
		SplitterArchProjParameters.WeaponBurstMode,
		SplitterArchProjParameters.WeaponOwner,
		SplitterArchProjParameters.MeshComponent,
		SplitterArchProjParameters.FireSocketName,
		SpawnWorld,
		SplitterArchProjParameters.ProjectileSystem,
		SplitterArchProjParameters.WeaponVFX,
		SplitterArchProjParameters.WeaponShellCase,
		SplitterArchProjParameters.BurstCooldown,
		SplitterArchProjParameters.SingleBurstAmountMaxBurstAmount,
		SplitterArchProjParameters.MinBurstAmount,
		SplitterArchProjParameters.CreateShellCasingOnEveryRandomBurst,
		SplitterArchProjParameters.SplitterSettings);

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(SplitterProjectile, M_ProjectileManager.Get());
	}

	M_TWeapons.Add(SplitterProjectile);
	UpdateTurretRangeBasedOnWeapons();
}

void ACPPTurretsMaster::GetClosestTarget()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(GetClosestTarget);
	if (bM_IsPendingTargetSearch || not GetIsValidGameUnitManger())
	{
		return;
	}

	TWeakObjectPtr<ACPPTurretsMaster> WeakThis(this);

	const FVector SearchLocation = GetActorLocation();
	const float SearchRadius = M_WeaponRangeData.M_WeaponSearchRadius;
	// The closest few can all lie outside a fixed traverse arc; ask for more so one inside it is found.
	constexpr int32 ClosestTargetsToRequest = 3;
	constexpr int32 ClosestTargetsToRequestWithFixedArc = 8;
	const int32 NumTargets = GetHasFixedTraverseArc() ? ClosestTargetsToRequestWithFixedArc : ClosestTargetsToRequest;
	bM_IsPendingTargetSearch = true;

	// Request targets from the game unit manager
	M_GameUnitManager->RequestClosestTargets(
		SearchLocation,
		SearchRadius,
		NumTargets,
		GetOwningPlayer(),
		TargetPreference,
		[WeakThis](const TArray<AActor*>& Targets)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnTargetsFound(Targets);
			}
		},
		GetMinimumTargetRange());
}

void ACPPTurretsMaster::OnTargetsFound(const TArray<AActor*>& Targets)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	bM_IsPendingTargetSearch = false;
	if (bM_IgnorePendingTargetSearch)
	{
		// Asked for before the attack order that the turret now follows.
		bM_IgnorePendingTargetSearch = false;
		UE_LOG(LogRTSTurretTargetSearch, Verbose, TEXT("Late target search of %s ignored for its order; found=%d first=%s."),
		       *GetName(), Targets.Num(), Targets.IsEmpty() ? TEXT("none") : *GetNameSafe(Targets[0]));
		return;
	}
	for (AActor* Target : Targets)
	{
		if (not RTSFunctionLibrary::RTSIsVisibleTarget(Target, GetOwningPlayer()))
		{
			continue;
		}
		const AActor* const Carrier = Target->GetAttachParentActor();
		if (Carrier != nullptr && Carrier == GetAttachParentActor())
		{
			// Clings to the hull that carries this turret: out of its reach, for others to shoot off.
			continue;
		}
		if (not GetCanEngageTargetActor(Target))
		{
			continue;
		}
		if (GetIsOutsideEngagementArea(Target->GetActorLocation())
			|| GetIsTargetBelowMinimumRange(Target->GetActorLocation()))
		{
			continue;
		}
		if (not GetCanTraverseToLocation(Target->GetActorLocation()))
		{
			continue;
		}

		// Preserves turret state changes; stores target in struct internally.
		SetTarget(Target);
		return;
	}
}

void ACPPTurretsMaster::SetupCallbackToProjectileManager()
{
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState)
	{
		return;
	}
	TWeakObjectPtr<ACPPTurretsMaster> WeakThis(this);
	auto Callback = [WeakThis](const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager)-> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnProjectileManagerLoaded(ProjectileManager);
	};
	GameState->RegisterCallbackForSmallArmsProjectileMgr(Callback, this);
}

void ACPPTurretsMaster::OnProjectileManagerLoaded(const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager)
{
	if (not IsValid(ProjectileManager))
	{
		RTSFunctionLibrary::ReportError("OnProjectileManagerLoaded: ProjectileManager is not valid"
			"\n For Turret: " + GetName());
		return;
	}
	M_ProjectileManager = ProjectileManager;
	for (const auto EachMountedWeapon : M_TWeapons)
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(EachMountedWeapon, ProjectileManager);
	}
}

void ACPPTurretsMaster::UpdateIdleAnimationRotation()
{
	// Only update if idle animation mode is enabled.
	if (IdleAnimationState.M_IdleTurretRotationType != EIdleRotation::Idle_Animate)
	{
		return;
	}

	IdleAnimationState.bM_IsRecentringToFront = false;
	const float IdleYawTarget = GetIdleAnimationYawTarget();
	// Create a new target rotation with only yaw changed (no pitch or roll).
	SteeringState.M_TargetRotator = FRotator(0.f, IdleYawTarget, 0.f);

	// Mark that we have not yet rotated to the new target rotation.
	bM_IsFullyRotatedToTarget = false;

	// Restart the timer with a new delay: 5 ± random value between -3 and 3 seconds.
	const float TimerDelay = 5.f + FMath::RandRange(-3.f, 3.f);
	if (UWorld* World = GetWorld())
	{
		// Clear and restart the timer.
		World->GetTimerManager().ClearTimer(IdleAnimationState.IdleAnimationTimerHandle);
		World->GetTimerManager().SetTimer(
			IdleAnimationState.IdleAnimationTimerHandle,
			this,
			&ACPPTurretsMaster::UpdateIdleAnimationRotation,
			TimerDelay,
			false);
	}
}

void ACPPTurretsMaster::StartIdleAnimationTimer()
{
	if (IdleAnimationState.M_IdleTurretRotationType == EIdleRotation::Idle_Animate && GetWorld())
	{
		// Only start the timer if it is not already running.
		if (!GetWorld()->GetTimerManager().IsTimerActive(IdleAnimationState.IdleAnimationTimerHandle))
		{
			constexpr float BaseTime = DeveloperSettings::GamePlay::Turret::RotateAnimationInterval;
			constexpr float FluxTime = DeveloperSettings::GamePlay::Turret::RotateAnimationFlux;
			const float TimerDelay = BaseTime + FMath::RandRange(-FluxTime, FluxTime);
			GetWorld()->GetTimerManager().SetTimer(
				IdleAnimationState.IdleAnimationTimerHandle,
				this,
				&ACPPTurretsMaster::UpdateIdleAnimationRotation,
				TimerDelay,
				false);
		}
	}
}

void ACPPTurretsMaster::StopIdleAnimationTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IdleAnimationState.IdleAnimationTimerHandle);
	}
}

void ACPPTurretsMaster::OnTurretIdle()
{
	bM_IsFullyRotatedToTarget = false;
	IdleSelectState.bIsIdle = true;

	switch (IdleAnimationState.M_IdleTurretRotationType)
	{
	case Idle_KeepLast:
		break;

	case Idle_Base:
		// key: set once, in local space
		SetIdleBaseLocalTarget();
		return;

	case Idle_Animate:
		if (IdleSelectState.bIsSelected)
		{
			// Selected while we normally animate → turn back to the front.
			SetIdleFrontTarget();
		}
		else
		{
			// Not selected; animate idle turret.
			StartIdleAnimationTimer();
		}
		break;
	}
}

void ACPPTurretsMaster::OnTurretActive()
{
	if (IdleAnimationState.M_IdleTurretRotationType == EIdleRotation::Idle_Animate)
	{
		StopIdleAnimationTimer();
	}
	IdleSelectState.bIsIdle = false;
	// back to world-space steering for targets
	IdleAnimationState.bM_UseLocalYawTarget = false;
	IdleAnimationState.bM_IsRecentringToFront = false;
}

void ACPPTurretsMaster::OnTurretSelected()
{
	IdleSelectState.bIsSelected = true;
	if (not IdleSelectState.bIsIdle)
	{
		// Turret is not idle but active.
		return;
	}
	if (IdleAnimationState.M_IdleTurretRotationType == EIdleRotation::Idle_Animate)
	{
		StopIdleAnimationTimer();
		SetIdleFrontTarget(); // turn back to the front smoothly
	}
	else if (IdleAnimationState.M_IdleTurretRotationType == EIdleRotation::Idle_Base)
	{
		SetIdleBaseLocalTarget();
	}
}

void ACPPTurretsMaster::OnTurretDeselected()
{
	IdleSelectState.bIsSelected = false;
	if (not IdleSelectState.bIsIdle)
	{
		return;
	}
	if (IdleAnimationState.M_IdleTurretRotationType == EIdleRotation::Idle_Animate)
	{
		// resume animation; go back to world drive for animate
		IdleAnimationState.bM_UseLocalYawTarget = false;
		IdleAnimationState.bM_IsRecentringToFront = false;
		bM_IsFullyRotatedToTarget = false;
		StartIdleAnimationTimer();
	}
}

void ACPPTurretsMaster::InitSelectionDelegatesOfOwner(AActor* OwnerOfTurret)
{
	if (not IsValid(OwnerOfTurret))
	{
		return;
	}
	USelectionComponent* SelectionComponent = OwnerOfTurret->FindComponentByClass<USelectionComponent>();
	if (IsValid(SelectionComponent))
	{
		TWeakObjectPtr<ACPPTurretsMaster> WeakThis(this);
		SelectionComponent->OnUnitSelected.AddLambda(
			[WeakThis]()-> void
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OnTurretSelected();
				}
			});
		SelectionComponent->OnUnitDeselected.AddLambda(
			[WeakThis]()-> void
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OnTurretDeselected();
				}
			});
	}
}

void ACPPTurretsMaster::AutoEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// 1) Early out if no valid target.
	if (not TargetingData.GetIsTargetValid())
	{
		StopAllWeaponsFire(true);
		ResetTarget();
		GetClosestTarget();
		return;
	}

	// 2) Distance gate to this turret's supported range interval.
	const FVector TgtLoc = TargetingData.GetActiveTargetLocation();
	bM_IsInRange = GetIsTargetWithinWeaponRange(TgtLoc);
	// A target that left a fixed traverse arc is dropped like one that left the range.
	if (not bM_IsInRange || not GetCanTraverseToLocation(TgtLoc))
	{
		StopAllWeaponsFire(true);
		ResetTarget();
		GetClosestTarget();
		return;
	}

	// 3) Cheap aim selection tick before using location (may rotate aim point).
	TargetingData.TickAimSelection();

	// 4) Rotate and, if aligned, fire.
	RotateTurretToActor(nullptr /*unused now*/);
	if (bM_IsRotatedToEngage)
	{
		if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Ready to engage", FColor::Green);
		}
		FireAllWeapons();
	}
}

void ACPPTurretsMaster::SpecificEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Target invalid => switch to auto engage and notify owner if needed.
	if (not TargetingData.GetIsTargetValid() || not TurretOwner)
	{
		SpecificEngage_OnTargetInvalid();
		return;
	}

	// Distance check
	const FVector TgtLoc = TargetingData.GetActiveTargetLocation();
	if (GetIsTargetBelowMinimumRange(TgtLoc))
	{
		SearchForNewTargetBelowMinimumRange();
		return;
	}
	bM_IsInRange = GetIsTargetWithinWeaponRange(TgtLoc);
	if (TraverseArc.bLimitTraverseArc && not GetCanTraverseToLocation(TgtLoc))
	{
		// Reported like a target out of range: the tank starts driving at it, which turns the hull until the gun bears.
		bM_IsInRange = false;
	}

	// Still rotate even if not in range; owner reacts to range state.
	RotateTurretToActor(nullptr /*unused*/);

	if (bM_IsInRange)
	{
		if (GetShouldReportRangeToOwner())
		{
			TurretOwner.GetInterface()->OnTurretInRange(this);
		}
		if (bM_IsRotatedToEngage)
		{
			if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString("Ready to engage", FColor::Green);
			}
			FireAllWeapons();
		}
	}
	else if (GetShouldReportRangeToOwner())
	{
		TurretOwner.GetInterface()->OnTurretOutOfRange(TgtLoc, this);
	}
}

#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster_SpecificEngage_OnTargetInvalid.inl"
float ACPPTurretsMaster::GetMinimumTargetRange() const
{
	return 0.0f;
}

bool ACPPTurretsMaster::GetIsTargetBelowMinimumRange(const FVector& TargetLocation) const
{
	const float MinimumTargetRange = FMath::Max(GetMinimumTargetRange(), 0.0f);
	if (MinimumTargetRange <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	return FVector::DistSquared(TargetLocation, GetActorLocation()) < FMath::Square(MinimumTargetRange);
}

bool ACPPTurretsMaster::GetIsTargetWithinWeaponRange(const FVector& TargetLocation) const
{
	if (GetIsOutsideEngagementArea(TargetLocation) || GetIsTargetBelowMinimumRange(TargetLocation))
	{
		return false;
	}

	return FVector::DistSquared(TargetLocation, GetActorLocation())
		<= M_WeaponRangeData.GetMaxRangeSquaredForTarget(TargetingData.GetIsAircraftTarget());
}

float ACPPTurretsMaster::GetMaxWeaponRangeForCurrentTarget() const
{
	return GetMaxWeaponRange() * FWeaponRangeData::GetRangeMltForTarget(TargetingData.GetIsAircraftTarget());
}

void ACPPTurretsMaster::KeepAutoEngagingInsteadOfOrder()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Restarting an auto-engage that already runs would cut off the shot at its current target.
	if (M_WeaponAIState == EWeaponAIState::AutoEngage)
	{
		return;
	}
	SetAutoEngageTargets(false);
}

FRotator ACPPTurretsMaster::GetBaseRotation() const
{
	switch (IdleAnimationState.M_IdleTurretRotationType)
	{
	case EIdleRotation::Idle_Base:
		if (TurretOwner.GetObject())
		{
			// Keep behavior as before; not used for Idle_Base driving anymore.
			return TurretOwner.GetInterface()->GetOwnerRotation();
		}
		return FRotator(0, 0, 0);

	case EIdleRotation::Idle_KeepLast:
		return SteeringState.M_TargetRotator;

	case Idle_Animate:
		if (TurretOwner.GetObject())
		{
			return TurretOwner.GetInterface()->GetOwnerRotation();
		}
		return FRotator(0, 0, 0);
	}
	return FRotator(0, 0, 0);
}

void ACPPTurretsMaster::ResetTarget()
{
	bM_IsRotatedToEngage = false;
	bM_IsFullyRotatedToTarget = false;
	TargetingData.ResetTarget();
	SteeringState.M_LastTargetPosition = FVector::ZeroVector;
	OnTurretIdle();
}

void ACPPTurretsMaster::SetTarget(AActor* NewTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// A pending target search may return after its operator left or ducked.
	if (not NewTarget || GetIsEngagementBlockedByOwner())
	{
		return;
	}

	OnTurretActive();

	// Store on struct (loads offsets / sets active location).
	TargetingData.SetTargetActor(NewTarget);

	// Compute initial desired yaw from current turret transform to active location.
	const FTransform CurrentTransform = GetTurretTransform();
	SteeringState.M_TargetRotator = GetTargetRotation(TargetingData.GetActiveTargetLocation(),
	                                                  CurrentTransform.GetLocation());
	bM_IsRotatedToEngage = false;
	bM_IsFullyRotatedToTarget = false;

	if constexpr (DeveloperSettings::Debugging::GAsyncTargetFinding_Compile_DebugSymbols)
	{
		FString TargetType = "None";

		if (ATankMaster* Tank = Cast<ATankMaster>(NewTarget))
		{
			TargetType = "Tank";
		}
		else if (AHpPawnMaster* TestHpPawn = Cast<AHpPawnMaster>(NewTarget))
		{
			TargetType = Global_GetTargetPreferenceAsString(TestHpPawn->GetTargetPreference());
		}

		const bool bIsHumanTurret = FRTSPlayers::IsHumanPlayer(GetOwningPlayer());
		const FColor DebugColor = bIsHumanTurret ? FColor::Green : FColor::Red;
		const FString DebugString = RTSPlayerOneUI::TargetLabel(GetOwningPlayer(), bIsHumanTurret);
		const FVector DebugLocation = NewTarget->GetActorLocation() + FVector(0, 0, 300);

		DrawDebugString(GetWorld(), DebugLocation, TargetType + DebugString, nullptr, DebugColor, 2.0f, false);
	}
}

void ACPPTurretsMaster::RotateTurretToActor(const AActor* const /*Target*/)
{
	// TRACE_CPUPROFILER_EVENT_SCOPE(RotateTurretToActiveTarget);
	const FTransform CurrentTransform = GetTurretTransform();
	const FVector TargetLocation = GetAimLocationForActiveTarget(CurrentTransform.GetLocation());

	bIsTargetRotatorUpdated = true;
	SteeringState.M_LastTargetPosition = TargetLocation;

	// Update pitch & fire direction using target LOCATION (not actor).
	const FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
		CurrentTransform.GetLocation(), TargetLocation);
	SteeringState.M_TargetDirection = LookAtRotation.Vector();
	UpdateTargetPitchCPP(FMath::Clamp(LookAtRotation.Pitch, M_MinTurretPitch, M_MaxTurretPitch));

	// Update desired yaw
	SteeringState.M_TargetRotator = GetTargetRotation(TargetLocation, CurrentTransform.GetLocation());

	// New target rotator obtained so rotate turret.
	bM_IsFullyRotatedToTarget = false;

	if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("new target rotator is set.");
	}
}

FVector ACPPTurretsMaster::GetAimLocationForActiveTarget(const FVector& TurretLocation)
{
	if (not TargetingData.GetIsAircraftTarget())
	{
		return TargetingData.GetActiveTargetLocation();
	}
	return TargetingData.GetAircraftLeadAimLocation(TurretLocation, GetAircraftLeadShot());
}

FAircraftLeadShot ACPPTurretsMaster::GetAircraftLeadShot() const
{
	using namespace DeveloperSettings::GameBalance::AntiAirLeadAim;
	FAircraftLeadShot LeadShot;
	const UWeaponState* LeadWeapon = M_AircraftLeadWeapon.Get();
	if (not IsValid(LeadWeapon))
	{
		LeadShot.LeadFraction = 0.f;
		return LeadShot;
	}
	constexpr float PerfectAccuracy = 100.f;
	const float AccuracyAlpha = FMath::Clamp(
		static_cast<float>(LeadWeapon->GetRawWeaponData().Accuracy) / PerfectAccuracy, 0.f, 1.f);
	LeadShot.LeadFraction = FMath::Lerp(MinLeadFraction, MaxLeadFraction, AccuracyAlpha);
	LeadShot.ProjectileSpeed = bM_IsAircraftLeadWeaponHitScan
		                           ? 0.f
		                           : LeadWeapon->GetProjectileSpeedAgainstAircraft();
	return LeadShot;
}

namespace TurretAircraftLeadPrivate
{
	enum class EAircraftLeadWeaponKind : uint8
	{
		None,
		HitScan,
		StraightProjectile
	};

	EAircraftLeadWeaponKind GetAircraftLeadWeaponKind(const UWeaponState* Weapon)
	{
		if (Weapon->IsA<UWeaponStateTrace>() || Weapon->IsA<UWeaponStateBulletStream>())
		{
			return EAircraftLeadWeaponKind::HitScan;
		}
		const auto* const Rocket = Cast<UWeaponStateRocketProjectile>(Weapon);
		if (IsValid(Rocket) && Rocket->GetAimsAheadOfAircraft())
		{
			return EAircraftLeadWeaponKind::StraightProjectile;
		}
		// Arcing, other rocket and railway shells fly their own paths; only shells that fly straight are led.
		const bool bIsStraightProjectile = Weapon->GetClass() == UWeaponStateProjectile::StaticClass()
			|| Weapon->IsA<UWeaponStateMultiProjectile>()
			|| Weapon->IsA<URailgunWeaponState>();
		return bIsStraightProjectile ? EAircraftLeadWeaponKind::StraightProjectile : EAircraftLeadWeaponKind::None;
	}
}

void ACPPTurretsMaster::UpdateAircraftLeadWeapon()
{
	using namespace TurretAircraftLeadPrivate;
	M_AircraftLeadWeapon = nullptr;
	bM_IsAircraftLeadWeaponHitScan = false;
	float FastestShellSpeed = 0.f;
	for (UWeaponState* const Weapon : M_TWeapons)
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		const EAircraftLeadWeaponKind LeadWeaponKind = GetAircraftLeadWeaponKind(Weapon);
		if (LeadWeaponKind == EAircraftLeadWeaponKind::StraightProjectile)
		{
			const float ShellSpeed = Weapon->GetRawWeaponData().ProjectileMovementSpeed;
			if (ShellSpeed > FastestShellSpeed)
			{
				FastestShellSpeed = ShellSpeed;
				M_AircraftLeadWeapon = Weapon;
				bM_IsAircraftLeadWeaponHitScan = false;
			}
			continue;
		}
		// A hit-scan weapon leads only while no projectile weapon has been found: the main gun sets the lead.
		if (LeadWeaponKind == EAircraftLeadWeaponKind::HitScan && not M_AircraftLeadWeapon.IsValid())
		{
			M_AircraftLeadWeapon = Weapon;
			bM_IsAircraftLeadWeaponHitScan = true;
		}
	}
}

void ACPPTurretsMaster::RotateTurret(const float DeltaTime)
{
	// While in Idle_Base we rotate the mesh in local (tank) space towards a fixed local target.
	if (IdleAnimationState.bM_UseLocalYawTarget)
	{
		RotateTurret_LocalIdle(DeltaTime);
		return;
	}

	if (IdleAnimationState.bM_IsRecentringToFront)
	{
		// Re-read the front each tick: the hull may turn while the turret swings back.
		SteeringState.M_TargetRotator.Yaw = GetIdleFrontYaw();
	}

	// World-space steering (targets / Idle_Animate).
	RotateTurret_LocalYaw_Root(DeltaTime);
}

void ACPPTurretsMaster::RotateTurret_LocalIdle(const float DeltaTime)
{
	if (not GetIsValidSceneSkeletalMesh())
	{
		return;
	}

	const FRotator CurrentLocal = SceneSkeletalMesh->GetRelativeRotation();
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentLocal.Yaw, IdleAnimationState.M_TargetLocalYaw);

	if (FMath::IsNearlyZero(DeltaYaw, KINDA_SMALL_NUMBER))
	{
		bM_IsRotatedToEngage = true;
		bM_IsFullyRotatedToTarget = true;
		StopTurretRotation();
		return;
	}

	if (FMath::Abs(DeltaYaw) <= AllowedDegreesOffTarget)
	{
		bM_IsRotatedToEngage = true;
	}

	const float Step = FMath::Clamp(GetTurretRotationSpeed() * DeltaTime, 0.f, FMath::Abs(DeltaYaw));
	FRotator NewLocal = CurrentLocal;
	NewLocal.Yaw = NewLocal.Yaw + Step * FMath::Sign(DeltaYaw);
	SceneSkeletalMesh->SetRelativeRotation(NewLocal);
}

void ACPPTurretsMaster::RotateTurret_LocalYaw_Root(const float DeltaTime)
{
	USceneComponent* const TurretRootComponent = GetRootComponent();
	if (not IsValid(TurretRootComponent))
	{
		return;
	}

	const USceneComponent* const ParentAttachComponent = TurretRootComponent->GetAttachParent();

	// If we have no parent (not actually attached), fall back to world-space yaw on the root.
	// But we still only change yaw.
	if (not IsValid(ParentAttachComponent))
	{
		const FRotator CurrentWorldRotation = TurretRootComponent->GetComponentRotation();
		const float CurrentYaw = CurrentWorldRotation.Yaw;

		const float TargetWorldYaw = SteeringState.M_TargetRotator.Yaw;
		const float DeltaYawDegrees = FMath::FindDeltaAngleDegrees(CurrentYaw, TargetWorldYaw);
		const float AbsDeltaYawDegrees = FMath::Abs(DeltaYawDegrees);

		if (AbsDeltaYawDegrees <= AllowedDegreesOffTarget)
		{
			bM_IsRotatedToEngage = true;

			FRotator SnappedWorldRotation = CurrentWorldRotation;
			SnappedWorldRotation.Yaw = TargetWorldYaw;

			TurretRootComponent->SetWorldRotation(SnappedWorldRotation.GetNormalized());
			StopTurretRotation();
			return;
		}

		const float MaxStepThisFrame = GetTurretRotationSpeed() * DeltaTime; // deg/sec
		const float NewYaw = FMath::FixedTurn(CurrentYaw, TargetWorldYaw, MaxStepThisFrame);

		FRotator NewWorldRotation = CurrentWorldRotation;
		NewWorldRotation.Yaw = NewYaw;

		TurretRootComponent->SetWorldRotation(NewWorldRotation.GetNormalized());
		return;
	}

	// Convert world target rotation into the *parent attach component's local space*.
	const FQuat ParentWorldQuat = ParentAttachComponent->GetComponentQuat();
	const FQuat TargetWorldQuat = SteeringState.M_TargetRotator.Quaternion();
	const FQuat TargetLocalQuat = ParentWorldQuat.Inverse() * TargetWorldQuat;
	const float WantedLocalYaw = TargetLocalQuat.Rotator().Yaw;
	// The turret waits at the edge of its arc for a target it cannot face, and must not count as aimed there.
	const float TargetLocalYaw = GetReachableLocalYaw(WantedLocalYaw);
	const bool bCanFaceTarget = FMath::IsNearlyEqual(TargetLocalYaw, WantedLocalYaw);
	if (not bCanFaceTarget)
	{
		bM_IsRotatedToEngage = false;
	}

	const FRotator CurrentRelativeRotation = TurretRootComponent->GetRelativeRotation();
	const float CurrentLocalYaw = CurrentRelativeRotation.Yaw;

	const float DeltaYawDegrees = FMath::FindDeltaAngleDegrees(CurrentLocalYaw, TargetLocalYaw);
	const float AbsDeltaYawDegrees = FMath::Abs(DeltaYawDegrees);

	if (AbsDeltaYawDegrees <= AllowedDegreesOffTarget)
	{
		bM_IsRotatedToEngage = bCanFaceTarget;

		FRotator SnappedRelativeRotation = CurrentRelativeRotation;
		SnappedRelativeRotation.Yaw = TargetLocalYaw;

		TurretRootComponent->SetRelativeRotation(SnappedRelativeRotation.GetNormalized());
		StopTurretRotation();
		return;
	}

		const float MaxStepThisFrame = GetTurretRotationSpeed() * DeltaTime; // deg/sec
	const float NewYaw = GetNextLocalYaw(CurrentLocalYaw, TargetLocalYaw, MaxStepThisFrame);

	FRotator NewRelativeRotation = CurrentRelativeRotation;
	NewRelativeRotation.Yaw = NewYaw;

	TurretRootComponent->SetRelativeRotation(NewRelativeRotation.GetNormalized());
}

void ACPPTurretsMaster::StopTurretRotation()
{
	bM_IsFullyRotatedToTarget = true;
	if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished rotation!!!", FColor::Red);
	}
}

void ACPPTurretsMaster::SetIdleBaseLocalTarget()
{
	if (not GetIsValidSceneSkeletalMesh())
	{
		return;
	}
	IdleAnimationState.M_TargetLocalYaw = IdleAnimationState.M_BaseLocalYaw; // one fixed target (local)
	IdleAnimationState.bM_UseLocalYawTarget = true;

	bM_IsRotatedToEngage = false;
	bM_IsFullyRotatedToTarget = false;
}

void ACPPTurretsMaster::SetIdleFrontTarget()
{
	// Steers through the same path as the idle animation, so the turret turns back from wherever it swung to.
	IdleAnimationState.bM_UseLocalYawTarget = false;
	IdleAnimationState.bM_IsRecentringToFront = true;
	SteeringState.M_TargetRotator = FRotator(0.f, GetIdleFrontYaw(), 0.f);

	bM_IsRotatedToEngage = false;
	bM_IsFullyRotatedToTarget = false;
}

bool ACPPTurretsMaster::GetIsValidSceneSkeletalMesh() const
{
	if (not IsValid(SceneSkeletalMesh))
	{
		return false;
	}
	return true;
}

void ACPPTurretsMaster::StopAllWeaponsFire(const bool InvalidateTarget)
{
	bM_IsRotatedToEngage = false;

	if (InvalidateTarget)
	{
		TargetingData.ResetTarget();
	}

	for (const auto EachWeapon : M_TWeapons)
	{
		if (EachWeapon)
		{
			EachWeapon->StopFire(false, true);
		}
	}
}

void ACPPTurretsMaster::DisableAllWeapons()
{
	for (const auto EachWeapon : M_TWeapons)
	{
		if (not EachWeapon)
		{
			continue;
		}
		EachWeapon->DisableWeapon();
	}
}

void ACPPTurretsMaster::SetIsHoldingFire(const bool bIsHoldingFire)
{
	if (bM_IsHoldingFire == bIsHoldingFire)
	{
		return;
	}
	bM_IsHoldingFire = bIsHoldingFire;
	// The clients of a networked match never fire by themselves, so they have nothing to stop.
	if (bIsHoldingFire && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		StopAllWeaponsFire(false);
	}
}

void ACPPTurretsMaster::FireAllWeapons()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (bM_IsHoldingFire || not GetIsElevatedToFire())
	{
		return;
	}
	// Both callers rotate the turret first, which stored the lead aim point of an aircraft target there.
	const FVector AimPoint = TargetingData.GetIsAircraftTarget()
		                         ? SteeringState.M_LastTargetPosition
		                         : TargetingData.GetActiveTargetLocation();
	if (GetIsOutsideEngagementArea(AimPoint))
	{
		StopAllWeaponsFire(false);
		return;
	}
	for (const auto EachWeapon : M_TWeapons)
	{
		if (EachWeapon)
		{
			EachWeapon->Fire(AimPoint);
		}
	}
}

void ACPPTurretsMaster::UpdateTurretRangeBasedOnWeapons()
{
	UpdateAircraftLeadWeapon();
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
				"Invalid weapon for turret: " + GetName() +
				" at function: ACPPTurretsMaster::UpdateTurretRangeBasedOnWeapons");
		}
	}
	M_WeaponRangeData.RecalculateRangeFromWeapons(M_TWeapons);
}
