// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "TrackLinkPath.generated.h"

/** What an axle does in the running gear. */
UENUM(BlueprintType)
enum class ETrackAxleRole : uint8
{
	// Carries the vehicle on its spring. On a wheeled hull it stays pointed straight ahead.
	Road,
	// Sprocket, idler or another wheel that holds the track off the ground: does not move, and only pushes when ground reaches it.
	End,
	// A steered tyre on a spring, outside the track on a half-track.
	Steered,
	// Holds the upper run of the track up; never meets the ground.
	ReturnRoller
};

USTRUCT(BlueprintType)
struct FTrackAxle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	FName LeftBone;

	// The same bone as on the left for a single wheel in the middle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	FName RightBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	ETrackAxleRole Role = ETrackAxleRole::Road;

	// From the axle to the inside of the track that runs on it; for a sprocket a bit less than the tips of its teeth.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	float Radius = 40.f;
};

/**
 * @brief Describes the wheels and track of one kind of running gear, so the suspension and the track links know where the
 * axles are and how far they may move. Lengths are centimetres in the space of the mesh.
 */
USTRUCT(BlueprintType)
struct FTrackRunningGearLayout
{
	GENERATED_BODY()

	// First the wheels the lower run goes around, from the front end to the rear end; then the steered wheels; then the
	// return rollers. Wheeled layouts put Road before Steered, from front to rear within each group.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	TArray<FTrackAxle> Axles;

	// Link bones are named prefix + number, from 1 to LinksPerSide. Zero links means a wheeled layout.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	FName LeftLinkPrefix = TEXT("T_L");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	FName RightLinkPrefix = TEXT("T_R");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	int32 LinksPerSide = 96;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	float TrackThickness = 4.6f;

	// The steering lock in radians, for wheeled layouts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	float MaxSteerAngle = 0.55f;

	// How far a wheel moves up from where it stands at rest before it hits its stop.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	float MaxCompression = 16.f;

	// How far a wheel hangs down when the ground falls away; also how far the springs give under the vehicle's weight.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	float MaxDroop = 9.8f;

	// How deep the upper run hangs where two wheels that hold it are UpperRunSagSpan apart; less on shorter pieces.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Running gear")
	float UpperRunSag = 4.f;

	static constexpr float UpperRunSagSpan = 170.f;

	int32 GetNumAxles() const { return Axles.Num(); }
	bool GetIsWheeled() const { return LinksPerSide == 0; }
	/** @return Axles that can meet the ground: all but the return rollers. */
	int32 GetNumGroundAxles() const;
	/** @return Axles the lower run goes around, both ends included. */
	int32 GetNumLowerRunAxles() const;
	bool GetIsSprung(const int32 AxleIndex) const
	{
		return Axles[AxleIndex].Role == ETrackAxleRole::Road || Axles[AxleIndex].Role == ETrackAxleRole::Steered;
	}
	float GetHalfThickness() const { return TrackThickness * 0.5f; }
	/** @return Distance from an axle to the middle of the track on it; the tyre itself for a steered wheel. */
	float GetTrackRadius(int32 AxleIndex) const;
	/** @return Distance from an axle down to the outside of the track under it. */
	float GetAxleToGround(int32 AxleIndex) const;
	/** @return True when the axles are in the order the code needs and there are enough of them. */
	bool GetIsValid() const;
	/** @return The same running gear on a vehicle that is drawn larger or smaller than its mesh. */
	FTrackRunningGearLayout GetScaled(float Scale) const;
};

/** Where one link is, seen from the side: X forward, Y up. The direction points the way the links travel. */
struct FTrackLinkPose
{
	FVector2f Middle = FVector2f::ZeroVector;
	FVector2f Direction = FVector2f(1.f, 0.f);

	FQuat4f GetRotation() const;
};

/** The closed line the middle of a track follows, seen from the side, with the length up to every point. */
struct FTrackLoop
{
	TArray<FVector2f, TInlineAllocator<160>> Points;
	TArray<float, TInlineAllocator<160>> LengthAtPoint;
	float Length = 0.f;

	void Reset();
	void AddPoint(const FVector2f& Point);
	void Close();
};

namespace RTSTrackLinkPath
{
	/**
	 * @brief Lays the track around the wheels where they are now, so it bends with the ground the wheels stand on.
	 * The loop runs forward over the top, down the sprocket and back along the ground.
	 * @param Layout Sizes of the running gear.
	 * @param AxleCentres Middle of every axle in the order of the layout, suspension travel included.
	 * @param OutLoop The closed track line.
	 */
	void BuildLoop(const FTrackRunningGearLayout& Layout, TConstArrayView<FVector2f> AxleCentres, FTrackLoop& OutLoop);

	/**
	 * @brief Hangs the links on the loop as a chain: neighbours share a joint, so no gaps open where the track bends.
	 * @param Loop Closed track line.
	 * @param TravelledDistance How far the track has moved along the loop since the start.
	 * @param OutPoses One pose per link; its size is the number of links.
	 */
	void PlaceLinks(const FTrackLoop& Loop, double TravelledDistance, TArrayView<FTrackLinkPose> OutPoses);
}
