// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"

#include "TrenchPositionPoseGallerySubsystem.generated.h"

class ACameraActor;
class ARTSFieldTrench;
class ARTSTrenchModification;
class ASquadController;
class ASquadUnit;

UENUM()
enum class ETrenchPoseGalleryStep : uint8
{
	WaitingForCoverScan,
	Digging,
	WaitingForSquad,
	SettlingCover,
	WaitingForOperator,
	TakingPictures,
	Done
};

/** What a picture of the gallery waits for before it is taken. */
enum class ETrenchPosePictureMoment : uint8
{
	// The soldier holds his loop: nothing to wait for.
	Loop,
	// The next shot he acts out.
	Shot,
	// The next reload he acts out, part of the way through it.
	Reload,
	// The gun has turned onto its ordered ground and he has walked round the post to his place at it.
	Turned,
	// A heavy hit has him stressed while he works the gun.
	UnderFire
};

enum class ETrenchPosePictureState : uint8
{
	Aiming,
	WaitingForMoment,
	WaitingForDelay,
	Requested
};

/** One picture of the gallery: where the camera stands around the soldier and what it waits for. */
struct FTrenchPosePicture
{
	FString Name;
	ETrenchPosePictureMoment Moment = ETrenchPosePictureMoment::Loop;
	// Round from the way the gun points: 0 looks at the soldier from in front of the gun.
	float CameraYawOffGun = 0.0f;
	// Of the gun's reload time, for a reload picture.
	float ReloadFraction = 0.0f;
	// The gun is ordered onto ground this far round from the way the position faces.
	float GunYawOffFacing = 0.0f;
	// From the player's own camera at a height he plays at, not from the close-up camera.
	bool bFromGameCamera = false;
};

/**
 * @brief Picture run of the soldiers at the trench positions, started with
 * -TrenchPositionPoseGallery=<folder> on TestCover/TestFieldTrench with -RenderOffscreen. One soldier mans each of
 * the five positions in turn on the same trench piece; the camera stands close and takes him in his loop, during a
 * shot, part of the way through a reload, with the gun turned a quarter and a half round, and stressed by a hit; one
 * picture of each position is taken from the player's camera. The pictures are for a person to judge the poses: the
 * run checks nothing, it only logs for each picture what the soldier played, how far he stood from his place and
 * where his hands were in the gun's frame.
 * -TrenchPoseGallerySquad=<class path> pictures a soldier of that squad, made for the player, in place of the map's
 * own; -TrenchPoseGalleryOnly=<part of a type's name> pictures that position alone.
 * Logs RTS_TRENCH_POSE_GALLERY; the last line holds RESULT DONE. Not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UTrenchPositionPoseGallerySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ETrenchPoseGalleryStep M_Step = ETrenchPoseGalleryStep::WaitingForCoverScan;
	float M_StepStartSeconds = -1.0f;
	float M_RunStartSeconds = -1.0f;
	bool bM_IsFinished = false;
	int32 M_ExitFramesLeft = 0;
	FString M_PictureDirectory;
	int32 M_PicturesTaken = 0;
	int32 M_PicturesMissed = 0;

	TWeakObjectPtr<ASquadController> M_Squad;
	TWeakObjectPtr<ARTSFieldTrench> M_Trench;
	TWeakObjectPtr<ARTSTrenchModification> M_Position;
	TWeakObjectPtr<ACameraActor> M_Camera;
	FVector M_TrenchStart = FVector::ZeroVector;
	// Which of the gallery's positions stands on the piece now.
	int32 M_TypeIndex = 0;
	// Part of the name of the one type that was asked for; empty pictures them all.
	FString M_OnlyTypeName;

	// The pictures still to take of the position that stands now; the first one is being taken.
	TArray<FTrenchPosePicture> M_Pictures;
	ETrenchPosePictureState M_PictureState = ETrenchPosePictureState::Aiming;
	float M_PictureStateStartSeconds = 0.0f;
	float M_PictureDelaySeconds = 0.0f;
	int32 M_PictureFramesLeft = 0;
	// The position's counts when the picture started to wait, so only a shot or reload after that counts.
	int32 M_ShotsWhenArmed = 0;
	int32 M_ReloadAnimationsWhenArmed = 0;
	// The ground the gun was last ordered onto, and how far round from the position's facing it was asked for.
	FVector M_OrderedGround = FVector::ZeroVector;
	float M_OrderedGunYawOffFacing = 0.0f;
	bool bM_HasOrderedGround = false;
	float M_NextGunLogSeconds = 0.0f;
	// When the position that stands now was first seen manned; negative until then.
	float M_MannedSinceSeconds = -1.0f;

	void EnterStep(const ETrenchPoseGalleryStep NewStep);
	float GetStepSeconds() const;
	void Finish();

	void TickWaitingForCoverScan();
	void TickDigging();
	void TickWaitingForSquad();
	void TickSettlingCover();
	void TickWaitingForOperator();
	void TickTakingPictures();

	/** @return False when no player squad has free ground for the trench beside it. */
	bool SpawnTrenchBesideSquad();
	/** @brief Makes the squad asked for on the command line for the player; its soldier is pictured, not the map's. */
	void SpawnAskedSquad();
	/** @brief Moves on past the positions that were not asked for. */
	void SkipTypesNotAsked();
	/** @brief Leaves one soldier of the gallery's squad, and no other soldier of any player near the trench. */
	void LeaveOneSoldier();
	/** @return False when the position could not be set onto the piece. */
	bool SetPosition(const EBuildingExpansionType Type);
	/** @brief Moves on to the gallery's next position, or ends the run after the last. */
	void EnterNextPosition();
	void QueuePictures(const EBuildingExpansionType Type);
	/**
	 * @brief Has the gun fire at ground, so the soldier is not shot at while he is pictured.
	 * @param AngleOffFacing How far round from the way the position faces that ground lies, in degrees.
	 */
	void OrderGunOntoGround(const float AngleOffFacing);
	/** @brief Deals the soldier a hit heavy enough to stress him, as enemy fire on his trench does. */
	void StressSoldier() const;
	void KeepSoldiersAlive() const;
	/** @brief Logs where the parts of the gun stand in the position's frame, to place the soldier against them. */
	void LogGunFrame() const;
	/** @brief Logs twice a second where the gun points and what it aims at while it waits for its soldier. */
	void LogGunWhileWaiting();

	void EnterPictureState(const ETrenchPosePictureState NewState);
	/** @brief Starts a picture: notes the gun's counts, orders the gun where the picture wants it, sets the camera. */
	void AimCameraFor(const FTrenchPosePicture& Picture);
	/** @brief Keeps the close-up camera on the soldier while he walks round the post with his gun. */
	void PlaceCloseUpCamera(const FTrenchPosePicture& Picture);
	void PlaceGameCamera() const;
	/** @return Where a bone of the soldier is in the gun's frame: along the barrel, right of it, above the floor. */
	FVector GetSoldierBoneInGunFrame(const FName BoneName) const;
	/** @return Whether what the picture waits for has happened; sets the delay to its taking. */
	bool GetHasMomentCome(const FTrenchPosePicture& Picture);
	/** @return Whether the gun points at its ordered ground and the soldier has reached his place behind it there. */
	bool GetIsGunTurnedWithSoldier() const;
	void TakePicture(const FTrenchPosePicture& Picture, const bool bMissed);
};
