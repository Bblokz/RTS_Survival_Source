// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadAnimationEnums/SquadAnimationEnums.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/Rendering/RTSRenderPerf.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateMultiHitLaser.h"
#include "RTS_Survival/Weapons/SniperWeapon/WeaponStateSniper.h"
#include "RTS_Survival/Weapons/WeaponAIState/WeaponAIState.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/MultiTraceWeapon/WeaponStateMultiTrace.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Weapons/InfantryWeapon/FieldKit/NightOpticsUnlockSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSInfantryTargetSearch, Log, All);

namespace InfantryWeaponFieldKitMesh
{
	// Material slot of the fake lamp beam in kit meshes (Zeiss night optics) and its brightness parameter.
	const FName LightBeamSlotName(TEXT("ZeissIRBeam"));
	const FName LightBeamIntensityParameter(TEXT("BeamIntensity"));
	constexpr float HiddenBeamIntensity = 0.f;
}
// Sets default values for this component's properties
AInfantryWeaponMaster::AInfantryWeaponMaster()
	: WeaponMesh(nullptr)
	  , M_WorldSpawnedIn(nullptr)
	  , M_OwningSquadUnit(nullptr)
	  , M_AimOffsetType(ESquadWeaponAimOffset::Rifle)
	  , M_SquadUnitAnimInstance(nullptr)
	  , M_OwningPlayer(-1)
	  , bM_IsPendingTarget(false)
	  , M_WeaponAIState(EWeaponAIState::None)
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryActorTick.bCanEverTick = false;
}
void AInfantryWeaponMaster::SetOwningPlayer(const int32 PlayerIndex)
{
	// Weapon setup passes the owner of its init struct, which Blueprints may leave at 0: the weapon then fights for
	// the player of the soldier that carries it.
	const AActor* WeaponHolder = IsValid(M_OwningSquadUnit) ? static_cast<const AActor*>(M_OwningSquadUnit) : this;
	M_OwningPlayer = FRTSWeaponHelpers::ResolveWeaponOwningPlayer(PlayerIndex, WeaponHolder);
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(this, M_OwningPlayer);
	}
	M_TargetingData.InitTargetStruct(M_OwningPlayer, GetWorld());
	ApplyFieldKitWeaponMesh();
	// The weapon state fires for the same player; an owner that still is no real player is not handed on.
	const bool bHasStateOfOtherPlayer = IsValid(WeaponState) && WeaponState->GetOwningPlayer() != M_OwningPlayer;
	if (bHasStateOfOtherPlayer && FRTSPlayers::IsValidPlayer(M_OwningPlayer))
	{
		WeaponState->ChangeOwningPlayer(M_OwningPlayer);
	}
}
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster_SetAutoEngageTargets.inl"
void AInfantryWeaponMaster::BeginPlay_SetupCallbackToProjectileManager()
{
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState)
	{
		return;
	}
	TWeakObjectPtr<AInfantryWeaponMaster> WeakThis(this);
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

void AInfantryWeaponMaster::BeginPlay_SetupGameUnitManager()
{
	if (UGameUnitManager* GUM = FRTS_Statics::GetGameUnitManager(this))
	{
		M_GameUnitManager = GUM;
	}
}

bool AInfantryWeaponMaster::GetIsValidGameUnitManager() const
{
	if (M_GameUnitManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("GameUnitManager not initialized for InfantryWeapon: " + GetName());
	return false;
}

bool AInfantryWeaponMaster::GetIsValidWeaponState() const
{
	if (IsValid(WeaponState))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"WeaponState",
		"GetIsValidWeaponState",
		this
	);

	return false;
}

void AInfantryWeaponMaster::AutoEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsSquadUnitOwnerValid())
	{
		RTSFunctionLibrary::ReportError("Owning squad unit not valid for weapon: " + GetName() +
			"\n at function: AInfantryWeaponMaster::AutoEngage");
		return;
	}

	if (GetIsTargetValidVisibleAndInRange() &&
		M_OwningSquadUnit->GetCanAutoTargetFromHeldCover(M_TargetingData.GetActiveTargetLocation()))
	{
		// Let aim selection possibly rotate to a new aim point before we read the location.
		{
			QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_AimSelection);
			M_TargetingData.TickAimSelection();
		}
		// Save TargetPitch for weapon.
		M_FireDirection = CalculateTargetDirection(GetActorLocation());

		// Target is allowed to be reset when the unit is walking and the angle is too large.
		bool bIsWithinAngleLimits = false;
		{
			QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_AngleLimits);
			bIsWithinAngleLimits = GetIsTargetWithinAngleLimitsAndSetAO(true);
		}
		if (bIsWithinAngleLimits)
		{
			QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_Fire);
			WeaponState->Fire(M_TargetingData.GetActiveTargetLocation());
			return;
		}
		QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_StopFire);
		WeaponState->StopFire(false, true);
		return;
	}

	{
		QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_ResetTarget);
		ResetTarget();
	}
	QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_RequestTargets);
	GetClosestTarget();
}


