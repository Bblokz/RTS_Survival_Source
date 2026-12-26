#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "Components/AudioComponent.h"
#include "RTS_Survival/Units/Aircraft/AircaftHelpers/FRTSAircraftHelpers.h"
#include "RTS_Survival/Units/Aircraft/AircraftMovement/AircraftMovement.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftDeathComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/AircraftStrafeShotRecorder.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/AircraftTargetAcquisition/AircraftTargetAcquisition.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/UnitData/AircraftData.h"
#include "RTS_Survival/Units/Aircraft/AircraftAnimInstance/AircraftAnimInstance.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Aircraft/SlingDelivery/CargoRopeSlingComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetLoadedAsset.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
#include "Serialization/AsyncPackageLoader.h"

const float VerticalTextAircraftZOffset = 150.f;

namespace AAircraftMasterFilePrivate
{
	constexpr float LandedAircraftVisionRadiusMultiplier = 0.2f;

	namespace AircraftDropCargoDoor
	{
		// Mesh socket at the cargo door of an aircraft that lets squads walk out (Ju 390: under the rear fuselage).
		const FName SocketName = TEXT("CargoDoor");
		// Seconds between two squads leaving the door, so they file out instead of stacking up in it.
		constexpr float SecondsBetweenSquads = 1.5f;
		// The aircraft waits at least this long after the last squad appeared, so it does not lift off over walkers
		// that are still at the door.
		constexpr float MinLandedSecondsAfterLastSquad = 4.0f;
		// Vertical reach of the navmesh projection: the socket sits on the fuselage, above the ground.
		const FVector ProjectionExtent(150.0f, 150.0f, 2000.0f);
	}

	namespace AircraftRopeSlingFlight
	{
		// Average vertical speed of the hovering descent that sets the slung payload down; eased at both ends.
		constexpr float DescentSpeed = 450.0f;
		constexpr float MinDescentSeconds = 3.0f;
		// Climb back to cruise height once the ropes are winched in.
		constexpr float ClimbSpeed = 600.0f;
		constexpr float MinClimbSeconds = 2.0f;
		// Used when the cruise height is not above the hover point (drop point higher than the approach).
		constexpr float MinClimbHeight = 1000.0f;
		// The aircraft never hovers perfectly still while the released payload drives off.
		constexpr float HoverBobAmplitude = 25.0f;
		constexpr float HoverBobAngularSpeed = 1.25f;
		// The aircraft stays at least this long after the ropes are in before it climbs away.
		constexpr float MinHoverSecondsAfterRetract = 0.5f;
		// Ground samples on the straight approach line used to pick a cruise height that clears hills.
		constexpr int32 ApproachGroundSamples = 12;
	}

	namespace AircraftGroundTrace
	{
		// Starts far above the aircraft so hills higher than the aircraft are found too.
		constexpr float HalfHeight = 200000.0f;
		// Movable blockers (team weapon meshes) skipped before giving up on finding the ground below.
		constexpr int32 MaxSkippedMovableHits = 3;

		bool GetIsStaticGroundHit(const FHitResult& Hit)
		{
			const UPrimitiveComponent* HitComponent = Hit.GetComponent();
			return IsValid(HitComponent) && HitComponent->Mobility != EComponentMobility::Movable;
		}
	}

	namespace AircraftTerrainFollowSampling
	{
		// Ground samples spread evenly over the look-ahead distance, besides the one right below the aircraft.
		constexpr int32 LookAheadSamples = 4;
	}

	namespace AircraftBankToTurnFlight
	{
		// Turns slower than this (deg/s) do not decide which side the idle circle goes to; the bank does.
		constexpr float MinYawRateForIdleSide = 3.f;
		constexpr float MinRollForIdleSide = 2.f;
		// Guards the look-ahead and idle circle against a zero radius or speed.
		constexpr float MinIdleRadius = 500.f;

		bool GetIsLegacyFlightRequested()
		{
			static const bool bLegacyFlight = FParse::Param(FCommandLine::Get(), TEXT("AircraftLegacyFlight"));
			return bLegacyFlight;
		}
	}

	namespace AircraftDiveGroundFloor
	{
		// While diving, the ground under the aircraft is sampled this often for the dive floor (seconds).
		constexpr float SampleIntervalSeconds = 0.15f;
		// The dive floor keeps at least this much above the ground under the aircraft, not only above the target, so
		// a ridge between the dive start and a target in a valley is cleared too (cm).
		constexpr float ClearanceAboveGroundBelow = 600.f;
		// Fastest the floor follows a new ground sample (cm/s): a 30 degree slope at 4000 cm/s.
		constexpr float MaxFloorChangeSpeed = 2300.f;
	}

	namespace AircraftPathPlanning
	{
		// A turn rate above this (deg/s) makes a new path keep turning to the same side for targets far off the nose.
		constexpr float MinYawRateForPreferredSide = 10.f;
		// After this many attack plans in a row without a dive the next one relaxes the dive checks.
		constexpr int32 MaxAttackPlansBeforeRelaxedDive = 4;
	}
}

AAircraftMaster::AAircraftMaster(const FObjectInitializer& ObjectInitializer)
	: ASelectablePawnMaster(ObjectInitializer)
{
	M_AircraftMovement = CreateDefaultSubobject<UAircraftMovement>(TEXT("AircraftMovement"));
	ExperienceComponent = CreateDefaultSubobject<URTSExperienceComp>(TEXT("ExperienceComponent"));
	M_AircraftMoveData.Path.Owner = this;
	M_AircraftAttackData.Path.Owner = this;
	M_AircraftWeapon = CreateDefaultSubobject<UAircraftWeapon>(TEXT("AircraftWeapon"));
	M_DeathComponent = CreateDefaultSubobject<UAircraftDeathComponent>(TEXT("AircraftDeath"));
}

void AAircraftMaster::PropagateNewAggroStance(const ERTSAggroBehaviour NewStance)
{
	SetAggroStance(NewStance);
}

void AAircraftMaster::PropagateNewTargetPreference(const ETargetPreference TargetPreference)
{
	SetTargetPreference(TargetPreference);
}


void AAircraftMaster::OnRTSUnitSpawned(const bool bSetDisabled, const float TimeNotSelectable, const FVector MoveTo)
{
	if (bSetDisabled)
	{
		OnRTSUnitSpawned_SetDisabled();
	}
	else
	{
		OnRTSUnitSpawned_SetEnabled(TimeNotSelectable);
	}
}

void AAircraftMaster::BeginPlay()
{
	M_AircraftMoveData.Path.Owner = this;
	M_AircraftAttackData.Path.Owner = this;
	Super::BeginPlay();
	// Will set the subtype.
	BP_BeginplayInitAircraft();
	// After the bp has set the type.
	BeginPlay_InitAircraft(GetBombOverrideMeshComp());
	// Make sure the aircraft weapon knows if we are airborne or landed.
	BeginPlay_PropagateStateToWpAndAnimInst();
	BeginPlay_SetupWeaponHitCollision();
	// The player's aircraft show the team colour on their red paint (MF_TeamColor_MaskGlaze); others stay as authored.
	FRTS_TeamColor::ApplyPlayerTeamColorToActor(this);
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	BeginPlay_InitTerrainFollow();
	if (ensure(GetIsValidTargetAcquisition()))
	{
		M_TargetAcquisition->ActivateAcquisition();
	}
	CheckForUpgrades();
}

void AAircraftMaster::CheckForUpgrades()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	GetRTSComponent()->OnAircraftInitializedLookingForUpgrades(this);
}

UMeshComponent* AAircraftMaster::GetBombOverrideMeshComp_Implementation()
{
	// Return null by default so the aircraft skeletal mesh is used instead.
	return nullptr;
}

void AAircraftMaster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Removed without being shot down (a bombing run that retreats off the map): leave the unit lists too.
	if (EndPlayReason == EEndPlayReason::Destroyed && IsUnitAlive() && IsValid(RTSComponent))
	{
		RTSComponent->DeregisterFromGameState();
	}
	NetCopy_UpdatePayloadNoise(nullptr);
	Strafe_ClearTimer();
	ReloadManager.OnAircraftDied(this);
	if (M_AircraftOwner.IsValid())
	{
		// idempotent.
		M_AircraftOwner->RemoveAircraftFromBuilding_CloseBayDoors(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AAircraftMaster::UnitDies(const ERTSDeathType DeathType)
{
	// Not the parent's: it destroys the actor at once, the wreck has yet to fall.
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	SetUnitDying();
	StopNetworkPawnParticipation();
	// Before the movement stops below: the wreck falls on with the speed the aircraft had.
	const FVector VelocityAtDeath = GetVelocity();
	if (GetIsValidRTSComponent())
	{
		// Out of the target lists at once: nobody keeps shooting at the falling wreck.
		RTSComponent->DeregisterFromGameState();
	}
	UnitDies_StopAllActions();
	UnitDies_DestroyCarriedTank(VelocityAtDeath);
	// The falling wreck must not keep drawing ropes to a tank that is gone.
	AircraftDrop_DestroyRopeSling();
	UnitDies_ReleaseOwnerBay();
	UnitDies_RemoveFromSelectionAndUI();
	OnUnitDies.Broadcast();
	if (not GetIsValidDeathComponent())
	{
		FRTSNetDeathLook Look;
		FRTSNetEventNotes::NoteDeath(*this, Look);
		FRTSNetEventNotes::DestroyOrLinger(*this);
		return;
	}
	M_DeathComponent->StartDeath(VelocityAtDeath);
}

void AAircraftMaster::UnitDies_StopAllActions()
{
	StopWeaponFire();
	StopBombThrowing();
	Strafe_ClearTimer();
	M_StrafeState.ResetRuntime();
	M_StrafeState.bM_IsRetreatingToDestroy = false;
	M_CarpetBombingState.ResetRuntime();
	// The wreck falls with the speed it had; the take-off no longer places it.
	M_RunwayTakeOff.Reset();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AircraftLandedData.Vto_PrepareHandle);
		World->GetTimerManager().ClearTimer(M_AircraftDropStayLandedTimerHandle);
	}
	if (IsValid(M_TargetAcquisition))
	{
		// Its timers would keep ordering the wreck to attack.
		M_TargetAcquisition->DestroyComponent();
		M_TargetAcquisition = nullptr;
	}
	if (EnsureAircraftMovementIsValid())
	{
		M_AircraftMovement->KillMovement();
		M_AircraftMovement->Deactivate();
	}
}

void AAircraftMaster::UnitDies_ReleaseOwnerBay()
{
	ReloadManager.OnAircraftDied(this);
	if (M_AircraftOwner.IsValid())
	{
		// Idempotent; EndPlay calls it again.
		M_AircraftOwner->RemoveAircraftFromBuilding_CloseBayDoors(this);
	}
}

void AAircraftMaster::UnitDies_RemoveFromSelectionAndUI()
{
	if (IsValid(SelectionComponent))
	{
		if (IsValid(PlayerController) && SelectionComponent->GetIsSelected())
		{
			PlayerController->RemovePawnFromSelectionAndUpdateUI(this);
		}
		SelectionComponent->SetCanBeSelected(false);
	}
	if (IsValid(HealthComponent))
	{
		HealthComponent->HideHealthBar();
	}
	if (IsValid(M_SelectionDecal))
	{
		M_SelectionDecal->SetVisibility(false);
	}
}

void AAircraftMaster::UnitDies_DestroyCarriedTank(const FVector& VelocityAtDeath)
{
	ATankMaster* CarriedTank = M_AircraftDropRequest.AttachedTank.Get();
	if (not IsValid(CarriedTank) || CarriedTank->GetAttachParentActor() != this)
	{
		return;
	}
	CarriedTank->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	M_AircraftDropRequest.AttachedTank.Reset();
	CarriedTank->SetDiesAsAircraftCargo(VelocityAtDeath);
	CarriedTank->TriggerDestroyActor(ERTSDeathType::Kinetic);
}

bool AAircraftMaster::GetIsValidDeathComponent() const
{
	if (IsValid(M_DeathComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_DeathComponent",
	                                                      "AAircraftMaster::GetIsValidDeathComponent", this);
	return false;
}

void AAircraftMaster::BeginDestroy()
{
	Super::BeginDestroy();
	const UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_AircraftLandedData.Vto_PrepareHandle);
	}
}

void AAircraftMaster::PostInitializeComponents()
{
	// Will setup selection component and fow component.
	Super::PostInitializeComponents();
	if (GetIsTargetableByAntiAir() && GetIsValidRTSComponent())
	{
		// Anti-air turrets only find aircraft the game unit manager knows about, and every aircraft Blueprint
		// inherited the flag switched off; before BeginPlay, where the component registers its owner.
		RTSComponent->SetAddToGameState(true);
	}
	M_AircraftMesh = FindComponentByClass<USkeletalMeshComponent>();
	M_TargetAcquisition = FindComponentByClass<UAircraftTargetAcquisition>();
	(void)GetIsValidTargetAcquisition();

	if (M_AircraftMovementSettings.bM_StartedAsLanded)
	{
		// Do not use the function as we wait for references to be set before propagating the state.
		/** @See BeginPlay_PropagateStateToWpAndAnimInst */
		M_LandedState = EAircraftLandingState::Landed;
		UpdateFowVisionRadiusForLandedState();
	}
	else
	{
		// Do not use the function as we wait for references to be set before propagating the state.
		/** @See BeginPlay_PropagateStateToWpAndAnimInst */
		M_LandedState = EAircraftLandingState::Airborne;
		SetTargetAirborneHeight(GetActorLocation().Z);
		UpdateFowVisionRadiusForLandedState();
		PostInit_SetAirborneSpawnSpeed();
	}

	// was: M_MovementState = EAircraftMovementState::Idle;
	SetMovementToIdle();

	PostInit_InitWeaponInitAnim();
	if (IsValid(M_AnimInstAircraft))
	{
		M_AnimInstAircraft->SetMaxMovementSpeed(M_AircraftMovementSettings.MaxMoveSpeed);
	}
}


void AAircraftMaster::InitAircraft(UDecalComponent* SelectionDecal)
{
	M_SelectionDecal = SelectionDecal;
	if (not IsValid(SelectionDecal))
	{
		RTSFunctionLibrary::ReportError("SelectionDecal is not valid on " + GetName() +
			". Ensure to provdie a valid on for AircraftMaster::InitAircraft.");
		return;
	}
}

void AAircraftMaster::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// A shot-down aircraft is flown by its death component.
	if (not IsUnitAlive())
	{
		return;
	}
	if (not M_AnimInstAircraft || not M_AircraftMovement)
	{
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		NetCopy_Tick(DeltaTime);
		return;
	}
	Tick_ProjectDecalToLandscape(DeltaTime);
	if constexpr (DeveloperSettings::Debugging::GAircraftMovement_Compile_DebugSymbols)
	{
		if (M_AircraftMovementSettings.bDebugState)
		{
			const FString LandedStateStr = FRTSAircraftHelpers::GetAircraftLandingStateString(M_LandedState);
			const FString MovementStateStr = FRTSAircraftHelpers::GetAircraftMovementStateString(M_MovementState);
			const FString DebugStr = FString::Printf(TEXT("Landed: %s | Move: %s"), *LandedStateStr, *MovementStateStr);
			FRTSAircraftHelpers::AircraftDebugAtLocation(
				this,
				DebugStr,
				GetActorLocation() + FVector(0.f, 0.f, 400.f),
				FColor::White,
				DeltaTime);
			if (M_PendingPostLiftOffAction.GetAction() != EPostLiftOffAction::Idle)
			{
				const FString PostLiftOffStr = "PLO action:" +
					FRTSAircraftHelpers::GetAircraftPostLifOffString(M_PendingPostLiftOffAction.GetAction());

				FRTSAircraftHelpers::AircraftDebugAtLocation(
					this,
					PostLiftOffStr,
					GetActorLocation() + FVector(0.f, 0.f, 460.f),
					FColor::White,
					DeltaTime);
			}
			if (GetIsValidAircraftOwner())
			{
				const int32 MyIndex = M_AircraftOwner->GetAssignedSocketIndex(this);
				const FString MyIndexString = MyIndex == INDEX_NONE ? "NONE" : FString::FromInt(MyIndex);
				const FString OwnerStr = "Owner: " + M_AircraftOwner->GetOwner()->GetName() + " (Socket: " +
					MyIndexString +
					")";
				FRTSAircraftHelpers::AircraftDebugAtLocation(
					this,
					OwnerStr,
					GetActorLocation() + FVector(0.f, 0.f, 520.f),
					FColor::White,
					DeltaTime);
			}
			if (M_AnimInstAircraft)
			{
				const float PropSpeed = M_AnimInstAircraft->GetAnimPropSpeed();
				const FString PropStr = FString::Printf(TEXT("Prop Speed: %.1f"), PropSpeed);
				FRTSAircraftHelpers::AircraftDebugAtLocation(
					this,
					PropStr,
					GetActorLocation() + FVector(0.f, 0.f, 580.f),
					FColor::White,
					DeltaTime);
			}
		}
	}
	if (M_RunwayTakeOff.GetIsActive())
	{
		// Rolling and climbing out on its own kinematic path: no flight model, terrain following or commands.
		Tick_RunwayTakeOff(DeltaTime);
		return;
	}
	float AnimMovementSpeed = GetVelocity().Size();
	if (AircraftDrop_GetIsRopeSlingFlightActive())
	{
		// The rope-sling hover moves the aircraft without velocity; the propeller speed divides by this value.
		constexpr float MinRopeSlingAnimSpeed = 1.f;
		AnimMovementSpeed = FMath::Max(AnimMovementSpeed, MinRopeSlingAnimSpeed);
	}
	M_AnimInstAircraft->UpdateAnim(GetActorRotation(), AnimMovementSpeed);

	if (M_StraightRunState.bM_IsActive)
	{
		Tick_TerrainFollow(DeltaTime);
		Tick_StraightRun(DeltaTime);
		return;
	}
	if (AircraftDrop_GetIsRopeSlingFlightActive())
	{
		// Stays airborne the whole time: the aircraft hovers while its slung payload touches down.
		Tick_RopeSlingDrop(DeltaTime);
		return;
	}
	if (M_LandedState == EAircraftLandingState::VerticalTakeOff)
	{
		Tick_VerticalTakeOff(DeltaTime);
		return;
	}
	if (M_LandedState == EAircraftLandingState::VerticalLanding)
	{
		Tick_VerticalLanding(DeltaTime);
		return;
	}
	if (M_LandedState == EAircraftLandingState::WaitForBayToOpen)
	{
		Tick_WaitingForBayOpening(DeltaTime);
		return;
	}
	Tick_TerrainFollow(DeltaTime);
	if (M_MovementState == EAircraftMovementState::MovingTo)
	{
		CarpetBombing_UpdateBombTargetLocation();
		Tick_MoveTo(DeltaTime);
		return;
	}
	if (M_MovementState == EAircraftMovementState::AttackMove)
	{
		Strafe_TickTargetLocation(DeltaTime);
		Tick_AttackMove(DeltaTime);
		return;
	}
	if (M_LandedState == EAircraftLandingState::Airborne)
	{
		if (IsIdleHover())
		{
			// Hovering aircraft does not move, so we do not need to tick the movement component.
			return;
		}
		Tick_IdleCircling(DeltaTime);
	}
}

void AAircraftMaster::ExecuteMoveCommand(const FVector MoveToLocation)
{
	// A shot-down aircraft takes no more orders; its death component flies the wreck.
	if (not IsUnitAlive())
	{
		return;
	}
	Super::ExecuteMoveCommand(MoveToLocation);

	const FVector FlightTarget(
		MoveToLocation.X,
		MoveToLocation.Y,
		GetMoveToZValue()
	);
	M_AircraftMoveData.SetTargetPoint(FlightTarget);

	if (M_LandedState != EAircraftLandingState::Airborne)
	{
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::Move);
		if (M_LandedState == EAircraftLandingState::Landed)
		{
			TakeOffFromGroundOrOwner();
		}
		return;
	}
	StartMoveTo();
}


void AAircraftMaster::TerminateMoveCommand()
{
	Super::TerminateMoveCommand();

	// Cancel any queued move
	M_AircraftMoveData.Reset();
	M_PendingPostLiftOffAction.Reset();

	// If we were already en route, abort and go back to idle
	if (M_MovementState == EAircraftMovementState::MovingTo)
	{
		CleanUpMoveAndSwitchToIdle();
	}
}

void AAircraftMaster::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_AttackPlansWithoutDive = 0;
	// A shot-down aircraft takes no more orders; its death component flies the wreck.
	if (not IsUnitAlive())
	{
		return;
	}
	Super::ExecuteAttackCommand(TargetActor);
	M_AircraftAttackData.TargetActor = TargetActor;
	M_AircraftAttackData.TargetLocation = FVector::ZeroVector;
	M_AircraftAttackData.bM_IsAttackGround = false;

	if (M_LandedState != EAircraftLandingState::Airborne)
	{
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::Attack);
		if (M_LandedState == EAircraftLandingState::Landed)
		{
			TakeOffFromGroundOrOwner();
		}
		return;
	}

	StartAttackActor();
}


void AAircraftMaster::ExecuteAttackGroundCommand(const FVector GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_AttackPlansWithoutDive = 0;
	// A shot-down aircraft takes no more orders; its death component flies the wreck.
	if (not IsUnitAlive())
	{
		return;
	}
	Super::ExecuteAttackGroundCommand(GroundLocation);
	if (GroundLocation.IsNearlyZero())
	{
		DoneExecutingCommand(EAbilityID::IdAttackGround);
		return;
	}
	M_AircraftAttackData.TargetActor = nullptr;
	M_AircraftAttackData.TargetLocation = GroundLocation;
	M_AircraftAttackData.bM_IsAttackGround = true;

	if (M_LandedState != EAircraftLandingState::Airborne)
	{
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::AttackGround);
		if (M_LandedState == EAircraftLandingState::Landed)
		{
			TakeOffFromGroundOrOwner();
		}
		return;
	}

	StartAttackGround();
}

void AAircraftMaster::TerminateAttackGroundCommand()
{
	TerminateAttackCommand();
}

void AAircraftMaster::TerminateAttackCommand()
{
	// The hunt after a strafe outlives single attacks (the strafe timer's retreat order cancels the current one); it
	// keeps its settings until the aircraft is gone or a new strafe or carpet run replaces them.
	if (M_StrafeState.bM_IsStrafing)
	{
		Strafe_StopAndRestoreSettings();
	}
	if (IssuedActionsState.bM_AreWeaponsActive && CannonRun_GetHasTankKillerCannon())
	{
		// A new order in the middle of a dive: a burst lasts for the whole dive on the Ho 229.
		StopWeaponFire();
	}
	// Cancel any queued attack 
	M_AircraftAttackData.Reset();
	M_PendingPostLiftOffAction.Reset();

	// If we were already attacking, abort and go back to idle
	if (M_MovementState == EAircraftMovementState::AttackMove)
	{
		CleanUpAttackAndSwitchToIdle();
	}
}

void AAircraftMaster::ExecuteReturnToBase()
{
	// A shot-down aircraft takes no more orders; its death component flies the wreck.
	if (not IsUnitAlive())
	{
		return;
	}
	Strafe_StopAndRestoreSettings();
	Super::ExecuteReturnToBase();

	// If we’re in the “prep takeoff” window, cancel it and stay landed.
	if (IsPreparingVTO())
	{
		CancelPrepareVTO_StayLanded();
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}

	// Only check for the landed enum as landing and takeOff are handled by the terminate commands.
	if (ExecuteReturnToBase_IsAlreadyLanded())
	{
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}
	if (ExecuteReturnToBase_IsVto())
	{
		StartVerticalLanding();
		return;
	}


	// Normal RTB flow (navigate to bay air-position, then request landing)
	StartNavigatingToBase();
}


void AAircraftMaster::TakeOffFromGroundOrOwner()
{
	if (M_RunwayTakeOff.GetIsActive())
	{
		// Already taking off on a runway; a queued post-lift-off order runs when the climb-out ends.
		return;
	}
	bool bCanLiftOffFromOwner = false;
	// If we are assigned to an airbase owner, request VTO from it; it will open our bay
	// and call StartVTO() when safe to lift off.
	if (GetIsValidAircraftOwner())
	{
		bCanLiftOffFromOwner = M_AircraftOwner->OnAircraftRequestVTO(this);
	}
	if (bCanLiftOffFromOwner)
	{
		// IF we lift off through an owner then we wait for the bays to open and trigger the VTO.
		return;
	}

	// Orphan aircraft: do a direct VTO
	StartVto();
}

