// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSFireMeasureTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/ObjectKey.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class ASmallArmsProjectileManager;
class UBombComponent;
class UWeaponState;
class UWorld;
struct FMapTestArmorHitReport;
struct FMapTestDamageReport;
struct FMapTestShellLaunchReport;

namespace RTSFireMeasure
{
	/** @brief Everything that is counted for one kind of weapon. */
	struct FKindFireStats
	{
		void Merge(const FKindFireStats& Other);
		/** @return Shots as a naive design would send them: magazine rounds, or shells when more shells left. */
		int64 GetRounds(EWeaponKind Kind) const;
		/** @return Shells whose launch and impact the host would send one by one (decision D14). */
		int64 GetReplayedShells(EWeaponKind Kind) const;
		int64 GetNaiveBytes(EWeaponKind Kind) const;
		/** @return Bytes of the replayed shells of this kind. */
		int64 GetReplayedBytes(EWeaponKind Kind) const;
		/**
		 * @param RuleIndex Which pause ends a firing state, see NumFiringStateRules.
		 * @return Bytes of the firing state events of this kind; 0 for a kind whose shots are replayed.
		 */
		int64 GetFiringStateBytes(EWeaponKind Kind, int32 RuleIndex) const;

		int32 WeaponsSeen = 0;
		int32 WeaponsThatFired = 0;
		// Rounds that left a magazine.
		int64 Shots = 0;
		// Projectile actors that were launched, as the projectile reports them.
		int64 ShellsLaunched = 0;
		int64 Bursts = 0;
		int64 StateStarts[NumFiringStateRules] = {};
		int64 StateStops[NumFiringStateRules] = {};
		// Part of StateStarts: the weapon was in a state on another target, which ended without a stop of its own.
		int64 StateRetargets[NumFiringStateRules] = {};
		int64 TargetsAcquired = 0;
		int64 TargetsSwitched = 0;
		int64 TargetsLost = 0;
		// Weapon-seconds with a target actor.
		double TargetHeldSeconds = 0.0;
		// Sum over the one-second windows of the weapons that fired in the window.
		int64 FiringWeaponSeconds = 0;
		// Losses of health by a thing a player owns, and by anything else that has health.
		int64 DamageOnUnits = 0;
		int64 DamageOnOthers = 0;
		int64 Kills = 0;
		// Kinetic shells that were resolved against an armour plate, and those of them that bounced.
		int64 ArmorHits = 0;
		int64 ArmorBounces = 0;
	};

	/** One weapon (or bomb bay) the measurement follows. */
	struct FWeaponEntry
	{
		TWeakObjectPtr<UWeaponState> Weapon;
		// Set instead of Weapon for the bomb bay of an aircraft.
		TWeakObjectPtr<UBombComponent> BombBay;
		EWeaponKind Kind = EWeaponKind::Other;
		// The soldier, vehicle or building that carries the weapon.
		FObjectKey UnitKey;
		// The actor the weapon's mesh belongs to; damage reports name this one.
		FObjectKey FiringActorKey;
		int32 AimIndex = INDEX_NONE;
		bool bIsFirstWeaponOfAim = false;
		int32 LastMagazine = 0;
		// Longest pause between shots that keeps a firing state alive, per rule.
		double StateGapSeconds[NumFiringStateRules] = {};
		bool bIsInState[NumFiringStateRules] = {};
		double LastShotSeconds = -1.0;
		FObjectKey StateTargetKey;
		bool bStateHasTarget = false;
		FObjectKey LastTargetKey;
		bool bHadTarget = false;
		bool bHasFired = false;
		bool bFiredThisWindow = false;
		bool bIsGone = false;
	};

	/** One thing that aims: a turret, a hull weapon mount, an infantry weapon, an aircraft weapon component. */
	struct FAimEntry
	{
		TArray<int32, TInlineAllocator<4>> WeaponIndices;
		FObjectKey LastTargetKey;
		bool bHadTarget = false;
	};

	/**
	 * @brief Part 1 of the fire measurement: finds every weapon of the world, counts the rounds that leave its
	 * magazine every frame, follows its target and listens to the game's map-test reports of shell launches, armour
	 * hits and losses of health. Reads only.
	 */
	class FWeaponFireMeasure
	{
	public:
		FWeaponFireMeasure();
		~FWeaponFireMeasure();

		FWeaponFireMeasure(const FWeaponFireMeasure&) = delete;
		FWeaponFireMeasure& operator=(const FWeaponFireMeasure&) = delete;

