// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"

#include "ShieldRailDerrick.generated.h"

class UStaticMeshComponent;

/** @brief Where the big crane of the HQ is in its round. One move after the other, so it never jumps. */
class RTS_SURVIVAL_API FShieldRailDerrickMotion
{
public:
	/**
	 * @brief Goes on with the round.
	 * @param Seconds Since the last time.
	 * @param bWorks Swings faster, over the bays and the yard, and lowers its load there. Counts from the next move.
	 */
	void Advance(double Seconds, bool bWorks);
	/** @return Of the boom, in the axes of the HQ. */
	double GetYawDegrees() const { return M_Yaw; }
	/** @return From the tip of the boom to the hook. */
	double GetRopeLength() const { return M_Rope; }

	// The two bays lie between these; outside them stand the mast of the store tower and the roof of the hall.
	static constexpr double SmallestYaw = -100.0;
	static constexpr double LargestYaw = -40.0;

private:
	enum class EMove : uint8 { Turn, Lower, Hold, Lift };

	EMove M_Move = EMove::Hold;
	int32 M_StopIndex = 0;
	bool bM_Works = false;
	double M_Seconds = 0.0;
	double M_MoveSeconds = 3.0;
	double M_Yaw = -76.0;
	double M_Rope = 1050.0;
	double M_FromYaw = -76.0;
	double M_ToYaw = -76.0;
	double M_FromRope = 1050.0;
	double M_ToRope = 1050.0;

	void StartNextMove(bool bWorks);
};

/**
 * @brief The part of the derrick on the dome of the Rotunda that turns: boom with cabin, rope and load. The post stands in the
 * mesh of the building. Only for show; every machine works it out itself.
 */
UCLASS()
class UShieldRailDerrick : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Makes the parts; call once, after this is attached. */
	void SetUp();
	void Advance(double Seconds, bool bWorks);
	/** @param Height Of the whole crane, below zero while the building comes out of the ground. */
	void SetHeight(double Height);
	void Paint(const FVector4& TeamColor) const;

private:
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Boom;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Rope;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Load;

	FShieldRailDerrickMotion M_Motion;
	double M_SwaySeconds = 0.0;

	bool GetIsValidParts() const;
	void Show() const;
};
