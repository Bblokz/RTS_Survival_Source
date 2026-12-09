// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"

/**
 * @brief What one kind of trench position (ARTSTrenchModification) is made of: which pit turret is its gun, what it
 * stands on and where the soldier who works it stands. One row per EBuildingExpansionType trench position type.
 */
struct FTrenchModificationDefinition
{
	EBuildingExpansionType Type = EBuildingExpansionType::BXT_Invalid;
	// The kit whose trenches the enemy AI sets this position into; the player may set his onto any of his trenches.
	EFieldTrenchKit Kit = EFieldTrenchKit::German;
	// Soft class path of the embedded turret Blueprint that is the gun; null for a position without a gun.
	const TCHAR* TurretClassPath = nullptr;
	// Soft object path of the static mesh the gun stands on (post, platform or scope).
	const TCHAR* PillarMeshPath = nullptr;
	const TCHAR* OperatorIconPath = nullptr;
	// The loop the soldier holds while he works the position: hands on the grips, eyes on the scope.
	const TCHAR* OperatorAnimationPath = nullptr;
	// Played once when the gun fires, unless a shot or a reload still plays; null for no reaction to a shot.
	const TCHAR* OperatorFireAnimationPath = nullptr;
	// Played once per reload, stretched to the reload time; null leaves him in his loop while the gun reloads.
	const TCHAR* OperatorReloadAnimationPath = nullptr;
	// How high the turret actor's origin lies above the trench floor, so the barrel clears the trench rim.
	float TurretHeightAboveFloor = 0.0f;
	// How large the whole turret is drawn, for a rig whose gun is modelled larger than a soldier can hold; 1 leaves it.
	float TurretScale = 1.0f;
	// How far behind the gun's pivot the soldier stands while he works it; negative sets him in front of the pivot,
	// under a tube that turns about a point behind his heels.
	float OperatorDistance = 0.0f;
	// How far left of the barrel's line he stands, so the gun lies against his right shoulder.
	float OperatorSideOffset = 0.0f;
	// How high above the trench floor his feet stand: the top of the duckboard or step the stand's mesh brings.
	float OperatorStepHeight = 0.0f;
	// What the soldier sees from the position while he mans it; 0 leaves his own sight.
	float MannedVisionRadius = 0.0f;
	// The AI sets positions of the highest weight most often among the types of its kit; 0 is never set by the AI.
	int32 AIWeight = 0;
	// What the enemy AI of a skirmish pays for it in building points.
	int32 AIBuildingPoints = 0;

	bool GetHasGun() const { return TurretClassPath != nullptr; }
};

/** Why a trench position cannot be set onto a piece of trench. */
enum class ETrenchModificationRefusal : uint8
{
	None,
	// The cursor is not on a piece of trench.
	NoTrenchPiece,
	// The piece is still planned or being dug.
	PieceNotBuilt,
	// End caps and pieces without a spot to stand at take no position.
	PieceTakesNoPosition,
	// One position per piece.
	PieceAlreadyHasPosition,
	// The trench is another player's, or nobody's.
	NotOwnTrench,
	// The post would stand against the post of the position on a neighbouring piece.
	TooCloseToPosition
};

namespace TrenchModifications
{
	/** @return The definition of a trench position type; null for any other expansion type. */
	const FTrenchModificationDefinition* FindDefinition(const EBuildingExpansionType Type);

	/** @return Every trench position type the AI may set into trenches of this kit, with their weights. */
	TArray<const FTrenchModificationDefinition*> GetAIDefinitionsOfKit(const EFieldTrenchKit Kit);

	/** @return The trench position types the player builds from the HQ's Barriers tab, in menu order. */
	const TArray<EBuildingExpansionType>& GetPlayerTypes();

	/** @return What the player is told when a position cannot be set. */
	FText GetRefusalText(const ETrenchModificationRefusal Refusal);
}