		/** @brief Every frame: new weapons, rounds fired, firing states that ran out, shells that stopped flying. */
		void Tick(UWorld& World, double NowSeconds);
		/** @brief Every tenth of a game second: targets, grenades in flight, shells in flight. */
		void Sample(UWorld& World, double NowSeconds, float DeltaSeconds);
		void LogStats(bool bIsFinal, double ElapsedSeconds) const;

		int64 GetTotalShots() const;
		int64 GetTotalDamageEvents() const { return M_DamageEvents; }
		int64 GetTotalDeaths() const { return M_Deaths; }
		/** @return Bytes per second of all weapon fire, damage and deaths with every shot and impact sent. */
		double GetNaiveBytesPerSecond(double ElapsedSeconds) const;
		/** @return The same with shells replayed (D14) and the other kinds sent as firing states (D15). */
		double GetDesignBytesPerSecond(double ElapsedSeconds, int32 RuleIndex) const;

	private:
		void GatherWeapons(UWorld& World);
		void AddWeapon(UWeaponState& Weapon);
		void AddBombBay(UBombComponent& BombBay);
		int32 FindOrAddAim(const UObject* AimOwner);
		void PollShots(FWeaponEntry& Entry, double NowSeconds);
		/**
		 * @brief Books rounds that left a weapon: a burst when the last shot is long enough ago, and per rule a new
		 * firing state when the old one ran out or the target changed.
		 * @param Entry The weapon.
		 * @param NumRounds Rounds since the frame before.
		 * @param TargetActor What the weapon shoots at; null for ground fire.
		 */
		void OnShotsFired(FWeaponEntry& Entry, int32 NumRounds, const AActor* TargetActor, double NowSeconds);
		void EndStatesThatRanOut(FWeaponEntry& Entry, double NowSeconds);
		void PollTarget(FWeaponEntry& Entry, float DeltaSeconds);
		void PollAimTarget(FAimEntry& Aim, const AActor* TargetActor);
		void PollShellPool(UWorld& World);
		void PollGrenades(UWorld& World, double NowSeconds);
		void CloseWindow();

		void OnDamageApplied(const FMapTestDamageReport& Report);
		void OnShellLaunched(const FMapTestShellLaunchReport& Report);
		void OnArmorHit(const FMapTestArmorHitReport& Report);
		/** @return The kind of the weapon of this owner with this name value, or Other when it is not known. */
		EWeaponKind FindKindOfOwnerWeapon(const UObject* WeaponOwner, uint32 WeaponNameValue) const;

		void LogKindLine(EWeaponKind Kind, const FKindFireStats& Stats, bool bIsFinal, double ElapsedSeconds) const;
		void LogOverallLine(bool bIsFinal, double ElapsedSeconds) const;
		void LogBytesLine(bool bIsFinal, double ElapsedSeconds) const;
		FKindFireStats GetOverall() const;

		// Entries are only ever added, so indices into the list stay valid.
		TArray<FWeaponEntry> M_Weapons;
		TArray<FAimEntry> M_Aims;
		TSet<FObjectKey> M_KnownObjects;
		TMap<FObjectKey, int32> M_AimIndexOfOwner;
		// Kind of the weapon that last fired from an actor: damage reports name the actor, not the weapon.
		TMap<FObjectKey, EWeaponKind> M_KindOfFiringActor;
		// When each unit last fired or lost health.
		TMap<FObjectKey, double> M_LastCombatSecondsOfUnit;
		TMap<FObjectKey, uint8> M_LastStateOfGrenade;
		TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;
		TArray<bool> M_WasShellActive;

		FKindFireStats M_Stats[NumWeaponKinds];
		FCountHistogram M_WeaponsFiringPerWindow;
		FCountHistogram M_UnitsInCombat;
		FCountHistogram M_ShellsInFlight;
		int64 M_ShellFlightsEnded = 0;
		int64 M_DamageEvents = 0;
		int64 M_Deaths = 0;
		// Losses of health no weapon kind could be named for: area damage, fire, mines, bombs.
		int64 M_UnattributedDamageEvents = 0;
		int64 M_AimTargetsAcquired = 0;
		int64 M_AimTargetsSwitched = 0;
		int64 M_AimTargetsLost = 0;
		int64 M_UnitCombatSeconds = 0;
		int32 M_NumWindows = 0;

		// The reports of the game are only counted from the first tick on, when the measured time starts.
		bool bM_IsCounting = false;
		double M_NowSeconds = 0.0;
		double M_LastGatherSeconds = -1000.0;
		double M_LastWindowSeconds = -1.0;
		FDelegateHandle M_DamageHandle;
		FDelegateHandle M_ShellLaunchedHandle;
		FDelegateHandle M_ArmorHitHandle;
	};
}

#endif // RTS_WITH_MAP_TESTS
