// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * What kind of actor a runtime actor record is about. The kind picks the code that reads the actor's look on
 * the host and shows it on the copy, and the class family a client accepts for it: a message cannot make a
 * client spawn anything else. On the wire as one byte; never renumber.
 */
enum class ERTSNetRuntimeActorKind : uint8
{
	None = 0,
	// ABuildingExpansion: Status is EBuildingExpansionStatus, Progress the shown construction or pack-up.
	BuildingExpansion = 1,
	// AStandaloneTurret.
	StandaloneTurret = 2,
	// ADigInWall: Extra is the path of the wall mesh the host picked; Status 1 once built.
	DigInWall = 3,
	// ATeamWeaponDigInWall: Extra is the path of the wall mesh; Progress how far it has risen.
	TeamWeaponDigInWall = 4,
	// AFieldConstruction and AFieldMine: Status bit 0 is "concealed from every player but its owner".
	FieldConstruction = 5,
	// AItemsMaster: weapon, resource and supply crate pickups.
	Pickup = 6,
	// AScavengeableObject that is no remnant of a death.
	Scavengeable = 7,
	// Whatever a death left behind (FRTS_Collapse): a wreck, a ruin. Any actor class.
	Remnant = 8,
	// AAircraftWreckActor: Extra is the break-up the host started.
	AircraftWreck = 9,
	// AParachutedResourcePayload and AAirDroppedMine: Extra is the fall, replayed by the copy itself.
	FallingPayload = 10,
	// ARTSFieldTrench under construction or built: Extra is its pieces.
	FieldTrench = 11,
	// ARTSBarbedWireLine and ARTSHedgehogLine: Extra is its pieces that are planned or rising.
	BarrierLine = 12,
	// An actor that only moves and shows itself (AGliderTankDelivery): the copy follows its place.
	Follower = 13,
	// Visible cars only. Status is the run phase, Progress says whether cargo was unloaded.
	CargoTrain = 14,
	// Status is the definition. Extra identifies the trench piece and its sale quote.
	TrenchPosition = 15,
	// AStaticPreviewMesh: where a truck or field defense will stand. Extra is its mesh and preview material.
	PlannedSite = 16,
	// AWallGate an AI put up: the copy opens and shuts by itself, like the gates of the map.
	WallGate = 17,
	// ARollingShield: a shield a vehicle's crew put on the ground.
	RollingShield = 18,
	// AShieldRailNetPart: Extra is one platform or stretch of a rail base (ShieldRailWire).
	ShieldRailPart = 19,
	// APurpleDeathTarget: what weapons hit of the Purple Death. The class says which part it is.
	PurpleDeathTarget = 20,
	Count
};

/**
 * @brief What a client is told of one runtime actor: where it is, whose it is and how it looks. The ledger and copy retain a
 * full snapshot. Ordered piece updates are merged into that snapshot before it is displayed.
 */
struct FRTSNetRuntimeActorState
{
	// Whole centimetres: a building that stands is told once and never drifts.
	FIntVector LocationCm = FIntVector::ZeroValue;
	// 65536 steps to the full turn, as FRotator::CompressAxisToShort.
	uint16 Yaw = 0;
	uint16 Pitch = 0;
	uint16 Roll = 0;
	// Thousandths; (1000, 1000, 1000) is not sent.
	FIntVector ScaleMilli = FIntVector(1000, 1000, 1000);
	uint8 OwningPlayer = 0;
	// The actor is not to be seen at all: an expansion that waits for its place, a packed one.
	bool bIsHidden = false;
	// The host's actor is on its way: the copy glides to each new place instead of jumping.
	bool bIsMoving = false;
	// Meaning per kind, see ERTSNetRuntimeActorKind.
	uint8 Status = 0;
	// 0 to 255 for nothing to all of the construction, pack-up or rise the status names.
	uint8 Progress = 0;
	// Veterancy level plus one; zero for none.
	uint8 LevelPlusOne = 0;
	// Per kind; at most FRTSNetRuntimeActorWire::MaxExtraBytes.
	TArray<uint8> Extra;

	bool operator==(const FRTSNetRuntimeActorState& Other) const;
	bool operator!=(const FRTSNetRuntimeActorState& Other) const { return not(*this == Other); }
};

enum class ERTSNetRuntimeActorRecord : uint8
{
	// Class number and class path: the client loads the class in the background; spawns name it by number.
	Class = 1,
	Spawned = 2,
	State = 3,
	Removed = 4,
	// The owner of an actor of the map changed (a supply point): level, name, owner.
	MapActorOwner = 5,
	PieceChanges = 6,
	LinePart = 7
};

/** One runtime actor record as it was read; the fields a record kind does not carry keep their defaults. */
struct FRTSNetRuntimeActorRecordData
{
	ERTSNetRuntimeActorRecord Record = ERTSNetRuntimeActorRecord::Removed;
	uint32 ActorId = 0;
	ERTSNetRuntimeActorKind Kind = ERTSNetRuntimeActorKind::None;
	uint32 ClassNumber = 0;
	FString Text;
	FString LevelPackage;
	uint8 OwningPlayer = 0;
	FRTSNetRuntimeActorState State;
};

/**
 * @brief The body of a runtime actor record: what a world record of kind RuntimeActor carries
 * (FRTSNetWorldRecordWire). Byte 0 is the record kind, then:
 * - Class:    number of the class (as a length: 7 bits per byte), length and UTF-8 of its path;
 * - Spawned:  actor id, kind byte, class number, state;
 * - State:    actor id, state;
 * - PieceChanges: actor id followed by ascending (zero-based index, state) byte pairs to end of body.
 * - Removed:  actor id;
 * - MapActorOwner: length and UTF-8 of the level's package name (zero: the persistent level), length and
 *   UTF-8 of the actor name, owner byte.
 * A state is: flags byte, location (three int32, low byte first), yaw (uint16, low byte first), then by flag:
 * pitch and roll (two uint16); scale (three uint16, thousandths); owner byte; status, progress, level bytes;
 * length and bytes of the extra.
 * Actor ids start at 1 and are never used twice in a match. Pure.
 */
