// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailCurve.h"
#include "ShieldRailTypes.h"

/** @brief A point where stretches end or meet: a dead end, a joint, a corner of a loop or a junction. */
struct FShieldRailNode
{
	int32 Id = INDEX_NONE;
	FVector Location = FVector::ZeroVector;
};

/** @brief A part of a track with its own ground, such as a vehicle crossing. Distances run along the whole track. */
struct FShieldRailTrackRange
{
	EShieldRailRangeKind Kind = EShieldRailRangeKind::Paved;
	double StartDistance = 0.0;
	double EndDistance = 0.0;
};

/**
 * @brief One track as it was laid. Joins split it in more stretches, but everything that has to stay in place then is
 * measured along the track itself: where sleepers lie, which sections are cut, what is paved.
 */
struct FShieldRailTrack
{
	int32 Id = INDEX_NONE;
	double Length = 0.0;
	// Added to a distance along the track to place sleepers and pieces, so they run on from the track it continues.
	double Phase = 0.0;
	EShieldRailTrackSource Source = EShieldRailTrackSource::HandLaid;
	bool bIsBuilt = false;
	// Repairable sections that are cut, sorted.
	TArray<int32> CutSections;
	TArray<FShieldRailTrackRange> Ranges;

	int32 GetSectionCount() const;
	/** @return The length of one repairable section; about 800, so that whole sections fill the track. */
	double GetSectionLength() const { return Length / GetSectionCount(); }
};

/** @brief A part of one track between two nodes. */
struct FShieldRailStretch
{
	int32 Id = INDEX_NONE;
	int32 TrackId = INDEX_NONE;
	// Where the stretch starts, along its track.
	double TrackStart = 0.0;
	int32 StartNodeId = INDEX_NONE;
	int32 EndNodeId = INDEX_NONE;
	FShieldRailCurve Curve;
};

/** @brief One end of a stretch. */
struct FShieldRailStretchEnd
{
	int32 StretchId = INDEX_NONE;
	bool bAtStart = true;

	bool operator==(const FShieldRailStretchEnd& Other) const
	{
		return StretchId == Other.StretchId && bAtStart == Other.bAtStart;
	}
};

/** @brief The platform's hold on the network: it has a route when one of its nodes has. */
struct FShieldRailAnchor
{
	int32 RegionId = INDEX_NONE;
	bool bIsHQ = false;
	TArray<int32> NodeIds;
};

enum class EShieldRailJoinKind : uint8
{
	// Ends in the open, with a buffer stop.
	Free,
	// On an existing node, such as an open end.
	Node,
	// Somewhere along a track, which is split there.
	Track
};

enum class EShieldRailCutRule : uint8
{
	ClosesRoute,
	// For planning: a cut can be repaired, so it is no reason to lay other track.
	Ignored
};

/** @brief What one end of a new track is joined to. */
struct FShieldRailJoin
{
	EShieldRailJoinKind Kind = EShieldRailJoinKind::Free;
	int32 NodeId = INDEX_NONE;
	int32 TrackId = INDEX_NONE;
	double TrackDistance = 0.0;

	static FShieldRailJoin MakeNode(int32 InNodeId);
	static FShieldRailJoin MakeTrack(int32 InTrackId, double InTrackDistance);
	bool GetIsJoined() const { return Kind != EShieldRailJoinKind::Free; }
};

/** @brief How a curve is added to the network as a track. */
struct FShieldRailNewTrack
{
	EShieldRailTrackSource Source = EShieldRailTrackSource::HandLaid;
	bool bIsBuilt = false;
	FShieldRailJoin StartJoin;
	FShieldRailJoin EndJoin;
	// The loop generator accepts a bend that is too tight over a loop that is not closed, and very short pieces.
	bool bAllowsTightBends = false;
};

/**
 * @brief The railway as plain data: nodes, stretches between them, and the tracks they are parts of.
 * Copy it to try a change for a preview, and copy it over the real one when the change is paid for. All arrays are sorted
 * by id and ids are never used again, so a host can send it as it is.
 */