UAircraftOwnerComp* AAircraftMaster::GetOwnerAircraft() const
{
	if (M_AircraftOwner.IsValid())
	{
		return M_AircraftOwner.Get();
	}
	return nullptr;
}

void AAircraftMaster::StartVerticalLanding_Preview()
{
	StartVerticalLanding();
}

void AAircraftMaster::SetPreviewTakeOffHeight(const float NewTakeOffHeight)
{
	M_AircraftMovementSettings.TakeOffHeight = NewTakeOffHeight;
}

TArray<UWeaponState*> AAircraftMaster::GetAllAircraftWeapons() const
{
	TArray<UWeaponState*> MyValidWeapons = {};
	if (EnsureAircraftWeaponIsValid())
	{
		for (auto EachWeapon : M_AircraftWeapon->GetWeapons())
		{
			if (not IsValid(EachWeapon))
			{
				continue;
			}
			MyValidWeapons.Add(EachWeapon);
		}
	}
	return MyValidWeapons;
}

float AAircraftMaster::GetHighestAircraftWeaponRange() const
{
	float HighestRange = 0.f;
	for (const UWeaponState* WeaponState : GetAllAircraftWeapons())
	{
		if (IsValid(WeaponState))
		{
			HighestRange = FMath::Max(HighestRange, WeaponState->GetWeaponRangeBehaviourAdjusted());
		}
	}
	return HighestRange;
}

ETargetPreference AAircraftMaster::GetAircraftTargetPreference() const
{
	if (not EnsureAircraftWeaponIsValid())
	{
		return ETargetPreference::None;
	}
	return M_AircraftWeapon->GetTargetPreference();
}

void AAircraftMaster::SetTargetPreference(const ETargetPreference TargetPreference) const
{
	if (not EnsureAircraftWeaponIsValid())
	{
		return;
	}
	M_AircraftWeapon->SetTargetPreference(TargetPreference);
}

void AAircraftMaster::SetAggroStance(const ERTSAggroBehaviour NewStance)
{
	// A shot-down aircraft has no target acquisition left.
	if (not IsUnitAlive() || not GetIsValidTargetAcquisition())
	{
		return;
	}
	M_TargetAcquisition->SetEngagementStance(NewStance);
}

ERTSAggroBehaviour AAircraftMaster::GetEngagementStance() const
{
	if (not GetIsValidTargetAcquisition())
	{
		return ERTSAggroBehaviour::Stance_HoldPosition;
	}
	return M_TargetAcquisition->GetEngagementStance();
}

bool AAircraftMaster::GetIsIdleAndAirborne() const
{
	return M_MovementState == EAircraftMovementState::Idle && GetIsAircraftAirborne();
}

bool AAircraftMaster::GetIsAircraftAirborne() const
{
	return M_LandedState == EAircraftLandingState::Airborne;
}

bool AAircraftMaster::GetIsValidTargetAcquisition() const
{
	if (IsValid(M_TargetAcquisition))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_TargetAcquisition",
	                                                      "AAircraftMaster::GetIsValidTargetAcquisition", this);
	return false;
}

UBombComponent* AAircraftMaster::GetBombComponent() const
{
	return M_AircraftBombComponent;
}

void AAircraftMaster::TerminateReturnToBase()
{
	Super::TerminateReturnToBase();

	TerminateReturnToBase_CheckLandedAndMovementState();

	if (M_LandedState == EAircraftLandingState::VerticalLanding)
	{
		// We are still landing while the return was cancelled; set to lif off immediately.
		CancelReturnToBase_VtoBackToAirborne();
	}

	// If our current Move-To was the RTB navigation, abort it cleanly
	if (M_AircraftReturnData.bNavigatingToSocket && M_MovementState == EAircraftMovementState::MovingTo)
	{
		// Only clear movement state to idle if we did not yet land.
		CleanUpMoveAndSwitchToIdle();
	}
	if (M_LandedState == EAircraftLandingState::WaitForBayToOpen)
	{
		// Ensure that the owner cancels pending landing for us.
		if (M_AircraftOwner.IsValid())
		{
			M_AircraftOwner->CancelPendingLandingFor(this, /*bCloseDoor=*/true);
		}
		// Start idle circling. Make sure the landed state is set back to airborne. (no more waiting for bay doors).
		UpdateLandedState(EAircraftLandingState::Airborne);
		SetMovementToIdle();
	}
	M_AircraftMoveData.Reset();

	// Clear any queued post-VTO action that might have been set for RTB
	M_PendingPostLiftOffAction.Reset();

	// Drop RTB state
	M_AircraftReturnData.Reset();
}


// ---------- Change ownership ----------

void AAircraftMaster::SetOwnerAircraft(UAircraftOwnerComp* NewOwner)
{
	// Early out if unchanged
	if (M_AircraftOwner.Get() == NewOwner)
	{
		return;
	}

	// If we had an old owner, make sure their map is clean (they already do that defensively).
	M_AircraftOwner = NewOwner;
	const EAbilityID PreviousOwnerAbility = HasAbility(EAbilityID::IdReturnToBase)
		                                        ? EAbilityID::IdReturnToBase
		                                        : EAbilityID::IdAircraftOwnerNotExpanded;
	EAbilityID NewOwnerAbility = EAbilityID::IdAircraftOwnerNotExpanded;
	if (M_AircraftOwner.IsValid())
	{
		NewOwnerAbility = EAbilityID::IdReturnToBase;
	}
	SwapAbility(PreviousOwnerAbility, NewOwnerAbility);
}

// ---------- Extracted VTO ----------

void AAircraftMaster::StartVto()
{
	if (not EnsureAircraftMovementIsValid() || M_RunwayTakeOff.GetIsActive())
	{
		return;
	}
	// Don’t recompute apex mid-VTO / bay-wait
	if (M_LandedState == EAircraftLandingState::VerticalTakeOff ||
		M_LandedState == EAircraftLandingState::WaitForBayToOpen)
	{
		RTSFunctionLibrary::ReportWarning(
			"Attempted to call StartVTO on an aircraft already taking off or waiting for bay to open."
			"\n aircraft name: " + GetName());
		return;
	}

	// Prepare takeoff apex & timing
	M_AircraftLandedData.LandedPosition = GetActorLocation();
	const float Apex = M_AircraftMovementSettings.TakeOffHeight;
	const float GroundZ = M_AircraftLandedData.LandedPosition.Z;

	SetTargetAirborneHeight(GroundZ + Apex);
	M_AircraftLandedData.LandedRotation = GetActorRotation();

	// Kick the usual prepare timer path
	const float PrepTime = M_AircraftMovementSettings.VtoPrepareTime;
	SetVtoTimer(PrepTime);

	if constexpr (DeveloperSettings::Debugging::GAircraftMovement_Compile_DebugSymbols)
	{
		const FVector TargetLocation = FVector(GetActorLocation().X, GetActorLocation().Y, GroundZ + Apex);
		DrawDebugSphere(GetWorld(), TargetLocation, 50.f, 12, FColor::Cyan, false, 20.f, 0, 1.f);
	}
}

void AAircraftMaster::ChangeOwnerForAircraft(UAircraftOwnerComp* NewOwner)
{
	if (not EnsureValidChangeOwnerRequest(NewOwner))
	{
		return;
	}
	if (M_AircraftOwner.IsValid())
	{
		ChangeOwner_FirstClearOldOwner(NewOwner);
		return;
	}
	// No previous owner data to clear.
	// Reset the aircraft to idle.
	SetUnitToIdle();
	if (M_LandedState == EAircraftLandingState::Landed)
	{
		// Grounded: start VTO and switch owner after lift-off.
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::ChangeOwner, NewOwner);
		StartVto();
		return;
	}
	// already VTO from previous action or VTO from SetUnitToIdle while performing a landing?
	if (M_LandedState == EAircraftLandingState::VerticalTakeOff ||
		M_LandedState == EAircraftLandingState::WaitForBayToOpen)
	{
		// Already taking off; just set the new owner to switch to after lift-off.
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::ChangeOwner, NewOwner);
		return;
	}

	// This also sets the pointer to the new owner on this aircraft.
	const bool bChangeOwnerSuccess = NewOwner->OnAircraftChangesToThisOwner(this);
	if (not bChangeOwnerSuccess)
	{
		FRTSAircraftHelpers::AircraftDebug("Failed to change the owner for aircraft: " + GetName() +
			" to new owner: " + NewOwner->GetName() + "\n setting to idle movement.");
		SetMovementToIdle();
		return;
	}
	// Success; update landing Position.
	UpdateLandingPositionForNewOwner(NewOwner);
	// Force move to new owner.
	ReturnToBase(true);
}

void AAircraftMaster::OnOwnerDies(const UAircraftOwnerComp* DeadOrInvalidOwner)
{
	if (!DeadOrInvalidOwner)
	{
		RTSFunctionLibrary::ReportError("OnOwnerDies called with null owner on " + GetName());
		return;
	}
	if (!M_AircraftOwner.IsValid() || M_AircraftOwner.Get() != DeadOrInvalidOwner)
	{
		const FString Curr = M_AircraftOwner.IsValid() ? M_AircraftOwner->GetName() : FString("None");
		RTSFunctionLibrary::ReportError("OnOwnerDies non-matching owner on " + GetName()
			+ " (DeadOwner=" + DeadOrInvalidOwner->GetName() + ", CurrentOwner=" + Curr + ")");
		return;
	}

	// Clear pending VTO timer
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AircraftLandedData.Vto_PrepareHandle);
	}

	const EAircraftLandingState State = M_LandedState;
	const bool bAirborneOrWaiting =
		(State == EAircraftLandingState::Airborne || State == EAircraftLandingState::WaitForBayToOpen);

	// Clear the owner pointer right away to avoid any re-entrant duplicate notifications.
	ClearOwnerAircraft();

	if (bAirborneOrWaiting)
	{
		OnOwnerDies_ResetToIdleAirborne();
		return;
	}

	Destroy();
}

void AAircraftMaster::OnOwnerStartPackingUp(const UAircraftOwnerComp* OwnerPackingUp)
{
	if (!OwnerPackingUp)
	{
		RTSFunctionLibrary::ReportError("OnOwnerStartPackingUp called with null owner on " + GetName());
		return;
	}
	if (!M_AircraftOwner.IsValid() || M_AircraftOwner.Get() != OwnerPackingUp)
	{
		const FString Curr = M_AircraftOwner.IsValid() ? M_AircraftOwner->GetName() : FString("NOTVALID");
		RTSFunctionLibrary::ReportError("OnOwnerStartPackingUp non-matching owner on " + GetName()
			+ " (OwnerPackingUp=" + OwnerPackingUp->GetName() + ", CurrentOwner=" + Curr + ")");
		return;
	}
	ClearOwnerAircraft();
	switch (M_LandedState)
	{
	case EAircraftLandingState::None:
		RTSFunctionLibrary::ReportError("landed state none! for aircraft at OnOwnerStartPackingUp");
		return;
	case EAircraftLandingState::Landed:
		// No post lift off action; the aircraft will entry idle when lift off is complete.
		M_PendingPostLiftOffAction.Reset();
		StartVto();
		break;
	case EAircraftLandingState::VerticalTakeOff:
		// To terminate return to base. Which will VTO back to airborne.
		SetUnitToIdle();
		break;
	case EAircraftLandingState::Airborne:
		break;
	case EAircraftLandingState::WaitForBayToOpen:
		// No post lift off action; the aircraft will entry idle when lift off is complete.
		// Could have been set to changed owner for which we are now performing the landing.
		M_PendingPostLiftOffAction.Reset();
		// To terminate return to base. Which will VTO back to airborne.
		SetUnitToIdle();
		break;
	case EAircraftLandingState::VerticalLanding:
		// No post lift off action; the aircraft will entry idle when lift off is complete.
		// Could have been set to changed owner for which we are now performing the landing.
		M_PendingPostLiftOffAction.Reset();
		// To terminate return to base. Which will VTO back to airborne.
		SetUnitToIdle();
		break;
	}
}


// ---------- Return-to-base flow ----------


void AAircraftMaster::StartNavigatingToBase()
{
	if (not GetIsValidAircraftOwner() || not M_AircraftOwner->IsAircraftAllowedToLandHere(this))
	{
		// No owner -> nothing to return to
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}

	// (Re)read socket index after potential assignment
	const int32 SocketIndex = M_AircraftOwner->GetAssignedSocketIndex(this);
	if (SocketIndex == INDEX_NONE)
	{
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}

	// Cache RTB state (do NOT set bWaitingForDoor yet — we haven’t asked to open)
	M_AircraftReturnData.TargetOwner = M_AircraftOwner;
	M_AircraftReturnData.SocketIndex = SocketIndex;
	M_AircraftReturnData.bNavigatingToSocket = true;

	// Compute the *air* position above our bay (XY from socket, Z = our cruise/airborne height)
	FVector SocketGround;
	if (not M_AircraftOwner->GetSocketWorldLocation(SocketIndex, SocketGround))
	{
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}
	const FVector FlightTarget(SocketGround.X, SocketGround.Y, GetMoveToZValue());

	// Drive the regular Move-To pipeline with this target
	M_AircraftMoveData.SetTargetPoint(FlightTarget);

	StartMoveTo();
}


void AAircraftMaster::StartVerticalLanding()
{
	if (not EnsureAircraftMovementIsValid() || not EnsureAnimInstanceIsValid())
	{
		return;
	}
	M_AircraftMovement->KillMovement();
	const FVector StartLocation = FVector(M_AircraftLandedData.LandedPosition.X, M_AircraftLandedData.LandedPosition.Y,
	                                      GetActorLocation().Z);
	const FRotator StartRotation = M_AircraftLandedData.LandedRotation;
	SetActorTransform(FTransform(StartRotation, StartLocation, GetActorScale3D()));
	// Start landing animation and timed vertical descent.
	const float LandingTime = ComputeTimeToAirborne(M_AircraftLandedData.LandedPosition.Z, GetActorLocation().Z);
	M_NetFlightSeconds = LandingTime;
	M_AnimInstAircraft->OnStartLanding(LandingTime);
	// Starts the decent in the tick function.
	UpdateLandedState(EAircraftLandingState::VerticalLanding);
}


URTSExperienceComp* AAircraftMaster::GetExperienceComponent() const
{
	return ExperienceComponent;
}

void AAircraftMaster::OnUnitLevelUp(const int32 Level, const EVeterancyIconSet IconSetUsed)
{
	BP_OnUnitLevelUp();
}

void AAircraftMaster::OnAnyActorKilledByAircraft(AActor* KilledActor)
{
	IExpOnKilledActor(KilledActor);
}

void AAircraftMaster::OnVtoCompleted(const float TargetZ)
{
	if (not EnsureAnimInstanceIsValid())
	{
		return;
	}
	M_AnimInstAircraft->OnVtoComplete();
	UpdateLandedState(EAircraftLandingState::Airborne);
	SetActorLocation({GetActorLocation().X, GetActorLocation().Y, TargetZ});
	M_AircraftMovement->OnVerticalTakeOffCompleted();

	FRTSAircraftHelpers::AircraftDebug(TEXT("Vertical Takeoff Complete"), FColor::Green);
	IssuePostLifOffAction();
	AircraftDrop_OnVtoCompleted();
	BP_OnVtoCompleted();
}

void AAircraftMaster::PostInit_InitWeaponInitAnim()
{
	if (not IsValid(M_AircraftMesh))
	{
		return;
	}
	const auto Instance = M_AircraftMesh->GetAnimInstance();
	if (not Instance)
	{
		RTSFunctionLibrary::ReportError("Invalid anim instance on aircraft");
		return;
	}
	UAircraftAnimInstance* AircraftAnimInst = Cast<UAircraftAnimInstance>(Instance);
	M_AnimInstAircraft = AircraftAnimInst;
	if (EnsureAnimInstanceIsValid())
	{
		M_AnimInstAircraft->Init(this);
	}
	if (not EnsureAircraftWeaponIsValid())
	{
		return;
	}
	M_AircraftWeapon->InitAircraftWeaponComponent(this, M_AircraftMesh);
	// Find bomb component
	M_AircraftBombComponent = FindComponentByClass<UBombComponent>();
}

void AAircraftMaster::UpdateLandedState(const EAircraftLandingState NewState)
{
	M_LandedState = NewState;
	if (NewState != EAircraftLandingState::Airborne)
	{
		// Terrain following does not run in these states; no climb may carry over into the next flight.
		M_TerrainFollow.Suspend();
	}
	UpdateFowVisionRadiusForLandedState();
	UpdateAircraftWeaponWithLandedState();
	UpdateAircraftAnimationWithLandedState();
}


void AAircraftMaster::CleanUpMoveAndSwitchToIdle()
{
	SetMovementToIdle();
	FRTSAircraftHelpers::AircraftDebug(TEXT("Move-To Complete"), FColor::Yellow);
}

void AAircraftMaster::OnMoveCompleted()
{
	// If the finished Move-To was our RTB navigation, handle that flow instead of completing a Move command.
	if (M_AircraftReturnData.TargetOwner.IsValid() && M_AircraftReturnData.bNavigatingToSocket)
	{
		OnReturnToBase_MoveCompleted();
		return;
	}

	if (M_CarpetBombingState.Phase != EAircraftCarpetBombingPhase::Inactive)
	{
		CarpetBombing_HandleMoveCompleted();
		return;
	}

	if (M_StrafeState.bM_IsRetreatingToDestroy)
	{
		M_StrafeState.bM_IsRetreatingToDestroy = false;
		Destroy();
		return;
	}

	if (M_AircraftDropRequest.State == EAircraftDropRequestState::MovingToDropLocation ||
		M_AircraftDropRequest.State == EAircraftDropRequestState::Retreating)
	{
		AircraftDrop_OnMoveCompleted();
		return;
	}

	// Normal Move command completion 
	DoneExecutingCommand(EAbilityID::IdMove);
}


void AAircraftMaster::StartMoveTo()
{
	M_AircraftMoveData.Path.Owner = this;
	M_MovementState = EAircraftMovementState::MovingTo;
	PreparePathPlanning(M_AircraftMoveData.Path);
	FRotator StartRotation;
	const FVector StartLocation = OnMoveStartGetLocationAndRotation(StartRotation, GetActorLocation(),
	                                                                GetActorRotation());
	M_AircraftMoveData.StartPathFinding(StartLocation, StartRotation,
	                                    M_AircraftMovementSettings.BezierCurveSettings,
	                                    M_AircraftMovementSettings.DeadZoneSettings);

	M_AircraftMovement->MaxSpeed = M_AircraftMovementSettings.MaxMoveSpeed;
	M_AircraftMovement->Acceleration = M_AircraftMovementSettings.Acceleration;
	M_AircraftMovement->Deceleration = M_AircraftMovementSettings.Deceleration;

	FRTSAircraftHelpers::AircraftDebug(TEXT("Beginning Move-To via Spline"), FColor::Cyan);
}

FVector AAircraftMaster::OnMoveStartGetLocationAndRotation(
	FRotator& OutRotation,
	const FVector& CurrentLocation,
	const FRotator& CurrentRotation)
{
	if (FMath::IsNearlyZero(M_AircraftLandedData.TargetAirborneHeight))
	{
		RTSFunctionLibrary::ReportError(
			"Target Airborne Height is zero in AAircraftMaster::OnMoveStartGetLocationAndRotation. "
			"Ensure to set the target airborne height before calling this function.");
		SetTargetAirborneHeight(M_AircraftMovementSettings.TakeOffHeight);
	}
	if (GetIsFlightModelActive())
	{
		// The path starts where the aircraft is, at cruise height, along its flight: the flight model climbs or
		// descends into it at its own pitch limits, so no offset start point (which made a kink) is needed.
		OutRotation = GetFlightPlanningRotation();
		return FVector(CurrentLocation.X, CurrentLocation.Y, M_AircraftLandedData.TargetAirborneHeight);
	}
	const float DeltaZ = M_AircraftLandedData.TargetAirborneHeight - CurrentLocation.Z;
	FVector OutLocation;

	if (FMath::Abs(DeltaZ) > 1.f)
	{
		// --- Height recovery path ---

		// Use IdleBankAngle as the recovery pitch magnitude.
		// Clamp to a safe range so tan() is well-behaved.
		const float MinPitchDeg = 1.f; // avoid tan(0)
		const float MaxPitchDeg = 85.f; // avoid near-vertical
		const float RecoveryPitchAbs =
			FMath::Clamp(FMath::Abs(M_AircraftMovementSettings.IdleBankAngle), MinPitchDeg, MaxPitchDeg);

		// tan(theta) = |DeltaZ| / HorizontalDistance  ->  HorizontalDistance = |DeltaZ| / tan(theta)
		const float PitchRad = FMath::DegreesToRadians(RecoveryPitchAbs);
		const float TanPitch = FMath::Max(FMath::Tan(PitchRad), KINDA_SMALL_NUMBER);
		const float HorizontalDistance = FMath::Abs(DeltaZ) / TanPitch;

		// Decide which global axis we travel along (X or Y) based on which one the yaw is most aligned with.
		const float YawRad = FMath::DegreesToRadians(CurrentRotation.Yaw);
		const float CosYaw = FMath::Cos(YawRad); // alignment with +X
		const float SinYaw = FMath::Sin(YawRad); // alignment with +Y

		OutLocation = CurrentLocation;

		if (FMath::Abs(CosYaw) >= FMath::Abs(SinYaw))
		{
			// Move purely along world X. Sign matches facing (forward/back along X).
			const float DirX = FMath::Sign(CosYaw);
			OutLocation.X += DirX * HorizontalDistance;
		}
		else
		{
			// Move purely along world Y. Sign matches facing (forward/back along Y).
			const float DirY = FMath::Sign(SinYaw);
			OutLocation.Y += DirY * HorizontalDistance;
		}

		// Snap Z to target height.
		OutLocation.Z = M_AircraftLandedData.TargetAirborneHeight;

		// Keep yaw, zero roll, apply pitch that points toward the target height.
		// Note: In UE, negative pitch looks "up" and positive looks "down".
		OutRotation = CurrentRotation;
		OutRotation.Roll = 0.f;
		OutRotation.Pitch = (DeltaZ > 0.f) ? -RecoveryPitchAbs : RecoveryPitchAbs;

		return OutLocation;
	}
	OutLocation = CurrentLocation;
	OutLocation.Z = M_AircraftLandedData.TargetAirborneHeight;
	OutRotation = CurrentRotation;
	OutRotation.Pitch = 0.f;
	return OutLocation;
}

void AAircraftMaster::StartAttackGround()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	FRotator StartRotation;
	const FVector StartLocation = OnMoveStartGetLocationAndRotation(StartRotation, GetActorLocation(),
	                                                                GetActorRotation());
	M_MovementState = EAircraftMovementState::AttackMove;
	M_AircraftMovement->MaxSpeed = M_AircraftMovementSettings.MaxMoveSpeed;
	M_AircraftMovement->Acceleration = M_AircraftMovementSettings.Acceleration;
	M_AircraftMovement->Deceleration = M_AircraftMovementSettings.Deceleration;
	PreparePathPlanning(M_AircraftAttackData.Path);
	M_AircraftAttackData.StartPathFindingToLocation(StartLocation, StartRotation,
	                                                M_AircraftMovementSettings.BezierCurveSettings,
	                                                CannonRun_GetPlannedAttackSettings(
		                                                StartLocation, M_AircraftAttackData.TargetLocation),
	                                                M_AircraftMovementSettings.DeadZoneSettings);
	constexpr int32 TargetPointIndex = 1;
	if (M_AircraftAttackData.Path.PathPoints.IsValidIndex(TargetPointIndex))
	{
		AttackMove_IssueActionForNewTargetPoint(M_AircraftAttackData.Path.PathPoints[TargetPointIndex]);
	}
}

void AAircraftMaster::IssuePostLiftOffAttackGroundAction()
{
	if (M_StrafeState.bM_IsStrafing)
	{
		Strafe_StartAttackRun();
		return;
	}

	StartAttackGround();
}


