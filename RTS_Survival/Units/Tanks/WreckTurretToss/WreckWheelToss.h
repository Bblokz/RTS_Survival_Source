#pragma once

#include "CoreMinimal.h"

class AActor;
class UStaticMeshComponent;

/**
 * @brief Throws a few road wheels off a freshly spawned wheeled wreck (trucks, cars) with physics and lets the hull
 * sag toward the missing wheels. Runs for every wreck a tank spawns; wrecks without wheel parts are skipped.
 * @note Wreck Blueprint setup: give each wheel a static mesh component with simple collision, attached to the hull
 * (or any part that sags with it), and the component tag WreckWheel.
 */
class RTS_SURVIVAL_API FWreckWheelToss
{
public:
	/** Component tag of the wheel parts a wreck may throw. */
	static const FName WheelComponentTag;

	/**
	 * @brief Call from the wreck spawn callback, after the death effects moved the wreck into its pose.
	 * @param Wreck The spawned actor.
	 * @param KillShotDirection Travel direction of the killing projectile; zero throws the wheels straight out.
	 */
	static void StartOnWreck(AActor* Wreck, const FVector& KillShotDirection);

private:
	static TArray<UStaticMeshComponent*> FindWheelParts(const AActor& Wreck);
	/** @return The wheels to throw: a random 2 to 4 of them, never all of them. */
	static TArray<UStaticMeshComponent*> PickWheelsToThrow(const TArray<UStaticMeshComponent*>& Wheels);
	static void ThrowWheel(AActor& Wreck, UStaticMeshComponent& Wheel, const UStaticMeshComponent& Hull,
	                       const FVector& KillShotDirection);

	/**
	 * @brief Tilts the hull down toward the thrown wheels around the far side's ground contact, so the wreck rests on
	 * its hubs where a wheel is gone; a balanced loss (one front, one rear diagonal) barely tilts.
	 * @param Hull The part the remaining wheels hang on.
	 * @param AllWheelsLocal Hull-local centres of every wheel, thrown or not.
	 * @param ThrownWheelsLocal Hull-local centres of the thrown wheels.
	 */
	static void SagHullTowardThrownWheels(UStaticMeshComponent& Hull, const TArray<FVector>& AllWheelsLocal,
	                                      const TArray<FVector>& ThrownWheelsLocal);
};
