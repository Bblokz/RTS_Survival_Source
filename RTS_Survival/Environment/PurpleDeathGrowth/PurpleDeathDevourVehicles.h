// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathDevourTypes.h"
#include "PurpleDeathDevourWarmup.h"

class AActor;
class FPurpleDeathField;
class UMaterialInstanceDynamic;
class UMeshComponent;
class UPurpleDeathGrowthSubsystem;
class UWorld;
struct FPurpleDeathGrip;

/** @brief The coat on one vehicle: an overlay on all its meshes, so nothing of its own look changes. */
class FPurpleDeathVehicleCoat
{
public:
	/**
	 * @brief Paints the vehicle up to the height that belongs to the share; the first time it dresses its meshes.
	 * @param Vehicle Vehicle with its turrets.
	 * @param Clock Share and size.
	 * @param Time Growth time.
	 * @param Warmup Says which meshes can wear it by now; the others follow.
	 */
	void Paint(AActor& Vehicle, const FPurpleDeathVehicleClock& Clock, float Time, FPurpleDeathCoatWarmup& Warmup);
	void Remove();
	static float GetHeightCm(EPurpleDeathVehicleSize Size);
	/** @return How high this vehicle really is, turret included; a raised gun or an aerial does not count in full. */
	static float MeasureHeightCm(const AActor& Vehicle, EPurpleDeathVehicleSize Size);
	/** @return The meshes of a vehicle and its turrets that wear the coat. */
	static TArray<UMeshComponent*> FindMeshes(const AActor& Vehicle);

private:
	TWeakObjectPtr<UMaterialInstanceDynamic> M_Material;
	TArray<TWeakObjectPtr<UMeshComponent>> M_Meshes;
	TArray<TWeakObjectPtr<UMeshComponent>> M_Waiting;
	float M_HeightCm = 0.f;
	bool bM_IsMissing = false;

	void Choose(AActor& Vehicle);
	void DressReady(FPurpleDeathCoatWarmup& Warmup);
};

/**
 * @brief Vehicles and guns that stay in the cover: a clock for each, a third as fast while driving, back twice as fast
 * outside. When it is full the vehicle sinks and is lost without a wreck. The host decides; the guest hears of every
 * change of pace and runs the same clock.
 * Not taken: aircraft, trains, anything carried or towed, buildings, and the headquarters also as a truck.
 */
class FPurpleDeathDevourVehicles
{
public:
	explicit FPurpleDeathDevourVehicles(FPurpleDeathDevourStats& Stats) : M_Stats(Stats) {}

	void TickHost(UPurpleDeathGrowthSubsystem& Growth, FPurpleDeathDevourNews& OutNews);
	void TickShared(UPurpleDeathGrowthSubsystem& Growth);
	void Apply(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News);
	/** @brief Guest: as Apply, and forgets every clock that is not in the news. */
	void Restore(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News);
	// The mounds know the vehicles that are gone; this only tells the clocks.
	void Capture(FPurpleDeathDevourNews& Out) const;
	/** @brief Lets go of everything that is not lost yet. */
	void Release();
	void AppendGrips(TArray<FPurpleDeathGrip>& Out, float Time) const;
	/**
	 * @brief Before the first nest opens: asks the renderer for the coat of the vehicles and guns that are there, one in each call.
	 * @return Whether there is more to do.
	 */
	bool PrepareNext(const UWorld& World);

	/** @return Share of the clock of a unit that stands or drives in the cover, else 0. */
	float GetShareInCover(const AActor& Unit, float Time) const;

	static bool GetIsTaken(const AActor& Actor);
	static bool GetIsDriving(const AActor& Actor);
	/** @return Whether the unit carries out a move, attack move or retreat that ends outside the cover. */
	static bool GetIsOrderedOut(const FPurpleDeathField& Field, AActor& Actor, float Time);
	/** @return Size of a vehicle or gun that the cover can take, unset for one that it never takes. */
	static TOptional<EPurpleDeathVehicleSize> GetSize(const AActor& Actor);

private:
	struct FVehicle
	{
		FPurpleDeathVehicleEntry Entry;
		TWeakObjectPtr<AActor> Actor;
		FPurpleDeathVehicleCoat Coat;
		// Share at the last tick: a sound belongs to the moment at which a mark is passed.
		float LastShare = 0.f;
		// Rows about it in the running minute.
		float MinuteStart = 0.f;
		int32 MinuteRows = 0;
		bool bWasCaught = false;
		bool bIsSlowed = false;
		// Host only: the cover holds the doors, so nobody gets in until the vehicle is free.
		bool bIsCargoClosed = false;
		// Host only.
		FPurpleDeathSteadyState Steady;
		FPurpleDeathWayOut WayOut;
		float TurnSpeed = 1.f;
		bool bHasNews = true;
		float NextNewsTime = 0.f;
	};

	struct FSinking
	{
		FPurpleDeathTakenEntry Entry;
		TWeakObjectPtr<AActor> Actor;
		FPurpleDeathVehicleCoat Coat;
		FVector From = FVector::ZeroVector;
		float HeightCm = 0.f;
		bool bHasBegun = false;
	};

	FPurpleDeathDevourStats& M_Stats;
	FPurpleDeathCoatWarmup M_Warmup;
	TArray<FVehicle> M_Vehicles;
	TArray<FSinking> M_Sinking;
	TArray<TWeakObjectPtr<AActor>> M_Guns;
	TArray<TWeakObjectPtr<UMeshComponent>> M_ToPrepare;
	bool bM_HasListed = false;
	uint16 M_LastKey = 0;
	int32 M_NextPlayer = 1;
	float M_NextStepTime = 0.f;
	float M_NextGunSearchTime = 0.f;
	float M_NextPaintTime = 0.f;
	float M_NextLineSeconds = 0.f;
	bool bM_IsHost = false;

	// Host.
	void WatchVehicles(UPurpleDeathGrowthSubsystem& Growth);
	void WatchGuns(UPurpleDeathGrowthSubsystem& Growth);
	void Watch(const UPurpleDeathGrowthSubsystem& Growth, AActor& Actor);
	void CollectNews(const UPurpleDeathGrowthSubsystem& Growth, FPurpleDeathDevourNews& OutNews);
	static FPurpleDeathTakenEntry MakeTaken(const FVehicle& Vehicle, const FPurpleDeathField& Field, float Time);
	static void SetSlowed(FVehicle& Vehicle, UPurpleDeathGrowthSubsystem& Growth, float Share);
	/** @brief Closing sends everybody out first. Leaves cargo alone that somebody else has closed. */
	static void SetCargoClosed(FVehicle& Vehicle, bool bClosed);

	// Both sides.
	void ApplyClock(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathVehicleEntry& Entry);
	void NoteRow(FVehicle& Vehicle, float Time);
	void ApplyTaken(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathTakenEntry& Entry);
	void TickClock(UPurpleDeathGrowthSubsystem& Growth, FVehicle& Vehicle, bool bPaint);
	void TickSinking(UPurpleDeathGrowthSubsystem& Growth, FSinking& Sinking, bool bPaint);
	void PlayMarks(UPurpleDeathGrowthSubsystem& Growth, FVehicle& Vehicle, float Share);
	void CallForHelp(AActor& Actor);
	static AActor* FindActor(const UWorld* World, uint64 Address);
	static uint64 GetAddress(const AActor* Actor);
};