void AAircraftMaster::StartAttackActor()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	if (not M_AircraftAttackData.IsTargetActorVisible(RTSComponent->GetOwningPlayer()))
	{
		DoneExecutingCommand(EAbilityID::IdAttack);
		return;
	}

	// Before the start location: a hunting attack after a strafe lowers the cruise height the path is planned at.
	Strafe_ApplyHuntDiveProfile();
	FRotator StartRotation;
	const FVector StartLocation = OnMoveStartGetLocationAndRotation(StartRotation, GetActorLocation(),
	                                                                GetActorRotation());
	M_MovementState = EAircraftMovementState::AttackMove;
	M_AircraftMovement->MaxSpeed = M_AircraftMovementSettings.MaxMoveSpeed;
	M_AircraftMovement->Acceleration = M_AircraftMovementSettings.Acceleration;
	M_AircraftMovement->Deceleration = M_AircraftMovementSettings.Deceleration;
	PreparePathPlanning(M_AircraftAttackData.Path);
	const bool bIsAirToAir = M_AircraftAttackData.TargetActor->IsA<AAircraftMaster>();
	M_AircraftAttackData.StartPathFinding(StartLocation, StartRotation,
	                                      M_AircraftMovementSettings.BezierCurveSettings,
	                                      bIsAirToAir
		                                      ? M_AircraftMovementSettings.AttackMoveSettings
		                                      : CannonRun_GetPlannedAttackSettings(
			                                      StartLocation, M_AircraftAttackData.TargetActor->GetActorLocation()),
	                                      M_AircraftMovementSettings.DeadZoneSettings);
	constexpr int32 TargetPointIndex = 1;
	if (M_AircraftAttackData.Path.PathPoints.IsValidIndex(TargetPointIndex))
	{
		AttackMove_IssueActionForNewTargetPoint(M_AircraftAttackData.Path.PathPoints[TargetPointIndex]);
	}
}


void AAircraftMaster::IssuePostLifOffAction()
{
	switch (M_PendingPostLiftOffAction.GetAction())
	{
	case EPostLiftOffAction::Move:
		StartMoveTo();
		break;

	case EPostLiftOffAction::Attack:
		StartAttackActor();
		break;

	case EPostLiftOffAction::AttackGround:
		IssuePostLiftOffAttackGroundAction();
		break;

	case EPostLiftOffAction::ChangeOwner:
		PostLiftOff_ChangeOwner();
		break;

	default:
		SetMovementToIdle();
		break;
	}
	M_PendingPostLiftOffAction.Reset();
}


void AAircraftMaster::Tick_ProjectDecalToLandscape(const float DeltaTime)
{
	if (not EnsureSelectionDecalIsValid() || not GetWorld())
	{
		return;
	}
	const float DeltaZ = M_AircraftMovementSettings.TakeOffHeight * 2;
	const FVector CurrentLocation = GetActorLocation();
	const FVector ProjectionLocation = FVector(CurrentLocation.X, CurrentLocation.Y, CurrentLocation.Z - DeltaZ);
	// Line trace to the ECC_Landscape to find the ground below the aircraft.
	FCollisionQueryParams TraceParams(FName(TEXT("SelectionDecalTrace")), false, nullptr);
	TraceParams.bReturnPhysicalMaterial = false;

	// Define the delegate using a lambda
	FTraceDelegate TraceDelegate;
	TWeakObjectPtr<AAircraftMaster> WeakThis(this);
	auto OnAsyncTrace = [WeakThis](const FTraceHandle& TraceHandle,
	                               FTraceDatum& TraceDatum)-> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		if (TraceDatum.OutHits.IsEmpty())
		{
			FRTSAircraftHelpers::AircraftDebug("Could not hit landscape when tracing for selection decal position!"
				"trace datum (async trace) is empty.");
			return;
		}
		WeakThis->OnLandscapeTraceHit(TraceDatum.OutHits[0]);
	};
	TraceDelegate.BindLambda(OnAsyncTrace);

	// Perform the async trace
	GetWorld()->AsyncLineTraceByChannel(
		EAsyncTraceType::Single,
		CurrentLocation,
		ProjectionLocation,
		COLLISION_TRACE_LANDSCAPE,
		TraceParams,
		FCollisionResponseParams::DefaultResponseParam,
		&TraceDelegate
	);
}

void AAircraftMaster::Tick_VerticalTakeOff(float DeltaTime)
{
	if (not EnsureAircraftMovementIsValid())
	{
		return;
	}

	const float CurrentZ = GetActorLocation().Z;
	const float TargetZ = M_AircraftLandedData.TargetAirborneHeight;
	const float Acceleration = M_AircraftMovementSettings.VerticalAcceleration;
	const float MaxSpeed = M_AircraftMovementSettings.MaxVerticalTakeOffSpeed;

	const bool bReached = M_AircraftMovement->TickVerticalTakeOff(DeltaTime, CurrentZ, TargetZ, Acceleration, MaxSpeed);
	if (bReached)
	{
		OnVtoCompleted(TargetZ);
	}
}

void AAircraftMaster::InitIdleCircleFromCurrentPose()
{
	// Center the circle around current location
	M_AircraftIdleData.CenterPoint = GetActorLocation();

	// Choose CW/CCW to minimize roll change from current roll
	const FRotator Rot = GetActorRotation();
	const float BankTargetLeft = M_AircraftMovementSettings.IdleBankAngle; // + roll
	const float BankTargetRight = -M_AircraftMovementSettings.IdleBankAngle; // - roll
	const float DistLeft = FMath::Abs(BankTargetLeft - Rot.Roll);
	const float DistRight = FMath::Abs(BankTargetRight - Rot.Roll);
	const float TurnSign = (DistLeft <= DistRight) ? 1.f : -1.f;

	// Start angle so the first tangent matches current forward (zero initial bank jerk)
	const float YawRad = FMath::DegreesToRadians(Rot.Yaw);
	M_AircraftIdleData.CurrentAngle = TurnSign * YawRad;
}

void AAircraftMaster::Tick_IdleCircling(float DeltaTime)
{
	if (not EnsureAircraftMovementIsValid())
	{
		return;
	}
	if (GetIsFlightModelActive())
	{
		Tick_IdleCircling_FlightModel(DeltaTime);
		return;
	}

	// Circle parameters
	const float Radius = M_AircraftMovementSettings.IdleRadius;
	float& Angle = M_AircraftIdleData.CurrentAngle; // sign encodes CW/CCW
	const FVector Center = M_AircraftIdleData.CenterPoint;
	const float MovementSpeed = M_AircraftMovementSettings.MaxMoveSpeed *
		M_AircraftMovementSettings.IdleMovementSpeedMlt;

	// --- Grace period scale (0..1), ramps from GraceMinSteerScale -> 1 over GraceTotalDuration
	float SteerScale = 1.f;
	if (M_AircraftIdleData.GraceTimeRemaining > 0.f &&
		M_AircraftIdleData.GraceTotalDuration > KINDA_SMALL_NUMBER)
	{
		const float t = 1.f - (M_AircraftIdleData.GraceTimeRemaining / M_AircraftIdleData.GraceTotalDuration);
		SteerScale = FMath::Lerp(M_AircraftIdleData.GraceMinSteerScale, 1.f, t);
		M_AircraftIdleData.GraceTimeRemaining = FMath::Max(0.f, M_AircraftIdleData.GraceTimeRemaining - DeltaTime);
	}

	// Angular speed and signed integration (CW if Angle<0, CCW if Angle>=0)
	const float FullCircleTime = (2.f * PI * Radius) / FMath::Max(MovementSpeed, KINDA_SMALL_NUMBER);
	const float AngularSpeed = (2.f * PI) / FMath::Max(FullCircleTime, KINDA_SMALL_NUMBER);
	const float TurnSign = (Angle >= 0.f) ? 1.f : -1.f;

	// During grace, advance the sweep more slowly
	Angle += TurnSign * AngularSpeed * SteerScale * DeltaTime;

	// Next target point on circle at our altitude
	const FVector CurrentLoc = GetActorLocation();
	const FVector NextPoint(
		Center.X + Radius * FMath::Cos(Angle),
		Center.Y + Radius * FMath::Sin(Angle),
		CurrentLoc.Z
	);
	const FVector Dir = (NextPoint - CurrentLoc).GetSafeNormal();

	// Build desired rotation
	FRotator DesiredRot;
	DesiredRot.Yaw = Dir.Rotation().Yaw;
	DesiredRot.Pitch = TerrainFollow_GetClimbPitch();

	// Gracefully ramp roll toward signed idle bank
	const float TargetRoll = (M_AircraftMovementSettings.IdleBankAngle * TurnSign) * SteerScale;
	const float BaseInterpSpeed = M_AircraftMovementSettings.BankInterpSpeed;
	// Reduce rotation interpolation aggressiveness during grace (but keep a small floor)
	const float InterpSpeed = FMath::Max(0.25f, BaseInterpSpeed * SteerScale);
	const float NewRoll = FMath::FInterpTo(GetActorRotation().Roll, TargetRoll, DeltaTime, InterpSpeed);
	DesiredRot.Roll = NewRoll;

	// Apply movement + rotation smoothing (scale steering force during grace)
	M_AircraftMovement->AddInputVector(Dir * SteerScale);
	const FRotator CurrentRot = GetActorRotation();
	const FRotator NewRotation = FMath::RInterpTo(CurrentRot, DesiredRot, DeltaTime, InterpSpeed);
	SetActorRotation(NewRotation);
}

void AAircraftMaster::SetVtoTimer(const float TimeTillStartVto)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetWorld())
	{
		return;
	}

	// Guard: if VTO is already in progress, do NOT re-arm another prepare/VTO.
	if (M_LandedState == EAircraftLandingState::VerticalTakeOff)
	{
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(M_AircraftLandedData.Vto_PrepareHandle);
	M_AircraftLandedData.Vto_PrepareHandle.Invalidate();


	if (TimeTillStartVto <= 0.f)
	{
		OnVtoStart();
		return;
	}
	TWeakObjectPtr<AAircraftMaster> WeakThis(this);
	auto OnVtoPrepComplete = [WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnVtoStart();
	};
	FTimerDelegate VtoPrepDelegate;
	VtoPrepDelegate.BindLambda(OnVtoPrepComplete);
	GetWorld()->GetTimerManager().SetTimer(
		M_AircraftLandedData.Vto_PrepareHandle,
		VtoPrepDelegate,
		TimeTillStartVto, false);
	OnPrepareVto(TimeTillStartVto);
}

void AAircraftMaster::OnPrepareVto(const float PrepTime)
{
	if (not EnsureAnimInstanceIsValid())
	{
		return;
	}

	M_AnimInstAircraft->OnPrepareVto(PrepTime);
	VerticalText_PrepTakeOff();
	BP_OnPrepareVto();
}

void AAircraftMaster::OnVtoStart()
{
	if (not EnsureAnimInstanceIsValid())
	{
		return;
	}
	// start VTO -> EAircraftLandingState::VerticalTakeOff tells tick to start.

	ReloadManager.OnAircraftTakeOff(this);
	UpdateLandedState(EAircraftLandingState::VerticalTakeOff);
	M_NetFlightSeconds = ComputeTimeToAirborne(GetActorLocation().Z, M_AircraftLandedData.TargetAirborneHeight);
	M_AnimInstAircraft->OnVtoStart(M_NetFlightSeconds);
	BP_OnVtoStart();
}


void AAircraftMaster::Tick_MoveTo(const float DeltaTime)
{
	if (GetIsFlightModelActive())
	{
		Tick_FlyPath(M_AircraftMoveData.Path, false, DeltaTime);
		return;
	}
	auto& Path = M_AircraftMoveData.Path;
	auto& Points = Path.PathPoints;
	int32& CurrentPathIndex = Path.CurrentPathIndex;
	const int32 MaxIndex = Points.Num() - 1;

	// if we have no more segments left, bail
	if (CurrentPathIndex >= MaxIndex)
	{
		RTSFunctionLibrary::ReportError("index out of bounds in AAircraftMaster::Tick_MoveTo. ");
		return;
	}

	const FVector PrevLoc = Points[CurrentPathIndex].Location;
	const FVector NextLoc = Points[CurrentPathIndex + 1].Location;
	float DistanceToNext;
	const float Ratio = GetRatioSegmentCompleted(PrevLoc, NextLoc, DistanceToNext);

	// if we’re within acceptance radius or fully past it, advance to the next point
	if (DistanceToNext <= M_AircraftMovementSettings.PathPointAcceptanceRadius || Ratio >= 1.f)
	{
		const bool bIsNotFinalSegment = (CurrentPathIndex + 1 < MaxIndex);
		if (Ratio >= 1 && bIsNotFinalSegment)
		{
			OnPointOvershot_AdjustFutureRotation(Path.PathPoints[CurrentPathIndex + 1],
			                                     Path.PathPoints[CurrentPathIndex + 2]);
		}
		// reset segment start rotation so next segment blends smoothly
		CurrentPathIndex++;
		// if that was the last index, we’re done
		if (CurrentPathIndex >= MaxIndex)
		{
			OnMoveCompleted();
			return;
		}
		return;
	}

	const FAircraftPathPoint NextPoint = Points[CurrentPathIndex + 1];
	M_AircraftMovement->TickMovement_Homing(NextPoint, DeltaTime, TerrainFollow_GetClimbPitch());
}

void AAircraftMaster::Tick_AttackMove(const float DeltaTime)
{
	if (GetIsFlightModelActive())
	{
		Tick_FlyPath(M_AircraftAttackData.Path, true, DeltaTime);
		return;
	}
	auto& Path = M_AircraftAttackData.Path;
	auto& Points = Path.PathPoints;
	int32& CurrentPathIndex = Path.CurrentPathIndex;
	const int32 MaxIndex = Points.Num() - 1;

	// if we have no more segments left, bail
	if (CurrentPathIndex >= MaxIndex)
	{
		RTSFunctionLibrary::ReportError("index out of bounds in AAircraftMaster::Tick_AttackMove. ");
		return;
	}

	const FVector PrevLoc = Points[CurrentPathIndex].Location;
	const FVector NextLoc = Points[CurrentPathIndex + 1].Location;
	float DistanceToNext;
	const float Ratio = GetRatioSegmentCompleted(PrevLoc, NextLoc, DistanceToNext);


	// if we’re within acceptance radius or fully past it, advance to the next point
	if (DistanceToNext <= M_AircraftMovementSettings.PathPointAcceptanceRadius || Ratio >= 1.f)
	{
		const bool bIsNotFinalSegment = (CurrentPathIndex + 1 < MaxIndex);
		if (Ratio >= 1 && bIsNotFinalSegment)
		{
			OnPointOvershot_AdjustFutureRotation(Path.PathPoints[CurrentPathIndex + 1],
			                                     Path.PathPoints[CurrentPathIndex + 2]);
		}
		CurrentPathIndex++;
		// if that was the last index, we’re done
		if (CurrentPathIndex >= MaxIndex)
		{
			OnAttackMoveCompleted();
			return;
		}
		// We finished going from prev to next, in the next tick the next point will be the new prev and index + 1
		// will be the new next point.
		const int32 NewTargetPointIndex = CurrentPathIndex + 1;
		if (NewTargetPointIndex <= MaxIndex)
		{
			AttackMove_IssueActionForNewTargetPoint(Points[NewTargetPointIndex]);
		}
		return;
	}
	const FAircraftPathPoint NextPoint = Points[CurrentPathIndex + 1];
	M_AircraftMovement->TickMovement_Homing(NextPoint, DeltaTime, TerrainFollow_GetClimbPitch());
}

void AAircraftMaster::AttackMove_IssueActionForNewTargetPoint(const FAircraftPathPoint& NextPoint)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	EAirPathPointType NewPointType = NextPoint.PointType;
	switch (NewPointType)
	{
	case EAirPathPointType::Regular:
		break;
	case EAirPathPointType::Bezier:
		break;
	case EAirPathPointType::AttackDive:
		M_AttackPlansWithoutDive = 0;
		Strafe_OnAttackDiveStarted();
		Strafe_RecordDiveForTests();
		StartWeaponFire();
		break;
	case EAirPathPointType::GetOutOfDive:
		Strafe_OnDiveRecoveryStarted();
		if (not M_StrafeState.bM_DropBombsAtPullOut || GetCarriesRockets())
		{
			// Guns-only strafe (UGA_AircraftStrafing setting): the bombs stay on board. Rockets went off in the dive.
			break;
		}
		if (M_AircraftAttackData.bM_IsAttackGround)
		{
			StartBombThrowingAtLocation(M_AircraftAttackData.TargetLocation);
		}
		else
		{
			StartBombThrowing(M_AircraftAttackData.TargetActor);
		}
		break;
	}
	StopIssuedActionForNewType(NewPointType);
	if (NextPoint.IsDivePoint() || NextPoint.IsDiveRecoveryPoint())
	{
		// The dive aims from this frame on: no terrain climb may carry into it.
		M_TerrainFollow.Suspend();
	}
}

void AAircraftMaster::StopIssuedActionForNewType(const EAirPathPointType NewType)
{
	const bool bIsInDive = NewType == EAirPathPointType::AttackDive;
	const bool bIsGettingOutOfDive = NewType == EAirPathPointType::GetOutOfDive;
	if (IssuedActionsState.bM_AreBombsActive && not bIsGettingOutOfDive)
	{
		StopBombThrowing();
	}
	if (IssuedActionsState.bM_AreWeaponsActive && not bIsInDive)
	{
		StopWeaponFire();
	}
}

void AAircraftMaster::StopBombThrowing()
{
	if (not IsValidBombComponent())
	{
		return;
	}
	M_AircraftBombComponent->StopThrowingBombs();
	IssuedActionsState.bM_AreBombsActive = false;
}

#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster_StartWeaponFire.inl"
void AAircraftMaster::StopWeaponFire()
{
	FRTSAircraftHelpers::AircraftDebug("Stop fire", FColor::Purple);
	if (GetCarriesRockets())
	{
		M_AircraftBombComponent->StopThrowingBombs();
	}
	if (not EnsureAircraftWeaponIsValid())
	{
		return;
	}
	M_AircraftWeapon->AllWeaponsStopFire(true, true);
	IssuedActionsState.bM_AreWeaponsActive = false;
}


bool AAircraftMaster::GetIsHomingTargetLocation(const FAircraftPathPoint& NextPoint,
                                                const bool bIsMovingToFinalPoint)
{
	if (bIsMovingToFinalPoint)
	{
		return true;
	}
	// if( NextPoint.IsHomingPoint())
	// {
	// 	return true;
	// }
	const bool bIsAttackDive = NextPoint.PointType == EAirPathPointType::AttackDive;
	const bool bIsOutOfDive = NextPoint.PointType == EAirPathPointType::GetOutOfDive;
	return bIsAttackDive || bIsOutOfDive;
}

void AAircraftMaster::OnAttackMoveCompleted()
{
	FRTSAircraftHelpers::AircraftDebug("Attack Move path completed", FColor::Green);
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	if (M_StrafeState.bM_IsStrafing)
	{
		if (not M_StrafeState.bM_HasDivedThisRun)
		{
			// The path only brought the aircraft into dive range (spawned far out, or a U-turn): plan the same run
			// again from here instead of ending the strafe without a shot. TotalStrafeTime still ends it.
			Strafe_StartAttackRun();
			return;
		}
		if (M_StrafeState.bM_RepeatRunsOverTarget || CannonRun_TryPickNextRun())
		{
			Strafe_PrepareNextAttackRun();
			Strafe_StartAttackRun();
			return;
		}
		Strafe_CompleteInitialRunAndEnableAggro();
		return;
	}
	if (M_AircraftAttackData.bM_IsAttackGround)
	{
		StartAttackGround();
		return;
	}
	if (not M_AircraftAttackData.IsTargetActorVisible(RTSComponent->GetOwningPlayer()))
	{
		FRTSAircraftHelpers::AircraftDebug("Target no longer visible or valid; done with attack command.");
		DoneExecutingCommand(EAbilityID::IdAttack);
		return;
	}
	StartAttackActor();
}

void AAircraftMaster::CleanUpAttackAndSwitchToIdle()
{
	M_AttackPlansWithoutDive = 0;
	SetMovementToIdle();
	FRTSAircraftHelpers::AircraftDebug(TEXT("Attack command Complete"), FColor::Yellow);
}

float AAircraftMaster::GetMoveToZValue() const
{
	switch (M_LandedState)
	{
	case EAircraftLandingState::None:
		return GetActorLocation().Z + M_AircraftMovementSettings.TakeOffHeight;
	case EAircraftLandingState::Landed:
		// Calculate airborne height.
		return GetActorLocation().Z + M_AircraftMovementSettings.TakeOffHeight;
	// Falls through
	case EAircraftLandingState::Airborne:
	// Falls through
	case EAircraftLandingState::WaitForBayToOpen:
	case EAircraftLandingState::VerticalTakeOff:
		// Use the target airborne height as that is the height from which we will start flying.
		return M_AircraftLandedData.TargetAirborneHeight;
	case EAircraftLandingState::VerticalLanding:
		//todo when implementating landing logic; is this the best way of doing this?
		return M_AircraftLandedData.LandedPosition.Z + M_AircraftMovementSettings.TakeOffHeight;
	}
	RTSFunctionLibrary::ReportError("GetMoveToZValue called with invalid M_LandedState on " + GetName() +
		". Returning default value.");
	return M_AircraftLandedData.LandedPosition.Z + M_AircraftMovementSettings.TakeOffHeight;
}

float AAircraftMaster::GetRatioSegmentCompleted(const FVector& StartSegment, const FVector& EndSegment,
                                                float& OutDistanceToNext) const
{
	// how far along that segment are we?
	const float SegmentLen = FVector::Dist(StartSegment, EndSegment);
	const float Travelled = FVector::Dist(GetActorLocation(), StartSegment);
	OutDistanceToNext = FVector::Dist(GetActorLocation(), EndSegment);
	const float Ratio = (SegmentLen > KINDA_SMALL_NUMBER)
		                    ? FMath::Clamp(Travelled / SegmentLen, 0.f, 1.f)
		                    : 1.f;

	// if constexpr (DeveloperSettings::Debugging::GAircraftMovement_Compile_DebugSymbols)
	// {
	// 	const FString DebugString = "Ratio = " + FString::SanitizeFloat(Ratio) + "\n segmentlength: " +
	// 		FString::SanitizeFloat(SegmentLen) +
	// 		"\n travelled: " + FString::SanitizeFloat(Travelled) +
	// 		"\n Vel : " + FString::SanitizeFloat(GetVelocity().Length());
	// 	FRTSAircraftHelpers::AircraftDebug(DebugString);
	// }
	return Ratio;
}

void AAircraftMaster::OnPointOvershot_AdjustFutureRotation(
	FAircraftPathPoint& InOvershotPoint,
	FAircraftPathPoint& InFutureTargetPoint) const
{
	const FVector AircraftLocation = GetActorLocation();
	// Set to current to calculate future distances correctly from the point moved to the overshot location.
	InOvershotPoint.Location = AircraftLocation;

	// Save the roll as it may be designed in for example a bezier point.
	const float Roll = InFutureTargetPoint.Roll;
	// Help the aircraft get back on track by adjusting the rotation.
	FRotator Rot = UKismetMathLibrary::FindLookAtRotation(
		AircraftLocation,
		InFutureTargetPoint.Location);
	// Set the designed roll back to the future rotation.
	InFutureTargetPoint.Roll = Roll + Rot.Roll;
}

void AAircraftMaster::BeginPlay_InitAircraft(UMeshComponent* OverrideBombComponentMesh)
{
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not GameState || not GetIsValidRTSComponent())
	{
		return;
	}

	EAircraftSubtype AircraftSubtype = RTSComponent->GetSubtypeAsAircraftSubtype();
	const uint8 OwningPlayer = RTSComponent->GetOwningPlayer();
	const FAircraftData AircraftData = GameState->GetAircraftDataOfPlayer(AircraftSubtype, OwningPlayer);
	UnitCommandData->SetAbilities(AircraftData.Abilities);

	SetFullVisionRadius(AircraftData.VisionRadius);
	if (HealthComponent)
	{
		HealthComponent->InitHealthAndResistance(AircraftData.ResistancesAndDamageMlt, AircraftData.MaxHealth);
	}
	if (EnsureExperienceComponentIsValid())
	{
		const FTrainingOption UnitTypeAndSubtype = FTrainingOption(
			RTSComponent->GetUnitType(),
			static_cast<uint8>(AircraftSubtype)
		);
		ExperienceComponent->InitExperienceComponent(this, UnitTypeAndSubtype, OwningPlayer);
	}
	if (IsValidBombComponent())
	{
		if (IsValid(OverrideBombComponentMesh))
		{
			M_AircraftBombComponent->InitBombComponent(OverrideBombComponentMesh, RTSComponent->GetOwningPlayer());
		}
		else
		{
			M_AircraftBombComponent->InitBombComponent(M_AircraftMesh, RTSComponent->GetOwningPlayer());
		}
	}
}

