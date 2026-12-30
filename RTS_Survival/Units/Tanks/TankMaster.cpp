// Copyright Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSAircraftAttachment.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderExecutor.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceComponent.h"
#include "RTS_Survival/Enemy/DugInContactWarning/DugInContactWarningSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Units/Ragdoll/RTSRagdollSettings.h"
#include "RTS_Survival/Units/Ragdoll/RTSRagdollSubsystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbededTurretInterface.h"
#include "RTS_Survival/RTSComponents/VehicleFireFeedbackComponent/VehicleFireFeedbackComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapComp.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAI/Components/VehiclePathFollowingComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeSettings.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Units/Tanks/DeathBlast/VehicleDeathBlast.h"
#include "RTS_Survival/Units/Tanks/ElectricArmor/ElectricArmorComponent.h"
#include "RTS_Survival/Units/Tanks/TrainUnit/TrainUnit.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallComponent.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSVehicleWreckShakeSubsystem.h"
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"
namespace TankMasterGroundRecovery
{
	// A vehicle that keeps falling through the world after this many recoveries is destroyed instead.
	constexpr int32 MaxFellOutOfWorldRecoveries = 3;
	// Placed this far above the ground and left to settle: physics vehicles must not start inside it.
	constexpr float SettleDropCm = 20.0f;
	// Guards against broken bounds: a vehicle origin is never this far above its lowest point.
	constexpr float MaxOriginAboveBottomCm = 1000.0f;
	// Physics ticks async (bTickPhysicsAsync): results computed before a teleport still arrive for a few frames and
	// report the vehicle below the KillZ again. Those reports are ignored this long after a recovery.
	constexpr double RecoveryGraceSeconds = 1.0;
	// A vehicle origin at its tracks sits a little into the ground when placed normally: only deeper is a fault.
	constexpr float MinDepthBeforeLiftCm = 50.0f;
}
static float GetTankGroundRecoveryOriginHeight(const ATankMaster& Tank)
{
	// The root mesh's own bounds, not the actor's: editor sprites and child actors would pull the bottom down.
	const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Tank.GetRootComponent());
	float OriginAboveBottom = 0.0f;
	if (IsValid(Root))
	{
		OriginAboveBottom = FMath::Clamp(static_cast<float>(Tank.GetActorLocation().Z - Root->Bounds.GetBox().Min.Z),
		                                 0.0f, TankMasterGroundRecovery::MaxOriginAboveBottomCm);
	}
	return OriginAboveBottom + TankMasterGroundRecovery::SettleDropCm;
}
namespace TurretRangeMovement
{
	constexpr float InvariantCheckIntervalSeconds = 0.25f;
	constexpr double OrphanGracePeriodSeconds = 0.5;
	constexpr double NoOrphanStartTime = -1.0;
}
namespace TankTowHelpers
{
	bool TryGetLandscapeSnapLocation(const UWorld* World, const AActor* ActorToIgnore, const FVector& CurrentLocation,
	                                 FVector& OutLocation)
	{
		if (not IsValid(World))
		{
			return false;
		}
		FCollisionQueryParams CollisionQueryParams(SCENE_QUERY_STAT(TankTowLandscapeSnap), false, ActorToIgnore);
		FHitResult LandscapeHitResult;
		const FVector TraceStart = CurrentLocation + FVector::UpVector * 500.0f;
		const FVector TraceEnd = TraceStart - FVector::UpVector * 2000.0f;
		const bool bDidHitLandscape = World->LineTraceSingleByChannel(
			LandscapeHitResult,
			TraceStart,
			TraceEnd,
			COLLISION_TRACE_LANDSCAPE,
			CollisionQueryParams
		);
		if (not bDidHitLandscape)
		{
			return false;
		}
		OutLocation = LandscapeHitResult.ImpactPoint;
		return true;
	}
}
FTankStartGameAction::FTankStartGameAction()
	: StartGameAction(EAbilityID::IdNoAbility)
	  , bM_BeginPlayCalled(false)
{
}

void FTankStartGameAction::InitStartGameAction(const EAbilityID InAbilityID, AActor* InTargetActor,
                                               const FVector& InTargetLocation, ATankMaster* InTankMaster,
                                               const FRotator& InEndRotation)
{
	if (not IsValid(InTankMaster))
	{
		return;
	}

	StartGameAction = InAbilityID;
	TargetActor = InTargetActor;
	TargetLocation = InTargetLocation;
	EndRotation = InEndRotation;
	M_TankMaster = InTankMaster;

	if (bM_BeginPlayCalled)
	{
		StartTimerForNextFrame();
	}
}

void FTankStartGameAction::OnBeginPlay()
{
	bM_BeginPlayCalled = true;
	StartTimerForNextFrame();
}

void FTankStartGameAction::OnTankDestroyed(UWorld* World)
{
	if (not World)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(ActionTimer);
}

void FTankStartGameAction::TimerIteration()
{
	if (not GetIsValidTankMaster())
	{
		return;
	}

	if (StartGameAction == EAbilityID::IdNoAbility)
	{
		ClearActionTimer();
		return;
	}

	(void)ExecuteStartAbility();
	ClearActionTimer();
}

void FTankStartGameAction::StartTimerForNextFrame()
{
	if (StartGameAction == EAbilityID::IdNoAbility)
	{
		return;
	}

	if (not GetIsValidTankMaster())
	{
		return;
	}

	if (UWorld* World = M_TankMaster->GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActionTimer);
		FTimerDelegate TimerDel;
		// This struct is a member of the tank, and a next-tick timer has no handle to clear when the tank is destroyed.
		TimerDel.BindWeakLambda(M_TankMaster.Get(), [this]()
		{
			TimerIteration();
		});
		World->GetTimerManager().SetTimerForNextTick(TimerDel);
	}
}

void FTankStartGameAction::ClearActionTimer()
{
	if (not M_TankMaster.IsValid())
	{
		return;
	}

	if (UWorld* World = M_TankMaster->GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActionTimer);
	}
}

