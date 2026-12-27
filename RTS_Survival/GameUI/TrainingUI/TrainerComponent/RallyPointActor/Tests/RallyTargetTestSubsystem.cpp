// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RallyTargetTestSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconDataAsset.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWidgetPoolManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWorldSubsystem.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/RTSVerticalAnimatedIcon.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRallyTargetTest, Log, All);

namespace RallyTargetTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("RallyTargetValidate");
	const TCHAR* const AnchorSwitch = TEXT("RallyTargetAt=");
	// -RallyTargetShot=<folder> saves a viewport picture (with UI) of the rally point on the crystal; needs rendering.
	const TCHAR* const ShotSwitch = TEXT("RallyTargetShot=");
	constexpr float ShotAtSeconds = 2.f;
	// Camera eye relative to the point between the HQ exit and the crystal: high and pulled back like the RTS camera.
	const FVector ShotEyeOffset(-2600.f, -1400.f, 2400.f);
	const TCHAR* const HQPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const CrystalPath =
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C");
	const TCHAR* const MetalPath =
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Rails.Resource_Metal_Rails_C");
	const TCHAR* const ScavengePath =
		TEXT("/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/Radixite/BP_ScavObj_RadixiteDump.BP_ScavObj_RadixiteDump_C");
	const TCHAR* const HarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C");
	const TCHAR* const TankPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const ScavengerSquadPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers.Squad_Ger_Scavengers_C");
	const TCHAR* const CapturePath =
		TEXT("/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/Bunkers/BP_CaptureBunker_37MM.BP_CaptureBunker_37MM_C");
	const TCHAR* const WeaponPickupPath =
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Items/WeaponPickups/GerWpPickups/Ger_WeaponPickup_STG44.Ger_WeaponPickup_STG44_C");
	// Walking out, the capture timer and the pickup all have to finish before the target is gone.
	constexpr float TargetUsedUpTimeoutSeconds = 150.f;
	constexpr float CaptureAheadCm = 5200.f;
	constexpr float PickupAheadCm = 3000.f;
	const FVector2D DefaultAnchor(16796.f, -15808.f);
	constexpr uint8 TestPlayer = 1;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float TrainerTimeoutSeconds = 40.f;
	// Squads make their spawn move (or rally order) 0.5 s after spawning; tanks get it at once.
	constexpr float OrderSettleSeconds = 4.f;
	constexpr float SoldierLogIntervalSeconds = 10.f;
	constexpr int32 FramesBeforeExit = 3;
	// Targets ahead of the HQ (its +X), units spawned between the HQ and the targets.
	constexpr float TargetAheadCm = 3800.f;
	constexpr float TargetSideCm = 1300.f;
	constexpr float UnitsAheadCm = 1500.f;
	constexpr float UnitSpacingCm = 600.f;
	constexpr float SpawnLiftCm = 150.f;
}

bool URallyTargetTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), RallyTargetTestPrivate::ValidateSwitch);
#else
	return false;
#endif
}

TStatId URallyTargetTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URallyTargetTestSubsystem, STATGROUP_Tickables);
}

void URallyTargetTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	const UWorld* World = GetWorld();
	if (M_Phase == ERallyTargetTestPhase::Inactive || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = World->GetTimeSeconds();
		UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST started map=%s"), *World->GetName());
	}
	StartGameAndUnpause();
	switch (M_Phase)
	{
	case ERallyTargetTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case ERallyTargetTestPhase::WaitingForTrainer:
		TickWaitingForTrainer();
		return;
	case ERallyTargetTestPhase::HarvestTrained:
		TickHarvestTrained();
		return;
	case ERallyTargetTestPhase::ScavengeTrained:
		TickScavengeTrained();
		return;
	case ERallyTargetTestPhase::CaptureTrained:
		TickCaptureTrained();
		return;
	case ERallyTargetTestPhase::PickupTrained:
		TickPickupTrained();
		return;
	default:
		return;
	}
}

