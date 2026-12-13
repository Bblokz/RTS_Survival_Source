#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "SkirmishConstructionComponent.generated.h"

class ABuildingExpansion;
class ASkirmishEnemyController;
class UEnemyStrategicAIComponent;
enum class ESkirmishBuildFocus : uint8;
enum class ESkirmishPersonality : uint8;

namespace SkirmishConstruction
{
	extern const FName ExpansionTruckTag;
	extern const FName OutpostTag;
	TArray<EBuildingExpansionType> MakeBuildOrder(ESkirmishBuildFocus Focus, ESkirmishPersonality Personality);
}

/** One construction queue of the Soviet skirmish AI: the structure it raises and the staged build time. */
struct FSkirmishConstructionSlot
{
	TWeakObjectPtr<ABuildingExpansion> Building;
	float StartTime = 0.f;
	float Duration = 0.f;
	// The defense line slot the structure stands on; (INDEX_NONE, INDEX_NONE) for any other site.
	FIntPoint DefenseLineSlot = FIntPoint(INDEX_NONE, INDEX_NONE);

	bool GetIsBusy() const { return Duration > 0.f; }
	void Reset() { *this = FSkirmishConstructionSlot(); }
};

/**
 * @brief Builds and rebuilds the Soviet base for one skirmish controller using its construction budget.
 * A standing construction crane opens a second queue that only builds defenses, next to the base queue; the base queue
 * spends first, so the crane never starves the next base building.
 * Pits go on the free slots of the defense lines first (USkirmishDefenseLineComponent), joined to their trench; other
 * buildings keep off the lines and their slots.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API USkirmishConstructionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetStartingBuildingPoints() const { return M_StartingBuildingPoints; }
	int32 GetConstructedBuildingCount() const { return M_ConstructedBuildingCount; }
	// Defenses finished by the crane's queue.
	int32 GetCraneDefenseCount() const { return M_CraneDefenseCount; }
	// Anti-air positions started because of perceived air attacks (USkirmishPerceptionComponent), in either queue.
	int32 GetAntiAirPositionsStarted() const { return M_Reactions.AntiAirPositionsStarted; }
	bool GetIsCraneQueueBusy() const { return M_CraneSlot.GetIsBusy(); }
	/** Building points the base queue saved for its next structure at the last think; the wall ring spends above it. */
	int32 GetReservedBuildingPoints() const { return M_ReservedBuildingPoints; }

	/**
	 * @brief The planner's footprint of a building type, so the wall ring can enclose what the planner built.
	 * @param Type The building type.
	 * @param OutHalfExtent Half size of the footprint box.
	 * @param OutOffset Local XY of the box centre.
	 * @param bOutFacesThreat True for pits, bunkers and gun positions.
	 * @return False for a type the planner never builds.
	 */
	static bool GetRecipeFootprint(EBuildingExpansionType Type, FVector2D& OutHalfExtent, FVector2D& OutOffset,
	                               bool& bOutFacesThreat);
	/** Where structures of this AI stood only briefly before they were lost: the planner keeps clear of them a while. */
	TArray<FVector> GetLostStructureSpots() const;
	/** Hostile structures that stood close to a structure this AI lost away from home: its attackers, now known. */
	TArray<FVector> GetRevealedThreats() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	void Think();
	void UpdateExpansion(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);
	void DeployExpansionOutpost(const ASkirmishEnemyController& Controller, AActor& Truck, float Now);
	void AdvanceExpansionTruck(const ASkirmishEnemyController& Controller, AActor& Truck, float Now);

	struct FExpansionJourney
	{
		TWeakObjectPtr<AActor> Truck;
		FTransform Site;
		FVector Field = FVector::ZeroVector;
		float StartedAt = 0.f;
	};
	FExpansionJourney M_Expansion;
	FSkirmishConstructionSlot M_OutpostSlot;
	float M_NextExpansionReview = 0.f;

	/** A finished structure watched until it is lost: early losses mark their spot, any loss reveals its attackers. */
	struct FWatchedStructure
	{
		TWeakObjectPtr<ABuildingExpansion> Building;
		FVector Location = FVector::ZeroVector;
		float FinishedAt = 0.f;
		// Nearer home than any outpost when it stood: part of the home base, rebuilt where it stood when lost.
		bool bAtHome = true;
	};
	/** Where a structure was lost soon after it stood, kept clear until ClearUntil (game seconds). */
	struct FLostStructureSpot
	{
		FVector Location = FVector::ZeroVector;
		float ClearUntil = 0.f;
	};
	TArray<FWatchedStructure> M_WatchedStructures;
	TArray<FLostStructureSpot> M_LostStructureSpots;
	// Same shape: a revealed attacker's location and until when the planner keeps its distance.
	TArray<FLostStructureSpot> M_RevealedThreats;
	/**
	 * @brief Notes structures lost within a short time of standing. Something the AI has not scouted (a placed enemy pit
	 * beside an outpost) kills them there; without this the planner rebuilt the same slot every half minute.
	 */
	void UpdateLostStructures(float Now);
	/** @return Whether home is nearer the building than any of the player's standing outposts. */
	bool IsNearestAnchorHome(const ABuildingExpansion& Building, int32 Player) const;

	/** @return Whether the slot's structure finished standing this think. */
	bool UpdateConstructionSlot(FSkirmishConstructionSlot& Slot, float Now, int32 Player);

	/** @return Building points the base queue saves for its next structure (0 when it started one or wants none). */
	int32 TryStartNextBuilding(ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now);

	/**
	 * @brief Lets a standing construction crane start one more defense in its own queue.
	 * @param ReservedPoints What the base queue saves for; the crane only spends above it.
	 */
	void TryStartCraneDefense(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
	                          float Now, int32 ReservedPoints);
	void SetCraneWorking(const bool bWorking);

	EBuildingExpansionType ChooseNextBuilding(const ASkirmishEnemyController& Controller) const;

	/** What the planner builds because of what the AI perceived (USkirmishPerceptionComponent), next to its build order. */
	struct FPerceptionReactions
	{
		// The queue's last start was a reaction: its usual choice gets the next turn.
		bool bBaseQueueTookLastTurn = false;
		bool bCraneQueueTookLastTurn = false;
		int32 AntiAirPositionsStarted = 0;
		// Counted beside the survey by building type, so a wrongly typed Blueprint cannot be built without end.
		TArray<TWeakObjectPtr<ABuildingExpansion>> AntiAirPositions;
	};
	FPerceptionReactions M_Reactions;

	/**
	 * @return The building the perception component asks for now (an anti-air position while the AI has fewer than
	 * the air attacks call for); invalid when nothing is perceived, before the barracks, or after a failed placement.
	 */
	EBuildingExpansionType ChooseReactionBuilding(const ASkirmishEnemyController& Controller, float Now) const;
	/** @param SurveyedPositions Anti-air positions the world survey counted by type. */
	int32 GetAntiAirPositionCount(int32 SurveyedPositions) const;
	void OnReactionBuildingStarted(const ASkirmishEnemyController& Controller, const FSkirmishConstructionSlot& Slot,
	                               const TCHAR* Queue);
	/**
	 * @brief Lets the crane queue raise a reaction building when the base queue has not started it.
	 * @param ReservedPoints What the base queue saves for; the crane only spends above it.
	 * @param Crane The standing crane that animates while the building rises.
	 * @return Whether the crane queue started one.
	 */
	bool TryStartCraneReaction(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, float Now,
	                           int32 ReservedPoints, ABuildingExpansion* Crane);
	bool TryStartBuilding(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
	                      EBuildingExpansionType Type, float Now, FSkirmishConstructionSlot& Slot);
	/** @param OutDefenseLineSlot Set when the site is a defense line slot (USkirmishDefenseLineComponent). */
	TOptional<FTransform> FindPlacement(const ASkirmishEnemyController& Controller, EBuildingExpansionType Type,
	                                    FIntPoint& OutDefenseLineSlot) const;

	UPROPERTY(EditAnywhere, Category="Skirmish Construction", meta=(ClampMin="0"))
	int32 M_StartingBuildingPoints = 32;

	UPROPERTY(EditAnywhere, Category="Skirmish Construction", meta=(ClampMin="0"))
	float M_BuildingPointsPerMinute = 18.f;

	FSkirmishConstructionSlot M_BaseSlot;
	// Defenses only; open while a construction crane stands.
	FSkirmishConstructionSlot M_CraneSlot;
	// The crane that animates while the crane queue builds.
	TWeakObjectPtr<ABuildingExpansion> M_WorkingCrane;

	FTimerHandle M_ThinkTimer;
	float M_PreviousThinkTime = 0.f;
	float M_PassivePointRemainder = 0.f;
	int32 M_ConstructedBuildingCount = 0;
	int32 M_CraneDefenseCount = 0;
	int32 M_ReservedBuildingPoints = 0;
	TMap<EBuildingExpansionType, float> M_NextPlacementAttempt;
};
