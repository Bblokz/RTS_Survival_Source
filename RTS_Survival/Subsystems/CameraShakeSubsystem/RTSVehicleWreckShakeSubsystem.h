// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Camera/Settings/RTSVehicleWreckShakeSettings.h"
#include "RTSVehicleWreckShakeSubsystem.generated.h"

class APlayerController;
class ATankMaster;
enum class ETankSubtype : uint8;

/** What the last played wreck shake was; read by tests. */
struct FVehicleWreckShakePlayRecord
{
	EVehicleWreckShakeWeight Weight = EVehicleWreckShakeWeight::Light;
	float Scale = 0.f;
	int32 MergedWrecks = 0;
	float GameSeconds = -1.f;
};

/** Why a wreck shake request was dropped at the gate; read by tests. */
enum class EVehicleWreckShakeGate : uint8
{
	Accepted,
	Disabled,
	Cinematic,
	PlayerOptionOff,
	MainMenu,
	NoCamera,
	OffScreen,
	TooFar
};

/**
 * @brief Plays the vehicle wreck camera shake (UVehicleWreckCameraShake_*) when a tank, armoured car or train blows up,
 * or an aircraft crashes into the ground, on screen.
 * Separate from URTSCameraShakeSubsystem's projectile jitter: requests are gated on the view frustum of the RTS camera
 * and distance at request time, merged over a short window (the heaviest wreck plays, extra wrecks add a capped bonus),
 * and a heavier class is the only thing that may interrupt a playing wreck shake within the cooldown.
 * Respects the player's camera shake on/off and multiplier, and holds off during cinematics.
 */
UCLASS()
class URTSVehicleWreckShakeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/**
	 * @brief Asks for a wreck shake at a world location; dropped unless it is on screen and close enough.
	 * @param WorldContext Any object in the world.
	 * @param WreckBounds World box around the wreck: a hull with any corner on screen counts as on screen.
	 * @param Weight Weight class of the vehicle.
	 * @param StrengthMultiplier Extra strength of this wreck on top of its weight class.
	 */
	static void RequestWreckShake(const UObject* WorldContext, const FBox& WreckBounds,
	                              EVehicleWreckShakeWeight Weight, float StrengthMultiplier = 1.f);

	/** @brief Wreck shake for a destroyed tank, armoured car, train or nomadic vehicle; skips hulls hidden by fog. */
	static void RequestWreckShakeForTank(const ATankMaster& Tank);

	/** @return Light for light tanks, armoured cars and small harvesters; heavy for heavy tanks and trains. */
	static EVehicleWreckShakeWeight GetWeightForTankSubtype(ETankSubtype TankSubtype);

	static bool GetIsTrainSubtype(ETankSubtype TankSubtype);

	/** @return Medium for fighters, heavy for the bigger aircraft (size effect scale from UAircraftDeathComponent). */
	static EVehicleWreckShakeWeight GetWeightForAircraftSize(float SizeEffectScale);

	/** @brief Gate a request alone, without queueing it; tests use it. */
	EVehicleWreckShakeGate EvaluateGate(const FBox& WreckBounds, float& OutDistanceStrength) const;

	const FVehicleWreckShakePlayRecord& GetLastPlay() const { return M_LastPlay; }
	int32 GetPlayCount() const { return M_PlayCount; }
	EVehicleWreckShakeGate GetLastGate() const { return M_LastGate; }

private:
	struct FPendingWreck
	{
		EVehicleWreckShakeWeight Weight = EVehicleWreckShakeWeight::Light;
		// Distance strength times the wreck's own multiplier.
		float Strength = 0.f;
	};

	TArray<FPendingWreck> M_Pending;
	float M_WindowStartSeconds = -1.f;
	FVehicleWreckShakePlayRecord M_LastPlay;
	int32 M_PlayCount = 0;
	EVehicleWreckShakeGate M_LastGate = EVehicleWreckShakeGate::Accepted;

	void QueueWreck(const FBox& WreckBounds, EVehicleWreckShakeWeight Weight, float StrengthMultiplier);
	void Flush();
	APlayerController* GetLocalPlayerController() const;
	bool GetViewForGate(FVector& OutLocation, FRotator& OutRotation, float& OutFovDegrees, float& OutAspect,
	                    EVehicleWreckShakeGate& OutGate) const;
	static bool GetIsInFrustum(const FBox& WreckBounds, const FVector& ViewLocation, const FRotator& ViewRotation,
	                           float FovDegrees, float Aspect, float MarginDegrees);
};