void URallyTargetTestSubsystem::TickWaitingForStart()
{
	if (GetPhaseSeconds() < RallyTargetTestPrivate::StartDelaySeconds)
	{
		return;
	}
	SpawnHQ();
	Check(M_HQ.IsValid(), TEXT("hq_spawned"));
	if (not M_HQ.IsValid())
	{
		Finish();
		return;
	}
	EnterPhase(ERallyTargetTestPhase::WaitingForTrainer);
}

void URallyTargetTestSubsystem::TickWaitingForTrainer()
{
	using namespace RallyTargetTestPrivate;
#if RTS_WITH_MAP_TESTS
	// The test hook only exists in builds with the map tests; elsewhere this subsystem is never created.
	if (M_HQ.IsValid())
	{
		// Unattended runs never draw the truck, so its deploy montage never ends on its own.
		M_HQ->ShippingTest_ForceFinishConversionToBuilding();
	}
#endif
	const UTrainerComponent* Trainer = GetTrainer();
	ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain() || not IsValid(RallyPoint))
	{
		if (GetPhaseSeconds() > TrainerTimeoutSeconds)
		{
			Check(false, TEXT("trainer_ready"), FString::Printf(TEXT("trainer=%d rally=%d"),
			                                                    IsValid(Trainer) ? 1 : 0, IsValid(RallyPoint) ? 1 : 0));
			Finish();
		}
		return;
	}
	Check(FRallyPointActionHelpers::GetIsEnabledTrainer(M_HQ.Get()), TEXT("hq_is_enabled_trainer"));
	const FVector Forward = M_HQ->GetActorForwardVector();
	const FVector Right = M_HQ->GetActorRightVector();
	const FVector HQLocation = M_HQ->GetActorLocation();
	M_Crystal = SpawnActorOnGround(CrystalPath, HQLocation + Forward * TargetAheadCm + Right * TargetSideCm, false);
	M_ScavengeObject = SpawnActorOnGround(ScavengePath, HQLocation + Forward * TargetAheadCm - Right * TargetSideCm,
	                                      false);
	Check(M_Crystal.IsValid() && M_ScavengeObject.IsValid(), TEXT("targets_spawned"));
	if (not M_Crystal.IsValid() || not M_ScavengeObject.IsValid())
	{
		Finish();
		return;
	}

	// A click lands on the crystal's mesh, well above the ground.
	const FVector CrystalClick = M_Crystal->GetActorLocation() + FVector(0.f, 0.f, 200.f);
	GetTrainer()->MoveRallyPointToTarget(CrystalClick, M_Crystal.Get(), ERallyPointAction::HarvestResource);
	Check(RallyPoint->GetRallyAction() == ERallyPointAction::HarvestResource
	      && RallyPoint->GetRallyTarget() == M_Crystal.Get(), TEXT("rally_on_crystal"));
	const float MarkerAboveGround = RallyPoint->GetActorLocation().Z - M_Crystal->GetActorLocation().Z;
	Check(FMath::Abs(MarkerAboveGround) < 60.f, TEXT("marker_on_ground_under_click"),
	      FString::Printf(TEXT("marker_z_minus_crystal_z=%.0f"), MarkerAboveGround));
	// Clicking the trainer itself is never a target.
	GetTrainer()->MoveRallyPointToTarget(HQLocation, M_HQ.Get(), ERallyPointAction::EnterCargo);
	Check(RallyPoint->GetRallyAction() == ERallyPointAction::None, TEXT("own_trainer_is_no_target"));
	GetTrainer()->MoveRallyPointToTarget(CrystalClick, M_Crystal.Get(), ERallyPointAction::HarvestResource);
	CheckIconShownOnlyWithRallyPoint(TEXT("crystal"));
	CheckHarvestIconPerResource(HQLocation - Forward * TargetAheadCm);

	const FVector UnitsBase = HQLocation + Forward * UnitsAheadCm;
	M_Harvester = SpawnActorOnGround(HarvesterPath, UnitsBase - Right * UnitSpacingCm, true);
	M_Tank = SpawnActorOnGround(TankPath, UnitsBase, true);
	M_HarvestPhaseSquad = SpawnActorOnGround(ScavengerSquadPath, UnitsBase + Right * UnitSpacingCm, true);
	Check(M_Harvester.IsValid() && M_Tank.IsValid() && M_HarvestPhaseSquad.IsValid(), TEXT("harvest_units_spawned"));
	TrainUnit(M_Harvester.Get());
	TrainUnit(M_Tank.Get());
	TrainUnit(M_HarvestPhaseSquad.Get());
	EnterPhase(ERallyTargetTestPhase::HarvestTrained);
}