void AInfantryWeaponMaster::SetupSplitterArchProjectileWeapon(
	FInitWeaponStateSplitterArchProjectile SplitterArchProjParameters)
{
	SetOwningPlayer(SplitterArchProjParameters.OwningPlayer);
	const int32 WeaponIndex = 0;
	UWorld* SpawnWorld = GetWorld();
	if (not SpawnWorld)
	{
		RTSFunctionLibrary::ReportError("World is null for infantry weapon: " + GetName());
		return;
	}

	UWeaponStateSplitterArchProjectile* SplitterProjectile = NewObject<UWeaponStateSplitterArchProjectile>(this);
	if (not SplitterProjectile)
	{
		RTSFunctionLibrary::ReportError("Failed to create splitter arch projectile state for infantry weapon: " + GetName());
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
	WeaponState = SplitterProjectile;
}

void AInfantryWeaponMaster::SpecificEngage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsSquadUnitOwnerValid())
	{
		RTSFunctionLibrary::ReportError("Owning squad unit not valid for weapon: " + GetName() +
			"\n at function: AInfantryWeaponMaster::SpecificEngage");
		return;
	}

	// Valid & visible per struct (Ground always valid).
	if (M_TargetingData.GetIsTargetValid())
	{
		M_TargetingData.TickAimSelection();

		const FVector TargetLocation = M_TargetingData.GetActiveTargetLocation();
		const bool bInRange = (GetSquaredDistanceToTarget(M_OwningSquadUnit->GetActorLocation(), TargetLocation)
			<= M_WeaponRangeData.GetMaxRangeSquaredForTarget(M_TargetingData.GetIsAircraftTarget()));

		if (bInRange)
		{
			// Target is in range.
			Debug_Weapons("Specific Valid target in range");

			// Save TargetPitch for weapon.
			M_FireDirection = CalculateTargetDirection(GetActorLocation());

			// Notify owner in range, if the owner was moving closer that movement will be stopped.
			{
				QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_SpecificTargetInRange);
				M_OwningSquadUnit->OnSpecificTargetInRange();
			}

			// Do not allow the target to be reset when the unit is walking and the angle is too large.
			if (GetIsTargetWithinAngleLimitsAndSetAO(false))
			{
				QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_Fire);
				WeaponState->Fire(M_TargetingData.GetActiveTargetLocation());
				return;
			}

			QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_StopFire);
			WeaponState->StopFire(false, true);
			return;
		}

		// Target is out of range.
		Debug_Weapons("Specific target out of range");
		QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_SpecificTargetOutOfRange);
		M_OwningSquadUnit->OnSpecificTargetOutOfRange(TargetLocation);
		return;
	}

	ResetTarget();
	QUICK_SCOPE_CYCLE_COUNTER(STAT_InfantryWeapon_SpecificTargetLost);
	M_OwningSquadUnit->OnSpecificTargetDestroyedOrInvisible();
	SetAutoEngageTargets(false);
}

bool AInfantryWeaponMaster::IsSquadUnitAnimInstanceValid()
{
	if (IsValid(M_SquadUnitAnimInstance))
	{
		return true;
	}
	if (GetIsSquadUnitOwnerValid())
	{
		UAnimInstance* AnimInstance = M_OwningSquadUnit->GetMesh()->GetAnimInstance();
		if (IsValid(AnimInstance))
		{
			M_SquadUnitAnimInstance = Cast<USquadUnitAnimInstance>(AnimInstance);
			if (not IsValid(M_SquadUnitAnimInstance))
			{
				RTSFunctionLibrary::ReportFailedCastError("AnimInstance", "USquadUnitAnimInstance",
				                                          "AInfantryWeaponMaster::IsSquadUnitAnimInstanceValid");
			}
			return IsValid(M_SquadUnitAnimInstance);
		}
		RTSFunctionLibrary::ReportNullErrorComponent(this, "AnimInstance",
		                                             "AInfantryWeaponMaster::IsSquadUnitAnimInstanceValid");
		return false;
	}
	return false;
}

void AInfantryWeaponMaster::CheckIfMeshIsValid()
{
	if (IsValid(WeaponMesh))
	{
		return;
	}
	RTSFunctionLibrary::ReportError("The infantry weapon mesh is not valid, attempting to repair the reference");
	WeaponMesh = FindComponentByClass<UStaticMeshComponent>();
}

void AInfantryWeaponMaster::GetClosestTarget()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(GetClosestTarget);

	if (not GetIsSquadUnitOwnerValid() || not GetIsValidGameUnitManager())
	{
		return;
	}
	if (bM_IsPendingTarget)
	{
		return;
	}

	// Prefer the squad unit’s RTS owning player; also ensures the struct is seeded.
	if (IsValid(M_OwningSquadUnit) && IsValid(M_OwningSquadUnit->GetRTSComponent()))
	{
		SetOwningPlayer(M_OwningSquadUnit->GetRTSComponent()->GetOwningPlayer());
	}

	// Create a weak pointer to this actor
	TWeakObjectPtr<AInfantryWeaponMaster> WeakThis(this);

	const FVector SearchLocation = GetActorLocation();
	const float SearchRadius = M_WeaponRangeData.M_WeaponSearchRadius;
	const int32 NumTargets = 3;
	bM_IsPendingTarget = true;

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

bool AInfantryWeaponMaster::GetIsTargetValidVisibleAndInRange()
{
	if (not GetIsSquadUnitOwnerValid())
	{
		return false;
	}
	if (not M_TargetingData.GetIsTargetValid())
	{
		return false;
	}
	const FVector TargetLoc = M_TargetingData.GetActiveTargetLocation();
	const FVector MyLoc = M_OwningSquadUnit->GetActorLocation();
	return (GetSquaredDistanceToTarget(MyLoc, TargetLoc)
		<= M_WeaponRangeData.GetMaxRangeSquaredForTarget(M_TargetingData.GetIsAircraftTarget()));
}