struct FRTSNetRuntimeActorWire
{
	static constexpr int32 MaxExtraBytes = 640;
	static constexpr int32 MaxClassPathBytes = 400;
	static constexpr int32 MaxActorNameBytes = 255;
	static constexpr int32 MaxLevelNameBytes = 400;
	// A body never grows past this: one always fits a world message.
	static constexpr int32 MaxBodyBytes = 800;
	static constexpr int32 LargestScaleMilli = 65535;

	static constexpr uint8 FlagHasPitchRoll = 0x01;
	static constexpr uint8 FlagHasScale = 0x02;
	static constexpr uint8 FlagHasOwner = 0x04;
	static constexpr uint8 FlagHasLife = 0x08;
	static constexpr uint8 FlagHasExtra = 0x10;
	static constexpr uint8 FlagIsHidden = 0x20;
	static constexpr uint8 FlagIsMoving = 0x40;
	static constexpr uint8 KnownFlags = 0x7F;

	static void AppendState(TArray<uint8>& InOutBytes, const FRTSNetRuntimeActorState& State);
	/** @return False for unknown flags, an extra over the limit or bytes that end inside the state. */
	static bool TryReadState(const uint8* Bytes, int32 NumBytes, int32& InOutOffset, FRTSNetRuntimeActorState& OutState);

	/** @return False when the path is empty or too long; OutBody is empty then. */
	static bool MakeClassBody(uint32 ClassNumber, const FString& ClassPath, TArray<uint8>& OutBody);
	static void MakeSpawnedBody(uint32 ActorId, ERTSNetRuntimeActorKind Kind, uint32 ClassNumber,
	                            const FRTSNetRuntimeActorState& State, TArray<uint8>& OutBody);
	static void MakeStateBody(uint32 ActorId, const FRTSNetRuntimeActorState& State, TArray<uint8>& OutBody);
	/**
	 * @brief Use a compact update only when every other field still matches the reliable baseline.
	 * @param ActorId Line whose layout was sent.
	 * @param Previous Last state sent to this client.
	 * @param Current Full current snapshot.
	 * @param OutBody Valid only on success.
	 * @return False when a full state is needed.
	 */
	static bool TryMakePieceChanges(uint32 ActorId, const FRTSNetRuntimeActorState& Previous,
	                                const FRTSNetRuntimeActorState& Current, TArray<uint8>& OutBody);
	/**
	 * @brief Merge a reliable change before showing a line or waiting for its class.
	 * @param Kind Determines the allowed piece states.
	 * @param Changes Index and state pairs.
	 * @param InOutLayout Last full layout, unchanged on failure.
	 * @return False for invalid pairs or a missing baseline.
	 */
	static bool ApplyPieceChanges(ERTSNetRuntimeActorKind Kind, const TArray<uint8>& Changes, TArray<uint8>& InOutLayout);
	static void MakeRemovedBody(uint32 ActorId, TArray<uint8>& OutBody);
	/** @return False when a text is too long or the name empty; OutBody is empty then. */
	static bool MakeMapActorOwnerBody(const FString& LevelPackage, const FString& ActorName, uint8 OwningPlayer,
	                                  TArray<uint8>& OutBody);

	/**
	 * @brief Reads one body that came off the network. Never reads past NumBytes.
	 * @return False for an unknown record or actor kind, actor id zero, a body with bytes left over, a text
	 * that is empty where none may be or too long, or bytes that end inside the record.
	 */
	static bool TryReadBody(const uint8* Bytes, int32 NumBytes, FRTSNetRuntimeActorRecordData& OutData);

	/** @return The state's place as the engine wants it. */
	static FTransform MakeTransform(const FRTSNetRuntimeActorState& State);
	/** @brief Writes place, facing and scale of a transform into a state; a scale outside the wire's range is clamped. */
	static void SetTransform(FRTSNetRuntimeActorState& InOutState, const FTransform& Transform);
};

/** @brief A visible car uses world coordinates because the train root never follows the locomotive. */
struct FRTSNetCargoCar
{
	uint32 Mesh = 0;
	uint32 Cargo = 0;
	FRTSNetRuntimeActorState Pose;

	void AppendTo(TArray<uint8>& Bytes) const;
	static bool Decode(const TArray<uint8>& Bytes, TArray<FRTSNetCargoCar>& Cars);
};

namespace RTSNetGlider
{
	constexpr uint8 Skidding = 1;
	constexpr uint8 Cable = 2;
	constexpr uint8 Tug = 4;

	/** @brief Keep the detached tug and skid surface independent of the glider root.
	 * @param State Follower snapshot with phase flags.
	 * @param TugPose Only present after release while the tug is visible.
	 * @param Touchdown Surface to sample during a skid.
	 * @return False for missing or unexpected poses.
	 */
	bool Decode(const FRTSNetRuntimeActorState& State, FTransform& TugPose, FVector& Touchdown);
}

/** @brief A position belongs to the selectable trench piece. Only its owner needs the refund preview. */
struct FRTSNetPositionLink
{
	uint32 Line = 0;
	int32 Piece = INDEX_NONE;
	TMap<uint8, int32> Paid;

	void Write(TArray<uint8>& Bytes) const;
	bool Read(const TArray<uint8>& Bytes);
};
