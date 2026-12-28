// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "RTS_Survival/Units/Tanks/VehicleAI/Components/VehiclePathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceTypes.h"
#include "TrackPathFollowingComponent.generated.h"


class UTrackPhysicsMovement;
class ATrackedTankMaster;
class UTrackPathFollowingComponent;
class URTSOverlapEvasionComponent;

/**
 * @brief Captures overlap tracking data for allied actors while path following.
 */
USTRUCT()
struct FOverlapActorData
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY()
	float TimeRegisteredSeconds = 0.f;
};

UENUM()
enum class EOverlapPassingSide : uint8
{
	Left,
	Right
};

/**
 * @brief Caches everything needed to avoid a moving allied vehicle without hot-path discovery work.
 */
USTRUCT()
struct FMovingAlliedOverlapData
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY()
	TWeakObjectPtr<UTrackPathFollowingComponent> PathFollowingComponent;

	UPROPERTY()
	float LastConfirmedCloseTimeSeconds = 0.f;

	UPROPERTY()
	float ClearanceDistanceSquared = 0.f;

	EOverlapPassingSide PassingSide = EOverlapPassingSide::Right;
	bool bYieldWhenSideBySide = false;
};

/** Caches a passive idle ally that should be steered around unless it becomes a direct obstruction. */
USTRUCT()
struct FIdleAlliedOverlapAvoidanceData
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY()
	float LastConfirmedCloseTimeSeconds = 0.f;

	UPROPERTY()
	float ClearanceDistanceSquared = 0.f;

	EOverlapPassingSide PassingSide = EOverlapPassingSide::Right;
};

enum class EIdleOverlapResponse : uint8
{
	DisplaceAndWait,
	SteerAround
};

enum class EOverlapAdjustmentReason : uint8
{
	None,
	FollowingSameDirection,
	AvoidingConflictingDirection,
	AvoidingIdleVehicle,
	ResolvingDeadlock
};

/** Holds the strongest control limits produced by all current allied overlap contacts. */
struct FOverlapAdjustment
{
	float DesiredSpeedCap = MAX_flt;
	float ThrottleScale = 1.f;
	float SteeringDirection = 0.f;
	bool bShouldAdjustSteering = false;
	bool bIsLimitingMovement = false;
	bool bHasSameDirectionSpeedLimit = false;
	EOverlapAdjustmentReason Reason = EOverlapAdjustmentReason::None;
	TWeakObjectPtr<AActor> PrimaryActor;
	TWeakObjectPtr<UTrackPathFollowingComponent> PrimaryPathFollowingComponent;
};

/* Enumeration defining the speed units used for speed control */
UENUM()
enum ESpeedUnits
{
	MilesPerHour,
	KilometersPerHour,
	CentimetersPerSecond
};

UENUM()
enum E_CrowdSimulationState
{
	Enabled,
	ObstacleOnly,
	Disabled,
};

UENUM()
enum class EEvasionAction
{
	MoveNormally,
	Wait,
	EvadeRight
};

/**
 * @note common navigation issues:
 * @note 0) jittering of speed; Increase throttle threshold.
 * @note 1) Vehicle goes into reverse too easily; increase should reverse angle and decrease reverse max distance.
 */
/**
 * @brief Vehicle path following component for tracked tanks with overlap-aware evasion logic.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UTrackPathFollowingComponent : public UVehiclePathFollowingComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UTrackPathFollowingComponent();

	TArray<FOverlapActorData>& GetOverlapBlockingActorsArray();


	/**
	 * @brief Scales blocked-movement detection sensitivity based on RTS unit radius.
	 * @param RTSRadius The unit's RTS radius in centimeters used to scale the detection threshold.
	 */
	void UpdateBlockDetectionDistanceFromRTSRadius(const float RTSRadius);

	float GetStuckDetectionDist() const;


#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
	/**
	 * @brief Register an overlapped actor that currently blocks this vehicle's movement.
	 * @param InActor Actor we are overlapping with (idle ally pushed aside by evasion).
	 */
	void RegisterIdleBlockingActor(AActor* InActor);

	/**
	 * @brief Caches a moving allied overlap so per-frame avoidance needs no casts or component searches.
	 * @param InActor Moving allied vehicle that currently overlaps this vehicle.
	 * @param InPathFollowingComponent The other vehicle's tracked path component used to read its live destination.
	 * @param ClearanceDistance Distance beyond which a missed end-overlap may be cleaned up safely.
	 */
	void RegisterMovingOverlappingActor(
		AActor* InActor,
		UTrackPathFollowingComponent* InPathFollowingComponent,
		float ClearanceDistance);

	/**
	 * @brief Caches an idle ally for orange steering without disturbing its formation position.
	 * @param InActor Idle allied vehicle currently touching this vehicle.
	 * @param ClearanceDistance Distance beyond which missed end-overlaps may be cleaned up safely.
	 */
	void RegisterIdleSteeringAvoidanceActor(AActor* InActor, float ClearanceDistance);

	/**
	 * @brief Reserves displacement for idle allies lying directly in the active driving corridor.
	 * @param InActor Idle allied vehicle being classified.
	 * @return Whether the ally must move away or can remain stationary while this vehicle steers around it.
	 */
	EIdleOverlapResponse GetIdleOverlapResponse(const AActor* InActor) const;

	void SetRTSOverlapEvasionComponent(URTSOverlapEvasionComponent* InOverlapEvasionComponent);

	/**
	 * @brief Returns true if any valid blocking overlaps are currently registered.
	 * @return true when at least one valid actor is still considered blocking.
	 */
	void DeregisterOverlapBlockingActor(AActor* InActor);
	bool HasBlockingOverlaps() const;

	/** @return The immediate destination currently driving steering for this vehicle. */
	FVector GetCurrentDrivingDestination() const { return VehicleCurrentDestination; }

	/** Makes this vehicle known to the vehicles around it; safe to call again after a new pawn is possessed. */
	void RegisterVehicleForAvoidance();

	bool GetIsFollowingPath() const { return GetStatus() == EPathFollowingStatus::Moving; }

	/**
	 * @brief A building, expansion or field defence started blocking vehicles on or near this path (paths ignore
	 * navmesh invalidation, see AAITankMaster::FindPathForMoveRequest); plans the move under way again around it.
	 */
	void RepathAfterNavigationChange();

	bool GetIsStuck() const { return bIsStuck; }

	/** Moves the corners of a new path so far from the walls that the hull can turn there. */
	void GivePathTurningRoom(FNavigationPath& NewPath);
	float GetPathPointAcceptanceRadius() const { return CurrentAcceptanceRadius; }
	FVector GetUnstuckDestination() const { return UnStuckDestination; }

	const FVehicleAvoidanceState& GetVehicleAvoidanceState() const { return M_VehicleAvoidance; }
