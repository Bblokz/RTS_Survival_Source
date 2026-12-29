// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

/** Why a section of wall comes off; decides how its pieces move. */
enum class EWallFallKind : uint8
{
	// Shot loose: cracks, sags, then drops piece by piece from the bottom up.
	Loose,
	// The wall over a tank's hull: drops at once and slides off the hull.
	Overhead,
	// In front of a tank's hull: shoved along with it, tipping forward.
	Pushed,
	// A whole wall, or all of it above a stump: leans over as one and breaks up on the way down.
	Toppled
};

/** A tank under or behind a falling section, as an upright box that turns with the hull. */
struct FWallFallHull
{
	FVector Centre = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;
	FVector HalfSize = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
};

/** A piece that struck something in this step. */
struct FWallFallHit
{
	int32 Piece = INDEX_NONE;
	// On a tank instead of on the ground.
	bool bOnHull = false;
	// It stood on its edge and has now slammed down flat.
	bool bIsSlam = false;
	// Downward speed at contact, or falling edge speed for a slam, in cm/s.
	float Speed = 0.f;
};

/**
 * @brief The paths of the pieces of one section of wall that comes off. Fixed steps and a seeded stream; a plain picture,
 * nothing collides with it. World space, cm and seconds.
 */
class FWallSectionFallMotion
{
public:
	struct FSetup
	{
		EWallFallKind Kind = EWallFallKind::Loose;
		// Transform of the wall mesh.
		FTransform Wall;
		// Way the wall falls; level.
		FVector Direction = FVector::ForwardVector;
		// Speed of the hull that pushes (Pushed).
		FVector PushVelocity = FVector::ZeroVector;
		// Seconds between the first crack and the first piece that goes.
		float CrackSeconds = 0.4f;
		int32 Seed = 0;
	};

	/**
	 * @param Pieces Boxes of the pieces in the space of the wall mesh.
	 * @param GroundZ Ground height under each piece.
	 * @param Setup How it falls.
	 */
	void Start(TConstArrayView<FBox> Pieces, TConstArrayView<float> GroundZ, const FSetup& Setup);

	/**
	 * @param DeltaSeconds Frame time.
	 * @param Hulls Tanks near the section, where they are now.
	 * @param OutHits Receives the pieces that struck something.
	 */
	void Advance(float DeltaSeconds, TConstArrayView<FWallFallHull> Hulls, TArray<FWallFallHit>& OutHits);

	int32 Num() const { return M_Pieces.Num(); }
	/** @return Transform for a copy of the whole wall mesh of which only this piece is drawn. */
	FTransform GetMeshTransform(int32 Piece) const;
	FBox GetWorldBox(int32 Piece) const;
	float GetGroundZ(const int32 Piece) const { return M_Pieces[Piece].GroundZ; }
	bool GetHasLanded(const int32 Piece) const { return M_Pieces[Piece].LandedAt >= 0.f; }
	bool GetIsMoving(const int32 Piece) const { return M_Pieces[Piece].bIsLoose && not GetHasLanded(Piece); }
	/** @return True from the moment the rubble takes over. */
	bool GetIsSinking(int32 Piece) const;
	bool GetIsGone(int32 Piece) const;
	bool GetIsCracking() const { return M_Seconds < M_CrackSeconds; }
	bool GetIsDone() const;

private:
	struct FPiece
	{
		FVector HalfSize = FVector::ZeroVector;
		FVector LocalCentre = FVector::ZeroVector;
		FVector Centre = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FVector Velocity = FVector::ZeroVector;
		FVector Spin = FVector::ZeroVector;
		float GroundZ = 0.f;
		// When it goes (Toppled: the lean at which it leaves the others, radians).
		float ReleaseAt = 0.f;
		float LandedAt = -1.f;
		float LieSeconds = 1.f;
		// Speed with which a piece on its edge falls flat, radians per second.
		float FlattenSpeed = 0.f;
		float SinkDepth = 0.f;
		bool bIsLoose = false;
		bool bIsFlat = false;
		bool bHasHitHull = false;
		// How much of its foot has broken off on a tank, in cm.
		double Crumbled = 0.;

		FBox GetBox() const;
	};

	void Step(TConstArrayView<FWallFallHull> Hulls, TArray<FWallFallHit>& OutHits);
	void StepTopple();
	void Release(FPiece& Piece);
	void StepFlying(int32 Index, TConstArrayView<FWallFallHull> Hulls, TArray<FWallFallHit>& OutHits);
	struct FHullContact
	{
		FVector Point = FVector::ZeroVector;
		// Way out of the tank.
		FVector Normal = FVector::UpVector;
		double Depth = 0.;
		// To the nearer side of the tank.
		FVector Side = FVector::ZeroVector;
	};

	static void PushAhead(FPiece& Piece, const FWallFallHull& Hull);
	/** @return False when the piece, as it is turned now, does not touch the tank. */
	static bool GetHullContact(const FPiece& Piece, const FWallFallHull& Hull, FHullContact& OutContact);
	/**
	 * @brief Breaks the lower end of a piece away, so that it does not balance on a tank. The picture stays where it is:
	 * only the box gets shorter, and the broken end is inside the tank.
	 * @return How much went, in cm.
	 */
	double CrumbleFoot(FPiece& Piece, double Wanted) const;
	/** @brief Pushes a piece ahead of the tank, or lets it strike the tank, tip over its edge and slide off its roof. */
	void KeepOffHull(int32 Index, const FWallFallHull& Hull, TArray<FWallFallHit>& OutHits);
	void StepLying(int32 Index, TArray<FWallFallHit>& OutHits);

	TArray<FPiece> M_Pieces;
	EWallFallKind M_Kind = EWallFallKind::Loose;
	FRandomStream M_Random;
	FVector M_Scale = FVector::OneVector;
	FVector M_Direction = FVector::ForwardVector;
	FVector M_Axis = FVector::RightVector;
	FVector M_PushVelocity = FVector::ZeroVector;
	// Toppled: the foot everything turns about.
	FVector M_Pivot = FVector::ZeroVector;
	float M_Height = 100.f;
	float M_Lean = 0.f;
	float M_LeanSpeed = 0.f;
	float M_CrackSeconds = 0.f;
	float M_Seconds = 0.f;
	float M_Pending = 0.f;
};