bool FTankStartGameAction::GetIsValidTankMaster() const
{
	if (M_TankMaster.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("TankMaster is not valid!"
		"\n At function: FTankStartGameAction::GetIsValidTankMaster");
	return false;
}

bool FTankStartGameAction::ExecuteStartAbility() const
{
	switch (StartGameAction)
	{
	case EAbilityID::IdNoAbility:
		break;
	case EAbilityID::IdNoAbility_MoveCloserToTarget:
		break;
	case EAbilityID::IdNoAbility_MoveToEvasionLocation:
		break;
	case EAbilityID::IdIdle:
		break;
	case EAbilityID::IdGeneral_Confirm:
		break;
	case EAbilityID::IdAttack:
		return M_TankMaster->AttackActor(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdAttackGround:
		return M_TankMaster->AttackGround(TargetLocation, true) == ECommandQueueError::NoError;
	case EAbilityID::IdMove:
		return M_TankMaster->MoveToLocation(TargetLocation, true, EndRotation, false) ==
			ECommandQueueError::NoError;
	case EAbilityID::IdPatrol:
		return M_TankMaster->PatrolToLocation(TargetLocation, true) == ECommandQueueError::NoError;
	case EAbilityID::IdStop:
		break;
	case EAbilityID::IdSwitchWeapon:
		break;
	case EAbilityID::IdSwitchMelee:
		break;
	case EAbilityID::IdProne:
		break;
	case EAbilityID::IdCrouch:
		break;
	case EAbilityID::IdStand:
		break;
	case EAbilityID::IdSwitchSingleBurst:
		break;
	case EAbilityID::IdReverseMove:
		return M_TankMaster->ReverseUnitToLocation(TargetLocation, true) ==
			ECommandQueueError::NoError;
	case EAbilityID::IdRotateTowards:
		return M_TankMaster->RotateTowards(
			UKismetMathLibrary::FindLookAtRotation(M_TankMaster->GetActorLocation(), TargetLocation),
			true) == ECommandQueueError::NoError;
	case EAbilityID::IdCreateBuilding:
		break;
	case EAbilityID::IdConvertToVehicle:
		break;
	case EAbilityID::IdHarvestResource:
		break;
	case EAbilityID::IdReturnCargo:
		break;
	case EAbilityID::IdPickupItem:
		break;
	case EAbilityID::IdScavenge:
		return M_TankMaster->ScavengeObject(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdDigIn:
		return M_TankMaster->DigIn(true) == ECommandQueueError::NoError;
	case EAbilityID::IdBreakCover:
		break;
	case EAbilityID::IdFireRockets:
		break;
	case EAbilityID::IdCancelRocketFire:
		break;
	case EAbilityID::IdRocketsReloading:
		break;
	case EAbilityID::IdRepair:
		return M_TankMaster->RepairActor(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdReturnToBase:
		break;
	case EAbilityID::IdAircraftOwnerNotExpanded:
		break;
	case EAbilityID::IdEnterCargo:
		return M_TankMaster->EnterCargo(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdExitCargo:
		break;
	case EAbilityID::IdEnableResourceConversion:
		break;
	case EAbilityID::IdDisableResourceConversion:
		break;
	case EAbilityID::IdCapture:
		return M_TankMaster->CaptureActor(TargetActor, true) == ECommandQueueError::NoError;
	case EAbilityID::IdReinforceSquad:
		break;
	case EAbilityID::IdRegisterUnitAsBlackboardIdle:
		return M_TankMaster->RegisterAsBlackboardIdle(true) == ECommandQueueError::NoError;
	case EAbilityID::IdSwapTurret:
		break;
	}
	return true;
}

void ATankMaster::GatherCurrentMovement()
{
	Super::GatherCurrentMovement();
	const AActor* const Carrier = AttachmentReplication.AttachParent.Get();
	if (not IsValid(Carrier) || not Carrier->IsA<AAircraftMaster>() || Carrier->IsReplicatingMovement()
		|| AttachmentReplication.AttachComponent != Carrier->GetRootComponent()
		|| not AttachmentReplication.AttachSocket.IsNone())
	{
		return;
	}
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (not Match || not Match->GetIsCoopMatch())
	{
		return;
	}

	// A long sling amplifies omitted pitch and bank. Change only the outgoing attachment, never the live tank.
	RTSAircraftAttachment::SetPayloadOffsets(Carrier->GetActorTransform(), GetActorTransform(), AttachmentReplication);
}

ATankMaster::ATankMaster(const FObjectInitializer& ObjectInitializer)
	: ASelectablePawnMaster(ObjectInitializer), RTSNavCollision(nullptr), bM_NeedToTurnTowardsTarget(false),
	  bM_IsRotationAQueueCommand(false),
	  M_RotateToDirection(FRotator::ZeroRotator), M_TargetActor(nullptr),
	  M_CornerOffset(100)
{
	AITankController = nullptr;
	bIsHidden = false;
	M_SpatialVoiceLinePlayer = CreateDefaultSubobject<USpatialVoiceLinePlayer>(
		TEXT("SpatialVoiceLinePlayer"));
	M_OptimizationComponent = CreateDefaultSubobject<URTSOptimizer>(
		TEXT("RTSOptimizer"));
}

void ATankMaster::SetAudioCompsDisabled(const bool bDisable)
{
	const TSet<UActorComponent*> Components = GetComponents();
	for (auto EachComp : Components)
	{
		if (not IsValid(EachComp))
		{
			continue;
		}
		UAudioComponent* AudioComp = Cast<UAudioComponent>(EachComp);
		if (not AudioComp)
		{
			continue;
		}
		if (bDisable)
		{
			AudioComp->Deactivate();

			continue;
		}
		AudioComp->Activate();
	}
}

void ATankMaster::PropagateNewAggroStance(const ERTSAggroBehaviour NewStance)
{
	SetAggroStance(NewStance);
}

void ATankMaster::PropagateNewTargetPreference(const ETargetPreference TargetPreference)
{
	SetTargetPreferenceForAllWeapons(TargetPreference);
}

ETargetPreference ATankMaster::GetTargetPreference()
{
	for (const auto EachTurret : Turrets)
	{
		if (not IsValid(EachTurret))
		{
			continue;
		}
		return EachTurret->GetTargetPreference();
	}
	// Turretless vehicles (tank destroyers, assault guns) carry their guns as hull weapons.
	for (const auto EachHullWeapon : HullWeapons)
	{
		if (not IsValid(EachHullWeapon))
		{
			continue;
		}
		return EachHullWeapon->GetTargetPreference();
	}
	return ETargetPreference::None;
}

void ATankMaster::SetTargetPreferenceForAllWeapons(const ETargetPreference NewPreference)
{
	for (auto EachTurret : Turrets)
	{
		if (not IsValid(EachTurret))
		{
			continue;
		}
		EachTurret->SetTargetPreference(NewPreference);
	}
	for (auto EachHullWeapon : HullWeapons)
	{
		if (not IsValid(EachHullWeapon))
		{
			continue;
		}
		EachHullWeapon->SetTargetPreference(NewPreference);
	}
}

void ATankMaster::SetAggroStance(const ERTSAggroBehaviour NewStance)
{
}

ERTSAggroBehaviour ATankMaster::GetEngagementStance() const
{
	return ERTSAggroBehaviour::Stance_None;
}

USkeletalMeshComponent* ATankMaster::GetTankMesh() const
{
	return nullptr;
}

void ATankMaster::SetTankStartGameAction(AActor* TargetActor, const FVector TargetLocation,
                                         const FRotator EndRotation, const EAbilityID StartGameAbility)
{
	// A client's vehicle gives itself no order at the start of the game: orders come from the host.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_TankStartGameAction.InitStartGameAction(StartGameAbility, TargetActor, TargetLocation, this, EndRotation);
}

void ATankMaster::UpgradeTurnRate(const float NewTurnRate)
{
	if (TurnRate <= 0)
	{
		RTSFunctionLibrary::ReportError("Attempted to update tank turnrate with <= 0 value"
			"\n ATankMaster::UpdateTurnRate"
			"\n for tank: " + GetName());
		return;
	}
	TurnRate = NewTurnRate;
}

void ATankMaster::SetVehicleTurnRate(const float NewTurnRate)
{
	if (NewTurnRate <= 0.f)
	{
		RTSFunctionLibrary::ReportError("SetVehicleTurnRate needs a turn rate above 0."
			"\n For tank: " + GetName());
		return;
	}
	UpgradeTurnRate(NewTurnRate);
}

void ATankMaster::OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing)
{
	// Calls bp event.
	Super::OnHealthChanged(PercentageLeft, bIsHealing);
}

float ATankMaster::GetVehicleHighestWeaponRange() const
{
	float Range = -1;
	for (auto EachTurret : Turrets)
	{
		if (not IsValid(EachTurret))
		{
			continue;
		}
		if (EachTurret->GetMaxWeaponRange() > Range)
		{
			Range = EachTurret->GetMaxWeaponRange();
		}
	}
	return Range;
}

void ATankMaster::OnSquadRegistered(ASquadController* SquadController)
{
}

void ATankMaster::OnCargoEmpty()
{
	if (HasAbility(EAbilityID::IdExitCargo))
	{
		RemoveAbility(EAbilityID::IdExitCargo);
	}
}

void ATankMaster::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	OutLocalOffsets.Reset();
	OutLocalOffsets = AimOffsetPoints;
	for (FVector& Offset : OutLocalOffsets)
	{
		Offset.Z += M_AimPointLiftCm;
	}
}

void ATankMaster::SetAimPointLift(const float LiftCm)
{
	M_AimPointLiftCm = LiftCm;
	bM_HasHadAimPointLift |= LiftCm != 0.f;
}

void ATankMaster::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not bM_NeedToTurnTowardsTarget)
	{
		return;
	}

	const FRotator CurrentRotation = GetActorRotation();
	const float RemainingYawDegrees = FMath::FindDeltaAngleDegrees(
		CurrentRotation.Yaw,
		M_RotateToDirection.Yaw);
	if (not ApplyRotateTowardsStep(RemainingYawDegrees, DeltaSeconds))
	{
		return;
	}

	bM_NeedToTurnTowardsTarget = false;
	OnRotateTowardsFinished();
	if (bM_IsRotationAQueueCommand)
	{
		DoneExecutingCommand(EAbilityID::IdRotateTowards);
		return;
	}
	// Finished a rotation command that was not queued.
	OnFinishedStandaloneRotation();
}

bool ATankMaster::ApplyRotateTowardsStep(const float RemainingYawDegrees, const float DeltaSeconds)
{
	constexpr float MinRotateDeltaSeconds = KINDA_SMALL_NUMBER;
	if (DeltaSeconds < MinRotateDeltaSeconds)
	{
		return false;
	}

	const float MaximumTurnThisFrame = TurnRate * DeltaSeconds;
	const float TurnAmountDegrees = FMath::Clamp(
		RemainingYawDegrees,
		-MaximumTurnThisFrame,
		MaximumTurnThisFrame);
	FHitResult SweepHitResult;
	AddActorWorldRotation(
		FRotator(0.0f, TurnAmountDegrees, 0.0f),
		true,
		&SweepHitResult,
		ETeleportType::TeleportPhysics);
	return FMath::Abs(RemainingYawDegrees) <= MaximumTurnThisFrame;
}

void ATankMaster::OnRotateTowardsFinished()
{
}

FVector ATankMaster::GetVelocity() const
{
	// DrawUnit writes the guest's velocity to the kinematic root while pawn movement is disabled.
	const USceneComponent* const TankRoot = GetRootComponent();
	if (bM_NetTankClient && IsValid(TankRoot) && not TankRoot->IsSimulatingPhysics())
	{
		return TankRoot->GetComponentVelocity();
	}
	return Super::GetVelocity();
}

void ATankMaster::BeginPlay()
{
	bM_NetTankClient = FRTSNetRole::GetIsConnectedClient(*this);
	Super::BeginPlay();
	const bool bCopy = bM_NetTankClient;
	// A spawn point set under the terrain (or a squad grid point under a hill) starts the unit inside the landscape,
	// where it falls through the world: one trace now instead of any check later.
	// Next tick: with async physics the vehicle's physics body only takes a teleport once it exists on the physics
	// thread; a teleport from BeginPlay is lost and the body keeps falling from inside the ground.
	if (UWorld* World = GetWorld(); World && not bCopy)
	{
		TWeakObjectPtr<ATankMaster> WeakThis(this);
		World->GetTimerManager().SetTimerForNextTick([WeakThis]()
		{
			if (WeakThis.IsValid())
			{
				FRTSUnitGroundRecovery::TryLiftOutOfLandscape(*WeakThis, GetTankGroundRecoveryOriginHeight(*WeakThis),
				                                              TankMasterGroundRecovery::MinDepthBeforeLiftCm);
			}
		});
	}
	if (UWorld* World = GetWorld(); World && not bCopy)
	{
		const float Interval = 2.0f + FMath::RandRange(0.0f, 0.5f);
		World->GetTimerManager().SetTimer(TimerHandle_CheckIfUpsideDown, this, &ATankMaster::CheckIfUpsideDown,
		                                  Interval, true);
		World->GetTimerManager().SetTimer(TimerHandle_SetupMaxSpeed, this,
		                                  &ATankMaster::SetMaxSpeedOnVehicleMovementComponent,
		                                  1.0f, false);
	}
	BeginPlay_SetupNativeVehicle();
	// Wait for bp begin play to set the subtype.
	BeginPlay_SetupData();

	BeginPlay_SetupCollisionVsBuildings();
	BeginPlay_SetFactionFlagPrimitiveDataIndex();
	BeginPlay_ApplyPlayerTeamColor();

	if (not bCopy)
	{
		M_TankStartGameAction.OnBeginPlay();
	}
	if (GetIsValidRTSComponent() && RTSComponent->GetUnitType() == EAllUnitType::UNType_Tank)
	{
		CheckForUpgrades();
	}
	if (GetIsValidRTSComponent())
	{
		RTSComponent->OnUnitEnteredCombat.AddUObject(this, &ATankMaster::OnRTSComponentEnteredCombat);
	}
}

void ATankMaster::CheckForUpgrades()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	RTSComponent->OnTankInitializedLookingForUpgrades(this);
}

void ATankMaster::BeginDestroy()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle_CheckIfUpsideDown);
		World->GetTimerManager().ClearTimer(TimerHandle_SetupMaxSpeed);
		World->GetTimerManager().ClearTimer(M_TurretRangeMovementInvariantTimerHandle);
		M_TankStartGameAction.OnTankDestroyed(World);
	}
	Super::BeginDestroy();
}

void ATankMaster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Clears the crew timer, card entry, suppression and locks without enabling weapons or advancing commands.
	FinishCrewRepair(ECrewRepairStopReason::OwnerDestroyed);
	CleanupVehicleModuleBindings();
	M_MountedWeaponLockSources.Reset();
	M_MobilityRestrictions.Reset();
	Super::EndPlay(EndPlayReason);
}

void ATankMaster::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}

	// Snapshot first: the teardown below can remove behaviours before BP_OnUnitDies reads it.
	bM_DiedWhileAmmoCookingOff = bM_IsAmmoCookingOff;
	bM_DiedWhileEngineBurning = bM_IsEngineBurning;
	M_KillShotDirection = M_IncomingProjectileDirection;
	M_DiedBlastToss = M_IncomingBlastToss;
	OnUnitDies_CheckIfCarriedByAircraft();
	NoteTankDeath(DeathType);
	EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
	FinishCrewRepair(ECrewRepairStopReason::OwnerDestroyed);
	CleanupTowRelationshipsOnDeath();
	OnUnitDies_CheckForCargo(DeathType);
	// Before announcer line; announcer is set to not interrupt.
	if (not GetIsSilentDeath())
	{
		FRTS_VoiceLineHelpers::PlayUnitDeathVoiceLineOnRadio(this);
	}
	OnUnitDies_AnnouncerDeathVoiceLine();
	SetUnitDying();
	StopNetworkPawnParticipation();
	if (IsValid(RTSComponent))
	{
		RTSComponent->DeregisterFromGameState();
	}
	OnUnitDies_DisableWeapons();
	// Before bp event as the bp event may destroy the actor immediately.
	// Every death type: side skirts still on the hull blast off with the tank.
	for (UAddOnArmorPanelsComponent* const AddOnArmorPanels : TInlineComponentArray<UAddOnArmorPanelsComponent*>(this))
	{
		if (not bM_IsSwallowed)
		{
			AddOnArmorPanels->BlowOffIntactPanelsOnDeath(M_KillShotDirection);
		}
	}
	OnUnitDies_DeathBlast(DeathType);
	OnUnitDies_WreckCameraShake(DeathType);
	OnUnitDies_ThrowCrewBodies(DeathType);
	OnUnitDies_BuildCrewEscapeRequest(DeathType);
	OnUnitDies.Broadcast();
	OnUnitDies_CallBpWithWreckCapture(DeathType);
}

void ATankMaster::OnUnitDies_CallBpWithWreckCapture(const ERTSDeathType DeathType)
{
	if (bM_IsSwallowed)
	{
		EndSwallowedActor();
		return;
	}
	UWorld* World = GetWorld();
	if (M_AirCargoDeathVelocity.IsSet() && IsValid(World))
	{
		OnUnitDies_CallBpWithFallingWrecks(*World, DeathType);
		return;
	}
	if (not M_CrewEscapeRequest.IsValid() || not IsValid(World))
	{
		BP_OnUnitDies(DeathType);
		return;
	}
	// Copied first: the event may destroy this actor.
	const TSharedRef<FCrewEscapeRequest> Request = M_CrewEscapeRequest.ToSharedRef();
	TArray<TWeakObjectPtr<AActor>> SpawnedDuringDeath;
	const FDelegateHandle SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda(
		[&SpawnedDuringDeath](AActor* SpawnedActor)
		{
			SpawnedDuringDeath.Add(SpawnedActor);
		}));
	BP_OnUnitDies(DeathType);
	World->RemoveOnActorSpawnedHandler(SpawnHandle);
	// After the event: deferred spawns have finished constructing their mesh components by now.
	UVehicleCrewEscapeSubsystem::OnActorsSpawnedDuringDeath(*World, SpawnedDuringDeath, Request);
	// Not taken is normal for tanks (their wreck loads async later, pending=1); with pending=0 the death left no wreck
	// with hatches and the crew is thrown clear without one.
	FString SpawnedClassNames;
	for (const TWeakObjectPtr<AActor>& SpawnedActor : SpawnedDuringDeath)
	{
		SpawnedClassNames += SpawnedActor.IsValid() ? SpawnedActor->GetClass()->GetName() + TEXT(" ") : TEXT("gone ");
	}
	UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW bp_spawned vehicle=%s actors=%d taken=%d pending=%d classes=%s"),
	       *Request->VehicleName, SpawnedDuringDeath.Num(), Request->bConsumed ? 1 : 0,
	       Request->bWreckSpawnPending ? 1 : 0, *SpawnedClassNames);
}

void ATankMaster::OnUnitDies_CheckIfCarriedByAircraft()
{
	// Already set when the aircraft itself went down with this tank.
	const AAircraftMaster* const Carrier = Cast<AAircraftMaster>(GetAttachParentActor());
	if (not M_AirCargoDeathVelocity.IsSet() && IsValid(Carrier))
	{
		M_AirCargoDeathVelocity = Carrier->GetVelocity();
	}
}