void URallyTargetTestSubsystem::TickHarvestTrained()
{
	using namespace RallyTargetTestPrivate;
	TickTakeShot();
	if (GetPhaseSeconds() < OrderSettleSeconds)
	{
		return;
	}
	LogUnitCommand(TEXT("harvester"), M_Harvester.Get());
	LogUnitCommand(TEXT("tank"), M_Tank.Get());
	LogUnitCommand(TEXT("squad"), M_HarvestPhaseSquad.Get());
	Check(GetActiveCommand(M_Harvester.Get()) == static_cast<uint8>(EAbilityID::IdHarvestResource),
	      TEXT("harvester_harvests_rally_crystal"));
	Check(GetActiveCommand(M_Tank.Get()) == static_cast<uint8>(EAbilityID::IdMove),
	      TEXT("tank_walks_to_rally_point"));
	Check(GetActiveCommand(M_HarvestPhaseSquad.Get()) == static_cast<uint8>(EAbilityID::IdMove),
	      TEXT("squad_walks_to_rally_point"));

	ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	// A used-up target turns the rally point back into a plain move and drops the icon.
	M_Crystal->Destroy();
	Check(IsValid(RallyPoint) && RallyPoint->GetRallyAction() == ERallyPointAction::None,
	      TEXT("destroyed_target_clears_action"));
	if (IsValid(RallyPoint))
	{
		RallyPoint->SetActorHiddenInGame(false);
		Check(not RallyPoint->M_ActionIcon->IsVisible(), TEXT("destroyed_target_hides_icon"));
	}

	GetTrainer()->MoveRallyPointToTarget(M_ScavengeObject->GetActorLocation() + FVector(0.f, 0.f, 120.f),
	                                     M_ScavengeObject.Get(), ERallyPointAction::Scavenge);
	Check(IsValid(RallyPoint) && RallyPoint->GetRallyAction() == ERallyPointAction::Scavenge,
	      TEXT("rally_on_scavenge_object"));
	CheckIconShownOnlyWithRallyPoint(TEXT("scavenge"));
	M_ScavengerSquad = SpawnActorOnGround(ScavengerSquadPath,
	                                      M_HQ->GetActorLocation() + M_HQ->GetActorForwardVector() * UnitsAheadCm
	                                      - M_HQ->GetActorRightVector() * UnitSpacingCm * 2.f, true);
	Check(M_ScavengerSquad.IsValid(), TEXT("scavenger_squad_spawned"));
	TrainUnit(M_ScavengerSquad.Get());
	EnterPhase(ERallyTargetTestPhase::ScavengeTrained);
}

void URallyTargetTestSubsystem::TickScavengeTrained()
{
	if (GetPhaseSeconds() < RallyTargetTestPrivate::OrderSettleSeconds)
	{
		return;
	}
	LogUnitCommand(TEXT("scavenger_squad"), M_ScavengerSquad.Get());
	Check(GetActiveCommand(M_ScavengerSquad.Get()) == static_cast<uint8>(EAbilityID::IdScavenge),
	      TEXT("squad_scavenges_rally_target"));
	// A plain move drops the target again.
	GetTrainer()->MoveRallyPointActor(M_Anchor);
	ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	Check(IsValid(RallyPoint) && RallyPoint->GetRallyAction() == ERallyPointAction::None,
	      TEXT("plain_move_clears_action"));
	StartTargetPhase(RallyTargetTestPrivate::CapturePath, RallyTargetTestPrivate::CaptureAheadCm,
	                 ERallyPointAction::Capture, TEXT("capture"));
	EnterPhase(ERallyTargetTestPhase::CaptureTrained);
}

