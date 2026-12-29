// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RuinBreakMotion.h"
#include "RuinFallMotion.h"
#include "Subsystems/WorldSubsystem.h"

#include "RuinFallSubsystem.generated.h"

class ADestructableEnvActor;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UNiagaraSystem;
class URuinFallCatalog;
class URuinLookWarmUp;
class URuinSectionComponent;
class URuinSectionSet;
class USoundBase;
class USoundConcurrency;
class UStaticMesh;
class UStaticMeshComponent;
struct FRuinDust;
struct FRuinFallSounds;

/** One section of a ruin that breaks loose or has landed. World space. */
struct FRuinSectionEvent
{
	TWeakObjectPtr<AActor> Ruin;
	int32 Section = INDEX_NONE;
	FBox StoodIn = FBox(ForceInit);
	FBox LiesIn = FBox(ForceInit);
	FVector FallDirection = FVector::ZeroVector;

	// Nothing of this ruin stands any more. Loosened: two that break together both say so. Landed: only the last one.
	bool bWasLast = false;

	// The purple growth did it (WearDownRuinNear), not a shell.
	bool bWornDown = false;

	// A guest who joined again gets an old fall: no sound, no effect.
	bool bSilentCopy = false;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnRuinSectionEvent, const FRuinSectionEvent&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRuinSplit, AActor&);

/** Parts of the work on the game thread. Harm is also inside Hit, Cover also inside Land. */
enum class ERuinCost : uint8
{
	Split,
	Start,
	Hit,
	Harm,
	Land,
	Cover,
	End,
	Num
};

/** One section on its way down, or its chunks on the ground. */
USTRUCT()
struct FRuinActiveFall
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<URuinSectionComponent> Ruin;

	// The chunks once it has hit the ground.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ChunkMeshes;

	FRuinFall Fall;
	FRuinFallMotion Motion;
	FRuinBreakMotion Break;
	FRuinSectionEvent Event;
	// It lies on the ground, but this frame has no time left to break it up.
	bool bHitWaits = false;
	bool bHasHit = false;
	bool bHasLanded = false;

	// Seconds to the next puff.
	float DustWait = 0.f;

	// The purple coat was on it: its dust has the other colour.
	bool bIsCoated = false;

	// The old heap of a house that is gone: sinks without a sound or an event.
	bool bIsHeap = false;
};

/**
 * @brief The falling sections of all ruins (URuinSectionComponent), on host and guest. Does not tick while nothing falls.
 * The calls below are for other systems, see Docs/Environment/ParisRuinFall.md.
 */
