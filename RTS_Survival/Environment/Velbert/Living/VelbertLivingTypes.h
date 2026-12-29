// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "VelbertLivingTypes.generated.h"

class UPrimitiveComponent;

/** Custom primitive data that M_VEL_LIV reads. The same numbers are in Source/Tools/VelbertMap/living/motion.py (SLOTS). */
namespace VelbertLivingSlots
{
	constexpr int32 Phase = 17;
	constexpr int32 Stop = 18;
	constexpr int32 GlowFrom = 19;
	constexpr int32 GlowTo = 20;
	constexpr int32 GlowTime = 21;
	constexpr int32 Soot = 22;
	constexpr int32 Distance = 23;
}

namespace VelbertLivingClock
{
	// Every motion and every sound repeats after this many seconds.
	constexpr float LoopSeconds = 24.f;
	// A machine that is switched off runs out over about this time; motion.py RUN_OUT.
	constexpr float RunOutSeconds = 0.7f;
}

/** How a living thing looks while the building or lie it belongs to is in one state. */
USTRUCT(BlueprintType)
struct FVelbertLivingLook
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	bool bIsVisible = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	bool bRuns = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	bool bSounds = true;

	// Particles and real lights of the Blueprint.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living")
	bool bHasEffects = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living", meta = (ClampMin = "0"))
	float Glow = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Living", meta = (ClampMin = "0", ClampMax = "1"))
	float Soot = 0.f;
};

/** Writes the custom primitive data of one mesh: a motion that can be stopped and a glow that fades. */
struct FVelbertLivingMotion
{
	void Start(UPrimitiveComponent& Mesh, float PhaseSeconds, double Now);
	void SetRuns(UPrimitiveComponent& Mesh, bool bRuns, double Now, bool bInstant);
	void SetGlow(UPrimitiveComponent& Mesh, float Glow, double Now, bool bInstant);

	/** @return Where in the loop the shader is now; the sound starts there. */
	float GetLoopSecond(double Now) const;

private:
	/** @return The clock of the shader, which stands still a moment after the stop. */
	double GetMotionTime(double Now) const;

	float M_PhaseSeconds = 0.f;
	double M_StopTime = 0.0;
	float M_Glow = 1.f;
};
