// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyPlan.h"

#include "CoopParisCrownKeeper.generated.h"

struct FCoopParisMap;
class ASupplyPoint;

/** Units that go to one crown together. */
struct FCoopParisCaptureGroup
{
	ECoopParisCrown Target = ECoopParisCrown::Tower;
	TArray<TWeakObjectPtr<AActor>> Units;
	int32 Id = 0;
	// Units that were called in and have not appeared yet.
	int32 Awaited = 0;
	// Unset until the first unit has looked for a road.
	TOptional<FVector> Assembly;
	bool bIsGathering = true;
	double PhaseStartedAt = 0.0;
};

/**
 * @brief Replaces the supply capture of a normal skirmish side in Coop_Paris: garrisons for the three crowns and groups
 * that take a lost crown back together. Its units are out of the pool and tagged, so no attack or defence takes them.
 */
UCLASS()
class UCoopParisCrownKeeper : public USkirmishSupplyCaptureComponent
{
	GENERATED_BODY()

public:
	/** Lets the Soviets capture the crowns and sends for the first garrisons. */
	void StartKeeping(const FCoopParisMap& Map, const FCoopParisEnemyPlaces& Places, const FCoopParisEnemyPace& Pace);

	/** Call once a second. */
	void Step(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace);

	/** For the retreat: forgets every unit without giving it back to the pool. */
	void Dismiss();

	/** @return Whether the unit stands at or attacks a crown, so that growth around it does not send it away. */
	bool GetIsFightingForCrown(const AActor& Unit) const;

	int32 GetCounterattackCount() const { return M_Counterattacks; }
	/** @return The groups on their way to a crown. The long test match follows them. */
	const TArray<FCoopParisCaptureGroup>& GetGroups() const { return M_Groups; }

protected:
	virtual void BeginPlay() override;

private:
	using FUnits = TArray<TWeakObjectPtr<AActor>>;

	void SpawnGarrison(ECoopParisCrown Crown, int32 Size);
	/** Squads at the door of the last metro station. The keeper holds them like a garrison: no attack takes them. */
	void SpawnMetroGuards(const FCoopParisMap& Map, int32 Size);
	void OnGarrisonUnitReady(TOptional<ECoopParisCrown> Crown, AActor& Unit);
	void OnGroupUnitReady(int32 GroupId, AActor& Unit);

	/** @brief A garrison ends with its crown: under growth it just goes back to the pool, after a lost fight it leaves first. */
	void ReleaseGarrisons(const FCoopParisEnemyView& View);
	/** @brief Sends the last units of a lost garrison to a gathering place near the crown. They fight again in the next group. */
	void LeaveCrown(ECoopParisCrown Crown);
	void StepGroups(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace);
	/** @return Whether the group is done and must be forgotten. */
	bool TryFinishGroup(FCoopParisCaptureGroup& Group, const FCoopParisEnemyPace& Pace);
	/** Sends the group on to its crown once it is complete, has waited long enough or a nest woke beside it. */
	void StepGathering(FCoopParisCaptureGroup& Group, uint8 Nests) const;
	void TryCounterattack(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace);
	/** @brief Nothing can be taken back now: a raid goes instead when a crown was spared. Sets the time of the next try. */
	void AnswerWithoutTarget(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace);
	void StartGroup(ECoopParisCrown Target, uint8 Nests, const TArray<AActor*>& Units, int32 CalledIn);
	/** Fills a group up with fresh units, a tank first: the base alone rarely has a real group to spare. */
	void CallInForGroup(FCoopParisCaptureGroup& Group, int32 Units);
	/** Tops up the garrisons of crowns that the Soviets hold away from living nests. */
	void ReinforceGarrisons(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace);
	void KeepInCircles();
	/** Sends idle units of a gathering group on their way again. */
	void SendToAssembly(FCoopParisCaptureGroup& Group) const;

	/** @return A gathering place with a road to the crown; unset when the group must go there directly. */
	TOptional<FVector> FindAssembly(ECoopParisCrown Target, uint8 Nests, AActor& Unit) const;
	/** Sends a unit of a group to the gathering place, or to the crown when there is none or the group has left it. */
	void SendGroupUnit(FCoopParisCaptureGroup& Group, AActor& Unit) const;
	void Release(const TWeakObjectPtr<AActor>& Unit) const;
	void ReleaseAll(FUnits& Units) const;
	static void ForgetDead(FUnits& Units);
	bool SendToCrown(AActor& Unit, ECoopParisCrown Crown) const;
	bool GetIsInCircle(AActor& Unit, ECoopParisCrown Crown) const;
	bool GetIsHeldHome() const;
	double GetNow() const;
	int32 GetPlayer() const;

	TWeakObjectPtr<ASupplyPoint> M_Crowns[CoopParis::CrownCount];
	FUnits M_Garrisons[CoopParis::CrownCount];
	TArray<FCoopParisCaptureGroup> M_Groups;
	FCoopParisEnemyPlaces M_Places;
	FUnits M_MetroGuards;
	int32 M_Attacks[CoopParis::CrownCount] = {};
	int32 M_LastGroupId = 0;
	uint8 M_Nests = 0;
	double M_NextCounterattack = 0.0;
	double M_NextReinforcement = 0.0;
	double M_NextCircleCheck = 0.0;
	int32 M_Counterattacks = 0;
	bool bM_IsKeeping = false;
};
