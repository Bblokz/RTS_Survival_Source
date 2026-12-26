// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "WarsawDeathFireRule.h"
#include "WarsawDeathTuning.h"
#include "WarsawDeathSubsystem.generated.h"

class AWarsawDeathSite;
class APurpleDeathTarget;
class AWarsawGrainBloom;
class UPurpleDeathGrowthSubsystem;
class UWarsawGrainCargoComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWarsawBloomOpened, FVector, Location);

UENUM()
enum class EWarsawSpillState : uint8
{
	// Grain that never grows: dead ground, too late in the mission, or too many blooms.
	Dead,
	// The heap swells and darkens.
	Ripening,
	Living,
	Withered
};

/** @brief Grain on the ground, from the wreck it fell out of to the dry husk. */
USTRUCT()
struct FWarsawSpill
{
	GENERATED_BODY()

	// Name of its source in the growth code.
	FName GrowthId;
	FVector Location = FVector::ZeroVector;
	float ReachCm = 0.f;
	int32 NumTrucks = 1;
	EWarsawSpillState State = EWarsawSpillState::Dead;
	FTimerHandle Timer;
	// World time.
	float OpenedAt = 0.f;

	// A fixed site lives until it is shot.
	bool bStarves = true;

	UPROPERTY()
	TWeakObjectPtr<AWarsawGrainBloom> Bloom;

	// Loaded trucks that were near when the grain fell: the same convoy, not the next one.
	UPROPERTY()
	TArray<TWeakObjectPtr<UWarsawGrainCargoComponent>> SameConvoy;
};

/**
 * @brief The Purple Death grows on spilled grain: trucks report their death here, and this opens, feeds and starves the
 * blooms in the growth code. The mission only passes its stage. Nothing runs before the first grain falls.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawDeathSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** @brief The placed sites and the truck cargo bring the numbers with them; the first one wins. */
	void RegisterTuning(const UWarsawDeathTuning* Tuning);
	void RegisterSite(AWarsawDeathSite* Site);
	void RegisterCargo(UWarsawGrainCargoComponent* Cargo);

	/**
	 * @brief Grain falls here. It ripens and opens a bloom, joins a spill close by, or feeds the bloom it falls into.
	 * @param Location On or above the ground.
	 * @param NumTrucks Loads that fall at once.
	 * @return True when this grain grows; false when it stays dead.
	 */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Purple Death")
	bool SpillGrain(const FVector& Location, int32 NumTrucks = 1);

	/**
	 * @brief Tells the growth where the mission stands. Going back is allowed (tests).
	 * @param Phase Stage of the mission.
	 * @param bInstant True for the skip-forward: fields and sites jump to the look they would have by now.
	 */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Purple Death")
	void SetDeathPhase(EWarsawDeathPhase Phase, bool bInstant);

	/** @brief Adds a circle in which grain never grows, for example round the player's HQ. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Purple Death")
	void AddDeadGround(const FVector& Centre, float RadiusCm);

	/** @brief Starves every bloom of a truck; the fixed sites stay. @param bInstant Also removes grain and husks. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Purple Death")
	void EndAllBlooms(bool bInstant);

	UFUNCTION(BlueprintPure, Category = "Warsaw|Purple Death")
	int32 GetNumLivingBlooms() const;

	UFUNCTION(BlueprintPure, Category = "Warsaw|Purple Death")
	EWarsawDeathPhase GetDeathPhase() const { return M_Phase; }

	/**
	 * @brief Whether a captured truck has to wait: a bloom lies across the next stretch of its way. False when it already
	 * stands inside, so that it drives out, and for the fixed sites, which never dry out by themselves.
	 * @param From Where the truck is.
	 * @param Goal Where it drives.
	 * @return True while the truck should stand still. Ask about once a second; it costs one path search near a bloom.
	 */
	UFUNCTION(BlueprintPure, Category = "Warsaw|Purple Death")
	bool GetIsRoadOvergrown(const FVector& From, const FVector& Goal) const;

	bool GetIsDeadGround(const FVector& Location) const;
	int32 GetNumBloomsOpened() const { return M_NumOpened; }
	const TArray<FWarsawSpill>& GetSpills() const { return M_Spills; }
	const FWarsawDeathFireRule& GetFireRule() const { return M_FireRule; }

	// Once per match: the moment for the one line of explanation.
	UPROPERTY(BlueprintAssignable, Category = "Warsaw|Purple Death")
	FOnWarsawBloomOpened OnFirstBloom;

	UPROPERTY(BlueprintAssignable, Category = "Warsaw|Purple Death")
	FOnWarsawBloomOpened OnBloomOpened;