void AInfantryWeaponMaster::OnTargetsFound(const TArray<AActor*>& Targets)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	bM_IsPendingTarget = false;
	if (bM_IgnorePendingTarget)
	{
		// Asked for before the attack order that the weapon now follows.
		bM_IgnorePendingTarget = false;
		UE_LOG(LogRTSInfantryTargetSearch, Verbose, TEXT("Late target search of %s of %s ignored for its order; found=%d first=%s."),
		       *GetName(), *GetNameSafe(M_OwningSquadUnit), Targets.Num(),
		       Targets.IsEmpty() ? TEXT("none") : *GetNameSafe(Targets[0]));
		return;
	}
	if (bM_IsWeaponFireLocked)
	{
		// A search that was under way when the fire was locked.
		return;
	}
	// Silent: an owner that went away has no cover to keep its targets in.
	const bool bHasOwner = IsValid(M_OwningSquadUnit);
	for (AActor* NewTarget : Targets)
	{
		const bool bIsInFiringArc = not bHasOwner || not IsValid(NewTarget) ||
			M_OwningSquadUnit->GetCanAutoTargetFromHeldCover(NewTarget->GetActorLocation());
		if (bIsInFiringArc && RTSFunctionLibrary::RTSIsVisibleTarget(NewTarget, M_OwningPlayer))
		{
			M_TargetingData.SetTargetActor(NewTarget);

			if constexpr (DeveloperSettings::Debugging::GAsyncTargetFinding_Compile_DebugSymbols)
			{
				FString TargetType = "None ";

				if (ATankMaster* Tank = Cast<ATankMaster>(NewTarget))
				{
					TargetType = "Tank";
				}
				else if (AHpPawnMaster* TestHpPawn = Cast<AHpPawnMaster>(NewTarget))
				{
					TargetType = Global_GetTargetPreferenceAsString(TestHpPawn->GetTargetPreference());
				}
				else if (ASquadUnit* SquadUnit = Cast<ASquadUnit>(NewTarget))
				{
					TargetType = "SquadUnit";
				}

				const bool bIsHumanWeapon = FRTSPlayers::IsHumanPlayer(M_OwningPlayer);
				const FColor DebugColor = bIsHumanWeapon ? FColor::Green : FColor::Red;
				const FString DebugString = RTSPlayerOneUI::TargetLabel(M_OwningPlayer, bIsHumanWeapon);
				const FVector DebugLocation = NewTarget->GetActorLocation() + FVector(0, 0, 300);

				DrawDebugString(GetWorld(), DebugLocation, TargetType + DebugString, nullptr, DebugColor, 2.0f, false);
			}
			return;
		}
	}
}

void AInfantryWeaponMaster::Debug_Weapons(const FString& DebugMessage) const
{
	if constexpr (DeveloperSettings::Debugging::GSquadUnit_Weapons_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(DebugMessage);
	}
}

void AInfantryWeaponMaster::OnProjectileManagerLoaded(
	const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager) const
{
	if (not IsValid(ProjectileManager))
	{
		RTSFunctionLibrary::ReportError("OnProjectileManagerLoaded: ProjectileManager is not valid"
			"\n For weapon: " + GetName());
	}
	FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, ProjectileManager);
}

void AInfantryWeaponMaster::SetEngageSpecificTarget(AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (bM_IsWeaponFireLocked)
	{
		return;
	}
	// If we’re already in specific mode and the same actor is targeted, ignore.
	if (M_WeaponAIState == EWeaponAIState::SpecificEngage && M_TargetingData.GetTargetActor() == Target)
	{
		return;
	}

	M_TargetingData.SetTargetActor(Target);
	bM_IgnorePendingTarget = bM_IsPendingTarget;

	if (IsValid(WeaponMesh) && not WeaponMesh->IsVisible())
	{
		WeaponMesh->SetVisibility(true);
	}
	if (not GetIsValidWeaponState())
	{
		return;
	}
	WeaponState->StopFire(false, true);
	InitiateSpecificEngageTimers();
}

void AInfantryWeaponMaster::SetEngageGroundLocation(const FVector& GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (bM_IsWeaponFireLocked)
	{
		return;
	}
	if (IsValid(WeaponMesh) && !WeaponMesh->IsVisible())
	{
		WeaponMesh->SetVisibility(true);
	}

	if (not GetIsValidWeaponState())
	{
		return;
	}

	WeaponState->StopFire(/*bStopReload*/false, /*bStopCoolDown*/true);

	// Push the ground target into the target struct and run the specific engage loop.
	M_TargetingData.SetTargetGround(GroundLocation);
	bM_IgnorePendingTarget = bM_IsPendingTarget;
	InitiateSpecificEngageTimers();
}

#if RTS_WITH_MAP_TESTS
TOptional<bool> AInfantryWeaponMaster::MapTest_GetAttackOrderSurvivesLateSearch(
	AActor& OrderedTarget, AActor& FoundEnemy)
{
	if (bM_IsPendingTarget)
	{
		return TOptional<bool>();
	}
	const TArray<AActor*> LateAnswer = {&FoundEnemy};
	OnTargetsFound(LateAnswer);
	const bool bTakesEnemyWithoutOrder = M_TargetingData.GetTargetActor() == &FoundEnemy;
	bM_IsPendingTarget = true;
	SetEngageSpecificTarget(&OrderedTarget);
	OnTargetsFound(LateAnswer);
	if (not bTakesEnemyWithoutOrder)
	{
		return TOptional<bool>();
	}
	return M_TargetingData.GetTargetActor() == &OrderedTarget;
}
#endif


