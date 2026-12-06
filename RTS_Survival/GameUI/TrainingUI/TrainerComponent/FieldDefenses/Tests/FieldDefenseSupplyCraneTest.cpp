// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateSupplyCrane: the Strike Division supply crane, see BuildingSupplyCrane.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpCraneRig/BxpCraneRigComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpConstructionRulesHelpers.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSupplyCraneTest, Log, All);

namespace FieldDefenseSupplyCraneTestPrivate
{
	const FTrainingOption SupplyCraneOption(EAllUnitType::UNType_BuildingExpansion,
	                                        static_cast<uint8>(EBuildingExpansionType::BTX_GerSupplyCrane));
	const FTrainingOption GammaFacilityOption(EAllUnitType::UNType_Nomadic,
	                                          static_cast<uint8>(ENomadicSubtype::Nomadic_GerGammaFacility));
	// Behind the HQ, clear of the ring the placement search walks for the crane.
	constexpr float GammaFacilityDistance = 5500.f;
	constexpr int32 GammaSpawnId = 7;
	// The built crane shows the base; the slewing upper, rope and grab are the crane rig's own components.
	const TCHAR* const SupplyCraneMeshName = TEXT("SM_GerSupplyCrane_Base");
	// While its pit counts down the crane must visibly work: slew past this and lower the grab at least this far.
	constexpr float RigMinWorkYawDeg = 20.f;
	constexpr float RigMinWorkDropCm = 50.f;
	// After the queue runs empty the crane turns back to rest within this.
	constexpr float RigRestTimeoutSeconds = 20.f;
	const FTrainingOption HarvesterOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_Harvester));
	// The crane's own queue builds this pit; it needs no Gamma Facility, so it outlives the requirement loss.
	const FTrainingOption CranePitOption(EAllUnitType::UNType_BuildingExpansion,
	                                     static_cast<uint8>(EBuildingExpansionType::BTX_GerPak40Pit));
	constexpr float BuildTimeTolerance = 3.f;
	// Time for the crane's death to clear its planned pit before the check.
	constexpr float CraneDeathCleanupSeconds = 2.f;
	// A static preview this close to a planned spot is that spot's preview.
	constexpr float PreviewMatchDistance = 300.f;

	enum ESupplyCraneStep : int32
	{
		CheckLockAndSpawnGamma = 0,
		WaitForUnlock,
		WaitForBuilt,
		WaitForQueuedCraneRemoved,
		WaitForCranePitBuilt,
		WaitForRigRest,
		WaitForCraneDeathCleanup
	};

	int32 GetQueuedCountOn(const UTrainerComponent& Trainer, const FTrainingOption& Option)
	{
		int32 ActiveIndex = INDEX_NONE;
		int32 TimeRemaining = 0;
		bool bIsPausedByResources = false;
		return Trainer.GetCurrentTrainingQueueState(ActiveIndex, TimeRemaining, bIsPausedByResources).FindRef(Option);
	}

	const FTrainingSubSectionState* FindSubSection(const UTrainerComponent& Trainer, const FString& DisplayName)
	{
		return Trainer.GetTrainingSubSections().FindByPredicate([&DisplayName](const FTrainingSubSectionState& SubSection)
		{
			return SubSection.DisplayName.ToString() == DisplayName;
		});
	}

	FString GetSubSectionNames(const UTrainerComponent& Trainer)
	{
		FString Names;
		for (const FTrainingSubSectionState& SubSection : Trainer.GetTrainingSubSections())
		{
			Names += SubSection.DisplayName.ToString() + TEXT(";");
		}
		return Names;
	}

	bool GetHasStaticPreviewNear(UWorld* World, const FVector& Spot)
	{
		for (TActorIterator<AStaticPreviewMesh> PreviewIterator(World); PreviewIterator; ++PreviewIterator)
		{
			if (IsValid(*PreviewIterator)
				&& FVector::Dist2D(PreviewIterator->GetActorLocation(), Spot) < PreviewMatchDistance)
			{
				return true;
			}
		}
		return false;
	}

	UTrainingMenuManager* GetTrainingMenuManager(const ACPPController* Controller)
	{
		const UMainGameUI* MainGameUI = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
		return IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
	}
}

