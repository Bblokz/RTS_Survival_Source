// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDHornBowMotion.generated.h"

/** Speeds of the Horn bow. The time a spine takes to grow is the reload of its weapon. */
USTRUCT(BlueprintType)
struct FPDHornBowSettings
{
	GENERATED_BODY()

	// From rest to the full draw. The enemy sees this much warning.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bow", meta = (ClampMin = "0.1", Units = "s"))
	float DrawSeconds = 1.2f;

	// Lets the cords go slowly when the target is gone.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bow", meta = (ClampMin = "0.1", Units = "s"))
	float RelaxSeconds = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bow", meta = (ClampMin = "0.1", Units = "s"))
	float SleepSeconds = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bow", meta = (ClampMin = "0.1", Units = "s"))
	float WakeSeconds = 1.2f;

	// The bow sinks onto the body when the Kiln dies.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bow", meta = (ClampMin = "0.1", Units = "s"))
	float FallSeconds = 1.6f;

	// A new Kiln pushes its bow out of its back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bow", meta = (ClampMin = "0.1", Units = "s"))
	float EmergeSeconds = 1.5f;
};

/** Everything that the skeleton and the material need to draw one moment of the bow. */
struct FPDHornBowPose
{
	// 0 = at rest, 1 = fully drawn. The cords swing past their rest after a shot, so it can be a little below 0.
	float Draw = 0.f;
	// Degrees that the shot kicks the beam up or down.
	float Kick = 0.f;
	// Sideways swing of the cords, -1 to 1.
	float Shake = 0.f;
	// Length of the spine on the cords, 0 to 1.
	float Spine = 1.f;
	// 1 = hangs asleep, FallenDroop = has fallen onto the body.
	float Droop = 0.f;
	// Purple light while it draws up strength.
	float Charge = 0.f;
	// Red light of the bud while a spine grows.
	float Bud = 0.f;
	// Size of the whole bow while it comes out of the Kiln.
	float Size = 1.f;
};

/** @brief The clock of the Horn bow: draws, shoots, grows the next spine, sleeps and falls. Knows no actor, so it can be tested alone. */
class RTS_SURVIVAL_API FPDHornBowMotion
{
public:
	static constexpr float FallenDroop = 2.2f;

	/** @param bWantsToDraw Whether it has a target and looks at it. */
	void Advance(float DeltaSeconds, bool bWantsToDraw, const FPDHornBowSettings& Settings);

	/** @brief The spine flies off. @param RegrowSeconds Until the next one is full grown. */
	void Shoot(float RegrowSeconds);

	void SetAsleep(bool bNewAsleep) { bM_IsAsleep = bNewAsleep; }
	/** @brief From nothing to its full size; until then it cannot draw. */
	void StartEmerging() { M_Emerged = 0.f; }
	void StartFalling() { bM_IsFalling = true; }

	bool GetHasSpine() const { return M_Growth >= 1.f; }
	bool GetIsDrawn() const { return M_DrawShare >= 1.f; }
	bool GetIsAwake() const { return not bM_IsAsleep && not bM_IsFalling && M_Droop <= 0.f && M_Emerged >= 1.f; }
	bool GetMayShoot() const { return GetIsAwake() && GetHasSpine() && GetIsDrawn(); }
	bool GetHasFallen() const { return bM_IsFalling && M_Droop >= FallenDroop; }

	FPDHornBowPose GetPose() const;

private:
	static constexpr float LongAgo = 100.f;

	// Runs evenly from 0 to 1; the pose eases it.
	float M_DrawShare = 0.f;
	float M_Growth = 1.f;
	float M_RegrowSeconds = 1.f;
	float M_SecondsSinceShot = LongAgo;
	float M_DrawAtShot = 0.f;
	float M_Droop = 0.f;
	float M_Emerged = 1.f;
	float M_Charge = 0.f;
	float M_Bud = 0.f;
	double M_Seconds = 0.0;
	bool bM_IsAsleep = false;
	bool bM_IsFalling = false;

	void AdvanceDroop(float DeltaSeconds, const FPDHornBowSettings& Settings);
	void AdvanceLights(float DeltaSeconds);
	float GetDrawAfterShot() const;
	float GetKick() const;
	float GetShake() const;
};
