// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/Units/Aircraft/AircraftRunway/AircraftRunwayTakeOff.h"

#include "EnemyRunwaySortieBase.generated.h"

class AAircraftMaster;
class AEnemyController;
class UEnemyRunwayTakeOffCinematic;
enum class EEnemyRunwayTakeOffCinematicState : uint8;
class UEnemyRunwaySortieData;
struct FEnemyRunwaySortieLevel;
class USoundBase;
class UTexture2D;
struct FStreamableHandle;

/** What one sortie strafes: the player HQ or one player unit, followed while it lives. */
USTRUCT()
struct FEnemyRunwaySortieTarget
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> TargetActor = nullptr;

	// Where the target was last seen; used once it is gone.
	FVector LastKnownLocation = FVector::ZeroVector;
	bool bM_IsPlayerHQ = false;
};

/**
 * @brief Placed on a mission map as an enemy airstrip whose attack aircraft take off on the runway (no VTOL): from the
 * actor (roll start) to LiftOffPoint, then through the ClimbOutPoints. Once started (StartRunwaySorties, e.g. by the
 * Berlin alarm) every sortie strafes the player HQ or a player unit, hunts, then leaves over the map edge; the next
 * sortie follows a pause after the last aircraft is gone. Balance lives in SortieData.
 * @note SortieData: set the data asset on the placed actor.
 */
UCLASS(Blueprintable)
class AEnemyRunwaySortieBase : public AEnemyPlacementActor
{
	GENERATED_BODY()
	friend class FCoopEnemyPolicy;
public:
	AEnemyRunwaySortieBase();

	/** @brief Starts the countdown to the first sortie (FirstSortieDelaySeconds); does nothing while running. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Runway Sorties")
	void StartRunwaySorties();

	/** @brief No new sortie starts; aircraft in the air finish theirs. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Runway Sorties")
	void StopRunwaySorties();

	/**
	 * @brief StartRunwaySorties on every runway sortie base in the world.
	 * @param WorldContextObject Any object in the mission world.
	 * @return Bases started now.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Runway Sorties",
		meta = (WorldContext = "WorldContextObject"))
	static int32 StartAllRunwaySorties(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Runway Sorties")
	int32 GetSortieCount() const { return M_SortieCount; }

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Runway Sorties")
	int32 GetActiveAircraftCount() const;

	// The first take-off's shot (SortieData->FirstTakeOffCinematic) once it began; null before or when it is off.
	UEnemyRunwayTakeOffCinematic* GetTakeOffCinematic() const { return M_TakeOffCinematic; }

	virtual FColor GetPlacementColor() const override;
	virtual FString GetConfigurationProblem() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FString GetPlacementKindName() const override;
	virtual FName GetPlacementId() const override { return SortieId; }
	virtual UTexture2D* GetEditorSpriteTexture() const override;
	virtual void BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const override;
	virtual void OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty) override;
	virtual void OnEnemyAINeverReady() override;

	// Name shown above the actor in the editor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties")
	FName SortieId = NAME_None;

	// Aircraft per difficulty, pace, targets, take-off tuning and voice lines.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties")
	TObjectPtr<UEnemyRunwaySortieData> SortieData = nullptr;

	// Off: waits until a mission calls StartRunwaySorties (Berlin: the Reichstag alarm).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties")
	bool bStartOnBeginPlay = false;

	// Where the wheels leave the runway (relative to the actor, which stands at the roll start; drag the diamond).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties|Points", meta = (MakeEditWidget = "true"))
	FVector LiftOffPoint = FVector(15000.f, 0.f, 0.f);

	// The climb after lift-off (relative; drag the diamonds; Z is the height): over obstacles first, the last one at
	// the height the aircraft cruise on from.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> ClimbOutPoints;

	// Optional (relative): where the aircraft leave the map after the sortie, the one nearest their target. Empty: the
	// enemy aircraft map edge every enemy air strike uses.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties|Points", meta = (MakeEditWidget = "true"))
	TArray<FVector> ExitPoints;

	// Optional: no sortie starts once this actor is destroyed (the airstrip's command post or fuel dump).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Runway Sorties")
	TObjectPtr<AActor> SortiesOnlyWhileAlive = nullptr;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UTexture2D> M_SortieSprite = nullptr;
#endif

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;

	// Copied once from the template ability (StrafeTemplateAbility): aircraft class and strafe tuning.
	UPROPERTY()
	FAircraftStrafingGlobalAbilitySettings M_StrafeSettings;

	UPROPERTY()
	TSubclassOf<AAircraftMaster> M_AircraftClass = nullptr;

	TSharedPtr<FStreamableHandle> M_AircraftClassLoadHandle;

	// The aircraft of the running sortie that are still in the world (rolling, flying or crashing).
	UPROPERTY()
	TArray<TWeakObjectPtr<AAircraftMaster>> M_ActiveAircraft;

	UPROPERTY()
	FEnemyRunwaySortieTarget M_Target;

	FTimerHandle M_NextSortieTimerHandle;
	FTimerHandle M_NextTakeOffTimerHandle;

	// Shot of the first take-off; created once, for the first aircraft of the first sortie.
	UPROPERTY()
	TObjectPtr<UEnemyRunwayTakeOffCinematic> M_TakeOffCinematic = nullptr;

	// The running sortie's take-off lines wait for the take-off shot to be over (a takeover stops portraits).
	bool bM_TakeOffLinesHeldForCinematic = false;

	int32 M_SortieCount = 0;
	int32 M_AircraftLeftToLaunch = 0;
	int32 M_LastPilotLineIndex = INDEX_NONE;
	int32 M_LastAnnouncerLineIndex = INDEX_NONE;
	bool bM_IsRunning = false;
	bool bM_SortieInProgress = false;

	bool GetIsValidSortieData() const;
	bool GetAreSortiesAllowed() const;
	const FEnemyRunwaySortieLevel* GetCurrentLevel() const;

	// ----- Aircraft template -----
	/** @return False when the template ability or its aircraft class is missing (error reported). */
	bool TryCopyStrafeTemplate();
	void RequestAircraftClassThenLaunch();