void AAircraftMaster::BeginPlay_SetupWeaponHitCollision() const
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	const int32 OwningPlayer = RTSComponent->GetOwningPlayer();
	TArray<UPrimitiveComponent*> Primitives;
	GetComponents<UPrimitiveComponent>(Primitives);
	bool bFoundHitComponent = false;
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (not IsValid(Primitive))
		{
			continue;
		}
		const bool bIsWeaponHitComponent = Primitive->GetCollisionResponseToChannel(COLLISION_TRACE_PLAYER) == ECR_Block
			|| Primitive->GetCollisionResponseToChannel(COLLISION_TRACE_ENEMY) == ECR_Block;
		FRTS_CollisionSetup::SetupAircraftComponentCollision(Primitive, OwningPlayer, bIsWeaponHitComponent);
		bFoundHitComponent |= bIsWeaponHitComponent;
	}
	if (bFoundHitComponent || not EnsureAircraftMeshIsValid())
	{
		return;
	}
	// No component of the Blueprint takes weapon hits; the aircraft mesh and its physics bodies do.
	FRTS_CollisionSetup::SetupAircraftComponentCollision(M_AircraftMesh, OwningPlayer, true);
}

void AAircraftMaster::BeginPlay_PropagateStateToWpAndAnimInst() const
{
	UpdateAircraftWeaponWithLandedState();
	UpdateAircraftAnimationWithLandedState();
}

void AAircraftMaster::SwapAbilityToReturnToBase()
{
	if (not SwapAbility(EAbilityID::IdAircraftOwnerNotExpanded, EAbilityID::IdReturnToBase))
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to swap ability to return to base, but aircraft does not have the No Aircraft Owner Ability!"
			"\n Aircraft: " + GetName());
		return;
	}
}

void AAircraftMaster::SwapAbilityToNoOwner()
{
	if (not SwapAbility(EAbilityID::IdReturnToBase, EAbilityID::IdAircraftOwnerNotExpanded))
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to swap ability to no aircraft owner, but aircraft does not have the Return To Base Ability!"
			"\n Aircraft: " + GetName());
		return;
	}
}


bool AAircraftMaster::EnsureAircraftMovementIsValid() const
{
	if (not IsValid(M_AircraftMovement))
	{
		RTSFunctionLibrary::ReportError("AircraftMovement is not valid on " + GetName() +
			". Ensure that the AircraftMovement component is added and initialised correctly.");
		return false;
	}
	return true;
}

bool AAircraftMaster::EnsureSelectionDecalIsValid() const
{
	if (not IsValid(M_SelectionDecal))
	{
		return false;
	}
	return true;
}

bool AAircraftMaster::EnsureExperienceComponentIsValid() const
{
	if (not IsValid(ExperienceComponent))
	{
		RTSFunctionLibrary::ReportError("ExperienceComponent is not valid on " + GetName() +
			". Ensure that the ExperienceComponent is added and initialised correctly.");
		return false;
	}
	return true;
}

bool AAircraftMaster::IsIdleHover() const
{
	return M_AircraftMovementSettings.AirborneBehavior == EAircraftAirborneBehavior::Hover;
}

void AAircraftMaster::OnLandscapeTraceHit(const FHitResult& TraceHit) const
{
	if constexpr (DeveloperSettings::Debugging::GAircraftMovement_Compile_DebugSymbols)
	{
		DrawDebugSphere(GetWorld(), TraceHit.Location, 100.f, 12, FColor::Green, false, 5.f);
	}
	if (not M_SelectionDecal)
	{
		return;
	}
	M_SelectionDecal->SetWorldLocation(TraceHit.Location);
}

void AAircraftMaster::SetMovementToIdle()
{
	M_MovementState = EAircraftMovementState::Idle;
	if (GetIsFlightModelActive())
	{
		InitIdleCircleAlongFlight();
		return;
	}
	InitIdleCircleFromCurrentPose();

	// Configure soft-entry into idle circling
	M_AircraftIdleData.GraceTotalDuration = 0.8f; // seconds
	M_AircraftIdleData.GraceTimeRemaining = 0.8f; // start full
	M_AircraftIdleData.GraceMinSteerScale = 0.35f; // softer steering at start
}


void AAircraftMaster::ClearOwnerAircraft()
{
	M_AircraftOwner.Reset();
	// Did we have a valid owner to land on before?
	if (HasAbility(EAbilityID::IdReturnToBase))
	{
		SwapAbilityToNoOwner();
	}
}

bool AAircraftMaster::EnsureAircraftMeshIsValid() const
{
	if (not IsValid(M_AircraftMesh))
	{
		RTSFunctionLibrary::ReportError("AircraftMesh is not valid on " + GetName() +
			". Ensure that the AircraftMesh component is added and initialised correctly.");
		return false;
	}
	return true;
}

bool AAircraftMaster::EnsureAnimInstanceIsValid() const
{
	if (not IsValid(M_AnimInstAircraft))
	{
		RTSFunctionLibrary::ReportError("Anim instance is not set on aircraft!"
			"Ensure that the anim instance on the sk mesh derives"
			"from the correct base class!");
		return false;
	}
	return true;
}

bool AAircraftMaster::IsValidBombComponent() const
{
	if (not IsValid(M_AircraftBombComponent))
	{
		return false;
	}
	return true;
}

bool AAircraftMaster::EnsureAircraftWeaponIsValid() const
{
	if (not IsValid(M_AircraftWeapon))
	{
		RTSFunctionLibrary::ReportError("AircraftWeapon is not valid on " + GetName() +
			". Ensure that the AircraftWeapon component is added and initialised correctly.");
		return false;
	}
	return true;
}


bool AAircraftMaster::EnsureFowComponentIsValid() const
{
	if (not IsValid(FowComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"FowComponent",
			"AAircraftMaster::EnsureFowComponentIsValid");
		return false;
	}

	return true;
}

void AAircraftMaster::SetFullVisionRadius(const float NewFullVisionRadius)
{
	M_FullVisionRadius = NewFullVisionRadius;
	UpdateFowVisionRadiusForLandedState();
}

void AAircraftMaster::UpdateFowVisionRadiusForLandedState() const
{
	if (M_FullVisionRadius <= 0.f)
	{
		return;
	}

	if (not EnsureFowComponentIsValid())
	{
		return;
	}

	FowComponent->SetVisionRadius(GetVisionRadiusForCurrentLandedState());
}

float AAircraftMaster::GetVisionRadiusForCurrentLandedState() const
{
	if (M_LandedState == EAircraftLandingState::Landed)
	{
		return M_FullVisionRadius * AAircraftMasterFilePrivate::LandedAircraftVisionRadiusMultiplier;
	}

	return M_FullVisionRadius;
}

void AAircraftMaster::UpdateAircraftWeaponWithLandedState() const
{
	if (not EnsureAircraftWeaponIsValid())
	{
		return;
	}
	M_AircraftWeapon->UpdateLandedState(M_LandedState);
}

void AAircraftMaster::UpdateAircraftAnimationWithLandedState() const
{
	if (not EnsureAnimInstanceIsValid())
	{
		return;
	}
	M_AnimInstAircraft->UpdateLandedState(M_LandedState);
}

bool AAircraftMaster::EnsureValidChangeOwnerRequest(TWeakObjectPtr<UAircraftOwnerComp> NewOwner) const
{
	if (not NewOwner.IsValid())
	{
		RTSFunctionLibrary::ReportError("Attempted to change owner for aircraft with null owner!"
			"\n Aircraft: " + GetName() + "\n NewOwner is null.");
		return false;
	}
	UAircraftOwnerComp* NewOwnerPtr = NewOwner.Get();
	const bool bFull = NewOwner->IsAirBaseFull();
	const bool bIsPackedUp = NewOwner->IsAirbasePackedUp();
	if (bFull || bIsPackedUp)
	{
		RTSFunctionLibrary::DisplayNotification(FText::FromString(
			"Aircraft cannot change owner to the selected airbase as it is either full or packed up."
			"\n Aircraft: " + GetName() + "\n NewOwner: " + NewOwnerPtr->GetName() +
			"\n Full: " + (bFull ? "true" : "false") +
			"\n PackedUp: " + (bIsPackedUp ? "true" : "false")));
		return false;
	}
	// Already owned by this owner?
	if (M_AircraftOwner.IsValid() && M_AircraftOwner.Get() == NewOwnerPtr)
	{
		RTSFunctionLibrary::ReportError("Attempted to change owner for aircraft to the same owner!"
			"\n Aircraft: " + GetName() + "\n Owner: " + NewOwnerPtr->GetName());
		return false;
	}

	return true;
}

void AAircraftMaster::ChangeOwner_FirstClearOldOwner(UAircraftOwnerComp* NewOwner)
{
	// Terminate any previous command. If we were landing, termination triggers VTO instead.
	SetUnitToIdle();
	if (M_LandedState == EAircraftLandingState::Landed)
	{
		// We’re still on the ground: open doors then VTO.
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::ChangeOwner, NewOwner);

		float OpenAnimTime = 0.f;
		bool bWasDoorAlreadyOpen = false;
		if (M_AircraftOwner.IsValid())
		{
			M_AircraftOwner->RequestOpenBayDoorsNoPendingAction(this, bWasDoorAlreadyOpen, OpenAnimTime);
		}
		SetVtoTimer(OpenAnimTime);
		return;
	}
	if (M_LandedState == EAircraftLandingState::VerticalTakeOff)
	{
		// VTO already in progress (e.g., we cancelled a landing): just queue the action.
		// DO NOT call SetVtoTimer() again.
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::ChangeOwner, NewOwner);
		return;
	}

	// Airborne: perform the actual owner switch now.
	if (!RemoveDataOnOldOwner_SetNew(NewOwner))
	{
		FRTSAircraftHelpers::AircraftDebug(TEXT("Failed to change owner; set to idle"));
		SetMovementToIdle();
		return;
	}

	// Force RTB to the new owner’s bay.
	ReturnToBase(true);
}


void AAircraftMaster::PostLiftOff_ChangeOwner()
{
	if (not EnsureValidChangeOwnerRequest(M_PendingPostLiftOffAction.GetNewOwner()))
	{
		SetMovementToIdle();
		return;
	}
	UAircraftOwnerComp* NewOwner = M_PendingPostLiftOffAction.GetNewOwner().Get();
	const bool bSuccess = RemoveDataOnOldOwner_SetNew(NewOwner);
	if (not bSuccess)
	{
		FRTSAircraftHelpers::AircraftDebug("Failed to change owner; set to idle");
		SetMovementToIdle();
		return;
	}
	// force return to base on new owner.
	ReturnToBase(true);
}

bool AAircraftMaster::RemoveDataOnOldOwner_SetNew(UAircraftOwnerComp* NewOwner)
{
	// Clear our aircraft on our previous owner.
	if (M_AircraftOwner.IsValid())
	{
		bool bSuccessfull = M_AircraftOwner->RemoveAircraftFromBuilding_CloseBayDoors(this);
		if (not bSuccessfull)
		{
			RTSFunctionLibrary::ReportError("The aircraft was set to change owners and attempted to clear"
				"the data on the previous owner, but this failed!"
				"\n Aircraft name: " + GetName());
		}
	}
	// This also sets the pointer to the new owner on this aircraft.
	const bool bChangeOwnerSuccess = NewOwner->OnAircraftChangesToThisOwner(this);
	if (not bChangeOwnerSuccess)
	{
		FRTSAircraftHelpers::AircraftDebug("Failed to change the owner for aircraft: " + GetName() +
			" to new owner: " + NewOwner->GetName());
		return false;
	}
	// Success; update landing position.
	UpdateLandingPositionForNewOwner(NewOwner);
	return true;
}

void AAircraftMaster::UpdateLandingPositionForNewOwner(UAircraftOwnerComp* NewOwner)
{
	if (not IsValid(NewOwner))
	{
		return;
	}
	bool bValidSSocketIndex = false;
	const int32 SocketIndex = NewOwner->GetAssignedSocketIndex(this);
	bValidSSocketIndex = NewOwner->GetSocketWorldLocation(SocketIndex, M_AircraftLandedData.LandedPosition);
	bValidSSocketIndex = NewOwner->GetSocketWorldRotation(SocketIndex, M_AircraftLandedData.LandedRotation);
	if (not bValidSSocketIndex)
	{
		RTSFunctionLibrary::ReportError(
			"Invalid socket index for trying to update the landed position and rotation for the aircraft"
			"after switching owners."
			"\n aircraft name: " + GetName() + "\n new owner name: " + NewOwner->GetName() + "\n socket index: " +
			FString::FromInt(SocketIndex) + "\n socket index valid: " + (bValidSSocketIndex ? "true" : "false"));
	}
}

void AAircraftMaster::OnOwnerDies_ResetToIdleAirborne()
{
	if (EnsureAircraftMovementIsValid())
	{
		M_AircraftMovement->KillMovement();
	}

	M_AircraftReturnData.Reset();
	M_PendingPostLiftOffAction.Reset();

	// Clear landing cache
	M_AircraftLandedData.LandedPosition = FVector::ZeroVector;
	M_AircraftLandedData.LandedRotation = FRotator::ZeroRotator;
	SetTargetAirborneHeight(GetActorLocation().Z);

	M_AircraftMoveData.Reset();
	M_AircraftAttackData.Reset();
	UpdateLandedState(EAircraftLandingState::Airborne);
	SetMovementToIdle();
}


bool AAircraftMaster::GetIsValidAircraftOwner() const
{
	if (M_AircraftOwner.IsValid())
	{
		return true;
	}
	// Not an error: aircraft can be orphan (no owner).
	return false;
}

void AAircraftMaster::OnLandingFinish()
{
	UpdateLandedState(EAircraftLandingState::Landed);
	ReloadManager.OnAircraftLanded(this);
	if (M_AircraftOwner.IsValid())
	{
		M_AircraftOwner->OnAircraftLanded(this);
	}
	BP_OnLandingCompleted();
	if (EnsureAnimInstanceIsValid())
	{
		M_AnimInstAircraft->OnLandingComplete();
	}

	AircraftDrop_OnLanded();

	// Done with the Return-To-Base command
	if (M_AircraftDropRequest.State == EAircraftDropRequestState::Inactive)
	{
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
	}
}

void AAircraftMaster::Tick_VerticalLanding(float DeltaTime)
{
	if (not EnsureAircraftMovementIsValid())
	{
		return;
	}

	const float CurrentZ = GetActorLocation().Z;
	const float TargetZ = M_AircraftLandedData.LandedPosition.Z;
	const float Accel = M_AircraftMovementSettings.VerticalAcceleration;
	const float MaxSpeed = M_AircraftMovementSettings.MaxVerticalTakeOffSpeed;
	// reuse; add a Landing var later if desired

	const bool bReached = M_AircraftMovement->TickVerticalLanding(
		DeltaTime, CurrentZ, TargetZ, Accel, MaxSpeed);

	if (bReached)
	{
		// Snap exactly to target Z (symmetry with VTO completion)
		SetActorLocation({GetActorLocation().X, GetActorLocation().Y, TargetZ});
		OnLandingFinish();
	}
}


void AAircraftMaster::OnRTSUnitSpawned_SetEnabled(const float TimeNotSelectable)
{
	this->SetActorHiddenInGame(false);
	this->SetActorEnableCollision(true);
	BP_OnRTSUnitSpawned(false);
	if (GetIsValidSelectionComponent())
	{
		SelectionComponent->SetCanBeSelected(true);
	}
}

void AAircraftMaster::OnRTSUnitSpawned_SetDisabled()
{
	this->SetActorHiddenInGame(true);
	this->SetActorEnableCollision(false);
	if (GetIsValidSelectionComponent())
	{
		SelectionComponent->SetCanBeSelected(false);
	}
	BP_OnRTSUnitSpawned(true);
}

void AAircraftMaster::VerticalText_WaitForLanding() const
{
	const FVector Location = GetActorLocation() + FVector(0.f, 0.f, VerticalTextAircraftZOffset);
	const FString Text = FRTSRichTextConverter::MakeRTSRich("Waiting for bay to open",
	                                                        ERTSRichText::Text_Armor);
	FRTSVerticalAnimTextSettings Settings;
	Settings.DeltaZ = 75.f;
	Settings.VisibleDuration = 3.f;
	Settings.FadeOutDuration = 2.f;
	VerticalAnimatedText(Location, Text, Settings);
}

void AAircraftMaster::VerticalText_PrepTakeOff() const
{
	if (M_AircraftMovementSettings.VtoPrepareTime <= 0.f)
	{
		// No prep time; no text.
		return;
	}

	const FVector Location = GetActorLocation() + FVector(0.f, 0.f, VerticalTextAircraftZOffset);
	constexpr float FadeDuration = 1.f;
	const float VisibleDuration = FMath::Max(M_AircraftMovementSettings.VtoPrepareTime - FadeDuration, 1.f);
	const FString Text = FRTSRichTextConverter::MakeRTSRich("Preparing for takeoff",

	                                                        ERTSRichText::Text_Armor);
	FRTSVerticalAnimTextSettings Settings;
	Settings.DeltaZ = 75.f;
	Settings.VisibleDuration = VisibleDuration;
	Settings.FadeOutDuration = FadeDuration;
	VerticalAnimatedText(Location, Text, Settings);
}

void AAircraftMaster::VerticalAnimatedText(const FVector& Location, const FString& InText,
                                           const FRTSVerticalAnimTextSettings Settings) const
{
	const TEnumAsByte<ETextJustify::Type> Justify = ETextJustify::Center;
	URTSBlueprintFunctionLibrary::RTSSpawnVerticalAnimatedTextAtLocation(this,
	                                                                     InText, Location, false, 0.f, Justify,
	                                                                     Settings);
}

float AAircraftMaster::ComputeTimeToAirborne(const float InFromZ, const float InToZ) const
{
	// Distance to climb (cm)
	const float Distance = InToZ - InFromZ;
	if (Distance <= 0.f)
	{
		return 0.f;
	}

	// Read movement safely without mutating anything
	const UAircraftMovement* const Movement = M_AircraftMovement;

	// Initial upward speed (cm/s). Clamp to >= 0 because we only care about upward progress.
	const float V0 = (IsValid(Movement) ? FMath::Max(0.f, Movement->Velocity.Z) : 0.f);

	// Effective acceleration (cm/s^2):
	//   your explicit VTO accel + UFloatingPawnMovement accel contributed by AddInputVector(Up)
	float EffectiveAccel = FMath::Max(KINDA_SMALL_NUMBER, M_AircraftMovementSettings.VerticalAcceleration);
	if (IsValid(Movement))
	{
		EffectiveAccel += FMath::Max(0.f, Movement->Acceleration);
	}

	// Effective top speed (cm/s): respect both your VTO cap and the movement component's cap
	float Cap = FMath::Max(0.f, M_AircraftMovementSettings.MaxVerticalTakeOffSpeed);
	if (IsValid(Movement))
	{
		Cap = FMath::Min(Cap, Movement->MaxSpeed);
	}

	// If there's effectively no cap, solve v0*t + 0.5*a*t^2 = Distance
	if (Cap <= KINDA_SMALL_NUMBER)
	{
		const float Disc = V0 * V0 + 2.f * EffectiveAccel * Distance;
		return (FMath::Sqrt(Disc) - V0) / EffectiveAccel;
	}

	// Clamp initial speed to the cap (defensive; sim already clamps)
	const float V0Clamped = FMath::Min(V0, Cap);

	// Distance needed to accelerate from V0 to Cap under constant accel
	const float DistanceToCap = FMath::Max(0.f, (Cap * Cap - V0Clamped * V0Clamped) / (2.f * EffectiveAccel));

	// Case 1: never reaches the cap → solve quadratic
	if (Distance <= DistanceToCap)
	{
		const float Disc = V0Clamped * V0Clamped + 2.f * EffectiveAccel * Distance;
		return (FMath::Sqrt(Disc) - V0Clamped) / EffectiveAccel;
	}

	// Case 2: accelerate to cap, then cruise
	const float TAccel = (Cap - V0Clamped) / EffectiveAccel;
	const float SCruise = Distance - DistanceToCap;
	const float TCruise = SCruise / Cap;

	return TAccel + TCruise;
}

bool AAircraftMaster::IsPreparingVTO() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(M_AircraftLandedData.Vto_PrepareHandle);
}

void AAircraftMaster::CancelPrepareVTO_StayLanded()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AircraftLandedData.Vto_PrepareHandle);
		M_AircraftLandedData.Vto_PrepareHandle.Invalidate();
	}
	OnLandingFinish();
}


void AAircraftMaster::OnReturnToBase_MoveCompleted()
{
	if (not EnsureAircraftMovementIsValid())
	{
		return;
	}
	// Set to hover idle unit we can start the landing.
	M_MovementState = EAircraftMovementState::Idle;
	// Stop any move pathing while we go into landing
	M_AircraftMoveData.Reset();

	// If the owner vanished, abort RTB.
	// NOTE: ISAircraftAllowedToLandHere will asign the aircraft to a new socket if this aircraft does not have one.
	// it will also then set  the owner on this aircraft if it was not assigned before.
	if ((not GetIsValidAircraftOwner()) || (not M_AircraftOwner->IsAircraftAllowedToLandHere(this)))
	{
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}

	bool bDoorsAlreadyOpen = false;
	// Now that we’re in position, ask to open the doors. Will call start StartVerticalLanding if the doors
	// are already open.
	if (!M_AircraftOwner->RequestOpenBayDoorsForLanding(this, bDoorsAlreadyOpen))
	{
		DoneExecutingCommand(EAbilityID::IdReturnToBase);
		return;
	}

	if (not bDoorsAlreadyOpen)
	{
		// We’re now waiting for the bay to open; owner will call Notify_LandingBayOpen().
		SetAircraftToHoverWaiting();
		if (EnsureAnimInstanceIsValid())
		{
			M_AnimInstAircraft->OnWaitForLanding();
		}
	}
}

bool AAircraftMaster::ExecuteReturnToBase_IsAlreadyLanded() const
{
	return M_LandedState == EAircraftLandingState::Landed;
}

bool AAircraftMaster::ExecuteReturnToBase_IsVto() const
{
	// This can be true if we had previously a movement command from the landed state which triggered vto.
	// The cancel of the movement command sets the aircraft to idle movement but will still lif off.
	return M_LandedState == EAircraftLandingState::VerticalTakeOff;
}

void AAircraftMaster::SetAircraftToHoverWaiting()
{
	if (EnsureAircraftMovementIsValid())
	{
		M_AircraftMovement->KillMovement();
	}

	// Set landing-state so Tick() routes here
	UpdateLandedState(EAircraftLandingState::WaitForBayToOpen);
	VerticalText_WaitForLanding();

	// Update the aircraft rotation to be as how it should be when landing.
	SetActorRotation(M_AircraftLandedData.LandedRotation);

	// Cache the Z to oscillate around and reset the phase
	M_HoverWaitBaseZ = GetActorLocation().Z;
	M_HoverWaitPhase = 0.f;
	M_AircraftReturnData.bWaitingForDoor = true;
}


void AAircraftMaster::Tick_WaitingForBayOpening(const float DeltaTime)
{
	// Simple vertical bob around the position we reached above the bay.
	const float Amp = FMath::Max(0.f, M_AircraftMovementSettings.IdleHoverDeltaZ);
	const float Speed = FMath::Max(0.01f, M_AircraftMovementSettings.IdleHoverSpeedMlt);

	// A comfortable default angular speed (radians/sec), scaled by user setting.
	constexpr float BaseAngularSpeed = 1.25f;
	M_HoverWaitPhase += DeltaTime * BaseAngularSpeed * Speed;

	const float OffsetZ = Amp * FMath::Sin(M_HoverWaitPhase);
	const FVector Cur = GetActorLocation();
	SetActorLocation({Cur.X, Cur.Y, M_HoverWaitBaseZ + OffsetZ});
}