void URallyTargetTestSubsystem::StartTargetPhase(const TCHAR* TargetPath, const float AheadCm,
                                                 const ERallyPointAction Action, const TCHAR* Label)
{
	using namespace RallyTargetTestPrivate;
	M_PhaseTarget = SpawnActorOnGround(TargetPath, M_HQ->GetActorLocation() + M_HQ->GetActorForwardVector() * AheadCm,
	                                   false);
	Check(M_PhaseTarget.IsValid(), FString::Printf(TEXT("%s_target_spawned"), Label));
	if (not M_PhaseTarget.IsValid())
	{
		return;
	}
	GetTrainer()->MoveRallyPointToTarget(M_PhaseTarget->GetActorLocation() + FVector(0.f, 0.f, 120.f),
	                                     M_PhaseTarget.Get(), Action);
	const ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	Check(IsValid(RallyPoint) && RallyPoint->GetRallyAction() == Action,
	      FString::Printf(TEXT("rally_on_%s_target"), Label));
	// Scavengers: five soldiers (the 37 mm bunker needs four) and free secondary weapon slots. The Panzerfaust squad
	// has two soldiers whose secondary slot is filled, so the game refuses it both orders.
	M_PhaseSquad = SpawnActorOnGround(ScavengerSquadPath,
	                                  M_HQ->GetActorLocation() + M_HQ->GetActorForwardVector() * UnitsAheadCm,
	                                  true);
	Check(M_PhaseSquad.IsValid(), FString::Printf(TEXT("%s_squad_spawned"), Label));
	TrainUnit(M_PhaseSquad.Get());
	bM_PhaseOrderChecked = false;
	M_LastSoldierLogSeconds = 0.f;
}

bool URallyTargetTestSubsystem::TickTargetPhase(const EAbilityID ExpectedCommand, const TCHAR* Label)
{
	using namespace RallyTargetTestPrivate;
	if (not M_PhaseSquad.IsValid() || GetPhaseSeconds() < OrderSettleSeconds)
	{
		return not M_PhaseSquad.IsValid();
	}
	if (not bM_PhaseOrderChecked)
	{
		bM_PhaseOrderChecked = true;
		LogUnitCommand(Label, M_PhaseSquad.Get());
		// A quick action (a pickup next to the exit) can be done before this check: the target is then used up.
		const bool bActionAlreadyDone = not M_PhaseTarget.IsValid();
		Check(bActionAlreadyDone || GetActiveCommand(M_PhaseSquad.Get()) == static_cast<uint8>(ExpectedCommand),
		      FString::Printf(TEXT("squad_%s_rally_target"), Label),
		      bActionAlreadyDone ? TEXT("target already used up") : TEXT(""));
	}
	const ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	if (M_PhaseTarget.IsValid())
	{
		if (GetPhaseSeconds() - M_LastSoldierLogSeconds >= SoldierLogIntervalSeconds)
		{
			M_LastSoldierLogSeconds = GetPhaseSeconds();
			LogPhaseSquadSoldiers(Label);
		}
		if (GetPhaseSeconds() < TargetUsedUpTimeoutSeconds)
		{
			return false;
		}
		LogUnitCommand(Label, M_PhaseSquad.Get());
		Check(false, FString::Printf(TEXT("%s_target_used_up"), Label), TEXT("target still there at timeout"));
		return true;
	}
	UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST %s target gone after %.1f s"), Label,
	       GetPhaseSeconds());
	Check(IsValid(RallyPoint) && RallyPoint->GetRallyAction() == ERallyPointAction::None,
	      FString::Printf(TEXT("used_up_%s_target_clears_action"), Label));
	return true;
}

void URallyTargetTestSubsystem::TickCaptureTrained()
{
	if (not TickTargetPhase(EAbilityID::IdCapture, TEXT("capture")))
	{
		return;
	}
	StartTargetPhase(RallyTargetTestPrivate::WeaponPickupPath, RallyTargetTestPrivate::PickupAheadCm,
	                 ERallyPointAction::PickupItem, TEXT("pickup"));
	EnterPhase(ERallyTargetTestPhase::PickupTrained);
}

void URallyTargetTestSubsystem::TickPickupTrained()
{
	if (TickTargetPhase(EAbilityID::IdPickupItem, TEXT("pickup")))
	{
		Finish();
	}
}