class FShieldRailNetwork
{
public:
	const TArray<FShieldRailNode>& GetNodes() const { return M_Nodes; }
	const TArray<FShieldRailStretch>& GetStretches() const { return M_Stretches; }
	const TArray<FShieldRailTrack>& GetTracks() const { return M_Tracks; }
	const TArray<FShieldRailAnchor>& GetAnchors() const { return M_Anchors; }

	const FShieldRailNode* FindNode(int32 NodeId) const;
	const FShieldRailStretch* FindStretch(int32 StretchId) const;
	const FShieldRailTrack* FindTrack(int32 TrackId) const;
	/** @return The stretch that holds a distance along a track; null where that part of the track is gone. */
	const FShieldRailStretch* FindStretchOnTrack(int32 TrackId, double TrackDistance) const;
	/** @return The stretch ends at a node, by stretch id. */
	TArray<FShieldRailStretchEnd> GetEndsAtNode(int32 NodeId) const;
	/** @return The yaw at which a stretch leaves the node at one of its ends. */
	double GetOutwardYaw(const FShieldRailStretchEnd& End) const;
	/**
	 * @brief Whether a passing track goes straight over another track at a node. No car can turn there from one to the
	 * other, so it takes no room and may lie in the middle of the bends of a junction.
	 * @param Ends All stretch ends at the node.
	 */
	bool GetIsPlainCrossing(const TArray<FShieldRailStretchEnd>& Ends) const;
	bool GetIsPassing(int32 StretchId) const;
	/** @return Height of the track where a join is; the fallback for a free end. */
	double GetJoinHeight(const FShieldRailJoin& Join, double Fallback) const;

	/**
	 * @brief Adds a curve as a track: joins its ends, and makes a junction wherever it crosses other track.
	 * Nothing changes when it is refused.
	 * @param Curve The centre line, with its height profile.
	 * @param NewTrack What its ends join and who laid it.
	 * @param OutTrackId The new track, when it was added.
	 * @return None, or why it cannot be added.
	 */
	EShieldRailRefusal AddTrack(const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, int32& OutTrackId);

	/** Removes all of a track. Junctions that are left with one line become plain track again. */
	void RemoveTrack(int32 TrackId);
	/** Removes one repairable section, as when it is sold by the piece. */
	void RemoveSection(int32 TrackId, int32 SectionIndex);
	/** @param bMergeLeftovers Off keeps the nodes, for a caller that adds other track there. */
	void RemoveStretch(int32 StretchId, bool bMergeLeftovers = true);
	/** Splits a track at a distance along it. @return The node there. */
	int32 SplitTrack(int32 TrackId, double TrackDistance);
	/** Makes one stretch again of two parts of a track that nothing else joins between. */
	void MergeSplitTracks();

	void SetTrackBuilt(int32 TrackId, bool bIsBuilt);
	void SetTrackRanges(int32 TrackId, const TArray<FShieldRailTrackRange>& Ranges);
	void SetSectionCut(int32 TrackId, int32 SectionIndex, bool bIsCut);
	int32 GetSectionAt(int32 TrackId, double TrackDistance) const;
	/** @return The cut parts of a stretch, along the stretch: X from, Y to. */
	TArray<FVector2D> GetCutsOnStretch(const FShieldRailStretch& Stretch) const;

	/** Tells which nodes belong to which platform; the HQ's nodes are where every route has to end. */
	void SetAnchors(const TArray<FShieldRailAnchor>& Anchors) { M_Anchors = Anchors; }
	/**
	 * What the loops were planned round. They keep to it, so that built track does not move when a rock is blown up or a
	 * wreck comes to lie beside it.
	 */
	void SetLoopObstacles(TArray<FShieldRailObstacle> Obstacles)
	{
		M_LoopObstacles = MakeShared<const TArray<FShieldRailObstacle>>(MoveTemp(Obstacles));
	}
	const TArray<FShieldRailObstacle>* GetLoopObstacles() const { return M_LoopObstacles.Get(); }