void AAircraftMaster::TerminateReturnToBase_CheckLandedAndMovementState() const
{
	const FString Name = GetName();
	if (M_LandedState == EAircraftLandingState::VerticalTakeOff || M_LandedState == EAircraftLandingState::None)
	{
		const FString StateName = M_LandedState == EAircraftLandingState::VerticalTakeOff ? "VerticalTakeOff" : "None";
		RTSFunctionLibrary::ReportError("Aicraft is set to " + StateName + " while cancelling RTB!"
			"\n this should NOT be possible."
			"Aircraft name: " + Name);
	}
	// Note that Idle as movement state could be possible as we can terminate landing when we started idle->return to base
	// but our socket or owner is not valid.
	if (M_MovementState == EAircraftMovementState::None)
	{
		const FString StateName = "None";
		RTSFunctionLibrary::ReportError("Aircraft is set to " + StateName + " while cancelling RTB!"
			"\n this should NOT be possible."
			"Aircraft name: " + Name);
	}
}

void AAircraftMaster::CancelReturnToBase_VtoBackToAirborne()
{
	// Instantly recover airborne height.
	const float PrepTime = 0.f;
	SetVtoTimer(PrepTime);

	if constexpr (DeveloperSettings::Debugging::GAircraftMovement_Compile_DebugSymbols)
	{
		const FVector TargetLocation = FVector(GetActorLocation().X, GetActorLocation().Y,
		                                       M_AircraftLandedData.TargetAirborneHeight);
		DrawDebugSphere(GetWorld(), TargetLocation, 50.f, 12, FColor::Cyan, false, 20.f, 0, 1.f);
	}
}

void AAircraftMaster::StrafeLocation(const FStrafeAircraftSettings& StrafeAircraftSettings,
                                     const FAircraftAttackMoveSettings& OverrideAttackMoveSettings)
{
	Strafe_ClearTimer();
	// A new strafe ordered while the last one still hunts: its settings go back first, or they would be kept as the
	// aircraft's own.
	Strafe_EndHuntAndRestoreSettings();
	M_AttackPlansWithoutDive = 0;
	M_PreStrafeAttackMoveSettings = M_AircraftMovementSettings.AttackMoveSettings;
	M_AircraftMovementSettings.AttackMoveSettings = OverrideAttackMoveSettings;
	M_StrafeAbilityAttackMoveSettings = OverrideAttackMoveSettings;

	M_StrafeState.StrafeStartLocation = StrafeAircraftSettings.StrafeStartLocation;
	M_StrafeState.StrafeEndLocation = StrafeAircraftSettings.StrafeEndLocation;
	M_StrafeState.PostStrafeMoveToLocation = StrafeAircraftSettings.PostStrafeMoveToLocation;
	M_StrafeState.StrafePointTotalLerpTime = FMath::Max(0.f, StrafeAircraftSettings.StrafePointTotalLerpTime);
	M_StrafeState.StrafePointDistance = FVector::Dist2D(
		M_StrafeState.StrafeStartLocation,
		M_StrafeState.StrafeEndLocation);
	M_StrafeState.NextRunStartLocation = M_StrafeState.StrafeStartLocation;
	M_StrafeState.CurrentLerpTime = 0.f;
	M_StrafeState.bM_IsStrafing = true;
	M_StrafeState.GunTarget.Reset();
	M_StrafeState.bM_IsLerpingStrafePoint = false;
	M_StrafeState.bM_IsFirstAttackRun = true;
	M_StrafeState.bM_IsRetreatingToDestroy = false;
	M_StrafeState.bM_RepeatRunsOverTarget = StrafeAircraftSettings.bRepeatRunsOverTarget;
	M_StrafeState.bM_DropBombsAtPullOut = StrafeAircraftSettings.bDropBombsAtPullOut;

	M_AircraftAttackData.TargetActor = nullptr;
	M_AircraftAttackData.TargetLocation = M_StrafeState.StrafeStartLocation;
	M_AircraftAttackData.bM_IsAttackGround = true;

	Strafe_StartTimer(StrafeAircraftSettings.TotalStrafeTime);

	if (M_LandedState != EAircraftLandingState::Airborne)
	{
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::AttackGround);
		if (M_LandedState == EAircraftLandingState::Landed)
		{
			TakeOffFromGroundOrOwner();
		}
		return;
	}

	TerrainFollow_CaptureClearanceAboveTarget(M_StrafeState.StrafeStartLocation,
	                                          AircraftStrafeHeights::MinCruiseClearanceAboveTarget);
	Strafe_StartAttackRun();
}

void AAircraftMaster::Strafe_StartTimer(const float TotalStrafeTime)
{
	if (not GetWorld())
	{
		return;
	}

	TWeakObjectPtr<AAircraftMaster> WeakAircraft(this);
	FTimerDelegate StrafeTimerDelegate;
	StrafeTimerDelegate.BindLambda([WeakAircraft]()
	{
		AAircraftMaster* StrongAircraft = WeakAircraft.Get();
		if (not IsValid(StrongAircraft))
		{
			return;
		}

		StrongAircraft->Strafe_OnTimerFinished();
	});

	GetWorld()->GetTimerManager().SetTimer(
		M_StrafeState.StrafeTimerHandle,
		StrafeTimerDelegate,
		TotalStrafeTime,
		false);
}

void AAircraftMaster::Strafe_OnTimerFinished()
{
	const FVector PostStrafeMoveToLocation = M_StrafeState.PostStrafeMoveToLocation;
	StopWeaponFire();
	if (M_StrafeState.bM_IsStrafing)
	{
		Strafe_StopAndRestoreSettings();
	}
	// A hunting aircraft keeps its hunt settings on the way out: its aggressive stance can still dive on a unit before
	// it is gone, and with the aircraft's own settings those dives missed (Ju 87 G preview, 2026-11-25).
	M_StrafeState.bM_IsRetreatingToDestroy = true;
	ExecuteMoveCommand(PostStrafeMoveToLocation);
}

void AAircraftMaster::Strafe_TickTargetLocation(const float DeltaTime)
{
	if (not M_StrafeState.bM_IsStrafing || not M_StrafeState.bM_IsLerpingStrafePoint)
	{
		return;
	}
	if (not UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested())
	{
		if (not CannonRun_TryHoldGunsOnVehicle())
		{
			Strafe_TickTargetFromFlightProgress();
		}
		return;
	}

	if (M_StrafeState.StrafePointTotalLerpTime <= KINDA_SMALL_NUMBER)
	{
		M_AircraftAttackData.TargetLocation = M_StrafeState.ActiveLerpEndLocation;
		Strafe_UpdateWeaponTargetLocation();
		M_StrafeState.bM_IsLerpingStrafePoint = false;
		return;
	}

	M_StrafeState.CurrentLerpTime = FMath::Min(
		M_StrafeState.CurrentLerpTime + DeltaTime,
		M_StrafeState.StrafePointTotalLerpTime);
	const float LerpAlpha = M_StrafeState.CurrentLerpTime / M_StrafeState.StrafePointTotalLerpTime;
	M_AircraftAttackData.TargetLocation = FMath::Lerp(
		M_StrafeState.ActiveLerpStartLocation,
		M_StrafeState.ActiveLerpEndLocation,
		LerpAlpha);
	Strafe_UpdateWeaponTargetLocation();

	if (LerpAlpha >= 1.f)
	{
		M_StrafeState.bM_IsLerpingStrafePoint = false;
	}
}

FString AAircraftMaster::DescribeFlightForTests() const
{
	const FAircraftPath& Path = M_AircraftAttackData.Path;
	const bool bHasNextPoint = Path.PathPoints.IsValidIndex(Path.CurrentPathIndex + 1);
	const int32 NextPointType = bHasNextPoint
		                            ? static_cast<int32>(Path.PathPoints[Path.CurrentPathIndex + 1].PointType)
		                            : -1;
	const int32 Magazine = IsValid(M_AircraftWeapon) && M_AircraftWeapon->GetWeapons().Num() > 0
		                       && IsValid(M_AircraftWeapon->GetWeapons()[0])
		                       ? M_AircraftWeapon->GetWeapons()[0]->GetCurrentMagCapacity()
		                       : -1;
	return FString::Printf(
		TEXT("loc=%s pitch=%.1f yaw=%.1f landed=%d move_state=%d attack_ground=%d target=%s path=%d/%d next_type=%d "
			"strafing=%d lerping=%d progress=%.2f weapons_active=%d weapons=%d mag0=%d"),
		*GetActorLocation().ToCompactString(), GetActorRotation().Pitch, GetActorRotation().Yaw,
		static_cast<int32>(M_LandedState), static_cast<int32>(M_MovementState),
		M_AircraftAttackData.bM_IsAttackGround ? 1 : 0, *M_AircraftAttackData.TargetLocation.ToCompactString(),
		Path.CurrentPathIndex, Path.PathPoints.Num(), NextPointType,
		M_StrafeState.bM_IsStrafing ? 1 : 0, M_StrafeState.bM_IsLerpingStrafePoint ? 1 : 0,
		M_StrafeState.FlightProgressAlpha, IssuedActionsState.bM_AreWeaponsActive ? 1 : 0,
		IsValid(M_AircraftWeapon) ? M_AircraftWeapon->GetWeapons().Num() : -1, Magazine);
}

void AAircraftMaster::Strafe_TickTargetFromFlightProgress()
{
	// The guns look this steeply down at the ground ahead; with the strafe gun's nose cone the fire then lands
	// where the aircraft is heading instead of following a timer.
	constexpr float PreferredGunDepressionDeg = 20.f;
	constexpr float MinGunLeadCm = 1000.f;
	constexpr float MaxGunLeadCm = 4500.f;
	const FVector RunStart = M_StrafeState.ActiveLerpStartLocation;
	const FVector RunEnd = M_StrafeState.ActiveLerpEndLocation;
	const FVector RunLine2D = FVector(RunEnd.X - RunStart.X, RunEnd.Y - RunStart.Y, 0.f);
	const float RunLengthSquared = RunLine2D.SizeSquared();
	if (RunLengthSquared <= KINDA_SMALL_NUMBER)
	{
		M_AircraftAttackData.TargetLocation = RunEnd;
		Strafe_UpdateWeaponTargetLocation();
		M_StrafeState.bM_IsLerpingStrafePoint = false;
		return;
	}
	// In a steep dive the guns look as far down as the nose does.
	constexpr float MaxGunDepressionDeg = 60.f;
	const FVector AircraftLocation = GetActorLocation();
	const float GroundZ = FMath::Lerp(RunStart.Z, RunEnd.Z, M_StrafeState.FlightProgressAlpha);
	const float GunDepressionDeg = FMath::Clamp(-GetActorRotation().Pitch, PreferredGunDepressionDeg,
	                                            MaxGunDepressionDeg);
	const float GunLead = FMath::Clamp(
		(AircraftLocation.Z - GroundZ) / FMath::Tan(FMath::DegreesToRadians(GunDepressionDeg)),
		MinGunLeadCm, MaxGunLeadCm);
	FVector Forward2D = GetActorForwardVector();
	Forward2D.Z = 0.f;
	const FVector LeadPoint = AircraftLocation + Forward2D.GetSafeNormal() * GunLead;
	const float Alpha = FMath::Clamp(
		FVector::DotProduct(LeadPoint - RunStart, RunLine2D) / RunLengthSquared, 0.f, 1.f);
	M_StrafeState.FlightProgressAlpha = FMath::Max(M_StrafeState.FlightProgressAlpha, Alpha);
	M_AircraftAttackData.TargetLocation = FMath::Lerp(RunStart, RunEnd, M_StrafeState.FlightProgressAlpha);
	Strafe_UpdateWeaponTargetLocation();
	if (M_StrafeState.FlightProgressAlpha >= 1.f)
	{
		M_StrafeState.bM_IsLerpingStrafePoint = false;
	}
}

FVector AAircraftMaster::Strafe_GetOrientedEndLocation(const FVector& CurrentTargetLocation) const
{
	FVector ForwardDirection = GetActorForwardVector();
	ForwardDirection.Z = 0.f;

	if (ForwardDirection.Normalize())
	{
		FVector OrientedEndLocation = CurrentTargetLocation + ForwardDirection * M_StrafeState.StrafePointDistance;
		OrientedEndLocation.Z = CurrentTargetLocation.Z;
		return OrientedEndLocation;
	}

	FVector OriginalStrafeDirection = M_StrafeState.StrafeEndLocation - M_StrafeState.StrafeStartLocation;
	OriginalStrafeDirection.Z = 0.f;
	if (OriginalStrafeDirection.Normalize())
	{
		FVector FallbackEndLocation = CurrentTargetLocation + OriginalStrafeDirection * M_StrafeState.
			StrafePointDistance;
		FallbackEndLocation.Z = CurrentTargetLocation.Z;
		return FallbackEndLocation;
	}

	return CurrentTargetLocation;
}

FVector AAircraftMaster::Strafe_GetNextRunEndLocation() const
{
	return M_StrafeState.bM_IsFirstAttackRun
		       ? M_StrafeState.StrafeEndLocation
		       : Strafe_GetOrientedEndLocation(M_StrafeState.NextRunStartLocation);
}

void AAircraftMaster::Strafe_StartAttackRun()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	const FVector WeaponStartLocation = CannonRun_ChooseRunStart(M_StrafeState.NextRunStartLocation);
	const FVector AttackRunEndLocation = Strafe_GetNextRunEndLocation();

	M_StrafeState.bM_HasDivedThisRun = false;
	Strafe_ApplyDiveProfile();
	// The dive is planned at the run's start, the point the player marked. Planned at the run's end, the guns (35
	// degrees below the nose, one short burst per dive) opened up 20-30 m past the target and every pass missed what
	// was marked: Horten and Ju 87 previews, 2026-11-24. The burst still carries on along the run from the start.
	(void)AttackRunEndLocation;
	M_AircraftAttackData.TargetLocation = WeaponStartLocation;
	StartAttackGround();
	M_AircraftAttackData.TargetLocation = WeaponStartLocation;
}

void AAircraftMaster::Strafe_ApplyDiveProfile()
{
	Strafe_ApplyDiveProfileAboveGround(
		FMath::Min(M_StrafeState.NextRunStartLocation.Z, Strafe_GetNextRunEndLocation().Z));
}

void AAircraftMaster::Strafe_ApplyDiveProfileAboveGround(const float RunGroundZ)
{
	if (UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested())
	{
		return;
	}
	// The dive bottoms out this high above the run's ground, most of the way along the run.
	constexpr float PullOutHeightAboveRunGroundCm = 1000.f;
	// The dive starts at most this far out: from a 20+ m cruise that is a dive of about 30 degrees.
	constexpr float MaxDiveStartDistanceCm = 3600.f;
	// Dive / (dive + recovery) = 6 / 7: the lowest point lies close to the run's end, so the guns cover the run.
	constexpr float MinDiveStrength = 6.f;
	// A long pull-out climbs back gently instead of snapping up over the target.
	constexpr float MinRecoveryLengthAdditionCm = 2500.f;
	FAircraftAttackMoveSettings& Settings = M_AircraftMovementSettings.AttackMoveSettings;
	const float CruiseHeightAboveRunGround = M_AircraftLandedData.TargetAirborneHeight - RunGroundZ;
	Settings.DeltaAttackHeight = FMath::Max(Settings.DeltaAttackHeight,
	                                        CruiseHeightAboveRunGround - PullOutHeightAboveRunGroundCm);
	// The dive path itself never bottoms out below the pull-out height (AddAttackDivePath clamps to it).
	Settings.MinDiveHeightAboveTarget = FMath::Max(Settings.MinDiveHeightAboveTarget, PullOutHeightAboveRunGroundCm);
	Settings.AttackDiveRange.Y = FMath::Max(FMath::Min(Settings.AttackDiveRange.Y, MaxDiveStartDistanceCm),
	                                        Settings.AttackDiveRange.X * 2.f);
	Settings.AttackDive_DiveStrength = FMath::Max(Settings.AttackDive_DiveStrength, MinDiveStrength);
	Settings.AttackDive_RecoveryLengthAddition = FMath::Max(Settings.AttackDive_RecoveryLengthAddition,
	                                                        MinRecoveryLengthAdditionCm);
}

void AAircraftMaster::Strafe_OnAttackDiveStarted()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not M_StrafeState.bM_IsStrafing)
	{
		return;
	}

	M_StrafeState.ActiveLerpStartLocation = M_StrafeState.NextRunStartLocation;
	M_StrafeState.ActiveLerpEndLocation = Strafe_GetNextRunEndLocation();
	M_StrafeState.CurrentLerpTime = 0.f;
	M_StrafeState.FlightProgressAlpha = 0.f;
	M_StrafeState.bM_HasDivedThisRun = true;
	M_StrafeState.bM_IsLerpingStrafePoint = true;
	M_AircraftAttackData.TargetLocation = M_StrafeState.ActiveLerpStartLocation;
	// The first round leaves right after this.
	(void)CannonRun_TryHoldGunsOnVehicle();
}

void AAircraftMaster::Strafe_OnDiveRecoveryStarted()
{
	if (not M_StrafeState.bM_IsStrafing)
	{
		return;
	}

	M_StrafeState.bM_IsLerpingStrafePoint = false;
	M_StrafeState.GunTarget.Reset();
	M_StrafeState.NextRunStartLocation = M_StrafeState.StrafeStartLocation;
	M_StrafeState.bM_IsFirstAttackRun = false;
}

void AAircraftMaster::Strafe_PrepareNextAttackRun()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not M_StrafeState.bM_IsStrafing)
	{
		return;
	}

	M_AircraftAttackData.TargetLocation = M_StrafeState.NextRunStartLocation;
}

void AAircraftMaster::Strafe_CompleteInitialRunAndEnableAggro()
{
	StopWeaponFire();
	M_AircraftMovementSettings.AttackMoveSettings = M_PreStrafeAttackMoveSettings;
	M_StrafeState.bM_IsStrafing = false;
	M_StrafeState.bM_IsLerpingStrafePoint = false;
	// The strafe timer keeps running: until it ends, every dive on a hunted unit is flown like a strafe run.
	M_StrafeState.bM_IsHuntingAfterStrafe = not Strafe_GetIsLegacyHuntRequested()
		&& not UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested();
	// Until the first hunted unit sets it: the strafe's marked ground, whose height the aircraft flies at now.
	M_StrafeState.HuntGroundZ = M_StrafeState.StrafeStartLocation.Z;
	SetMovementToIdle();
	SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
}

bool AAircraftMaster::Strafe_GetIsLegacyHuntRequested()
{
	static const bool bIsLegacyHuntRequested = FParse::Param(FCommandLine::Get(), TEXT("AircraftStrafeLegacyHunt"));
	return bIsLegacyHuntRequested;
}

void AAircraftMaster::Strafe_ApplyHuntDiveProfile()
{
	if (not M_StrafeState.bM_IsHuntingAfterStrafe || not IsValid(M_AircraftAttackData.TargetActor))
	{
		return;
	}
	if (M_AircraftAttackData.TargetActor->IsA<AAircraftMaster>())
	{
		// Air to air: the guns converge on the other aircraft, no ground dive to shape.
		M_AircraftMovementSettings.AttackMoveSettings = M_PreStrafeAttackMoveSettings;
		return;
	}
	const FVector TargetLocation = M_AircraftAttackData.TargetActor->GetActorLocation();
	float TargetGroundZ = TargetLocation.Z;
	// A unit's origin may sit above its feet (soldiers): the dive bottoms out above the ground it stands on.
	if (float LandscapeZ = 0.f; TraceLandscapeGroundZ(TargetLocation, LandscapeZ))
	{
		TargetGroundZ = FMath::Min(TargetGroundZ, LandscapeZ);
	}
	Strafe_SetHuntCruiseAtStrafeHeight(TargetGroundZ);
	// From the ability's settings every time: the profile only raises values, so it must not build on the last target.
	M_AircraftMovementSettings.AttackMoveSettings = M_StrafeAbilityAttackMoveSettings;
	Strafe_ApplyDiveProfileAboveGround(TargetGroundZ);
	Strafe_GateHuntDiveStartOnGunAngle(TargetLocation);
}

void AAircraftMaster::Strafe_GateHuntDiveStartOnGunAngle(const FVector& TargetLocation)
{
	// Over 8 hunting dives the ones on target had the unit at most 34 degrees below the nose when the dive began (the
	// fixed guns depress 35), the misses 37-46 (preview, 2026-11-25). The dive starts no closer than where the unit lies
	// MaxUnitBelowNoseDeg below the nose; hunting dives start level (the hunt holds its height), so at the strafe's
	// 25 m that is about 40 m out. Started at 32 m, bursts landed 5-7 m long.
	constexpr float MaxUnitBelowNoseDeg = 32.f;
	constexpr float NosePitchAtDiveStartDeg = 0.f;
	// The attack planner ends the run-in (where the dive starts) this share above the minimum dive distance.
	constexpr float RunInEndShareOfMinDiveDistance = 1.15f;
	const float HeightAboveTarget = GetActorLocation().Z - TargetLocation.Z;
	if (HeightAboveTarget <= 0.f)
	{
		return;
	}
	const float MinDiveStartDistance = HeightAboveTarget / FMath::Tan(
		FMath::DegreesToRadians(MaxUnitBelowNoseDeg + NosePitchAtDiveStartDeg));
	FAircraftAttackMoveSettings& Settings = M_AircraftMovementSettings.AttackMoveSettings;
	Settings.AttackDiveRange.X = FMath::Max(Settings.AttackDiveRange.X,
	                                        MinDiveStartDistance / RunInEndShareOfMinDiveDistance);
	Settings.AttackDiveRange.Y = FMath::Max(Settings.AttackDiveRange.Y, Settings.AttackDiveRange.X * 2.f);
}

void AAircraftMaster::Strafe_SetHuntCruiseAtStrafeHeight(const float TargetGroundZ)
{
	// The first run dives from 26 m above the marked ground and hits. Hunting dives started 38-50 m above their unit
	// from the same 30 m out: the unit lay 15-20 degrees further below the nose than the fixed guns depress (35), and
	// every burst landed 10-20 m past it (Bf 109, Bf 110, Horten previews, 2026-11-25). The approach to each hunted
	// unit is flown at the first run's height above it instead (TerrainFollow_SampleGroundWhileHunting holds it).
	const float StrafeCruiseZ = TargetGroundZ + AircraftStrafeHeights::MinCruiseClearanceAboveTarget;
	const float ClearanceFloor = FMath::Max(M_AircraftMovementSettings.TerrainFollowSettings.MinGroundClearance,
	                                        AircraftStrafeHeights::MinCruiseClearanceAboveTarget);
	M_AircraftLandedData.TargetAirborneHeight = StrafeCruiseZ;
	M_TerrainFollow.CaptureClearance(TargetGroundZ, StrafeCruiseZ, ClearanceFloor);
	M_StrafeState.HuntGroundZ = TargetGroundZ;
}

void AAircraftMaster::Strafe_EndHuntAndRestoreSettings()
{
	if (not M_StrafeState.bM_IsHuntingAfterStrafe)
	{
		return;
	}
	M_StrafeState.bM_IsHuntingAfterStrafe = false;
	M_AircraftMovementSettings.AttackMoveSettings = M_PreStrafeAttackMoveSettings;
}

void AAircraftMaster::Strafe_RecordDiveForTests() const
{
#if RTS_WITH_MAP_TESTS
	if (not FAircraftStrafeShotRecorder::GetIsEnabled())
	{
		return;
	}
	const AActor* const TargetActor = M_AircraftAttackData.bM_IsAttackGround
	                                   ? nullptr
	                                   : M_AircraftAttackData.TargetActor.Get();
	const FVector RunStart = IsValid(TargetActor)
		                         ? TargetActor->GetActorLocation()
		                         : M_StrafeState.bM_IsStrafing
		                         ? M_StrafeState.ActiveLerpStartLocation
		                         : M_AircraftAttackData.TargetLocation;
	const FVector RunEnd = not IsValid(TargetActor) && M_StrafeState.bM_IsStrafing
		                       ? M_StrafeState.ActiveLerpEndLocation
		                       : RunStart;
	const FVector Location = GetActorLocation();
	const FVector ToTarget2D = FVector(RunStart.X - Location.X, RunStart.Y - Location.Y, 0.f);
	const float HeadingErrorDeg = ToTarget2D.IsNearlyZero()
		                              ? 0.f
		                              : FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, ToTarget2D.Rotation().Yaw);
	const FAircraftAttackMoveSettings& Settings = M_AircraftMovementSettings.AttackMoveSettings;
	const FString Description = FString::Printf(
		TEXT("strafing=%d hunting=%d target=%s dist2d=%.0f height_above=%.0f pitch=%.1f roll=%.1f heading_err=%.1f "
			"relax=%d delta_attack_h=%.0f dive_range=%.0f-%.0f dive_strength=%.1f speed=%.0f cruise_above=%.0f "
			"clearance=%.0f"),
		M_StrafeState.bM_IsStrafing ? 1 : 0, M_StrafeState.bM_IsHuntingAfterStrafe ? 1 : 0,
		IsValid(TargetActor) ? *TargetActor->GetName() : TEXT("ground"), ToTarget2D.Size(), Location.Z - RunStart.Z,
		GetActorRotation().Pitch, GetActorRotation().Roll, HeadingErrorDeg, M_AircraftAttackData.Path.DiveRelaxLevel,
		Settings.DeltaAttackHeight, Settings.AttackDiveRange.X, Settings.AttackDiveRange.Y,
		Settings.AttackDive_DiveStrength, GetVelocity().Size(), M_AircraftLandedData.TargetAirborneHeight - RunStart.Z,
		M_TerrainFollow.GetClearance());
	FAircraftStrafeShotRecorder::BeginDive(this, Description, TargetActor, RunStart, RunEnd);