void ATankMaster::OnUnitDies_CallBpWithFallingWrecks(UWorld& World, const ERTSDeathType DeathType)
{
	// Copied first: the event may destroy this actor.
	const FVector CarrierVelocity = M_AirCargoDeathVelocity.Get(FVector::ZeroVector);
	TArray<TWeakObjectPtr<AActor>> SpawnedDuringDeath;
	const FDelegateHandle SpawnHandle = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda(
		[&SpawnedDuringDeath](AActor* SpawnedActor)
		{
			SpawnedDuringDeath.Add(SpawnedActor);
		}));
	BP_OnUnitDies(DeathType);
	World.RemoveOnActorSpawnedHandler(SpawnHandle);
	// Wrecks of DestroyAndSpawnActors already fall, or start to when they are loaded (MakeWreckSpawnedCallback).
	for (const TWeakObjectPtr<AActor>& SpawnedActor : SpawnedDuringDeath)
	{
		if (UWreckAirFallComponent* const AirFall = UWreckAirFallComponent::AddToWreck(SpawnedActor.Get()))
		{
			AirFall->StartFall(CarrierVelocity);
		}
	}
}

void ATankMaster::CheckIfUpsideDown()
{
	const FRotator CurrentRotation = GetActorRotation();

	// Check if the actor is upside down
	if (FMath::Abs(CurrentRotation.Pitch) >= DeveloperSettings::GamePlay::Navigation::TankPitchRollConstrainAngle
		|| FMath::Abs(CurrentRotation.Roll) >= DeveloperSettings::GamePlay::Navigation::TankPitchRollConstrainAngle)
	{
		if (not bM_WasRightedSmoothly && TryRightSmoothly())
		{
			bM_WasRightedSmoothly = true;
			return;
		}
		// Teleport the actor to the correct orientation
		const FRotator CorrectedRotation = {0, CurrentRotation.Yaw, 0};
		SetActorRotation(CorrectedRotation, ETeleportType::TeleportPhysics);
	}
	bM_WasRightedSmoothly = false;
}

void ATankMaster::PostInitializeComponents()
{
	// Inits hp component and RTS component.
	Super::PostInitializeComponents();
	RTSNavCollision = FindComponentByClass<URTSNavCollision>();
	if (not IsValid(RTSNavCollision))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"RTSNavCollision",
			"ATankMaster::PostInitializeComponents");
	}
	UActorComponent* PossibleHarvesterComp = GetComponentByClass(UHarvester::StaticClass());
	if (IsValid(PossibleHarvesterComp))
	{
		M_HarvesterComponent = Cast<UHarvester>(PossibleHarvesterComp);
		if (not IsValid(M_HarvesterComponent))
		{
			RTSFunctionLibrary::ReportFailedCastError("PossibleHarvesterComp", "UHarvester",
			                                          "ATankMaster::PostInitializeComponents");
		}
	}
	UBehaviourComp* BehaviourComp = FindComponentByClass<UBehaviourComp>();
	BehaviourComponent = BehaviourComp;
	(void)GetIsValidBehaviourComponent();

	// Note that not all tanks will have one of these.
	M_VehicleFireFeedbackComponent = FindComponentByClass<UVehicleFireFeedbackComponent>();
	PostInitializeComponents_SetupVehicleFireFeedbackOptimizationLink();

	// Optional tow components; do not report errors as not every tank tows or gets towed.
	M_VehicleTowComponent = FindComponentByClass<UVehicleTowComponent>();
	M_TowedActorComponent = FindComponentByClass<UTowedActorComponent>();

	M_ShieldComponent = FindComponentByClass<UShieldComponent>();
	if (UArmorCalculation* ArmorCalculation = FindComponentByClass<UArmorCalculation>())
	{
		ArmorCalculation->SetShieldComponent(M_ShieldComponent.Get());
		ArmorCalculation->SetElectricArmorComponent(FindComponentByClass<UElectricArmorComponent>());
	}

	TArray<USceneComponent*> SceneComponents;
	GetRootComponent()->GetChildrenComponents(true, SceneComponents);
	for (const auto EachSceneComp : SceneComponents)
	{
		if (not IsValid(EachSceneComp))
		{
			continue;
		}
		EachSceneComp->SetCanEverAffectNavigation(false);
	}
}

void ATankMaster::PostInitializeComponents_SetupVehicleFireFeedbackOptimizationLink() const
{
	if (not M_VehicleFireFeedbackComponent.IsValid())
	{
		return;
	}
	UVehicleFireFeedbackComponent* VehicleFireFeedbackComponent = M_VehicleFireFeedbackComponent.Get();

	VehicleFireFeedbackComponent->SetOptimizationComponent(M_OptimizationComponent);
}

#include "RTS_Survival/Units/Tanks/TankMaster_SetTurretsToAutoEngage.inl"
void ATankMaster::EnableWeaponsAfterAircraftDrop()
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage(false);
	}
}

void ATankMaster::SetTurretsDisabled()
{
	for (const auto EachTurret : Turrets)
	{
		if (CheckTurretIsValid(EachTurret))
		{
			EachTurret->DisableTurret();
		}
	}
	for (const auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->DisableHullWeapon();
		}
	}
}

void ATankMaster::OnVehicleModuleStateChanged(const FModuleStateChange& Change)
{
	const float RemainingModuleHp = FMath::Clamp(Change.CurrentHp, 0.f, Change.MaxHp);
	const bool bIsChangeToDamagedState = Change.Cause == EModuleChangeCause::Damage
		&& Change.NewState != EVehicleModuleState::Healthy;
	switch (Change.Type)
	{
	case EVehicleModuleTypes::AddOnArmor:
		OnModuleAddOnArmorDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Tracks:
		OnModuleTracksDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Engine:
		OnModuleEngineDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Ammo:
		OnModuleAmmoDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Turret:
		OnModuleTurretDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Weapon:
		OnModuleWeaponDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Wheels:
		OnModuleWheelsDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::Transmission:
		OnModuleTransmissionDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::FuelTank:
		OnModuleFuelTankDamaged(Change, RemainingModuleHp, bIsChangeToDamagedState);
		break;
	case EVehicleModuleTypes::None:
	default:
		break;
	}

	BPOnVehicleModuleStateChanged(
		Change.Type, Change.NewState, RemainingModuleHp, Change.Cause);
}

void ATankMaster::SetupHullWeapon(UHullWeaponComponent* NewHullWeapon)
{
	HullWeapons.Add(NewHullWeapon);
	RefreshMountedModuleBehaviours();
	// Newly added hull weapons inherit an active weapon lock.
	if (IsValid(NewHullWeapon) && GetHasMountedWeaponLock())
	{
		NewHullWeapon->DisableHullWeapon();
	}
}

void ATankMaster::RemoveTurret(ACPPTurretsMaster* TurretToRemove)
{
	if (not IsValid(TurretToRemove))
	{
		return;
	}

	Turrets.RemoveSingleSwap(TurretToRemove);
}

void ATankMaster::SetFieldKitTraverseMultiplier(const float Multiplier)
{
	M_FieldKitTraverseMultiplier = Multiplier;
	for (ACPPTurretsMaster* Turret : Turrets)
	{
		if (not IsValid(Turret))
		{
			continue;
		}
		Turret->SetFieldKitTraverseMultiplier(Multiplier);
	}
}

void ATankMaster::SetupCollisionForMeshAttachedToTracks(UMeshComponent* MeshToSetup, const bool bIsHarvester) const
{
	(void)bIsHarvester;

	// Without an RTS component the mesh is set up as that of the first AI player, as it always was.
	int32 OwningPlayer = RTSPlayers::FirstAIPlayer;
	if (GetIsValidRTSComponent())
	{
		OwningPlayer = RTSComponent->GetOwningPlayer();
	}
	FRTS_CollisionSetup::SetupTrackAttachedMeshCollision(MeshToSetup, OwningPlayer);
}

bool ATankMaster::GetIsValidBehaviourComponent() const
{
	if (not IsValid(BehaviourComponent))
	{
		RTSFunctionLibrary::ReportError("Invalid Behaviour Component on unit: " + GetName() +
			"\n ATankMaster::GetIsValidBehaviourComponent");
		return false;
	}
	return true;
}

void ATankMaster::ApplyMovementBehaviours()
{
	if (not GetIsValidBehaviourComponent())
	{
		return;
	}

	for (const TSubclassOf<UBehaviour>& MovementBehaviourClass : OnMovementBehaviour)
	{
		if (MovementBehaviourClass)
		{
			BehaviourComponent->AddBehaviour(MovementBehaviourClass);
		}
	}
}

void ATankMaster::RemoveMovementBehaviours()
{
	if (not GetIsValidBehaviourComponent())
	{
		return;
	}

	for (const TSubclassOf<UBehaviour>& MovementBehaviourClass : OnMovementBehaviour)
	{
		if (MovementBehaviourClass)
		{
			BehaviourComponent->RemoveBehaviour(MovementBehaviourClass);
		}
	}
}

void ATankMaster::OnUnitIdleAndNoNewCommands()
{
	// Important; calls the delegate in base ICommands.
	Super::OnUnitIdleAndNoNewCommands();
	const bool bAlwaysFinalRotate = GetForceFinalRotationRegardlessOfReverse();
	if (not bWasLastMovementReverse || bAlwaysFinalRotate)
	{
		// We finished our chain of commands and ended in a non-reverse movement; rotate towards the movement direction.
		RotateTowardsFinalMovementRotation();
		return;
	}
	// In this case we have finished the chain of commands with possibly a movement command at the end, however,
	// this command ended in a reverse movement and thus we do not want the vehicle to rotate; reset.
	ResetRotateTowardsFinalMovementRotation();
}

void ATankMaster::ExecuteStopCommand()
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage(false);
	}
}

void ATankMaster::ClearShieldComponentCache(const UShieldComponent* ShieldComponent)
{
	if (M_ShieldComponent.Get() != ShieldComponent)
	{
		return;
	}

	M_ShieldComponent = nullptr;
}

void ATankMaster::OnCommandExecutionStarting(const EAbilityID AbilityStarting)
{
	if (M_TurretRangePursuit.Status == ETurretRangePursuitStatus::None)
	{
		return;
	}

	const bool bIsMovementHandoff = AbilityStarting == EAbilityID::IdMove ||
		AbilityStarting == EAbilityID::IdReverseMove;
	EndTurretRangeMovement(
		bIsMovementHandoff
			? ETurretRangeMovementEndMode::MovementHandoff
			: ETurretRangeMovementEndMode::FullStop);
}

void ATankMaster::ExecuteMoveCommand(const FVector MoveToLocation)
{
	ApplyMovementBehaviours();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage(true);
	}
	// Movement logic specific to child classes.
}

void ATankMaster::ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand)
{
	M_RotateToDirection = RotateToRotator;
	bM_NeedToTurnTowardsTarget = true;
	bM_IsRotationAQueueCommand = IsQueueCommand;
}

void ATankMaster::TerminateRotateTowardsCommand()
{
	Super::TerminateRotateTowardsCommand();
	bM_NeedToTurnTowardsTarget = false;
	bM_IsRotationAQueueCommand = false;
	OnRotateTowardsFinished();
}

bool ATankMaster::GetHasHarvesterComponent() const
{
	return IsValid(M_HarvesterComponent);
}

UHarvester* ATankMaster::GetIsHarvester()
{
	if (IsValid(M_HarvesterComponent))
	{
		return M_HarvesterComponent;
	}
	return nullptr;
}

void ATankMaster::ExecuteHarvestResourceCommand(ACPPResourceMaster* TargetResource)
{
	if (not IsValid(M_HarvesterComponent) || not GetIsValidAIController())
	{
		RTSFunctionLibrary::ReportError(
			"Harvester component OR AI CONTROLLER is not valid while trying to harvest resource!"
			"\n At function: ATankMaster::ExecuteHarvestResourceCommand"
			"\n For tank: " + GetName());
		DoneExecutingCommand(EAbilityID::IdHarvestResource);
		return;
	}
	UResourceComponent* ResourceComponentOfTarget = nullptr;
	if (IsValid(TargetResource))
	{
		ResourceComponentOfTarget = TargetResource->GetResourceComponent();
	}

	// reset previous targets
	if (GetIsValidRTSNavCollision())
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	// note that overlap evasion is disabled in the derived tracked tank class.
	AITankController->SetHarvesterMoveBlockDetectionSuppressed(true);
	M_HarvesterComponent->ExecuteHarvestResourceCommand(ResourceComponentOfTarget);
}

