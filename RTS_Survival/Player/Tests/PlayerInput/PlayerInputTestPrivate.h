// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

class AActor;
class ASquadController;
class ASquadUnit;
struct FQueueCommand;

DECLARE_LOG_CATEGORY_EXTERN(LogRTSPlayerInputTest, Log, All);

/** @brief Settings and state readers shared by the source files of the -PlayerInputValidate test. */
namespace PlayerInputTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("PlayerInputValidate");
	// FParse::Value stops at commas, so the anchor comes as two values.
	const TCHAR* const AnchorXSwitch = TEXT("PlayerInputAnchorX=");
	const TCHAR* const AnchorYSwitch = TEXT("PlayerInputAnchorY=");
	// Slate moves the viewport cursor back to the machine's cursor after input unless this is off.
	const TCHAR* const SyntheticCursorMovesCVar = TEXT("Slate.EnableSyntheticCursorMoves");

	// ---- The functions and flags the player controller Blueprint binds to mouse and keyboard input ----
	const TCHAR* const PrimaryClickFunction = TEXT("PrimaryClick");
	const TCHAR* const SecondaryClickStartFunction = TEXT("SecondaryClickStart");
	const TCHAR* const SecondaryClickFunction = TEXT("SecondaryClick");
	const TCHAR* const UseControlGroupFunction = TEXT("UseControlGroup");
	const TCHAR* const ActionButtonShortCutFunction = TEXT("OnActionButtonShortCut");
	const TCHAR* const EscapeFunction = TEXT("OnHitEscape");
	const TCHAR* const ClickFunctionMissingReason = TEXT(
		"the controller lacks a click function (PrimaryClick, SecondaryClickStart or SecondaryClick)");
	const TCHAR* const ShiftHeldProperty = TEXT("bIsHoldingShift");
	const TCHAR* const ControlHeldProperty = TEXT("bIsHoldingControl");
	// What the UI widgets call on a click.
	const TCHAR* const TrainingItemClickFunction = TEXT("OnClickedTrainingItem");
	const TCHAR* const SellConfirmFunction = TEXT("OnSellClicked");
	const TCHAR* const TechTreeBackFunction = TEXT("GoBackToMainGameUI");

	const TCHAR* const PlayerTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H."
		"Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const EnemyTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476."
		"Rus_Vehicle_T3476_C");

	// Units of the order cases; other map tests spawn each of these Blueprints by the same path.
	const TCHAR* const SquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers."
		"Squad_Ger_Scavengers_C");
	const TCHAR* const HarvesterPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/"
		"Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C");
	const TCHAR* const ResourcePath = TEXT(
		"/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal."
		"Resource_Radixite_Crystal_NoDecal_C");
	const TCHAR* const TransportPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_Transport/"
		"Ger_ArmoredCar_251_Transport.Ger_ArmoredCar_251_Transport_C");

	constexpr uint8 HumanPlayer = 1;
	constexpr uint8 EnemyPlayer = 2;
	constexpr int32 HeadquartersSpawnId = 0;
	constexpr int32 FactorySpawnId = 1;
	constexpr float HeadquartersDeployYaw = 90.f;
	constexpr float FactoryDeployYaw = 0.f;
	constexpr int32 ControlGroupIndex = 1;

	constexpr float StartDelayGameSeconds = 5.f;
	constexpr double StartTimeoutRealSeconds = 240.0;
	constexpr double BaseTimeoutRealSeconds = 90.0;
	// The unpack is fast-forwarded this long after the trucks were told to unpack.
	constexpr double DeployFastForwardRealSeconds = 1.5;
	// Command cards are filled a frame after BeginPlay; a tank also has to settle on the ground.
	constexpr double UnitSettleRealSeconds = 3.0;
	constexpr double CaseTimeoutRealSeconds = 60.0;
	// The camera glides to a new spot before the cursor can be projected through it.
	constexpr double CameraSettleRealSeconds = 2.5;
	constexpr double PrepareRealSeconds = 0.5;
	// Longer than the double-click selection window (0.3 s), so two clicks never read as a double click.
	constexpr double StepSettleRealSeconds = 0.6;
	constexpr int32 ExitFrames = 30;
	constexpr float CameraTraceLength = 500000.f;
	constexpr float TankSpawnLiftCm = 100.f;

	// The factory and the unit field beside the HQ; both are free ground on RTS_ToCopySmall.
	inline const FVector FactoryOffset(4500.f, 0.f, 0.f);
	inline const FVector UnitFieldOffset(0.f, 4500.f, 0.f);
	inline const FVector FirstTankOffset(-450.f, -400.f, 0.f);
	inline const FVector SecondTankOffset(-450.f, 400.f, 0.f);
	inline const FVector EnemyOffset(1000.f, -900.f, 0.f);
	// Ground spots on the unit field that orders are clicked on; all within the camera's view of the field.
	inline const FVector OrderSpotOffsets[] = {
		FVector(900.f, 0.f, 0.f), FVector(0.f, -1000.f, 0.f), FVector(0.f, 1000.f, 0.f), FVector(-1100.f, 0.f, 0.f),
		FVector(700.f, -700.f, 0.f), FVector(700.f, 700.f, 0.f)
	};
	// Rally point clicks around the HQ, tried in this order until one lands on open ground.
	inline const FVector RallySpotOffsets[] = {
		FVector(0.f, 1600.f, 0.f), FVector(1600.f, 0.f, 0.f), FVector(-1600.f, 0.f, 0.f), FVector(0.f, -1600.f, 0.f),
		FVector(1300.f, 1300.f, 0.f)
	};
	constexpr float MinOrderSpotDistanceCm = 500.f;

	// A click's ground hit may differ this much from the projected spot (slopes move the hit along the view ray).
	constexpr float GroundHitToleranceCm = 250.f;
	// One unit moves to the clicked spot itself, after projection onto the navmesh.
	constexpr float MoveDestinationToleranceCm = 300.f;
	// Two units get formation slots around the clicked spot.
	constexpr float FormationDestinationToleranceCm = 1500.f;
	constexpr float RallyPointToleranceCm = 200.f;
	constexpr float MoveProgressCm = 150.f;
	constexpr float MoveProgressTimeoutGameSeconds = 20.f;
	constexpr int32 MaxActorChainDepth = 6;

	// Stock per resource; storage is twice that so refunds always fit.
	constexpr int32 TestResourceAmount = 1000000;
	constexpr int32 StorageHeadroomAmount = 2 * TestResourceAmount;
	// The training queue pays per second of training.
	constexpr float TrainingPaySeconds = 3.5f;
	constexpr double TechTreeLoadTimeoutRealSeconds = 30.0;
	// Past the sell confirm dialog's input grace (0.35 s real time).
	constexpr double SellDialogGraceRealSeconds = 0.8;
	constexpr double SellTeardownRealSeconds = 2.5;

	// ---- Order cases ----
	// A squad loads its soldiers asynchronously after it spawned.
	constexpr double SquadLoadTimeoutRealSeconds = 30.0;
	// Candidate spots for spawns and clicks: a grid over the part of the unit field the fixed order spots span.
	constexpr float FieldGridHalfExtentX = 1100.f;
	constexpr float FieldGridHalfExtentY = 1000.f;
	constexpr int32 FieldGridCellsPerAxis = 4;
	// A spawned unit keeps this far from every other test unit; clicks on ground use MinOrderSpotDistanceCm.
	constexpr float SpawnClearanceCm = 600.f;
	// Spots this close to the viewport edge are not used: a unit spawned there is partly off screen.
	constexpr float ScreenEdgeMarginPixels = 60.f;
	constexpr float RepairTargetHealthFraction = 0.5f;
	constexpr float CargoBoardTimeoutGameSeconds = 30.f;
	// Leaving a transport and breaking cover take effect at once; the checks still allow them this long.
	constexpr float ButtonEffectTimeoutGameSeconds = 5.f;
	// The retreat goes to navigable ground beside the HQ building, not to its centre.
	constexpr float RetreatDestinationToleranceCm = 2500.f;

	// ---- Setting and ability cases ----
	// What the widgets of the selected unit's panel call on a click.
	const TCHAR* const AggroStanceClickFunction = TEXT("OnClickedAggroStanceButton");
	const TCHAR* const TargetPreferenceClickFunction = TEXT("OnClickedTargetPreferenceButton");
	const TCHAR* const WeaponItemClickFunction = TEXT("OnClickedWeaponItem");
	const TCHAR* const AmmoButtonClickFunction = TEXT("OnAmmoButtonClicked");
	const TCHAR* const CreateBuildingClickFunction = TEXT("OnClickedCreateBuildingButton");
	const TCHAR* const CancelBuildingClickFunction = TEXT("OnClickedCancelBuildingButton");
	const TCHAR* const ConvertToVehicleClickFunction = TEXT("OnClickedConvertToVehicleButton");
	const TCHAR* const CancelVehicleConversionClickFunction = TEXT("OnClickedCancelVehicleConversionButton");
	// The controller keeps its placement mode private.
	const TCHAR* const PreviewModeProperty = TEXT("M_IsBuildingPreviewModeActive");

	// World objects and the grenade squad of the ability cases; other map tests spawn each by the same path.
	const TCHAR* const ScavengeObjectPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/Radixite/BP_ScavObj_RadixiteDump."
		"BP_ScavObj_RadixiteDump_C");
	const TCHAR* const WeaponPickupPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Items/WeaponPickups/GerWpPickups/Ger_WeaponPickup_STG44."
		"Ger_WeaponPickup_STG44_C");
	const TCHAR* const CaptureBunkerPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/Bunkers/BP_CaptureBunker_37MM."
		"BP_CaptureBunker_37MM_C");
	const TCHAR* const GrenadeSquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp."
		"Squad_Ger_JagerTrupp_C");

	// A held order starts when the squad's suppression ends.
	constexpr double HeldOrderWaitRealSeconds = 15.0;
	// The tow case drives a vehicle to a gun and hooks it up, which takes longer than the other cases.
	constexpr double TowCaseTimeoutRealSeconds = 150.0;
	constexpr float TowHookTimeoutGameSeconds = 60.f;
	// A grenade squad walks into throwing range before its card offers the cancel button.
	constexpr float CancelButtonTimeoutGameSeconds = 10.f;
	// The capture bunker is wider than a tank.
	constexpr float BunkerClearanceCm = 900.f;
	constexpr float PatientHealthFraction = 0.4f;
	// A case spawns a handful of actors at most; more means a case that never cleaned up.
	constexpr int32 MaxCaseActorSlots = 16;

	const TArray<ERTSResourceType>& GetTestResourceTypes();
	FString ResourceMapText(const TMap<ERTSResourceType, int32>& Resources);
	bool GetHasPositiveAmount(const TMap<ERTSResourceType, int32>& Resources);

	/** @return Whether Candidate is Root or hangs under it (turret, child actor, owned part). */
	bool GetIsActorPartOf(const AActor* Candidate, const AActor* Root);

	/**
	 * @brief Reads a unit's command queue, oldest first; commands that finished stay listed until the queue empties.
	 * @return False when the unit has no readable command queue.
	 */
	bool ReadQueuedCommands(const AActor* Unit, TArray<FQueueCommand>& OutCommands);

	/**
	 * @brief Reads the order a click or button just gave: the unit's active command and the head of its queue.
	 * @param Unit The ordered unit.
	 * @param ExpectedCommand The command the input should have given.
	 * @param OutCommand The head of the queue; only set when the queue is not empty.
	 * @param OutDetails What the unit runs and holds, for the check's log line.
	 * @return Whether the unit runs ExpectedCommand and it is the first command of its queue.
	 */
	bool ReadFirstOrder(AActor* Unit, const EAbilityID ExpectedCommand, FQueueCommand& OutCommand,
	                    FString& OutDetails);

	/** @return The soldiers of a squad whose soldiers are loaded; none while it still loads. */
	TArray<ASquadUnit*> GetLoadedSoldiers(ASquadController* Squad);
	bool GetHasAbility(AActor* Unit, const EAbilityID Ability);
	EAbilityID GetActiveCommand(AActor* Unit);
	/** @return The gun a team weapon crew serves; null for any other actor and for a crew without a towable gun. */
	AActor* GetCrewedGun(AActor* CrewActor);

	// The test map runs enemies; the test's own units must outlive every case.
	void MakeInvulnerable(const AActor* Actor);
}

#endif