void UFieldDefenseTestSubsystem::TickBuildingSupplyCrane()
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	ACPPController* Controller = GetController();
	if (not IsValid(Trainer) || not IsValid(Controller))
	{
		Check(false, TEXT("crane_trainer_and_controller_valid"));
		Finish();
		return;
	}
	URTSRequirement* CraneRequirement = GetRequirementTemplate(SupplyCraneOption);
	constexpr bool bIsCheckingForQueuedItem = false;
	switch (M_PhaseStep)
	{
	case CheckLockAndSpawnGamma:
		TickSupplyCrane_CheckLockAndSpawnGamma(*Trainer);
		return;
	case WaitForUnlock:
		{
			if (not RTSFunctionLibrary::RTSIsValid(M_TierTwoBuilding.Get()) || not IsValid(CraneRequirement)
				|| not CraneRequirement->CheckIsRequirementMet(Trainer, bIsCheckingForQueuedItem))
			{
				return;
			}
			Check(true, TEXT("crane_unlocked_by_gamma_facility"),
			      FString::Printf(TEXT("after=%.1fs"), GetPhaseSeconds()));
			// Placed first: the spot is only known after the call.
			const bool bCranePlanned = PlacePitAtValidSpot(M_PhaseSpot, SupplyCraneOption);
			Check(bCranePlanned, TEXT("crane_planned"), M_PhaseSpot.ToString());
			CheckFootprintFitsMesh(M_PhaseSpot, TEXT("crane_footprint_fits_mesh"));
			M_ConstructionStartSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case WaitForBuilt:
		{
			ABuildingExpansion* Crane = FindPitNear(M_PhaseSpot);
			if (not IsValid(Crane) || Crane->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
			{
				return;
			}
			const float BuildSeconds = GetWorld()->GetTimeSeconds() - M_ConstructionStartSeconds;
			const float ExpectedSeconds = MakeQueueItem(SupplyCraneOption).TotalTrainingTime;
			Check(FMath::Abs(BuildSeconds - ExpectedSeconds) <= BuildTimeTolerance, TEXT("crane_built_in_training_time"),
			      FString::Printf(TEXT("took=%.1f expected=%.1f"), BuildSeconds, ExpectedSeconds));
			Check(Crane->GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerSupplyCrane,
			      TEXT("crane_has_its_type"), Crane->GetClass()->GetName());
			const UStaticMeshComponent* Mesh = Crane->GetBuildingMeshComponent();
			const FString MeshName = IsValid(Mesh) ? GetNameSafe(Mesh->GetStaticMesh()) : TEXT("none");
			Check(MeshName == SupplyCraneMeshName, TEXT("built_crane_shows_its_mesh"), MeshName);
			const UWallHoleDamageComponent* Holes = Crane->FindComponentByClass<UWallHoleDamageComponent>();
			Check(IsValid(Holes) && Holes->GetWallMeshComponent() == Mesh, TEXT("crane_has_shell_hole_damage"));
			const UBxpCraneRigComponent* Rig = Crane->FindComponentByClass<UBxpCraneRigComponent>();
			Check(IsValid(Rig) && Rig->GetHasParts(), TEXT("built_crane_has_working_rig"));
			Check(IsValid(Rig) && Rig->GetPhase() == EBxpCraneRigPhase::Idle
			      && FMath::IsNearlyZero(Rig->GetSlewYawOffsetDeg()), TEXT("built_crane_rig_starts_at_rest"));
			Check(GetQueuedCount(SupplyCraneOption) == 0, TEXT("built_crane_left_queue"));
			M_PhasePit = Crane;
			ScheduleCapture(TEXT("crane_built"), M_PhaseSpot, 1.f);
			// The crane's own queue plans a pit first, so it trains while the HQ trains below.
			TickSupplyCrane_CheckCraneQueueAndPlanPit(*Crane, *Trainer);

			// A second crane waits in the queue (a unit trains first) while the Gamma Facility is destroyed.
			Trainer->AddToQueue(MakeQueueItem(HarvesterOption));
			FVector SecondSpot;
			const bool bSecondCranePlanned = PlacePitAtValidSpot(SecondSpot, SupplyCraneOption);
			Check(bSecondCranePlanned, TEXT("second_crane_planned"), SecondSpot.ToString());
			AHpPawnMaster* GammaFacility = Cast<AHpPawnMaster>(M_TierTwoBuilding.Get());
			Check(IsValid(GammaFacility), TEXT("gamma_facility_can_die"));
			if (IsValid(GammaFacility))
			{
				GammaFacility->TakeFatalDamage();
			}
			++M_PhaseStep;
			return;
		}
	case WaitForQueuedCraneRemoved:
		{
			if (GetQueuedCount(SupplyCraneOption) != 0)
			{
				return;
			}
			Check(true, TEXT("queued_crane_removed_when_gamma_lost"),
			      FString::Printf(TEXT("after=%.1fs"), GetPhaseSeconds()));
			Check(IsValid(CraneRequirement) && not CraneRequirement->CheckIsRequirementMet(
				      Trainer, bIsCheckingForQueuedItem), TEXT("crane_locked_again_without_gamma"));
			const ABuildingExpansion* BuiltCrane = M_PhasePit.Get();
			Check(RTSFunctionLibrary::RTSIsValid(M_PhasePit.Get())
			      && BuiltCrane->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built,
			      TEXT("built_crane_outlives_gamma_facility"));
			const UTrainerComponent* CraneTrainer = M_SupplyCraneQueue.CraneTrainer.Get();
			Check(IsValid(CraneTrainer) && GetQueuedCountOn(*CraneTrainer, CranePitOption) == 1,
			      TEXT("crane_pit_kept_when_gamma_lost"));
			++M_PhaseStep;
			return;
		}
	case WaitForCranePitBuilt:
		TickSupplyCrane_WaitForCranePitBuilt(*Trainer);
		return;
	case WaitForRigRest:
		TickSupplyCrane_WaitForRigRestThenKillCrane(*Trainer);
		return;
	case WaitForCraneDeathCleanup:
		TickSupplyCrane_CheckCraneDeathCleanup(*Trainer);
		return;
	default:
		return;
	}
}

void UFieldDefenseTestSubsystem::TickSupplyCrane_CheckLockAndSpawnGamma(UTrainerComponent& Trainer)
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	const ERTSFaction Faction = FRTS_Statics::GetPlayerFaction(this);
	UE_LOG(LogRTSSupplyCraneTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST crane faction=%s"),
	       *UEnum::GetValueAsString(Faction));
	Check(Faction == ERTSFaction::GerStrikeDivision, TEXT("crane_test_runs_as_strike_division"),
	      UEnum::GetValueAsString(Faction));
	const FTrainingSubSectionState* EconomySection = FindSubSection(Trainer, TEXT("Economy"));
	Check(EconomySection != nullptr && EconomySection->Options.Contains(SupplyCraneOption),
	      TEXT("crane_in_hq_economy_tab"));

	URTSRequirement* CraneRequirement = GetRequirementTemplate(SupplyCraneOption);
	const FTrainingOption RequiredUnit = IsValid(CraneRequirement)
		                                     ? CraneRequirement->GetRequiredUnit()
		                                     : FTrainingOption();
	Check(RequiredUnit == GammaFacilityOption, TEXT("crane_requires_gamma_facility"), RequiredUnit.GetTrainingName());
	constexpr bool bIsCheckingForQueuedItem = false;
	Check(IsValid(CraneRequirement) && not CraneRequirement->CheckIsRequirementMet(&Trainer, bIsCheckingForQueuedItem),
	      TEXT("crane_locked_without_gamma_facility"));

	const ACPPController* Controller = GetController();
	ARTSAsyncSpawner* Spawner = IsValid(Controller) ? Controller->GetRTSAsyncSpawner() : nullptr;
	const ANomadicVehicle* HQ = M_HQ.Get();
	FVector Ground;
	if (not IsValid(Spawner) || not IsValid(HQ)
		|| not GetGroundAt(FVector2D(HQ->GetActorLocation()) + FVector2D(0.f, -GammaFacilityDistance), Ground))
	{
		Check(false, TEXT("gamma_facility_spawn_setup"));
		Finish();
		return;
	}
	TWeakObjectPtr<UFieldDefenseTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		GammaFacilityOption, Ground, this, GammaSpawnId,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_TierTwoBuilding = SpawnedActor;
			}
		},
		FRotator::ZeroRotator);
	Check(bRequested, TEXT("gamma_facility_spawn_requested"));
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickSupplyCrane_CheckCraneQueueAndPlanPit(
	ABuildingExpansion& Crane,
	const UTrainerComponent& HqTrainer)
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	UTrainerComponent* CraneTrainer = Crane.GetTrainerComponent();
	Check(IsValid(CraneTrainer), TEXT("built_crane_has_own_queue"));
	if (not IsValid(CraneTrainer))
	{
		return;
	}
	M_SupplyCraneQueue.CraneTrainer = CraneTrainer;
	M_SupplyCraneQueue.Crane = &Crane;

	// The crane offers exactly the HQ's Field Defenses and Barriers tabs, in that order.
	const TArray<FTrainingSubSectionState>& CraneTabs = CraneTrainer->GetTrainingSubSections();
	const FTrainingSubSectionState* HqFieldDefenses = FindSubSection(HqTrainer, TEXT("Field Defenses"));
	const FTrainingSubSectionState* HqBarriers = FindSubSection(HqTrainer, TEXT("Barriers"));
	Check(CraneTabs.Num() == 2 && HqFieldDefenses && HqBarriers
	      && CraneTabs[0].Options == HqFieldDefenses->Options && CraneTabs[1].Options == HqBarriers->Options,
	      TEXT("crane_queue_has_hq_field_defense_tabs"),
	      FString::Printf(TEXT("crane=%s hq=%s"), *GetSubSectionNames(*CraneTrainer), *GetSubSectionNames(HqTrainer)));
	Check(not CraneTrainer->GetTrainingOptions().Contains(SupplyCraneOption)
	      && not CraneTrainer->GetTrainingOptions().Contains(HarvesterOption),
	      TEXT("crane_queue_has_no_economy_options"));
	Check(not CraneTrainer->GetUsesRallyPoint() && not FRallyPointActionHelpers::GetIsEnabledTrainer(&Crane),
	      TEXT("crane_has_no_rally_point"));

	ACPPController* Controller = GetController();
	Controller->SelectSingleUnitFromUI(&Crane);
	const UTrainingMenuManager* Menu = GetTrainingMenuManager(Controller);
	Check(IsValid(Menu) && Menu->MapTest_GetPrimarySelectedTrainer() == CraneTrainer,
	      TEXT("selected_crane_shows_its_queue"));

	FVector PitSpot;
	const bool bPitPlanned = PlanPitFromCraneMenu(*CraneTrainer, PitSpot);
	Check(bPitPlanned, TEXT("crane_menu_plans_pit"), PitSpot.ToString());
	Check(GetQueuedCountOn(HqTrainer, CranePitOption) == 0, TEXT("crane_pit_not_in_hq_queue"));
	M_SupplyCraneQueue.PitSpot = PitSpot;
	M_SupplyCraneQueue.PitStartSeconds = GetWorld()->GetTimeSeconds();
}