void ATankMaster::TerminateHarvestResourceCommand()
{
	if (not IsValid(M_HarvesterComponent) || not GetIsValidAIController())
	{
		RTSFunctionLibrary::ReportError(
			"Harvester component is not valid OR INVALID AICONTROLLER while trying to terminate harvest resource!"
			"\n At function: ATankMaster::TerminateHarvestResourceCommand"
			"\n For tank: " + GetName());

		return;
	}
	M_HarvesterComponent->TerminateHarvestCommand();

	// note that overlap evasion is re-enabled in the derived tracked tank class.
	AITankController->SetHarvesterMoveBlockDetectionSuppressed(false);
	StopBehaviourTree();
	if (IsValid(GetAIController()))
	{
		AITankController->StopMovement();
	}
}

void ATankMaster::ExecuteScavengeObject(AActor* TargetObject)
{
	UHarvesterScavengeComponent* const ScavengeComponent = FindComponentByClass<UHarvesterScavengeComponent>();
	AScavengeableObject* const ScavengeObject = Cast<AScavengeableObject>(TargetObject);
	if (not IsValid(ScavengeComponent) || not ScavengeComponent->GetCanScavengeObject(ScavengeObject)
		|| not GetIsValidAIController())
	{
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	// Same movement setup as a harvest order (ExecuteHarvestResourceCommand).
	if (GetIsValidRTSNavCollision())
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	AITankController->SetHarvesterMoveBlockDetectionSuppressed(true);
	ScavengeComponent->ExecuteScavengeCommand(ScavengeObject);
}

void ATankMaster::TerminateScavengeObject()
{
	if (UHarvesterScavengeComponent* const ScavengeComponent = FindComponentByClass<UHarvesterScavengeComponent>())
	{
		ScavengeComponent->TerminateScavengeCommand();
	}
	if (IsValid(AITankController))
	{
		AITankController->SetHarvesterMoveBlockDetectionSuppressed(false);
	}
}

void ATankMaster::ExecuteReturnCargoCommand(AActor* PlayerChosenDropOffActor)
{
	if (IsValid(M_HarvesterComponent))
	{
		M_HarvesterComponent->ExecuteReturnCargoCommand(PlayerChosenDropOffActor);
	}
	else
	{
		RTSFunctionLibrary::ReportError("Harvester component is not valid while trying to Return Cargo!"
			"\n At function: ATankMaster::ExecuteReturnCargoCommand"
			"\n For tank: " + GetName());
	}
}

void ATankMaster::TerminateReturnCargoCommand()
{
	Super::TerminateReturnCargoCommand();
	TerminateHarvestResourceCommand();
}

void ATankMaster::ExecuteExitCargoCommand()
{
	// Release the gun and its crew together before unloading any remaining passengers.
	ExecuteExitCargoCommand_DetachTowedTeamWeapon();

	UCargo* const CargoComponent = FindComponentByClass<UCargo>();
	if (not IsValid(CargoComponent))
	{
		DoneExecutingCommand(EAbilityID::IdExitCargo);
		return;
	}

	CargoComponent->ExitAllSquads();
	DoneExecutingCommand(EAbilityID::IdExitCargo);
}

void ATankMaster::ExecuteExitCargoCommand_DetachTowedTeamWeapon()
{
	if (not GetIsValidVehicleTowComponentNoReport() || M_VehicleTowComponent->IsTowFree() ||
		M_VehicleTowComponent->GetCurrentTowSubtype() != ETowedActorTarget::TowTeamWeapon)
	{
		return;
	}

	ATeamWeapon* const TeamWeaponActor = Cast<ATeamWeapon>(M_VehicleTowComponent->GetTowedActor());
	if (not IsValid(TeamWeaponActor))
	{
		return;
	}

	ATeamWeaponController* const TeamWeaponController = TeamWeaponActor->GetTeamWeaponController();
	if (not IsValid(TeamWeaponController))
	{
		return;
	}

	ExecuteDetachTowCommand_DetachTowedTeamWeapon(TeamWeaponController);
}

void ATankMaster::OnResourceStorageChanged(int32 PercentageResourcesLeft, const ERTSResourceType ResourceType)
{
	if (IsValid(M_HarvesterComponent))
	{
		OnResourceStorageChangedBP(PercentageResourcesLeft, ResourceType);
	}
}

void ATankMaster::OnResourceStorageEmpty()
{
	return;
}

void ATankMaster::SetUnitToIdleSpecificLogic()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	for (const auto EachTurret : Turrets)
	{
		if (CheckTurretIsValid(EachTurret))
		{
			// Try to target the last actor if it is still in range.
			EachTurret->SetAutoEngageTargets(true);
		}
	}
}

void ATankMaster::TerminateAttackCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	for (const auto EachTurret : Turrets)
	{
		if (CheckTurretIsValid(EachTurret))
		{
			// Try to target the last actor if it is still in range.
			EachTurret->SetAutoEngageTargets(true);
		}
	}
	EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
}

void ATankMaster::TerminateMoveCommand()
{
	Super::TerminateMoveCommand();
	RemoveMovementBehaviours();
}

void ATankMaster::ExecuteReverseCommand(const FVector ReverseToLocation)
{
	ApplyMovementBehaviours();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetTurretsToAutoEngage(true);
	}
}

void ATankMaster::TerminateReverseCommand()
{
	Super::TerminateReverseCommand();
	RemoveMovementBehaviours();
}

void ATankMaster::TerminateAttackGroundCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
	bM_AttackGroundActive = false;
	M_AttackGroundLocation = FVector::ZeroVector;
	SetTurretsToAutoEngage(false);
}

void ATankMaster::ExecuteAimAbilityCommand(const FVector TargetLocation, const EAimAbilityType AimAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, this);
	if (not IsValid(AimAbilityComponent))
	{
		DoneExecutingCommand(EAbilityID::IdAimAbility);
		return;
	}

	AimAbilityComponent->ExecuteAimAbility(TargetLocation);
}

void ATankMaster::TerminateAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
	UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, this);
	if (not IsValid(AimAbilityComponent))
	{
		return;
	}

	AimAbilityComponent->TerminateAimAbility();
}

void ATankMaster::ExecuteAttachedWeaponAbilityCommand(
	const FVector TargetLocation, const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UAttachedWeaponAbilityComponent* AbilityComponent = FAbilityHelpers::GetAttachedWeaponAbilityComponent(
		AttachedWeaponAbilityType, this);
	if (not IsValid(AbilityComponent))
	{
		DoneExecutingCommand(EAbilityID::IdAttachedWeapon);
		return;
	}

	AbilityComponent->ExecuteAttachedWeaponAbility(TargetLocation);
	DoneExecutingCommand(EAbilityID::IdAttachedWeapon);
}

void ATankMaster::TerminateAttachedWeaponAbilityCommand(
	const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
}

void ATankMaster::ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType)
{
	BP_ExecuteTurretSwapCommand(TurretSwapAbilityType);

	UTurretSwapComp* TurretSwapComp = FAbilityHelpers::GetTurretSwapAbilityComponent(TurretSwapAbilityType, this);
	if (not IsValid(TurretSwapComp))
	{
		DoneExecutingCommand(EAbilityID::IdSwapTurret);
		return;
	}

	TurretSwapComp->ExecuteTurretSwap();
}

void ATankMaster::TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType)
{
	BP_TerminateTurretSwapCommand(TurretSwapAbilityType);

	UTurretSwapComp* TurretSwapComp = FAbilityHelpers::GetTurretSwapAbilityComponent(TurretSwapAbilityType, this);
	if (not IsValid(TurretSwapComp))
	{
		return;
	}

	TurretSwapComp->TerminateTurretSwap();
}

void ATankMaster::ExecuteCancelAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
	UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, this);
	if (IsValid(AimAbilityComponent))
	{
		AimAbilityComponent->ExecuteCancelAimAbility();
	}

	if (GetIsValidAIController())
	{
		AITankController->StopMovement();
	}
	DoneExecutingCommand(EAbilityID::IdCancelAimAbility);
}

void ATankMaster::TerminateCancelAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
}

void ATankMaster::StopBehaviourTree()
{
	if (GetIsValidAIController())
	{
		AITankController->StopBehaviourTreeAI();
	}
}

void ATankMaster::OnFinishedStandaloneRotation()
{
	return;
}

void ATankMaster::StopRotating()
{
	bM_NeedToTurnTowardsTarget = false;
	bM_IsRotationAQueueCommand = false;
}

int ATankMaster::GetOwningPlayer()
{
	if (IsValid(RTSComponent))
	{
		return RTSComponent->GetOwningPlayer();
	}
	RTSFunctionLibrary::ReportError("RTSComponent is not valid"
		"\n At function: ATankMaster::GetOwningPlayer"
		"\n For tank: " + GetName());
	return 1;
}

void ATankMaster::OnTurretOutOfRange(
	const FVector TargetLocation,
	ACPPTurretsMaster* CallingTurret)
{
	HandleMountedWeaponOutOfRange(
		TargetLocation,
		CallingTurret,
		IsValid(CallingTurret) ? CallingTurret->GetCurrentTargetActor() : nullptr);
}

void ATankMaster::OnTurretInRange(ACPPTurretsMaster* CallingTurret)
{
	HandleMountedWeaponInRange(CallingTurret);
}

void ATankMaster::OnHullWeaponOutOfRange(
	const FVector TargetLocation,
	UHullWeaponComponent* CallingHullWeapon)
{
	HandleMountedWeaponOutOfRange(
		TargetLocation,
		CallingHullWeapon,
		IsValid(CallingHullWeapon) ? CallingHullWeapon->GetCurrentTargetActor() : nullptr);
}

void ATankMaster::OnHullWeaponInRange(UHullWeaponComponent* CallingHullWeapon)
{
	HandleMountedWeaponInRange(CallingHullWeapon);
}

void ATankMaster::OnCancelMovementToGetInRangeOfTurret()
{
	if (GetIsValidRTSNavCollision())
	{
		RTSNavCollision->EnableAffectNavmesh(true);
	}
}

void ATankMaster::OnMountedWeaponTargetDestroyed(ACPPTurretsMaster* CallingTurret,
                                                 UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor,
                                                 const bool bWasDestroyedByOwnWeapons)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UObject* const CallingWeapon = IsValid(CallingTurret)
		                               ? static_cast<UObject*>(CallingTurret)
		                               : static_cast<UObject*>(CallingHullWeapon);
	if (GetDoesWeaponOwnCurrentPursuit(CallingWeapon))
	{
		EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
	}
	if (CallingTurret)
	{
		OnTurretKilledActor(CallingTurret, DestroyedActor);
	}
	else if (CallingHullWeapon)
	{
		OnHullWeaponKilledActor(CallingHullWeapon, DestroyedActor);
	}
	if (bWasDestroyedByOwnWeapons)
	{
		OnTankKilledAnyActor(DestroyedActor);
	}
}

void ATankMaster::OnFireWeapon(ACPPTurretsMaster* CallingTurret)
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	RTSComponent->SetUnitInCombat(true);
	if (bM_ReportsDugInContact && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		if (UDugInContactWarningSubsystem* ContactWarning = UDugInContactWarningSubsystem::Get(this))
		{
			const AActor* TargetActor = IsValid(CallingTurret) ? CallingTurret->GetCurrentTargetActor() : nullptr;
			ContactWarning->OnWatchedTankFired(this, TargetActor);
		}
	}
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	M_SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::Fire, GetActorLocation(), false);
}

void ATankMaster::OnRTSComponentEnteredCombat()
{
	// Unarmed vehicles (trucks, harvesters) that are shot at have no attack to call.
	if (Turrets.IsEmpty() && HullWeapons.IsEmpty())
	{
		return;
	}
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	M_SpatialVoiceLinePlayer->OnOwnerEnteredCombat(GetActorLocation());
}

void ATankMaster::OnProjectileHit(const bool bBounced)
{
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	if (bBounced)
	{
		M_SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::ShotBounced, GetActorLocation(), false);
	}
	else
	{
		M_SpatialVoiceLinePlayer->PlaySpatialVoiceLine(ERTSVoiceLine::ShotConnected, GetActorLocation(), false);
	}
}

void ATankMaster::OnTankKilledAnyActor(AActor* KilledActor)
{
	UEnemyAceComponent::NotifyTankKilledActor(*this, KilledActor);
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && GetIsValidRTSComponent()
		&& not FRTSPlayerStates::IsLocalPlayer(this, RTSComponent->GetOwningPlayer()))
	{
		FRTSNetEventNotes::NotePlayerNotice(uint8(RTSComponent->GetOwningPlayer()), ERTSNetNoticeKind::Spatial,
			uint8(ERTSVoiceLine::EnemyDestroyed), this);
		return;
	}
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	if (GetIsSelected())
	{
		// If selected; Queue the voice line to play over radio.
		M_SpatialVoiceLinePlayer->PlayVoiceLineOverRadio(ERTSVoiceLine::EnemyDestroyed, false, true);
	}
	else
	{
		// If not selected; play the voice line spatial. Stop any other spatial audio.
		M_SpatialVoiceLinePlayer->ForcePlaySpatialVoiceLine(ERTSVoiceLine::EnemyDestroyed, GetActorLocation());
	}
}