void AInfantryWeaponMaster::CheckTargetKilled(AActor* KilledActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not M_TargetingData.WasKilledActorCurrentTarget(KilledActor))
	{
		return;
	}
	// Notify owner & fall back to auto engage.
	if (IsValid(M_OwningSquadUnit))
	{
		// Also called when target out of sight to move closer.
		M_OwningSquadUnit->OnSpecificTargetDestroyedOrInvisible();
		// Called when a weapon kills the target only.
		M_OwningSquadUnit->OnWeaponKilledTarget(KilledActor);
	}
	SetAutoEngageTargets(false);
}

TArray<UWeaponState*> AInfantryWeaponMaster::GetWeapons()
{
	TArray<UWeaponState*> WeaponStates;
	if (GetIsValidWeaponState())
	{
		WeaponStates.Add(WeaponState);
	}
	return WeaponStates;
}

void AInfantryWeaponMaster::DisableWeaponSearch(const bool bStopReload, const bool bMakeWeaponInvisible)
{
	if (GetIsValidWeaponState())
	{
		WeaponState->StopFire(bStopReload, true);
	}
	if (bMakeWeaponInvisible && IsValid(WeaponMesh))
	{
		WeaponMesh->SetVisibility(false);
	}
	if (M_WorldSpawnedIn)
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	}
}

void AInfantryWeaponMaster::LockWeaponFire()
{
	bM_IsWeaponFireLocked = true;
	ResetTarget();
	DisableWeaponSearch(true, false);
}

void AInfantryWeaponMaster::DisableAllWeapons()
{
	if (GetIsValidWeaponState())
	{
		WeaponState->DisableWeapon();
	}
	if (M_WorldSpawnedIn)
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	}
}

// Called when the game starts
void AInfantryWeaponMaster::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		PlayerController = Cast<ACPPController>(World->GetFirstPlayerController());
		if (not IsValid(PlayerController) && not FRTSNetRole::GetIsConnectedClient(*this) && not FRTS_Statics::GetIsInPreGameHangar(this))
		{
			RTSFunctionLibrary::ReportNullErrorInitialisation(this, "PlayerController",
			                                                  "AInfantryWeaponMaster::BeginPlay");
		}
		M_WorldSpawnedIn = World;
	}

	BeginPlay_SetupCallbackToProjectileManager();
	BeginPlay_SetupGameUnitManager();

	CheckIfMeshIsValid();
}

void AInfantryWeaponMaster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	if (M_WorldSpawnedIn)
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
	}
}

void AInfantryWeaponMaster::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	WeaponMesh = FindComponentByClass<UStaticMeshComponent>();
	RTSRenderPerf::ExcludeSmallAttachmentsFromDistanceFields(this);
	// Infantry weapons never show ground decals (impact marks, track ruts, blight) projected onto them.
	TArray<UMeshComponent*> MeshComponents;
	GetComponents<UMeshComponent>(MeshComponents);
	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		if (IsValid(MeshComponent))
		{
			MeshComponent->SetReceivesDecals(false);
		}
	}
}

void AInfantryWeaponMaster::SetWeaponAimOffsetType(const ESquadWeaponAimOffset AimOffsetType)
{
	M_AimOffsetType = AimOffsetType;
}

int32 AInfantryWeaponMaster::GetOwningPLayerForWeaponInit()
{
	if (AActor* OwnerActor = GetParentActor())
	{
		if (const ASquadUnit* SquadUnit = Cast<ASquadUnit>(OwnerActor))
		{
			return SquadUnit->GetRTSComponent()->GetOwningPlayer();
		}
		RTSFunctionLibrary::ReportError("No ASquadunit found for weapon: " + GetName() +
			"\n at function: AInfantryWeaponMaster::GetOwningPlayerForWeaponInit");
	}
	RTSFunctionLibrary::ReportError("No Parent actor found for weapon: " + GetName()
		+ "\n at function: AInfantryWeaponMaster::GetOwningPlayerForWeaponInit");
	return int32();
}

void AInfantryWeaponMaster::RegisterIgnoreActor(AActor* ActorToIgnore, const bool bRegister)
{
	if (not RTSFunctionLibrary::RTSIsValid(ActorToIgnore))
	{
		return;
	}
	if (GetIsValidWeaponState())
	{
		WeaponState->RegisterActorToIgnore(ActorToIgnore, bRegister);	
	}
}

void AInfantryWeaponMaster::RegisterCoverIgnoreActor(AActor* ActorToIgnore, const bool bRegister)
{
	if (not RTSFunctionLibrary::RTSIsValid(ActorToIgnore) || not GetIsValidWeaponState())
	{
		return;
	}
	WeaponState->RegisterActorToIgnoreForReason(
		ActorToIgnore,
		EWeaponIgnoredActorReason::Cover,
		bRegister);
}

bool AInfantryWeaponMaster::GetIsActorIgnoredByWeapon(const AActor* Actor) const
{
	// Silent: a weapon without state has no ignore list to ask.
	return IsValid(WeaponState) && WeaponState->GetIsActorIgnored(Actor);
}

void AInfantryWeaponMaster::SetCoverFireBlocked(UObject* RestrictionSource, const bool bBlocked)
{
	if (not IsValid(RestrictionSource) || not GetIsValidWeaponState())
	{
		return;
	}
	WeaponState->SetModuleFireRestriction(RestrictionSource, bBlocked);
}

AActor* AInfantryWeaponMaster::GetCurrentTargetActor() const
{
	return M_TargetingData.GetTargetActor();
}

FVector AInfantryWeaponMaster::GetCurrentTargetLocation()
{
	return M_TargetingData.GetActiveTargetLocation();
}