void URallyTargetTestSubsystem::TickTakeShot()
{
	using namespace RallyTargetTestPrivate;
	FString ShotFolder;
	if (bM_ShotRequested || not FParse::Value(FCommandLine::Get(), ShotSwitch, ShotFolder))
	{
		return;
	}
	ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	ACPPController* Controller = GetController();
	if (not IsValid(RallyPoint) || not IsValid(Controller) || not M_HQ.IsValid())
	{
		return;
	}
	RallyPoint->SetActorHiddenInGame(false);
	if (not M_ShotCamera.IsValid())
	{
		const FVector Focus = (M_HQ->GetActorLocation() + RallyPoint->GetActorLocation()) * 0.5f;
		const FVector Eye = Focus + M_HQ->GetActorRotation().RotateVector(ShotEyeOffset);
		ACameraActor* Camera = GetWorld()->SpawnActor<ACameraActor>(
			Eye, UKismetMathLibrary::FindLookAtRotation(Eye, Focus));
		if (IsValid(Camera))
		{
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Controller->SetViewTargetWithBlend(Camera, 0.f);
		}
		M_ShotCamera = Camera;
	}
	if (GetPhaseSeconds() < ShotAtSeconds)
	{
		return;
	}
	bM_ShotRequested = true;
	const FString ShotFile = FPaths::Combine(ShotFolder, TEXT("rally_target_crystal.png"));
	constexpr bool bShowUI = true;
	constexpr bool bAddFilenameSuffix = false;
	FScreenshotRequest::RequestScreenshot(ShotFile, bShowUI, bAddFilenameSuffix);
	UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST shot=%s"), *ShotFile);
}

void URallyTargetTestSubsystem::CheckHarvestIconPerResource(const FVector& MetalLocation)
{
	using namespace RallyTargetTestPrivate;
	AActor* MetalField = SpawnActorOnGround(MetalPath, MetalLocation, false);
	Check(IsValid(MetalField), TEXT("metal_field_spawned"));
	const ERTSVerticalAnimatedIcon CrystalIcon = FRallyPointActionHelpers::GetHarvestIconForResource(M_Crystal.Get());
	const ERTSVerticalAnimatedIcon MetalIcon = FRallyPointActionHelpers::GetHarvestIconForResource(MetalField);
	Check(CrystalIcon == ERTSVerticalAnimatedIcon::Command_HarvestResource, TEXT("crystal_gets_harvest_icon"),
	      FString::Printf(TEXT("icon=%d"), static_cast<int32>(CrystalIcon)));
	Check(MetalIcon == ERTSVerticalAnimatedIcon::Command_HarvestMetal, TEXT("metal_gets_metal_harvest_icon"),
	      FString::Printf(TEXT("icon=%d"), static_cast<int32>(MetalIcon)));

	const UAnimatedIconWorldSubsystem* IconSubsystem = GetWorld()->GetSubsystem<UAnimatedIconWorldSubsystem>();
	const UAnimatedIconWidgetPoolManager* IconCatalog = IconSubsystem
		                                                    ? IconSubsystem->GetAnimatedIconWidgetPoolManager()
		                                                    : nullptr;
	FRTSVerticalAnimatedIconDefinition RadixiteDefinition;
	FRTSVerticalAnimatedIconDefinition MetalDefinition;
	const bool bHasRadixiteArt = IsValid(IconCatalog) && IconCatalog->TryGetCatalogIconDefinition(
		ERTSVerticalAnimatedIcon::Command_HarvestResource, RadixiteDefinition);
	const bool bHasMetalArt = IsValid(IconCatalog) && IconCatalog->TryGetCatalogIconDefinition(
		ERTSVerticalAnimatedIcon::Command_HarvestMetal, MetalDefinition);
	const bool bArtDiffers = bHasRadixiteArt && bHasMetalArt
		&& RadixiteDefinition.Texture.ToSoftObjectPath() != MetalDefinition.Texture.ToSoftObjectPath();
	Check(bHasMetalArt && bArtDiffers, TEXT("metal_harvest_icon_has_own_art"),
	      FString::Printf(TEXT("radixite=%s metal=%s"), *RadixiteDefinition.Texture.ToString(),
	                      *MetalDefinition.Texture.ToString()));
	if (IsValid(MetalField))
	{
		MetalField->Destroy();
	}
}