FRotator ATankMaster::GetOwnerRotation() const
{
	if (IsValid(GetTankMesh()))
	{
		return GetTankMesh()->GetComponentRotation();
	}
	return FRotator::ZeroRotator;
}

bool ATankMaster::CheckTurretIsValid(ACPPTurretsMaster* TurretToCheck) const
{
	if (IsValid(TurretToCheck))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Turret is null!"
		"\n In function: ATankMaster::CheckTurretIsValid");
	return false;
}

bool ATankMaster::GetIsValidAIController()
{
	if (IsValid(AITankController))
	{
		return true;
	}
	return RepairAIControllerReference();
}

void ATankMaster::BeginPlay_SetupData()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	URTSComponent* RTSComp = GetRTSComponent();
	if (RTSComp->GetUnitType() == EAllUnitType::UNType_Nomadic)
	{
		const ENomadicSubtype NomadicSubtype = RTSComp->GetSubtypeAsNomadicSubtype();
		const FNomadicData MyNomadicData = URTSBlueprintFunctionLibrary::BP_GetNomadicDataOfPlayer(
			RTSComp->GetOwningPlayer(), NomadicSubtype, this);
		InitAbilityArray(MyNomadicData.Abilities);
		BeginPlay_SetupData_Resistances(MyNomadicData.Vehicle_ResistancesAndDamageMlt, MyNomadicData.MaxHealthVehicle);
	}
	else
	{
		const ETankSubtype TankSubtype = RTSComp->GetSubtypeAsTankSubtype();
		const FTankData MyTankData = URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(
			RTSComp->GetOwningPlayer(), TankSubtype, this);
		InitAbilityArray(MyTankData.Abilities);
		BeginPlay_SetupData_Resistances(MyTankData.ResistancesAndDamageMlt, MyTankData.MaxHealth);
	}
}

void ATankMaster::BeginPlay_SetupData_Resistances(const FResistanceAndDamageReductionData& ResistanceData,
                                                  const float MaxHealth) const
{
	if (not GetIsValidHealthComponent())
	{
		return;
	}
	HealthComponent->InitHealthAndResistance(ResistanceData, MaxHealth);
}

bool ATankMaster::GetIsValidSpatialVoiceLinePlayer() const
{
	if (IsValid(M_SpatialVoiceLinePlayer))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Invalid spatial voice line player on unit: " + GetName() +
		"\n ATankMaster::GetIsValidSpatialVoiceLinePlayer");
	return false;
}

EAnnouncerVoiceLineType ATankMaster::OverrideAnnouncerDeathVoiceLine(const EAnnouncerVoiceLineType OriginalLine) const
{
	// Simply use the original selected by the helper.
	return OriginalLine;
}

bool ATankMaster::GetIsValidOptimizationComponent() const
{
	if (IsValid(M_OptimizationComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_OptimizationComponent",
	                                                      "ATankMaster::GetIsValidOptimizationComponent");
	return false;
}

void ATankMaster::SetUnitOptimizationEnabled(const bool bEnable)
{
	if (not GetIsValidOptimizationComponent())
	{
		return;
	}
	M_OptimizationComponent->SetOptimizationEnabled(bEnable);
}

bool ATankMaster::GetCanThrowCrewOnDeath() const
{
	// A vehicle that is set to have no crew also throws no bodies.
	return not (bM_OverrideCrewEscapeSizeClass && M_CrewEscapeSizeClassOverride == ECrewEscapeSizeClass::None);
}

ECrewEscapeSizeClass ATankMaster::GetCrewEscapeSizeClass() const
{
	if (not IsValid(RTSComponent) || RTSComponent->GetUnitType() != EAllUnitType::UNType_Tank)
	{
		return ECrewEscapeSizeClass::None;
	}
	if (bM_OverrideCrewEscapeSizeClass)
	{
		return M_CrewEscapeSizeClassOverride;
	}
	return CrewEscapeTypes::GetCrewEscapeSizeClass(RTSComponent->GetSubtypeAsTankSubtype());
}

bool ATankMaster::GetIsSovietCrew() const
{
	return IsValid(RTSComponent) && Global_GetIsSovietTank(RTSComponent->GetSubtypeAsTankSubtype());
}

void ATankMaster::OnUnitDies_BuildCrewEscapeRequest(const ERTSDeathType DeathType)
{
	M_CrewEscapeRequest.Reset();
	if (M_AirCargoDeathVelocity.IsSet())
	{
		// The hatches are high up in the air: nobody climbs out of this one.
		UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW skip vehicle=%s reason=air_cargo"), *GetName());
		return;
	}
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const bool bCanEscape = DeathType != ERTSDeathType::Scavenging && GetCanThrowCrewOnDeath()
		&& Settings->bEnabled && IsValid(RTSComponent);
	if (not bCanEscape)
	{
		UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW skip vehicle=%s death=%d can_throw_crew=%d enabled=%d"), *GetName(),
		       static_cast<int32>(DeathType), GetCanThrowCrewOnDeath() ? 1 : 0, Settings->bEnabled ? 1 : 0);
		return;
	}
	const ECrewEscapeSizeClass SizeClass = GetCrewEscapeSizeClass();
	if (SizeClass == ECrewEscapeSizeClass::None)
	{
		UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW skip vehicle=%s reason=no_size_class"), *GetName());
		return;
	}
	const TSharedPtr<FCrewEscapeRequest> Request = MakeShared<FCrewEscapeRequest>();
	Request->SizeClass = SizeClass;
	const bool bFuelExploded = bM_DiedWhileEngineBurning && M_EngineFireDeathSettings.bExplodeFuelOnEngineFireDeath;
	Request->DeathKind = bM_DiedWhileAmmoCookingOff
		                     ? ECrewEscapeDeathKind::AmmoCookOff
		                     : bFuelExploded
		                     ? ECrewEscapeDeathKind::FuelExplosion
		                     : ECrewEscapeDeathKind::Regular;
	Request->bTurretThrown = (bM_DiedWhileAmmoCookingOff && M_TurretTossSettings.bTossTurretOnCookOffDeath)
		|| M_DiedBlastToss.GetIsSet();
	Request->bIsSovietCrew = GetIsSovietCrew();
	Request->OwningPlayer = RTSComponent->GetOwningPlayer();
	Request->bIsSeen = OnUnitDies_GetIsSeen();
	UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW seen vehicle=%s seen=%d hidden=%d optimizer=%d in_fov=%d"), *GetName(),
	       Request->bIsSeen ? 1 : 0, IsHidden() ? 1 : 0, IsValid(M_OptimizationComponent) ? 1 : 0,
	       IsValid(M_OptimizationComponent) && M_OptimizationComponent->GetIsInFOV() ? 1 : 0);
	// Only tanks store a tank subtype; nomadic trucks store theirs in the same field.
	Request->TankSubtype = RTSComponent->GetUnitType() == EAllUnitType::UNType_Tank
		                       ? RTSComponent->GetSubtypeAsTankSubtype()
		                       : ETankSubtype::Tank_None;
	Request->VehicleName = GetName();
	Request->VehicleTransform = GetActorTransform();
	// Chassis outline in the yaw-only frame, for deaths that leave no wreck (the crew is thrown clear of it).
	const USkeletalMeshComponent* ChassisMesh = GetTankMesh();
	if (IsValid(ChassisMesh))
	{
		const FTransform YawFrame(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation());
		Request->VehicleFootprintBox = ChassisMesh->CalcBounds(
			ChassisMesh->GetComponentTransform().GetRelativeTransform(YawFrame)).GetBox();
	}
	M_CrewEscapeRequest = Request;
}

void ATankMaster::OnUnitDies_WreckCameraShake(const ERTSDeathType DeathType) const
{
	// Scavenged wrecks are taken apart; a nomadic vehicle deployed as a building dies as one. Trains do blow up.
	if (DeathType == ERTSDeathType::Scavenging || (not GetCanThrowCrewOnDeath() && not IsA<ATrainUnit>()))
	{
		return;
	}
	URTSVehicleWreckShakeSubsystem::RequestWreckShakeForTank(*this);
}

bool ATankMaster::OnUnitDies_GetIsSeen() const
{
	if (not GetDefault<URTSRagdollSettings>()->bSkipUnseenVehicles)
	{
		return true;
	}
	return not IsHidden() && GetIsValidOptimizationComponent() && M_OptimizationComponent->GetIsInFOV();
}

void ATankMaster::OnUnitDies_DeathBlast(const ERTSDeathType DeathType)
{
	// Scavenged wrecks are taken apart, not blown up; a nomadic vehicle deployed as a building dies as one.
	if (DeathType == ERTSDeathType::Scavenging || not GetCanThrowCrewOnDeath())
	{
		return;
	}
	// Gameplay, so also when nobody sees it; only the knocked-down soldiers' clips depend on being on screen.
	const bool bExplosiveDeath = bM_DiedWhileAmmoCookingOff ||
		(bM_DiedWhileEngineBurning && M_EngineFireDeathSettings.bExplodeFuelOnEngineFireDeath);
	FVehicleDeathBlast::Explode(*this, bExplosiveDeath);
	if (IsValid(DeathBlastVariant.ExtraExplosion))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DeathBlastVariant.ExtraExplosion, GetActorLocation(),
		                                               FRotator::ZeroRotator,
		                                               FVector(DeathBlastVariant.ExtraExplosionScale));
	}
}

void ATankMaster::OnUnitDies_ThrowCrewBodies(const ERTSDeathType DeathType) const
{
	const UWorld* World = GetWorld();
	URTSRagdollSubsystem* RagdollSubsystem = IsValid(World) ? World->GetSubsystem<URTSRagdollSubsystem>() : nullptr;
	if (DeathType == ERTSDeathType::Scavenging || not GetCanThrowCrewOnDeath() || not IsValid(RagdollSubsystem)
		|| not IsValid(RTSComponent) || not OnUnitDies_GetIsSeen())
	{
		return;
	}
	FVector BoundsOrigin;
	FVector BoundsExtent;
	GetActorBounds(true, BoundsOrigin, BoundsExtent);
	FRTSCrewBodyRequest Request;
	Request.TopCentre = FVector(BoundsOrigin.X, BoundsOrigin.Y, BoundsOrigin.Z + BoundsExtent.Z);
	Request.SpreadRadius = FMath::Min(BoundsExtent.X, BoundsExtent.Y) * 0.5f;
	// The player's side fields Scavengers as crew, the enemy Mosin soldiers.
	const auto* const Seats = FRTSPlayers::HasMatchRoles() ? URTSPlayerStatesSubsystem::Match(GetWorld()) : nullptr;
	Request.Side = FRTSMatchSlots::GermanCrew(Seats, RTSComponent->GetOwningPlayer()) ? ERTSCrewSide::German : ERTSCrewSide::Soviet;
	Request.bIsCookOff = bM_DiedWhileAmmoCookingOff;
	RagdollSubsystem->RequestCrewBodies(Request);
}

void ATankMaster::OnUnitDies_CheckForCargo(const ERTSDeathType DeathType) const
{
	UCargo* CargoComp = FindComponentByClass<UCargo>();
	if (not IsValid(CargoComp))
	{
		return;
	}
	CargoComp->OnOwnerDies(DeathType);
}

void ATankMaster::OnUnitDies_AnnouncerDeathVoiceLine() const
{
	if (not IsValid(PlayerController) || not IsValid(RTSComponent))
	{
		return;
	}
	if (not FRTSPlayerStates::IsLocalPlayer(this, RTSComponent->GetOwningPlayer()))
	{
		return;
	}
	const ETankSubtype TankSubtype = RTSComponent->GetSubtypeAsTankSubtype();
	EAnnouncerVoiceLineType DeathVoiceLine = FRTS_VoiceLineHelpers::GetDeathVoiceLineForTank(TankSubtype);
	DeathVoiceLine = OverrideAnnouncerDeathVoiceLine(DeathVoiceLine);
	if (DeathVoiceLine == EAnnouncerVoiceLineType::None)
	{
		// Nobody mourns a creature of the Purple Death.
		return;
	}
	PlayerController->PlayAnnouncerVoiceLine(DeathVoiceLine, true, false);
}

