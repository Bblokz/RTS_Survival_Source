// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchPositionAITestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/Tests/TrenchPositionTestHelpers.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTrenchPositionAITest, Log, All);

#if RTS_WITH_MAP_TESTS
namespace TrenchPositionAITestPrivate
{
	const TCHAR* const TestSwitch = TEXT("TrenchPositionAIValidate");
	const TCHAR* const SovietSquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin.Rus_Squad_ArmoredMosin_C");
	const TCHAR* const GermanSquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	constexpr float StartDelaySeconds = 5.0f;
	constexpr float TestTimeoutSeconds = 300.0f;
	constexpr float DigTimeoutSeconds = 60.0f;
	constexpr float CrewTimeoutSeconds = 90.0f;
	constexpr int32 FramesBeforeExit = 5;
	constexpr int32 SovietSkirmishPlayer = 3;
	constexpr int32 StrikeDivisionPlayer = 4;
	constexpr int32 HumanTeam = 2;
	constexpr int32 AITeam = 1;
	// Open ground of RTS_ToCopySmall, where the skirmish fixtures put their base.
	const FVector BaseLocation(12796.0f, -15808.0f, 0.0f);
	const FVector StrikeDivisionBaseOffset(7000.0f, 0.0f, 0.0f);
	// The trenches are tried on a grid around the base, apart from each other.
	constexpr float SiteGridStepCm = 2500.0f;
	constexpr int32 SiteGridRings = 4;
	constexpr float SiteSpacingCm = 4500.0f;
	constexpr float TrenchLengthCm = 2500.0f;
	constexpr float TrenchAreaRadiusCm = 3000.0f;
	constexpr float TrenchYaw = 0.0f;
	// End cap and three straights at least; a shorter trench has no room for two positions.
	constexpr int32 MinimumPieces = 4;
	constexpr int32 TestBuildingPoints = 100;
	// The AI is asked more often than it may set positions.
	constexpr int32 MaximumSetAttempts = 14;
	constexpr float SquadBesideTrenchCm = 400.0f;
}
#endif

bool UTrenchPositionAITestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), TrenchPositionAITestPrivate::TestSwitch);
#else
	return false;
#endif
}

TStatId UTrenchPositionAITestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrenchPositionAITestSubsystem, STATGROUP_Tickables);
}

void UTrenchPositionAITestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (bM_IsFinished)
	{
		if (M_ExitFramesLeft > 0 && --M_ExitFramesLeft == 0)
		{
			FPlatformMisc::RequestExit(false, TEXT("TrenchPositionAIValidate"));
		}
		return;
	}
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_TestStartSeconds < 0.0f)
	{
		M_TestStartSeconds = World->GetTimeSeconds();
		M_StepStartSeconds = M_TestStartSeconds;
		UE_LOG(LogRTSTrenchPositionAITest, Display, TEXT("RTS_TRENCH_POSITION_AI_TEST started map=%s"),
		       *World->GetName());
	}
	if (World->GetTimeSeconds() - M_TestStartSeconds > TrenchPositionAITestPrivate::TestTimeoutSeconds)
	{
		Check(false, TEXT("test_timeout"), FString::Printf(TEXT("step=%s"), *UEnum::GetValueAsString(M_Step)));
		Finish();
		return;
	}
	switch (M_Step)
	{
	case ETrenchPositionAITestStep::WaitingForStart: TickWaitingForStart(); return;
	case ETrenchPositionAITestStep::Digging: TickDigging(); return;
	case ETrenchPositionAITestStep::WaitingForCrews: TickWaitingForCrews(); return;
	default: Finish(); return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
void UTrenchPositionAITestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSTrenchPositionAITest, Display, TEXT("RTS_TRENCH_POSITION_AI_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UTrenchPositionAITestSubsystem::EnterStep(const ETrenchPositionAITestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
}

float UTrenchPositionAITestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void UTrenchPositionAITestSubsystem::Finish()
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	M_ExitFramesLeft = TrenchPositionAITestPrivate::FramesBeforeExit;
	UE_LOG(LogRTSTrenchPositionAITest, Display, TEXT("RTS_TRENCH_POSITION_AI_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
}

void UTrenchPositionAITestSubsystem::TickWaitingForStart()
{
	using namespace TrenchPositionAITestPrivate;
	TrenchPositionTestHelpers::StartGameIfWaiting(*GetWorld());
	if (GetStepSeconds() < StartDelaySeconds)
	{
		return;
	}
	if (not SetUpCases())
	{
		Check(false, TEXT("ai_controllers_set_up"));
		Finish();
		return;
	}
	for (FTrenchPositionAITestCase& Case : M_Cases)
	{
		DigTrenchFor(Case);
	}
	EnterStep(ETrenchPositionAITestStep::Digging);
}

bool UTrenchPositionAITestSubsystem::SetUpCases()
{
	using namespace TrenchPositionAITestPrivate;
	UWorld& World = *GetWorld();
	// Only the human is hostile to the AIs, so their squads have nobody to chase.
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HumanTeam : AITeam);
	}
	M_HumanRadixiteAtStart = TrenchPositionTestHelpers::GetPlayerRadixite(World);
	FVector BaseOnGround = BaseLocation;
	(void)TrenchPositionTestHelpers::TryProjectToNavigation(World, BaseLocation, BaseOnGround);

	FTrenchPositionAITestCase Campaign;
	Campaign.Label = TEXT("campaign_soviet");
	Campaign.Controller = FindCampaignController();
	Campaign.SquadClassPath = SovietSquadClassPath;
	FTrenchPositionAITestCase SovietSkirmish;
	SovietSkirmish.Label = TEXT("skirmish_soviet");
	SovietSkirmish.Controller = SpawnSkirmishController(SovietSkirmishPlayer, false, BaseOnGround);
	SovietSkirmish.SquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/TankCrew/Squad_Rus_TankCrew.Squad_Rus_TankCrew_C");
	SovietSkirmish.bPaysBuildingPoints = true;
	FTrenchPositionAITestCase StrikeDivision;
	StrikeDivision.Label = TEXT("skirmish_strike_division");
	StrikeDivision.Controller = SpawnSkirmishController(StrikeDivisionPlayer, true, BaseOnGround + StrikeDivisionBaseOffset);
	StrikeDivision.SquadClassPath = GermanSquadClassPath;
	StrikeDivision.ExpectedKit = EFieldTrenchKit::German;
	StrikeDivision.bPaysBuildingPoints = true;
	M_Cases = {Campaign, SovietSkirmish, StrikeDivision};
	for (const FTrenchPositionAITestCase& Case : M_Cases)
	{
		UEnemyBaseTrenchComponent* Trenches = Case.Controller.IsValid()
			? Case.Controller->FindComponentByClass<UEnemyBaseTrenchComponent>()
			: nullptr;
		Check(IsValid(Trenches), TEXT("ai_controller_with_trench_component"), Case.Label);
		if (not IsValid(Trenches))
		{
			return false;
		}
		// The AI sets no position on its own while the test waits for the trenches: the test asks for each one.
		FEnemyBaseTrenchSettings Settings = Trenches->MapTest_GetSettings();
		Settings.bSetTrenchPositions = false;
		Trenches->MapTest_SetSettings(Settings);
	}
	return true;
}

AEnemyController* UTrenchPositionAITestSubsystem::FindCampaignController() const
{
	for (TActorIterator<AEnemyController> ControllerIterator(GetWorld()); ControllerIterator; ++ControllerIterator)
	{
		if (IsValid(*ControllerIterator) && not ControllerIterator->IsA<ASkirmishEnemyController>())
		{
			return *ControllerIterator;
		}
	}
	return nullptr;
}

AEnemyController* UTrenchPositionAITestSubsystem::SpawnSkirmishController(const int32 Player, const bool bStrikeDivision,
                                                                         const FVector& Location) const
{
	const FTransform Transform(FRotator::ZeroRotator, Location);
	ASkirmishEnemyController* Controller = GetWorld()->SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return nullptr;
	}
	Controller->ConfigureSkirmishPlayer(Player, bStrikeDivision, ESkirmishPersonality::Balanced,
	                                    ESkirmishBuildFocus::Normal);
	Controller->FinishSpawning(Transform);
	return Controller;
}

