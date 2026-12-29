// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "TowedCarriageData.generated.h"

class USkeletalMesh;

/** What a pair of wheels does on the road. */
UENUM(BlueprintType)
enum class ETowedAxleRole : uint8
{
	// A plain axle fixed under the gun.
	Fixed,
	// The front axle of a four-wheeled wagon: its wheels turn with the drawbar.
	Steered,
	// Small rollers of a tracked carriage: they turn, but the track around them keeps them in place.
	Roller
};

/** One pair of wheels. Everything is measured in mesh space with the trails packed, which is not always the reference pose. */
USTRUCT(BlueprintType)
struct FTowedCarriageAxle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	FName LeftBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	FName RightBone;

	// Middle of the wheels in mesh space. The bones of several guns sit beside the middle of their wheels.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	FVector LeftCentre = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	FVector RightCentre = FVector::ZeroVector;

	// Where the bones stand in that pose; the wheels are turned about their middle from there.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	FTransform LeftBonePose;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	FTransform RightBonePose;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	float Radius = 0.f;

	// What lies between the wheel and the ground: the thickness of a track, 0 for a tyre.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	float TrackThickness = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	ETowedAxleRole Role = ETowedAxleRole::Fixed;

	// Off for wheels that never touch level ground, such as the upper rollers of a track.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Axle")
	bool bCarriesWeight = true;
};

/** Sizes of a towed gun in mesh space with its trails closed. */
USTRUCT(BlueprintType)
struct FTowedCarriageLayout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	TArray<FTowedCarriageAxle> Axles;

	// The point that hangs on the hook of the truck, with the trails packed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	FVector TowEye = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	FVector CentreOfMass = FVector::ZeroVector;

	// Box the weight is spread over; decides how slowly the gun starts to swing and lean.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	FVector HullSize = FVector::ZeroVector;

	// How far the tow eye may go up and down on the hook: 0 for a gun on one axle, which leans on the hook. A gun on four
	// wheels carries itself, and its drawbar only pulls.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	float DrawbarPlay = 0.f;

	/** @return Whether a gun can be towed with these numbers; the reason goes to OutProblem. */
	bool GetIsValid(FString& OutProblem) const;
	FTowedCarriageLayout GetScaled(float Scale) const;
};

/** How the gun rides. Nothing here depends on its weight, so the same numbers give light and heavy guns the same ride. */
USTRUCT(BlueprintType)
struct FTowedCarriageTuning
{
	GENERATED_BODY()

	// Bounces per second on the tyres and axle springs.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float SpringFrequencyHz = 2.6f;

	// 1 stops a bounce at once, lower lets it swing on.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float SpringDamping = 0.8f;

	// How far a wheel is pressed up (cm) before it meets its stop.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float MaxCompression = 9.f;

	// How far a wheel may drop (cm) to stay on the ground.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float MaxDroop = 7.f;

	// Grip of the tyres against sliding sideways, as a part of the load on them.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float SidewaysGrip = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float RollingResistance = 0.03f;

	// The trail meets the back of the truck at this angle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float MaxYawDegrees = 65.f;

	// The same up and down. A gun that hangs straight down from its hook would swing round and land upside down.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float MaxPitchDegrees = 50.f;

	// The gun never leans further than this from the ground it stands on, so it cannot turn over.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float MaxLeanDegrees = 28.f;

	// A trailer that is pushed back folds up against the truck. The crew keeps it straight: part of the angle taken out
	// per metre driven backwards.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float ReverseStraightening = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride")
	float MaxSteerDegrees = 40.f;
};

/**
 * @brief Lives on the mesh of a gun and describes its wheels and tow eye. Guns with this mesh roll on their own wheels,
 * on the hook as well as pushed by their crew; guns without it keep the old sway.
 * @note See Source/Tools/TowFleet/GUIDE.md for how to measure a gun.
 */
UCLASS(BlueprintType, EditInlineNew)
class RTS_SURVIVAL_API UTowedCarriageData : public UAssetUserData
{
	GENERATED_BODY()

public:
	/** @return The carriage of the mesh, or null when the mesh has none. */
	static const UTowedCarriageData* FindOn(const USkeletalMesh* Mesh);

	// For a gun without wheels: a mesh with wheels, and with this data on it, that is only there while the gun is towed. The
	// other fields are not used then.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	TObjectPtr<USkeletalMesh> TravelCarriage = nullptr;

	// How high (cm) the gun stands on that mesh.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	float HeightOnTravelCarriage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	FTowedCarriageLayout Layout;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carriage")
	FTowedCarriageTuning Tuning;
};