UCLASS()
class URuinFallSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldComponentsUpdated(UWorld& World) override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;

	/**
	 * @brief Host only. Takes health from one section: high and thin ones first, the nearest of equals. No shell hole,
	 * no splinters, no damage reduction. An empty section falls by the normal collapse.
	 * @param Ruin A ruin with sections; anything else is ignored.
	 * @param Point Middle of what wears it down.
	 * @param RadiusCm Reach; 0 means the whole ruin.
	 * @param Damage Health to take.
	 * @return Health really taken; 0 when nothing is left.
	 */
	float WearDownRuinNear(AActor& Ruin, const FVector& Point, float RadiusCm, float Damage);

	/**
	 * @brief Host only. The section the next WearDownRuinNear with the same place takes from; it stays the same until it
	 * is empty or a shell brings it down.
	 * @param Ruin A ruin with sections.
	 * @param Point Middle of what wears it down.
	 * @param RadiusCm Reach; 0 means the whole ruin.
	 * @param OutHealth Health that section has left.
	 * @param OutMiddle Its middle.
	 * @return False when nothing is left.
	 */
	bool GetNextToWearDown(const AActor& Ruin, const FVector& Point, float RadiusCm, float& OutHealth, FVector& OutMiddle) const;

	/** @return Standing share of the walls, 0 to 1; host and guest. */
	float GetStandingShare(const AActor& Ruin) const;

	/** @return Health of all standing sections; host only. */
	float GetHealthLeft(const AActor& Ruin) const;

	/** @return Health of the whole house at the start; host and guest. */
	float GetTotalHealth(const AActor& Ruin) const;

	/** @return Whether this actor falls in sections. */
	static bool GetIsSectionRuin(const AActor& Actor);

	/**
	 * @brief The section whose walls are nearest to a place; the same number before and after the change to sections.
	 * @param Ruin A ruin with sections.
	 * @param Point World place, for example a flame on a wall top.
	 * @return INDEX_NONE when the actor is no ruin with sections.
	 */
	int32 GetSectionAt(const AActor& Ruin, const FVector& Point) const;

	/** @return False from the moment the section breaks loose; host and guest. */
	bool GetIsSectionStanding(const AActor& Ruin, int32 Section) const;

	/** @brief World boxes of what stands, one per section. */
	void GetStandingBoxes(const AActor& Ruin, TArray<FBox>& OutBoxes) const;

	/** @brief The house mesh while it is whole, the section meshes after the change. */
	void GetVisibleMeshes(const AActor& Ruin, TArray<UStaticMeshComponent*>& OutMeshes) const;

	/**
	 * @brief The rubble of all falls so far, one component per kind of stone. Custom data 0 of an instance is the world time
	 * at which it came to lie there; 0 when it lay there before this player joined.
	 */
	void GetRubbleMeshes(TArray<UStaticMeshComponent*>& OutMeshes) const;

	// It starts to crack; the fall follows within a second.
	FOnRuinSectionEvent OnSectionLoosened;

	// It lies on the ground as rubble and its navigation block is gone.
	FOnRuinSectionEvent OnSectionLanded;

	// Once per ruin: from the one house mesh to section meshes.
	FOnRuinSplit OnRuinSplit;

	// ---- Called by ADestructableEnvActor and URuinSectionComponent
	/**
	 * @brief Gives a house its section component when this map has a catalog that names it.
	 * @param House Any destructible actor, at its begin play.
	 * @return Null for everything that keeps dying as a whole.
	 */
	static URuinSectionComponent* AddSectionsTo(ADestructableEnvActor& House);

	/** @brief A wall the map drew as a mesh instance gets its own look now: it is hit, grown over or breaks. */
	void RevealBackWall(const AActor& House);
	/** @brief Removes the map's own navigation block at the place of a house's block that opens. */
	void RemoveMapNavBox(const FVector& Place);
	/** @brief A court that nobody could reach opens when a wall beside it is gone and units can really walk in from the street. Host. */
	void OpenCourtsBeside(const UBoxComponent& FallenWall);

	/** A court that has opened. */
	struct FOpenedCourt
	{
		FVector Gap = FVector::ZeroVector;
		// Level, from the street into the court.
		FVector Inward = FVector::ZeroVector;
		TArray<FBox> Blocks;
	};
	/** @return Every court that opened in this match, on the host; the tests drive a unit through one. */
	const TArray<FOpenedCourt>& GetOpenedCourts() const { return M_OpenedCourts; }

	/** @brief Starts one fall; without effects it goes straight to the rubble (a guest who joined again). */
	void StartFall(URuinSectionComponent& Ruin, const FRuinFall& Fall, bool bEffects);

	/** @return Falls that move right now; tests and cost records read it. */
	int32 GetActiveFalls() const { return M_Falls.Num() + M_NewFalls.Num(); }
	int32 GetRubbleCount() const;
	/** @return Game thread time of the falling since the last call; for the cost record of the tests. */
	double TakeCostSeconds()
	{
		const double Seconds = M_CostSeconds;
		M_CostSeconds = 0.;
		return Seconds;
	}
	double& GetCostSeconds() { return M_CostSeconds; }
	/** @return Seconds spent on this part since the match began. */
	double& GetPartSeconds(const ERuinCost Part) { return M_PartSeconds[int32(Part)]; }

	/**
	 * @brief Guest: one packet can bring the breaks of many houses. Those that this frame has no time for wait, in their order.
	 * @return True when this break waits and is applied in one of the next frames.
	 */
	bool PostponeBreak(URuinSectionComponent& Ruin, TConstArrayView<uint8> Bytes);
	/** @brief Applies at once what waits for this ruin. */
	void ApplyWaitingBreaks(const URuinSectionComponent& Ruin);
	/** @return Looks of broken ruins that still have to be prepared for the graphics card. */
	int32 GetWaitingLooks() const;
	/** @return False when this mesh would be drawn grey now; what is missing is prepared at once then. */
	bool GetIsLookReadyOrAsk(const UStaticMeshComponent& Mesh) const;
	bool GetIsLookReady(const UStaticMeshComponent& Mesh) const;
	const URuinFallCatalog* GetCatalog() const { return M_Catalog; }
	const URuinSectionComponent* FindSections(const AActor& Ruin) const;

#if WITH_DEV_AUTOMATION_TESTS
	/** @brief Test worlds have no map name, so no catalog of their own. */
	void SetCatalogForTest(URuinFallCatalog& Catalog);
#endif

