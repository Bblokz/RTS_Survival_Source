// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "PlayerInputTestSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class ASquadController;
class ASquadUnit;
class UTrainerComponent;
class UW_TrainingItem;


enum class EPlayerInputTestStage : uint8
{
	WaitingForStart,
	// The HQ and the factory trucks spawn and unpack.
	WaitingForBase,
	// The two player tanks spawn and get their command cards.
	WaitingForUnits,
	RunningCases,
	ExitPending,
	Finished
};


enum class EPlayerInputTestCase : uint8
{
	ClickSelect,
	MoveOrder,
	AttackOrder,
	ShiftQueue,
	Stop,
	AbilityArmCancel,
	ControlGroup,
	MultiSelectMove,
	TrainAndCancel,
	RallyPoint,
	Research,
	Sell,
	SquadMove,
	SquadAttack,
	AttackGround,
	ReverseMove,
	SquadPatrol,
	ShiftQueueMixed,
	SquadAndTankMove,
	Harvest,
	Repair,
	Cargo,
	SwitchWeapon,
	DigInBreakCover,
	Retreat,
	Done
};

/**
 * @brief Headless check that plays the player's part with the mouse, hotkeys and UI buttons: launch a map with
 * -PlayerInputValidate (-game -RenderOffscreen). It spawns its own tanks and buildings, sends clicks through the
 * functions the player controller Blueprint binds to input and checks what units, trainers, research and resources
 * then do. Logs RTS_PLAYER_INPUT_TEST CHECK PASS/FAIL lines and one RESULT line, then quits.
 */