bool UFieldDefenseTestSubsystem::PlanPitFromCraneMenu(UTrainerComponent& CraneTrainer, FVector& OutSpot)
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	ACPPController* Controller = GetController();
	UTrainingMenuManager* Menu = GetTrainingMenuManager(Controller);
	if (not IsValid(Menu) || not IsValid(Controller->CPPConstructionPreviewRef))
	{
		return false;
	}
	// The player's way: the click on the pit in the crane's menu starts the placement for the crane's queue.
	bool bLockedByMission = false;
	(void)Menu->MapTest_ClickTrainingOption(&CraneTrainer, CranePitOption, bLockedByMission);
	if (bLockedByMission || not Controller->MapTest_GetIsFieldDefensePreviewActive() || not FindValidSpot(OutSpot))
	{
		return false;
	}
	const int32 QueuedBefore = GetQueuedCountOn(CraneTrainer, CranePitOption);
	float InclineDegrees = 0.f;
	const bool bAccepted = Controller->MapTest_PlaceFieldDefenseAt(OutSpot, InclineDegrees);
	// The pit is planned at the grid snapped spot the preview checked, not at the clicked ground.
	OutSpot = Controller->CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
	return bAccepted && GetQueuedCountOn(CraneTrainer, CranePitOption) == QueuedBefore + 1;
}