void URallyTargetTestSubsystem::CheckIconShownOnlyWithRallyPoint(const FString& Label)
{
	ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	if (not IsValid(RallyPoint) || not IsValid(RallyPoint->M_ActionIcon))
	{
		Check(false, TEXT("icon_component_") + Label);
		return;
	}
	if (not IsValid(RallyPoint->M_ActionIconWidget))
	{
		// No local player widget (null RHI or no viewport): the icon cannot be judged in this run.
		UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST note=no_icon_widget %s"), *Label);
		return;
	}
	RallyPoint->SetActorHiddenInGame(false);
	const bool bShownWhenVisible = RallyPoint->M_ActionIcon->IsVisible();
	const FVector2D DrawSize = RallyPoint->M_ActionIcon->GetCurrentDrawSize();
	RallyPoint->SetActorHiddenInGame(true);
	const bool bHiddenWhenHidden = not RallyPoint->M_ActionIcon->IsVisible();
	Check(bShownWhenVisible, TEXT("icon_shown_with_rally_point_") + Label,
	      FString::Printf(TEXT("draw_size=%.0fx%.0f"), DrawSize.X, DrawSize.Y));
	Check(bHiddenWhenHidden, TEXT("icon_hidden_with_rally_point_") + Label);
}

void URallyTargetTestSubsystem::SpawnHQ()
{
	using namespace RallyTargetTestPrivate;
	UWorld* World = GetWorld();
	FVector2D Anchor = DefaultAnchor;
	FString AnchorText;
	// Not stopping on separators: the value itself is "X,Y".
	if (FParse::Value(FCommandLine::Get(), AnchorSwitch, AnchorText, /*bShouldStopOnSeparator=*/false))
	{
		FString X, Y;
		if (AnchorText.Split(TEXT(","), &X, &Y))
		{
			Anchor = FVector2D(FCString::Atof(*X), FCString::Atof(*Y));
		}
	}
	UClass* HQClass = LoadClass<ANomadicVehicle>(nullptr, HQPath);
	FVector Ground;
	if (not IsValid(World) || not IsValid(HQClass)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(Anchor, 0.f), Ground))
	{
		return;
	}
	M_Anchor = Ground;
	const FTransform SpawnTransform(FRotator::ZeroRotator, Ground);
	ANomadicVehicle* HQ = World->SpawnActorDeferred<ANomadicVehicle>(
		HQClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(HQ))
	{
		return;
	}
	// Protected Blueprint setting; set through reflection like a level-placed, already unpacked HQ.
	if (const FBoolProperty* StartAsBuilding = FindFProperty<FBoolProperty>(
		ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
	{
		StartAsBuilding->SetPropertyValue_InContainer(HQ, true);
	}
	HQ->FinishSpawning(SpawnTransform);
	M_HQ = HQ;
}

AActor* URallyTargetTestSubsystem::SpawnActorOnGround(const TCHAR* ClassPath, const FVector& Location,
                                                      const bool bIsUnit) const
{
	UWorld* World = GetWorld();
	UClass* ActorClass = LoadClass<AActor>(nullptr, ClassPath);
	FVector Ground;
	if (not IsValid(World) || not IsValid(ActorClass)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, Location, Ground))
	{
		UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST note=spawn_failed %s"), ClassPath);
		return nullptr;
	}
	if (bIsUnit)
	{
		const FTransform SpawnTransform(M_HQ.IsValid() ? M_HQ->GetActorRotation() : FRotator::ZeroRotator,
		                                Ground + FVector(0.f, 0.f, RallyTargetTestPrivate::SpawnLiftCm));
		return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, ActorClass, SpawnTransform,
		                                                 RallyTargetTestPrivate::TestPlayer);
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AActor>(ActorClass, FTransform(FRotator::ZeroRotator, Ground), SpawnParameters);
}

