// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnHits.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnRules.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyRules.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertColumnPart.generated.h"

enum class EVelbertColumnPhase : uint8
{
	// Not asked for yet: the one in front still stands at the start.
	Waiting,
	Arriving,
	Driving,
	// Left the map, died or never came.
	Gone
};

/** One vehicle of the column. */
struct FVelbertColumnVehicle
{
	// The damage share of its type while it takes no harm; empty while shots hurt it.
	TOptional<float> KeptDamageShare;
	FEnemyPlacementUnit Kind;
	TWeakObjectPtr<AActor> Unit;
	EVelbertColumnPhase Phase = EVelbertColumnPhase::Waiting;
	FVelbertColumnWay Way;
	FVelbertProgress Progress;
	float UntilOrder = 0.f;
	float SecondsOnMap = 0.f;
	// Health at the last look, 0 to 1.
	float Health = 1.f;
	int32 SpawnTries = 0;
	bool bNeedsOrder = true;
	// Stands on purpose: behind another one, at the junction or at the lie.
	bool bIsStanding = false;
};

/**
 * @brief The inspection column: drives its road, climbs lie 3, looks and leaves. Tells the rules when it is attacked, when
 * it sees units of the player beside the road, and when it has left. Nobody fires at it without an order of the player, and
 * a shell that was meant for somebody else does it no harm: only an attack that the player ordered breaks the lie.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertColumnPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Step(float Seconds) override;

	bool GetIsOnMap() const;
	/** @return True while its first vehicle stands at the third lie. */
	bool GetIsLooking() const;
	bool GetHasLooked() const { return bM_HasEntered && M_LookLeft <= 0.f; }
	/** @return True once its first vehicle has been at the third lie, also when it had to flee before it had seen enough. */
	bool GetHasStoodAtLie() const { return bM_HasStoodAtLie; }
	/** @return Where its living vehicles are, the first one first. */
	TArray<FVector> GetVehiclePlaces() const;
	/** @return Where the unit of the player stands that the column sees now. */
	const TOptional<FVector2D>& GetSeenPlace() const { return M_SeenPlace; }
	/** @return The first vehicle that still lives, or null. */
	AActor* FindFirstVehicle() const;
	/** @brief Hurts the first vehicle as a unit of the player would (console). */
	void AttackNow();
	/** @brief Puts the column shortly before its exit (console). */
	void JumpToExit();
	FString Describe() const;

private:
	/** @brief From the announcement on its road is known, and a strike that is aimed at it counts. */
	void Prepare();
	/** @brief The state says it is on the map: from the event, or at once after a checkpoint. */
	void Enter();
	/** @brief The lie broke: weapons free, everybody out over the shortest way. */
	void StartFleeing();
	void TellGone();

	// ----- Spawning -----
	/** @brief One after the other, as soon as the one in front has made room. */
	void SpawnNext();
	void OnVehicleArrived(int32 Index, AActor* Unit);
	void SetPeaceful(AActor& Unit, bool bIsPeaceful);

	// ----- Driving -----
	void StepVehicle(int32 Index, float Seconds);
	/** @return True when the vehicle stands on purpose or has left the map; else it drives. */
	bool StepPoints(FVelbertColumnVehicle& Vehicle, AActor& Unit, float Seconds);
	bool GetIsOnLastLeg(const FVelbertColumnVehicle& Vehicle) const;
	/** @return How near its next point counts as there; more at the edge of the map while the player does not see it. */
	double GetReach(const FVelbertColumnVehicle& Vehicle, AActor& Unit) const;
	void LeaveMap(FVelbertColumnVehicle& Vehicle, AActor& Unit) const;
	bool GetMustStandBehind(int32 Index, const FVector& Place) const;
	void Stand(FVelbertColumnVehicle& Vehicle, AActor& Unit) const;
	void Drive(FVelbertColumnVehicle& Vehicle, AActor& Unit, float Seconds);
	/** @brief Lifts a vehicle that is stuck for good to its next point, when the player sees neither place. */
	void HelpStuck(FVelbertColumnVehicle& Vehicle, AActor& Unit);
	const TArray<FVector>& GetWay(const FVelbertColumnVehicle& Vehicle) const;
	/** @return True while the first vehicle is up at the lie and the others wait for it. */
	bool GetIsFirstUp() const;
	float GetYawAt(const TArray<FVector>& Way, int32 Next) const;

	// ----- Looking -----
	void Look();
	void WatchHealth();
	/** @brief Lets shots hurt the column only while an order, a strike or a mine of the player is meant for it. */
	void WatchIntent();
	void SetHarmless(bool bIsHarmless);
	/** @return The unit or mine of the player that is meant for the column now, or null. */
	const AActor* FindWhoMeansIt() const;
	/** @brief Lets hits count for so long. @param Who For the log. */
	void OpenWindow(float Seconds, const FString& Who);
	TArray<AActor*> GetLivingVehicles() const;
	void ListenToStrikes();
	void OnStrikeAimed(const FVector& LineStart, const FVector& LineEnd);
	void TellAttacked();
	/** @return A unit of the player that the column sees now, or nullptr. */
	const AActor* FindSeenUnit() const;
	/** @brief Keeps the place for the mark on the maps, and logs who was seen first, so that a lost lie can be explained. */
	void NoteSeen(const AActor* Unit);
	bool GetIsUnitSeen(const AActor& Unit) const;
	AActor* GetLiving(const FVelbertColumnVehicle& Vehicle) const;

	TArray<FVelbertColumnVehicle> M_Vehicles;
	FVelbertColumnPlan M_Plan;
	float M_SecondsOnMap = 0.f;
	float M_LookLeft = 0.f;
	float M_UntilLook = 0.f;
	bool bM_IsPrepared = false;
	bool bM_HasEntered = false;
	bool bM_HasStoodAtLie = false;
	bool bM_IsFleeing = false;
	bool bM_IsAttackTold = false;
	// Seconds in which hits still count: shells of an order that just ended, bombs of a strike that is on its way.
	float M_MeantLeft = 0.f;
	// Whose act that was.
	FString M_MeantBy;
	FVelbertColumnHits M_Hits;
	bool bM_IsHarmless = true;
	bool bM_ListensToStrikes = false;
	TOptional<FVector2D> M_SeenPlace;
	bool bM_IsGoneTold = false;
};
