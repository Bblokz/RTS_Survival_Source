// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathDevourTypes.h"

class AActor;
class FPurpleDeathField;
class UPurpleDeathGrowthSubsystem;
class UWorld;
struct FPurpleDeathGrip;
struct FRuinSectionEvent;

namespace PurpleDeathDevour
{
	/** @return Share of its loudness with which a wall of this size strains before it falls. */
	float GetStrainVolume(float WallSquareMetres);
}

/** @brief Finds the wall a strain belongs to. Both PCs know the walls, so its size does not have to be sent. */
struct FPurpleDeathNearestWall
{
	explicit FPurpleDeathNearestWall(const FVector& InPlace) : Place(InPlace) {}

	void Look(const FVector& Middle, float WallSquareMetres);

	FVector Place;
	double NearestSquared = TNumericLimits<double>::Max();
	// Without any wall the strain keeps its full loudness.
	float SquareMetres = TNumericLimits<float>::Max();
};

/**
 * @brief Ruins in the cover: the coat climbs a house until it is wrapped, then the host wears the house down section by
 * section (URuinFallSubsystem) and the ground under a fallen section opens for the cover. Only ruins made of sections
 * count; monuments, the metro and mission pieces are never touched.
 */
class FPurpleDeathDevourHouses
{
public:
	explicit FPurpleDeathDevourHouses(FPurpleDeathDevourStats& Stats) : M_Stats(Stats) {}
	~FPurpleDeathDevourHouses();

	void TickHost(UPurpleDeathGrowthSubsystem& Growth, FPurpleDeathDevourNews& OutNews);
	void TickShared(UPurpleDeathGrowthSubsystem& Growth);
	void Apply(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News);
	void Capture(FPurpleDeathDevourNews& Out) const;
	void Reset();
	void AppendGrips(TArray<FPurpleDeathGrip>& Out, float Time) const;

private:
	struct FHouse
	{
		TWeakObjectPtr<AActor> Actor;
		FVector Location = FVector::ZeroVector;
		FVector Middle = FVector::ZeroVector;
		float RadiusCm = 0.f;
		// Ground just outside the walls: where the cover stands before it climbs.
		TArray<FVector2D> Doorsteps;
		TArray<FVector2D> Corners;
		FPurpleDeathClimb Climb;

		// Set while the house is coated.
		TOptional<FPurpleDeathHouseEntry> Coat;
		float NextPaintTime = 0.f;
		bool bIsPainted = false;
		float PaintedWeakness = 0.f;
		bool bWasHeardWrapped = false;
		bool bWasCountedGone = false;
		float LastFallTime = 0.f;

		// Host only.
		FVector EatFrom = FVector::ZeroVector;
		float NextEatTime = 0.f;
		float FallTime = PurpleDeath::Never;
		float UncoveredSince = PurpleDeath::Never;
	};

	struct FReopening
	{
		FVector Location = FVector::ZeroVector;
		float RadiusCm = 0.f;
		float Time = 0.f;
	};

	FPurpleDeathDevourStats& M_Stats;
	TArray<FHouse> M_Houses;
	TArray<FReopening> M_Reopenings;
	TWeakObjectPtr<UWorld> M_World;
	FDelegateHandle M_LandedHandle;
	FDelegateHandle M_SplitHandle;
	int32 M_NextHouse = 0;
	float M_Time = 0.f;
	bool bM_IsHost = false;

	void FindHouses(UPurpleDeathGrowthSubsystem& Growth);
	static bool MakeHouse(AActor& Actor, FHouse& OutHouse);
	void Listen(UWorld& World);
	void StopListening();
	void OnSectionLanded(const FRuinSectionEvent& Event);
	void OnRuinSplit(AActor& Ruin);
	FHouse* FindHouseAt(const FVector& Location);
	float FindWallArea(const FVector& Middle) const;

	// Host: starts, stops and goes on with the coat of one house, as the cover around it does.
	void WatchCover(const FPurpleDeathField& Field, FHouse& House, FPurpleDeathDevourNews& OutNews) const;
	static const FVector2D* FindCoveredDoorstep(const FPurpleDeathField& Field, const FHouse& House, float Time);
	void EatHouses(FPurpleDeathDevourNews& OutNews);
	void EatHouse(FHouse& House, FPurpleDeathDevourNews& OutNews);
	void SendReopenings(UPurpleDeathGrowthSubsystem& Growth);

	static void SetClimb(FHouse& House);
	void Paint(FHouse& House) const;
	bool GetIsGone(const FHouse& House) const;
	/** @return 0 to 1 in steps: how much of the wrapped house is eaten. */
	float GetWeakness(const FHouse& House) const;
};
