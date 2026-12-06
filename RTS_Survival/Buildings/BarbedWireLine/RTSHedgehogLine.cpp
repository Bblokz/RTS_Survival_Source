// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSHedgehogLine.h"

#include "Engine/StaticMesh.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"

namespace RTSHedgehogLinePrivate
{
	const TCHAR* const HedgehogPieceClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/Ger_Hedgehog_FieldConstruction."
		"Ger_Hedgehog_FieldConstruction_C");
	const TCHAR* const HedgehogPieceMesh = TEXT(
		"/Game/RTS_Survival/Meshes/Military/Barriers/SM_RTS_Barrier_TankTrap_Hedgehog.SM_RTS_Barrier_TankTrap_Hedgehog");
	// Centre to centre. The hedgehog's hull is about 2.3 m across, so neighbours stand about 0.7 m apart: every
	// vehicle navmesh closes that gap (the engine grows nav modifiers by the agent radius, 120 cm for the lightest).
	constexpr float HedgehogSpacing = 300.0f;
	// Seconds of building per metre of line: one hedgehog every 3 s.
	constexpr float HedgehogBuildSecondsPerMetre = 1.0f;
	// The hedgehog is 1.7 m high; it rises out of the ground from this deep.
	constexpr float HedgehogBuildStartDepth = 180.0f;
	// About half the hedgehog's footprint across the line, for units on its spot and for obstacles under it.
	constexpr float HedgehogSpotHalfDepth = 120.0f;
	constexpr float HedgehogObstacleHalfDepth = 100.0f;
	constexpr float HedgehogGroundSampleHalfDepth = 100.0f;
}

ARTSHedgehogLine::ARTSHedgehogLine()
{
	using namespace RTSHedgehogLinePrivate;
	PieceClass = TSoftClassPtr<AFieldConstruction>(FSoftObjectPath(HedgehogPieceClass));
	PieceMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(HedgehogPieceMesh));
	PieceLength = HedgehogSpacing;
	BuildSecondsPerMetre = HedgehogBuildSecondsPerMetre;
	BuildStartDepth = HedgehogBuildStartDepth;
	SpotHalfDepth = HedgehogSpotHalfDepth;
	ObstacleQueryHalfDepth = HedgehogObstacleHalfDepth;
	GroundSampleHalfDepth = HedgehogGroundSampleHalfDepth;
	// The hedgehog mesh's origin sits 0.5 m off its middle; the row would stand beside the drawn line otherwise.
	bCentrePieceMeshOnSpan = true;
	// Solid steel: a closing row is spread evenly instead of pushing its last hedgehog into the one before it.
	ClosingFit = EBarrierLineClosingFit::SpreadEvenly;
	// Steel hedgehogs cannot stand in each other: a row stops before another row or a squad's hedgehog.
	bMayStackOnOwnKind = false;
	// Crouch sockets on both sides of the row give every hedgehog cover as soon as it stands, without depending
	// on what the cover scan finds around it.
	bPiecesGiveSocketCover = true;
}
