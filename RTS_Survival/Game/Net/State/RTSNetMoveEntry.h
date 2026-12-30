// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

/** Whether this build can read what a host sends with its wire values. */
enum class ERTSNetWireVerdict : uint8
{
	Usable,
	// The host's layout of batches, roster or world messages is another than this build's.
	OtherProtocol,
	// The box and steps give no grid: positions could not be unpacked.
	NoGrid,
	UnknownEvent, MapIds, EventMode
};

/**
 * @brief The box and steps positions are packed in, and the version of the entry layout. The host's values
 * travel to the client with the channel actor, before any batch; both sides build their grid from them, so the
 * host can fit the box to a map without the client knowing how.
 * The defaults hold any map up to 20 km across and aircraft up to 2.2 km high: 20 + 20 + 16 bits per position.
 */
struct FRTSNetWireSetup
{
	// Counted up when the layout of a batch, an entry, a roster message or a world message changes; a client
	// refuses the whole state stream of another version (ARTSNetStateChannel) and tells the host so.
	// 4: a batch of soldier entries starts with the byte of its roster generation (FRTSNetRosterGeneration).
	// 5: the reset record of the squad roster carries its roster generation (FRTSNetRosterWire, format 3).
	// 6: the keyframes of an entry after the first are written against the one before (FRTSNetMoveEntry).
	// 7: world messages carry runtime actor records (FRTSNetWorldRecordWire format 3, FRTSNetRuntimeActorWire).
	// 8: event and presentation state batches.
	// 9: a host can stop the remaining rounds of a trace burst.
	// 10: pawn presentation acknowledgements and duplicate-safe burst batches.
	// 11: event-mode negotiation and the OneShot Drop trajectory.
	// 12: Look batches carry the sending roster generation, like SoldierState.
	// 13: match admission, frozen map identities and synchronised start.
	// 14: frozen lobby setup and acknowledged player slots.
	// 15: host balance, load deadline and reciprocal release.
	// 16: orders, private owner state, allied vision and frozen return.
	// 17: host pawn owner in reliable layout and snapshot readback.
	// 18: return key agreement. 19: mission repair, film votes and bay state.
	// 22: engine-start one-shot. 23: co-op marker rows for attack columns and the runners' group.
	// 24: unit cues, and Look fields for experience, fittings, a swapped turret, racks and rounds;
	// runtime actor kinds for the cargo train and trench positions. 25: pause votes, film scenes and planned sites.
	// 26: Stock look field, facets for effects and training, wall gates, gunners and more cues.
	// 27: deployed parts in the mode byte of tracked tanks, built shield walls, runtime actor kind for rolling shields,
	// vehicle equipment in the Stock look field, bridge pick-up order and bridge refusal notice.
	// 28: the co-op status carries the shown actions of world builder triggers, with the values of variables and the place of a
	// unit; player 4 in the vision rows.
	// 29: the co-op map Paris, and the skirmish enemy Director of Shield (Rails) in the lobby and the world.
	// 30: cues for the heavy charge layer and the rail drum crane, mine plough mode, new Breakthrough weapons.
	// 31: the Purple Death in Paris: rows and state 3 with roots, spines and what the growth takes, targets for scythes,
	// quills and roots, and ruins that fall in sections.
	// 32: Crawler Merge and Gift orders and viewer-specific host and squad state.
	static constexpr uint8 CurrentProtocolVersion = 32;

	// The highest corner lies a whole number of steps from the lowest, one step short of the next power of two.
	FVector BoxMin = FVector(-1048576.0, -1048576.0, -32768.0);
	FVector BoxMax = FVector(1048574.0, 1048574.0, 229372.0);
	float StepXYCm = 2.f;
	// Coarser than along the ground: a unit's height is never judged to the centimetre.
	float StepZCm = 4.f;
	uint8 ProtocolVersion = CurrentProtocolVersion;

	/** @return False when the values give no grid (see FRTSWirePositionGrid::Init); OutGrid is unset then. */
	bool MakeGrid(FRTSWirePositionGrid& OutGrid) const
	{
		return OutGrid.Init(BoxMin, BoxMax, StepXYCm, StepZCm);
	}

	/** @return What a build of CurrentProtocolVersion makes of these values of a host. The version is judged first. */
	ERTSNetWireVerdict GetVerdict() const
	{
		if (ProtocolVersion != CurrentProtocolVersion)
		{
			return ERTSNetWireVerdict::OtherProtocol;
		}
		FRTSWirePositionGrid Grid;
		return MakeGrid(Grid) ? ERTSNetWireVerdict::Usable : ERTSNetWireVerdict::NoGrid;
	}
};

