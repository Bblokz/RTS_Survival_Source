// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ASquadUnit;
class ATeamWeapon;

/** One crew member as the game placed him on the deployed gun. */
struct FTWCrewSourceDumpOperator
{
	TWeakObjectPtr<ASquadUnit> Operator;
	int32 OperatorIndex = INDEX_NONE;
	FString Role;
	bool bIsOnRightSide = false;
	bool bHasPost = false;
	FVector PostWorldLocation = FVector::ZeroVector;
};

/** What the crew animations of one gun are authored against. */
struct FTWCrewSourceDumpRequest
{
	FString Directory;
	FString SubjectName;
	float ReloadSeconds = 0.f;
	float CooldownSeconds = 0.f;
	int32 MagCapacity = 0;
	TArray<FTWCrewSourceDumpOperator> Operators;
};

/**
 * @brief Writes the gun as the game poses it (skinned mesh as OBJ) and where its crew really stand (spec.json), so
 * crew animations are authored against the in-game gun instead of a reference FBX at an assumed spot.
 * Used by the crew animation audit with -TWQualityCrewSourceDir=<folder>; one sub folder per subject.
 */
namespace TeamWeaponCrewSourceDump
{
	/** @return False when nothing could be written (no skinned mesh data on the CPU, folder not writable). */
	bool Write(const FTWCrewSourceDumpRequest& Request, const ATeamWeapon& Weapon);
}
