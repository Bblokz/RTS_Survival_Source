// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltRoute.h"
#include "ForgeMeltTypes.h"

/** @brief A point where channels start, meet or end. Z of the location is the bed level. */
struct FForgeMeltNode
{
	int32 Id = INDEX_NONE;
	EForgeMeltNodeKind Kind = EForgeMeltNodeKind::Pool;
	FVector Location = FVector::ZeroVector;
	double Ground = 0.0;
	// Tap: the direction the metal leaves it, in radians.
	double Yaw = 0.0;
	bool bIsBuilt = false;
};

/** @brief A channel between two nodes, downstream from start to end. */
struct FForgeMeltChannel
{
	int32 Id = INDEX_NONE;
	EForgeMeltChannelKind Kind = EForgeMeltChannelKind::Flow;
	int32 StartNodeId = INDEX_NONE;
	int32 EndNodeId = INDEX_NONE;
	FForgeMeltCurve Curve;
	TArray<FForgeMeltKnot> Knots;
	bool bIsBuilt = false;
	// The gate where the channel leaves its start pool.
	bool bIsGateOpen = true;
	// Centres of the lids, as distances along the channel, sorted.
	TArray<double> LidCentres;
	// Destroyed repairable sections of a flow channel, or destroyed steps of a stair; sorted.
	TArray<int32> BrokenParts;
	int32 StepCount = 0;
	bool bIsPumpBroken = false;

	double GetLength() const { return Curve.GetLength(); }
	/** @return Sections of a flow channel, steps of a stair. */
	int32 GetPartCount() const;
	/** @return From and to of a part along the channel. */
	FVector2D GetPartRange(int32 PartIndex) const;
	int32 GetPartAt(double Distance) const;
	FVector GetLocation(double Distance) const;
	/** @return How far metal can run along it: its length, or the start of its first broken part. Zero behind a closed gate or a broken pump. */
	double GetOpenLength() const;
};

/** @brief A line that is being placed: everything a preview needs. */
struct FForgeMeltPlan;

/**
 * @brief The channels as plain data: a tree of nodes and channels under one tap.
 * Copy it to try a change for a preview, and copy it over the real one when the change is paid for. Arrays are sorted by id
 * and ids are never used again, so a host can send it as it is.
 */
class FForgeMeltNetwork
{
public:
	/** Starts a new tree. @return The tap's node. */
	int32 SetTap(const FVector& BedLocation, double Yaw, double Ground);

	const TArray<FForgeMeltNode>& GetNodes() const { return M_Nodes; }
	const TArray<FForgeMeltChannel>& GetChannels() const { return M_Channels; }
	const FForgeMeltNode* FindNode(int32 NodeId) const;
	const FForgeMeltChannel* FindChannel(int32 ChannelId) const;
	/** @return The channel that ends at a node; null for the tap. */
	const FForgeMeltChannel* FindChannelInto(int32 NodeId) const;
	TArray<int32> GetChannelsFrom(int32 NodeId) const;
	/** @return Yaws in radians, pointing away from the node, of all channels at it. */
	TArray<double> GetArmYaws(int32 NodeId) const;

	/** Splits a flow channel and puts a pool there. Broken parts, lids and gates stay where they are. @return The pool, or none when there is no room. */
	int32 InsertPool(int32 ChannelId, double Distance);
	/**
	 * @brief Adds a planned route that starts at a node, with a pool between its parts.
	 * An open end it starts from becomes a pool.
	 * @param EndKind What the last part ends in: an open end or a mould.
	 * @param OutChannelIds The new channels, downstream.
	 */
	EForgeMeltRefusal AddRoute(
		int32 StartNodeId, const FForgeMeltRoute& Route, EForgeMeltNodeKind EndKind, TArray<int32>& OutChannelIds);
	/** Removes a channel and everything downstream of it. */
	void RemoveChannel(int32 ChannelId);

	void SetAllBuilt();
	void SetChannelBuilt(int32 ChannelId, bool bIsBuilt);
	void SetGateOpen(int32 ChannelId, bool bIsOpen);
	void SetLids(int32 ChannelId, const TArray<double>& Centres);
	void SetPartBroken(int32 ChannelId, int32 PartIndex, bool bIsBroken);
	void SetPumpBroken(int32 ChannelId, bool bIsBroken);

	/** @return The nodes that metal can reach from the tap, sorted. */
	TArray<int32> GetFedNodes() const;
	/** @return Built channels and nodes nearest to a point, for clicking and damage: channel id, and the distance along it. */
	int32 FindNearestChannel(const FVector2D& Point, double& OutDistance, double& OutGap) const;

private:
	int32 M_NextId = 1;
	TArray<FForgeMeltNode> M_Nodes;
	TArray<FForgeMeltChannel> M_Channels;

	FForgeMeltNode* FindNodeMutable(int32 NodeId);
	FForgeMeltChannel* FindChannelMutable(int32 ChannelId);
};

struct FForgeMeltPlan
{
	EForgeMeltRefusal Refusal = EForgeMeltRefusal::None;
	// The line as it was smoothed, and its route, also when it is refused.
	FForgeMeltCurve Curve;
	FForgeMeltRoute Route;
	// The network with the line in it, planned, only when it is not refused.
	FForgeMeltNetwork Network;
	TArray<int32> NewChannelIds;
	FForgeMeltAmounts Amounts;
	// The line would close the last way through somewhere and no lid can help. A warning; it can still be laid.
	bool bClosesLastWay = false;
	// Where that is, on the ground plan.
	FVector2D ClosedWayLocation = FVector2D::ZeroVector;

	bool GetIsAllowed() const { return Refusal == EForgeMeltRefusal::None; }
};

namespace ForgeMeltPlanner
{
	/**
	 * @brief Everything for a line drawn by the player: starts it on the tap, a pool or a channel near its first point, finds its
	 * route, tries it in a copy of the network, and adds lids (ForgeMeltCrossings).
	 * @param Network The network as it is.
	 * @param Points The drawn line, in the direction of the metal.
	 * @param Terrain Ground, roads and blocked areas.
	 * @param EndKind An open end or a mould.
	 * @param SnapDistance How far from the network the start still joins it.
	 */
	FForgeMeltPlan PlanLine(
		const FForgeMeltNetwork& Network, const TArray<FVector2D>& Points, const FForgeMeltTerrain& Terrain,
		EForgeMeltNodeKind EndKind, double SnapDistance);
}