private:
	UPROPERTY()
	TObjectPtr<const UWarsawDeathTuning> M_Tuning;

	// Never shrinks in a match: the growth code opens every id only once.
	UPROPERTY()
	TArray<FWarsawSpill> M_Spills;

	UPROPERTY()
	TArray<TWeakObjectPtr<AWarsawDeathSite>> M_Sites;

	UPROPERTY()
	TArray<TWeakObjectPtr<UWarsawGrainCargoComponent>> M_Cargos;

	// Runs only while grain ripens or grows.
	FTimerHandle M_RoadWatchTimer;

	// Runs only while growth lives, the fixed sites included.
	FTimerHandle M_FireRuleTimer;
	FWarsawDeathFireRule M_FireRule;

	TArray<FWarsawDeadGround> M_ExtraDeadGround;
	EWarsawDeathPhase M_Phase = EWarsawDeathPhase::Praga;
	int32 M_NumOpened = 0;
	FDelegateHandle M_KilledHandle;

	bool GetIsValidTuning() const;
	UPurpleDeathGrowthSubsystem* GetGrowth() const;
	void ListenToGrowth();

	bool GetGrainGrowsAt(const FVector& Location) const;
	FWarsawSpill* FindRipeningSpill(const FVector& Location);
	FWarsawSpill* FindLivingSpill(const FVector& Location);
	void FeedLivingSpill(FWarsawSpill& Spill, int32 NumTrucks);
	bool StartSpill(const FVector& Ground, int32 NumTrucks);
	FWarsawSpill& AddSpill(const FVector& Ground);
	AWarsawGrainBloom* SpawnBloomActor(const FVector& Location, int32 Seed) const;
	// The growth looks through every funnel it ever had, by its object number. A new actor can get the number of a destroyed one.
	TSet<uint32> M_NumbersOfFunnels;
	float GetReachOf(int32 NumTrucks) const;

	void OpenSpill(FName GrowthId);
	bool OpenGrowth(FWarsawSpill& Spill, float ReachCm, float FrontCmPerSecond);
	// Takes away the nest that the growth code shows and gives the target the health of a heap of grain.
	void ReplaceNest(const FWarsawSpill& Spill);
	// The plates lift the street level and the target with it: puts the target back into the road, or low flames pass under it.
	static void SinkTarget(APurpleDeathTarget& Target, const FWarsawSpill& Spill);
	// A low rim round the foot of the target, for flames that meet the road shortly before it.
	static void AddSkirt(APurpleDeathTarget& Target, float BottomCm, float TopCm);
	void Starve(FName GrowthId);
	void StarveSoon(FWarsawSpill& Spill, float Seconds);
	void OnGrowthKilled(FName GrowthId, int32 KillerPlayer);
	// Grain that ripened but opens no bloom.
	static void StopRipening(FWarsawSpill& Spill);
	FWarsawSpill* FindSpill(FName GrowthId);

	// The next convoy finds a dry road, however late the trucks of the last one died.
	void WatchRoads();
	void UpdateFireRule();
	// The cover makes its materials anew when it grows, so this runs with the fire rule.
	void DimCover() const;
	void NoteSameConvoy(FWarsawSpill& Spill) const;
	bool GetIsNextConvoyNear(const FWarsawSpill& Spill) const;
	// 0 when the spill is no obstacle (any more).
	float GetRadiusInTheWay(const FWarsawSpill& Spill) const;
	TArray<FVector> FindWay(const FVector& From, const FVector& Goal) const;
	mutable bool bM_HasToldNoWay = false;

	void OpenDueSites(bool bInstant);
	void OpenSite(AWarsawDeathSite& Site, bool bCatchUp);
	void UpdateFields(bool bInstant) const;
};
