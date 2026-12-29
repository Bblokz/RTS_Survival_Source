// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathSpine.h"

/**
 * @brief How one spine moves between the rows of the host: it turns towards who is near and flinches when it is hit. Each PC has
 * its own; an attack looks the same everywhere, as from the end of its turn it follows the row alone.
 */
class RTS_SURVIVAL_API FPurpleDeathSpineMotion
{
public:
	/**
	 * @brief Turns it for this moment; once per frame, before the pose is asked for.
	 * @param Spine The spine these notes belong to.
	 * @param Time Growth time.
	 * @param Near Who it looks at; nobody: it looks round slowly.
	 */
	void Tick(const FPurpleDeathSpine& Spine, float Time, const TOptional<FVector>& Near);
	/** @brief It lost health. Under steady fire it flinches now and then, not all the time. */
	void NoteHurt(float Time);
	float GetYaw() const { return M_Yaw; }
	FPurpleDeathSpinePose GetPose(const FPurpleDeathSpine& Spine, float Time) const;
	/** @return How far away it notices somebody, in centimetres; 0 for one that never turns. */
	static float GetNoticeCm(const FPurpleDeathSpine& Spine);

private:
	bool bM_IsKnown = false;
	float M_LastTime = 0.f;
	float M_Yaw = 0.f;
	float M_DegreesPerSecond = 0.f;
	// The turn to a victim: which attack, from where and since when. A guest can hear of it a little late.
	float M_TurnedFor = PurpleDeath::Never;
	float M_TurnFrom = 0.f;
	float M_TurnStart = 0.f;
	float M_HurtTime = -PurpleDeath::Never;

	void TurnToVictim(const FPurpleDeathSpine& Spine, float Time);
	void LookAt(const FPurpleDeathSpine& Spine, float Seconds, const TOptional<FVector>& Near);
	float GetHurt(const FPurpleDeathSpine& Spine, float Time) const;
};
