// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BridgeLayerTypes.h"

class ABridgeLayZone;

struct FBridgeSite
{
	EBridgeSiteIssue Issue = EBridgeSiteIssue::NoGround;
	// Bridge centre at ground height, with the slope between both banks.
	FTransform BridgeTransform = FTransform::Identity;
	float GapWidth = 0.f;
};

/**
 * @brief Decides whether the bridge can lie at a spot; the same answer for the preview, the host's order check and
 * the vehicle once it stands there.
 */
struct FBridgeSiteCheck
{
	/**
	 * @brief Reads the ground along both lanes and seats the bridge on the two banks.
	 * @param World World to trace in.
	 * @param Centre Wanted bridge centre; height is ignored.
	 * @param Yaw Wanted direction of the bridge.
	 * @param Options Limits set by the mission.
	 * @param Ignored Actors the ground traces skip (the vehicle, its preview).
	 * @return The seated transform, or the reason it does not fit.
	 */
	static FBridgeSite Evaluate(const UWorld& World, const FVector& Centre, float Yaw,
	                            const FAssaultBridgeMissionOptions& Options, const TArray<AActor*>& Ignored);

	/** @return The zone whose box holds this spot, or null. */
	static ABridgeLayZone* FindZone(const UWorld& World, const FVector& Location);

	static FText GetIssueText(EBridgeSiteIssue Issue);

private:
	static bool TraceGroundZ(const UWorld& World, const FVector& Location, const FCollisionQueryParams& Params,
	                         float& OutZ);
	static EBridgeSiteIssue CheckGroundUnderDeck(const UWorld& World, const FTransform& Bridge,
	                                             const FAssaultBridgeMissionOptions& Options,
	                                             const FCollisionQueryParams& Params, float& OutGapWidth);
};
