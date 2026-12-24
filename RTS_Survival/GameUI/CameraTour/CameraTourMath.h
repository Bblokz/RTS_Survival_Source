// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "MissionCameraTourTypes.h"

/** A camera state a tour blends between. */
struct FCameraTourPose
{
	FVector Focus = FVector::ZeroVector;
	float Yaw = 0.f;
	float Pitch = 0.f;
	float ArmLength = 0.f;
	// Camera pivot height: shots use the start height they were authored at, the player pose its real height.
	float PawnHeight = 0.f;
};

/** One vision bubble that lifts the fog under a tour. */
struct FCameraTourReveal
{
	FVector Centre = FVector::ZeroVector;
	float Radius = 0.f;
};

/**
 * @brief Camera, bars and caption of a camera tour as pure functions of time. The single-player session and the co-op
 * films both call these, so a tour cannot look different between the two.
 */
struct FCameraTourMath
{
	// The fog stays lifted this long after the tour, so the player still sees the place as the view returns.
	static constexpr float RevealMarginSeconds = 4.f;
	// A shot's voice line ends at least this long before the shot does.
	static constexpr float VoiceLineTailSeconds = 0.4f;

	static FCameraTourPose BlendPoses(const FCameraTourPose& From, const FCameraTourPose& To, const float Alpha);

	/**
	 * @brief Pose of one shot, its blend-in included.
	 * @param Shot The shot.
	 * @param BlendFrom Where the camera was when the shot began.
	 * @param ShotElapsedSeconds Seconds since the shot began.
	 * @param PlayerArmLength Zoom for shots that keep the player's own (arm length 0).
	 * @param ShotPawnHeight Pivot height the shots were authored at.
	 * @return The camera state to apply.
	 */
	static FCameraTourPose GetShotPose(const FMissionCameraTourShot& Shot, const FCameraTourPose& BlendFrom,
	                                   const float ShotElapsedSeconds, const float PlayerArmLength,
	                                   const float ShotPawnHeight);

	/**
	 * @brief Pose of a whole tour, so a viewer who joins in the middle can seek straight to it.
	 * @param Shots The shots in order.
	 * @param ReturnSeconds Length of the ease back to the player's view after the last shot.
	 * @param PlayerPose The player's own view, which the tour leaves from and returns to.
	 * @param ShotPawnHeight Pivot height the shots were authored at.
	 * @param ElapsedSeconds Seconds since the tour began.
	 * @return The camera state to apply.
	 */
	static FCameraTourPose GetTourPose(TConstArrayView<FMissionCameraTourShot> Shots, const float ReturnSeconds,
	                                   const FCameraTourPose& PlayerPose, const float ShotPawnHeight,
	                                   const float ElapsedSeconds);

	/**
	 * @brief Where the camera pawn stands so that the pose's focus is in the middle of the screen.
	 * @param Pose The camera state.
	 * @param ArmRelativeRotation Rotation of the spring arm on the pawn.
	 * @return Pawn location at the pose's height.
	 */
	static FVector GetPawnLocation(const FCameraTourPose& Pose, const FRotator& ArmRelativeRotation);

	/** @return 0 = bars out of the screen, 1 = fully in. */
	static float GetBarsShown(const float ElapsedSeconds, const float TotalSeconds, const float ReturnSeconds);

	/** @return 0..1 fade of a shot's caption. */
	static float GetCaptionShown(const float ShotElapsedSeconds, const float ShotSeconds);

	/** @return Overlapping bubbles along every shot with a RevealRadius and along the blend into it. */
	static TArray<FCameraTourReveal> GetReveals(TConstArrayView<FMissionCameraTourShot> Shots);
};
