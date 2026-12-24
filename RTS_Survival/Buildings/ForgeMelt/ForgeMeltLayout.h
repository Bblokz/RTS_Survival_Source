// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltNetwork.h"
#include "ForgeMeltTypes.h"

/** @brief What a piece shows of the state of its channel; the actor changes these without a new layout. */
enum class EForgeMeltMotion : uint8
{
	None,
	// Metal in a channel, from FlowStart to FlowEnd along it.
	Melt,
	// Metal in a pool: shown when the node is fed.
	PoolMelt,
	GateLeaf,
	Basin,
	BasinMelt,
	Ram,
	Pour
};

/** @brief One mesh of the channels. Bent pieces are given by their two ends instead of a transform. */
struct FForgeMeltPiece
{
	EForgeMeltPieceType Type = EForgeMeltPieceType::Trough_400;
	EForgeMeltLook Look = EForgeMeltLook::Built;
	EForgeMeltMotion Motion = EForgeMeltMotion::None;
	bool bIsBent = false;

	// Moving pieces: where they are at rest.
	FTransform Transform = FTransform::Identity;

	FVector Start = FVector::ZeroVector;
	FVector StartTangent = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FVector EndTangent = FVector::ZeroVector;

	int32 ChannelId = INDEX_NONE;
	int32 NodeId = INDEX_NONE;
	int32 StepIndex = INDEX_NONE;
	double FlowStart = 0.0;
	double FlowEnd = 0.0;
	// Stairs: rise of one step.
	double StepRise = 0.0;

	/** @return The same number for the same piece in the same place, to a tenth of a centimetre. */
	uint64 GetKey() const;
};

/** @brief Where the moving parts of one step are at a moment. */
struct FForgeMeltStepPose
{
	double Lift = 0.0;
	double TiltDegrees = 0.0;
	// 0 empty, 1 full.
	double Fill = 0.0;
	bool bIsPouring = false;
};

namespace ForgeMeltLayout
{
	/** @brief All pieces of a network. The same network always gives the same list, and a change only changes pieces near it. */
	TArray<FForgeMeltPiece> MakeLayout(const FForgeMeltNetwork& Network);
	/** @brief The pieces of a line that cannot be laid, with the parts that are to blame marked refused. */
	TArray<FForgeMeltPiece> MakeRefusedLayout(const FForgeMeltPlan& Plan);
	/** @param Seconds Time since the stair started. Even and odd steps take turns. */
	FForgeMeltStepPose GetStepPose(int32 StepIndex, double StepRise, double Seconds);
	/** @return Where a moving stair piece is in a pose. */
	FTransform GetPosedTransform(const FForgeMeltPiece& Piece, const FForgeMeltStepPose& Pose);
}
