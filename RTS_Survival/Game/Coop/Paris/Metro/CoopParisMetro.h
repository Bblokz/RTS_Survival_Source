// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "UObject/Class.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class ASquadController;
class UCoopParisData;
class UWorld;
struct FCoopParisMap;

/** Who stands at the station at one moment. */
struct FCoopParisMetroSight
{
	// A player unit of any kind has come close enough to see the station.
	bool bIsPlayerNear = false;
	bool bIsInfantryAtDoor = false;
	bool bIsEnemyAtDoor = false;
};

/** @brief The rescue at the last metro station on the host: found, held open by infantry, then one squad per player. */
class FCoopParisMetro
{
public:
	/** Keeps the numbers and places it needs and loads the squad. */
	void Start(UWorld& World, const FCoopParisMap& Map, const UCoopParisData& Data);

	/** Looks around the station and moves the rescue on. @param bIsLost The growth has reached the station. */
	void Step(int64 Now, bool bIsLost);

	/** The same without a world, for the tests. @return Whether this step freed the Burrowers. */
	bool Advance(const FCoopParisMetroSight& Sight, int64 PassedMs, int32 NeededMs, bool bIsLost);

	ECoopParisMetroState GetState() const { return M_State; }
	int32 GetHeldMs() const { return M_HeldMs; }
	/** @return Whether a rescued squad is still alive. */
	bool GetHasLivingBurrowers() const;

	/** Both PCs: shows the door open or closed on the station actor. */
	static void ShowStation(const FCoopParisMap& Map, bool bIsOpened);

	/** Adds the squad, which the net layer has to know before the match starts. */
	static void AddClasses(const UCoopParisData& Data, TArray<FString>& Paths);

private:
	/** Puts one squad per player on clear ground at the exit; a squad that finds no place is tried again. */
	void SpawnMissing();

	TWeakObjectPtr<UWorld> M_World;
	// Ground in front of the door.
	FVector M_Door = FVector::ZeroVector;
	// From the door to the open side of the station.
	FRotator M_Facing = FRotator::ZeroRotator;
	float M_FindRadiusCm = 0.f;
	float M_HoldRadiusCm = 0.f;
	int32 M_NeededMs = 0;
	TStrongObjectPtr<UClass> M_SquadClass;

	int64 M_LastLookAt = 0;
	// A bit per player whose squad still has to come out.
	uint8 M_MissingSquads = 0;
	int32 M_SpawnTriesLeft = 0;
	TArray<TWeakObjectPtr<ASquadController>> M_Squads;

	ECoopParisMetroState M_State = ECoopParisMetroState::Unknown;
	int32 M_HeldMs = 0;
};
