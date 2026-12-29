// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ATeamWeapon;
class USkeletalMeshComponent;

/**
 * @brief Measures the drawn wheels of a gun: how far the tyres are off the ground and whether they turn with the way they
 * go. Reads the bones, so it judges the old sway and the carriage physics alike; the mesh needs its carriage data.
 */
struct FTowedWheelProbe
{
	/** Call once a frame after the gun has moved. */
	void Sample(const ATeamWeapon& Gun, USkeletalMeshComponent& GunMesh);
	/** @return One line of numbers, empty when the mesh has no carriage data. */
	FString Describe() const;

	/** @return The part of all samples in which a tyre hung over the ground or was sunk in by more than this, 0 to 1. */
	float GetShareOffGround(float MaxGapCm) const;
	/** @return Turned angle of all wheels as a part of what their way asks for: 1 is rolling, 0 is sliding. */
	float GetRolledShare() const;
	float GetLargestJoltCm() const;
	bool GetHasSamples() const { return not M_Gaps.IsEmpty(); }

private:
	struct FWheelMemory
	{
		FVector Centre = FVector::ZeroVector;
		double Angle = 0.0;
	};

	TArray<FWheelMemory> M_LastWheels;
	TArray<float> M_Gaps;
	TArray<float> M_Jolts;
	double M_WantedAngle = 0.0;
	double M_TurnedAngle = 0.0;
	FVector M_LastLocation = FVector::ZeroVector;
	FVector M_LastStep = FVector::ZeroVector;
	int32 M_NumFrames = 0;
};