#if RTS_WITH_MAP_TESTS
	/** What the driving code decided last frame, for the map tests to record. */
	float GetLastSteeringInput() const { return M_LastSteeringInput; }
	float GetLastThrottleInput() const { return M_LastThrottleInput; }
	bool GetIsTurningInDeadzone() const { return bM_IsInDeadzone; }
	bool GetIsDrivingInReverse() const { return bReversing; }
#endif

	/**
	 * @brief Between a building and a parked vehicle, keeps to the path instead of turning into the parked vehicle.
	 * Co-op sets it for its attackers; every other vehicle still drives as before.
	 */
	void SetIsKeepingClearOfStandingHulls(const bool bKeepClear) { bM_IsKeepingClearOfStandingHulls = bKeepClear; }

	/**
	 * @brief Gives the ground velocity of this vehicle; reading it from the physics body is costly and every
	 * neighbour asks for it, so it is read once per frame and handed out from then on.
	 * @return Velocity of the controlled vehicle on the ground plane this frame.
	 */
	FVector2D GetGroundVelocityThisFrame() const;

	/** @return True while the vehicle stands or crawls behind other vehicles on purpose; that is not being stuck. */
	bool GetIsWaitingForVehicles() const;

	/**
	 * @brief Lets a vehicle that cannot reach its goal see that the one in its way was sent to the same spot.
	 * @param Location Goal of the asking vehicle.
	 * @param Tolerance How far apart two goals may be to count as the same spot.
	 * @return True when this vehicle stopped driving and its last move order went to that spot.
	 */
	bool GetHasStoppedForGoalNear(const FVector& Location, float Tolerance) const;

	/** @return True when the last move order of this vehicle went to that spot, whether it still drives or not. */
	bool GetHasGoalNear(const FVector& Location, float Tolerance) const;

	/************/
	/* Reverse */

	/**
	* Set this agent to force reverse manually
	* @param Reverse - Toggle the force reverse
	*/
	UFUNCTION(BlueprintCallable, Category = "Vehicle AI|Reverse")
	void SetReverse(bool Reverse);

	/**
	 * @brief A forced reverse that starts facing its target would back away from it in a wide arc; this pivots the
	 * rear onto the target on the spot first, however far the target is. Set before the move; SetReverse(false) clears it.
	 * @param bPivotFirst Whether the next forced reverse paths start with that pivot.
	 */
	void SetPivotRearToTargetBeforeReverse(bool bPivotFirst);


	/**
	* Toggles the automatic reverse capability
	* @param Reverse - Toggle the automatic reverse
	*/
	UFUNCTION(BlueprintPure, Category = "Vehicle AI|Reverse")
	bool IsReversing();

	UFUNCTION(BlueprintCallable)
	void SetTrackPhysicsComponent(UTrackPhysicsMovement* TrackPhysicsMovement)
	{
		M_TrackPhysicsMovement = TrackPhysicsMovement;
	}

	inline float GetGoalAcceptanceRadius() const { return VehicleGoalAcceptanceRadius; }

	/**
	 * @brief Lets this vehicle measure angle and distance along the ground, and take a corner that floats over a dip.
	 * Path points and formation places can hang off the ground on hills; measured in 3D they are never reached.
	 * @param CornerHeightTolerance How far (cm) a corner may lie off the vehicle's height; 0 measures in 3D as before.
	 */
	void SetMeasuresAlongGround(const float CornerHeightTolerance) { M_CornerHeightTolerance = CornerHeightTolerance; }

	// Prevents re-enabling blocked-move detection while a harvester override is active.
	void SetEngineBlockDetectionSuppressionLock(const bool bShouldLock);


	/* Returns the agents controlled pawn */
	APawn* GetValidControlledPawn();


	/**
	 * Updates this agent's desired reverse speed.
	 * @param NewSpeed The new reverse speed in SpeedUnit.
	 * @param SpeedUnit The unit of NewSpeed; converted to cm/s internally.
	 * @note The tank sets both speeds from its TankData about 1 s after BeginPlay
	 * (ATankMaster::SetMaxSpeedOnVehicleMovementComponent); prefer ATankMaster::VariantMobilityMultipliers for a
	 * variant's permanent speeds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Vehicle AI|Speed Control")
	void SetDesiredReverseSpeed(const float NewSpeed, ESpeedUnits SpeedUnit);

	/**
    * Updates this agents desired speed
    * @param NewSpeed - Defines the new speed, given in Unreal Units (cm/s)
    * @param Unit - The units of data to use for the speed conversion which is done internally
    */
	UFUNCTION(BlueprintCallable, Category = "Vehicle AI|Speed Control")
	void SetDesiredSpeed(float NewSpeed, ESpeedUnits Unit);

	// Used by technologies to access vehicle speed.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Alter Vehicle Speed")
	inline float BP_GetDesiredSpeed() const { return DesiredSpeed; }


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Alter vehicle speed")
	void BP_SetNewVehicleSpeed(float NewSpeed, ESpeedUnits Unit);

	/**
	 * @brief Scalar mobility limits composed by the owning tank from behaviour restrictions (e.g. damaged modules);
	 * applied on top of the desired speeds so base values are never overwritten or restored.
	 * @param TravelSpeedMultiplier Scales forward and reverse desired speed; 0 removes powered travel.
	 * @param TurnRateMultiplier Scales path-following steering; 0 removes powered turning.
	 * @param AccelerationMultiplier Scales the tracked physics drive acceleration limit.
	 */
	void SetMobilityLimits(float TravelSpeedMultiplier, float TurnRateMultiplier, float AccelerationMultiplier);


	/**
	* Checks if this vehicle is stuck (on path but hasn't moved in a while according to sample data)
	* @return true if the vehicle is stuck
	*/
	UFUNCTION(BlueprintPure, Category = "Vehicle AI|Stuck Detection")
	bool IsStuck(const float DeltaTime);

	void ClearOverlapsForNewMovementCommand();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	virtual void BeginDestroy() override;

	virtual void TickComponent(
		float DeltaTime,
		ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	virtual void OnPathUpdated();


	/**
	 * @brief Updates the vehicle steering and throttle calculations using the interface.
	 *
	 * @note Throttle: Is adjusted with PID depending on the speed difference between the current and desired speed.
	 * @note The Desired speed is adjusted with the function TrackGetSlowdownSpeed.
	 * @note ********************************************************************************
	 * @note With debugging this will lead to three types of lines:
	 * @note 1) Purple/Orange: The vehicle adjusts speed as within SlowdownDistance from final destination.
	 * @note Becomes orange when on an incline then the desired speed is NOT adjusted.
	 * @note Tweaking: SlowdownDistance to a higher values will cause earlier slowdown the final destination.
	 * @note ********************************************************************************
	 * @note 2) Red: The vehicle is adjusting the desired speed because the current angle needed for future path points is too sharp.
	 * @note Tweaking: Increasing the MaxAngleDontSlow will cause the vehicle to ignore more angles.
	 * @note ############################################
	 * @note Tweaking CornerSpeedControlPercentage: This value scales the maximum speed derived from cornering constraints.
	 * Increasing this percentage leads to higher allowed speeds for cornering,
	 * making the vehicle potentially more susceptible to loss of control. Decreasing it results in safer, slower cornering speeds.
	 * @note ############################################
	 * @note Tweaking VehicleMass: In the formula to determine maximum cornering speed,
	 * increasing the vehicle mass decreases the resultant speed
	 * @note ********************************************************************************
	 * @note 3) Green: The vehicle is maintaining the desired speed.
	 * @note ********************************************************************************
	 * @note PID: Adjustst the throttle based on the speed difference.
	 * @note Tweaking: DesiredSpeedThrottleThreshold determines how sensitive the throttle is to the speed difference.
	 * Generally leave this at a high value, for Panther G it is 1800.
	 * @note ********************************************************************************
	 * @note Steering: Will always steer maximally if the angle is greater than MaxAngleDontSlow.
	 * @note if <MaxAngleDontSlow it Adjusts steering down in ratio to the Angle.
	 * @note ********************************************************************************
	 * @note Reverse: The vehicle will reverse to the destination if the angle is greater than the ShouldReverseAngle.
	 * @note Tweaking: ShouldReverseAngle determines the angle at which the vehicle will reverse.
	 * Reverse Max Distance determines the distance at which the vehicle will reverse even if the angle was within the
	 * ShouldReverseAngle.
	 * @note Use Reverse Speed Threshold to adjust how sensitive the PID is when reversing (generally left lower).
	 * @note use DesiredReverseSpeedKmph to set the desired reverse speed.
	 * @note ********************************************************************************
	 * @note Deadzones: The vehicle will kill the throttle if the angle is greater than the deadzone angle
	 * and the distance is less than the deadzone distance. In this case the vehicle will only steer.
	 * @note ********************************************************************************
	 * @param Destination The current destinnation on the path of the vehicle.
	 * @param DeltaTime The between past two frames.
	 */
	void UpdateDriving(FVector Destination, float DeltaTime);

	bool CheckOverlapIdleAllies(float DeltaTime);


	/* The speed of this vehicle in cm/s, speed is always converted into cm/s in the plugin as this is the default velocity units
	This value changes as the Starting Desired Speed changes and/or its units change */
	UPROPERTY(VisibleAnywhere, Category = "Speed Control")
	float DesiredSpeed = 1000.f;

	/* The starting desired speed of this vehicle, the units of which are defined by the Start Speed Unit */
	UPROPERTY(EditDefaultsOnly, Category = "Speed Control")
	float StartingDesiredSpeed = 1000.f;

	/* The speed units this vehicle will use when the desired speed */
	UPROPERTY(EditDefaultsOnly, Category = "Speed Control")
	TEnumAsByte<ESpeedUnits> StartSpeedUnit = ESpeedUnits::CentimetersPerSecond;


	/**
	 * @brief Whether to use throttle PID control.
	 *
	 * The PID controller saves samples of the difference between the DesiredSpeed adjusted for destination distance(!)
	 * and the current speed on the y-axis and the deltatime of the frame on the x-axis.
	 * @note Uses DesiredSpeedThrottleThreshold to normalise the difference between the current speed and the desired speed.
	 * @note ****************************************************************
	 * @note Why Delta Time Matters: Even though DeltaTime is small (around 0.016 seconds per frame),
	 * it is essential for ensuring that the PID calculations are frame-rate independent.
	 * Without incorporating DeltaTime, the vehicle’s behavior could vary significantly with different frame rates.
	 * @note ****************  (P)roportional Calculation  ****************
	 * @note P-coefficient * the most recent error: this is directly influenced by (the latest speed difference).
	 * @note ****************  (I)ntegral Calculation  ****************
	 * @note Integrating over DeltaTime means you're summing up all the past errors,
	 * each weighted by the time interval over which it occurred.
	 * This prevents the integral term from becoming disproportionately large in high frame rate scenarios where DeltaTime is smaller.
	 * @note ****************  (D)erivative Calculation  ****************
	 * Derivative is calculated as the change in error divided by the change in time (DeltaTime).
	 * This gives a rate of change of the error, which helps in predicting and damping the future behavior of the error.
	 */


	/* Sets up each coefficient for the throttle PID controller
	*  P: Proportional to the amount needed to speed up, generally fine left as 1
	*  I: Adjust this value if the throttle keeps oscillating (increase in small intervals 0.1)
	*  D: Generally not needed, but increase if I doesn't fix the oscillating
	*/
	UPROPERTY(EditDefaultsOnly, Category = "Speed Control")
	FPIDCoefficients ThrottlePIDSetup = FPIDCoefficients(1.f, 0.1f, 0.f);

	/* The PID controller used for the Throttle */
	FPIDController ThrottlePID;


	/**
	 * This value is used to compare the current speed to the Adjusted desired speed for stopping distance.
	 *
	 * @note ********************************************************************
	 * @note Lowering this Threshold:
	 * @note Makes the controller more sensitive to smaller differences in speed.
	 * @note Causes the SpeedDifference to reach its maximum/minimum values (±1) more quickly as smaller deviations from the desired speed are magnified.
	 * Which can lead to a more aggressive response from the PID controller, potentially causing overshoot or oscillation
	 * if not balanced with appropriate PID coefficients.
	 * @note ********************************************************************
	 * @note Raise this Threshold:
	 * @note Makes the controller less sensitive to speed differences.
	 * @note Smaller deviattions are normalized to a smaller range of speed difference, leaading to a smoother, potentially slower response.
	 * This can be beneficial for maintaining stability and preventing excessive throttle adjustments.
	 * @note ********************************************************************
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Speed Control|Throttle")
	float DesiredSpeedThrottleThreshold = 300.f;


	/** This is the value that the speed control scales by when using the advanced control, 1 means it goes the max speed it physically can around a corner
	*  (within the desired speed) while maintaining more precise contorl, you can make this higher than 1 if precise path following isn't necessary.
	* 
	*  Tweaking:
	* 
	*  Vehicle doesn't follow corner precisely enough: Reduce
	*  Vehicle goes around corners too slowly: Increase (until it starts to not handle very well)
	*
	*  @note: Affects vehicle max speed very much!
	*/
	UPROPERTY(EditDefaultsOnly, Category = "Speed Control|Advanced", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float CornerSpeedControlPercentage = 1.f;


	/**********/
	/* Debug */
	/********/

	/* Shows debug data on screen for this agent */
	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDebug = false;

	// Shows prints related to acceptance radias
	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDebugAcceptanceRadius = false;

	// Shows prints related to slowing down distance and braking
	UPROPERTY(EditDefaultsOnly, Category = "Debug")
	bool bDebugSlowDown = false;

	/* The maximum speed this vehicle is able to get to. Used by crowd following for collision sampling */
	UPROPERTY(EditDefaultsOnly, Category = "Crowd Following|Advanced")
	float VehicleMaxSpeed = 1000.f;


	/********************************************/
	/* BEGIN Path Following Component Overrides 
	/******************************************/

	/** follow current path segment */
	virtual void FollowPathSegment(float DeltaTime) override;

	/** check state of path following, update move segment if needed */
	virtual void UpdatePathSegment() override;

	/** sets properties relating to path following */
	virtual void SetMoveSegment(int32 SegmentStartIndex) override;

	/**
	 * @brief A new path is followed from where the vehicle stands: the engine would resume it where the old segment's
	 * navmesh polygons recur, which on open ground can be corners further on, and a tank steers straight at its target.
	 * @param ConsideredPath The path about to be followed.
	 * @return 0, or 1 when the vehicle already stands nearer the second point than the first.
	 */
	virtual int32 DetermineStartingPathPoint(const FNavigationPath* ConsideredPath) const override;

	/**
	 * @brief A corner counts as reached before the vehicle is on it (acceptance radius, passing its line); the vehicle
	 * then steers straight at the next point. Only accepted early when that line stays on the vehicle's navmesh.
	 * @param CurrentLocation The agent's location.
	 * @return Whether to move on to the next path segment.
	 */
	virtual bool HasReachedCurrentTarget(const FVector& CurrentLocation) const override;

	/** Keeps the request's goal acceptance radius, which SetMoveSegment would otherwise replace on the last segment. */
	virtual FAIRequestID RequestMove(const FAIMoveRequest& RequestData, FNavPathSharedPtr InPath) override;

	/** notify about finished movement */
	virtual void OnPathFinished(const FPathFollowingResult& Result) override;
	void UpdateVehicle(float Throttle, float CurrentSpeed, float DeltaTime, float BreakAmount, float Steering);

	/** Initalize all of the variables */
	virtual void Initialize() override;
	bool DoesControlledPawnImplementInterface();

	virtual FVector GetMoveFocus(bool bAllowStrafe) const override;

	virtual void OnPathfindingQuery(FPathFindingQuery& Query) override;


	/********************************************/
	/* END Path Following Component Overrides 
	/******************************************/

	/* The acceptance radius for an individual path point */
	UPROPERTY(EditDefaultsOnly, Category = "Path Following|Advanced")
	float VehiclePathPointAcceptanceRadius = 50.f;


	/* The acceptance radius used on final destination */
	UPROPERTY(EditDefaultsOnly, Category = "Path Following|Advanced")
	float VehicleGoalAcceptanceRadius = 50.f;

	// Goal acceptance radius of the active move request. A request may ask for more room than
	// VehicleGoalAcceptanceRadius (a tow approach ends in tow range, not on the towed gun); never for less.
	float M_RequestedGoalAcceptanceRadius = 0.f;

	/* The multiplier used against the vehicle radius to check if the vehicle has reached final destination.
	 * default 1.1*/
	UPROPERTY(EditDefaultsOnly, Category = "Path Following|Advanced")
	float DestinationVehicleRadiusMultiplier = 1.1f;


	// stoppin distance calculations.

	/* The mass of the vehicle being used, can be changed if using a different vehicle setup */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Physics")
	float VehicleMass = 1500.f;

	/* The mass of the vehicle being used, can be changed if using a different vehicle setup */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Physics")
	float VehicleDownforce = 0.3f;


	/* The world gravity, if you use a custom gravity setting you can change this here */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Physics")
	float WorldGravity = 980.f;


	/********************/
	/* Slowdown System */
	/******************/

	/** The distance at which to start the slowdown, the greater this is, the smoother the slowdown is,
	   especially at higher speeds
	*/
	UPROPERTY(EditAnywhere, Category = "Slowdown|Advanced")
	float SlowdownDistance = 2000.f;

	/* The number of samples taken to calculate the speed at which to slow down
	   they are only included if within the slowdown distance. This helps a vehicle get
	   around a corner which could be made up of multiple path points, close together. This is mainly here for performance reasons*/
	UPROPERTY(EditAnywhere, Category = "Slowdown|Advanced")
	int CornerSlowdownSamples = 8;


	/***************************/
	/* Stuck Detection System */
	/*************************/

	/** 
     * @brief Scales how long the vehicle is allowed to be at low speed before considering itself stuck.
     *        Higher values → vehicle waits longer before considering itself stuck due to low speed
     *        adjust if the vehicle has very extreme deadzones -> a lot of stationary turning. 
     */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stuck Detection")
	float StuckTimeLowSpeedScale = 1.0f;

	/* Is this vehicle currently stuck and unable to move? */
	bool bIsStuck = false;

	/** The path starts beside a wall: turn on the spot before setting off. */
	bool bM_NearStartingWall = false;

	/* Amount of samples in an array to use for stuck detection */
	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Advanced")
	int StuckDetectionSampleCount = 8;

	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Teleport")
	float TeleportDistance = 50.f;

	/* used to determine the next index of the array to populate with a stuck location */
	int NextStuckSampleIdx = 0;

	/* Sample of vectors used to decide if the agent is stuck */
	TArray<FVector> StuckLocationSamples;

	/* The last time a sample of the location was taken */
	float LastStuckSampleTime;

	/* Enables detecting when this agent hasn't moved in a while, then executing the UnStuck code */
	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection")
	bool bUseStuckDetection = true;


	/* The location when we're stuck we want to move to */
	FVector UnStuckDestination;

	/*********************/
	/* Reverse Handling */
	/*******************/

	/**
     * @brief If the total remaining path length to the final goal is greater than this distance (cm),
     *        the vehicle will first rotate in place to face the first/next path point instead of
     *        attempting to reverse because of a large initial heading error. This avoids
     *        unintentional long reverse paths.
     * @note  Set to 0 to disable (default). Uses DeadZoneAngle as the “aligned” tolerance.
     */
	UPROPERTY(EditDefaultsOnly, Category = "Reverse|Advanced", meta=(ClampMin="0.0"))
	float FaceFirstPointIfEndDistanceGreaterThan = 2000.f;

	/* If the angle to the target is greater than this, the vehicle will reverse to the target point */
	UPROPERTY(EditDefaultsOnly, Category = "Reverse|Advanced", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float ShouldReverseAngle = 140.f;

	/* If the distance is lower than this then the vehicle will reverse to the target point */
	UPROPERTY(EditDefaultsOnly, Category = "Reverse|Advanced")
	float ReverseMaxDistance = 1000.f;

	/*
	 * If the vehicle is already reversing (bReversing),
	 * it checks whether the TurnAngle is greater than a slightly reduced reverse angle (ShouldReverseAngle - ReverseThreshold).
	 * This hysteresis (using ReverseThreshold)
	 * prevents the control system from oscillating between moving forward and reversing when the vehicle is close to the threshold angle.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Reverse|Advanced", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float ReverseThreshold = 40.f;


	/* Distance to try and move when stuck and the left and right traces are blocked,
	 * we use this distance to find a point behind the vehicle to move to*/
	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Advanced")
	float UnStuckDistance = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Advanced")
	float UnStuckTraceDistance = 300.f;


	/* Distance at which the agent will be classified as stuck */
	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Advanced")
	float StuckDetectionDistance = 100.f;

	/* Distance at which to stop and recheck if stuck */
	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Advanced")
	float StuckAcceptanceRadius = 50.f;

	/* Time interval when to add to the stuck sample array */
	UPROPERTY(EditDefaultsOnly, Category = "Stuck Detection|Advanced")
	float StuckDetectionInterval = 0.5f;

	/****************/
	/* Deadonzes*/
	/**************/

	/**
	 * @brief Distance in cm for which we will start checking if path points' their angles are too sharp to reach.
	* @note For TrackedVehicles: stationary turn ; so we set the throttle to 0.
	* @note For WheeledVehicles: inject reverse move focus.
	*/
	UPROPERTY(EditDefaultsOnly, Category = "Deadzones")
	float DeadZoneDistance;


	/**
	 * Larger DeadZoneAngle:
	* Requires a Greater Angle Deviation to enter the deadzone.
	* Effect: The vehicle needs to be more precisely aligned with the destination before halting throttle input.
	* Result: Less Easy to enter the deadzone; the vehicle remains active longer.*/
	UPROPERTY(EditDefaultsOnly, Category = "Deadzones")
	float DeadZoneAngle;

	/**
	 * @brief Angle buffer required to exit a deadzone after it has been entered.
	 * @note Higher values increase hysteresis and reduce throttle jittering near the threshold.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Deadzones", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float DeadZoneExitAngleOffset = 10.f;

	/**
	 * @brief Distance multiplier required to exit a deadzone after it has been entered.
	 * @note Values above 1.0 provide distance-based hysteresis for throttle recovery.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Deadzones", meta = (ClampMin = "1.0"))
	float DeadZoneExitDistanceMultiplier = 1.2f;

	// The point to reverse to when the deadzone is entered; only for wheeled vehicles.
	UPROPERTY(EditDefaultsOnly, Category = "Deadzones")
	float DeadZoneReverseDistance = 600;

private:
	// Behaviour-composed mobility limits (1 = unrestricted); multiplied into the computed speed targets and steering.
	float M_MobilityTravelSpeedMultiplier = 1.f;
	float M_MobilityTurnRateMultiplier = 1.f;

	/**
	 * @brief If the angle to the current path point is smaller than this the tank will not slow down.
	 * @note Will slow down if the current path point == final destination and we are within slowdown distance.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "TrackPathFollowing")
	float MaxAngleDontSlow;

	// Used to slowdown to final destination. Set to 1/5 of desired speed.
	float M_MinimalSlowdownSpeed;

	// Speed fed into PID throttle controller to adjust the throttle in cm/s.
	// Do not set this too high as we do not adjust the reverse speed for corners.
	UPROPERTY(VisibleDefaultsOnly, Category = "TrackPathFollowing")
	float DesiredReverseSpeed = 277.778f;

	// Do not set this too high as we do not adjust the reverse speed for corners.
	// Only used to set the DesiredReverseSpeed.
	UPROPERTY(EditDefaultsOnly, Category = "Speed Control")
	float DesiredReverseSpeedKmph = 10.f;


	// Actors we are temporarily waiting for because of footprint evasion on idle allies.
	UPROPERTY()
	TArray<FOverlapActorData> M_IdleAlliedBlockingActors;

	// Moving allies use reciprocal steering/speed adjustment and must survive path replacements until physically clear.
	UPROPERTY()
	TArray<FMovingAlliedOverlapData> M_MovingAlliedOverlapActors;

	// Idle allies normally remain in formation and are handled by orange steering rather than displacement.
	UPROPERTY()
	TArray<FIdleAlliedOverlapAvoidanceData> M_IdleAlliedAvoidanceActors;

	UPROPERTY()
	TWeakObjectPtr<URTSOverlapEvasionComponent> M_RTSOverlapEvasionComponent;

	// Published yellow-follow dependency; other vehicles traverse these links to find cycles without allocations.
	UPROPERTY()
	TWeakObjectPtr<UTrackPathFollowingComponent> M_MovingOverlapYieldDependency;

	static int32 M_TicksCountCheckOverlappers;
	static float M_TimeTillDiscardOverlap;

	void DebugWaitingForIdleOverlappingActors(float DeltaTime) const;

	/**
	 * @brief Makes overlap control decisions visible without adding work to non-debug builds.
	 * @param Adjustment Aggregated reason and limiting contact for this frame.
	 * @param FinalThrottle Throttle after overlap limiting has been applied.
	 * @param FinalSteering Steering after overlap avoidance has been blended.
	 * @param DeltaTime Lifetime for the in-world debug message.
	 */
	void DebugOverlapAdjustment(
		const FOverlapAdjustment& Adjustment,
		float FinalThrottle,
		float FinalSteering,
		float DeltaTime) const;

	// Last steering command applied to the vehicle; reused while paused for overlaps.
	float M_LastSteeringInput = 0.f;
	float M_LastThrottleInput = 0.f;

	/**
	 * In general, leave this (a lot) lower than the threshold used for forward speed as the reverse speed is way lower.
	 * @note ********************************************************************
	 * @note Lowering this Threshold:
	 * @note Makes the controller more sensitive to smaller differences in speed.
	 * @note ********************************************************************
	 * @note Raise this Threshold:
	 * @note Makes the controller less sensitive to speed differences.
	 * @note ********************************************************************
	 */
	UPROPERTY(EditDefaultsOnly, Category = "TrackPathFollowing")
	float ReverseSpeedPIDThreshold = 100.f;

	void DrawNavLinks(const FColor Color);
	float CalculateDestinationAngle(const FVector& Destination);
	float CalculateDestinationDistance(const FVector& Destination);
	float GetPathLengthRemaining();
	FVector GetUnstuckLocation(const FVector& MoveFocus);
	bool VisibilityTrace(const FVector& Start, const FVector& End) const;
	FVector TeleportOrCalculateUnstuckDestination(const FVector& MoveFocus);

	/** @return Whether the vehicle can drive to the unstuck spot on its own navmesh; buildings are not solid to it. */
	bool GetIsUnstuckLocationOnNavMesh(const FVector& UnstuckLocation) const;
	FVector FindTeleportLocation();
	void ResetStuck();


	/**
	 * @brief Calculates the speed that is desired depending on the distance to the final desination,
	 * The angle to the next points and distances to next path points.
	 * @param DistanceToNextPoint Distance to next path point.
	 * @param Destination The current path point to aim for.
	 * @return The desired speed based on the current situation.
	 */
	float TrackGetSlowdownSpeed(
		const float DistanceToNextPoint,
		const FVector& Destination);

	/**
	 * @brief Calculates the maximum allowable speed for a vehicle on a track based on path curvature and stopping distances.
	 *
	 * This function evaluates the vehicle's path points to determine the maximum safe cornering speed by calculating
	 * the cumulative curve radius of the path and the associated angle changes between path segments. It uses
	 * the calculated stopping distance for safety and performance considerations in speed adjustment.
	 *
	 * @return float The calculated maximum speed that the vehicle can safely travel at, considering the current path's curvature.
	 *
	 * @note The following variables can be adjusted to alter the behavior of this function:
	 * @note `DesiredSpeed`: Affects the initial assumption of maximum cornering speed.
	 * @note `CornerSlowdownSamples`: Influences the number of path samples considered for curve radius calculation.
	 * @note `StoppingDistance`: Determines how early the vehicle should begin to slow down for curves.
	 * @note This function uses `CalculateTrackStoppingDistance()` to determine dynamic stopping distances based on current velocity.
	*/
	float CalculateTrackMaximumSpeedWithSamples();
	float GetMaximumCorneringSpeed(float CurveRadius);

	FORCEINLINE float CalculateTrackStoppingDistance(float Velocity);

	bool IsPathClear(FVector Start, FVector End);

	float M_TimeWantDesiredSpeed;

	float M_CurrentSpeed;

	UPROPERTY(EditDefaultsOnly, Category = "TrackPathFollowing")
	float M_ThrottleIncreaseForDesiredSpeed = 0.2;

	UPROPERTY(editDefaultsOnly, Category = "TrackPathFollowing")
	float M_ReverseThrottleIncreaseForDesiredSpeed = 0.2;

	/**
	 * Checks whether the vehicle should reverse, allows for manual revers if bWantsReverse is set to true.
	 * @param TurnAngle In []
	 * @param TargetDistance 
	 * @return 
	 */
	bool ShouldTrackVehicleReverse(const float TurnAngle, const float TargetDistance);
	void RegisterWithRTSNavigator();
	bool UpdateStuckSamples();
	float CalculateAverageAngleWithSamples(float& OutDistance);
	float CalculateLargestAngleWithSamples(float& OutDistance);

	void ResetOverlapBlockingActors();
	void RemoveExpiredOverlaps(
		const float CurrentTimeSeconds,
		TArray<FOverlapActorData>& TargetArray);
	void RemoveStaleMovingOverlaps(float CurrentTimeSeconds);
	void RemoveStaleIdleAvoidanceOverlaps(float CurrentTimeSeconds);
	void RemoveInvalidOverlaps(TArray<FOverlapActorData>& TargetArray) const;
	void AddOverlapActorData(
		TArray<FOverlapActorData>& TargetArray,
		AActor* InActor);
	bool ContainsOverlapActor(
		const TArray<FOverlapActorData>& TargetArray,
		const AActor* InActor) const;
	void RemoveOverlapActorFromArray(
		TArray<FOverlapActorData>& TargetArray,
		AActor* InActor);
	void RemoveMovingOverlapActor(AActor* InActor);
	void RemoveIdleSteeringAvoidanceActor(AActor* InActor);
	EOverlapPassingSide CalculateOverlapPassingSide(const AActor* InActor) const;
	bool GetIsValidRTSOverlapEvasionComponent() const;
	void TryEscalateIdleAvoidanceContacts();

	/**
	 * @brief Aggregates moving-contact controls while keeping normal path steering authoritative.
	 * @param Destination Immediate destination used by this vehicle's path steering.
	 * @return Strongest speed and steering limits required by current moving contacts.
	 */
	FOverlapAdjustment CalculateOverlapAdjustment(const FVector& Destination);

	/**
	 * @brief Applies the nearest orange steering contact while preserving stronger yellow speed limits.
	 * @param RelativeLocation Other vehicle location relative to this vehicle.
	 * @param PassingSide Latched side used to prevent left/right oscillation.
	 * @param OtherActor Vehicle being avoided.
	 * @param OtherPathFollowingComponent Cached path component, or null for a stationary idle vehicle.
	 * @param Reason Orange response type used by debug output.
	 * @param ClosestDistanceSquared Current nearest orange contact, updated when this one is nearer.
	 * @param Adjustment Aggregated overlap response updated by this contact.
	 */
	void ApplySteeringAvoidanceContact(
		const FVector& RelativeLocation,
		EOverlapPassingSide PassingSide,
		AActor* OtherActor,
		UTrackPathFollowingComponent* OtherPathFollowingComponent,
		EOverlapAdjustmentReason Reason,
		float& ClosestDistanceSquared,
		FOverlapAdjustment& Adjustment) const;

	/**
	 * @brief Deterministically releases one vehicle when yellow-follow dependencies form a cycle.
	 * @param Adjustment Current strongest overlap response, replaced with a deadlock release for the cycle winner.
	 */
	void ResolveMovingOverlapDeadlock(FOverlapAdjustment& Adjustment);
	void ResetMovingOverlapYieldDependency();

	/**
	 * @brief Uses a live path target with velocity/facing fallbacks to compare physical travel intent.
	 * @param VehicleActor Vehicle whose intended travel direction is needed.
	 * @param VehiclePathFollowingComponent Cached path component that owns the live driving destination.
	 * @return Normalized two-dimensional travel direction.
	 */
	FVector GetMovingOverlapTravelDirection(
		const AActor* VehicleActor,
		const UTrackPathFollowingComponent* VehiclePathFollowingComponent) const;
	float GetCurrentWorldTimeSeconds() const;
	void DebugRemovedOverlapActor(
		const FString& Reason,
		const FOverlapActorData& OverlapData) const;
	void ResetOverlapBlockingActorsForCommand();
	/**
	 * @brief Applies entry/exit hysteresis to decide if the vehicle should stay in the deadzone.
	 * @param TargetAngle The absolute angle to the current target.
	 * @param TargetDistance The distance to the current target.
	 * @param bIsReversing Whether the vehicle currently wants to reverse.
	 * @return True if throttle should be blocked by the deadzone this frame.
	 */
	/** @return Whether a pivot at the goal has to go on: driving off now would carry the hull past the goal. */
	bool GetShouldKeepTurningAtGoal(float TargetAngle, float TargetDistance) const;
	/** Counts the pivots next to the goal; after several the vehicle is as close as it gets and the move ends there. */
	void CountPivotAtGoal(float TargetDistance);
	/** @return Steering that lets the hull stop turning on its target direction instead of behind it. */
	float GetEasedSteering(float Steering, float SignedTargetAngle);
	bool UpdateDeadzoneHysteresis(
		const float TargetAngle,
		const float TargetDistance,
		const bool bIsReversing);
	void UpdateReverseDeadzoneStateForNewPath();

	// The physics calculation component that moves the owning pawn by applying velocity.
	UPROPERTY()
	UTrackPhysicsMovement* M_TrackPhysicsMovement;

	// Counter for extra stuck checking.
	float M_TimeAtLowSpeed = 0.f;


	bool bSnapToSpline;

	/* Flag that should be set if you want to force reverse */
	bool bWantsReverse;


	// Used by FindTeleportLocation to get a direction to teleport in. 
	FVector VehicleCurrentDestination = FVector::ZeroVector;
	bool bM_HasCurrentDrivingDestination = false;

	/* The average angle ahead within the sample range */
	float AverageAheadAngle = 0.f;


	/* Flag set to true if reversing, used with the threshold */
	bool bReversing = false;

	// Tracks whether the deadzone hysteresis currently blocks throttle input.
	bool bM_IsInDeadzone = false;
	int32 M_PivotsAtGoal = 0;
	// Where the hull pointed last frame, to know how fast it is turning.
	float M_LastDrivingYaw = 0.f;
	float M_LastDrivingYawSeconds = -1.f;

	// Tracks whether the deadzone hysteresis is for reversing.
	bool bM_IsInReverseDeadzone = false;

	// Tracks if a reverse command starts inside the deadzone, requiring rear alignment before reversing.
	bool bM_ReverseToPositionInDeadzone = false;

	// Arms the rear alignment above for every new forced-reverse path, not only those that start inside the deadzone.
	bool bM_PivotRearToTargetBeforeReverse = false;

	/* Helper to return the agents current location in the world */
	FVector GetAgentLocation() const;

	// 0 for vehicles that measure in 3D; see SetMeasuresAlongGround.
	float M_CornerHeightTolerance = 0.f;

	/** @return From the vehicle to the location; for a vehicle that measures along the ground, moved straight up or down onto its own plane. */
	FVector GetOffsetToLocation(const FVector& Location) const;
	/** @return True on a corner the engine refuses only because it floats above or below the vehicle. */
	bool GetIsOnFloatingCorner() const;
	float GetDistanceToPathEnd() const;

	/* returns the angle delta between the two vectors, used for figuring out the turn angles */
	float GetVectorAngle(FVector A, FVector B);


	/* Cached pointer for the controlled pawn */
	UPROPERTY()
	APawn* ControlledPawn;

	/* The throttle value thats been calculated by the calculate throttle */
	float CalculatedThrottleValue;


	/* Update Driving Cached Values*/

	float AbsoluteTargetAngle;
	float DestinationDistance;
	float AdjustedDesiredSpeed;

	bool bImplementsInterface;


	/* The last sample index used by the slowdown system, used for debugging */
	int SlowdownSampleIndex = 0;

	/* The largest angle ahead of the vehicle that has been calculated within the slowdown range */
	float SlowdownAngle = 0.f;

	/* The final points distance away */
	float FinalDestinationDistance = 0.f;

	bool bIsLastPathPoint = false;

	// Tracks whether we currently have UE's blocked-move detection disabled due to an intentional wait.
	bool bM_IsEngineBlockDetectionSuppressed = false;

	// Blocks other systems from re-enabling UE blocked-move detection during a harvester override.
	bool bM_IsEngineBlockDetectionSuppressionLocked = false;

	// Toggles UE's internal blocked-move detection (idempotent; safe to call every frame).
	void SetEngineBlockDetectionSuppressed(const bool bShouldBeSuppressed);

	// Prevents deliberate overlap responses from being mistaken for a blocked path.
	void UpdateEngineBlockDetectionForOverlapResponse(bool bShouldSuppressForOverlap);

	// Steering around, waiting behind and squeezing past the vehicles near this one; hulls block each other.
	FVehicleAvoidanceState M_VehicleAvoidance;

	bool bM_IsKeepingClearOfStandingHulls = false;

	// The velocity handed out by GetGroundVelocityThisFrame and the frame it was read in.
	mutable FVector2D M_GroundVelocityThisFrame = FVector2D::ZeroVector;
	mutable uint64 M_GroundVelocityFrame = MAX_uint64;

	/**
	 * @brief Weighs the nearby vehicles into a steering target and a speed limit before the hulls touch.
	 * @param Destination Path point the vehicle is driving to.
	 * @param DeltaTime Frame time, for the waiting and flocking timers.
	 * @return Where to steer and how fast the vehicle may go this frame.
	 */
	FVehicleAvoidanceOutput UpdateVehicleAvoidance(const FVector& Destination, float DeltaTime);
	bool BuildVehicleAvoidanceFrame(const FVector& Destination, FVehicleAvoidanceFrame& OutFrame);
	void RefreshVehicleAvoidanceNeighbours(float DeltaTime);
	void WeighVehicleAvoidanceNeighbours(FVehicleAvoidanceFrame& Frame);

	// Takes the allies this vehicle drives through or pushes aside, and harvesters of its side, out of Neighbours.
	void SortOutPassableAllies();

	// A vehicle that pushes allies aside sends the idle ones on its remaining path or goal out of its way.
	void TryPushAlliesAside(const FVehicleAvoidanceFrame& Frame, float DeltaTime);

	/**
	 * @brief Finds where an ally has to go to stand clear of the remaining path and of the goal.
	 * @param AllyCenter Middle of the ally's hull.
	 * @param AllyRadius Radius of the circle through its hull corners.
	 * @param Route This vehicle's location followed by the path points still ahead.
	 * @param GoalClearRadius Radius around the end of the route that has to be free as well.
	 * @param OutTarget Receives the spot to send the ally to.
	 * @return False when the ally is not in the way, or no spot clear of path and goal was found.
	 */
	bool FindAllyPushTarget(
		const FVector2D& AllyCenter,
		float AllyRadius,
		const TArray<FVector2D>& Route,
		float GoalClearRadius,
		FVector2D& OutTarget) const;
	bool GetIsClearOfPushRoute(
		const FVector2D& Center,
		float Radius,
		const TArray<FVector2D>& Route,
		float GoalClearRadius) const;
	void BuildRemainingPushRoute(const FVehicleAvoidanceFrame& Frame, TArray<FVector2D>& OutRoute) const;
	bool TryPushAllyAside(const FRTSVehicleAvoidanceAgent& Ally, const TArray<FVector2D>& Route, float GoalClearRadius);
	// An idle allied vehicle that is free to drive off; deployed buildings and dug-in tanks are not.
	static bool GetIsAllyPushable(APawn* Ally);
	bool TrySendAllyToPushTarget(APawn* Ally, const FVector2D& Target) const;

	// Keeps track of how long other vehicles hold this one back without it getting anywhere.
	bool UpdateTimeHeldBackByVehicles(const FVehicleAvoidanceFrame& Frame, float DeltaTime);

	/**
	 * @brief Turns what the neighbours add up to into the steering target and limits for the driving code.
	 * @param Destination Path point the vehicle is driving to.
	 * @param Frame What the neighbours add up to this frame.
	 * @param bIsHeldBack Whether a vehicle ahead limits the speed.
	 * @return Where to steer, how fast to go and how hard to push or hold.
	 */
	FVehicleAvoidanceOutput BuildVehicleAvoidanceOutput(
		const FVector& Destination,
		const FVehicleAvoidanceFrame& Frame,
		bool bIsHeldBack);

	/**
	 * @brief Limits the speed to what the gap to a vehicle in the driving corridor allows.
	 * @param Neighbour The other vehicle.
	 * @param Relative Its location relative to this vehicle.
	 * @param OtherForward Its ground facing.
	 * @param OtherVelocity Its ground velocity, read once for all checks of this frame.
	 * @param Frame Receives the lower speed cap and the vehicle that is being waited for.
	 */
	void ApplyNeighbourToSpeedCap(
		const FRTSVehicleAvoidanceAgent& Neighbour,
		const FVector2D& Relative,
		const FVector2D& OtherForward,
		const FVector2D& OtherVelocity,
		FVehicleAvoidanceFrame& Frame) const;

	/**
	 * @brief Adds the sideways pull needed to pass a vehicle ahead and to keep hulls apart.
	 * @param Neighbour The other vehicle.
	 * @param Relative Its location relative to this vehicle.
	 * @param OtherForward Its ground facing.
	 * @param OtherVelocity Its ground velocity, read once for all checks of this frame.
	 * @param Frame Receives the sideways pull.
	 */
	void ApplyNeighbourToSteering(
		const FRTSVehicleAvoidanceAgent& Neighbour,
		const FVector2D& Relative,
		const FVector2D& OtherForward,
		const FVector2D& OtherVelocity,
		FVehicleAvoidanceFrame& Frame);
	float ChoosePassingSide(const APawn* Other, float Lateral, float Clearance, float Gap, FVehicleAvoidanceFrame& Frame);
	bool GetIsNeighbourLeadingTheSameWay(
		const FRTSVehicleAvoidanceAgent& Neighbour,
		const FVector2D& OtherVelocity,
		const FVehicleAvoidanceFrame& Frame) const;
	void UpdateVehicleAvoidanceMode(const FVehicleAvoidanceFrame& Frame, float DeltaTime);
	void TryStartFlocking(const FVehicleAvoidanceFrame& Frame);
	void UpdateGoalBlockedByVehicles(FVehicleAvoidanceFrame& Frame, bool bIsStandingStill, float DeltaTime);

	/**
	 * @brief Decides whether the goal is kept out of reach by vehicles in a way that waiting will not solve.
	 * @param Frame Receives why the move would end here.
	 * @param bIsStandingStill Whether the vehicle stands behind another one.
	 * @return How long that has to last before the vehicle settles where it is; negative to keep trying.
	 */
	float GetSecondsBeforeSettling(FVehicleAvoidanceFrame& Frame, bool bIsStandingStill) const;
	void TryMakeIdleBlockerMoveAside(const FVehicleAvoidanceFrame& Frame, float DeltaTime);
	void TryRequestRepathAroundParkedBlocker(const FVehicleAvoidanceFrame& Frame, float DeltaTime);
	void RepathAroundParkedVehicles();
	void UpdateBackOff(const FVehicleAvoidanceFrame& Frame, float DeltaTime, FVehicleAvoidanceOutput& Output);
	float GetFreeDistanceBehind(const FVehicleAvoidanceFrame& Frame) const;

	/**
	 * @brief Avoidance steers off the path to pass vehicles; next to a building that would drive the hull into it.
	 * Keeps the push on this vehicle's own navmesh, passing on the other side or not at all when that side is closed.
	 * @param Push Wanted sideways push, positive to the right of the travel direction.
	 * @param Frame This frame's travel direction.
	 * @param PawnLocation Where the vehicle is.
	 * @return The push to use.
	 */
	/** @return The sideways pull, let go gradually after another vehicle has been passed. */
	float GetPushWithGradualReturn(float WantedPush);
	float KeepPushOnNavMesh(float Push, const FVehicleAvoidanceFrame& Frame, const FVector& PawnLocation);

	/** @return Whether a standing vehicle takes up the side that push would steer to. */
	bool GetIsSideTakenByStandingHull(float SidePush, const FVehicleAvoidanceFrame& Frame) const;

	/** @return How far the vehicle's own navmesh reaches from its location along Direction, up to MaxDistance. */
	float GetNavigableDistance(const FVector& PawnLocation, const FVector2D& Direction, float MaxDistance) const;

	/**
	 * @return The location moved onto the vehicle's own navmesh, or unchanged when none is near. A hull pressed a few
	 * cm past the navmesh edge would otherwise see every navmesh ray blocked where it starts.
	 */
	FVector ProjectOntoOwnNavMesh(const FVector& Location) const;

	/**
	 * @return Whether leaning on the blocker would shove it off the navmesh, into a building: buildings are not solid
	 * to hulls, so a wedged vehicle pushed long enough ends up inside one. Then the vehicle stops pushing and backs off.
	 */
	bool GetWouldPushBlockerOffNavMesh(const FVehicleAvoidanceFrame& Frame) const;

	/** Notes whether the hull's centre left its own navmesh, and where the nearest navmesh is. */
	void UpdateOffOwnNavMesh();

	/**
	 * @brief A centre off the navmesh lies in a building's padding; driving on at speed or pivoting there sweeps the
	 * hull into the building. Steers slowly back onto the navmesh, a little ahead along the way the vehicle goes.
	 * @param Frame This frame's driving directions.
	 * @param Output Receives the steering point and speed cap.
	 */
	void SteerBackOntoNavMesh(const FVehicleAvoidanceFrame& Frame, FVehicleAvoidanceOutput& Output) const;

	/**
	 * @brief The vehicle steers straight at its next path point; once pushed or knocked off its path that line can
	 * run through a building. A line that leaves the vehicle's own navmesh gets a new path from where it stands.
	 * @param Destination The point the vehicle steers at this frame.
	 * @param DeltaTime Frame time; checks and repaths are throttled.
	 */
	void TryRepathWhenLineToTargetLeavesNavMesh(const FVector& Destination, float DeltaTime);

	/**
	 * @brief Buildings are not solid to a driving hull; the navmesh edge is what keeps it out. Caps the speed by how far
	 * the vehicle can drive along its heading on its navmesh, so a hull that overshoots a corner turns before the edge.
	 * @param Destination The point the vehicle steers at; an edge beyond it is not in the way.
	 * @param Frame This frame's driving directions.
	 * @param Output Receives the lower speed cap.
	 */
	void CapSpeedByNavMeshAhead(const FVector& Destination, const FVehicleAvoidanceFrame& Frame,
	                            FVehicleAvoidanceOutput& Output) const;
	bool GetIsTeleportLocationFreeOfVehicles(const FVector& TeleportLocation) const;
	void DebugVehicleAvoidance(const FVehicleAvoidanceFrame& Frame, float DeltaTime) const;
};