void UTrenchPositionAITestSubsystem::DigTrenchFor(FTrenchPositionAITestCase& Case)
{
	using namespace TrenchPositionAITestPrivate;
	UWorld& World = *GetWorld();
	UEnemyBaseTrenchComponent* Trenches = Case.Controller->FindComponentByClass<UEnemyBaseTrenchComponent>();
	const FVector Along = FRotator(0.0f, TrenchYaw, 0.0f).Vector();
	for (int32 GridX = -SiteGridRings; GridX <= SiteGridRings && not Case.Trench.IsValid(); ++GridX)
	{
		for (int32 GridY = -SiteGridRings; GridY <= SiteGridRings && not Case.Trench.IsValid(); ++GridY)
		{
			const FVector Site = BaseLocation + FVector(GridX * SiteGridStepCm, GridY * SiteGridStepCm, 0.0f);
			const bool bIsTaken = M_UsedSites.ContainsByPredicate([&Site](const FVector& UsedSite)
			{
				return FVector::Dist2D(UsedSite, Site) < SiteSpacingCm;
			});
			FVector Start;
			if (bIsTaken || not TrenchPositionTestHelpers::GetIsGroundFreeForTrench(
				World, Site - Along * TrenchLengthCm * 0.5f, TrenchYaw, TrenchLengthCm, Start))
			{
				continue;
			}
			FEnemyTrenchDigArea Area;
			Area.Centre = FVector(Site.X, Site.Y, Start.Z);
			Area.BuildRadius = TrenchAreaRadiusCm;
			ARTSFieldTrench* Trench = Trenches->DigPlannedTrench(
				Area, {FVector2D(Start), FVector2D(Start + Along * TrenchLengthCm)}, TrenchLengthCm);
			if (IsValid(Trench) && Trench->GetPieceCount() < MinimumPieces)
			{
				Trench->Destroy();
				continue;
			}
			if (IsValid(Trench))
			{
				Trench->SetDigSecondsPerMetre(TrenchPositionTestHelpers::FastDigSecondsPerMetre);
				Case.Trench = Trench;
				M_UsedSites.Add(Site);
			}
		}
	}
	const ARTSFieldTrench* Trench = Case.Trench.Get();
	Check(IsValid(Trench) && Trench->GetKit() == Case.ExpectedKit &&
	      Trench->GetOwningPlayer() == Case.Controller->GetControlledPlayer(),
	      TEXT("ai_digs_a_trench_of_its_own_kit"),
	      FString::Printf(TEXT("%s pieces=%d owner=%d"), *Case.Label, IsValid(Trench) ? Trench->GetPieceCount() : 0,
	                      IsValid(Trench) ? Trench->GetOwningPlayer() : -1));
}

void UTrenchPositionAITestSubsystem::TickDigging()
{
	using namespace TrenchPositionAITestPrivate;
	bool bAllDug = true;
	for (const FTrenchPositionAITestCase& Case : M_Cases)
	{
		bAllDug &= not Case.Trench.IsValid() || TrenchPositionTestHelpers::GetIsFullyDug(Case.Trench.Get());
	}
	if (not bAllDug && GetStepSeconds() < DigTimeoutSeconds)
	{
		return;
	}
	Check(bAllDug, TEXT("ai_trenches_dug_in_time"));
	for (FTrenchPositionAITestCase& Case : M_Cases)
	{
		if (not Case.Trench.IsValid() || not Case.Controller.IsValid())
		{
			Case.bCrewChecked = true;
			continue;
		}
		CheckPositionsOf(Case);
		SpawnSquadBesideTrench(Case);
	}
	Check(TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld()) == M_HumanRadixiteAtStart,
	      TEXT("ai_positions_cost_the_human_nothing"));
	EnterStep(ETrenchPositionAITestStep::WaitingForCrews);
}

void UTrenchPositionAITestSubsystem::CheckSetsNothingWithoutPoints(const FTrenchPositionAITestCase& Case,
                                                                   UEnemyBaseTrenchComponent& Trenches)
{
	UEnemyStrategicAIComponent* Economy = Case.Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Economy))
	{
		Check(false, TEXT("skirmish_ai_has_an_economy"), Case.Label);
		return;
	}
	(void)Economy->TrySpendBuildingPoints(Economy->GetBuildingPoints());
	const ARTSTrenchModification* Unpaid = Trenches.TrySetTrenchPosition();
	Check(not IsValid(Unpaid) && Trenches.CountTrenchPositions() == 0 && Economy->GetBuildingPoints() == 0,
	      TEXT("ai_without_building_points_sets_nothing"), Case.Label);
	Economy->AddBuildingPoints(TrenchPositionAITestPrivate::TestBuildingPoints);
}

