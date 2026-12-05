// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionCinematicTakeOverSession.h"
#include "RTS_Survival/Units/Aircraft/AircraftRunway/AircraftRunwayTakeOff.h"

#include "EnemyRunwayTakeOffCinematic.generated.h"

class AAircraftMaster;
class ACameraActor;
class ALevelSequenceActor;
class ULevelSequence;
class UMissionBase;

/**
 * Short skippable shot of an airstrip's very first take-off (Berlin: the first Il-2 rolling and lifting off in front of
 * the Reichstag). The camera stands beside the runway on the side away from BackdropLocation, so the aircraft passes
 * between the camera and the backdrop; it follows the aircraft with the backdrop kept in the picture.
 * Off by default; everything is derived from the runway points, so no map actor needs a camera point.
 */
USTRUCT(BlueprintType)
struct FEnemyRunwayTakeOffCinematicSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Take-Off Cinematic")
	bool bEnabled = false;

	// Level sequence the takeover plays; only its clock is used (its length is set to ShotSeconds), so it may be empty.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Take-Off Cinematic",
		meta = (EditCondition = "bEnabled"))
	TSoftObjectPtr<ULevelSequence> Sequence;

	// Hold Space to skip (prompt bottom centre).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Take-Off Cinematic",
		meta = (EditCondition = "bEnabled"))
	bool bAllowSkipping = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Take-Off Cinematic",
		meta = (EditCondition = "bEnabled", ClampMin = "2.0"))
	float ShotSeconds = 9.f;

	// The shot opens when the first aircraft has this much runway (cm) left before its lift-off point.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Take-Off Cinematic",
		meta = (EditCondition = "bEnabled", ClampMin = "0.0"))
	float OpenDistanceBeforeLiftOff = 6000.f;

	// World point the shot keeps behind the aircraft (Berlin: the Reichstag ruin, at the height to aim at).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (EditCondition = "bEnabled"))
	FVector BackdropLocation = FVector::ZeroVector;

	// How far the look-at point is pulled from the aircraft towards the backdrop (0 = straight at the aircraft).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera",
		meta = (EditCondition = "bEnabled", ClampMin = "0.0", ClampMax = "0.9"))
	float BackdropLookWeight = 0.3f;

	// Camera start: this far from the runway's centre line (on the side away from the backdrop), this far back from the
	// lift-off point towards the roll start, and this high above the lift-off point.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (EditCondition = "bEnabled"))
	float CameraSideDistance = 5000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (EditCondition = "bEnabled"))
	float CameraBackDistance = 3000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (EditCondition = "bEnabled"))
	float CameraHeight = 1500.f;

	// The camera drifts this far along the runway (direction of travel) over the shot.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (EditCondition = "bEnabled"))
	float CameraDriftDistance = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera",
		meta = (EditCondition = "bEnabled", ClampMin = "10.0", ClampMax = "120.0"))
	float FieldOfView = 60.f;

	// Fog of war is lifted this far around the lift-off point and the backdrop for the shot.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera",
		meta = (EditCondition = "bEnabled", ClampMin = "0.0"))
	float RevealRadius = 9000.f;
};

/**
 * @brief Camera maths of the take-off shot, without a world, so tests can fly a simulated take-off through it.
 * FEnemyRunwayTakeOffCinematicSettings has the meaning of every distance.
 */
struct RTS_SURVIVAL_API FEnemyRunwayTakeOffShot
{
	/** @return Unit 2D direction of the roll (roll start to lift-off); forward X when the roll has no length. */
	static FVector GetRunwayDirection(const FAircraftRunwayTakeOffRoute& Route);

	/**
	 * @brief Where the camera stands at a point of the shot: beside the runway away from the backdrop, drifting along it.
	 * @param Route The take-off route (world).
	 * @param Settings Camera distances and the backdrop.
	 * @param ShotAlpha 0 at the start of the shot, 1 at its end.
	 * @return The camera location.
	 */
	static FVector GetCameraLocation(const FAircraftRunwayTakeOffRoute& Route,
	                                 const FEnemyRunwayTakeOffCinematicSettings& Settings, const float ShotAlpha);

	/** @return The point the camera aims at: the aircraft pulled towards the backdrop by BackdropLookWeight. */
	static FVector GetLookAt(const FVector& AircraftLocation, const FEnemyRunwayTakeOffCinematicSettings& Settings);

	/** @return Runway (cm, along the roll) left between the aircraft and the lift-off point; negative once past it. */
	static float GetRunwayLeftBeforeLiftOff(const FAircraftRunwayTakeOffRoute& Route, const FVector& AircraftLocation);

