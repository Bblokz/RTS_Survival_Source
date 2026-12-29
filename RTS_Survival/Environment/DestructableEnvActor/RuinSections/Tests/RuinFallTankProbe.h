// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponTargetingData/WeaponTargetingData.h"
#include "RuinTankPictures.h"
#include "Subsystems/WorldSubsystem.h"

#include "RuinFallTankProbe.generated.h"

class ADestructableEnvActor;
class ATankMaster;
class UWeaponState;

/**
 * @brief Real tanks with a real attack order, each at its own house. Start a game with -RTSRuinFall=Tank
 * -RTSRuinFallHouse=<part of a Blueprint name>, -RTSRuinFallTank=<class path> for another tank, -RTSRuinFallTankAway=<cm>, -RTSRuinFallTanks=<n> for n tanks
 * at one house, -RTSRuinFallPictures: one tank, pictures of its shots and of the first wall that falls, -RTSRuinFallSkip=<n>: not the first n houses. -RTSRuinFallOldAim: every second house keeps its own aim points. Logs every shot, whether its line still meets a wall of the house, and how the order ends (RTS_RUINTANK lines).
 */
UCLASS()
class URuinFallTankProbe : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// A game started without the menu is paused from its first frame.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	struct FDuel
	{
		TWeakObjectPtr<ADestructableEnvActor> House;
		TWeakObjectPtr<ATankMaster> Tank;
		// What the turret holds too: given at the order, never switched while the order lasts.
		FWeaponTargetingData Aim;
		bool bOldAim = false;
		bool bOrdered = false;
		bool bEnded = false;
		int32 Rounds = 0;
		int32 Shots = 0;
		int32 Gaps = 0;
		int32 ShotsFirstMinute = 0;
		int32 GapsFirstMinute = 0;
		// Second in which the house was down; negative while it stands.
		double DownAt = -1.;
	};

	void Plan();
	/** @brief The camera before the order, one picture step after it, and the end of the run. */
	void StepPictures();
	/** @brief -RTSRuinFallCrowd=<n>: vehicles that only stand about, to see what many turrets cost the search for the shooter. */
	void SpawnCrowd() const;
	/** @brief Street places before the widest wall, one for each tank. @return False when one has no free ground or no free line. */
	bool FindPlaces(const ADestructableEnvActor& House, int32 Tanks, TArray<FTransform>& OutPlaces) const;
	bool AddDuel(ADestructableEnvActor& House, int32 Tanks);
	void StepDuel(FDuel& Duel);
	void CountShot(FDuel& Duel, const ATankMaster& Tank, const ADestructableEnvActor& House) const;
	void LogEnd(FDuel& Duel, const TCHAR* Why) const;
	struct FShell
	{
		FVector Before = FVector::ZeroVector;
		FVector Last = FVector::ZeroVector;
		// What the tank aimed at when it fired.
		FVector Aim = FVector::ZeroVector;
		int32 Duel = INDEX_NONE;
	};
	void LogShellEnd(const FShell& Shell) const;
	/** @return The duel whose tank stands nearest to a shell that was just fired. */
	int32 FindDuelNear(const FVector& Place) const;
	/** @brief Where every shell ended and what stands there: a miss shows nowhere else. */
	void FollowShells();
	static UWeaponState* FindGun(const ATankMaster& Tank);

	TArray<FDuel> M_Duels;
	// Shells in the air with their last two places.
	TMap<TWeakObjectPtr<AActor>, FShell> M_Shells;
	FRuinTankPictures M_Pictures;
	double M_Seconds = 0.;
	double M_OrderAt = 0.;
	bool bM_IsPlanned = false;
};