void UTrenchPositionAITestSubsystem::CheckPositionsOf(FTrenchPositionAITestCase& Case)
{
	using namespace TrenchPositionAITestPrivate;
	UEnemyBaseTrenchComponent* Trenches = Case.Controller->FindComponentByClass<UEnemyBaseTrenchComponent>();
	const UEnemyStrategicAIComponent* Economy = Case.Controller->GetEnemyStrategicAIComponent();
	FEnemyBaseTrenchSettings Settings = Trenches->MapTest_GetSettings();
	Settings.bSetTrenchPositions = true;
	Settings.TrenchPositionCooldownSeconds = 0.0f;
	Trenches->MapTest_SetSettings(Settings);
	if (Case.bPaysBuildingPoints)
	{
		CheckSetsNothingWithoutPoints(Case, *Trenches);
	}
	const int32 PointsBefore = IsValid(Economy) ? Economy->GetBuildingPoints() : 0;
	const ARTSTrenchModification* First = Trenches->TrySetTrenchPosition();
	const int32 PointsSpent = IsValid(Economy) ? PointsBefore - Economy->GetBuildingPoints() : 0;
	CheckFirstPosition(Case, First, PointsSpent);
	for (int32 Attempt = 0; Attempt < MaximumSetAttempts; ++Attempt)
	{
		(void)Trenches->TrySetTrenchPosition();
	}
	// On the test's trench: as many as the cap allows, apart from each other.
	TArray<const ARTSTrenchModification*> OnTrench;
	const ARTSFieldTrench* Trench = Case.Trench.Get();
	for (int32 PieceIndex = 0; PieceIndex < Trench->GetPieceCount(); ++PieceIndex)
	{
		if (const ARTSTrenchModification* Position = Trench->GetModificationOfPiece(PieceIndex))
		{
			OnTrench.Add(Position);
		}
	}
	const float Apart = OnTrench.Num() == 2
		? FVector::Dist2D(OnTrench[0]->GetSlot().PivotLocation, OnTrench[1]->GetSlot().PivotLocation)
		: 0.0f;
	Check(OnTrench.Num() == Settings.MaxTrenchPositionsPerTrench &&
	      Trenches->CountTrenchPositions() <= Settings.MaxTrenchPositions &&
	      (OnTrench.Num() != 2 || Apart >= Settings.MinimumTrenchPositionSpacing),
	      TEXT("ai_fills_its_trench_to_the_cap_and_keeps_positions_apart"),
	      FString::Printf(TEXT("%s on_trench=%d cap=%d apart=%.0fcm all=%d"), *Case.Label, OnTrench.Num(),
	                      Settings.MaxTrenchPositionsPerTrench, Apart, Trenches->CountTrenchPositions()));
}

void UTrenchPositionAITestSubsystem::CheckFirstPosition(const FTrenchPositionAITestCase& Case,
                                                        const ARTSTrenchModification* Position, const int32 PointsSpent)
{
	const FTrenchModificationDefinition* Definition = IsValid(Position)
		? TrenchModifications::FindDefinition(Position->GetModificationType())
		: nullptr;
	const FString TypeName = IsValid(Position)
		? Global_GetBxpTypeEnumAsString(Position->GetModificationType())
		: FString(TEXT("no position"));
	Check(Definition != nullptr, TEXT("ai_sets_a_trench_position"), Case.Label + TEXT(" ") + TypeName);
	if (Definition == nullptr)
	{
		return;
	}
	const bool bIsOfKit = Definition->Kit == Case.ExpectedKit && Definition->AIWeight > 0 &&
		(Case.ExpectedKit != EFieldTrenchKit::Soviet ||
			Position->GetModificationType() == EBuildingExpansionType::BTX_RusTrenchDShK);
	Check(bIsOfKit, TEXT("ai_position_is_of_its_own_kit"), Case.Label + TEXT(" ") + TypeName);
	Check(Position->GetOwningPlayerOfPosition() == Case.Controller->GetControlledPlayer() &&
	      IsValid(Position->GetGun()) == Definition->GetHasGun() && not Position->GetIsPreview(),
	      TEXT("ai_position_is_its_own_with_its_gun"),
	      FString::Printf(TEXT("%s owner=%d gun=%s"), *Case.Label, Position->GetOwningPlayerOfPosition(),
	                      *GetNameSafe(Position->GetGun())));
	const int32 ExpectedPoints = Case.bPaysBuildingPoints ? Definition->AIBuildingPoints : 0;
	Check(PointsSpent == ExpectedPoints, TEXT("ai_pays_the_positions_building_points"),
	      FString::Printf(TEXT("%s spent=%d expected=%d"), *Case.Label, PointsSpent, ExpectedPoints));
}