private:
	/** Where the map draws a wall that has not been touched yet. */
	struct FBackWall
	{
		TWeakObjectPtr<ADestructableEnvActor> House;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Instances;
		int32 Index = INDEX_NONE;
	};

	/** Where a wall beside a closed court stood. */
	struct FCourtGap
	{
		TArray<FVector> Points;
		// From the middle of the wall to the ground beside it.
		FVector Side = FVector::ZeroVector;
		double HalfHeight = 0.;
		int32 Tries = 0;
	};

	void MakeHouses(UInstancedStaticMeshComponent& Instances, UClass& HouseClass);
	/** @brief The map ties banners, curtains and fires to the bare wall actor by tag; the house made from it takes the tag over. */
	void GiveHostTagsToHouses(UWorld& World);
	ADestructableEnvActor* FindBackHouseAt(const AActor& Owner, const FVector& Place) const;
	void WatchBackWalls();
	int32 FindClosedCourt(const FVector& Point) const;
	/** @brief Every two seconds after a fall beside a closed court: opens it once the navigation leads through the gap. */
	void TryCourtGaps();
	void OpenCourt(int32 First, const FVector& Gap, const FVector& Inward);
	static void ShowHouse(const FBackWall& Wall);

	struct FWaitingBreak
	{
		TWeakObjectPtr<URuinSectionComponent> Ruin;
		TArray<uint8> Bytes;
	};

	/** @return False when the ruins have had their share of this frame. */
	bool GetHasFrameTime();
	/** @brief Asked before breaking up, rubble and clearing away; the first in a tick may always go on, so nothing waits for ever. */
	bool TakeHeavyStep();
	void ApplyNextBreaks();

	const URuinSectionSet* FindSet(const AActor& Ruin) const;
	float FindGround(const URuinSectionComponent& Ruin, int32 Section) const;

	// ---- One fall
	void TickFall(FRuinActiveFall& Active, float DeltaTime);
	void HitGround(FRuinActiveFall& Active);
	void BreakUp(FRuinActiveFall& Active, bool bWithMeshes);
	void Land(FRuinActiveFall& Active);
	void EndFall(FRuinActiveFall& Active);
	void SinkHeap(URuinSectionComponent& Ruin);
	void HarmUnder(const FRuinActiveFall& Active);

	// ---- Look and sound, RuinFallImpact.cpp
	void StartCrackEffects(const FRuinActiveFall& Active);
	void StartMoveEffects(const FRuinActiveFall& Active);
	void StartImpactEffects(const FRuinActiveFall& Active);
	/** @brief Puffs from the joints while it cracks, a veil behind it while it falls. */
	void TickDust(FRuinActiveFall& Active, float DeltaTime);
	/** @return A place on the broken edge of the section. */
	static FVector FindJoint(const FRuinActiveFall& Active);
	void SpawnImpactClouds(const FRuinActiveFall& Active);
	/** @param bIsLarge The clouds of an impact have a limit of their own, however many puffs there are. */
	void SpawnDust(const FRuinActiveFall& Active, const FRuinDust& Look, const FVector& Place, float Scale, bool bIsLarge);
	void PlayFallSound(const FRuinActiveFall& Active, TObjectPtr<USoundBase> FRuinFallSounds::* Layer,
	                   USoundConcurrency* Limit) const;
	void ShakeCamera(const FRuinActiveFall& Active) const;
	bool GetIsNearCamera(const FVector& Place) const;
	void LeaveRubble(const FRuinActiveFall& Active);
	/** @brief Thick pieces of the wall itself, and for some upper street walls their balcony rail. */
	void LeaveBlocks(const FRuinActiveFall& Active, FRandomStream& Random, TFunctionRef<FVector(const FVector2D&)> OnGround);
	/** @param LandedAt World time for custom data 0 of the stone. */
	void AddRubble(UStaticMesh* Mesh, const FTransform& Place, float DrawDistance, float LandedAt);
	AActor* GetRubbleActor();
	float GetLandingTime(const FRuinActiveFall& Active) const;
	void RescanCover(const FRuinActiveFall& Active);

	UPROPERTY()
	TObjectPtr<URuinFallCatalog> M_Catalog;

	UPROPERTY()
	TObjectPtr<URuinLookWarmUp> M_LookWarmUp;

	UPROPERTY()
	TArray<FRuinActiveFall> M_Falls;

	// Join in the next tick: a fall can start another one while the list is walked.
	UPROPERTY()
	TArray<FRuinActiveFall> M_NewFalls;

	TArray<FBackWall> M_BackWalls;
	TArray<TWeakObjectPtr<UBoxComponent>> M_MapNavBoxes;
	TArray<TWeakObjectPtr<UBoxComponent>> M_ClosedCourts;
	TArray<FCourtGap> M_CourtGaps;
	TArray<FOpenedCourt> M_OpenedCourts;
	FTimerHandle M_CourtTimer;
	FTimerHandle M_BackWallTimer;

	// Holds all rubble, so it stays when a dead house is hidden.
	UPROPERTY()
	TObjectPtr<AActor> M_RubbleActor;

	UPROPERTY()
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> M_Rubble;

	// Next instance to use again, per mesh, once a mesh has all it may have.
	TMap<TObjectPtr<UStaticMesh>, int32> M_RubbleReuse;

	// When a unit was last struck, so one collapse of many sections does not count many times.
	TMap<TWeakObjectPtr<AActor>, double> M_LastHarm;

	TArray<double> M_PuffTimes;
	TArray<double> M_CloudTimes;
	// Falls whose bank of dust is still thick.
	TArray<double> M_BankTimes;
	double M_LastCoverScan = 0.;
	double M_CostSeconds = 0.;

	TArray<FWaitingBreak> M_WaitingBreaks;
	double M_PartSeconds[int32(ERuinCost::Num)] = {};
	// Work done before this frame, and the frame that belongs to it.
	double M_WorkBefore = 0.;
	uint64 M_WorkFrame = 0;
	bool bM_HasFreeStep = false;
};
