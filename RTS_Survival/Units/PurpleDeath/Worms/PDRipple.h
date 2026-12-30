// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** The soil that something under the ground pushes up along its way: a row of mounds that rise at its head and sink behind it. */
class RTS_SURVIVAL_API FPDRipple
{
public:
	struct FMound
	{
		// On the ground.
		FVector Place = FVector::ZeroVector;
		float Yaw = 0.f;
		// Of its full size, across the ground.
		float Size = 1.f;
		float Age = 0.f;
		// Of its full height, now; 0 is flat.
		float Height = 0.f;
	};

	static constexpr float Spacing = 75.f;
	static constexpr int32 MaxMounds = 32;

	/**
	 * @brief Moves the row on.
	 * @param Head Where the thing is, on the ground.
	 * @param bPushes False when it has come up or is gone: the mounds sink and no new one comes.
	 * @param Seconds Since the last call.
	 */
	void Update(const FVector& Head, bool bPushes, float Seconds);

	const TArray<FMound>& GetMounds() const { return M_Mounds; }

private:
	// The last one is under the head.
	TArray<FMound> M_Mounds;
	float M_Seconds = 0.f;
	int32 M_NumMade = 0;

	void AddMound(const FVector& Place, float Yaw);
	void AddUpTo(const FVector& Head);
	static float GetHeight(float Age);
};