bool AInfantryWeaponMaster::GetIsCurrentTargetInRange()
{
	if (not GetIsSquadUnitOwnerValid() || not M_TargetingData.GetIsTargetValid())
	{
		return false;
	}
	return GetSquaredDistanceToTarget(
		M_OwningSquadUnit->GetActorLocation(),
		M_TargetingData.GetActiveTargetLocation())
		<= M_WeaponRangeData.GetMaxRangeSquaredForTarget(M_TargetingData.GetIsAircraftTarget());
}

float AInfantryWeaponMaster::GetTurretYawLimit() const
{
	return 0.f;
}

void AInfantryWeaponMaster::SetTargetPreference(const ETargetPreference NewTargetPreference)
{
	if (TargetPreference == ETargetPreference::Aircraft)
	{
		// Special case used to identify that this weapon can attack air; no change possible.	
		return;
	}
	TargetPreference = NewTargetPreference;
	
}

void AInfantryWeaponMaster::OnWeaponAdded(const int32 /*WeaponIndex*/, UWeaponState* /*Weapon*/)
{
}

void AInfantryWeaponMaster::OnWeaponBehaviourChangesRange(const UWeaponState* ReportingWeaponState, const float NewRange)
{
	SetupRange();
}

FVector& AInfantryWeaponMaster::GetFireDirection(const int32 /*WeaponIndex*/)
{
	return M_FireDirection;
}

FVector& AInfantryWeaponMaster::GetTargetLocation(const int32 WeaponIndex)
{
	return M_TargetingData.GetActiveTargetLocation();
}


AActor* AInfantryWeaponMaster::GetTargetActor(const int32 WeaponIndex) const
{
	(void)WeaponIndex;
	return M_TargetingData.GetTargetActor();
}

bool AInfantryWeaponMaster::AllowWeaponToReload(const int32 /*WeaponIndex*/) const
{
	return true;
}

void AInfantryWeaponMaster::OnWeaponKilledActor(const int32 /*WeaponIndex*/, AActor* KilledActor)
{
	// Every kill, also of a body that was not the target.
	if (IsValid(M_OwningSquadUnit) && M_OwningSquadUnit->GetHasSquadController())
	{
		M_OwningSquadUnit->GetSquadControllerChecked()->OnSquadWeaponKill.Broadcast(KilledActor);
	}

	// Common helper that checks if the killed actor was the active target.
	CheckTargetKilled(KilledActor);
}

void AInfantryWeaponMaster::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode, const int32 WeaponCalibre)
{
	if(IsValid(M_OwningSquadUnit))
	{
		M_OwningSquadUnit->OnWeaponFire();
	}
	if (IsSquadUnitAnimInstanceValid())
	{
		switch (FireMode)
		{
		// one fire effect
		case EWeaponFireMode::Single:
			M_SquadUnitAnimInstance->PlaySingleFireAnim();
			break;
		// one fire effect
		case EWeaponFireMode::SingleBurst:
			M_SquadUnitAnimInstance->PlayBurstAnim();
			break;
		// fire effect per bullet but animation once!
		case EWeaponFireMode::RandomBurst:
			M_SquadUnitAnimInstance->PlayBurstAnim();
			break;
		}
	}
}

void AInfantryWeaponMaster::OnWeaponChargeUpStarted(const int32 /*WeaponIndex*/, const float ChargeUpTime)
{
	BP_OnWeaponChargeUpStarted(ChargeUpTime);
}

void AInfantryWeaponMaster::OnWeaponChargeUpCancelled(const int32 /*WeaponIndex*/)
{
	BP_OnWeaponChargeUpCancelled();
}

void AInfantryWeaponMaster::OnProjectileHit(const bool bBounced)
{
	if(IsValid(M_OwningSquadUnit))
	{
		M_OwningSquadUnit->OnProjectileHit(bBounced);
	}
}

void AInfantryWeaponMaster::OnReloadStart(const int32 /*WeaponIndex*/, const float ReloadTime)
{
	// The soldier decides how to reload: one in cover ducks behind it first. Silent: a weapon without an owner
	// yet still plays its reload on the animation instance below.
	if (IsValid(M_OwningSquadUnit))
	{
		M_OwningSquadUnit->OnWeaponReloadStarted(ReloadTime);
		return;
	}
	if (IsSquadUnitAnimInstanceValid())
	{
		M_SquadUnitAnimInstance->PlayReloadAnim(ReloadTime);
	}
}

void AInfantryWeaponMaster::OnReloadFinished(const int32 /*WeaponIndex*/)
{
}

void AInfantryWeaponMaster::ForceSetAllWeaponsFullyReloaded()
{
	if (not GetIsValidWeaponState())
	{
		return;
	}
	WeaponState->ForceInstantReload();
}