bool ATankMaster::RepairAIControllerReference()
{
	// A client holds no AI controllers and the engine spawns none there: nothing to repair.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	AController* MyController = GetController();
	if (IsValid(MyController))
	{
		if (AAITankMaster* AIController = Cast<AAITankMaster>(MyController))
		{
			SetAIController(AIController);
		}
		else
		{
			RTSFunctionLibrary::ReportFailedCastError("Controller", "AAITankMaster",
			                                          "ATankMaster::RepairAIControllerReference");
			return false;
		}
	}
	else
	{
		SpawnDefaultController();
		AController* SpawnedController = GetController();
		if (AAITankMaster* AIController = Cast<AAITankMaster>(SpawnedController))
		{
			SetAIController(AIController);
		}
		else
		{
			RTSFunctionLibrary::ReportFailedCastError("SpawnedController", "AITankMaster",
			                                          "ATankMaster::RepairAIControllerReference");
			return false;
		}
	}
	return true;
}

bool ATankMaster::GetCanTurretTakeControl() const
{
	const bool bIsIdle = UnitCommandData->GetCurrentlyActiveCommandType() == EAbilityID::IdIdle;
	const EAbilityID ActiveAbility = UnitCommandData->GetCurrentlyActiveCommandType();
	return ActiveAbility == EAbilityID::IdAttack ||
		ActiveAbility == EAbilityID::IdAttackGround ||
		bIsIdle;
}

bool ATankMaster::GetDoesWeaponOwnCurrentPursuit(const UObject* CallingWeapon) const
{
	return IsValid(CallingWeapon) &&
		M_TurretRangePursuit.Status != ETurretRangePursuitStatus::None &&
		M_TurretRangePursuit.OwningWeapon.Get() == CallingWeapon;
}

void ATankMaster::HandleMountedWeaponOutOfRange(
	const FVector& TargetLocation,
	UObject* CallingWeapon,
	AActor* TargetActor)
{
	UWorld* const World = GetWorld();
	const bool bCanIssueMovement = GetIsValidAIController() && IsValid(World) && IsValid(CallingWeapon);
	if (not bCanIssueMovement)
	{
		return;
	}
	if (GetIsAnchoredInPlace())
	{
		HandleMountedWeaponOutOfRangeWhileAnchored(CallingWeapon);
		return;
	}
	if (not GetCanTurretTakeControl())
	{
		if (GetDoesWeaponOwnCurrentPursuit(CallingWeapon))
		{
			EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
		}
		return;
	}

	const double CurrentTimeSeconds = World->GetTimeSeconds();
	if (M_TurretRangePursuit.Status == ETurretRangePursuitStatus::FailureBackoff &&
		CurrentTimeSeconds < M_TurretRangePursuit.RetryNotBeforeTimeSeconds)
	{
		return;
	}
	if (M_TurretRangePursuit.Status == ETurretRangePursuitStatus::Active &&
		not GetDoesWeaponOwnCurrentPursuit(CallingWeapon))
	{
		return;
	}

	const double TimeSinceLastRequestSeconds =
		CurrentTimeSeconds - M_TurretRangePursuit.LastRequestTimeSeconds;
	const bool bElapsedEnoughTime = M_TurretRangePursuit.Status != ETurretRangePursuitStatus::Active ||
		TimeSinceLastRequestSeconds >=
		DeveloperSettings::GamePlay::Turret::MoveToTargetReissueElapsedSeconds;
	if (not bElapsedEnoughTime)
	{
		return;
	}

	BeginTurretRangeMovementRequest(TargetLocation, CallingWeapon, TargetActor, CurrentTimeSeconds);
}

void ATankMaster::HandleMountedWeaponOutOfRangeWhileAnchored(UObject* CallingWeapon)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (GetDoesWeaponOwnCurrentPursuit(CallingWeapon))
	{
		EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
	}
	const EAbilityID ActiveAbility = UnitCommandData->GetCurrentlyActiveCommandType();
	const bool bIsOrderedToAttack = ActiveAbility == EAbilityID::IdAttack ||
		ActiveAbility == EAbilityID::IdAttackGround;
	// Another turret may still reach the target; the order stands as long as one of them can fire on it.
	if (not bIsOrderedToAttack || GetIsAnyTurretInRangeOfTarget())
	{
		return;
	}
	// Ending the order idles the vehicle, which sets the turrets to auto-engage targets within their range.
	DoneExecutingCommand(ActiveAbility);
	// Terminating an attack only frees the turrets; hull weapons would stay on the target they cannot reach.
	for (const auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->SetAutoEngageTargets(false);
		}
	}
}

bool ATankMaster::GetIsAnyTurretInRangeOfTarget() const
{
	for (const auto EachTurret : Turrets)
	{
		if (IsValid(EachTurret) && EachTurret->BGetIsInRangeOfTarget())
		{
			return true;
		}
	}
	return false;
}

void ATankMaster::HandleMountedWeaponInRange(UObject* CallingWeapon)
{
	if (not GetDoesWeaponOwnCurrentPursuit(CallingWeapon))
	{
		return;
	}
	EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
}

void ATankMaster::BeginTurretRangeMovementRequest(
	const FVector& TargetLocation,
	UObject* CallingWeapon,
	AActor* TargetActor,
	const double CurrentTimeSeconds)
{
	if (not IsValid(CallingWeapon) || not GetIsValidAIController())
	{
		return;
	}

	AITankController->ClearTurretRangeMovementRequestOwnership(M_TurretRangePursuit.RequestSerial);
	++M_TurretRangePursuitSerialCounter;
	if (M_TurretRangePursuitSerialCounter == 0)
	{
		++M_TurretRangePursuitSerialCounter;
	}

	M_TurretRangePursuit.Status = ETurretRangePursuitStatus::Active;
	M_TurretRangePursuit.RequestSerial = M_TurretRangePursuitSerialCounter;
	M_TurretRangePursuit.OwningWeapon = CallingWeapon;
	M_TurretRangePursuit.TargetActor = TargetActor;
	M_TurretRangePursuit.TargetLocation = TargetLocation;
	M_TurretRangePursuit.LastRequestTimeSeconds = CurrentTimeSeconds;
	M_TurretRangePursuit.RetryNotBeforeTimeSeconds = 0.0;

	StartTurretRangeMovementInvariantMonitoring();
	if (GetIsValidRTSNavCollision())
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	AITankController->IssueTurretRangeMovementRequest(
		TargetLocation,
		M_TurretRangePursuit.RequestSerial);
}

void ATankMaster::OnTurretRangeMovementRequestFinished(
	const uint64 TurretRangePursuitSerial,
	const EPathFollowingResult::Type MovementResultCode)
{
	const bool bOwnsResult = M_TurretRangePursuit.Status == ETurretRangePursuitStatus::Active &&
		M_TurretRangePursuit.RequestSerial == TurretRangePursuitSerial;
	if (not bOwnsResult)
	{
		return;
	}

	const ETurretRangePursuitStatus NextStatus = MovementResultCode == EPathFollowingResult::Success
		                                                  ? ETurretRangePursuitStatus::None
		                                                  : ETurretRangePursuitStatus::FailureBackoff;
	EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop, NextStatus);
}

void ATankMaster::EndTurretRangeMovement(
	const ETurretRangeMovementEndMode EndMode,
	const ETurretRangePursuitStatus NextStatus)
{
	if (M_TurretRangePursuit.Status == ETurretRangePursuitStatus::None)
	{
		return;
	}

	const FTankTurretRangePursuitState PreviousPursuit = M_TurretRangePursuit;
	const bool bWasActivelyMoving = PreviousPursuit.Status == ETurretRangePursuitStatus::Active;
	if (GetIsValidAIController())
	{
		AITankController->ClearTurretRangeMovementRequestOwnership(PreviousPursuit.RequestSerial);
	}
	StopTurretRangeMovementInvariantMonitoring();
	M_TurretRangePursuit = FTankTurretRangePursuitState();

	if (NextStatus == ETurretRangePursuitStatus::FailureBackoff)
	{
		M_TurretRangePursuit.Status = NextStatus;
		M_TurretRangePursuit.OwningWeapon = PreviousPursuit.OwningWeapon;
		M_TurretRangePursuit.TargetActor = PreviousPursuit.TargetActor;
		M_TurretRangePursuit.TargetLocation = PreviousPursuit.TargetLocation;
		if (const UWorld* World = GetWorld())
		{
			M_TurretRangePursuit.RetryNotBeforeTimeSeconds = World->GetTimeSeconds() +
				DeveloperSettings::GamePlay::Turret::MoveToTargetReissueElapsedSeconds;
		}
	}

	if (not bWasActivelyMoving || EndMode == ETurretRangeMovementEndMode::MovementHandoff)
	{
		return;
	}
	if (GetIsValidAIController())
	{
		AITankController->StopMovement();
	}
	OnCancelMovementToGetInRangeOfTurret();
}

void ATankMaster::StartTurretRangeMovementInvariantMonitoring()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_TurretRangeMovementInvariantTimerHandle))
	{
		return;
	}

	ResetTurretRangeMovementOrphanGracePeriod();
	World->GetTimerManager().SetTimer(
		M_TurretRangeMovementInvariantTimerHandle,
		this,
		&ATankMaster::CheckTurretRangeMovementInvariant,
		TurretRangeMovement::InvariantCheckIntervalSeconds,
		true);
}

void ATankMaster::StopTurretRangeMovementInvariantMonitoring()
{
	ResetTurretRangeMovementOrphanGracePeriod();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TurretRangeMovementInvariantTimerHandle);
	}
}

void ATankMaster::CheckTurretRangeMovementInvariant()
{
	if (M_TurretRangePursuit.Status != ETurretRangePursuitStatus::Active)
	{
		StopTurretRangeMovementInvariantMonitoring();
		return;
	}
	if (not M_TurretRangePursuit.OwningWeapon.IsValid() || not GetCanTurretTakeControl())
	{
		EndTurretRangeMovement(ETurretRangeMovementEndMode::FullStop);
		return;
	}

	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	AAITankMaster* const TankController = GetAIController();
	const bool bOwnsRequest = IsValid(TankController) &&
		TankController->GetHasTurretRangeMovementRequestOwnership(M_TurretRangePursuit.RequestSerial);
	const bool bIsPathFollowingIdle = not IsValid(TankController) ||
		TankController->GetMoveStatus() == EPathFollowingStatus::Idle;
	if (bOwnsRequest && not bIsPathFollowingIdle)
	{
		ResetTurretRangeMovementOrphanGracePeriod();
		return;
	}
	if (not bIsPathFollowingIdle)
	{
		return;
	}

	const double CurrentTimeSeconds = World->GetTimeSeconds();
	if (M_TurretRangeOrphanStartTimeSeconds < 0.0)
	{
		M_TurretRangeOrphanStartTimeSeconds = CurrentTimeSeconds;
		return;
	}
	if (CurrentTimeSeconds - M_TurretRangeOrphanStartTimeSeconds <
		TurretRangeMovement::OrphanGracePeriodSeconds)
	{
		return;
	}

	RTSFunctionLibrary::ReportError(
		"Recovered orphaned turret range movement."
		"\n Tank: " + GetName() +
		"\n Pursuit serial: " + FString::Printf(TEXT("%llu"), M_TurretRangePursuit.RequestSerial));
	EndTurretRangeMovement(
		ETurretRangeMovementEndMode::FullStop,
		ETurretRangePursuitStatus::FailureBackoff);
}

void ATankMaster::ResetTurretRangeMovementOrphanGracePeriod()
{
	M_TurretRangeOrphanStartTimeSeconds = TurretRangeMovement::NoOrphanStartTime;
}