#endif
}

void AAircraftMaster::Strafe_StopAndRestoreSettings()
{
	Strafe_EndHuntAndRestoreSettings();
	if (not M_StrafeState.bM_IsStrafing)
	{
		return;
	}

	Strafe_ClearTimer();
	M_AircraftMovementSettings.AttackMoveSettings = M_PreStrafeAttackMoveSettings;
	M_StrafeState.ResetRuntime();
}

void AAircraftMaster::Strafe_ClearTimer()
{
	if (not GetWorld())
	{
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(M_StrafeState.StrafeTimerHandle);
	M_StrafeState.StrafeTimerHandle.Invalidate();
}

void AAircraftMaster::CarpetBombing(
	const FVector& StartCarpetLocation,
	const FVector& EndCarpetLocation,
	const FVector& RetreatLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	StopBombThrowing();
	Strafe_StopAndRestoreSettings();
	DrawDebugSphere(GetWorld(), StartCarpetLocation, 1000, 16, FColor::Red, false, 30, 1, 1);
	M_CarpetBombingState.StartCarpetLocation = StartCarpetLocation;
	M_CarpetBombingState.EndCarpetLocation = EndCarpetLocation;
	M_CarpetBombingState.RetreatLocation = RetreatLocation;
	M_CarpetBombingState.Phase = EAircraftCarpetBombingPhase::MovingToStart;
	TerrainFollow_CaptureClearanceAboveTarget(StartCarpetLocation);
	CarpetBombing_MoveToLocation(StartCarpetLocation);
}

void AAircraftMaster::CarpetBombing_RetreatAndDestroy(const FVector& RetreatLocation)
{
	StopBombThrowing();
	M_CarpetBombingState.RetreatLocation = RetreatLocation;
	M_CarpetBombingState.Phase = EAircraftCarpetBombingPhase::Retreating;
	CarpetBombing_MoveToLocation(RetreatLocation);
}

void AAircraftMaster::CarpetBombing_MoveToLocation(const FVector& TargetLocation)
{
	const FVector FlightTarget(TargetLocation.X, TargetLocation.Y, GetMoveToZValue());
	M_AircraftMoveData.SetTargetPoint(FlightTarget);

	if (M_LandedState != EAircraftLandingState::Airborne)
	{
		M_PendingPostLiftOffAction.Set(EPostLiftOffAction::Move);
		if (M_LandedState == EAircraftLandingState::Landed)
		{
			TakeOffFromGroundOrOwner();
		}
		return;
	}

	StartMoveTo();
}

void AAircraftMaster::CarpetBombing_StartRunToEnd()
{
	if (not CarpetBombing_HasBombsRemaining())
	{
		CarpetBombing_RetreatAndDestroy(M_CarpetBombingState.RetreatLocation);
		return;
	}

	M_CarpetBombingState.Phase = EAircraftCarpetBombingPhase::BombingToEnd;
	StartBombThrowingAtLocation(GetActorLocation() - FVector(0.0f, 0.0f, M_AircraftMovementSettings.TakeOffHeight));
	CarpetBombing_MoveToLocation(M_CarpetBombingState.EndCarpetLocation);
}

void AAircraftMaster::CarpetBombing_StartRunToStart()
{
	if (not CarpetBombing_HasBombsRemaining())
	{
		CarpetBombing_RetreatAndDestroy(M_CarpetBombingState.RetreatLocation);
		return;
	}

	M_CarpetBombingState.Phase = EAircraftCarpetBombingPhase::BombingToStart;
	StartBombThrowingAtLocation(GetActorLocation() - FVector(0.0f, 0.0f, M_AircraftMovementSettings.TakeOffHeight));
	CarpetBombing_MoveToLocation(M_CarpetBombingState.StartCarpetLocation);
}

void AAircraftMaster::CarpetBombing_HandleMoveCompleted()
{
	switch (M_CarpetBombingState.Phase)
	{
	case EAircraftCarpetBombingPhase::MovingToStart:
		CarpetBombing_StartRunToEnd();
		break;
	case EAircraftCarpetBombingPhase::BombingToEnd:
		CarpetBombing_HandleCompletedRunToEnd();
		break;
	case EAircraftCarpetBombingPhase::BombingToStart:
		CarpetBombing_HandleCompletedRunToStart();
		break;
	case EAircraftCarpetBombingPhase::Retreating:
		M_CarpetBombingState.ResetRuntime();
		Destroy();
		break;
	case EAircraftCarpetBombingPhase::Inactive:
		break;
	}
}

void AAircraftMaster::CarpetBombing_HandleCompletedRunToEnd()
{
	StopBombThrowing();
	if (not CarpetBombing_HasBombsRemaining())
	{
		CarpetBombing_RetreatAndDestroy(M_CarpetBombingState.RetreatLocation);
		return;
	}

	CarpetBombing_StartRunToStart();
}

void AAircraftMaster::CarpetBombing_HandleCompletedRunToStart()
{
	StopBombThrowing();
	if (not CarpetBombing_HasBombsRemaining())
	{
		CarpetBombing_RetreatAndDestroy(M_CarpetBombingState.RetreatLocation);
		return;
	}

	CarpetBombing_StartRunToEnd();
}

bool AAircraftMaster::CarpetBombing_HasBombsRemaining() const
{
	if (not IsValidBombComponent())
	{
		return false;
	}

	return M_AircraftBombComponent->GetActiveBombCount() > 0;
}

void AAircraftMaster::OrderAircraftDrop(const FAircraftDropRequest& DropRequest)
{
	if (DropRequest.PayloadType == EAircraftDropPayloadType::Tank && not DropRequest.AttachedTank.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("AAircraftMaster::OrderAircraftDrop tank request has no loaded tank."));
		return;
	}

	M_AircraftDropRequest = DropRequest;
	if (bM_IsDropAborted)
	{
		// Called off while the cargo was still loading.
		AircraftDrop_RemoveCarriedTank();
		Destroy();
		return;
	}
	M_AircraftDropRequest.State = EAircraftDropRequestState::MovingToDropLocation;
	if (M_AircraftDropRequest.bRopeSlungPayload && M_AircraftDropRequest.PayloadType != EAircraftDropPayloadType::Tank)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("AAircraftMaster::OrderAircraftDrop: only tank payloads can hang on ropes; dropping normally. Aircraft: ")
			+ GetName());
		M_AircraftDropRequest.bRopeSlungPayload = false;
	}
	AircraftDrop_AttachTank();
	AircraftDrop_MoveToDropLocation();
}

bool AAircraftMaster::AbortAircraftDrop()
{
	if (bM_IsDropAborted || not IsUnitAlive())
	{
		return false;
	}
	const EAircraftDropRequestState State = M_AircraftDropRequest.State;
	if (State == EAircraftDropRequestState::LandedWaiting || State == EAircraftDropRequestState::VerticalTakeOff
		|| State == EAircraftDropRequestState::Retreating)
	{
		return true;
	}
	bM_IsDropAborted = true;
	M_AircraftDropRequest.SquadSubtypes.Reset();
	if (State == EAircraftDropRequestState::MovingToDropLocation)
	{
		M_AircraftDropRequest.State = EAircraftDropRequestState::Retreating;
		FVector RetreatTarget = M_AircraftDropRequest.RetreatLocation;
		// Level flight out: the retreat point may be given at ground level.
		RetreatTarget.Z = GetActorLocation().Z;
		M_AircraftMoveData.SetTargetPoint(RetreatTarget);
		StartMoveTo();
	}
	else if (State == EAircraftDropRequestState::VerticalLanding && M_AircraftDropRequest.bRopeSlungPayload)
	{
		// Climbs away with the vehicle still on the ropes.
		M_AircraftDropRequest.State = EAircraftDropRequestState::VerticalTakeOff;
		AircraftDrop_StartRopeSlingClimb();
	}
	// A landing aircraft takes off again once down (AircraftDrop_OnLanded); one still waiting for its cargo is
	// removed when the cargo arrives (OrderAircraftDrop).
	return false;
}

void AAircraftMaster::AircraftDrop_RemoveCarriedTank()
{
	AircraftDrop_DestroyRopeSling();
	ATankMaster* const Tank = M_AircraftDropRequest.AttachedTank.Get();
	M_AircraftDropRequest.AttachedTank.Reset();
	if (not IsValid(Tank))
	{
		return;
	}
	if (URTSComponent* const TankRTSComponent = Tank->GetRTSComponent())
	{
		TankRTSComponent->DeregisterFromGameState();
	}
	Tank->Destroy();
}

void AAircraftMaster::OrderStraightFlightRun(const FVector& PassOverLocation, const FVector& EndLocation)
{
	FVector Direction = EndLocation - GetActorLocation();
	Direction.Z = 0.0f;
	if (not Direction.Normalize())
	{
		RTSFunctionLibrary::ReportError(TEXT("AAircraftMaster::OrderStraightFlightRun has no horizontal direction."));
		Destroy();
		return;
	}

	StopBombThrowing();
	Strafe_StopAndRestoreSettings();
	M_StraightRunState.StartLocation = GetActorLocation();
	M_StraightRunState.Direction = Direction;
	M_StraightRunState.PassOverDistance = FVector::DotProduct(PassOverLocation - GetActorLocation(), Direction);
	M_StraightRunState.EndDistance = FVector::DotProduct(EndLocation - GetActorLocation(), Direction);
	M_StraightRunState.bM_HasPassedPoint = false;
	M_StraightRunState.bM_HoldAtEnd = false;
	M_StraightRunState.bM_IsActive = true;
	SetTargetAirborneHeight(GetActorLocation().Z);
	TerrainFollow_CaptureClearanceAboveTarget(PassOverLocation);
	SetActorRotation(Direction.Rotation());
	StraightRun_ApplyFullSpeed();
}

void AAircraftMaster::StraightRun_ApplyFullSpeed() const
{
	if (not EnsureAircraftMovementIsValid())
	{
		return;
	}

	M_AircraftMovement->MaxSpeed = M_AircraftMovementSettings.MaxMoveSpeed;
	M_AircraftMovement->Acceleration = M_AircraftMovementSettings.Acceleration;
	M_AircraftMovement->Deceleration = M_AircraftMovementSettings.Deceleration;
	M_AircraftMovement->Velocity = M_StraightRunState.Direction * M_AircraftMovementSettings.MaxMoveSpeed;
	// Without input the floating pawn movement decelerates within the frame.
	M_AircraftMovement->AddInputVector(M_StraightRunState.Direction);
}

void AAircraftMaster::Tick_StraightRun(const float DeltaTime)
{
	// Re-applied every frame so no other system can bend or slow the run; the height stays at the start height,
	// which terrain following moves with the ground below.
	StraightRun_ApplyFullSpeed();
	const FVector FromStart = GetActorLocation() - M_StraightRunState.StartLocation;
	const float DistanceAlongRun = FVector::DotProduct(FromStart, M_StraightRunState.Direction);
	FVector OnLineLocation = M_StraightRunState.StartLocation + M_StraightRunState.Direction * DistanceAlongRun;
	OnLineLocation.Z = M_StraightRunState.StartLocation.Z;
	FRotator RunRotation = M_StraightRunState.Direction.Rotation();
	RunRotation.Pitch = TerrainFollow_GetClimbPitch();
	SetActorLocationAndRotation(OnLineLocation, RunRotation);

	if (not M_StraightRunState.bM_HasPassedPoint && DistanceAlongRun >= M_StraightRunState.PassOverDistance)
	{
		M_StraightRunState.bM_HasPassedPoint = true;
		OnStraightRunPassedPoint.Broadcast(this);
	}
	// Safety cap for a held run: a payload that never reports back must not keep the aircraft flying forever.
	constexpr float MaxHeldDistancePastEnd = 50000.0f;
	const bool bIsPastEnd = DistanceAlongRun >= M_StraightRunState.EndDistance;
	const bool bIsHeld = M_StraightRunState.bM_HoldAtEnd
		&& DistanceAlongRun < M_StraightRunState.EndDistance + MaxHeldDistancePastEnd;
	if (bIsPastEnd && not bIsHeld)
	{
		M_StraightRunState.bM_IsActive = false;
		Destroy();
	}
}

bool AAircraftMaster::StartRunwayTakeOff(const FAircraftRunwayTakeOffRoute& Route)
{
	if (not IsUnitAlive() || not EnsureAircraftMovementIsValid())
	{
		return false;
	}
	if (not M_RunwayTakeOff.Start(Route, M_AircraftMovementSettings.MaxMoveSpeed))
	{
		RTSFunctionLibrary::ReportError("AAircraftMaster::StartRunwayTakeOff: unusable runway route (needs a roll of "
			"at least 1 m and one climb-out point) for " + GetName());
		return false;
	}
	// Nothing else may move the aircraft meanwhile.
	M_StraightRunState.bM_IsActive = false;
	M_PendingPostLiftOffAction.Reset();
	SetMovementToIdle();
	// Weapons off and the landed vision until the climb-out ends.
	UpdateLandedState(EAircraftLandingState::Landed);
	if (IsValid(M_AnimInstAircraft))
	{
		M_AnimInstAircraft->SetIsRunwayTakeOffActive(true);
	}
	RunwayTakeOff_ApplyPose(M_RunwayTakeOff.GetStartPose());
	return true;
}

void AAircraftMaster::Tick_RunwayTakeOff(const float DeltaTime)
{
	const FAircraftRunwayTakeOffPose Pose = M_RunwayTakeOff.Tick(DeltaTime);
	RunwayTakeOff_ApplyPose(Pose);
	if (M_RunwayTakeOff.GetPhase() == EAircraftRunwayTakeOffPhase::Finished)
	{
		RunwayTakeOff_Complete(Pose);
	}
}

void AAircraftMaster::RunwayTakeOff_ApplyPose(const FAircraftRunwayTakeOffPose& Pose)
{
	SetActorLocationAndRotation(Pose.Location, Pose.Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (EnsureAircraftMovementIsValid())
	{
		// Read by the death component, the engine sound and weapon leads; the pose above stays authoritative.
		M_AircraftMovement->Velocity = Pose.Direction * Pose.Speed;
	}
	if (not IsValid(M_AnimInstAircraft))
	{
		return;
	}
	// The propeller runs at take-off power from the first metre of the roll.
	constexpr float TakeOffPropellerSpeedFraction = 0.6f;
	const float PropellerSpeed = FMath::Max(Pose.Speed,
	                                        M_AircraftMovementSettings.MaxMoveSpeed * TakeOffPropellerSpeedFraction);
	M_AnimInstAircraft->UpdateAnim(Pose.Rotation, PropellerSpeed);
}

void AAircraftMaster::RunwayTakeOff_Complete(const FAircraftRunwayTakeOffPose& EndPose)
{
	M_RunwayTakeOff.Reset();
	UpdateLandedState(EAircraftLandingState::Airborne);
	if (IsValid(M_AnimInstAircraft))
	{
		M_AnimInstAircraft->SetIsRunwayTakeOffActive(false);
	}
	SetTargetAirborneHeight(EndPose.Location.Z);
	if (EnsureAircraftMovementIsValid())
	{
		M_AircraftMovement->Velocity = EndPose.Direction.GetSafeNormal2D() * EndPose.Speed;
	}
	// Idle circling from the climb-out heading unless an order was given during the take-off.
	IssuePostLifOffAction();
	OnRunwayTakeOffCompleted.Broadcast(this);
}

void AAircraftMaster::SetStraightRunHoldAtEnd(const bool bHoldAtEnd)
{
	M_StraightRunState.bM_HoldAtEnd = bHoldAtEnd;
}

void AAircraftMaster::AircraftDrop_MoveToDropLocation()
{
	// A slung payload hangs far below the aircraft: cruise high enough for it to clear the ground on the way in.
	const float CruiseZ = M_AircraftDropRequest.bRopeSlungPayload
		                      ? AircraftDrop_GetRopeSlingCruiseZ()
		                      : GetActorLocation().Z;
	const FVector FlightTarget(
		M_AircraftDropRequest.ExecuteLocation.X,
		M_AircraftDropRequest.ExecuteLocation.Y,
		CruiseZ);
	SetTargetAirborneHeight(FlightTarget.Z);
	TerrainFollow_CaptureClearanceAboveTarget(M_AircraftDropRequest.ExecuteLocation);
	M_AircraftMoveData.SetTargetPoint(FlightTarget);
	StartMoveTo();
}

void AAircraftMaster::AircraftDrop_OnMoveCompleted()
{
	if (M_AircraftDropRequest.State == EAircraftDropRequestState::Retreating)
	{
		if (bM_IsDropAborted)
		{
			AircraftDrop_RemoveCarriedTank();
		}
		Destroy();
		return;
	}
	if (M_AircraftDropRequest.bRopeSlungPayload)
	{
		// Hover down instead of landing: no touchdown montage, landed state or stopped propellers.
		AircraftDrop_StartRopeSlingDescent();
		return;
	}

	M_AircraftDropRequest.State = EAircraftDropRequestState::VerticalLanding;
	const float TankLandingOffset = M_AircraftDropRequest.PayloadType == EAircraftDropPayloadType::Tank
		                                ? FMath::Abs(M_AircraftDropRequest.TankAttachZOffset)
		                                : 0.0f;
	// Stand on the wheels, or higher still when a tank hangs under the belly.
	const float LandingHeight = FMath::Max(TankLandingOffset, M_AircraftMovementSettings.DropLandingHeight);
	M_AircraftLandedData.LandedPosition = M_AircraftDropRequest.ExecuteLocation +
		FVector(0.0f, 0.0f, LandingHeight);
	M_AircraftLandedData.LandedRotation = GetActorRotation();
	M_AircraftLandedData.LandedRotation.Roll = 0.0f;
	StartVerticalLanding();
}

void AAircraftMaster::AircraftDrop_OnLanded()
{
	if (M_AircraftDropRequest.State != EAircraftDropRequestState::VerticalLanding)
	{
		return;
	}

	M_AircraftDropRequest.State = EAircraftDropRequestState::LandedWaiting;
	// The flight path is finished; without this the tick keeps running the move past its last point while parked.
	M_MovementState = EAircraftMovementState::Idle;
	if (bM_IsDropAborted)
	{
		// Called off while it came down: nothing gets out.
		AircraftDrop_OnStayLandedFinished();
		return;
	}
	AircraftDrop_DetachTank();
	AircraftDrop_SpawnSquads();
	AircraftDrop_PlayDropOffSound();
	OnAircraftDropLanded.Broadcast(this);

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		AircraftDrop_OnStayLandedFinished();
		return;
	}

	float SafeStayLandedTime = FMath::Max(0.0f, M_AircraftDropRequest.HowLongStayLanded);
	if (M_AircraftDropRequest.bSquadsWalkOutOfCargoDoor && M_AircraftDropRequest.PayloadType ==
		EAircraftDropPayloadType::Infantry)
	{
		const float LastSquadDelay = AAircraftMasterFilePrivate::AircraftDropCargoDoor::SecondsBetweenSquads
			* static_cast<float>(FMath::Max(0, M_AircraftDropRequest.SquadSubtypes.Num() - 1));
		SafeStayLandedTime = FMath::Max(SafeStayLandedTime,
		                                LastSquadDelay + AAircraftMasterFilePrivate::AircraftDropCargoDoor::MinLandedSecondsAfterLastSquad);
	}
	if (M_AircraftDropRequest.bRopeSlungPayload)
	{
		// The ropes are winched in before the aircraft climbs away.
		SafeStayLandedTime = FMath::Max(SafeStayLandedTime,
		                                CargoRopeSling::RetractSeconds
		                                + AAircraftMasterFilePrivate::AircraftRopeSlingFlight::MinHoverSecondsAfterRetract);
	}
	TWeakObjectPtr<AAircraftMaster> WeakThis(this);
	World->GetTimerManager().SetTimer(
		M_AircraftDropStayLandedTimerHandle,
		[WeakThis]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->AircraftDrop_OnStayLandedFinished();
		},
		SafeStayLandedTime,
		false);
}

void AAircraftMaster::EndAircraftDropStayLanded()
{
	if (M_AircraftDropRequest.State != EAircraftDropRequestState::LandedWaiting)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AircraftDropStayLandedTimerHandle);
	}
	AircraftDrop_OnStayLandedFinished();
}

void AAircraftMaster::AircraftDrop_OnStayLandedFinished()
{
	M_AircraftDropStayLandedTimerHandle.Invalidate();
	M_AircraftDropRequest.State = EAircraftDropRequestState::VerticalTakeOff;
	if (M_AircraftDropRequest.bRopeSlungPayload)
	{
		// Still airborne: climb straight out of the hover instead of a take-off from the ground.
		AircraftDrop_StartRopeSlingClimb();
		return;
	}
	StartVto();
}

void AAircraftMaster::AircraftDrop_OnVtoCompleted()
{
	if (M_AircraftDropRequest.State != EAircraftDropRequestState::VerticalTakeOff)
	{
		return;
	}

	M_AircraftDropRequest.State = EAircraftDropRequestState::Retreating;
	FVector RetreatTarget = M_AircraftDropRequest.RetreatLocation;
	if (M_AircraftDropRequest.bRopeSlungPayload)
	{
		// Leave at the height the climb ended on rather than diving towards a retreat point given at ground level.
		RetreatTarget.Z = GetActorLocation().Z;
	}
	M_AircraftMoveData.SetTargetPoint(RetreatTarget);
	StartMoveTo();
}

void AAircraftMaster::AircraftDrop_SpawnSquads() const
{
	if (M_AircraftDropRequest.PayloadType != EAircraftDropPayloadType::Infantry)
	{
		return;
	}
	if (M_AircraftDropRequest.bSquadsWalkOutOfCargoDoor)
	{
		AircraftDrop_SpawnSquadsThroughCargoDoor();
		return;
	}

	for (int32 SquadIndex = 0; SquadIndex < M_AircraftDropRequest.SquadSubtypes.Num(); ++SquadIndex)
	{
		AircraftDrop_SpawnSquad(M_AircraftDropRequest.SquadSubtypes[SquadIndex], SquadIndex);
	}
}

void AAircraftMaster::AircraftDrop_SpawnSquadsThroughCargoDoor() const
{
	UWorld* World = GetWorld();
	const int32 SquadCount = M_AircraftDropRequest.SquadSubtypes.Num();
	if (SquadCount <= 0)
	{
		return;
	}

	for (int32 SquadIndex = 0; SquadIndex < SquadCount; ++SquadIndex)
	{
		const ESquadSubtype SquadSubtype = M_AircraftDropRequest.SquadSubtypes[SquadIndex];
		const float SpawnDelay = AAircraftMasterFilePrivate::AircraftDropCargoDoor::SecondsBetweenSquads * static_cast<float>(SquadIndex);
		if (SpawnDelay <= KINDA_SMALL_NUMBER || not IsValid(World))
		{
			AircraftDrop_SpawnSquad(SquadSubtype, SquadIndex);
			continue;
		}

		// The aircraft stays landed past the last delay (AircraftDrop_OnLanded); if it dies first the remaining squads
		// are lost with it.
		FTimerHandle SpawnTimerHandle;
		const TWeakObjectPtr<const AAircraftMaster> WeakThis(this);
		World->GetTimerManager().SetTimer(
			SpawnTimerHandle,
			[WeakThis, SquadSubtype, SquadIndex]()
			{
				if (not WeakThis.IsValid())
				{
					return;
				}

				WeakThis->AircraftDrop_SpawnSquad(SquadSubtype, SquadIndex);
			},
			SpawnDelay,
			false);
	}
}