void UFieldDefenseTestSubsystem::TickSupplyCrane_WaitForCranePitBuilt(UTrainerComponent& HqTrainer)
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	UTrainerComponent* CraneTrainer = M_SupplyCraneQueue.CraneTrainer.Get();
	if (not IsValid(CraneTrainer))
	{
		Check(false, TEXT("crane_queue_alive_for_its_pit"));
		Finish();
		return;
	}
	float HqProgress = 0.f;
	float CraneProgress = 0.f;
	if (HqTrainer.GetActiveTrainingProgress(HqProgress) && CraneTrainer->GetActiveTrainingProgress(CraneProgress)
		&& HqProgress > 0.f && CraneProgress > 0.f)
	{
		M_SupplyCraneQueue.bSawCraneAndHqTrainTogether = true;
	}
	const ABuildingExpansion* WorkingCrane = M_SupplyCraneQueue.Crane.Get();
	const UBxpCraneRigComponent* Rig = IsValid(WorkingCrane)
		                                   ? WorkingCrane->FindComponentByClass<UBxpCraneRigComponent>()
		                                   : nullptr;
	if (IsValid(Rig))
	{
		// One frame of the crane at work: the grab well down at its first stop.
		constexpr float CaptureDropCm = 100.f;
		if (M_SupplyCraneQueue.RigMaxDropCm < CaptureDropCm && Rig->GetDropCm() >= CaptureDropCm)
		{
			ScheduleCapture(TEXT("crane_rig_working"), WorkingCrane->GetActorLocation(), 0.f);
		}
		M_SupplyCraneQueue.RigMaxYawDeg = FMath::Max(M_SupplyCraneQueue.RigMaxYawDeg,
		                                             FMath::Abs(Rig->GetSlewYawOffsetDeg()));
		M_SupplyCraneQueue.RigMaxDropCm = FMath::Max(M_SupplyCraneQueue.RigMaxDropCm, Rig->GetDropCm());
	}
	const ABuildingExpansion* Pit = FindPitNear(M_SupplyCraneQueue.PitSpot);
	if (not IsValid(Pit) || Pit->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		return;
	}
	Check(M_SupplyCraneQueue.RigMaxYawDeg >= RigMinWorkYawDeg && M_SupplyCraneQueue.RigMaxDropCm >= RigMinWorkDropCm,
	      TEXT("crane_rig_works_while_pit_builds"), FString::Printf(TEXT("max_yaw=%.1f max_drop=%.1f"),
	                                                                M_SupplyCraneQueue.RigMaxYawDeg,
	                                                                M_SupplyCraneQueue.RigMaxDropCm));
	const float BuildSeconds = GetWorld()->GetTimeSeconds() - M_SupplyCraneQueue.PitStartSeconds;
	const float ExpectedSeconds = MakeQueueItem(CranePitOption).TotalTrainingTime;
	Check(FMath::Abs(BuildSeconds - ExpectedSeconds) <= BuildTimeTolerance, TEXT("crane_pit_built_in_training_time"),
	      FString::Printf(TEXT("took=%.1f expected=%.1f"), BuildSeconds, ExpectedSeconds));
	Check(Pit->GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerPak40Pit, TEXT("crane_pit_has_its_type"));
	Check(M_SupplyCraneQueue.bSawCraneAndHqTrainTogether, TEXT("crane_and_hq_train_at_once"));
	Check(GetQueuedCountOn(*CraneTrainer, CranePitOption) == 0, TEXT("crane_pit_left_crane_queue"));
	ScheduleCapture(TEXT("crane_pit_built"), M_SupplyCraneQueue.PitSpot, 1.f);
	M_SupplyCraneQueue.RigRestWaitStartSeconds = GetWorld()->GetTimeSeconds();
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickSupplyCrane_WaitForRigRestThenKillCrane(UTrainerComponent& HqTrainer)
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	UTrainerComponent* CraneTrainer = M_SupplyCraneQueue.CraneTrainer.Get();
	const ABuildingExpansion* WorkingCrane = M_SupplyCraneQueue.Crane.Get();
	const UBxpCraneRigComponent* Rig = IsValid(WorkingCrane)
		                                   ? WorkingCrane->FindComponentByClass<UBxpCraneRigComponent>()
		                                   : nullptr;
	const float Waited = GetWorld()->GetTimeSeconds() - M_SupplyCraneQueue.RigRestWaitStartSeconds;
	const bool bAtRest = IsValid(Rig) && Rig->GetPhase() == EBxpCraneRigPhase::Idle;
	if (not bAtRest && Waited < RigRestTimeoutSeconds)
	{
		return;
	}
	Check(bAtRest && FMath::IsNearlyZero(Rig->GetSlewYawOffsetDeg()) && FMath::IsNearlyZero(Rig->GetDropCm()),
	      TEXT("crane_rig_returns_to_rest_without_work"), FString::Printf(TEXT("after=%.1fs"), Waited));
	if (not IsValid(CraneTrainer))
	{
		Check(false, TEXT("crane_queue_alive_before_death"));
		Finish();
		return;
	}

	// The crane dies with a pit planned: the pit goes with it, the HQ keeps training.
	const bool bDeathPitPlanned = PlanPitFromCraneMenu(*CraneTrainer, M_SupplyCraneQueue.DeathPitSpot);
	Check(bDeathPitPlanned, TEXT("crane_plans_pit_before_death"), M_SupplyCraneQueue.DeathPitSpot.ToString());
	M_SupplyCraneQueue.HqQueuedHarvestersAtCraneDeath = GetQueuedCountOn(HqTrainer, HarvesterOption);
	ABuildingExpansion* Crane = M_SupplyCraneQueue.Crane.Get();
	Check(IsValid(Crane), TEXT("crane_can_die"));
	if (IsValid(Crane))
	{
		Crane->TakeFatalDamage();
	}
	M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickSupplyCrane_CheckCraneDeathCleanup(const UTrainerComponent& HqTrainer)
{
	using namespace FieldDefenseSupplyCraneTestPrivate;
	if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < CraneDeathCleanupSeconds)
	{
		return;
	}
	Check(not RTSFunctionLibrary::RTSIsValid(M_SupplyCraneQueue.Crane.Get()), TEXT("crane_died"));
	Check(not IsValid(FindPitNear(M_SupplyCraneQueue.DeathPitSpot)), TEXT("crane_pit_under_way_died_with_crane"));
	Check(not GetHasStaticPreviewNear(GetWorld(), M_SupplyCraneQueue.DeathPitSpot),
	      TEXT("crane_pit_preview_removed_with_crane"));
	Check(HqTrainer.GetIsAbleToTrain() && not HqTrainer.GetIsPaused(), TEXT("hq_keeps_training_after_crane_death"),
	      FString::Printf(TEXT("hq_harvesters before=%d now=%d"), M_SupplyCraneQueue.HqQueuedHarvestersAtCraneDeath,
	                      GetQueuedCountOn(HqTrainer, HarvesterOption)));
	Finish();
}

#endif
