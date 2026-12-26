// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/**
 * @brief How a vehicle moved since the last look, read from its place and not its velocity: a co-op guest's copy is
 * moved by the host and has no velocity of its own.
 */
struct RTS_SURVIVAL_API FFrontPartTravel
{
	/** @param Vehicle Vehicle whose present place becomes the start of the next step. */
	void Start(const AActor& Vehicle);

	/**
	 * @brief Measures the step since the last call.
	 * @param Vehicle The vehicle that was given to Start.
	 * @param DeltaTime Seconds since the last call; must be above zero.
	 */
	void Update(const AActor& Vehicle, float DeltaTime);

	// cm per second along the hull, negative in reverse.
	float ForwardSpeed = 0.f;
	// Degrees per second, never negative.
	float YawPerSecond = 0.f;

private:
	FVector M_PreviousLocation = FVector::ZeroVector;
	float M_PreviousYaw = 0.f;
};

/** @brief Rules and arm geometry that mine rollers, ploughs and clearing blades share. */
namespace RTSFrontParts
{
	/**
	 * @brief A part on the ground would dig in sideways or backwards, so it goes up for reversing and turning on the spot.
	 * @param bWasForcedUp The last answer; standing still keeps it, so the arms do not nod between two short moves.
	 * @param ForwardSpeed cm per second along the hull, negative in reverse.
	 * @param YawPerSecond Degrees per second, never negative.
	 * @return Whether the part has to be up now.
	 */
	RTS_SURVIVAL_API bool GetIsForcedUp(bool bWasForcedUp, float ForwardSpeed, float YawPerSecond);

	/**
	 * @brief How far arms turn to bring a point on them higher or lower; the point runs on a circle round the hinge.
	 * @param HingeToPoint From the hinge to the point with the arms at rest: X forward, Y up, cm.
	 * @param HeightChange How much higher than at rest the point must be, cm.
	 * @return Degrees from rest, positive is up.
	 */
	RTS_SURVIVAL_API float GetArmDegrees(const FVector2D& HingeToPoint, double HeightChange);

	/** @return Place and rotation of the vehicle without its scale; a chassis mesh as root can be scaled. */
	FTransform GetVehicleSpace(const AActor& Vehicle);

	/**
	 * @brief Looks for the ground above and below a point in front of the vehicle.
	 * @param Vehicle Vehicle that is left out of the search.
	 * @param RestPoint Point in vehicle space with the arms at rest.
	 * @param OutHeight Height of the ground above that point along the vehicle's up axis; negative when it lies lower.
	 * @return False when there is no ground in reach.
	 */
	bool TryGetGroundHeight(const AActor& Vehicle, const FVector& RestPoint, double& OutHeight);

	/**
	 * @brief Points both halves of a lifting cylinder along the line between them.
	 * @param Vehicle Vehicle that carries them.
	 * @param Barrel Pivot on its foot at the hull, running along +X; null on a part without cylinders.
	 * @param Rod Attached to the arms, pivot on its eye, running along -X; null on a part without cylinders.
	 */
	void AimCylinder(const AActor& Vehicle, USceneComponent* Barrel, USceneComponent* Rod);

	/**
	 * @brief Finds a tagged part of the vehicle.
	 * @param Vehicle Vehicle to search.
	 * @param Tag Tag of the part; None gives null and is not missing.
	 * @param InOutMissing Gets the tag added when nothing carries it, so the owner can report all of them at once.
	 */
	USceneComponent* FindPart(const AActor& Vehicle, FName Tag, FString& InOutMissing);
}