void AAircraftMaster::AircraftDrop_SpawnSquad(const ESquadSubtype SquadSubtype, const int32 SquadIndex) const
{
	ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(AsyncSpawner) || SquadSubtype == ESquadSubtype::Squad_None)
	{
		return;
	}

	const FTrainingOption SquadTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(SquadSubtype));
	UEnemyStrategicAIComponent* EnemyStrategicAIComponent = AircraftDrop_GetEnemyStrategicAIComponent();
	UObject* CallbackOwner = IsValid(EnemyStrategicAIComponent)
		? static_cast<UObject*>(EnemyStrategicAIComponent)
		: static_cast<UObject*>(const_cast<AAircraftMaster*>(this));
	const TWeakObjectPtr<UEnemyStrategicAIComponent> WeakEnemyStrategicAIComponent(EnemyStrategicAIComponent);
	const FVector OutsideLocation = AircraftDrop_GetProjectedSquadSpawnLocation(SquadIndex);
	const bool bWalkOutOfCargoDoor = M_AircraftDropRequest.bSquadsWalkOutOfCargoDoor;
	const bool bHandPayloadToEnemyAI = M_AircraftDropRequest.bHandPayloadToEnemyAI;
	const TWeakObjectPtr<AAircraftMaster> WeakAircraft(const_cast<AAircraftMaster*>(this));
	const FVector SpawnLocation = bWalkOutOfCargoDoor ? AircraftDrop_GetProjectedCargoDoorLocation() : OutsideLocation;
	// The drop's player picks the director squad class (the human has none and gets the spawner's class).
	AsyncSpawner->AsyncSpawnOptionForPlayer(
		M_AircraftDropRequest.OwningPlayer,
		SquadTrainingOption,
		SpawnLocation,
		CallbackOwner,
		SquadIndex,
		[WeakEnemyStrategicAIComponent, WeakAircraft, bWalkOutOfCargoDoor, bHandPayloadToEnemyAI, SpawnLocation,
			OutsideLocation](
		const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (bWalkOutOfCargoDoor)
			{
				AircraftDrop_OrderSquadWalkOut(SpawnedActor, SpawnLocation, OutsideLocation);
			}
			// A mission that orders the payload itself listens on the aircraft; with the aircraft already gone
			// nobody would order the squad, so it goes to the enemy AI after all.
			const bool bMissionTakesSquad = not bHandPayloadToEnemyAI && WeakAircraft.IsValid();
			if (WeakEnemyStrategicAIComponent.IsValid() && not bMissionTakesSquad)
			{
				WeakEnemyStrategicAIComponent->RegisterDroppedUnitWithBlackboardWhenReady(SpawnedActor);
			}
			if (WeakAircraft.IsValid() && IsValid(SpawnedActor))
			{
				WeakAircraft->OnAircraftDropSquadReleased.Broadcast(WeakAircraft.Get(), SpawnedActor);
			}
		},
		FRotator::ZeroRotator,
		// A later AI player's squads are spawned for it; the human's and the first AI player's keep the owner
		// of their Blueprint.
		FRTSUnitOwnerSpawning::GetOwnerOverrideForAIPlayer(M_AircraftDropRequest.OwningPlayer));
}

FVector AAircraftMaster::AircraftDrop_GetProjectedCargoDoorLocation() const
{
	FVector DoorLocation = M_AircraftDropRequest.ExecuteLocation;
	if (IsValid(M_AircraftMesh) && M_AircraftMesh->DoesSocketExist(AAircraftMasterFilePrivate::AircraftDropCargoDoor::SocketName))
	{
		const FVector SocketLocation = M_AircraftMesh->GetSocketLocation(AAircraftMasterFilePrivate::AircraftDropCargoDoor::SocketName);
		DoorLocation = FVector(SocketLocation.X, SocketLocation.Y, M_AircraftDropRequest.ExecuteLocation.Z);
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			TEXT("AAircraftMaster: squads should walk out of the cargo door, but the aircraft mesh has no socket "
				"'CargoDoor'; they leave from under the aircraft instead. Aircraft: ") + GetName());
	}

	bool bWasProjected = false;
	return URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(
		this,
		DoorLocation,
		AAircraftMasterFilePrivate::AircraftDropCargoDoor::ProjectionExtent,
		bWasProjected);
}

void AAircraftMaster::AircraftDrop_OrderSquadWalkOut(AActor* SpawnedSquad, const FVector& DoorLocation,
                                                     const FVector& OutsideLocation)
{
	ASquadController* Squad = Cast<ASquadController>(SpawnedSquad);
	if (not IsValid(Squad))
	{
		return;
	}

	const FRotator FacingAwayFromAircraft = UKismetMathLibrary::FindLookAtRotation(DoorLocation, OutsideLocation);
	const FRotator FinalRotation(0.0f, FacingAwayFromAircraft.Yaw, 0.0f);
	const auto OrderOut = [OutsideLocation, FinalRotation](ASquadController* LoadedSquad)
	{
		if (not IsValid(LoadedSquad))
		{
			return;
		}
		if (LoadedSquad->MoveToLocation(OutsideLocation, true, FinalRotation) != ECommandQueueError::NoError)
		{
			RTSFunctionLibrary::ReportError(
				TEXT("AAircraftMaster: a squad that appeared at the cargo door could not be ordered out of the aircraft: ")
				+ LoadedSquad->GetName());
		}
	};
	// The walkers load asynchronously; an order given before they exist would finish at once and leave them at the door.
	if (Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		OrderOut(Squad);
		return;
	}
	Squad->OnSquadFullyLoaded.AddLambda(OrderOut);
}

void AAircraftMaster::AircraftDrop_AttachTank()
{
	if (M_AircraftDropRequest.PayloadType != EAircraftDropPayloadType::Tank ||
		not M_AircraftDropRequest.AttachedTank.IsValid())
	{
		return;
	}

	ATankMaster* Tank = M_AircraftDropRequest.AttachedTank.Get();
	if (USelectionComponent* TankSelectionComponent = Tank->GetSelectionComponent())
	{
		TankSelectionComponent->SetCanBeSelected(false);
	}
	Tank->SetTurretsDisabled();
	if (IsValid(Tank->GetTankMesh()))
	{
		Tank->GetTankMesh()->SetSimulatePhysics(false);
	}
	Tank->SetAudioCompsDisabled(true);
	UFowComp* MyFow = GetFowComponent();
	if (IsValid(Tank->GetFowComponent()) && IsValid(MyFow))
	{
		M_AircraftDropRequest.AttachedTankVisionRadius = Tank->GetFowComponent()->GetBaseVisionRadius();
		Tank->GetFowComponent()->SetVisionRadius(MyFow->GetVisionRadius());
	}

	Tank->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	Tank->SetActorRelativeLocation(FVector(0.0f, 0.0f, M_AircraftDropRequest.TankAttachZOffset));
	if (M_AircraftDropRequest.bRopeSlungPayload)
	{
		// Hangs nose-forward under the aircraft whatever heading it was spawned with.
		Tank->SetActorRelativeRotation(FRotator::ZeroRotator);
		AircraftDrop_CreateRopeSling(Tank);
	}
}

void AAircraftMaster::AircraftDrop_DetachTank()
{
	if (not M_AircraftDropRequest.AttachedTank.IsValid())
	{
		return;
	}

	ATankMaster* Tank = M_AircraftDropRequest.AttachedTank.Get();
	const bool bIsRopeSlung = M_AircraftDropRequest.bRopeSlungPayload;
	if (bIsRopeSlung && GetHasCargoRopeSling())
	{
		// Lets go of the tank before it is detached so the sling no longer positions it; the ropes winch up.
		M_CargoRopeSling->ReleasePayload();
	}
	Tank->SetAudioCompsDisabled(false);
	Tank->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (bIsRopeSlung)
	{
		AircraftDrop_PlaceRopeSlungTankOnGround(Tank);
	}
	else
	{
		Tank->SetActorLocation(M_AircraftDropRequest.ExecuteLocation);
	}
	USkeletalMeshComponent* TankMesh = Tank->GetTankMesh();
	if (IsValid(TankMesh) && AircraftDrop_ShouldEnablePayloadPhysics(Tank))
	{
		TankMesh->SetSimulatePhysics(true);
		if (bIsRopeSlung)
		{
			// Starts at rest on the ground: no velocity left over from the hover to bounce or slide it.
			TankMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
			TankMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
	if (IsValid(Tank->GetFowComponent()))
	{
		Tank->GetFowComponent()->SetVisionRadius(M_AircraftDropRequest.AttachedTankVisionRadius);
	}

	Tank->EnableWeaponsAfterAircraftDrop();
	if (USelectionComponent* TankSelectionComponent = Tank->GetSelectionComponent())
	{
		TankSelectionComponent->SetCanBeSelected(true);
	}

	AircraftDrop_RegisterEnemyPayloadUnit(Tank);
	OnAircraftDropPayloadReleased.Broadcast(this, Tank);
}

void AAircraftMaster::AircraftDrop_RegisterEnemyPayloadUnit(AActor* DroppedUnit) const
{
	if (not M_AircraftDropRequest.bHandPayloadToEnemyAI)
	{
		// The mission that asked for this drop orders the unit (OnAircraftDropPayloadReleased).
		return;
	}
	UEnemyStrategicAIComponent* EnemyStrategicAIComponent = AircraftDrop_GetEnemyStrategicAIComponent();
	if (not IsValid(EnemyStrategicAIComponent))
	{
		return;
	}

	EnemyStrategicAIComponent->RegisterDroppedUnitWithBlackboardWhenReady(DroppedUnit);
}

UEnemyStrategicAIComponent* AAircraftMaster::AircraftDrop_GetEnemyStrategicAIComponent() const
{
	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::IsValidAIPlayer(M_AircraftDropRequest.OwningPlayer)
		: M_AircraftDropRequest.OwningPlayer == RTSPlayers::HumanPlayer)
	{
		return nullptr;
	}

	// Dropped units go to the controller of the AI player the drop was made for.
	AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerForPlayer(
		this, M_AircraftDropRequest.OwningPlayer);
	if (not IsValid(EnemyController))
	{
		return nullptr;
	}

	return EnemyController->GetEnemyStrategicAIComponent();
}

void AAircraftMaster::AircraftDrop_PlayDropOffSound() const
{
	if (not IsValid(M_AircraftDropRequest.DropOffSound))
	{
		return;
	}
	FRTSNetCue Cue;
	Cue.Kind = ERTSNetCue::AircraftDropOff;
	Cue.Amount = RTSNetLoadedAsset::Key(M_AircraftDropRequest.DropOffSound);
	Cue.Point = M_AircraftDropRequest.ExecuteLocation;
	FRTSNetCues::Note(*this, Cue, ERTSNetCueAudience::Seers);

	UGameplayStatics::PlaySoundAtLocation(
		this,
		M_AircraftDropRequest.DropOffSound,
		M_AircraftDropRequest.ExecuteLocation,
		FRotator::ZeroRotator,
		1.0f,
		1.0f,
		0.0f,
		M_AircraftDropRequest.DropOffSoundAttenuation,
		M_AircraftDropRequest.DropOffSoundConcurrency);
}

FVector AAircraftMaster::AircraftDrop_GetProjectedSquadSpawnLocation(const int32 SquadIndex) const
{
	const float Angle = static_cast<float>(SquadIndex) * 2.0f * PI /
		FMath::Max(1, M_AircraftDropRequest.SquadSubtypes.Num());
	const FVector DesiredLocation = M_AircraftDropRequest.ExecuteLocation + FVector(
		FMath::Cos(Angle) * M_AircraftDropRequest.RadiusSpawnSquads,
		FMath::Sin(Angle) * M_AircraftDropRequest.RadiusSpawnSquads,
		0.0f);

	bool bWasProjected = false;
	const FVector Projected = URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(
		this,
		DesiredLocation,
		FVector(2.0f, 2.0f, 2.0f),
		bWasProjected);
	if (bWasProjected)
	{
		return Projected;
	}
	// Off the navmesh (cliffs, a drop next to the map edge) the ring point keeps the drop point's height: on a slope
	// that is inside the ground, past the landscape edge there is nothing below. Either way the squad falls out of
	// the world, so it stands on the landscape below the point, or at the drop point when there is none.
	float GroundZ = 0.0f;
	if (TraceLandscapeGroundZ(DesiredLocation, GroundZ))
	{
		return FVector(DesiredLocation.X, DesiredLocation.Y, GroundZ);
	}
	return M_AircraftDropRequest.ExecuteLocation;
}

bool AAircraftMaster::GetHasCargoRopeSling() const
{
	// Not an error: only rope-slung drops create the sling, and it destroys itself once the ropes are in.
	return IsValid(M_CargoRopeSling);
}

bool AAircraftMaster::AircraftDrop_GetIsRopeSlingFlightActive() const
{
	if (not M_AircraftDropRequest.bRopeSlungPayload)
	{
		return false;
	}
	const EAircraftDropRequestState State = M_AircraftDropRequest.State;
	return State == EAircraftDropRequestState::VerticalLanding
		|| State == EAircraftDropRequestState::LandedWaiting
		|| State == EAircraftDropRequestState::VerticalTakeOff;
}

void AAircraftMaster::AircraftDrop_CreateRopeSling(ATankMaster* Tank)
{
	AircraftDrop_DestroyRopeSling();
	UCargoRopeSlingComponent* RopeSling = NewObject<UCargoRopeSlingComponent>(this);
	if (not IsValid(RopeSling))
	{
		return;
	}
	RopeSling->RegisterComponent();
	M_CargoRopeSling = RopeSling;
	const float HangDistance = FMath::Abs(M_AircraftDropRequest.TankAttachZOffset);
	if (not RopeSling->StartSling(M_AircraftMesh, Tank, HangDistance))
	{
		// The drop still works without ropes; StartSling reported why.
		AircraftDrop_DestroyRopeSling();
	}
}

void AAircraftMaster::AircraftDrop_DestroyRopeSling()
{
	if (GetHasCargoRopeSling())
	{
		M_CargoRopeSling->DestroySlingImmediately();
	}
	M_CargoRopeSling = nullptr;
}

float AAircraftMaster::AircraftDrop_GetRopeSlingCruiseZ() const
{
	const float HangDistance = FMath::Abs(M_AircraftDropRequest.TankAttachZOffset);
	const float MinCruiseZ = AircraftRopeSling::GetMinCruiseZ(AircraftDrop_GetHighestGroundZAlongApproach(),
	                                                          HangDistance);
	return FMath::Max(GetActorLocation().Z, MinCruiseZ);
}

float AAircraftMaster::AircraftDrop_GetHighestGroundZAlongApproach() const
{
	const FVector ApproachStart = GetActorLocation();
	const FVector ApproachEnd = M_AircraftDropRequest.ExecuteLocation;
	float HighestGroundZ = ApproachEnd.Z;
	const int32 SampleCount = AAircraftMasterFilePrivate::AircraftRopeSlingFlight::ApproachGroundSamples;
	for (int32 SampleIndex = 0; SampleIndex <= SampleCount; ++SampleIndex)
	{
		const float Alpha = static_cast<float>(SampleIndex) / static_cast<float>(SampleCount);
		float GroundZ = 0.f;
		if (TraceLandscapeGroundZ(FMath::Lerp(ApproachStart, ApproachEnd, Alpha), GroundZ))
		{
			HighestGroundZ = FMath::Max(HighestGroundZ, GroundZ);
		}
	}
	return HighestGroundZ;
}

bool AAircraftMaster::TraceLandscapeGroundZ(const FVector& Location, float& OutGroundZ) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}

	const FVector TraceStart(Location.X, Location.Y, Location.Z + AAircraftMasterFilePrivate::AircraftGroundTrace::HalfHeight);
	const FVector TraceEnd(Location.X, Location.Y, Location.Z - AAircraftMasterFilePrivate::AircraftGroundTrace::HalfHeight);
	FCollisionQueryParams TraceParams(FName(TEXT("AircraftLandscapeGroundTrace")), false, this);
	if (M_AircraftDropRequest.AttachedTank.IsValid())
	{
		TraceParams.AddIgnoredActor(M_AircraftDropRequest.AttachedTank.Get());
	}
	for (int32 TraceIndex = 0; TraceIndex <= AAircraftMasterFilePrivate::AircraftGroundTrace::MaxSkippedMovableHits; ++TraceIndex)
	{
		FHitResult GroundHit;
		if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE,
		                                        TraceParams))
		{
			return false;
		}
		if (AAircraftMasterFilePrivate::AircraftGroundTrace::GetIsStaticGroundHit(GroundHit))
		{
			OutGroundZ = GroundHit.ImpactPoint.Z;
			return true;
		}
		TraceParams.AddIgnoredActor(GroundHit.GetActor());
	}
	return false;
}

void AAircraftMaster::AircraftDrop_StartRopeSlingDescent()
{
	M_AircraftDropRequest.State = EAircraftDropRequestState::VerticalLanding;
	// The flight path is finished; the rope-sling tick owns the movement from here.
	M_MovementState = EAircraftMovementState::Idle;
	if (EnsureAircraftMovementIsValid())
	{
		M_AircraftMovement->KillMovement();
	}
	if (GetHasCargoRopeSling())
	{
		// Fades out well before touchdown so the payload comes down straight onto the drop point.
		M_CargoRopeSling->SetSwayEnabled(false);
	}

	const float HangDistance = FMath::Abs(M_AircraftDropRequest.TankAttachZOffset);
	const FVector HoverLocation = M_AircraftDropRequest.ExecuteLocation + FVector(0.0f, 0.0f, HangDistance);
	AircraftDrop_StartRopeSlingPhase(HoverLocation, AAircraftMasterFilePrivate::AircraftRopeSlingFlight::DescentSpeed,
	                                 AAircraftMasterFilePrivate::AircraftRopeSlingFlight::MinDescentSeconds);
}

void AAircraftMaster::AircraftDrop_OnRopeSlingPayloadGrounded()
{
	if (GetHasCargoRopeSling())
	{
		M_CargoRopeSling->SnapPayloadToRest();
	}
	M_RopeSlingFlight.HoverBaseZ = GetActorLocation().Z;
	M_RopeSlingFlight.HoverPhase = 0.f;
	// Same drop flow as a landing: releases the tank, plays the drop sound and waits HowLongStayLanded.
	AircraftDrop_OnLanded();
}

void AAircraftMaster::AircraftDrop_StartRopeSlingClimb()
{
	const FVector CurrentLocation = GetActorLocation();
	const float ClimbTargetZ = FMath::Max(M_AircraftLandedData.TargetAirborneHeight,
	                                      CurrentLocation.Z + AAircraftMasterFilePrivate::AircraftRopeSlingFlight::MinClimbHeight);
	AircraftDrop_StartRopeSlingPhase(FVector(CurrentLocation.X, CurrentLocation.Y, ClimbTargetZ),
	                                 AAircraftMasterFilePrivate::AircraftRopeSlingFlight::ClimbSpeed, AAircraftMasterFilePrivate::AircraftRopeSlingFlight::MinClimbSeconds);
}

void AAircraftMaster::AircraftDrop_StartRopeSlingPhase(const FVector& TargetLocation, const float Speed,
                                                       const float MinDuration)
{
	M_RopeSlingFlight.StartLocation = GetActorLocation();
	M_RopeSlingFlight.StartRotation = GetActorRotation();
	M_RopeSlingFlight.TargetLocation = TargetLocation;
	M_RopeSlingFlight.Elapsed = 0.f;
	const float Distance = FVector::Dist(M_RopeSlingFlight.StartLocation, TargetLocation);
	M_RopeSlingFlight.Duration = FMath::Max(MinDuration, Distance / FMath::Max(Speed, KINDA_SMALL_NUMBER));
}

float AAircraftMaster::AircraftDrop_AdvanceRopeSlingPhase(const float DeltaTime)
{
	M_RopeSlingFlight.Elapsed += DeltaTime;
	if (M_RopeSlingFlight.Duration <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}
	const float LinearAlpha = FMath::Clamp(M_RopeSlingFlight.Elapsed / M_RopeSlingFlight.Duration, 0.f, 1.f);
	return FMath::SmoothStep(0.f, 1.f, LinearAlpha);
}

void AAircraftMaster::Tick_RopeSlingDrop(const float DeltaTime)
{
	switch (M_AircraftDropRequest.State)
	{
	case EAircraftDropRequestState::VerticalLanding:
		Tick_RopeSlingDescent(DeltaTime);
		break;
	case EAircraftDropRequestState::LandedWaiting:
		Tick_RopeSlingHover(DeltaTime);
		break;
	case EAircraftDropRequestState::VerticalTakeOff:
		Tick_RopeSlingClimb(DeltaTime);
		break;
	default:
		break;
	}
}

void AAircraftMaster::Tick_RopeSlingDescent(const float DeltaTime)
{
	const float Alpha = AircraftDrop_AdvanceRopeSlingPhase(DeltaTime);
	const FVector NewLocation = FMath::Lerp(M_RopeSlingFlight.StartLocation, M_RopeSlingFlight.TargetLocation, Alpha);
	// Levels out on the way down so the payload, which hangs in the aircraft's frame, touches down upright.
	FRotator NewRotation = M_RopeSlingFlight.StartRotation;
	NewRotation.Pitch = FMath::Lerp(M_RopeSlingFlight.StartRotation.Pitch, 0.f, Alpha);
	NewRotation.Roll = FMath::Lerp(M_RopeSlingFlight.StartRotation.Roll, 0.f, Alpha);
	SetActorLocationAndRotation(NewLocation, NewRotation);
	if (Alpha < 1.f)
	{
		return;
	}
	AircraftDrop_OnRopeSlingPayloadGrounded();
}

void AAircraftMaster::Tick_RopeSlingHover(const float DeltaTime)
{
	// Starts at phase zero, so the bob begins exactly where the payload was set down.
	M_RopeSlingFlight.HoverPhase += DeltaTime * AAircraftMasterFilePrivate::AircraftRopeSlingFlight::HoverBobAngularSpeed;
	const FVector CurrentLocation = GetActorLocation();
	const float BobOffset = AAircraftMasterFilePrivate::AircraftRopeSlingFlight::HoverBobAmplitude * FMath::Sin(M_RopeSlingFlight.HoverPhase);
	SetActorLocation(FVector(CurrentLocation.X, CurrentLocation.Y, M_RopeSlingFlight.HoverBaseZ + BobOffset));
}

void AAircraftMaster::Tick_RopeSlingClimb(const float DeltaTime)
{
	const float Alpha = AircraftDrop_AdvanceRopeSlingPhase(DeltaTime);
	SetActorLocation(FMath::Lerp(M_RopeSlingFlight.StartLocation, M_RopeSlingFlight.TargetLocation, Alpha));
	if (Alpha < 1.f)
	{
		return;
	}
	SetTargetAirborneHeight(GetActorLocation().Z);
	AircraftDrop_OnVtoCompleted();
}

void AAircraftMaster::AircraftDrop_PlaceRopeSlungTankOnGround(ATankMaster* Tank) const
{
	if (not IsValid(Tank))
	{
		return;
	}
	// Exactly on the ordered spot, level, keeping the heading it hung with; physics starts from this pose.
	const FRotator UprightRotation(0.0f, Tank->GetActorRotation().Yaw, 0.0f);
	Tank->SetActorLocationAndRotation(M_AircraftDropRequest.ExecuteLocation, UprightRotation, false, nullptr,
	                                  ETeleportType::ResetPhysics);
}

bool AAircraftMaster::AircraftDrop_ShouldEnablePayloadPhysics(const ATankMaster* Tank)
{
	const ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(Tank);
	if (not IsValid(NomadicVehicle))
	{
		return true;
	}
	// In building form the chassis is hidden without collision; simulating it would let it fall through the world.
	return NomadicVehicle->GetIsInTruckMode();
}

// -------------------------------------------------------------
// ----------------------- Terrain Follow -----------------------
// -------------------------------------------------------------

void AAircraftMaster::SetTargetAirborneHeight(const float NewTargetAirborneHeight)
{
	M_AircraftLandedData.TargetAirborneHeight = NewTargetAirborneHeight;
	M_TerrainFollow.ResetClearance();
}