	// ----- Sorties -----
	void LaunchSortie();
	void LaunchNextAircraft();
	AAircraftMaster* SpawnAircraftOnRunway();
	FAircraftRunwayTakeOffRoute BuildTakeOffRoute() const;
	void ScheduleNextSortie();
	void EndSortieIfDone();
	void HandleAircraftAirborne(AAircraftMaster* Aircraft);
	UFUNCTION()
	void HandleAircraftDestroyed(AActor* DestroyedActor);

	/**
	 * @brief Orders the strafe run over the sortie's target; the aircraft hunts on its own after the first run and
	 * leaves for the exit when the sortie's time is up.
	 */
	void IssueStrafe(AAircraftMaster* Aircraft);

	// ----- Targets -----
	void PickSortieTarget();
	FVector GetSortieTargetLocation();
	AActor* FindPlayerHQ() const;
	AActor* FindRandomPlayerUnit() const;
	FVector GetExitLocation(const FVector& TargetLocation) const;

	// ----- First take-off cinematic -----
	/** @return True when the next take-off is to be filmed: the shot is on and was never begun. */
	bool GetShouldFilmNextTakeOff() const;
	void BeginTakeOffCinematic(AAircraftMaster* Aircraft, const FAircraftRunwayTakeOffRoute& Route);
	void HandleTakeOffCinematicOver(EEnemyRunwayTakeOffCinematicState State);
	void ReleaseHeldTakeOffLines();

	// ----- Voice -----
	void PlayTakeOffLines();
	/** @return A random line, not the last one twice in a row; null when there are none. */
	static USoundBase* PickLine(const TArray<TObjectPtr<USoundBase>>& Lines, int32& InOutLastIndex);
};