void AInfantryWeaponMaster::SetupDirectHitWeapon(FInitWeaponStateDirectHit DirectHitWeaponParameters)
{
	SetOwningPlayer(DirectHitWeaponParameters.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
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

	WeaponState = DirectHit;
	SetupRange();
}

UWeaponStateTrace* AInfantryWeaponMaster::CreateTraceState(const EWeaponName WeaponName)
{
	if (UWeaponStateSniper::GetIsSniperWeaponName(WeaponName))
	{
		return NewObject<UWeaponStateSniper>(this);
	}
	return NewObject<UWeaponStateTrace>(this);
}

double AInfantryWeaponMaster::GetSquaredDistanceToTarget(const FVector& From, const FVector& TargetLocation)
{
	return FVector::DistSquared(TargetLocation, From);
}

void AInfantryWeaponMaster::SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters)
{
	SetOwningPlayer(TraceWeaponParameters.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
		return;
	}
	// Sniper rifles keep the trace setup of their Blueprint but fire as a sniper: aim laser, infantry die in one hit.
	const bool bIsSniperRifle = UWeaponStateSniper::GetIsSniperWeaponName(TraceWeaponParameters.GetWeaponNameEnum());
	UWeaponStateTrace* Trace = CreateTraceState(TraceWeaponParameters.GetWeaponNameEnum());
	Trace->InitTraceWeapon(
		TraceWeaponParameters.OwningPlayer,
		WeaponIndex,
		TraceWeaponParameters.GetWeaponNameEnum(),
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
	if (bIsSniperRifle)
	{
		CastChecked<UWeaponStateSniper>(Trace)->InitSniperAimLaser();
	}
	WeaponState = Trace;
	SetupRange();

	// Did we already obtain the projectile manager from the callback; if so set the reference now.
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupProjectileWeapon(FInitWeaponStateProjectile ProjectileWeaponParameters)
{
	SetOwningPlayer(ProjectileWeaponParameters.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
		return;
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
	WeaponState = Projectile;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupRailgunWeapon(FInitWeaponStateRailgun RailgunWeaponParameters)
{
	SetOwningPlayer(RailgunWeaponParameters.ProjectileWeaponParameters.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
		return;
	}

	URailgunWeaponState* RailgunWeapon = NewObject<URailgunWeaponState>(this);
	RailgunWeapon->InitRailgunWeapon(WeaponIndex, World, RailgunWeaponParameters);
	WeaponState = RailgunWeapon;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupRocketProjectileWeapon(FInitWeaponStateRocketProjectile RocketProjectileParameters)
{
	SetOwningPlayer(RocketProjectileParameters.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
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
	WeaponState = RocketProjectile;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupMultiProjectileWeapon(FInitWeaponStateMultiProjectile MultiProjectileState)
{
	SetOwningPlayer(MultiProjectileState.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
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
	WeaponState = MultiProjectile;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}


void AInfantryWeaponMaster::SetupHomingMissileWeapon(FInitWeaponStateHomingMissile HomingMissileParameters)
{
	SetOwningPlayer(HomingMissileParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for homing missile weapon: " + GetName());
		return;
	}
	const int32 WeaponIndex = 0;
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
	WeaponState = HomingMissile;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupRailRocketWeapon(FInitWeaponStateRailRocket RailRocketParameters)
{
	SetOwningPlayer(RailRocketParameters.OwningPlayer);
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for rail rocket weapon: " + GetName());
		return;
	}
	constexpr int32 WeaponIndex = 0;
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
	WeaponState = RailRocket;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupVerticalRocketProjectileWeapon(
	FInitWeaponStateVerticalRocketProjectile VerticalRocketProjectileParameters)
{
	SetOwningPlayer(VerticalRocketProjectileParameters.OwningPlayer);
	const int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for infantry weapon: " + GetName());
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
	WeaponState = VerticalRocketProjectile;
	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(VerticalRocketProjectile, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
	SetOwningPlayer(ArchProjParameters.OwningPlayer);

	constexpr int32 WeaponIndex = 0;
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
		return;
	}
        UWeaponStateArchProjectile* Projectile = NewObject<UWeaponStateArchProjectile>(this);
        Projectile->InitArchProjectileWeapon(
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
        WeaponState = Projectile;
        SetupRange();

        if (M_ProjectileManager.IsValid())
        {
                FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
        }
}

void AInfantryWeaponMaster::SetupPooledArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters)
{
        SetupArchProjectileWeapon(ArchProjParameters);
}

void AInfantryWeaponMaster::SetupMultiTraceWeapon(FInitWeaponStateMultiTrace MultiTraceWeaponParameters)
{
	SetOwningPlayer(MultiTraceWeaponParameters.OwningPlayer);

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for SquadUnitWeapon: " + GetName());
		return;
	}

	constexpr int32 WeaponIndex = 0;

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

	WeaponState = MultiTrace;
	SetupRange();

	if (M_ProjectileManager.IsValid())
	{
		FRTSWeaponHelpers::SetupProjectileManagerForWeapon(WeaponState, M_ProjectileManager.Get());
	}
}

void AInfantryWeaponMaster::SetupLaserWeapon(const FInitWeaponStateLaser& LaserWeaponParameters)
{
	SetOwningPlayer(LaserWeaponParameters.OwningPlayer);

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for inf weapon: " + GetName());
		return;
	}
	constexpr int32 WeaponIndex = 0;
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

	WeaponState = LaserWeapon;
	SetupRange();
}

void AInfantryWeaponMaster::SetupMultiHitLaserWeapon(const FInitWeaponStateMultiHitLaser& LaserWeaponParameters)
{
	SetOwningPlayer(LaserWeaponParameters.OwningPlayer);

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for inf weapon: " + GetName());
		return;
	}

	constexpr int32 WeaponIndex = 0;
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

	WeaponState = LaserWeapon;
	SetupRange();
}

void AInfantryWeaponMaster::SetupFlameThrowerWeapon(const FInitWeaponStateFlameThrower& FlameWeaponParameters)
{
	SetOwningPlayer(FlameWeaponParameters.OwningPlayer);

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is null for inf weapon: " + GetName());
		return;
	}

	constexpr int32 WeaponIndex = 0;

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

	WeaponState = FlameWeapon;
	SetupRange();
}

void AInfantryWeaponMaster::SetupOwner(AActor* InActor)
{
	if (not InActor || not InActor->IsA(ASquadUnit::StaticClass()))
	{
		RTSFunctionLibrary::ReportFailedCastError("InActor", "ASquadUnit", "AInfantryWeaponMaster::SetupOwner");
		return;
	}

	// Cast the incoming actor to ASquadUnit
	M_OwningSquadUnit = Cast<ASquadUnit>(InActor);
	if (not IsValid(M_OwningSquadUnit))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "M_OwningSquadUnit",
		                                                  "AInfantryWeaponMaster::SetupOwner");
		return;
	}

	// Retrieve the animation instance from the skeletal mesh component of the squad unit
	UAnimInstance* AnimInstance = M_OwningSquadUnit->GetMesh()->GetAnimInstance();
	if (not IsValid(AnimInstance))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "AnimInstance", "AInfantryWeaponMaster::SetupOwner");
		return;
	}
	M_SquadUnitAnimInstance = Cast<USquadUnitAnimInstance>(AnimInstance);
	if (not IsValid(M_SquadUnitAnimInstance))
	{
		RTSFunctionLibrary::ReportFailedCastError("AnimInstance", "USquadUnitAnimInstance",
		                                          "AInfantryWeaponMaster::SetupOwner");
		return;
	}
	M_SquadUnitAnimInstance->SetWeaponAimOffset(M_AimOffsetType);
	ApplyFieldKitWeaponMesh();
}

void AInfantryWeaponMaster::ApplyFieldKitWeaponMesh()
{
	if (bM_HasFieldKitMesh || bM_IsLoadingFieldKitMesh || not GetShouldShowFieldKitMesh())
	{
		return;
	}
	if (UStaticMesh* LoadedKitMesh = FieldKitMesh.Get())
	{
		SetFieldKitMeshOnWeapon(LoadedKitMesh);
		return;
	}
	bM_IsLoadingFieldKitMesh = true;
	TWeakObjectPtr<AInfantryWeaponMaster> WeakThis(this);
	UAssetManager::GetStreamableManager().RequestAsyncLoad(
		FieldKitMesh.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->bM_IsLoadingFieldKitMesh = false;
			WeakThis->SetFieldKitMeshOnWeapon(WeakThis->FieldKitMesh.Get());
		}));
}

