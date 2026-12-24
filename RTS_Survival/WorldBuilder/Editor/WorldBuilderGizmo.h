// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The directions of the gizmo; for a turned object the arcs and blocks follow its own sides. */
enum class EWorldBuilderAxis : uint8
{
	North,
	East,
	Up
};

/** What a handle of the gizmo does. */
enum class EWorldBuilderGizmoPart : uint8
{
	// An arrow that moves along an axis of the map.
	Move,
	// An arc that rotates around an axis.
	Turn,
	// A block that makes one side longer.
	Stretch,
	// The block that makes everything larger.
	Scale
};

/** Which handles are shown: all of them, or only those of the key that the player holds. */
enum class EWorldBuilderGizmoMode : uint8
{
	All,
	Move,
	Turn,
	Scale
};

struct FWorldBuilderGizmoHandle
{
	EWorldBuilderGizmoPart Part = EWorldBuilderGizmoPart::Move;
	EWorldBuilderAxis Axis = EWorldBuilderAxis::North;

	bool operator==(const FWorldBuilderGizmoHandle& Other) const = default;
};

/** What the gizmo stands on, and what can be done with it. Turning around an arc's axis is always possible for Up. */
struct FWorldBuilderGizmoPose
{
	FVector Origin = FVector::ZeroVector;
	// Around which the arcs turn, by EWorldBuilderAxis: roll, pitch and yaw.
	FVector TurnAxes[3] = {FVector::ForwardVector, FVector::RightVector, FVector::UpVector};
	// Along which the blocks stretch, by EWorldBuilderAxis.
	FVector Sides[3] = {FVector::ForwardVector, FVector::RightVector, FVector::UpVector};
	bool bCanLift = false;
	bool bCanTilt = false;
	bool bCanStretch = false;
	bool bCanScale = false;
};

/**
 * @brief The arrows, arcs and blocks on what is selected. Place it every frame, ask which handle is under the mouse, then
 * Grab it and read GetMove, GetTurnDegrees or GetStretch until the mouse is released.
 */
class FWorldBuilderGizmo
{
public:
	/** Where a place in the world is on the screen, in pixels; false behind the camera. */
	using FProject = TFunction<bool(const FVector& World, FVector2D& OutScreen)>;

	/** @param Eye Of the camera: the handles keep their size on the screen. */
	void Place(const FWorldBuilderGizmoPose& Pose, const FVector& Eye);
	void Hide();
	bool GetIsShown() const { return bM_IsShown; }
	const FVector& GetOrigin() const { return M_Pose.Origin; }
	void SetMode(EWorldBuilderGizmoMode Mode);
	EWorldBuilderGizmoMode GetMode() const { return M_Mode; }
	/** @return Whether there is anything to do with the gizmo in a mode. */
	bool GetHasMode(EWorldBuilderGizmoMode Mode) const;
	/** @return The handles of the present mode; none while the gizmo is hidden. */
	TArray<FWorldBuilderGizmoHandle> GetHandles() const;

	/** An arrow along the ground that would lie behind the upward one points the other way. */
	FVector GetTip(EWorldBuilderAxis Axis) const;
	/** @return The place of a block, Stretch or Scale. */
	FVector GetBlock(const FWorldBuilderGizmoHandle& Handle) const;
	/** @return The points of an arc on the side of the camera; the whole circle while the player rotates. */
	TArray<FVector> GetArc(EWorldBuilderAxis Axis) const;

	/** Remembers the handle under the mouse, so it can be drawn brighter. */
	void Hover(const FVector2D& Mouse, const FProject& Project);
	void StopHover() { M_Hovered.Reset(); }
	const TOptional<FWorldBuilderGizmoHandle>& GetHovered() const { return M_Hovered; }

	void Grab(const FWorldBuilderGizmoHandle& Handle, const FVector& RayStart, const FVector& RayDirection);
	const FWorldBuilderGizmoHandle& GetHeld() const { return M_Held; }
	/** @return How far the mouse has pulled the held arrow since Grab, along its axis. */
	FVector GetMove(const FVector& RayStart, const FVector& RayDirection) const;
	/** @return How far the held arc has turned since Grab, right-handed around its axis. */
	double GetTurnDegrees(const FVector& RayStart, const FVector& RayDirection) const;
	/** @return How many times as long the side of the held block is since Grab. */
	double GetStretch(const FVector& RayStart, const FVector& RayDirection) const;
	/** @return How many times as large something gets by moving the mouse to the right or up, in pixels. */
	static double GetScaleFactor(const FVector2D& From, const FVector2D& To);

	static FVector GetDirection(EWorldBuilderAxis Axis);
	static FLinearColor GetColor(const FWorldBuilderGizmoHandle& Handle);
	/** @return Where along an axis through the origin the ray comes nearest to it, in cm. */
	static double FindAlong(const FVector& Origin, const FVector& Direction, const FVector& RayStart, const FVector& RayDirection);

private:
	bool GetIsTurning() const;
	/** @return The direction from the middle to the arc's own middle: over the arc's plane to the camera. */
	FVector GetArcMiddle(EWorldBuilderAxis Axis) const;
	double GetArcRadius(EWorldBuilderAxis Axis) const;
	/** @return The distance in pixels from the mouse to a handle; unset behind the camera. */
	TOptional<double> GetDistance(const FWorldBuilderGizmoHandle& Handle, const FVector2D& Mouse, const FProject& Project) const;
	double FindTurn(const FVector& RayStart, const FVector& RayDirection) const;

	bool bM_IsShown = false;
	FWorldBuilderGizmoPose M_Pose;
	EWorldBuilderGizmoMode M_Mode = EWorldBuilderGizmoMode::All;
	double M_LengthCm = 0.0;
	/** Over the ground, away from the camera: that is where the upward arrow points on the screen. */
	FVector M_AwayFromEye = FVector::ZeroVector;
	FVector M_ToEye = FVector::UpVector;
	TOptional<FWorldBuilderGizmoHandle> M_Hovered;

	// As they were at Grab; the object under the gizmo moves meanwhile.
	FWorldBuilderGizmoHandle M_Held;
	FVector M_HeldOrigin = FVector::ZeroVector;
	FVector M_HeldAxis = FVector::UpVector;
	double M_HeldAlong = 0.0;
	// For an arc: from the middle to where the mouse took it, and the way it turns there.
	FVector M_HeldArm = FVector::ForwardVector;
	FVector M_HeldWay = FVector::RightVector;
	double M_HeldRadius = 1.0;
	bool bM_IsEdgeOn = false;
	double M_HeldTurn = 0.0;
};
