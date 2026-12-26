// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief How far a bow gate is up: 0 lies on the bow, 1 stands. Free of the engine's world, so tests can run it. */
struct FBowGateMotion
{
	float GetAlpha() const { return M_Alpha; }
	bool GetIsDown() const { return M_Alpha <= 0.f; }
	bool GetIsMoving() const { return M_Alpha != M_TargetAlpha; }
	/** @return Whether the plate stops shells: only while it stands still at the top. */
	bool GetIsArmorUp() const { return M_Alpha >= 1.f && M_TargetAlpha >= 1.f; }

	void SetWantsUp(const bool bWantsUp) { M_TargetAlpha = bWantsUp ? 1.f : 0.f; }

	void Advance(const float DeltaTime, const float RaiseSeconds, const float LowerSeconds)
	{
		constexpr float ShortestMoveSeconds = 0.05f;
		const float MoveSeconds = FMath::Max(M_TargetAlpha > M_Alpha ? RaiseSeconds : LowerSeconds, ShortestMoveSeconds);
		M_Alpha = FMath::FInterpConstantTo(M_Alpha, M_TargetAlpha, DeltaTime, 1.f / MoveSeconds);
		if (FMath::IsNearlyEqual(M_Alpha, M_TargetAlpha))
		{
			M_Alpha = M_TargetAlpha;
		}
	}

private:
	float M_Alpha = 0.f;
	float M_TargetAlpha = 0.f;
};