void AInfantryWeaponMaster::HideFieldKitLightBeam(UStaticMeshComponent* MeshComponent)
{
	if (not IsValid(MeshComponent))
	{
		return;
	}
	const int32 BeamSlotIndex = MeshComponent->GetMaterialIndex(InfantryWeaponFieldKitMesh::LightBeamSlotName);
	if (BeamSlotIndex == INDEX_NONE)
	{
		return;
	}
	UMaterialInstanceDynamic* BeamMaterial = MeshComponent->CreateDynamicMaterialInstance(BeamSlotIndex);
	if (not IsValid(BeamMaterial))
	{
		return;
	}
	BeamMaterial->SetScalarParameterValue(InfantryWeaponFieldKitMesh::LightBeamIntensityParameter,
	                                      InfantryWeaponFieldKitMesh::HiddenBeamIntensity);
}

bool AInfantryWeaponMaster::GetShouldShowFieldKitMesh() const
{
	if (FieldKitMesh.IsNull() || not IsValid(M_OwningSquadUnit))
	{
		return false;
	}
	if (FieldKitMeshUnlock == EFieldKitMeshUnlock::OwnerResearchCenter)
	{
		// The weapon is built before its soldier joins a squad; the unlock subsystem applies the kit once the squad is known.
		return M_OwningSquadUnit->GetHasSquadController()
			&& UNightOpticsUnlockSubsystem::GetIsNightOpticsUnlockedForSquad(
				M_OwningSquadUnit->GetSquadControllerChecked());
	}
	return GetIsFieldKitResearchedByOwner();
}

bool AInfantryWeaponMaster::GetIsFieldKitResearchedByOwner() const
{
	if (FieldKitMeshTechnology == ETechnology::Tech_NONE)
	{
		return false;
	}
	// Only the tech owner researches; enemy players never carry the kit.
	const int32 SquadUnitOwner = M_OwningSquadUnit->GetOwningPlayer();
	if (not FRTSPlayers::IsHumanPlayer(SquadUnitOwner))
	{
		return false;
	}
	const UPlayerTechManager* PlayerTechManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, SquadUnitOwner);
	return IsValid(PlayerTechManager) && PlayerTechManager->HasTechResearched(FieldKitMeshTechnology);
}

void AInfantryWeaponMaster::SetFieldKitMeshOnWeapon(UStaticMesh* KitMesh)
{
	if (not IsValid(KitMesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Field kit weapon mesh failed to load: ") + FieldKitMesh.ToString()
			+ TEXT("\nAInfantryWeaponMaster::SetFieldKitMeshOnWeapon on ") + GetName());
		return;
	}
	if (not IsValid(WeaponMesh))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "WeaponMesh", "SetFieldKitMeshOnWeapon");
		return;
	}
	// The kit mesh is the same gun with the optic built in, so sockets, grip and materials of slot 0 stay valid.
	WeaponMesh->SetStaticMesh(KitMesh);
	bM_HasFieldKitMesh = true;
}

bool AInfantryWeaponMaster::GetIsSquadUnitOwnerValid()
{
	if (IsValid(M_OwningSquadUnit))
	{
		return true;
	}
	return false;
}

void AInfantryWeaponMaster::ResetTarget()
{
	if (IsValid(M_SquadUnitAnimInstance))
	{
		M_SquadUnitAnimInstance->StopAiming();
	}
	M_TargetingData.ResetTarget();
}

