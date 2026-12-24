// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceTypes.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"

#include "EnemyAceEncounter.generated.h"

class AEnemyAceEncounter;
class AEnemyController;
class ATankMaster;
class UEnemyAceComponent;
class UW_EnemyAcePlate;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEnemyAceEncounterEvent, AEnemyAceEncounter*, Encounter);

/** One unit of the ace's escort and where it waits. */
USTRUCT(BlueprintType)
struct FEnemyAceEscortPost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Escort")
	FEnemyPlacementUnit Unit;

	// Relative to the encounter; drag the widget to move the unit and rotate it to turn it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Escort", meta = (MakeEditWidget = "true"))
	FTransform Post;
};

/** Everything that defines one meeting with an ace; positions are relative to the encounter. */
USTRUCT(BlueprintType)
struct FEnemyAceMeeting
{
	GENERATED_BODY()

	// She stands on the encounter and faces along its arrow (+X).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace")
	FEnemyPlacementUnit AceUnit = FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_KV_5);

	// Where she leaves the map. Keep it reachable for a heavy tank; the distance decides how long the chase lasts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace", meta = (MakeEditWidget = "true"))
	FVector ExitPoint = FVector(-12000.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace")
	FEnemyAceSettings Settings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace")
	FEnemyAceTexts Texts;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace")
	TArray<FEnemyAceEscortPost> Escorts;
};

/** Minimap icons and the name plate the player sees of one meeting. */
USTRUCT()
struct FEnemyAceDisplay
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UW_EnemyAcePlate> Plate = nullptr;

	FName AceIconId = NAME_None;
	FName ExitIconId = NAME_None;
	bool bWasSighted = false;
};

/**
 * @brief Placed in a mission map for one meeting with a named enemy tank commander: spawns her tank and escort, shows
 * her name plate once seen, and when she is badly hurt sends her to the exit while the escort blocks the player.
 * Bind OnAceEscaped / OnAceKilled for the outcome; exactly one of them is called.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API AEnemyAceEncounter : public AEnemyPlacementActor
{
	GENERATED_BODY()

public:
	AEnemyAceEncounter();

	/** @brief Spawns the ace and her escort; does nothing when already spawned. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Ace")
	void StartEncounter();

	/** @brief Sets up an encounter spawned from code; call before StartEncounter. */
	void ConfigureEncounter(const FName NewAceId, const FEnemyAceMeeting& NewMeeting);

	/** @brief Removes the ace, the escort and everything on screen without an outcome. */
	void RemoveEncounter();

	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Ace")
	EEnemyAceState GetAceState() const { return M_State; }

	// Null before she spawned and after she left or died.
	ATankMaster* GetAceTank() const { return M_AceTank.Get(); }
	UEnemyAceComponent* GetAceComponent() const { return M_AceComponent.Get(); }
	const TArray<TWeakObjectPtr<AActor>>& GetEscorts() const { return M_Escorts; }
	UW_EnemyAcePlate* GetPlate() const { return M_Display.Plate; }
	FVector GetExitLocation() const;

	UPROPERTY(BlueprintAssignable, Category = "Ace")
	FOnEnemyAceEncounterEvent OnAceBrokeOff;

	UPROPERTY(BlueprintAssignable, Category = "Ace")
	FOnEnemyAceEncounterEvent OnAceEscaped;

	UPROPERTY(BlueprintAssignable, Category = "Ace")
	FOnEnemyAceEncounterEvent OnAceKilled;

	virtual FColor GetPlacementColor() const override;
	virtual FString GetConfigurationProblem() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FString GetPlacementKindName() const override { return TEXT("ENEMY ACE"); }
	virtual FName GetPlacementId() const override { return AceId; }
	virtual void BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const override;
	virtual void OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty) override;

	// Shown above the actor in the editor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ace")
	FName AceId = TEXT("Widow");

	// Off: a mission calls StartEncounter.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ace")
	bool bStartOnBeginPlay = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ace", meta = (ShowOnlyInnerProperties))
	FEnemyAceMeeting Meeting;

private:
	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_AceTank = nullptr;

	UPROPERTY()
	TWeakObjectPtr<UEnemyAceComponent> M_AceComponent = nullptr;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_Escorts;

	UPROPERTY()
	FEnemyAceDisplay M_Display;

	EEnemyAceState M_State = EEnemyAceState::Fighting;
	FTimerHandle M_DisplayTimerHandle;
	FTimerHandle M_ClosePlateTimerHandle;
	bool bM_HasStarted = false;

	// ----- Spawning -----
	/**
	 * @brief Asks the async spawner for one unit of the encounter.
	 * @param Unit What to spawn.
	 * @param WorldPost Where it stands and faces.
	 * @param SpawnId AceSpawnId for the ace, otherwise the index of the escort post.
	 */
	void SpawnUnit(const FEnemyPlacementUnit& Unit, const FTransform& WorldPost, const int32 SpawnId);
	void HandleUnitSpawned(AActor* SpawnedUnit, const int32 SpawnId);
	void StartAce(ATankMaster& AceTank);

	// ----- Meeting -----
	void OnAceStateChanged(const EEnemyAceState NewState);
	void OnAceKill(const int32 KillCount);
	void HandleBreakOff();
	void HandleMeetingOver(const FText& LastLine, const FText& Outcome);
	void SendEscortToBlock();
	/** @return Flat direction from the ace to the closest tank of a human player, or away from the exit without one. */
	FVector GetDirectionToPursuer() const;

	// ----- Display -----
	void StartDisplayTimer();
	void UpdateDisplay();
	void ShowAceOnScreen();
	void UpdateAceIcon();
	void ShowRadioLine(const FText& Line) const;
	void RemoveMiniMapIcons();
	void RemovePlate();
	void ScheduleRemovePlate();
};
