// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisTypes.generated.h"

/** The three landmarks. Bit masks and the names of nests and arteries use this order. */
UENUM()
enum class ECoopParisCrown : uint8
{
	Tower,
	Arc,
	Invalides
};

UENUM()
enum class ECoopParisPhase : uint8
{
	// Both headquarters and columns still come in.
	Arriving,
	// The players drain the Soviet hold.
	Crowns,
	// The hold is gone: the Soviets leave and the ground under the Tower opens.
	Breaking,
	MotherNest,
	Over
};

UENUM()
enum class ECoopParisResult : uint8
{
	Running,
	Victory,
	Defeat,
	// Something of the map could not start, so nobody can win.
	Stopped,
	HostLeft
};

UENUM()
enum class ECoopParisNestPhase : uint8
{
	Waiting,
	// The ground shakes; the nest bursts at FCoopParisNestRow::BurstAt.
	Warned,
	Alive,
	Dead
};

UENUM()
enum class ECoopParisStageState : uint8
{
	Hidden,
	Active,
	Completed,
	Failed
};

UENUM()
enum class ECoopParisMetroState : uint8
{
	// Only the radio call is known.
	Unknown,
	Found,
	Opening,
	// The door stays shut while enemies stand at it.
	Blocked,
	Freed,
	Lost
};

UENUM()
enum class ECoopParisFilm : uint8
{
	None,
	Opening,
	TurnArc,
	TurnInvalides,
	TurnTower,
	Break,
	Victory,
	DefeatSouth,
	DefeatNorth
};

/** The stages as CoopId numbers them in the stage Blueprints. */
enum class ECoopParisStage : uint8
{
	Arrival = 1,
	KeepHQs,
	ThreeCrowns,
	NestFirst,
	NestSecond,
	NestThird,
	SovietsBreak,
	MotherNest,
	LastMetro
};

namespace CoopParis
{
	inline constexpr int32 CrownCount = 3;
	inline constexpr int32 StageCount = 9;
	inline constexpr uint8 AllCrowns = 7;
	inline constexpr uint8 BothPlayers = 3;
	inline constexpr int64 MsPerSecond = 1000;
	// Percentage that nobody could read, for example because the growth keeps its health to itself.
	inline constexpr uint8 UnknownPercent = 255;

	inline uint8 Bit(const ECoopParisCrown Crown) { return static_cast<uint8>(1 << static_cast<uint8>(Crown)); }
	inline uint8 PlayerBit(const uint8 Player) { return static_cast<uint8>(1 << (Player - 1)); }
	inline ECoopParisCrown CrownAt(const int32 Index) { return static_cast<ECoopParisCrown>(Index); }

	/** @return Tower, Arc or Invalides: the last part of every tag and growth name of this landmark. */
	const TCHAR* Name(ECoopParisCrown Crown);
	/** Names of the growth seam, for example Nest_Arc. */
	FName NestId(ECoopParisCrown Crown);
	FName ArteryId(ECoopParisCrown Crown);
	FName HeartId();
	/** @return The crown whose nest or artery has this name; unset for the heart and for strangers. */
	TOptional<ECoopParisCrown> FindCrown(FName GrowthId);
	bool GetIsNest(FName GrowthId);

	// Actor tags of the map objects.
	FName CrownTag(ECoopParisCrown Crown);
	FName NestTag(ECoopParisCrown Crown);
	// Where an artery can be shot.
	FName WeakSpotTag(ECoopParisCrown Crown);
	// Waypoints from the nest to the heart, counted from 1.
	FName ArteryPointTag(ECoopParisCrown Crown, int32 Number);
	FName StartTag(uint8 Player);
	inline const FName HeartTag(TEXT("Coop.Paris.Heart"));
	inline const FName MetroTag(TEXT("Coop.Paris.Metro"));
	inline const FName SovietBaseTag(TEXT("Coop.Paris.SovietHQ"));
	// Optional: the bridge that only light vehicles may use, and the others counted from 1 with FName numbers.
	inline const FName LightBridgeTag(TEXT("Coop.Paris.Bridge.Light"));
	FName HeavyBridgeTag(int32 Number);
	inline const FName RetreatTag(TEXT("Coop.Paris.Retreat"));
}
