// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/ERTSRadiusType.h"
#include "RecoveryCrewComponent.generated.h"

class ANomadicVehicle;
class ASquadController;
class ATankMaster;
class URTSRadiusPoolSubsystem;
class USelectionComponent;
struct FStreamableHandle;

/** What the Recovery Crews field kit puts outside a factory; set on the kit's TEBP. */
USTRUCT(BlueprintType)
struct FRecoveryCrewSettings
{
	GENERATED_BODY()

	// Three repair Scavengers that cannot die, cannot be selected and never fire (Squad_Ger_RecoveryCrew).
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSoftClassPtr<ASquadController> CrewSquadClass = TSoftClassPtr<ASquadController>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/FieldKits/RecoveryCrew/Squad_Ger_RecoveryCrew."
		"Squad_Ger_RecoveryCrew_C")));

	// Vehicles inside this distance of the factory's centre are repaired; also the size of the ground disc.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "500.0"))
	float RepairRadiusCm = 2800.f;

	// A vehicle that drives this much past the radius while being repaired is let go.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0"))
	float LeaveRadiusMarginCm = 300.f;

	// How often the crew looks for a damaged vehicle and checks the one it repairs.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.1"))
	float SearchIntervalSeconds = 1.f;

	// The crew waits beside the factory's exit, this far to its side, so new vehicles drive out past it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float PostSideOffsetCm = 650.f;

	// An idle crew further than this from its post walks back to it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "50.0"))
	float ReturnToPostDistanceCm = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ERTSRadiusType YardRadiusType = ERTSRadiusType::FullCircle_RecoveryCrewYard;
};

/** Where the crew of one factory is in its life. */
UENUM()
enum class ERecoveryCrewState : uint8
{
	// The kit is not researched, or the factory is a truck: no crew.
	NoCrew,
	// The crew's squad is spawned; its soldiers are still loading.
	Spawning,
	// The crew waits at its post or repairs.
	Working
};

/**
 * @brief The Recovery Crews field kit on one Light Steel Forge or Medium Tank Factory (added by UTE_RecoveryCrewKit).
 * While the factory stands as a building it keeps a 3-man Scavenger crew outside, beside the exit. The crew repairs
 * the owner's damaged vehicles within RepairRadiusCm of the factory, the most damaged first, and walks back to its
 * post when none is left. Its soldiers cannot die, cannot be selected and never fire (their Blueprint sets that), so
 * the crew is removed only here: when the factory packs up or dies. A cancelled pack-up brings it back.
 * While the factory is selected, a ground disc shows the repair range.
 * @note The kit may be researched while the factory is still a truck; the crew then comes when it deploys.
 */
UCLASS(ClassGroup=(Custom))
class RTS_SURVIVAL_API URecoveryCrewComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URecoveryCrewComponent();

	/**
	 * @brief Turns the kit on for this factory: binds to its deploy, pack-up, death and selection, and spawns the crew
	 * when the factory stands. A second call only takes the new settings.
	 * @param Settings The kit's settings from its TEBP.
	 */
	void ApplyKit(const FRecoveryCrewSettings& Settings);

	bool GetIsKitApplied() const { return bM_IsKitApplied; }
	ERecoveryCrewState GetCrewState() const { return M_State; }
	ASquadController* GetCrew() const { return M_Crew.Get(); }
	AActor* GetRepairTarget() const { return M_RepairTarget.Get(); }
	bool GetIsShowingYardRadius() const { return M_RadiusId > 0; }
	float GetRepairRadius() const { return M_Settings.RepairRadiusCm; }
	/** @return The navmesh spot beside the factory's exit where the idle crew waits. */
	FVector GetCrewPostLocation() const;
	/** @return How many crews this factory spawned in total; a redeploy adds one, a second apply none. */
	int32 GetCrewsSpawnedCount() const { return M_CrewsSpawnedCount; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	FRecoveryCrewSettings M_Settings;

	bool bM_IsKitApplied = false;
	ERecoveryCrewState M_State = ERecoveryCrewState::NoCrew;
	int32 M_CrewsSpawnedCount = 0;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Factory;

	UPROPERTY()
	TWeakObjectPtr<USelectionComponent> M_FactorySelection;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Crew;

	// The vehicle the crew repairs now; empty while it waits or walks back.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_RepairTarget;

	UPROPERTY()
	TWeakObjectPtr<URTSRadiusPoolSubsystem> M_RadiusPoolSubsystem;

	int32 M_RadiusId = INDEX_NONE;

	FTimerHandle M_CrewTickHandle;
	TSharedPtr<FStreamableHandle> M_CrewClassLoadHandle;

	FDelegateHandle M_FinishedBuildingHandle;
	FDelegateHandle M_ConvertToVehicleHandle;
	FDelegateHandle M_CancelledConvertHandle;
	FDelegateHandle M_FactoryDiesHandle;
	FDelegateHandle M_SelectedHandle;
	FDelegateHandle M_DeselectedHandle;
	FDelegateHandle M_CrewLoadedHandle;

	void BindToFactory();
	void UnbindFromFactory();

	void OnFactoryFinishedBuilding();
	void OnFactoryStartsPackingUp();
	void OnFactoryPackUpCancelled();
	void OnFactoryDies();

	/** Spawns the crew when the kit is on, the factory stands and it has none; loads the squad class first. */
	void TrySpawnCrew();
	void SpawnCrewOfLoadedClass();
	void OnCrewFullyLoaded(ASquadController* Crew);
	/** Locks every soldier's weapon and keeps the squad from going after enemies on its own. */
	void MakeCrewNonCombatant(ASquadController& Crew) const;
	/** Destroys the crew without a death: no announcer, no corpses. */
	void RemoveCrew();

	void TickCrew();
	void TickCrew_KeepOrDropRepairTarget(ASquadController& Crew);
	void TickCrew_StartRepairOrReturn(ASquadController& Crew);
	/** @return The owner's damaged vehicle in range with the lowest health fraction; null when none. */
	ATankMaster* FindMostDamagedVehicleInRange() const;
	bool GetIsInRepairRange(const AActor& Vehicle, float ExtraMarginCm) const;
	bool GetIsCrewNearPost(ASquadController& Crew) const;

	void UpdateYardRadius();
	void ShowYardRadius();
	void HideYardRadius();
	bool GetShouldShowYardRadius() const;

	bool GetIsValidFactory() const;
	bool GetIsValidRadiusPoolSubsystem();
};
