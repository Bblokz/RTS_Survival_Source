// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** How a section comes down; sent as one byte. */
enum class ERuinFallMode : uint8
{
	// Tips over its lower edge; a section above the ground then slides off and falls free.
	Topple,
	// Its carrier is gone: falls at once and turns while it falls.
	Follow,
	// Crumbles straight down into its own foot (walls eaten by the growth).
	Slump
};

/** What the host decides about one fall; every machine makes the same fall of it. */
struct FRuinFall
{
	int32 Section = INDEX_NONE;
	ERuinFallMode Mode = ERuinFallMode::Topple;
	uint8 Yaw = 0;
	bool bWornDown = false;

	FVector GetDirection() const;
};

enum class ERuinFallStage : uint8
{
	Crack,
	Moving,
	Landed
};

/**
 * @brief The path of one falling section, a plain simulation in fixed steps so every machine sees the same fall.
 * World space, cm and seconds. The section is a box; the mesh follows the box. A wall gives way in jerks while the crack
 * runs, leans slowly and then goes fast, like any tall thing. FRuinBreakMotion takes over when it hits the ground.
 */
class FRuinFallMotion
{
public:
	/**
	 * @param LocalBounds Bounds of the section in house space.
	 * @param InHouse Transform of the house.
	 * @param InFall Mode and direction.
	 * @param InGroundZ Height of the ground where it will land.
	 * @param bOnGround Whether the section stands on the ground.
	 */
	void Start(const FBox& LocalBounds, const FTransform& InHouse, const FRuinFall& InFall, float InGroundZ, bool bOnGround);

	/** @return True in the step in which the section hits the ground. */
	bool Advance(float DeltaSeconds);

	ERuinFallStage GetStage() const { return M_Stage; }
	float GetCrackSeconds() const { return M_CrackSeconds; }
	FTransform GetPieceTransform() const;

	/** @return World box of the section where it is now. */
	FBox GetWorldBox() const;
	FVector GetCentre() const { return M_Centre; }

	/** @return Speed of a place on the section. */
	FVector GetVelocityAt(const FVector& WorldPoint) const;
	FVector GetSpin() const { return M_Axis * M_TurnSpeed; }
	FVector GetDirection() const { return M_Direction; }
	float GetGroundZ() const { return M_GroundZ; }

	/** @brief Turns a wall's fall to a side it can fall to: walls tip over their face, chimneys any way. */
	static FVector GetFallAxisDirection(const FBox& LocalBounds, const FTransform& House, const FVector& Outward,
	                                    const FVector& Wanted);

private:
	bool Step();
	void StepCrack();
	void StepTopple();
	void StepFree();
	bool GetHasHitGround() const;
	void RotateAbout(const FVector& Pivot, float Radians);

	ERuinFallStage M_Stage = ERuinFallStage::Landed;
	ERuinFallMode M_Mode = ERuinFallMode::Topple;
	FTransform M_House;
	FVector M_HalfSize = FVector::ZeroVector;
	FVector M_StartCentre = FVector::ZeroVector;
	FVector M_Centre = FVector::ZeroVector;
	FQuat M_Turn = FQuat::Identity;
	FVector M_Direction = FVector::ForwardVector;
	FVector M_Axis = FVector::RightVector;
	FVector M_Pivot = FVector::ZeroVector;
	FVector M_Velocity = FVector::ZeroVector;
	float M_TurnSpeed = 0.f;
	float M_Angle = 0.f;
	float M_GroundZ = 0.f;
	float M_CrackSeconds = 0.5f;
	float M_StageSeconds = 0.f;
	float M_Pending = 0.f;
	bool bM_OnGround = false;
};