void ATankMaster::SetMaxSpeedOnVehicleMovementComponent()
{
	if (URTSComponent* RTSComp = GetRTSComponent(); IsValid(RTSComp) && GetIsValidAIController())
	{
		if (RTSComp->GetUnitType() == EAllUnitType::UNType_Tank)
		{
			UPathFollowingComponent* PathFollowingComponent = AITankController->GetPathFollowingComponent();
			if (IsValid(PathFollowingComponent) && PathFollowingComponent->IsA(
				UTrackPathFollowingComponent::StaticClass()))
			{
				UTrackPathFollowingComponent* VehiclePathFollowingComponent = Cast<UTrackPathFollowingComponent>(
					PathFollowingComponent);
				if (IsValid(VehiclePathFollowingComponent))
				{
					ETankSubtype TankSubtype = RTSComp->GetSubtypeAsTankSubtype();
					const FTankData MyTankData = URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(
						RTSComp->GetOwningPlayer(), RTSComp->GetSubtypeAsTankSubtype(), this);
					VehiclePathFollowingComponent->SetDesiredSpeed(
						MyTankData.VehicleMaxSpeedKmh * VariantMobilityMultipliers.MaxSpeedMultiplier,
						ESpeedUnits::KilometersPerHour);
					VehiclePathFollowingComponent->SetDesiredReverseSpeed(
						MyTankData.VehicleReverseSpeedKmh * VariantMobilityMultipliers.ReverseSpeedMultiplier,
						ESpeedUnits::KilometersPerHour);
					return;
				}
				RTSFunctionLibrary::ReportFailedCastError("PathFollowingComponent",
				                                          "UVehiclePathFollowingComponent",
				                                          "ATankMaster::SetMaxSpeedOnVehicleMovementComponent");
				return;
			}
			RTSFunctionLibrary::ReportError("pathfollowing component is not of the right class!"
				"\n At function: ATankMaster::SetMaxSpeedOnVehicleMovementComponent"
				"\n For tank: " + GetName());
			return;
		}
		FString UnitTypeString = Global_GetUnitTypeString(RTSComp->GetUnitType());
		RTSFunctionLibrary::PrintString(
			"No adjustment to max vehicle speed as of non tank nor  unit type: " +
			UnitTypeString, FColor::Red);
		return;
	}
	RTSFunctionLibrary::ReportError("RTSComponent is not valid"
		"\n At function: ATankMaster::SetMaxSpeedOnVehicleMovementComponent"
		"\n For tank: " + GetName());
}

void ATankMaster::OnTurretKilledActor(ACPPTurretsMaster* CallingTurret, AActor* DestroyedActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValid(CallingTurret))
	{
		RTSFunctionLibrary::ReportError("Calling turret is not valid"
			"\n At function: ATankMaster::OnTurretTargetDestroyed"
			"\n For tank: " + GetName());
		return;
	}

	if (UnitCommandData->GetCurrentlyActiveCommandType() == EAbilityID::IdAttack)
	{
		if (M_TargetActor == DestroyedActor)
		{
			// The target was destroyed, so we can stop the attack command.
			DoneExecutingCommand(EAbilityID::IdAttack);
			return;
		}
		if (RTSFunctionLibrary::RTSIsValid(M_TargetActor))
		{
			// The turret killed an actor that was not the main target.
			CallingTurret->SetEngageSpecificTarget(M_TargetActor);
		}
		else
		{
			// The target was destroyed, so we can stop the attack command; will auto engage all turrets.
			DoneExecutingCommand(EAbilityID::IdAttack);
		}
	}
	else
	{
		// No attack command active, so turret can auto engage.
		CallingTurret->SetAutoEngageTargets(true);
	}
}

void ATankMaster::OnHullWeaponKilledActor(UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidHullWeapon(CallingHullWeapon))
	{
		return;
	}
	if (UnitCommandData->GetCurrentlyActiveCommandType() == EAbilityID::IdAttack)
	{
		if (M_TargetActor == DestroyedActor)
		{
			// The target was destroyed, so we can stop the attack command.
			DoneExecutingCommand(EAbilityID::IdAttack);
			return;
		}
		if (RTSFunctionLibrary::RTSIsValid(M_TargetActor))
		{
			// The turret killed an actor that was not the main target.
			CallingHullWeapon->SetEngageSpecificTarget(M_TargetActor);
		}
		else
		{
			// The target was destroyed, so we can stop the attack command; will auto engage all turrets.
			DoneExecutingCommand(EAbilityID::IdAttack);
		}
	}
	else
	{
		// No attack command active, so turret can auto engage.
		CallingHullWeapon->SetAutoEngageTargets(true);
	}
}

void ATankMaster::OnUnitDies_DisableWeapons()
{
	for (auto EachTurret : Turrets)
	{
		if (IsValid(EachTurret))
		{
			EachTurret->DisableTurret();
		}
	}
	for (auto EachHullWeapon : HullWeapons)
	{
		if (IsValid(EachHullWeapon))
		{
			EachHullWeapon->DisableHullWeapon();
		}
	}
}

bool ATankMaster::GetIsValidRTSNavCollision() const
{
	if (IsValid(RTSNavCollision))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(
		this,
		"RTSNavCollision",
		"ATankMaster::GetIsValidRTSNavCollision");
	return false;
}

void ATankMaster::BeginPlay_SetupCollisionVsBuildings()
{
	if (GetIsValidRTSComponent())
	{
		const ECollisionResponse Response =
			FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()) ? ECR_Ignore : ECR_Overlap;
		FRTS_CollisionSetup::ForceBuildingPlacementResponseOnActor(this, Response, /*bRecurseAttachedActors=*/true);
	}
}

#include "TankMaster_FactionFlag.inl"

void ATankMaster::BeginPlay_ApplyPlayerTeamColor()
{
	FRTS_TeamColor::ApplyPlayerTeamColorToActor(this);
}

bool ATankMaster::GetIsValidHullWeapon(const UHullWeaponComponent* HullWeapon) const
{
	if (IsValid(HullWeapon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Hull weapon is not valid"
		"\n At function: ATankMaster::GetIsValidHullWeapon"
		"\n For tank: " + GetName());
	return false;
}

bool ATankMaster::GetIsValidVehicleTowComponent() const
{
	if (M_VehicleTowComponent.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_VehicleTowComponent",
	                                                      "ATankMaster::GetIsValidVehicleTowComponent", this);
	return false;
}

bool ATankMaster::GetIsValidTowedActorComponent() const
{
	if (M_TowedActorComponent.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_TowedActorComponent",
	                                                      "ATankMaster::GetIsValidTowedActorComponent", this);
	return false;
}

void ATankMaster::ExecuteTowActorCommand(AActor* TowTargetActor, const ETowedActorTarget TowSubtype)
{
	M_TowApproachTarget = TowTargetActor;
	M_TowApproachSubtype = TowSubtype;
	M_TowApproachAttempts = 0;
	ExecuteTowActorCommand_TowOrApproach(TowTargetActor, TowSubtype);
}

void ATankMaster::OnTowApproachMoveFinished(const uint64 CommandExecutionSerial)
{
	if (not GetDoesCurrentCommandExecutionMatch(EAbilityID::IdTowActor, CommandExecutionSerial))
	{
		return;
	}

	// An invalid target ends the command in the tow-or-approach checks.
	ExecuteTowActorCommand_TowOrApproach(M_TowApproachTarget.Get(), M_TowApproachSubtype);
}

bool ATankMaster::TryStartTowApproachMove(const FVector& TowTargetLocation, const float ApproachAcceptanceRadius)
{
	return false;
}

void ATankMaster::ExecuteTowActorCommand_TowOrApproach(AActor* TowTargetActor, const ETowedActorTarget TowSubtype)
{
	UTowedActorComponent* TowedActorComponent = nullptr;
	ATeamWeapon* TeamWeaponActor = nullptr;
	ATeamWeaponController* TeamWeaponController = nullptr;
	if ((FRTSPlayers::HasMatchRoles() && not FRTSOrderExecutor::TowAllowed(*this, TowTargetActor, uint8(TowSubtype)))
		|| not GetTowTargetData(TowTargetActor, TowSubtype, TowedActorComponent, TeamWeaponActor, TeamWeaponController))
	{
		DoneExecutingCommand(EAbilityID::IdTowActor);
		return;
	}

	if (not TowedActorComponent->IsTowFree())
	{
		DoneExecutingCommand(EAbilityID::IdTowActor);
		return;
	}

	const ATankMaster* const TowTargetTank = Cast<ATankMaster>(TowTargetActor);
	if (not GetMayHitchNow() || (IsValid(TowTargetTank) && not TowTargetTank->GetMayHitchNow()))
	{
		DoneExecutingCommand(EAbilityID::IdTowActor);
		return;
	}

	if (not GetIsValidVehicleTowComponent() || not M_VehicleTowComponent->GetIsValidTowMeshComponent())
	{
		DoneExecutingCommand(EAbilityID::IdTowActor);
		return;
	}

	if (ExecuteTowActorCommand_GetIsOutOfTowRange(TowTargetActor, M_VehicleTowComponent.Get()))
	{
		ExecuteTowActorCommand_ApproachTarget(TowTargetActor, TowSubtype);
		return;
	}

	if (TowSubtype == ETowedActorTarget::TowTeamWeapon)
	{
		ExecuteTowActorCommand_TowTeamWeapon(TeamWeaponActor, TeamWeaponController, TowedActorComponent);
		return;
	}

	ExecuteTowActorCommand_TowVehicle(TowTargetActor, TowedActorComponent);
}

void ATankMaster::ExecuteTowActorCommand_TowVehicle(AActor* TowTargetActor, UTowedActorComponent* TowedActorComponent)
{
	TowTargetActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	TowTargetActor->AttachToComponent(
		M_VehicleTowComponent->GetTowMeshComponent(),
		FAttachmentTransformRules::KeepRelativeTransform,
		M_VehicleTowComponent->GetTowSettings().TowSocketName
	);
	TowTargetActor->SetActorRelativeLocation(TowedActorComponent->GetTowedSettings().AttachOffset);
	TowTargetActor->SetActorRelativeRotation(TowedActorComponent->GetTowedSettings().AttachRotation);

	if (ICommands* Commands = Cast<ICommands>(TowTargetActor))
	{
		Commands->SetUnitToIdle();
		Commands->OnActorBeingTowed(this, M_VehicleTowComponent.Get());
	}
	else
	{
		TowedActorComponent->SetTowRelationship(this, M_VehicleTowComponent.Get());
		TowedActorComponent->RemoveAbilitiesWhileTowed();
	}

	M_VehicleTowComponent->SetTowRelationship(TowTargetActor, TowedActorComponent, ETowedActorTarget::TowVehicle);
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		CommandData->SwapAbility(EAbilityID::IdTowActor, EAbilityID::IdDetachTow);
	}
	DoneExecutingCommand(EAbilityID::IdTowActor);
}

void ATankMaster::ExecuteTowActorCommand_TowTeamWeapon(ATeamWeapon* TeamWeaponActor,
                                                       ATeamWeaponController* TeamWeaponController,
                                                       UTowedActorComponent* TowedActorComponent)
{
	if (TryTowTeamWeapon_Internal(TeamWeaponActor, TeamWeaponController, TowedActorComponent, true))
	{
		return;
	}

	DoneExecutingCommand(EAbilityID::IdTowActor);
}

bool ATankMaster::GetCanTowTeamWeaponAtOnce(ATeamWeaponController& TeamWeaponController,
                                            UTowedActorComponent*& OutTowedActorComponent) const
{
	OutTowedActorComponent = TeamWeaponController.GetControlledTeamWeaponTowedActorComponentNoReport();
	return IsValid(OutTowedActorComponent) && OutTowedActorComponent->IsTowFree() && GetMayHitchNow()
		&& GetIsValidVehicleTowComponentNoReport() && M_VehicleTowComponent->IsTowFree()
		&& M_VehicleTowComponent->GetTowMeshComponent() != nullptr;
}

bool ATankMaster::TryTowTeamWeaponAtOnce(ATeamWeaponController& TeamWeaponController)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive())
	{
		return false;
	}
	UTowedActorComponent* TowedActorComponent = nullptr;
	if (not GetCanTowTeamWeaponAtOnce(TeamWeaponController, TowedActorComponent))
	{
		return false;
	}
	return TryTowTeamWeapon_Internal(Cast<ATeamWeapon>(TowedActorComponent->GetOwner()), &TeamWeaponController,
	                                 TowedActorComponent, false);
}

bool ATankMaster::TryTowTeamWeapon_Internal(ATeamWeapon* TeamWeaponActor, ATeamWeaponController* TeamWeaponController,
                                            UTowedActorComponent* TowedActorComponent,
                                            const bool bDoneExecutingCommandAfterTow)
{
	if (not IsValid(TeamWeaponActor) || not IsValid(TeamWeaponController) || not IsValid(TowedActorComponent))
	{
		return false;
	}

	UCargo* TankCargo = FindComponentByClass<UCargo>();
	UCargoSquad* TeamWeaponCargoSquad = TeamWeaponController->FindComponentByClass<UCargoSquad>();
	if (not IsValid(TankCargo) || not IsValid(TeamWeaponCargoSquad))
	{
		return false;
	}

	TeamWeaponController->SetUnitToIdle();
	if (not TeamWeaponCargoSquad->EnterCargoImmediateInternal(this, false))
	{
		return false;
	}

	TeamWeaponActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	TeamWeaponActor->AttachToComponent(
		M_VehicleTowComponent->GetTowMeshComponent(),
		FAttachmentTransformRules::KeepRelativeTransform,
		M_VehicleTowComponent->GetTowSettings().TowSocketName
	);
	TeamWeaponActor->SetActorRelativeLocation(TowedActorComponent->GetTowedSettings().AttachOffset);
	TeamWeaponActor->SetActorRelativeRotation(TowedActorComponent->GetTowedSettings().AttachRotation);
	IEmbeddedTurretInterface::Execute_SetTurretAngle(TeamWeaponActor, 0.0f);
	IEmbeddedTurretInterface::Execute_UpdateTargetPitch(TeamWeaponActor, 0.0f);
	TeamWeaponActor->SetWeaponsEnabledForTeamWeaponState(false);

	TeamWeaponActor->NotifyMoverMovementState(true, -TeamWeaponActor->GetActorForwardVector());

	TeamWeaponController->OnActorBeingTowed(this, M_VehicleTowComponent.Get());
	M_VehicleTowComponent->SetTowRelationship(TeamWeaponActor, TowedActorComponent, ETowedActorTarget::TowTeamWeapon);
	M_VehicleTowComponent->SwapAbilityToDetachTow();

	if (bDoneExecutingCommandAfterTow)
	{
		DoneExecutingCommand(EAbilityID::IdTowActor);
	}

	return true;
}