UCLASS()
class UPlayerInputTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	// ---- Bookkeeping ----
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void LogNote(const FString& Text) const;
	void EnterStage(const EPlayerInputTestStage NewStage);
	void Finish();
	void TickExitPending();
	ACPPController* GetController() const;
	double GetRealSeconds() const;
	float GetGameSeconds() const;
	double GetStepRealSeconds() const;
	float GetStepGameSeconds() const;
	void AdvanceStep();

	// ---- Case flow ----
	void TickRunningCases();
	void TickCurrentCase();
	/** @brief First step of every case: no modifiers, idle tanks, empty selection and the camera on the case's spot. */
	void TickPrepareCase();
	void ResetInputAndUnits();
	void FinishCase();
	/** @brief Logs CHECK FAIL <case>_setup with the reason and moves on to the next case. */
	void FailCaseSetup(const FString& Reason);
	FString GetCaseName() const;
	FVector GetCaseCameraFocus() const;

	// ---- Start and world setup ----
	bool KeepGameRunning() const;
	void HoldCameraStill() const;
	void FocusCamera(const FVector& FocusLocation);
	void TickWaitingForStart();
	bool FindAnchor(FVector& OutAnchor) const;
	bool SetupSpots();
	void GrantResources() const;
	void RequestBaseSpawns();
	void TickWaitingForBase();
	bool TickDeployAndGetIsBuilding(ANomadicVehicle* Truck, bool& bInOutDeployOrdered, const float DeployYaw) const;
	void SpawnTanks();
	void TickWaitingForUnits();
	AActor* SpawnTank(const TCHAR* ClassPath, const FVector& GroundSpot, const uint8 OwningPlayer) const;

	// ---- Player input ----
	/** @return False when the controller has no parameterless UFUNCTION of that name. */
	bool CallControllerFunction(const TCHAR* FunctionName) const;
	/** @return False when the controller has no UFUNCTION of that name taking one int32. */
	bool CallControllerFunctionWithIndex(const TCHAR* FunctionName, const int32 Index) const;
	/** @brief Writes the controller's key-held flag the way its Blueprint does on the key's press and release. */
	bool SetModifierHeld(const TCHAR* PropertyName, const bool bHeld) const;
	bool MoveViewportCursorTo(const FVector& WorldLocation, FString& OutReason);
	/**
	 * @brief Puts the game viewport's cursor on a world location and checks what a click there would hit, so a
	 * click that cannot land is reported as a setup failure instead of a wrong order.
	 * @param WorldLocation Where the cursor goes.
	 * @param ExpectedActor The unit or building the click must hit; null for open ground.
	 * @param OutHitLocation The location under the cursor.
	 * @param OutReason Why the cursor could not be put there.
	 * @return Whether a click now lands on the expected actor or on open ground.
	 */
	bool PointCursorAt(const FVector& WorldLocation, const AActor* ExpectedActor, FVector& OutHitLocation,
	                   FString& OutReason);
	bool PointCursorAtActor(const AActor* Actor, FVector& OutHitLocation, FString& OutReason);
	bool LeftClick() const;
	/** @brief Press and release without a controller tick in between, so no rotation arrow drag starts. */
	bool RightClick() const;
	void ClearSelection() const;
	void SelectUnit(AActor* Unit) const;
	static void SetSyntheticCursorMovesEnabled(const bool bEnabled);

	// ---- State the checks read ----
	bool GetIsSelectionExactly(const TArray<AActor*>& ExpectedUnits, FString& OutDetails) const;
	bool GetIsUnitWithoutOrders(AActor* Unit, FString& OutDetails) const;
	/**
	 * @param Rank 0 for the candidate spot furthest from every test unit, 1 for the next one.
	 * @param OutSpot Ground spot on the unit field.
	 * @return False when the field has no such spot.
	 */
	bool PickGroundSpotAwayFromUnits(const int32 Rank, FVector& OutSpot) const;
	/** @return A ground spot to the side of the unit, so a rotate order has an angle to turn through. */
	bool PickGroundSpotBesideUnit(const AActor& Unit, FVector& OutSpot) const;
	int32 FindAbilityIndex(AActor* Unit, const EAbilityID AbilityId) const;
	TMap<ERTSResourceType, int32> ReadResources() const;

	// ---- Unit cases ----
	void TickCase_ClickSelect();
	void TickCase_MoveOrder();
	void MoveOrder_IssueAndCheck(AActor& Tank);
	void TickCase_AttackOrder();
	void AttackOrder_IssueAndCheck(AActor& Tank, AActor& Enemy);
	void TickCase_ShiftQueue();
	void ShiftQueue_IssueAndCheck(AActor& Tank);
	void TickCase_Stop();
	void Stop_PressAndCheck(AActor& Tank);
	void TickCase_AbilityArmCancel();
	bool AbilityArmCancel_FindAbility(AActor& Tank);
	void AbilityArmCancel_RightClickCancels(AActor& Tank);
	void AbilityArmCancel_EscapeCancels(AActor& Tank);
	void AbilityArmCancel_ClickIssues(AActor& Tank);
	void TickCase_ControlGroup();
	void TickCase_MultiSelectMove();
	void MultiSelectMove_IssueAndCheck(AActor& FirstTank, AActor& SecondTank);
	void CheckMoveOrderOfUnit(AActor& Unit, const FVector& ClickedLocation, const float ToleranceCm,
	                          const FString& CheckName);

	// ---- Base cases ----
	void TickCase_TrainAndCancel();
	void TrainAndCancel_ClickOption(UTrainerComponent& Trainer);
	void TrainAndCancel_CheckPayment(UTrainerComponent& Trainer);
	void TrainAndCancel_HoldOption(UTrainerComponent& Trainer);
	void TrainAndCancel_CancelOption(UTrainerComponent& Trainer);
	UW_TrainingItem* FindTrainingItemWidget(const FTrainingOption& Option) const;
	UW_TrainingItem* FindUnlockedTrainingItemWidget(const UTrainerComponent& Trainer) const;
	bool ClickTrainingItemWidget(const FTrainingOption& Option, const bool bIsLeftClick) const;
	int32 GetQueuedCount(const UTrainerComponent& Trainer, const FTrainingOption& Option, int32& OutTotalQueued) const;
	void TickCase_RallyPoint();
	void RallyPoint_ClickAndCheck(ANomadicVehicle& Headquarters);
	void TickCase_Research();
	void Research_ClickTechItemAndCheck();
	void Research_CloseTechTree();
	void TickCase_Sell();
	void Sell_ClickBuilding(ANomadicVehicle& Factory);
	void Sell_ConfirmAndCheck(ANomadicVehicle& Factory);
	bool GetIsSellConfirmDialogOpen() const;
	bool PressSellConfirm() const;

	// ---- Order cases: flow and shared helpers ----
	void TickCurrentOrderCase();
	FString GetOrderCaseName() const;
	/** @brief Idles the squad, the harvester and the transport of the order cases, as the reset does for the tanks. */
	void ResetOrderUnits();
	/** @brief Removes what one order case spawned for itself and heals the tank the repair case damaged. */
	void CleanUpOrderCaseActors();
	/** @return Whether Candidate is, or hangs under, the harvester, its resource or the transport. */
	bool GetIsPartOfOrderUnit(const AActor* Candidate) const;
	bool GetIsWorldLocationOnScreen(const FVector& WorldLocation) const;
	/**
	 * @brief Ground spots of the unit field that are on screen and clear of every test unit, the clearest first:
	 * the order cases add units to the field, so their clicks and spawns cannot use fixed spots.
	 * @param ClearanceCm Least distance to any test unit.
	 * @param OutSpots The spots, sorted by their distance to the nearest unit.
	 */
	void CollectFreeFieldSpots(const float ClearanceCm, TArray<FVector>& OutSpots) const;
	bool PickFreeFieldSpot(const float ClearanceCm, FVector& OutSpot) const;
	/** @return Whether the cursor now rests on open ground of the unit field; OutHitLocation is that ground. */
	bool PointCursorAtFreeGround(FVector& OutHitLocation, FString& OutReason);
	/** @return False when the unit's card lacks the ability or the controller lacks the hotkey function. */
	bool PressActionButtonOf(AActor* Unit, const EAbilityID Ability, FString& OutReason) const;
	bool SpawnOrderCaseEnemy();
	/**
	 * @brief Spawns the squad when there is none and waits until its soldiers are loaded and settled.
	 * @return True once the squad can take orders; false while waiting and after a setup failure, which has
	 * then already moved on to the next case.
	 */
	bool TickSquadReady();
	TArray<ASquadUnit*> GetSquadSoldiers() const;
	FVector GetSquadLocation() const;
	/** @return False after a setup failure: the squad could not be selected through one of its soldiers. */
	bool SelectSquadOrFailSetup();

	// ---- Order cases: vehicles ----
	void TickCase_AttackGround();
	void TickCase_ReverseMove();
	void ArmedGroundOrder_IssueAndCheck(AActor& Unit, const EAbilityID Ability, const float ToleranceCm);
	void TickCase_ShiftQueueMixed();
	void ShiftQueueMixed_IssueAndCheck(AActor& Tank, AActor& Enemy);
	void TickCase_Harvest();
	bool Harvest_SpawnHarvesterAndResource();
	void Harvest_IssueAndCheck(AActor& Harvester, AActor& Resource);
	void TickCase_DigInBreakCover();
	void DigIn_PressAndCheck(AActor& Tank);
	void BreakCover_Press(AActor& Tank);
	void BreakCover_Check(AActor& Tank);

	// ---- Order cases: squad ----
	void TickCase_SquadMove();
	void SquadMove_SelectByClick();
	void SquadMove_IssueAndCheck();
	void TickCase_SquadAttack();
	void SquadAttack_IssueAndCheck(AActor& Enemy);
	void TickCase_SquadPatrol();
	void TickCase_SquadAndTankMove();
	void SquadAndTankMove_IssueAndCheck(AActor& Tank);
	void TickCase_Repair();
	void Repair_RightClickAndCheck(AActor& Tank);
	void Repair_ButtonClickAndCheck(AActor& Tank);
	void CheckRepairOrderOfSquad(const AActor& Tank, const FString& CheckName);
	void TickCase_Cargo();
	void Cargo_SpawnTransport();
	void Cargo_EnterAndCheck(AActor& Transport);
	void Cargo_WaitUntilBoarded(AActor& Transport);
	void Cargo_PressExit(AActor& Transport);
	void Cargo_CheckExit(AActor& Transport);
	bool GetIsSquadInsideCargo() const;
	void TickCase_SwitchWeapon();
	void TickCase_Retreat();
	/** @return False after a setup failure: the controller knows no HQ and the test has none to give it. */
	bool Retreat_EnsureHeadquarters();
	void Retreat_PressAndCheck();

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Factory;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_FirstTank;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_SecondTank;

	// Spawned for the attack case only and removed when that case ends.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Enemy;

	// The infantry squad of the order cases: spawned by the first case that needs it and kept until the end.
	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Squad;

	// Each spawned by one order case and removed when that case ends.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Harvester;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Resource;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Transport;

	EPlayerInputTestStage M_Stage = EPlayerInputTestStage::WaitingForStart;
	EPlayerInputTestCase M_Case = EPlayerInputTestCase::ClickSelect;
	// Step 0 of every case is its preparation; the case's own steps start at 1.
	int32 M_Step = 0;
	bool bM_IsCasePrepared = false;
	// The prepare step waits longer after the camera moved to another spot.
	bool bM_DidCaseMoveCamera = false;

	double M_StageStartRealSeconds = 0.0;
	double M_CaseStartRealSeconds = 0.0;
	double M_StepStartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;

	// Ground spots: the HQ stands on the anchor, the factory and the tanks' field beside it.
	FVector M_Anchor = FVector::ZeroVector;
	FVector M_FactorySpot = FVector::ZeroVector;
	FVector M_UnitField = FVector::ZeroVector;
	FVector M_CameraFocus = FVector::ZeroVector;
	bool bM_HasCameraFocus = false;
	bool bM_HeadquartersDeployOrdered = false;
	bool bM_FactoryDeployOrdered = false;
	bool bM_AreTanksSpawned = false;

	// Slate position of the simulated cursor; the machine's own cursor is never moved.
	FVector2D M_CursorAbsolutePosition = FVector2D::ZeroVector;

	// The open tech tree pauses the game on purpose; the test then leaves the pause alone.
	bool bM_IsTechTreeOpen = false;

	// ---- Scratch of the running case ----
	FVector M_OrderLocation = FVector::ZeroVector;
	float M_OrderStartDistance = 0.f;
	int32 M_ArmedAbilityIndex = INDEX_NONE;
	EAbilityID M_ArmedAbility = EAbilityID::IdNoAbility;
	FTrainingOption M_TrainOption;
	TMap<ERTSResourceType, int32> M_ResourcesBefore;
	double M_SquadSpawnRealSeconds = 0.0;
	// The repair case lowers the second tank's health; the case's cleanup puts it back.
	bool bM_IsRepairTargetDamaged = false;

	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;
};