	/** @return All nodes with a route to one of the given nodes, those included, sorted. */
	TArray<int32> GetNodesReachableFrom(
		const TArray<int32>& NodeIds, EShieldRailCutRule CutRule = EShieldRailCutRule::ClosesRoute) const;
	TArray<int32> GetNodesLinkedToHQ() const;
	bool GetIsRegionLinkedToHQ(int32 RegionId) const;
	/** @return How many routes a region has to the HQ that share no track, counted up to a limit. */
	int32 GetRouteCountToHQ(int32 RegionId, int32 LargestCount) const;
	/** @return The nodes whose last route to the HQ runs over a section. */
	TArray<int32> GetNodesThatLoseHQ(int32 TrackId, int32 SectionIndex) const;
	/** @return The regions whose last route to the HQ runs over a section. */
	TArray<int32> GetRegionsThatLoseHQ(int32 TrackId, int32 SectionIndex) const;

	/** Puts a network that came from another machine in place, as it is. */
	void Restore(TArray<FShieldRailNode> Nodes, TArray<FShieldRailStretch> Stretches, TArray<FShieldRailTrack> Tracks);

private:
	int32 M_NextId = 1;
	TArray<FShieldRailNode> M_Nodes;
	TArray<FShieldRailStretch> M_Stretches;
	TArray<FShieldRailTrack> M_Tracks;
	TArray<FShieldRailAnchor> M_Anchors;
	// Shared, because the network is copied for every try.
	TSharedPtr<const TArray<FShieldRailObstacle>> M_LoopObstacles;

	// A meeting of a new curve with existing track, before that track is split.
	struct FPlannedCrossing
	{
		double CurveDistance = 0.0;
		int32 TrackId = INDEX_NONE;
		double TrackDistance = 0.0;
		double Height = 0.0;
	};

	int32 AddNode(const FVector& Location);
	int32 SplitStretch(int32 StretchId, double Distance);
	int32 ResolveJoin(const FShieldRailJoin& Join, const FVector& Location);
	// Where the pieces of a dead end would go on; unset when the node is not a dead end.
	TOptional<double> GetPieceDistanceAtDeadEnd(int32 NodeId) const;
	double GetPhaseForNewTrack(const FShieldRailNewTrack& NewTrack, double Length) const;
	EShieldRailRefusal FindCrossings(
		const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, TArray<FPlannedCrossing>& OutCrossings) const;
	EShieldRailRefusal CheckSpacing(
		const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, const TArray<FPlannedCrossing>& Crossings) const;
	EShieldRailRefusal PinCurveHeights(
		const FShieldRailNewTrack& NewTrack, const TArray<FPlannedCrossing>& Crossings, FShieldRailCurve& InOutCurve) const;
	EShieldRailRefusal CheckNodeAngles(int32 NodeId) const;
	EShieldRailRefusal CheckJunctions(const TArray<int32>& NodeIds) const;
	EShieldRailRefusal InsertTrack(
		const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, const TArray<FPlannedCrossing>& Crossings,
		int32& OutTrackId);
	void CleanNode(int32 NodeId);
	void RemoveNode(int32 NodeId);
	/**
	 * @brief Every node of a stretch as routes see it. The passing track of a plain crossing gets a node of its own there,
	 * because nobody can turn onto it.
	 */
	struct FRouteEnds
	{
		int32 StretchIndex = INDEX_NONE;
		int32 StartNodeId = INDEX_NONE;
		int32 EndNodeId = INDEX_NONE;
	};
	/** @return The ends of all stretches that routes may use; a node made for a passing track has a negative id. */
	TArray<FRouteEnds> GetRouteEnds(EShieldRailCutRule CutRule) const;
	/** @return Whether a cut on the stretch stops cars. */
	bool GetIsStretchClosed(const FShieldRailStretch& Stretch) const;
	bool GetIsAnyNodeInRegion(const TArray<int32>& SortedNodeIds, int32 RegionId) const;
};