void URallyTargetTestSubsystem::TrainUnit(AActor* Unit) const
{
	const UTrainerComponent* Trainer = GetTrainer();
	if (not IsValid(Trainer) || not IsValid(Unit))
	{
		return;
	}
	Trainer->MakeActorReadyForSpawn(Unit);
}

void URallyTargetTestSubsystem::LogUnitCommand(const TCHAR* Label, AActor* Unit) const
{
	const ARTSRallyPointActor* RallyPoint = GetRallyPoint();
	const float DistanceToRally = IsValid(Unit) && IsValid(RallyPoint)
		                              ? FVector::Dist2D(Unit->GetActorLocation(), RallyPoint->GetActorLocation())
		                              : -1.f;
	// Soldiers left: a capture takes the committed soldiers out of the squad, so a drop shows the capture started.
	const ASquadController* Squad = Cast<ASquadController>(Unit);
	const int32 Soldiers = IsValid(Squad) ? Squad->GetSquadUnitsCount() : -1;
	UE_LOG(LogRTSRallyTargetTest, Display,
	       TEXT("RTS_RALLY_TEST unit=%s active_command=%d dist_to_rally=%.0f soldiers=%d"),
	       Label, GetActiveCommand(Unit), DistanceToRally, Soldiers);
}

void URallyTargetTestSubsystem::LogPhaseSquadSoldiers(const TCHAR* Label) const
{
	ASquadController* Squad = Cast<ASquadController>(M_PhaseSquad.Get());
	if (not IsValid(Squad))
	{
		return;
	}
	const FVector TargetLocation = M_PhaseTarget.IsValid() ? M_PhaseTarget->GetActorLocation() : FVector::ZeroVector;
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		const AAIController* SoldierAI = Cast<AAIController>(Soldier->GetController());
		const UPathFollowingComponent* PathFollowing = IsValid(SoldierAI) ? SoldierAI->GetPathFollowingComponent() : nullptr;
		const int32 MoveStatus = IsValid(PathFollowing) ? static_cast<int32>(PathFollowing->GetStatus()) : -1;
		UE_LOG(LogRTSRallyTargetTest, Display,
		       TEXT("RTS_RALLY_TEST soldier %s t=%.0f %s at=%s dist_to_target=%.0f speed=%.0f command=%d move_status=%d"),
		       Label, GetPhaseSeconds(), *Soldier->GetName(), *Soldier->GetActorLocation().ToCompactString(),
		       FVector::Dist2D(Soldier->GetActorLocation(), TargetLocation), Soldier->GetVelocity().Size(),
		       static_cast<int32>(Soldier->GetActiveCommand()), MoveStatus);
	}
}

uint8 URallyTargetTestSubsystem::GetActiveCommand(AActor* Unit)
{
	ICommands* Commands = Cast<ICommands>(Unit);
	return Commands != nullptr ? static_cast<uint8>(Commands->GetActiveCommandID()) : MAX_uint8;
}

UTrainerComponent* URallyTargetTestSubsystem::GetTrainer() const
{
	return M_HQ.IsValid() ? M_HQ->GetTrainerComponent() : nullptr;
}

ARTSRallyPointActor* URallyTargetTestSubsystem::GetRallyPoint() const
{
	const UTrainerComponent* Trainer = GetTrainer();
	return IsValid(Trainer) ? Trainer->M_RallyPointActor.Get() : nullptr;
}

void URallyTargetTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = GetController();
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		if (Controller->GetIsGameOnPause())
		{
			Controller->PauseAndLockGame(false);
		}
	}
}

ACPPController* URallyTargetTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

void URallyTargetTestSubsystem::EnterPhase(const ERallyTargetTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float URallyTargetTestSubsystem::GetPhaseSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void URallyTargetTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void URallyTargetTestSubsystem::Finish()
{
	M_Phase = ERallyTargetTestPhase::Inactive;
	UE_LOG(LogRTSRallyTargetTest, Display, TEXT("RTS_RALLY_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	bM_IsExitPending = true;
	M_ExitFramesLeft = RallyTargetTestPrivate::FramesBeforeExit;
}

void URallyTargetTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("RallyTargetValidate"));
}