	/** @return True once the aircraft is within OpenDistanceBeforeLiftOff of lift-off (and also once past it). */
	static bool GetShouldOpenShot(const FAircraftRunwayTakeOffRoute& Route,
	                              const FEnemyRunwayTakeOffCinematicSettings& Settings,
	                              const FVector& AircraftLocation);

	/**
	 * @brief Horizontal angle between the camera's view and a point, for framing checks.
	 * @param CameraLocation Camera.
	 * @param LookAt Where the camera aims.
	 * @param Point The point to check.
	 * @return Absolute yaw difference in degrees (in frame while below half the field of view).
	 */
	static float GetYawOffViewDegrees(const FVector& CameraLocation, const FVector& LookAt, const FVector& Point);
};

/** How the take-off shot of an airstrip ended. */
UENUM(BlueprintType)
enum class EEnemyRunwayTakeOffCinematicState : uint8
{
	// Following the aircraft's roll until it is close enough to lift-off.
	Waiting,
	Playing,
	Finished,
	Skipped,
	// Another cinematic, a takeover or a menu held the screen, the aircraft died, or the setup was incomplete.
	Dropped
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemyRunwayTakeOffCinematicOver, EEnemyRunwayTakeOffCinematicState /*State*/);

/**
 * @brief Plays the take-off shot for one aircraft: created by AEnemyRunwaySortieBase for its very first take-off when
 * its sortie data enables FirstTakeOffCinematic. It runs as a mission cinematic takeover hosted by an active mission
 * (hold Space to skip); when the screen is busy at the moment the shot should open, the shot is dropped, never waited for.
 */
UCLASS()
class RTS_SURVIVAL_API UEnemyRunwayTakeOffCinematic : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * @brief Starts following the aircraft's roll; the shot opens near lift-off (OpenDistanceBeforeLiftOff).
	 * @param Aircraft The aircraft that just started its runway take-off.
	 * @param Route Its take-off route.
	 * @param Settings The airstrip's shot settings (copied).
	 * @return False when the shot cannot happen at all (disabled, no aircraft, no world); OnOver is not fired then.
	 */
	bool Begin(AAircraftMaster* Aircraft, const FAircraftRunwayTakeOffRoute& Route,
	           const FEnemyRunwayTakeOffCinematicSettings& Settings);

	// Ends the shot now (airstrip removed, end of play): view and HUD back, no OnOver.
	void Cancel();

	EEnemyRunwayTakeOffCinematicState GetState() const { return M_State; }
	bool GetIsOver() const { return M_State != EEnemyRunwayTakeOffCinematicState::Waiting
		&& M_State != EEnemyRunwayTakeOffCinematicState::Playing; }

	// Fired once when the shot finished, was skipped or was dropped.
	FOnEnemyRunwayTakeOffCinematicOver OnOver;

	// The takeover session while the shot plays (tests can skip it as the player would).
	UMissionCinematicTakeOverSession* GetSession() const { return M_Session; }

	ACameraActor* GetCamera() const { return M_Camera; }

private:
	EEnemyRunwayTakeOffCinematicState M_State = EEnemyRunwayTakeOffCinematicState::Waiting;

	FEnemyRunwayTakeOffCinematicSettings M_Settings;
	FAircraftRunwayTakeOffRoute M_Route;
	float M_ShotStartWorldSeconds = 0.f;
	// Height added to the camera when something blocked its view of the lift-off point.
	float M_CameraLift = 0.f;

	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> M_Aircraft;

	// The active mission that hosts the takeover (the session needs one); it is not ours.
	UPROPERTY()
	TWeakObjectPtr<UMissionBase> M_HostMission;

	UPROPERTY()
	TObjectPtr<UMissionCinematicTakeOverSession> M_Session = nullptr;

	UPROPERTY()
	TObjectPtr<ACameraActor> M_Camera = nullptr;

	UPROPERTY()
	TObjectPtr<ALevelSequenceActor> M_SequenceActor = nullptr;

	FTimerHandle M_WaitTimer;
	FTimerHandle M_CameraTimer;

	void PollWaiting();
	/** @return True when no other cinematic, camera tour, takeover or menu holds the screen. */
	bool GetIsScreenFree() const;
	/** @return An active mission without a camera tour to host the takeover, or null. */
	UMissionBase* FindHostMission() const;
	bool OpenShot();
	bool SpawnCamera(UWorld& World);
	void TickCamera();
	UFUNCTION()
	void OnSessionCompleted(EMissionCinematicTakeOverResult Result);
	// Camera, sequence and view back to the player; bCancelSession ends a running takeover first.
	void ClearShot(const bool bCancelSession);
	void Finish(const EEnemyRunwayTakeOffCinematicState EndState);
};
