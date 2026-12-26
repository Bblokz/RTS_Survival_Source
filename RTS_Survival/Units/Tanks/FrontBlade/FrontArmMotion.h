// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/FrontParts/FrontPartMotion.h"

#include "FrontArmMotion.generated.h"

/** @brief Tags of the moving parts, the place of the lower edge and the limits of the arms. */
USTRUCT(BlueprintType)
struct FFrontArmSettings
{
	GENERATED_BODY()

	// Pivot on the hinge of the arms. The Blueprint shows the arms at rest: lowered.
	UPROPERTY(EditDefaultsOnly, Category = "Front Arms")
	FName ArmsTag = TEXT("BladeArms");

	// Optional, None without: one mesh with both cylinders, pivot on their foot at the hull, running along +X.
	UPROPERTY(EditDefaultsOnly, Category = "Front Arms")
	FName RamBarrelTag = TEXT("BladeRamBarrel");

	// Optional, None without: one mesh with both rods, attached to the arms, pivot on their eye, running along -X.
	UPROPERTY(EditDefaultsOnly, Category = "Front Arms")
	FName RamRodTag = TEXT("BladeRamRod");

	// Middle of the lower edge in vehicle space with the arms at rest: real centimetres, +Y is right.
	UPROPERTY(EditDefaultsOnly, Category = "Front Arms")
	FVector EdgeLocation = FVector(330.0, 0.0, 7.0);

	// Height of the edge above flat ground at rest.
	UPROPERTY(EditDefaultsOnly, Category = "Front Arms", meta = (ClampMin = "0", Units = "Centimeters"))
	float GroundClearance = 7.f;

	UPROPERTY(EditDefaultsOnly, Category = "Front Arms", meta = (ClampMin = "1", Units = "Degrees"))
	float MaxRaise = 11.f;

	UPROPERTY(EditDefaultsOnly, Category = "Front Arms", meta = (ClampMin = "0", Units = "Degrees"))
	float MaxDroop = 3.f;

	// While down the arms may still give way upwards this far for bumps; never more than half of MaxRaise.
	UPROPERTY(EditDefaultsOnly, Category = "Front Arms", meta = (ClampMin = "0", Units = "Degrees"))
	float MaxGroundFollow = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Front Arms", meta = (ClampMin = "1"))
	float DegreesPerSecond = 20.f;

	/** @return Highest angle that still counts as down; well below MaxRaise, so a raised part never looks lowered. */
	float GetHighestDownDegrees() const { return FMath::Min(MaxGroundFollow, 0.5f * MaxRaise); }
};

/**
 * @brief Raises, lowers and lets the arms of a blade or plough follow the ground, and points the lifting cylinders.
 * Works from the vehicle's place alone, so it also runs on a co-op guest.
 */
USTRUCT()
struct FFrontArmMotion
{
	GENERATED_BODY()

	/** @return False when the arms are missing (reported); the owner should stop ticking then. */
	bool Init(const AActor& Vehicle, const FFrontArmSettings& Settings);

	void Tick(const AActor& Vehicle, const FFrontArmSettings& Settings, float DeltaTime, bool bWantsDown);

	/** @return True while the vehicle reverses or turns on the spot: the part is up whatever the owner wants. */
	bool GetIsForcedUp() const { return bM_IsForcedUp; }

	/** @return True when the part has reached the ground. */
	bool GetIsOnGround(const FFrontArmSettings& Settings) const;

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> M_Arms;

	// Null on a part without cylinders.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_RamBarrel;

	// Null on a part without cylinders.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_RamRod;

	FFrontPartTravel M_Travel;
	FQuat M_ArmsRestRotation = FQuat::Identity;
	// From the hinge to the lower edge at rest, vehicle space: X forward, Y up.
	FVector2D M_HingeToEdge = FVector2D(1.0, 0.0);
	float M_ArmDegrees = 0.f;
	float M_WantedArmDegrees = 0.f;
	float M_SecondsToNextGroundTrace = 0.f;
	bool bM_IsForcedUp = false;

	float GetGroundArmDegrees(const AActor& Vehicle, const FFrontArmSettings& Settings) const;
	void ApplyArms(const AActor& Vehicle) const;
};
