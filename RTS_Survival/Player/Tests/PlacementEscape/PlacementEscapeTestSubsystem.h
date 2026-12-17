// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlacementEscapeTestSubsystem.generated.h"

class ABuildingExpansion;
class ACPPController;
class ANomadicVehicle;
class APlayerAimAbility;
class ASquadController;
class FPlacementEscapeTestLogCounter;
class UGlobalAbility;
class UW_BuildingUI_ItemPanel;
enum class EPlayerBuildingPreviewMode : uint8;


enum class EPlacementEscapeTestStage : uint8
{
	WaitingForStart,
	// The HQ unpacks; the second truck and the field construction squads spawn and settle.
	WaitingForBase,
	RunningCases,
	ExitPending,
	Finished
};


// Each right click case runs before its Escape case and records the end state the Escape case is compared with.
enum class EPlacementEscapeTestCase : uint8
{
	BxpRightClick,
	BxpEscape,
	BxpEscapeWhileLoading,
	NomadicRightClick,
	NomadicEscape,
	FieldConstructionRightClick,
	FieldConstructionEscape,
	AbilityAimRightClick,
	AbilityAimEscape,
	IdleEscape,
	Done
};

/**
 * @brief Headless check that Escape cancels a placement exactly like a right click: launch a map with
 * -PlacementEscapeValidate (-game -RenderOffscreen). It unpacks an HQ, starts the placement of a building
 * expansion, of a truck's building and of a field construction, cancels each with the right click and with Escape
 * through the functions the player controller Blueprint binds to input and compares what is left behind.
 * Logs RTS_PLACEMENT_ESCAPE_TEST CHECK PASS/FAIL lines and one RESULT line, then quits.
 */