void AInfantryWeaponMaster::SetupRange()
{
	if (not GetIsValidWeaponState())
	{
		return;
	}
	M_WeaponRangeData.RecalculateRangeFromWeapons(GetWeapons());
}

bool AInfantryWeaponMaster::GetIsTargetWithinAngleLimitsAndSetAO(const bool bInvalidateTargetOutOfReach)
{
	if (not IsSquadUnitAnimInstanceValid())
	{
		return false;
	}
	// The crew of an emplacement is turned round its post by the emplacement's gun; his own hidden weapon would turn
	// him to whatever it picked instead, away from the gun he is working.
	if (M_OwningSquadUnit->GetIsOperatingEmplacement())
	{
		M_SquadUnitAnimInstance->StopAiming();
		return false;
	}

	const FRotator OwnerRotation = M_OwningSquadUnit->GetActorRotation();
	const FVector OwnerForwardVector = OwnerRotation.Vector();

	// Direction from squad unit to the active target location (actor aim point or ground point).
	const FVector EnemyLocation = M_TargetingData.GetActiveTargetLocation();
	const FVector DirectionToTarget = (EnemyLocation - M_OwningSquadUnit->GetActorLocation()).GetSafeNormal();

	// Calculate the right vector of the owner to determine the sign of the angle
	const FVector OwnerRightVector = FRotationMatrix(OwnerRotation).GetUnitAxis(EAxis::Y);

	// Calculate the dot product to determine the cosine of the angle between the forward vector and the target direction
	const float DotProduct = FVector::DotProduct(OwnerForwardVector, DirectionToTarget);

	// Use atan2 to calculate the signed angle
	const float AngleToTarget = FMath::Atan2(FVector::DotProduct(OwnerRightVector, DirectionToTarget), DotProduct) *
		(180.0f / PI);

	// Get the current movement state from the animation instance
	const ESquadMovementAnimState CurrentMovementState = M_SquadUnitAnimInstance->GetMovementState();

	Debug_Weapons("This is the angle to the target: " + FString::SanitizeFloat(AngleToTarget));
	Debug_Weapons("This is the current movement state: " + UEnum::GetValueAsString(CurrentMovementState));

	switch (CurrentMovementState)
	{
	case ESquadMovementAnimState::Idle:
		return SetAO_Idle(AngleToTarget);

	case ESquadMovementAnimState::Walking:
		if (SetAO_Walking(AngleToTarget))
		{
			return true;
		}
		if (bInvalidateTargetOutOfReach)
		{
			// Target is outside the valid range, initiate a search for a new target
			ResetTarget();
			Debug_Weapons("Walking: target angle not accessible; resetting target");
		}
		return false;

	case ESquadMovementAnimState::Running:
		// Running: No engagement allowed
		M_SquadUnitAnimInstance->StopAiming();
		Debug_Weapons("Running: no engagement allowed");
		return false;

	default:
		return false;
	}
}

bool AInfantryWeaponMaster::SetAO_Idle(const float AngleToTarget) const
{
	// Idle: Full 360-degree aim offset allowed, also sets aiming to active
	if (FMath::Abs(AngleToTarget) > 90.0f)
	{
		// Use the signed angle to determine the new rotation
		const FRotator NewRotation = FRotator(0, AngleToTarget, 0) + M_OwningSquadUnit->GetActorRotation();
		M_OwningSquadUnit->SetActorRotation(NewRotation);

		// Set the aim offset to 0 as we are directly looking at the target now
		M_SquadUnitAnimInstance->SetAimOffsetAngle(0.0f);
		return true;
	}

	// If within 90 degrees, just set the aim offset angle
	M_SquadUnitAnimInstance->SetAimOffsetAngle(AngleToTarget);
	return true;
}

bool AInfantryWeaponMaster::SetAO_Walking(const float AngleToTarget) const
{
	// Walking: Limit to [-90, 90] degrees
	M_SquadUnitAnimInstance->SetAimOffsetAngle(AngleToTarget);
	if (AngleToTarget >= -90.0f && AngleToTarget <= 90.0f)
	{
		return true;
	}
	return false;
}

FVector AInfantryWeaponMaster::CalculateTargetDirection(const FVector& WeaponLocation)
{
	// Use the struct's active aim location (already includes any aim offset logic).
	const FVector AimpointWS = M_TargetingData.GetActiveTargetLocation();

	// Calculate the look-at direction vector
	const FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(WeaponLocation, AimpointWS);
	const FVector LookAtDirection = LookAtRotation.Vector();

	if constexpr (DeveloperSettings::Debugging::GSquadUnit_Weapons_Compile_DebugSymbols)
	{
		// Calculate the end point for the debug line
		const FVector EndPoint = WeaponLocation + LookAtDirection * 1000;

		DrawDebugLine(
			GetWorld(),
			WeaponLocation,
			EndPoint,
			FColor::Red,
			false,
			1.f,
			0,
			10.0f
		);

		DrawDebugString(
			GetWorld(),
			WeaponLocation + FVector(0, 0, 50),
			FString::Printf(TEXT("Pitch: %.2f, Yaw: %.2f"), LookAtRotation.Pitch, LookAtRotation.Yaw),
			nullptr,
			FColor::White,
			1.0f,
			false
		);

		DrawDebugSphere(
			GetWorld(),
			AimpointWS,
			100.f,
			10,
			FColor::Blue,
			false,
			2.f,
			0,
			1);
	}

	return LookAtDirection;
}
