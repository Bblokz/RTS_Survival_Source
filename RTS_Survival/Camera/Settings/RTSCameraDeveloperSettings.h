// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTSCameraDeveloperSettings.generated.h"

class UStaticMesh;

/**
 * @brief Zoom, pitch and movement speed tuning for the player camera.
 * One instance holds the normal gameplay values, another holds the cinematic override values.
 */
USTRUCT(BlueprintType)
struct FRTSCameraTuningSettings
{
	GENERATED_BODY()

	/**
	 * @brief Closest the spring arm may bring the camera to its target, in Unreal units.
	 * Lower values let the player push further into the battlefield.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_MinZoomLimit = 150.f;

	/**
	 * @brief Furthest the spring arm may pull the camera away from its target, in Unreal units.
	 * 4800 corresponds with 8500 range in the game (weapon on left side engaging weapon just visible on right side).
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_MaxZoomLimit = 4800.f;

	/**
	 * @brief Spring arm length added or removed per zoom input step, in Unreal units.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_ZoomSpeed = 150.f;

	/**
	 * @brief Maximum pitch in degrees the player may tilt the camera towards the horizon.
	 * Keep this low enough that the skybox stays out of view.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_CameraPitchLimit = 18.f;

	/**
	 * @brief Base speed used by the blueprint driven camera pan, before the player's pan speed multiplier.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_CameraPanSpeed = 5.f;

	/**
	 * @brief Base translation speed applied to keyboard driven forward/right camera movement.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_DefaultCameraMovementSpeed = 15.f;

	/**
	 * @brief Starting value of the runtime movement speed modifier (the sprint/slow key multiplier).
	 * Gameplay overwrites the live modifier through the player controller; this is only its initial value.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", UIMin="0.0"))
	float M_DefaultModifierCameraMovementSpeed = 1.f;

	/**
	 * @brief Lets the camera pivot rise and sink with the landscape under it, so the zoom range is measured from the
	 * ground the player looks at instead of from the player start's height. It keeps the height above the ground
	 * that the pivot had at the player start.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera|Terrain Follow")
	bool bM_FollowTerrainHeight = true;

	/**
	 * @brief How quickly the pivot height catches up with the landscape height (interp speed, per second).
	 * Higher follows small bumps closely; lower glides over them.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera|Terrain Follow",
		meta=(ClampMin="0.1", UIMin="0.1", EditCondition="bM_FollowTerrainHeight"))
	float M_TerrainFollowInterpSpeed = 4.f;

	/**
	 * @brief Smallest height the camera itself keeps above the landscape right under it, in Unreal units.
	 * Keeps the camera out of a steep slope behind it when the pivot sits low in a valley.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera|Terrain Follow",
		meta=(ClampMin="0.0", UIMin="0.0", EditCondition="bM_FollowTerrainHeight"))
	float M_TerrainFollowMinCameraClearance = 100.f;

	/**
	 * @brief How fast the camera may climb onto a ground structure (viaduct, bridge) while panning towards it, in Unreal
	 * units per second: it starts rising as far before the edge as that takes (at most a 45 degree ramp) instead of
	 * jumping up the edge. Standing still, the camera may come down right beside the structure.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category="Camera|Terrain Follow",
		meta=(ClampMin="100.0", UIMin="100.0", EditCondition="bM_FollowTerrainHeight"))
	float M_TerrainFollowStructureRiseSpeed = 2500.f;

	/**
	 * @brief Builds the cinematic preset: a wider zoom range and a higher pitch limit for capture work.
	 * All other values match the gameplay defaults.
	 */
	static FRTSCameraTuningSettings MakeCinematicDefaults();
};

/**
 * @brief Global project settings that tune the player camera zoom range, zoom speed, pitch limit and movement speeds.
 * The cinematic override lets designers switch the whole camera to a wider, more permissive set of
 * limits for trailers and cutscene capture without editing the gameplay values.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="RTS Camera"))
class RTS_SURVIVAL_API URTSCameraDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URTSCameraDeveloperSettings();

	/**
	 * @brief Makes the camera use the cinematic tuning instead of the gameplay tuning.
	 * This is read once when the game starts, so toggling it mid-session has no effect.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Camera|Cinematic")
	bool bM_UseCinematicCameraSettings = false;

	/**
	 * @brief Camera tuning used during normal gameplay.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Camera|Gameplay")
	FRTSCameraTuningSettings M_GameplayCameraSettings = FRTSCameraTuningSettings();

	/**
	 * @brief Camera tuning used when the cinematic override is enabled.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Camera|Cinematic")
	FRTSCameraTuningSettings M_CinematicCameraSettings = FRTSCameraTuningSettings::MakeCinematicDefaults();

	/**
	 * @brief Meshes the camera's terrain follow treats as ground on top of the landscape: viaducts and bridges whose
	 * collision stays off the Landscape channel, so cursor clicks and unit ground traces still reach the ground under
	 * them. Only pieces placed in the level when the game starts are seen.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Camera|Terrain Follow")
	TArray<TSoftObjectPtr<UStaticMesh>> M_TerrainFollowGroundMeshes;

	static const URTSCameraDeveloperSettings* Get();

	/**
	 * @brief Picks the gameplay or cinematic tuning based on the cinematic override flag.
	 * @return The tuning the camera should be driven with this session.
	 */
	const FRTSCameraTuningSettings& GetActiveCameraSettings() const;

private:
	void InitDefaultTerrainFollowGroundMeshes();
};