UCLASS()
class UPlacementEscapeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	// ---- Bookkeeping ----
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void LogNote(const FString& Text) const;
	void EnterStage(const EPlacementEscapeTestStage NewStage);
	void Finish();
	void TickExitPending();
	void StartLogCounter();
	void StopLogCounter();
	int32 GetRequestInProgressErrorCount() const;
	ACPPController* GetController() const;
	double GetRealSeconds() const;
	double GetStepRealSeconds() const;
	void AdvanceStep();
	void FinishCase();
	/** @brief Logs CHECK FAIL <case>_setup with the reason and moves on to the next case. */
	void FailCaseSetup(const FString& Reason);
	FString GetCaseName() const;
	/** @return Whether the running case cancels with Escape; the other cases cancel with the right click. */
	bool GetIsEscapeCase() const;

	// ---- Start and world setup ----
	bool KeepGameRunning() const;
	void TickWaitingForStart();
	bool FindAnchor(FVector& OutAnchor) const;
	void RequestSpawns();
	void TickWaitingForBase();
	bool TickDeployAndGetIsBuilding(ANomadicVehicle* Truck);
	void TickRunningCases();
	/** @brief Ends whatever a case that ran out of time left open, so the next case starts clean. */
	void CleanUpAfterTimeout();

	// ---- Player input ----
	/** @return False when the controller has no parameterless UFUNCTION of that name. */
	bool CallControllerFunction(const TCHAR* FunctionName) const;
	bool RightClick() const;
	/** @return Whether enough frames passed since the last Escape for the controller to take a new press. */
	bool GetCanPressEscape() const;
	bool PressEscape();
	/**
	 * @brief Cancels the running placement the way the running case does: Escape or a right click.
	 * @return False when the controller lacks the input function.
	 */
	bool CancelPlacementOfCase();
	void SelectUnit(AActor* Unit) const;

	// ---- State the checks read ----
	bool ReadPreviewMode(EPlayerBuildingPreviewMode& OutMode) const;
	bool GetIsPreviewOff() const;
	/**
	 * @brief Compares the end state of an Escape case with the one its right click case recorded.
	 * @param EndState What the cancel left behind, as text.
	 * @param InOutReferenceEndState Written by the right click case, read by the Escape case.
	 */
	void RecordOrCompareEndState(const FString& EndState, FString& InOutReferenceEndState);
	/** @brief An Escape that cancelled a placement must not also open the escape menu, which pauses the game. */
	void CheckEscapeOpenedNoMenu();

	// ---- Building expansion cases ----
	void TickCase_Bxp();
	bool Bxp_StartPlacement();
	void Bxp_WaitUntilSpawned();
	void Bxp_CancelAndCheck();
	void Bxp_StartSecondPlacementAndCheck();
	void Bxp_CleanUp();
	void TickCase_BxpEscapeWhileLoading();
	bool GetIsBxpSlotFree(FString& OutDetails) const;
	bool GetHasBxpLookingForPlacement() const;
	/** @brief Removes an expansion a failed cancel left in the owner's slot, so the next case starts clean. */
	void Bxp_RemoveLeftover() const;

	// ---- Truck building cases ----
	void TickCase_Nomadic();
	void Nomadic_PressCreateBuilding();
	void Nomadic_CancelAndCheck();
	UW_BuildingUI_ItemPanel* GetBuildingPanel() const;
	bool CallBuildingPanelFunction(const TCHAR* FunctionName) const;
	/** @return The index of the button the building panel shows (construct, cancel, ...); INDEX_NONE when unreadable. */
	int32 ReadBuildingPanelButtonIndex() const;
	/** @return False when the controller's remembered truck could not be read. */
	bool ReadTruckSelectedForBuilding(const UObject*& OutTruck) const;

	// ---- Field construction cases ----
	void TickCase_FieldConstruction();
	/** @return False while a squad still loads; true with M_FieldSquad set, or unset when no squad can build. */
	bool FieldConstruction_TryPickSquad();
	void FieldConstruction_PressButton();
	void FieldConstruction_CancelAndCheck();
	/** @return False when the controller's field construction candidate could not be read. */
	bool ReadIsFieldConstructionCandidateSet(bool& bOutIsSet, FString& OutDetails) const;

	// ---- Aimed global ability cases (PlacementEscapeTestSubsystem_AbilityAim.cpp) ----
	void TickCase_AbilityAim();
	void AbilityAim_Arm();
	/** @return False with the reason when this map gives no global ability to aim. */
	bool AbilityAim_TryArm(FString& OutSkipReason);
	UGlobalAbility* AbilityAim_MakeAbility() const;
	void AbilityAim_CancelAndCheck();
	/** @brief The Escape after the one that cancelled the aim opens the escape menu, as with nothing to cancel. */
	void AbilityAim_SecondEscape();
	void AbilityAim_ThirdEscape();
	/** @brief Ends an aim a failed cancel left armed, so the next case starts clean. */
	void AbilityAim_CleanUp();
	/** @return Cooldown, charges and the player's amount of every resource the ability costs, as text. */
	FString AbilityAim_GetSpendState() const;
	/** @return False when the controller's aimed global ability could not be read. */
	bool ReadActiveGlobalAbility(const UObject*& OutAbility) const;
	APlayerAimAbility* FindAimActor() const;

	// ---- Escape without a placement ----
	void TickCase_IdleEscape();

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;

	// Stays a packed truck: the truck building cases place its building.
	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Truck;

	// Squads that may carry a field construction card entry; the first that does is used.
	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadController>> M_FieldSquadCandidates;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_FieldSquad;

	// The ability the aim cases arm; the controller only holds it weakly.
	UPROPERTY()
	TObjectPtr<UGlobalAbility> M_AimAbility;

	// The expansion the running case spawned for placement.
	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_Expansion;

	TSharedPtr<FPlacementEscapeTestLogCounter> M_LogCounter;

	EPlacementEscapeTestStage M_Stage = EPlacementEscapeTestStage::WaitingForStart;
	EPlacementEscapeTestCase M_Case = EPlacementEscapeTestCase::BxpRightClick;
	// The steps of a case start at 1.
	int32 M_Step = 1;

	double M_StageStartRealSeconds = 0.0;
	double M_CaseStartRealSeconds = 0.0;
	double M_StepStartRealSeconds = 0.0;

	FVector M_Anchor = FVector::ZeroVector;
	bool bM_HeadquartersDeployOrdered = false;
	double M_DeployOrderedRealSeconds = 0.0;
	bool bM_IsSuppressingErrorDialogs = false;
	// While a case has the escape menu open on purpose the game stays paused.
	bool bM_IsEscapeMenuExpected = false;
	// The controller ignores an Escape on the frame after another one: the same key still held down.
	uint64 M_LastEscapeFrame = 0;

	int32 M_BxpSlotIndex = INDEX_NONE;
	uint8 M_BxpTypeValue = 0;
	bool bM_DidSecondBxpPlacementStart = false;
	bool bM_WasBxpSpawnedAtEscape = false;
	int32 M_ConstructButtonIndex = INDEX_NONE;
	int32 M_FieldAbilityIndex = INDEX_NONE;
	// Set once every candidate squad is loaded or the wait for them ran out.
	bool bM_IsFieldSquadSearchDone = false;

	// What the cancel of the running case left behind, as text; grows over the steps of the case.
	FString M_CaseEndState;

	// What the right click left behind, for the Escape case of the same placement to match.
	FString M_BxpReferenceEndState;
	FString M_NomadicReferenceEndState;
	FString M_FieldConstructionReferenceEndState;
	FString M_AbilityAimReferenceEndState;

	// Set when this map gave no global ability to aim: both aim cases log a note and check nothing.
	bool bM_IsAbilityAimSkipped = false;
	// The Escape that had to cancel the aim opened the escape menu instead; the next step closes it.
	bool bM_DidAbilityEscapeOpenMenu = false;

	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;
};