void AAircraftMaster::BeginPlay_InitTerrainFollow()
{
	const float SampleInterval = M_AircraftMovementSettings.TerrainFollowSettings.SampleInterval;
	M_TerrainFollow.SetSamplePhase(FMath::FRandRange(0.f, SampleInterval));
}

void AAircraftMaster::Tick_TerrainFollow(const float DeltaTime)
{
	const FAircraftTerrainFollowSettings& Settings = M_AircraftMovementSettings.TerrainFollowSettings;
	if (not Settings.bEnabled)
	{
		return;
	}
	if (not TerrainFollow_GetIsAllowed())
	{
		M_TerrainFollow.Suspend();
		return;
	}
	if (M_TerrainFollow.TickSampleTimer(DeltaTime, Settings.SampleInterval))
	{
		TerrainFollow_SampleGround();
	}
	const float DeltaZ = M_TerrainFollow.AdvanceFlightHeight(
		DeltaTime, M_AircraftLandedData.TargetAirborneHeight, Settings);
	if (FMath::IsNearlyZero(DeltaZ))
	{
		return;
	}
	TerrainFollow_ShiftCruiseHeight(DeltaZ);
}

bool AAircraftMaster::TerrainFollow_GetIsAllowed() const
{
	if (M_StraightRunState.bM_IsActive)
	{
		return true;
	}
	if (M_LandedState != EAircraftLandingState::Airborne)
	{
		return false;
	}
	// A slung payload's cruise height is already planned to clear the highest ground on the way in.
	const bool bIsRopeSlungApproach = M_AircraftDropRequest.bRopeSlungPayload
		&& M_AircraftDropRequest.State == EAircraftDropRequestState::MovingToDropLocation;
	if (bIsRopeSlungApproach || AircraftDrop_GetIsRopeSlingFlightActive())
	{
		return false;
	}
	// Carpet bombs are aimed below the aircraft from the height the run was planned at.
	const bool bIsCarpetBombingRun = M_CarpetBombingState.Phase == EAircraftCarpetBombingPhase::BombingToEnd
		|| M_CarpetBombingState.Phase == EAircraftCarpetBombingPhase::BombingToStart;
	if (bIsCarpetBombingRun)
	{
		return false;
	}
	// The dive and its recovery aim the guns and bombs: they keep the exact heights of the attack path.
	const bool bIsAttackDive = M_MovementState == EAircraftMovementState::AttackMove
		&& M_AircraftAttackData.Path.GetIsFlyingDiveSegment();
	return not bIsAttackDive;
}

void AAircraftMaster::TerrainFollow_SampleGround()
{
	const FVector AircraftLocation = GetActorLocation();
	float GroundBelowZ = 0.f;
	if (not TraceLandscapeGroundZ(AircraftLocation, GroundBelowZ))
	{
		// Past the landscape edge there is nothing to follow; keep the current height.
		return;
	}
	if (M_StrafeState.bM_IsHuntingAfterStrafe)
	{
		TerrainFollow_SampleGroundWhileHunting(GroundBelowZ);
		return;
	}

	float HighestGroundZ = GroundBelowZ;
	const FVector FlightDirection = GetVelocity().GetSafeNormal2D();
	// At cruise speed at least: an aircraft still speeding up after an order would otherwise look too short ahead.
	const float LookAheadSpeed = FMath::Max(GetVelocity().Size2D(), M_AircraftMovementSettings.MaxMoveSpeed);
	const FVector LookAheadOffset = FlightDirection * LookAheadSpeed
		* M_AircraftMovementSettings.TerrainFollowSettings.LookAheadSeconds;
	if (not LookAheadOffset.IsNearlyZero())
	{
		const int32 SampleCount = AAircraftMasterFilePrivate::AircraftTerrainFollowSampling::LookAheadSamples;
		for (int32 SampleIndex = 1; SampleIndex <= SampleCount; ++SampleIndex)
		{
			const float Alpha = static_cast<float>(SampleIndex) / static_cast<float>(SampleCount);
			float GroundAheadZ = 0.f;
			if (TraceLandscapeGroundZ(AircraftLocation + LookAheadOffset * Alpha, GroundAheadZ))
			{
				HighestGroundZ = FMath::Max(HighestGroundZ, GroundAheadZ);
			}
		}
	}
	// Only the first sample after the cruise height was set uses the clearance floor: regular cruise flight keeps
	// at least the minimum cruise clearance.
	const FAircraftTerrainFollowSettings& Settings = M_AircraftMovementSettings.TerrainFollowSettings;
	const float CruiseClearanceFloor = FMath::Max(Settings.MinGroundClearance, Settings.MinCruiseClearance);
	M_TerrainFollow.OnGroundSampled(GroundBelowZ, HighestGroundZ, M_AircraftLandedData.TargetAirborneHeight,
	                                CruiseClearanceFloor);
}
void AAircraftMaster::TerrainFollow_ShiftCruiseHeight(const float DeltaZ)
{
	AddActorWorldOffset(FVector(0.f, 0.f, DeltaZ));
	M_AircraftLandedData.TargetAirborneHeight += DeltaZ;
	M_StraightRunState.StartLocation.Z += DeltaZ;
	// The path moves with the aircraft, so homing keeps its shape and the segment progress stays exact.
	if (M_MovementState == EAircraftMovementState::MovingTo)
	{
		M_AircraftMoveData.Path.ShiftHeight(DeltaZ);
	}
	else if (M_MovementState == EAircraftMovementState::AttackMove)
	{
		M_AircraftAttackData.Path.ShiftHeight(DeltaZ);
	}
}
void AAircraftMaster::TerrainFollow_CaptureClearanceAboveTarget(const FVector& TargetLocation,
                                                              const float MinClearance)
{
	float TargetGroundZ = 0.f;
	if (not TraceLandscapeGroundZ(TargetLocation, TargetGroundZ))
	{
		// No landscape at the target: the ground below the aircraft sets the clearance on the next sample.
		return;
	}
	const float ClearanceFloor = FMath::Max(M_AircraftMovementSettings.TerrainFollowSettings.MinGroundClearance,
	                                        MinClearance);
	M_TerrainFollow.CaptureClearance(TargetGroundZ, M_AircraftLandedData.TargetAirborneHeight, ClearanceFloor);
}
void AAircraftMaster::TerrainFollow_SampleGroundWhileHunting(const float GroundBelowZ)
{
	// The regular cruise keeps its clearance over the highest ground 3.5 s ahead. Hunting after a strafe, that climbed
	// the aircraft over ridges beyond the hunted unit and over the turn's lower ground: it dived from 35-50 m above the
	// unit instead of the strafe's 26 m and the fixed guns could not depress onto it (preview desert, 2026-11-25).
	// The hunt holds the strafe height over the hunted unit's ground and only climbs for ground close ahead.
	constexpr float HuntLookAheadSeconds = 1.5f;
	constexpr float HuntMinClearanceOverTerrainCm = 1500.f;
	const FVector AircraftLocation = GetActorLocation();
	const FVector FlightDirection = GetVelocity().GetSafeNormal2D();
	const FVector LookAheadOffset = FlightDirection * FMath::Max(GetVelocity().Size2D(),
	                                                             M_AircraftMovementSettings.MaxMoveSpeed)
		* HuntLookAheadSeconds;
	float NearHighestGroundZ = GroundBelowZ;
	for (int32 SampleIndex = 1; SampleIndex <= AAircraftMasterFilePrivate::AircraftTerrainFollowSampling::LookAheadSamples; ++SampleIndex)
	{
		const float Alpha = static_cast<float>(SampleIndex) / AAircraftMasterFilePrivate::AircraftTerrainFollowSampling::LookAheadSamples;
		float GroundAheadZ = 0.f;
		if (TraceLandscapeGroundZ(AircraftLocation + LookAheadOffset * Alpha, GroundAheadZ))
		{
			NearHighestGroundZ = FMath::Max(NearHighestGroundZ, GroundAheadZ);
		}
	}
	// The terrain follow flies at (ground it is handed) + clearance: hand it the unit's ground, raised only as far as
	// the near terrain needs to stay HuntMinClearanceOverTerrainCm below the aircraft.
	const float HuntGroundZ = M_StrafeState.HuntGroundZ;
	const float GroundForNearTerrainZ = NearHighestGroundZ + HuntMinClearanceOverTerrainCm
		- M_TerrainFollow.GetClearance();
	const FAircraftTerrainFollowSettings& Settings = M_AircraftMovementSettings.TerrainFollowSettings;
	M_TerrainFollow.OnGroundSampled(HuntGroundZ, FMath::Max(HuntGroundZ, GroundForNearTerrainZ),
	                                M_AircraftLandedData.TargetAirborneHeight,
	                                FMath::Max(Settings.MinGroundClearance, Settings.MinCruiseClearance));
}
float AAircraftMaster::TerrainFollow_GetClimbPitch() const
{
	return M_TerrainFollow.GetClimbPitch(GetVelocity().Size2D(),
	                                     M_AircraftMovementSettings.TerrainFollowSettings.MaxClimbPitch);
}
bool AAircraftMaster::GetIsFlightModelActive() const
{
	return M_AircraftMovementSettings.FlightModelSettings.bEnabled
		&& not AAircraftMasterFilePrivate::AircraftBankToTurnFlight::GetIsLegacyFlightRequested();
}
void AAircraftMaster::Tick_FlyPath(FAircraftPath& Path, const bool bIsAttackPath, const float DeltaTime)
{
	if (not FlyPath_AdvancePassedPoints(Path, bIsAttackPath))
	{
		FlyPath_ContinueAfterPathEnded(DeltaTime);
		return;
	}
	if (bIsAttackPath && not M_AircraftAttackData.bM_IsAttackGround && IsValid(M_AircraftAttackData.TargetActor))
	{
		// A target that drives on is followed on the run-in, so the dive planned at its end still finds it ahead.
		Path.ReaimRunInEnd(GetActorLocation(), M_AircraftAttackData.TargetActor->GetActorLocation());
	}
	if (bIsAttackPath)
	{
		CannonRun_FollowDrivingVehicle(Path, DeltaTime);
	}
	FlyAlongPath(Path, DeltaTime);
}
void AAircraftMaster::FlyAlongPath(const FAircraftPath& Path, const float DeltaTime)
{
	const bool bIsDiving = Path.GetIsFlyingDiveSegment();
	const FVector AimPoint = Path.GetLookAheadPoint(GetActorLocation(), GetFlightLookAheadDistance(bIsDiving));
	TOptional<float> FloorZ = Path.GetFloorZOfCurrentSegment();
	if (bIsDiving)
	{
		FloorZ = FlyPath_GetDiveFloorAboveGroundBelow(FloorZ, DeltaTime);
	}
	else
	{
		// The next dive samples the ground under it on its first frame, never a sample from an earlier dive.
		M_DiveGroundFloor.Reset();
	}
	const float WantedSpeed = FlyPath_GetWantedSpeed(Path);
	const bool bIsArriving = WantedSpeed < M_AircraftMovementSettings.MaxMoveSpeed;
	FlyTowardPoint(AimPoint, WantedSpeed, FloorZ, not bIsDiving, DeltaTime, bIsArriving,
	               bIsArriving ? FlyPath_GetArrivalDeceleration(Path) : 0.f);
}
float AAircraftMaster::FlyPath_GetWantedSpeed(const FAircraftPath& Path) const
{
	const float CruiseSpeed = M_AircraftMovementSettings.MaxMoveSpeed;
	const bool bEndsInHover = (M_AircraftReturnData.TargetOwner.IsValid() && M_AircraftReturnData.bNavigatingToSocket)
		|| M_AircraftDropRequest.State == EAircraftDropRequestState::MovingToDropLocation;
	if (not bEndsInHover || Path.PathPoints.IsEmpty())
	{
		return CruiseSpeed;
	}
	// Slows down on the way in so the hover or vertical landing does not start from cruise speed.
	const FAircraftFlightModelSettings& Settings = M_AircraftMovementSettings.FlightModelSettings;
	// Along the path, not straight: a pad behind the aircraft is still a whole turn away.
	const float DistanceToEnd = Path.GetRemainingLength(GetActorLocation());
	const float BrakingSpeed = FMath::Sqrt(2.f * FlyPath_GetArrivalDeceleration(Path) * DistanceToEnd);
	return FMath::Clamp(BrakingSpeed, FMath::Min(Settings.MinArrivalSpeed, CruiseSpeed), CruiseSpeed);
}
float AAircraftMaster::FlyPath_GetArrivalDeceleration(const FAircraftPath& Path) const
{
	// A short approach brakes harder than the comfortable rate, so the hover still starts slow.
	constexpr float MaxArrivalDeceleration = 2500.f;
	const FAircraftFlightModelSettings& Settings = M_AircraftMovementSettings.FlightModelSettings;
	const float DistanceToEnd = FMath::Max(Path.GetRemainingLength(GetActorLocation()), 1.f);
	const float Speed = GetVelocity().Size();
	const float NeededDeceleration = (Speed * Speed - Settings.MinArrivalSpeed * Settings.MinArrivalSpeed)
		/ (2.f * DistanceToEnd);
	return FMath::Clamp(NeededDeceleration, Settings.ArrivalDeceleration,
	                    FMath::Max(MaxArrivalDeceleration, Settings.ArrivalDeceleration));
}
TOptional<float> AAircraftMaster::FlyPath_GetDiveFloorAboveGroundBelow(const TOptional<float>& PathFloorZ,
                                                                    const float DeltaTime)
{
	using namespace AAircraftMasterFilePrivate::AircraftDiveGroundFloor;
	FAircraftDiveGroundFloor& Floor = M_DiveGroundFloor;
	Floor.SecondsToNextSample -= DeltaTime;
	if (Floor.SecondsToNextSample <= 0.f)
	{
		Floor.SecondsToNextSample = SampleIntervalSeconds;
		float GroundBelowZ = 0.f;
		if (TraceLandscapeGroundZ(GetActorLocation(), GroundBelowZ))
		{
			Floor.SampledGroundZ = GroundBelowZ;
			if (not Floor.bM_HasGround)
			{
				Floor.GroundZ = GroundBelowZ;
				Floor.bM_HasGround = true;
			}
		}
	}
	if (not Floor.bM_HasGround)
	{
		return PathFloorZ;
	}
	// Between samples the floor slides toward the newest one, so sloped ground does not snap the pitch.
	Floor.GroundZ = FMath::FInterpConstantTo(Floor.GroundZ, Floor.SampledGroundZ, DeltaTime, MaxFloorChangeSpeed);
	const float GroundFloorZ = Floor.GroundZ + ClearanceAboveGroundBelow;
	return PathFloorZ.IsSet() ? FMath::Max(PathFloorZ.GetValue(), GroundFloorZ) : GroundFloorZ;
}
bool AAircraftMaster::FlyPath_AdvancePassedPoints(FAircraftPath& Path, const bool bIsAttackPath)
{
	// Dense bezier curves can put several points behind the aircraft in one frame.
	constexpr int32 MaxPointsPassedPerFrame = 64;
	for (int32 PassedCount = 0; PassedCount < MaxPointsPassedPerFrame; ++PassedCount)
	{
		const int32 MaxIndex = Path.PathPoints.Num() - 1;
		if (Path.CurrentPathIndex >= MaxIndex)
		{
			RTSFunctionLibrary::ReportError("index out of bounds in AAircraftMaster::FlyPath_AdvancePassedPoints.");
			return false;
		}
		if (not Path.GetShouldAdvancePastTargetPoint(GetActorLocation(),
		                                             M_AircraftMovementSettings.PathPointAcceptanceRadius))
		{
			return true;
		}
		++Path.CurrentPathIndex;
		if (Path.CurrentPathIndex >= MaxIndex)
		{
			// The completion may start a new path in this same struct; nothing may touch the old one afterwards.
			if (bIsAttackPath)
			{
				OnAttackMoveCompleted();
			}
			else
			{
				OnMoveCompleted();
			}
			return false;
		}
		if (bIsAttackPath)
		{
			AttackMove_IssueActionForNewTargetPoint(Path.PathPoints[Path.CurrentPathIndex + 1]);
		}
	}
	return true;
}
void AAircraftMaster::FlyPath_ContinueAfterPathEnded(const float DeltaTime)
{
	if (IsActorBeingDestroyed() || M_LandedState != EAircraftLandingState::Airborne)
	{
		return;
	}
	if (M_MovementState == EAircraftMovementState::Idle)
	{
		if (not IsIdleHover())
		{
			Tick_IdleCircling_FlightModel(DeltaTime);
		}
		return;
	}
	FAircraftPath* NewPath = nullptr;
	if (M_MovementState == EAircraftMovementState::MovingTo)
	{
		NewPath = &M_AircraftMoveData.Path;
	}
	else if (M_MovementState == EAircraftMovementState::AttackMove)
	{
		NewPath = &M_AircraftAttackData.Path;
	}
	if (NewPath == nullptr || not NewPath->PathPoints.IsValidIndex(NewPath->CurrentPathIndex + 1))
	{
		return;
	}
	// Only aims along the new path; its points are passed from the next frame on.
	FlyAlongPath(*NewPath, DeltaTime);
}
float AAircraftMaster::GetFlightLookAheadDistance(const bool bIsDiving) const
{
	const FAircraftFlightModelSettings& Settings = M_AircraftMovementSettings.FlightModelSettings;
	const float Speed = GetVelocity().Size();
	const float MaxLookAhead = FMath::Max(Settings.MaxPathLookAhead, Settings.MinPathLookAhead);
	if (bIsDiving)
	{
		// A dive is straight with one pitch corner at its bottom: a short look-ahead flies it to its planned depth
		// instead of rounding the bottom off high (the floor keeps it clear of the ground).
		return FMath::Clamp(Speed * Settings.DiveLookAheadSeconds, Settings.MinPathLookAhead, MaxLookAhead);
	}
	// Much shorter than the turn radius, pure pursuit overshoots the path and banks back.
	const float TurnRadiusLookAhead = Settings.LookAheadTurnRadiusShare * FAircraftFlightModel::GetTurnRadius(
		Speed, Settings);
	return FMath::Clamp(FMath::Max(Speed * Settings.PathLookAheadSeconds, TurnRadiusLookAhead),
	                    Settings.MinPathLookAhead, MaxLookAhead);
}
void AAircraftMaster::FlyTowardPoint(const FVector& AimPoint, const float WantedSpeed, const TOptional<float>& FloorZ,
                                     const bool bHoldAltitude, const float DeltaTime, const bool bIsArriving,
                                     const float ArrivalDeceleration)
{
	if (not EnsureAircraftMovementIsValid())
	{
		return;
	}
	const FAircraftFlightModelSettings& Settings = M_AircraftMovementSettings.FlightModelSettings;
	FAircraftFlightInput Input;
	Input.AimPoint = AimPoint;
	Input.WantedSpeed = WantedSpeed;
	Input.ReferenceSpeed = M_AircraftMovementSettings.MaxMoveSpeed;
	Input.Acceleration = M_AircraftMovementSettings.Acceleration;
	if (bIsArriving)
	{
		// The arrival's braking curve assumes this deceleration.
		Input.Deceleration = FMath::Max(ArrivalDeceleration, Settings.ArrivalDeceleration);
	}
	Input.ClimbPitch = TerrainFollow_GetClimbPitch();
	Input.FloorZ = FloorZ;
	Input.bHoldAltitude = bHoldAltitude;
	Input.DeltaTime = DeltaTime;
	M_AircraftMovement->TickFlight(Input, Settings);
}
void AAircraftMaster::PreparePathPlanning(FAircraftPath& Path)
{
	using namespace AAircraftMasterFilePrivate::AircraftPathPlanning;
	if (not GetIsFlightModelActive())
	{
		Path.PlanningTurnRadius = 0.f;
		Path.PreferredTurnSign = 0.f;
		return;
	}
	const FAircraftFlightModelSettings& Settings = M_AircraftMovementSettings.FlightModelSettings;
	FAircraftFlightModelSettings PlanningSettings = Settings;
	PlanningSettings.MaxTurnRate = Settings.MaxTurnRate * Settings.PlanningTurnRateShare;
	Path.PlanningTurnRadius = FAircraftFlightModel::GetTurnRadius(M_AircraftMovementSettings.MaxMoveSpeed,
	                                                              PlanningSettings);
	const float YawRate = EnsureAircraftMovementIsValid() ? M_AircraftMovement->GetFlightYawRate() : 0.f;
	Path.PreferredTurnSign = FMath::Abs(YawRate) >= MinYawRateForPreferredSide ? FMath::Sign(YawRate) : 0.f;
	Path.DiveRelaxLevel = 0;
	if (&Path == &M_AircraftAttackData.Path)
	{
		// Counts attack plans since the last dive; the dive itself and every new attack order reset it.
		++M_AttackPlansWithoutDive;
		Path.DiveRelaxLevel = FMath::Max(0, M_AttackPlansWithoutDive - MaxAttackPlansBeforeRelaxedDive);
	}
}
void AAircraftMaster::PostInit_SetAirborneSpawnSpeed() const
{
	if (not GetIsFlightModelActive() || not EnsureAircraftMovementIsValid())
	{
		return;
	}
	// Spawned in the air: already flying at idle speed instead of hanging still and pivoting on the spot.
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	M_AircraftMovement->Velocity = Forward * M_AircraftMovementSettings.MaxMoveSpeed
		* M_AircraftMovementSettings.IdleMovementSpeedMlt;
}
FRotator AAircraftMaster::GetFlightPlanningRotation() const
{
	const FVector FlightDirection = GetVelocity().GetSafeNormal2D();
	const float Yaw = FlightDirection.IsNearlyZero() ? GetActorRotation().Yaw : FlightDirection.Rotation().Yaw;
	return FRotator(0.f, Yaw, 0.f);
}
void AAircraftMaster::InitIdleCircleAlongFlight()
{
	using namespace AAircraftMasterFilePrivate::AircraftBankToTurnFlight;
	const float YawRate = EnsureAircraftMovementIsValid() ? M_AircraftMovement->GetFlightYawRate() : 0.f;
	const float Roll = GetActorRotation().Roll;
	float TurnSign = 1.f;
	if (FMath::Abs(YawRate) >= MinYawRateForIdleSide)
	{
		// Keep turning the way the aircraft already turns: no reversal of the bank when the circle starts.
		TurnSign = FMath::Sign(YawRate);
	}
	else if (FMath::Abs(Roll) >= MinRollForIdleSide)
	{
		TurnSign = FMath::Sign(Roll);
	}
	const FVector Forward = GetFlightPlanningRotation().Vector();
	const FVector Right(-Forward.Y, Forward.X, 0.f);
	const float Radius = FMath::Max(M_AircraftMovementSettings.IdleRadius, MinIdleRadius);
	// The circle touches the flight here, so the aircraft rolls into it without first flying out to its rim.
	M_AircraftIdleData.CenterPoint = GetActorLocation() + Right * TurnSign * Radius;
	M_AircraftIdleData.TurnSign = TurnSign;
	M_AircraftIdleData.GraceTimeRemaining = 0.f;
}
void AAircraftMaster::Tick_IdleCircling_FlightModel(const float DeltaTime)
{
	using namespace AAircraftMasterFilePrivate::AircraftBankToTurnFlight;
	const float Radius = FMath::Max(M_AircraftMovementSettings.IdleRadius, MinIdleRadius);
	const float TurnSign = M_AircraftIdleData.TurnSign >= 0.f ? 1.f : -1.f;
	const FVector Location = GetActorLocation();
	FVector2D FromCenter(Location.X - M_AircraftIdleData.CenterPoint.X, Location.Y - M_AircraftIdleData.CenterPoint.Y);
	if (FromCenter.IsNearlyZero())
	{
		FromCenter = FVector2D(1.f, 0.f);
	}
	const float AngleOnCircle = FMath::Atan2(FromCenter.Y, FromCenter.X);
	// A positive turn (to the right) runs the angle around the centre up, a left turn down.
	const float AimAngle = AngleOnCircle + TurnSign * GetFlightLookAheadDistance() / Radius;
	const FVector AimPoint(
		M_AircraftIdleData.CenterPoint.X + Radius * FMath::Cos(AimAngle),
		M_AircraftIdleData.CenterPoint.Y + Radius * FMath::Sin(AimAngle),
		M_AircraftLandedData.TargetAirborneHeight);
	const float IdleSpeed = M_AircraftMovementSettings.MaxMoveSpeed * M_AircraftMovementSettings.IdleMovementSpeedMlt;
	FlyTowardPoint(AimPoint, IdleSpeed, TOptional<float>(), true, DeltaTime);
}
