// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RuinFallProbe.generated.h"

class ACameraActor;
class ADestructableEnvActor;
class URuinFallSubsystem;
class URuinSectionComponent;
struct FRuinSectionEvent;

/**
 * @brief Shoots at the ruins of a running match and logs what falls, on host and guest (RTS_RUINFALL lines). Start a game with
 * -RTSRuinFall=Match: one house of every kind, twenty more within a minute, three down to the ground, three worn away, units
 * under a wall, and the state of every house at the end. -RTSRuinFall=Show -RTSRuinFallHouse=<part of a Blueprint name>:
 * a camera, hits on one house and a picture every few frames; run it with a fixed frame time. -RTSRuinFall=Gallery: one house
 * of every cut, before and with half its front down. -RTSRuinFall=Cost: frame times at real speed, no pictures.
 */
UCLASS()
class URuinFallProbe : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// Pictures only: a game started without the menu is paused from its first frame.
	virtual bool IsTickableWhenPaused() const override { return bM_IsShow; }

private:
	struct FStrike
	{
		TWeakObjectPtr<ADestructableEnvActor> House;
		double At = 0.;
		// 0 = until one section falls, 1 = until nothing stands, 2 = the growth eats it, 3 = one shell at a time until half the front is down,
		// 4 = the sections that carry a flame, a sound or a banner.
		int32 Way = 0;
		int32 Shells = 0;
		int32 ShellsToFirst = 0;
	};

	struct FNavCheck
	{
		TWeakObjectPtr<ADestructableEnvActor> House;
		double At = 0.;
		int32 Section = INDEX_NONE;
		int32 Tries = 0;
		// Nothing of the house stands any more.
		bool bWhole = false;
	};

	/** A banner, curtain, flame or light that had a wall beside it when the match began. */
	struct FHeld
	{
		FVector Place = FVector::ZeroVector;
		FString Key;
	};

	bool GetIsMatchRunning() const;
	void Plan();
	void StepMatch(float DeltaTime);
	/** @brief Guest, -RTSRuinFallLeaves=<n>: leaves the match n times, each time some while after it has come back. */
	void StepLeaving();
	/** @return True while the guest still has to come back, or has not been back for long enough to compare. */
	bool GetIsWaitingForGuest();
	int32 CountDown() const;
	void LogPresence() const;
	/** @brief Before the last departure of a match without shots: a vehicle of the host dies, and then the crew that got out. */
	void StepCrew();
	void KillVehicleWithCrew() const;
	int32 KillCrews() const;
	void LogHouses(bool bHasPlayer) const;
	void StepShow(float DeltaTime);
	void PlaceCamera(const ADestructableEnvActor& House);
	void LookThroughCamera(APlayerController& Player) const;
	void TakePicture(const FString& Name) const;
	// One house of every kind, before and with half of its front down.
	void PlanGallery();
	void StepGallery(APlayerController& Player);
	float GetSunOnFront(const ADestructableEnvActor& House) const;
	/** @return Visible meshes of this house and stones on the ground that are drawn in the grey material right now. */
	int32 CountGrey(const ADestructableEnvActor& House);
	/** @brief Every frame: remembers grey meshes. @return True for a while after the first hole and after the change to sections. */
	bool WatchLook(const ADestructableEnvActor& House, const FString& Name);
	// Frame times at real speed: at rest, while twenty houses lose a wall within a minute, and after.
	void PlaceFixedCamera();
	void PlanCostRun();
	void StepCostRun(float DeltaTime);
	void LogFrames(const TCHAR* Phase);
	void StepStrikes();
	// One more shell; true when half of the wall that was asked for lies on the ground.
	bool StepHalf(FStrike& Strike, ADestructableEnvActor& House) const;
	void StepNavigation();
	/** @brief A spot under a fallen section that nothing left of this house covers. @return False when what still stands closes all of it. */
	static bool FindOpenPlace(const URuinSectionComponent& Sections, FVector& OutPlace);
	/** @brief Names of everything that takes a spot out of the navigation, so that a blocked spot explains itself. */
	FString GetNavBlockers(const FVector& Place) const;
	void PutUnitsUnder();
	// Holds the units where the wall comes down until it has landed; they would walk away.
	void HoldUnitsUnder();
	/** @return A section with something tagged for this house on it, INDEX_NONE when all of those are down. */
	int32 ChooseCarrier(const ADestructableEnvActor& House) const;
	/** @return Things tagged for a house that are still there although the section they hung on is down; OutAll counts all. */
	int32 CountHanging(int32& OutAll);
	/** @return Things that are gone although their wall still stands. The flames of a house also go with its main fire (main=0). */
	int32 CountLost(const TMap<FName, const AActor*>& Seen) const;
	/** @return House and section this thing belongs to, and whether that section still stands. */
	FString GetTie(const FHeld& Held) const;
	/** @brief Names the parts of the ruins' work in a frame that takes too long. */
	void WatchSlowFrame(double Cost);
	void LogUnits(const TCHAR* When) const;
	void LogStates();
	void LogCost(const TCHAR* Phase);
	void Watch(const TCHAR* What, const FRuinSectionEvent& Event);
	TArray<ADestructableEnvActor*> FindHouses() const;
	static URuinSectionComponent* GetSections(const ADestructableEnvActor& House);
	static int32 ChooseWall(const URuinSectionComponent& Sections);
	/** @brief One tank hit from the street. @return True when a section came loose. */
	bool Hit(ADestructableEnvActor& House, int32 Section, float Damage) const;

	TArray<FStrike> M_Strikes;
	TArray<FNavCheck> M_NavChecks;
	TArray<TWeakObjectPtr<AActor>> M_Units;
	TWeakObjectPtr<ADestructableEnvActor> M_UnitHouse;
	// The fall over the units; no section before it starts and after it has landed.
	int32 M_UnitSection = INDEX_NONE;
	FVector M_UnitPlace = FVector::ZeroVector;
	FVector M_UnitDirection = FVector::ZeroVector;

	UPROPERTY()
	TObjectPtr<ACameraActor> M_Camera;

	TWeakObjectPtr<ADestructableEnvActor> M_ShowHouse;
	int32 M_ShowSection = INDEX_NONE;
	int32 M_ShowFrame = 0;
	int32 M_ShowHits = 0;
	int32 M_LastFallFrame = 0;

	double M_Seconds = 0.;
	double M_NextState = 0.;
	double M_NextCost = 0.;
	double M_End = 0.;
	double M_UnitsAt = 0.;
	// Since when guest and host play together (again); negative while they do not.
	double M_TogetherSince = -1.;
	// Houses wholly down when they began to play together (again).
	int32 M_DownWhenBack = 0;
	bool bM_HasLeft = false;
	// 0 = nothing yet, 1 = the vehicle is dead, 2 = its crew too.
	int32 M_CrewStep = 0;
	double M_CostSum = 0.;
	double M_CostWorst = 0.;
	double M_LongestFrame = 0.;
	TArray<double> M_PartsBefore;
	int32 M_Frames = 0;
	int32 M_FallsSeen = 0;
	bool bM_IsPlanned = false;
	bool bM_IsShow = false;
	bool bM_IsGallery = false;
	bool bM_IsCostRun = false;
	int32 M_GalleryFrame = 0;
	// What the house wore before the first hit; that has long been drawn.
	TSet<FString> M_LooksAtStart;
	// Banners, curtains, fires that had a wall beside them when the match began.
	TMap<FName, FHeld> M_HeldAtStart;
	// Match second in which such a thing was first seen without a wall.
	TMap<FName, double> M_LooseSince;
	int32 M_GreyFrames = 0;
	int32 M_GreyWorst = 0;
	int32 M_LookFramesLeft = 0;
	int32 M_LookState = 0;
	int32 M_GalleryEnd = 0;
	int32 M_CostPhase = 0;
	TArray<float> M_FrameTimes;
	bool bM_HasUnits = false;
};