void ATankMaster::ExecuteTowActorCommand_ApproachTarget(AActor* TowTargetActor, const ETowedActorTarget TowSubtype)
{
	// A drive that ends out of range (blocked, target moved) is retried this often before the tow is given up.
	constexpr int32 MaxTowApproachAttempts = 3;
	// The drive ends this far inside the tow range: the path end and the target's actor location can differ a little,
	// and the path measures in 3D where the tow range is 2D.
	constexpr float TowApproachAcceptanceFraction = 0.75f;
	if (M_TowApproachAttempts >= MaxTowApproachAttempts)
	{
		DoneExecutingCommand(EAbilityID::IdTowActor);
		return;
	}

	M_TowApproachAttempts++;
	const float ApproachAcceptanceRadius =
		M_VehicleTowComponent->GetTowSettings().AcceptanceRadiusToTow * TowApproachAcceptanceFraction;
	if (TryStartTowApproachMove(TowTargetActor->GetActorLocation(), ApproachAcceptanceRadius))
	{
		return;
	}

	// Without an own approach drive: move onto the target and tow again from there.
	MoveToLocation(TowTargetActor->GetActorLocation(), false, FRotator::ZeroRotator, false);
	TowActor(TowTargetActor, TowSubtype, false);
	DoneExecutingCommand(EAbilityID::IdTowActor);
}

bool ATankMaster::ExecuteTowActorCommand_GetIsOutOfTowRange(const AActor* TowTargetActor,
                                                            const UVehicleTowComponent* VehicleTowComp) const
{
	if (not IsValid(TowTargetActor) || not IsValid(VehicleTowComp))
	{
		return false;
	}

	const float DistanceToTarget = FVector::Dist2D(GetActorLocation(), TowTargetActor->GetActorLocation());
	return DistanceToTarget > VehicleTowComp->GetTowSettings().AcceptanceRadiusToTow;
}

void ATankMaster::TerminateTowActorCommand()
{
}

void ATankMaster::ExecuteDetachTowCommand()
{
	if (ExecuteDetachTowCommand_TryDetachSelfFromTow())
	{
		DoneExecutingCommand(EAbilityID::IdDetachTow);
		return;
	}

	if (not GetIsValidVehicleTowComponentNoReport() || M_VehicleTowComponent->IsTowFree())
	{
		DoneExecutingCommand(EAbilityID::IdDetachTow);
		return;
	}

	AActor* TowedActor = M_VehicleTowComponent->GetTowedActor();
	UTowedActorComponent* TowedActorComponent = M_VehicleTowComponent->GetTowedActorComp();
	if (not IsValid(TowedActor) || not IsValid(TowedActorComponent))
	{
		M_VehicleTowComponent->ClearTowRelationship();
		M_VehicleTowComponent->SwapAbilityToTow();
		DoneExecutingCommand(EAbilityID::IdDetachTow);
		return;
	}

	const ETowedActorTarget TowSubtype = M_VehicleTowComponent->GetCurrentTowSubtype();
	if (TowSubtype == ETowedActorTarget::TowTeamWeapon)
	{
		if (ATeamWeapon* TeamWeaponActor = Cast<ATeamWeapon>(TowedActor))
		{
			if (ATeamWeaponController* TeamWeaponController = TeamWeaponActor->GetTeamWeaponController())
			{
				ExecuteDetachTowCommand_DetachTowedTeamWeapon(TeamWeaponController);
				DoneExecutingCommand(EAbilityID::IdDetachTow);
				return;
			}
		}
	}

	ExecuteDetachTowCommand_DetachTowedVehicle(TowedActor, TowedActorComponent);
	DoneExecutingCommand(EAbilityID::IdDetachTow);
}

bool ATankMaster::ExecuteDetachTowCommand_TryDetachSelfFromTow()
{
	const bool bHasValidTowComp = GetIsValidVehicleTowComponentNoReport();
	if (not GetIsValidTowedActorComponentNoReport() || M_TowedActorComponent->IsTowFree() || not
		GetIsValidVehicleTowComponent())
	{
		// If we do have a valid tow comp then the towed comp (of the towed actor) is no longer valid so make sure we reset the ability.
		if (bHasValidTowComp)
		{
			M_VehicleTowComponent->SwapAbilityToTow();
		}
		return false;
	}

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	FVector LandscapeSnapLocation = FVector::ZeroVector;
	if (TankTowHelpers::TryGetLandscapeSnapLocation(GetWorld(), this, GetActorLocation(), LandscapeSnapLocation))
	{
		SetActorLocation(LandscapeSnapLocation);
	}

	M_TowedActorComponent->RestoreAbilitiesAfterTow();
	if (UVehicleTowComponent* TowingComp = M_TowedActorComponent->GetTowingVehicleTowComp())
	{
		TowingComp->ClearTowRelationship();
	}
	M_TowedActorComponent->ClearTowRelationship();
	M_VehicleTowComponent->SwapAbilityToTow();
	return true;
}

void ATankMaster::ExecuteDetachTowCommand_DetachTowedVehicle(AActor* TowedActor,
                                                             UTowedActorComponent* TowedActorComponent)
{
	TowedActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	FVector LandscapeSnapLocation = FVector::ZeroVector;
	if (TankTowHelpers::TryGetLandscapeSnapLocation(GetWorld(), TowedActor, TowedActor->GetActorLocation(),
	                                                LandscapeSnapLocation))
	{
		TowedActor->SetActorLocation(LandscapeSnapLocation);
	}
	TowedActorComponent->RestoreAbilitiesAfterTow();
	if (ICommands* Commands = Cast<ICommands>(TowedActor))
	{
		Commands->ExecuteDetachTowCommand();
	}
	TowedActorComponent->ClearTowRelationship();
	if (not GetIsValidVehicleTowComponentNoReport())
	{
		return;
	}
	M_VehicleTowComponent->ClearTowRelationship();
	M_VehicleTowComponent->SwapAbilityToTow();
}
void ATankMaster::ExecuteDetachTowCommand_DetachTowedTeamWeapon(ATeamWeaponController* TeamWeaponController)
{
	TeamWeaponController->ExecuteDetachTowCommand();
	if (not GetIsValidVehicleTowComponentNoReport())
	{
		return;
	}
	M_VehicleTowComponent->ClearTowRelationship();
	M_VehicleTowComponent->SwapAbilityToTow();
}
void ATankMaster::CleanupTowRelationshipsOnDeath()
{
	const bool bIsTowingActor = GetIsValidVehicleTowComponentNoReport() && not M_VehicleTowComponent->IsTowFree();
	const bool bIsTowedByActor = GetIsValidTowedActorComponentNoReport() && not M_TowedActorComponent->IsTowFree();
	if (not bIsTowingActor && not bIsTowedByActor)
	{
		return;
	}
	ExecuteDetachTowCommand();
}
void ATankMaster::TerminateDetachTowCommand()
{
}
void ATankMaster::OnActorBeingTowed(AActor* TowingVehicle, UVehicleTowComponent* TowComp)
{
	if (not GetIsValidTowedActorComponentNoReport())
	{
		return;
	}
	M_TowedActorComponent->SetTowRelationship(TowingVehicle, TowComp);
	M_TowedActorComponent->RemoveAbilitiesWhileTowed();
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		CommandData->SwapAbility(EAbilityID::IdTowActor, EAbilityID::IdDetachTow);
	}
}
void ATankMaster::ChangeAbilityCooldown(const EAbilityID AbilityId, const float NewCooldown, const int32 Subtype)
{
	FUnitAbilityEntry NewAbility;
	NewAbility.AbilityId = AbilityId;
	NewAbility.CustomType = Subtype;
	NewAbility.CooldownDuration = NewCooldown;
	NewAbility.CooldownRemaining = 0.f;
	SwapAbility(AbilityId, NewAbility);
}
bool ATankMaster::GetTowTargetData(AActor* TowTargetActor, const ETowedActorTarget TowSubtype,
                                   UTowedActorComponent*& OutTowedActorComponent,
                                   ATeamWeapon*& OutTeamWeaponActor,
                                   ATeamWeaponController*& OutTeamWeaponController) const
{
	OutTowedActorComponent = nullptr;
	OutTeamWeaponActor = nullptr;
	OutTeamWeaponController = nullptr;
	if (not IsValid(TowTargetActor))
	{
		return false;
	}
	if (TowSubtype == ETowedActorTarget::TowTeamWeapon)
	{
		OutTeamWeaponActor = Cast<ATeamWeapon>(TowTargetActor);
		// A gun its crew let go of still knows that squad, but the squad could never unhook it again.
		if (not IsValid(OutTeamWeaponActor) || OutTeamWeaponActor->GetIsAbandoned())
		{
			return false;
		}
		OutTeamWeaponController = OutTeamWeaponActor->GetTeamWeaponController();
		if (not IsValid(OutTeamWeaponController))
		{
			return false;
		}
		OutTowedActorComponent = OutTeamWeaponActor->FindComponentByClass<UTowedActorComponent>();
		return IsValid(OutTowedActorComponent);
	}
	OutTowedActorComponent = TowTargetActor->FindComponentByClass<UTowedActorComponent>();
	return IsValid(OutTowedActorComponent);
}
bool ATankMaster::GetIsValidVehicleTowComponentNoReport() const
{
	return M_VehicleTowComponent.IsValid();
}
bool ATankMaster::GetIsValidTowedActorComponentNoReport() const
{
	return M_TowedActorComponent.IsValid();
}

bool ATankMaster::GetIsInTow() const
{
	const bool bIsTowing = GetIsValidVehicleTowComponentNoReport() && not M_VehicleTowComponent->IsTowFree();
	const bool bIsTowed = GetIsValidTowedActorComponentNoReport() && not M_TowedActorComponent->IsTowFree();
	return bIsTowing || bIsTowed;
}
void ATankMaster::FellOutOfWorld(const UDamageType& DamageType)
{
	if (not IsUnitAlive())
	{
		Super::FellOutOfWorld(DamageType);
		return;
	}
	const UWorld* World = GetWorld();
	const double Now = IsValid(World) ? World->GetTimeSeconds() : 0.0;
	if (M_LastFellOutOfWorldRecoverySeconds >= 0.0
		&& Now - M_LastFellOutOfWorldRecoverySeconds < TankMasterGroundRecovery::RecoveryGraceSeconds)
	{
		// A stale physics result from before the teleport; the body follows the teleport within a few frames.
		return;
	}
	if (M_FellOutOfWorldRecoveries < TankMasterGroundRecovery::MaxFellOutOfWorldRecoveries
		&& FRTSUnitGroundRecovery::TryPlaceBackOnGround(*this, GetTankGroundRecoveryOriginHeight(*this)))
	{
		++M_FellOutOfWorldRecoveries;
		M_LastFellOutOfWorldRecoverySeconds = Now;
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(GetRootComponent()))
		{
			Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Root->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
		UE_LOG(LogTemp, Warning, TEXT("RTS_FELL_OUT_OF_WORLD %s put back on the ground at %s (recovery %d)"),
		       *GetName(), *GetActorLocation().ToCompactString(), M_FellOutOfWorldRecoveries);
		return;
	}
	// A client decides no death: its copy keeps falling until the host's death or position arrives. No more
	// recoveries either: one that failed would be tried again on every frame.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		M_FellOutOfWorldRecoveries = TankMasterGroundRecovery::MaxFellOutOfWorldRecoveries;
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("RTS_FELL_OUT_OF_WORLD %s has no ground to return to; it is destroyed"), *GetName());
	TakeFatalDamage();
}
