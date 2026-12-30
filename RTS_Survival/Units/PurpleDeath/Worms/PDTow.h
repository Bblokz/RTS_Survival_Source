// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Something heavy that is pulled along: it follows like a trailer, and turns only as far as the pull turns it. */
class RTS_SURVIVAL_API FPDTow
{
public:
	/**
	 * @param Puller Where the one that pulls is.
	 * @param Load Where the thing lies, with its turn.
	 */
	void Start(const FVector& Puller, const FTransform& Load);

	/** @return Where the load is after the puller has moved here; its height is that of the start. */
	const FTransform& Update(const FVector& Puller);

	/** Lays it on the ground: the load keeps the height over the ground it had at the start. */
	void SetGround(float GroundHeight);
	void SetGroundAtStart(float GroundHeight) { M_OverGround = M_Load.GetLocation().Z - GroundHeight; }

	const FTransform& GetLoad() const { return M_Load; }

private:
	FTransform M_Load = FTransform::Identity;
	float M_Length = 0.f;
	// Way from the load to its puller that the turn of the load has followed so far.
	float M_LineYaw = 0.f;
	float M_OverGround = 0.f;
};
