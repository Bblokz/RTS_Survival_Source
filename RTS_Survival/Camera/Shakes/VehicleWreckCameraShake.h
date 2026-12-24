// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "RTS_Survival/Camera/Settings/RTSVehicleWreckShakeSettings.h"
#include "VehicleWreckCameraShake.generated.h"

/**
 * @brief Shake pattern of a vehicle blowing up: rotation and FOV only, so it reads the same at every zoom level.
 * Sharp pitch/roll kick that rings down + slow pitch heave + FOV pressure punch + (medium/heavy) late ground rumble.
 * Unlike the projectile shakes (noisy jitter) it is one deliberate thump. Reads its profile from
 * URTSVehicleWreckShakeSettings when it starts, so Project Settings edits apply to the next shake.
 */
UCLASS()
class UVehicleWreckShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

public:
	UVehicleWreckShakePattern(const FObjectInitializer& ObjectInitializer);

	void SetWeight(const EVehicleWreckShakeWeight NewWeight) { M_Weight = NewWeight; }

	/** Pure evaluation of the profile at Time seconds, before blending and shake scale; used by the shake and tests. */
	static void EvaluateProfile(const FVehicleWreckShakeProfile& Profile, float TimeSeconds, float RollSign,
	                            FRotator& OutRotation, float& OutFov);

protected:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
	                                    FCameraShakePatternUpdateResult& OutResult) override;
	virtual void ScrubShakePatternImpl(const FCameraShakePatternScrubParams& Params,
	                                   FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override;
	virtual void StopShakePatternImpl(const FCameraShakePatternStopParams& Params) override;
	virtual void TeardownShakePatternImpl() override;

private:
	UPROPERTY()
	EVehicleWreckShakeWeight M_Weight = EVehicleWreckShakeWeight::Medium;

	FVehicleWreckShakeProfile M_Profile;
	FCameraShakeState M_State;
	float M_RollSign = 1.f;

	void ApplyAtTime(float TimeSeconds, float BlendWeight, FCameraShakePatternUpdateResult& OutResult) const;
};

/** @brief Base of the three wreck shakes; single instance, so a new wreck of the same class restarts it. */
UCLASS(Abstract)
class UVehicleWreckCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UVehicleWreckCameraShake(const FObjectInitializer& ObjectInitializer);

	EVehicleWreckShakeWeight GetWeight() const { return M_Weight; }

	/** @return The shake class that plays for this weight. */
	static TSubclassOf<UVehicleWreckCameraShake> GetShakeClassForWeight(EVehicleWreckShakeWeight Weight);

protected:
	void InitWeight(EVehicleWreckShakeWeight Weight);

private:
	EVehicleWreckShakeWeight M_Weight = EVehicleWreckShakeWeight::Medium;
};

UCLASS()
class UVehicleWreckCameraShake_Light : public UVehicleWreckCameraShake
{
	GENERATED_BODY()

public:
	UVehicleWreckCameraShake_Light(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class UVehicleWreckCameraShake_Medium : public UVehicleWreckCameraShake
{
	GENERATED_BODY()

public:
	UVehicleWreckCameraShake_Medium(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class UVehicleWreckCameraShake_Heavy : public UVehicleWreckCameraShake
{
	GENERATED_BODY()

public:
	UVehicleWreckCameraShake_Heavy(const FObjectInitializer& ObjectInitializer);
};