/**
 * @brief One movement entry of a state batch: whose prediction it is, then the prediction as the keyframe core
 * quantizes it. Layout: the unit id (FRTSNetUnitIdWire), then a run of bits, lowest bit of each byte first:
 * sequence 16, epoch 8, teleport 1, keyframe count less one 2, then the first keyframe: X, Y and Z in the
 * grid's bits and yaw 16. Every later keyframe is written against the one before it:
 * - 12 bits of time: the milliseconds since the keyframe before;
 * - 1 bit "near", then the position: near, the steps from the keyframe before as signed numbers of 13, 13 and
 *   10 bits (at the default steps 81 m along the ground and 20 m in height: any ground unit's way in the 4 s
 *   a prediction is long); not near, X, Y and Z in the grid's bits as in the first keyframe;
 * - 2 bits for how the yaw is written: 0 the yaw of the keyframe before (no bits), 1 the signed change in 10
 *   bits (2.8 degrees either way), 2 the yaw in 16 bits.
 * The writer takes the shortest form that says the packed values exactly, so what is read is bit for bit what
 * the first-keyframe form would have given. The run is padded with zero bits to a whole byte.
 * A unit marching straight costs 19 or 20 bytes after its id for two keyframes where the plain form took 23.
 *
 * The first keyframe has no time of its own: it is the stamp of the batch the entry travels in. The host makes
 * every prediction of a frame at that frame's stamp, so nothing is lost.
 * Two keyframes can be at most MaxKeyframeGapMs apart. An entry is never written with another time than the
 * prediction has (the host's record of what the client holds must stay exact): a prediction that does not start
 * at the batch stamp, has a longer gap or goes back in time is not written at all, and the sender keeps its
 * predictions within MaxPredictionSeconds so that this does not happen.
 */
struct FRTSNetMoveEntry
{
	// The id and a prediction of four keyframes in a grid of 31 bits per axis, with room to spare.
	static constexpr int32 MaxEntryBytes = 96;
	static constexpr int32 TimeDeltaBits = 12;
	static constexpr uint32 MaxKeyframeGapMs = (1u << TimeDeltaBits) - 1;
	// The longest prediction the sender may ask the keyframe core for: every gap then fits the 12 bits.
	static constexpr double MaxPredictionSeconds = 4.0;

	static constexpr int32 NearFlagBits = 1;
	static constexpr int32 NearBitsXY = 13;
	static constexpr int32 NearBitsZ = 10;
	static constexpr int32 YawFormBits = 2;
	static constexpr int32 YawChangeBits = 10;
	/** @return The most bits the run after the id can have, before the padding: every later keyframe in its longest form. */
	static int32 GetNumBits(int32 NumKeyframes, const FRTSWirePositionGrid& Grid);
	/** @return The most bytes an entry with this id and this many keyframes takes. An entry of one keyframe takes exactly this. */
	static int32 GetNumBytes(FRTSNetUnitId UnitId, int32 NumKeyframes, const FRTSWirePositionGrid& Grid);

	/**
	 * @brief Writes an entry. The prediction should be the one FRTSKeyframeSendRules::Commit returned: it is
	 * already in wire form, so the receiver reads the very same values.
	 * @param BatchStampMs The host stamp in the header of the batch the entry goes into.
	 * @param OutBytes Room for MaxEntryBytes.
	 * @return The bytes written; zero for an empty prediction, one with too many keyframes, one whose times
	 * cannot be written (see the struct) or a grid that was not set up.
	 */
	static int32 Write(FRTSNetUnitId UnitId, const FRTSMovePrediction& Prediction, const FRTSWirePositionGrid& Grid,
	                   uint32 BatchStampMs, uint8* OutBytes);

	/**
	 * @brief Reads the entry at the start of bytes that came off the network. Never reads past NumBytes.
	 * @param BatchStampMs The host stamp in the header of the batch: the time of the first keyframe.
	 * @param OutNumBytesRead Where the next entry starts.
	 * @return False when the bytes end inside the entry or the grid was not set up: the rest of the batch cannot
	 * be read then, because the next entry's start is not known.
	 */
	static bool TryRead(const uint8* Bytes, int32 NumBytes, const FRTSWirePositionGrid& Grid, uint32 BatchStampMs,
	                    FRTSNetUnitId& OutUnitId, FRTSMovePrediction& OutPrediction, int32& OutNumBytesRead);
};
