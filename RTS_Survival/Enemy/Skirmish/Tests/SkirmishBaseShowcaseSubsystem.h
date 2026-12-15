#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishBaseShowcaseSubsystem.generated.h"

class ABuildingExpansion;
class ACameraActor;
class ASkirmishEnemyController;
class FJsonValue;
struct FSkirmishWallPieceState;
struct FSkirmishWallRingState;

/** One picture of a showcase checkpoint: where the camera stands and what it is called on disk. */
struct FSkirmishShowcaseShot
{
	FString FileName;
	FString View;
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	float FieldOfView = 60.f;
	int32 Player = 0;
};

/** -SkirmishShowcaseWallPush=<game seconds>:<side>:<straights>: moves one wall side out once, as a grown base would. */
struct FSkirmishShowcaseWallPush
{
	float GameSeconds = 0.f;
	// front, left, back, right or a side number, resolved per AI ring.
	FString Side;
	int32 Steps = 0;
	bool bPending = false;
};

/**
 * @brief Pictures of how the skirmish AI builds its base on a real map, launched with -SkirmishBaseShowcase on a
 * skirmish map (-SkirmishShowcaseMap=<short name>, default the map opened). A map with a lobby definition is played the
 * way the lobby plays it (stored setup, map reloaded, one Soviet AI of -SkirmishShowcasePersonality=, default
 * Balanced); a map without one runs with the AI controllers placed in it. The game runs at -SkirmishShowcaseSpeed=
 * (default 5x); the human HQ is made invulnerable so the match does not end, and nobody plays the human.
 * At each checkpoint (-SkirmishShowcaseTimes=<game seconds, comma separated>) the game slows down and the camera takes,
 * per AI player, a top-down picture of its base and four side pictures from the corners; the last checkpoint adds a
 * top-down picture of the whole map; a base whose outer defences lie far out also gets a wide top-down picture. Fog of
 * war is lifted for the pictures only, and sky-sweeping ambience (-SkirmishShowcaseHide=, default the Dom searchlights)
 * is hidden. Next to the pictures a JSON per
 * checkpoint lists the AI's structures and every camera, for labelled plots (Tools/SkirmishAI/Showcase).
 * With -SkirmishShowcaseWalls each AI player also gets wall pictures (ring from above, corners, gates, joints, walkway)
 * and its ring in the JSON, to the millimetre, for Tools/SkirmishAI/Walls/check_wall_ring.py; see FSkirmishShowcaseWallPush.
 * Output: -SkirmishShowcaseOut=<folder>, default Saved/SkirmishAI/Showcase/<map>_<time>.
 */
UCLASS()
class USkirmishBaseShowcaseSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	/** @return True when this world goes on to be the showcased match; false after a lobby reload was started. */
	bool PrepareMatch();
	void StartShowcase();
	void ReadSettings();
	void ReadWallSettings();
	void UpdateWallPush(float GameElapsed);
	void ExerciseWallTurrets(float GameElapsed);
	void ProbeTurretCombat(const FSkirmishWallPieceState& Piece, float GameElapsed);
	void ProbeTurretReplacement(const FSkirmishWallRingState& Ring, float GameElapsed);
	TWeakObjectPtr<AActor> M_ProbeWall;
	TWeakObjectPtr<AActor> M_Intruder;
	FVector M_DestroyedWallLocation = FVector::ZeroVector;
	float M_ProbeStarted = 0.f;
	float M_FirstFlameShot = 0.f;
	float M_IntruderHealth = 0.f;
	bool bM_CapturedFlame = false;
	void FrameFlameProbe(const FSkirmishWallPieceState& Piece);
	bool HasFlameDamage(const float GameElapsed);
	float M_TurretKilled = 0.f;
	bool bM_TestWallTurrets = false;
	bool bM_WallKilled = false;
	// -SkirmishTestWallPlatformDeaths: a platform killed while it is built is lost and its mount retries; a wall killed
	// under a built platform takes the platform down with it.
	void ExerciseWallPlatformDeaths(float GameElapsed);
	bool bM_TestPlatformDeaths = false;
	int32 M_PlatformDeathStep = 0;
	float M_PlatformDeathStepTime = 0.f;
	TWeakObjectPtr<AActor> M_PlatformProbeWall;
	TWeakObjectPtr<ABuildingExpansion> M_DoomedPlatform;
	void ProtectHumanHq();
	void LiftFogForPictures() const;
	void HideAmbientClutter() const;
	void RevealFogHiddenActors() const;

	/** @brief Queues the checkpoint's pictures and writes its structure list. */
	void BeginCheckpoint(int32 CheckpointIndex);

	/**
	 * @brief Queues the top-down and side pictures of one AI player's base.
	 * @param Controller The AI player.
	 * @param Label Checkpoint label used in the file names.
	 * @param OutStructures Receives the player's structures for the checkpoint JSON.
	 */
	void QueueBaseShots(const ASkirmishEnemyController& Controller, const FString& Label,
		TArray<TSharedPtr<FJsonValue>>& OutStructures);

	void QueueMapOverviewShot(const FString& Label);

	/**
	 * @brief Collects the locations of one player's structures: building expansions and its trucks.
	 * @param Player The player.
	 * @param OutStructures Receives a JSON entry per structure.
	 * @return Their locations.
	 */
	TArray<FVector> CollectStructures(int32 Player, TArray<TSharedPtr<FJsonValue>>& OutStructures) const;

	void UpdateShots(double RealNow);
	void AimCamera(const FSkirmishShowcaseShot& Shot);
	void FinishCheckpoint();
	void WriteCheckpointJson() const;
	void Finish(bool bPassed, const FString& Reason);

	TArray<float> M_CheckpointSeconds;
	TArray<FSkirmishShowcaseShot> M_PendingShots;
	TArray<TSharedPtr<FJsonValue>> M_CheckpointShotsJson;
	TArray<TSharedPtr<FJsonValue>> M_CheckpointPlayersJson;
	TArray<TWeakObjectPtr<ASkirmishEnemyController>> M_Controllers;
	TWeakObjectPtr<ACameraActor> M_Camera;
	FString M_OutDirectory;
	FString M_CheckpointLabel;
	double M_FirstTick = 0.0;
	double M_ShotAimedAt = 0.0;
	double M_LastStatusAt = 0.0;
	float M_StartGameTime = 0.f;
	float M_Speed = 5.f;
	int32 M_NextCheckpoint = 0;
	int32 M_ShotsTaken = 0;
	bool bM_Started = false;
	bool bM_LobbyMatch = false;
	double M_ShotRequestedAt = 0.0;
	bool bM_ShotAimed = false;
	bool bM_ShotRequested = false;
	bool bM_InCheckpoint = false;
	bool bM_HumanHqProtected = false;
	bool bM_Finished = false;
	bool bM_ShowcaseWalls = false;
	FSkirmishShowcaseWallPush M_WallPush;
#endif
};
