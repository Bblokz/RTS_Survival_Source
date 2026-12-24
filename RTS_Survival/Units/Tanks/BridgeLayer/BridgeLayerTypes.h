// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BridgeLayerTypes.generated.h"

/** Measured on the exported meshes (Exports/sturmsteg_info.json, launch_keys.json). Vehicle frame, cm, X forward, Z up. */
namespace AssaultBridgeShape
{
	inline constexpr float HingeX = 283.f;
	inline constexpr float HingeZ = 88.f;
	inline constexpr float ArmLength = 133.6f;
	inline constexpr float ArmUpDegrees = 44.7f;
	inline constexpr float ArmDownDegrees = -33.6f;
	inline constexpr float ArmTravelDegrees = 22.f;
	inline constexpr float StowedX = 37.f;
	inline constexpr float StowedZ = 168.f;
	// Where the launch heads hold the bridge, in bridge space.
	inline constexpr float HeadX = -272.f;
	inline constexpr float HeadZ = 14.f;
	inline constexpr float RamBaseX = 205.f;
	inline constexpr float RamBaseZ = 142.f;
	inline constexpr float RamEyeShare = 0.5f;
	inline constexpr float RamEyeOffset = 18.f;
	inline constexpr float BarYawAcross = 90.f;

	inline constexpr float LaunchSeconds = 8.f;
	inline constexpr float ArmMoveSeconds = 2.f;
	// Vehicle origin to bridge centre while the arm is down.
	inline constexpr float LayDistance = 666.f;
	// The heads sit under the bridge rails; they must be this far back before the arm may rise.
	inline constexpr float HeadClearance = 160.f;

	inline constexpr float HalfLength = 320.f;
	inline constexpr float TipHalfLength = 362.f;
	inline constexpr float LaneCentreY = 98.f;
	inline constexpr float HalfWidth = 131.f;
	inline constexpr float DeckBoxMinZ = 10.f;
	inline constexpr float DeckBoxMaxZ = 260.f;
	// Highest ground allowed under the middle: the lower chord hangs at 14 to 18 cm.
	inline constexpr float UndersideZ = 14.f;
}

/** Order matters: the byte is sent to the second player. */
UENUM(BlueprintType)
enum class EBridgeLayerPhase : uint8
{
	Carrying,
	DrivingToSite,
	TurningToSite,
	Launching,
	BackingOff,
	RaisingArm,
	Empty,
	DrivingToBridge,
	TurningToBridge,
	LoweringArm,
	ClosingIn,
	Recovering
};

/** Why a bridge order is refused; the byte is sent to the second player, so new reasons go to the end. */
UENUM(BlueprintType)
enum class EBridgeSiteIssue : uint8
{
	None,
	NoGround,
	BanksTooUneven,
	GapTooWide,
	ObstacleUnderBridge,
	NoWayOnOrOff,
	OutsideBridgeZone,
	// The vehicle cannot get into position.
	NoStand,
	NoBridge,
	// Units stand on the bridge that is to be picked up.
	InUse,
	Count UMETA(Hidden)
};

/** Everything a mission may change; set on the vehicle in the editor or by a mission Blueprint. */
USTRUCT(BlueprintType)
struct FAssaultBridgeMissionOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Traffic")
	bool bInfantryMayCross = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Traffic")
	bool bLightVehiclesMayCross = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Traffic")
	bool bMediumVehiclesMayCross = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Traffic")
	bool bHeavyVehiclesMayCross = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Health", meta = (ClampMin = "1"))
	float BridgeHealth = 1200.f;

	// False: nobody but the mission can remove the bridge, and shells do nothing to it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Health")
	bool bCanBeDestroyed = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Health")
	bool bKillUnitsWhenDestroyed = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Use")
	bool bCanBePickedUp = true;

	// True: only a BridgeLayZone placed in the map accepts the bridge.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Use")
	bool bOnlyInBridgeZones = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Site", meta = (ClampMin = "0"))
	float MaxBankHeightDifference = 110.f;

	// The deck is 640 long and needs 60 of firm ground at both ends.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bridge|Site", meta = (ClampMin = "0", ClampMax = "520"))
	float MaxGapWidth = 520.f;
};