void UTrenchPositionAITestSubsystem::SpawnSquadBesideTrench(FTrenchPositionAITestCase& Case) const
{
	using namespace TrenchPositionAITestPrivate;
	UWorld& World = *GetWorld();
	UClass* SquadClass = LoadClass<ASquadController>(nullptr, Case.SquadClassPath);
	const ARTSFieldTrench* Trench = Case.Trench.Get();
	if (not IsValid(SquadClass) || not IsValid(Trench) || Trench->GetPieceCount() == 0)
	{
		return;
	}
	const FVector Middle = Trench->GetPieces()[Trench->GetPieceCount() / 2].GroundTransform.GetLocation();
	constexpr float IdleCrewDistanceCm = 2400.0f;
	const float SpawnDistance = Case.Controller->GetControlledPlayer() == SovietSkirmishPlayer
		? IdleCrewDistanceCm : SquadBesideTrenchCm;
	const FVector Beside = Middle + FRotator(0.0f, TrenchYaw + 90.0f, 0.0f).Vector() * SpawnDistance;
	FVector SpawnLocation = Beside;
	(void)TrenchPositionTestHelpers::TryProjectToNavigation(World, Beside, SpawnLocation);
	Case.Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, SquadClass, FTransform(SpawnLocation), static_cast<uint8>(Case.Controller->GetControlledPlayer())));
}

const ARTSTrenchModification* UTrenchPositionAITestSubsystem::FindMannedPosition(
	const FTrenchPositionAITestCase& Case) const
{
	const UEnemyBaseTrenchComponent* Trenches = Case.Controller.IsValid()
		? Case.Controller->FindComponentByClass<UEnemyBaseTrenchComponent>()
		: nullptr;
	if (not IsValid(Trenches))
	{
		return nullptr;
	}
	for (const TWeakObjectPtr<ARTSFieldTrench>& DugTrench : Trenches->GetDugTrenches())
	{
		const ARTSFieldTrench* Trench = DugTrench.Get();
		for (int32 PieceIndex = 0; IsValid(Trench) && PieceIndex < Trench->GetPieceCount(); ++PieceIndex)
		{
			const ARTSTrenchModification* Position = Trench->GetModificationOfPiece(PieceIndex);
			if (IsValid(Position) && Position->GetIsManned() &&
				Position->GetOperator()->GetOwningPlayer() == Case.Controller->GetControlledPlayer() &&
				(Case.Controller->GetControlledPlayer() != TrenchPositionAITestPrivate::SovietSkirmishPlayer ||
				 (Case.Squad.IsValid() && Case.Squad->GetSquadUnitsChecked().Contains(Position->GetOperator()))))
			{
				return Position;
			}
		}
	}
	return nullptr;
}

void UTrenchPositionAITestSubsystem::TickWaitingForCrews()
{
	using namespace TrenchPositionAITestPrivate;
	const bool bTimedOut = GetStepSeconds() > CrewTimeoutSeconds;
	bool bAllChecked = true;
	for (FTrenchPositionAITestCase& Case : M_Cases)
	{
		if (Case.bCrewChecked)
		{
			continue;
		}
		const ARTSTrenchModification* Manned = FindMannedPosition(Case);
		// He steps to his place and takes up his pose a moment after he took the gun.
		const bool bPoseIsPlaying = IsValid(Manned) && Manned->MapTest_IsOperatorPosePlaying();
		if (not bPoseIsPlaying && not bTimedOut)
		{
			bAllChecked = false;
			continue;
		}
		Case.bCrewChecked = true;
		Check(IsValid(Manned), TEXT("ai_squad_beside_its_trench_mans_a_gun"),
		      FString::Printf(TEXT("%s after=%.1fs squad=%s"), *Case.Label, GetStepSeconds(),
		                      *GetNameSafe(Case.Squad.Get())));
		Check(bPoseIsPlaying, TEXT("ai_gunner_uses_operator_animation"),
		      FString::Printf(TEXT("%s soldier=%s"), *Case.Label,
		                      IsValid(Manned) ? *GetNameSafe(Manned->GetOperator()) : TEXT("none")));
	}
	if (bAllChecked)
	{
		EnterStep(ETrenchPositionAITestStep::Done);
	}
}
#endif
