// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyPlacementTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "NavigationSystem.h"
#include "Engine/DamageEvents.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Enemy/Convoy/Convoy.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRouteActor/EnemyConvoyRoute.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Strongpoint/EnemyStrongpoint.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/RTSMiniMapRouteHighlightSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSEnemyPlacementTest, Log, All);

namespace EnemyPlacementTestPrivate
{
	const FRTSMiniMapRouteHighlight* FindConvoyHighlight(const AConvoy& Convoy)
	{
		const URTSMiniMapRouteHighlightSubsystem* const Highlights =
			UWorld::GetSubsystem<URTSMiniMapRouteHighlightSubsystem>(Convoy.GetWorld());
		if (not IsValid(Highlights))
		{
			return nullptr;
		}
		return Highlights->GetHighlights().FindByPredicate([ConvoyId = Convoy.GetConvoyId()](
			const FRTSMiniMapRouteHighlight& Highlight)
		{
			return Highlight.M_ConvoyId == ConvoyId;
		});
	}

	const TCHAR* const Switch = TEXT("EnemyPlacementValidate");
	const TCHAR* const ConvoyDefinitionPath = TEXT("/Game/RTS_Survival/Blueprints/Convoy/DA_Convoy_Fuel.DA_Convoy_Fuel");
	constexpr double StartDelaySeconds = 8.0;
	constexpr int32 TestWaveSupply = 500;

	// Scripted run: each step waits for its event (assets load slowly on a cold start), then these seconds.
	constexpr double CheckGarrisonAfterSpawnSeconds = 5.0;
	constexpr double CheckReleaseAfterKillSeconds = 2.0;
	constexpr double MaxWaitForConvoyIconSeconds = 20.0;
	constexpr double EndFirstConvoyAfterReleaseSeconds = 2.0;
	constexpr double CheckClearedAfterEndSeconds = 1.0;
	// After the second convoy started; long enough for its column to spawn.
	constexpr double SecondConvoyLifeSeconds = 6.0;
	constexpr double CheckRoutesAfterSecondEndSeconds = 3.0;
	constexpr double GiveUpSeconds = 120.0;

	constexpr float KillDamage = 1000000.f;
	constexpr float GroundTraceHalfHeight = 100000.f;
	const FVector NavExtent(2000.f, 2000.f, 5000.f);

	const FVector StrongpointOffset(0.f, -3000.f, 0.f);
	const FVector ReinforcementOffset(-3500.f, -6000.f, 0.f);
	const FVector ConvoyRouteOffset(-4000.f, 3000.f, 0.f);
	const FVector DeadRouteOffset(-4000.f, 9000.f, 0.f);
	constexpr float RouteProbeSpacing = 600.f;
	const FVector ConvoyExitPoint(8000.f, 0.f, 0.f);
	// Far below the map: no navmesh projection reaches it, so the fallback route's main points have no drive path.
	const FVector UnreachableExitPoint(8000.f, 0.f, -500000.f);
	const FVector VehiclePostLocation(600.f, 0.f, 0.f);
	constexpr float VehiclePostYaw = 90.f;
	const FVector SquadPostLocation(-600.f, 300.f, 0.f);
	const FVector HardPostLocation(0.f, 900.f, 0.f);
	const FVector ThreatPoint(5000.f, 0.f, 0.f);
	constexpr float TrenchRadius = 3000.f;
	// The trench base must face ThreatPoint, which lies straight along +X.
	const FVector2D ExpectedThreatDirection(1.f, 0.f);
	constexpr float StrongpointDigInDelaySeconds = 1.f;
	constexpr float ReleaseLossFraction = 0.5f;
	constexpr float ReinforcementLossFraction = 0.25f;
	// The hard post is manned only from Ironman up.
	constexpr int32 ExpectedDefendersOnIronman = 3;
	constexpr int32 ExpectedDefendersBelowIronman = 2;

	constexpr float PostTolerance = 300.f;
	constexpr float FacingToleranceDegrees = 25.f;
	constexpr float TrenchCentreTolerance = 10.f;
	constexpr float ThreatDirectionMinDot = 0.99f;

	constexpr int32 VehiclePostIndex = 0;
	constexpr int32 SquadPostIndex = 1;
	constexpr int32 HardPostIndex = 2;

	constexpr int32 ConvoyCount = 2;
	constexpr float ConvoyIntervalSeconds = 3.f;
	constexpr int32 TierStepPerConvoy = 1;
	constexpr int32 TierEasy = 0;
	constexpr int32 TierHard = 1;

	// Printed in a result detail when the object to count is missing.
	constexpr int32 MissingCountForLog = -1;

	FEnemyPlacementUnit GetTankOption()
	{
		return FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_SU_85);
	}

	FEnemyPlacementUnit GetSquadOption()
	{
		return FEnemyPlacementUnit::MakeSquad(ESquadSubtype::Squad_Rus_Mosin);
	}
}

bool UEnemyPlacementTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), EnemyPlacementTestPrivate::Switch);
#else
	return false;
#endif
}

TStatId UEnemyPlacementTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEnemyPlacementTestSubsystem, STATGROUP_Tickables);
}

void UEnemyPlacementTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Finished)
	{
		return;
	}
	ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		return;
	}
	if (M_TestStartSeconds < 0.0)
	{
		M_TestStartSeconds = World->GetTimeSeconds() + EnemyPlacementTestPrivate::StartDelaySeconds;
		return;
	}
	if (M_Step == EStep::WaitingForStart)
	{
		if (World->GetTimeSeconds() >= M_TestStartSeconds)
		{
			StartTest();
		}
		return;
	}
	if (GetTestSeconds() > EnemyPlacementTestPrivate::GiveUpSeconds)
	{
		Check(false, TEXT("finished_in_time"), FString::Printf(TEXT("stuck at step %d"), static_cast<int32>(M_Step)));
		Evaluate();
		return;
	}
	TickSteps();
#endif
}

double UEnemyPlacementTestSubsystem::GetTestSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_TestStartSeconds;
}

#if RTS_WITH_MAP_TESTS

bool UEnemyPlacementTestSubsystem::GetIsStepDue(const double DueSeconds) const
{
	return GetTestSeconds() >= DueSeconds;
}

void UEnemyPlacementTestSubsystem::TickSteps()
{
	if (not GetIsCurrentStepDue())
	{
		return;
	}
	RunCurrentStep();
}

bool UEnemyPlacementTestSubsystem::GetIsCurrentStepDue() const
{
	using namespace EnemyPlacementTestPrivate;
	switch (M_Step)
	{
	case EStep::CheckGarrison:
		return M_GarrisonSpawnedSeconds >= 0.0
			&& GetIsStepDue(M_GarrisonSpawnedSeconds + CheckGarrisonAfterSpawnSeconds);
	case EStep::KillConvoyTruck:
		// Waits for the column to form and put its icon on the lead truck (checked in KillFirstConvoyTruck).
		return GetHasLivingTruckOrFinishedFirstConvoy()
			&& (GetHasFirstConvoyIcon() || GetIsStepDue(M_LastStepSeconds + MaxWaitForConvoyIconSeconds));
	case EStep::CheckReleaseAndReinforcements:
		return GetIsStepDue(M_LastStepSeconds + CheckReleaseAfterKillSeconds);
	case EStep::EndFirstConvoy:
		return GetIsStepDue(M_LastStepSeconds + EndFirstConvoyAfterReleaseSeconds);
	case EStep::CheckCleared:
		return GetIsStepDue(M_LastStepSeconds + CheckClearedAfterEndSeconds);
	case EStep::EndSecondConvoy:
		return M_SecondConvoyStartSeconds >= 0.0
			&& GetIsStepDue(M_SecondConvoyStartSeconds + SecondConvoyLifeSeconds);
	case EStep::CheckRoutes:
		return GetIsStepDue(M_LastStepSeconds + CheckRoutesAfterSecondEndSeconds);
	default:
		return false;
	}
}

void UEnemyPlacementTestSubsystem::RunCurrentStep()
{
	switch (M_Step)
	{
	case EStep::CheckGarrison:
		CheckGarrison();
		AdvanceStep(EStep::KillConvoyTruck);
		break;
	case EStep::KillConvoyTruck:
		KillFirstConvoyTruck();
		AdvanceStep(EStep::CheckReleaseAndReinforcements);
		break;
	case EStep::CheckReleaseAndReinforcements:
		CheckReleaseAndReinforcements();
		AdvanceStep(EStep::EndFirstConvoy);
		break;
	case EStep::EndFirstConvoy:
		CheckFirstConvoyFinished();
		AdvanceStep(EStep::CheckCleared);
		break;
	case EStep::CheckCleared:
		CheckCleared();
		AdvanceStep(EStep::EndSecondConvoy);
		break;
	case EStep::EndSecondConvoy:
		EndNewestConvoy();
		AdvanceStep(EStep::CheckRoutes);
		break;
	case EStep::CheckRoutes:
		CheckRoutes();
		Evaluate();
		break;
	default:
		break;
	}
}

void UEnemyPlacementTestSubsystem::AdvanceStep(const EStep NextStep)
{
	M_Step = NextStep;
	M_LastStepSeconds = GetTestSeconds();
}

bool UEnemyPlacementTestSubsystem::GetHasLivingTruckOrFinishedFirstConvoy() const
{
	if (not M_ConvoyOutcomes.IsEmpty())
	{
		return true;
	}
	if (M_StartedConvoys.IsEmpty() || not M_StartedConvoys[0].IsValid())
	{
		return false;
	}
	TArray<FConvoyMemberSnapshot> Snapshots;
	M_StartedConvoys[0]->GetMemberSnapshots(Snapshots);
	return Snapshots.ContainsByPredicate([](const FConvoyMemberSnapshot& Snapshot)
	{
		return Snapshot.Role == EConvoyUnitRole::Truck && Snapshot.Actor.IsValid();
	});
}

bool UEnemyPlacementTestSubsystem::GetHasFirstConvoyIcon() const
{
	return not M_StartedConvoys.IsEmpty() && M_StartedConvoys[0].IsValid()
		&& not M_StartedConvoys[0]->M_ConvoyIconId.IsNone();
}

void UEnemyPlacementTestSubsystem::StartTest()
{
	using namespace EnemyPlacementTestPrivate;
	AEnemyController* const EnemyController = FRTS_Statics::GetEnemyController(this);
	const bool bHasCenter = FindNavigableCenter(M_Center);
	const bool bHasDifficulty = EnemyPlacement::TryGetGameDifficulty(this, M_Difficulty);
	M_ConvoyDefinition = LoadObject<UConvoyDefinition>(nullptr, ConvoyDefinitionPath);
	const bool bHasConvoyDefinition = GetIsValidConvoyDefinition();
	Check(IsValid(EnemyController) && bHasCenter && bHasDifficulty && bHasConvoyDefinition, TEXT("setup"),
	      FString::Printf(TEXT("enemy_controller=%d nav_center=%d difficulty=%d convoy_definition=%d"),
	                      IsValid(EnemyController), bHasCenter, bHasDifficulty, bHasConvoyDefinition));
	if (not IsValid(EnemyController) || not bHasCenter || not bHasConvoyDefinition)
	{
		Evaluate();
		return;
	}
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST difficulty %s"),
	       *UEnum::GetValueAsString(M_Difficulty));
	M_EnemyController = EnemyController;
	EnemyController->SetEnemyWaveSupply(TestWaveSupply);
	SpawnReinforcementSpawner();
	SpawnStrongpoint();
	SpawnConvoyRoutes();
	M_Step = EStep::CheckGarrison;
}

// ------------------------------------------------------------------
// Strongpoint
// ------------------------------------------------------------------

void UEnemyPlacementTestSubsystem::SpawnReinforcementSpawner()
{
	using namespace EnemyPlacementTestPrivate;
	const FVector Location = M_Center + ReinforcementOffset;
	AEnemyWaveSpawner* const Spawner = GetWorld()->SpawnActorDeferred<AEnemyWaveSpawner>(
		AEnemyWaveSpawner::StaticClass(), FTransform(Location));
	if (not IsValid(Spawner))
	{
		return;
	}
	Spawner->SpawnerId = TEXT("Test_Reinforcements");
	Spawner->Timing.bStartOnBeginPlay = false;
	Spawner->Timing.FirstWaveDelay = 0.f;
	Spawner->SpawnPoints = {FVector::ZeroVector};
	Spawner->Waypoints = {M_Center + StrongpointOffset - Location};
	FEnemyWaveSpawnerUnitEntry Entry;
	Entry.UnitOptions = {GetTankOption()};
	Spawner->Units.BaseUnits = {Entry};
	Spawner->FinishSpawning(FTransform(Location));
	M_ReinforcementSpawner = Spawner;
}

void UEnemyPlacementTestSubsystem::SpawnStrongpoint()
{
	using namespace EnemyPlacementTestPrivate;
	const FVector Location = M_Center + StrongpointOffset;
	AEnemyStrongpoint* const Strongpoint = GetWorld()->SpawnActorDeferred<AEnemyStrongpoint>(
		AEnemyStrongpoint::StaticClass(), FTransform(Location));
	if (not IsValid(Strongpoint))
	{
		Check(false, TEXT("spawn_strongpoint"), TEXT("could not spawn"));
		return;
	}
	ConfigureStrongpoint(*Strongpoint);
	Strongpoint->FinishSpawning(FTransform(Location));
	Strongpoint->OnGarrisonSpawned.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnGarrisonSpawned);
	Strongpoint->OnGarrisonReleased.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnGarrisonReleased);
	Strongpoint->OnReinforcementsCalled.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnReinforcementsCalled);
	Strongpoint->OnStrongpointCleared.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnStrongpointCleared);
	M_Strongpoint = Strongpoint;
	Strongpoint->SpawnGarrison();
	// A second call must not spawn a second garrison or add a second trench base.
	Strongpoint->SpawnGarrison();
	Check(AEnemyStrongpoint::FindEnemyStrongpoint(this, TEXT("Test_Strongpoint")) == Strongpoint,
	      TEXT("find_strongpoint_by_id"), TEXT("Test_Strongpoint"));
}

void UEnemyPlacementTestSubsystem::ConfigureStrongpoint(AEnemyStrongpoint& Strongpoint) const
{
	using namespace EnemyPlacementTestPrivate;
	Strongpoint.StrongpointId = TEXT("Test_Strongpoint");
	Strongpoint.Timing.bSpawnOnBeginPlay = false;
	Strongpoint.Timing.SpawnDelay = 0.f;
	Strongpoint.Timing.DigInDelay = StrongpointDigInDelaySeconds;

	FEnemyStrongpointPost VehiclePost;
	VehiclePost.Post = FTransform(FRotator(0.f, VehiclePostYaw, 0.f), VehiclePostLocation);
	VehiclePost.UnitOptions = {GetTankOption()};
	VehiclePost.bDigIn = true;

	FEnemyStrongpointPost SquadPost;
	SquadPost.Post.SetLocation(SquadPostLocation);
	SquadPost.UnitOptions = {GetSquadOption()};
	SquadPost.bDigIn = false;
	// Held exactly on the post; with cover on it may settle beside the dug-in vehicle instead.
	SquadPost.bTakeNearbyCover = false;

	// Manned only from Ironman up; on the test's own difficulty it must stay empty unless that is Ironman.
	FEnemyStrongpointPost HardPost;
	HardPost.Post.SetLocation(HardPostLocation);
	HardPost.UnitOptions = {GetTankOption()};
	HardPost.FromDifficulty = ERTSGameDifficulty::Ironman;
	HardPost.bDigIn = true;

	Strongpoint.Posts = {VehiclePost, SquadPost, HardPost};
	Strongpoint.Release.Release = EEnemyStrongpointRelease::OnLosses;
	Strongpoint.Release.LossFraction = ReleaseLossFraction;
	Strongpoint.Release.bReleaseDugInDefenders = false;
	Strongpoint.Reinforcements.Spawners = {M_ReinforcementSpawner};
	Strongpoint.Reinforcements.LossFraction = ReinforcementLossFraction;
	Strongpoint.Trenches.bDigTrenches = true;
	Strongpoint.Trenches.PerimeterRadius = TrenchRadius;
	Strongpoint.Trenches.bFaceThreatPoint = true;
	Strongpoint.Trenches.ThreatPoint = ThreatPoint;
	Strongpoint.Minimap.bShowOnMinimap = true;
}

void UEnemyPlacementTestSubsystem::OnGarrisonSpawned(AEnemyStrongpoint* Strongpoint, const TArray<AActor*>& Units)
{
	M_GarrisonSpawnedBroadcasts++;
	M_GarrisonSpawnedSeconds = GetTestSeconds();
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST garrison spawned %d units"), Units.Num());
}

void UEnemyPlacementTestSubsystem::OnGarrisonReleased(AEnemyStrongpoint* Strongpoint, const TArray<AActor*>& Units)
{
	M_ReleasedUnitCount += Units.Num();
	if (not GetIsValidEnemyController())
	{
		return;
	}
	const UEnemyDirectControlComponent* const DirectControl = M_EnemyController->GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return;
	}
	// Checked now: the strategic AI may pick the released units for an action (out of the idle list) right after.
	const TArray<AActor*> Registered = DirectControl->GetRegisteredDirectControlUnits();
	for (AActor* const Unit : Units)
	{
		M_ReleasedUnitsRegistered += Registered.Contains(Unit) ? 1 : 0;
		bM_ReleasedSquad |= Unit != nullptr && Unit->IsA<ASquadController>();
	}
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST garrison released %d units"), Units.Num());
}

void UEnemyPlacementTestSubsystem::OnReinforcementsCalled(AEnemyStrongpoint* Strongpoint)
{
	M_ReinforcementsBroadcasts++;
}

void UEnemyPlacementTestSubsystem::OnStrongpointCleared(AEnemyStrongpoint* Strongpoint)
{
	M_ClearedBroadcasts++;
}

void UEnemyPlacementTestSubsystem::CheckGarrison()
{
	using namespace EnemyPlacementTestPrivate;
	if (not GetIsValidStrongpoint())
	{
		Check(false, TEXT("strongpoint_alive"), TEXT("gone"));
		return;
	}
	M_ExpectedDefenders = M_Difficulty == ERTSGameDifficulty::Ironman
		                      ? ExpectedDefendersOnIronman
		                      : ExpectedDefendersBelowIronman;
	Check(M_GarrisonSpawnedBroadcasts == 1 && M_Strongpoint->GetDefenderCount() == M_ExpectedDefenders,
	      TEXT("garrison_per_difficulty"),
	      FString::Printf(TEXT("broadcasts=%d defenders=%d expected=%d"), M_GarrisonSpawnedBroadcasts,
	                      M_Strongpoint->GetDefenderCount(), M_ExpectedDefenders));
	for (const FEnemyStrongpointDefender& Defender : M_Strongpoint->M_Defenders)
	{
		CheckDefenderOnPost(Defender.Unit.Get(), Defender.PostIndex);
	}
	CheckDigIn();
	CheckTrenchBase();
	Check(not M_Strongpoint->M_MinimapIconId.IsNone(), TEXT("strongpoint_minimap_icon"),
	      M_Strongpoint->M_MinimapIconId.ToString());
	Check(M_ReinforcementsBroadcasts == 0 && M_ReleasedUnitCount == 0, TEXT("nothing_released_before_losses"),
	      FString::Printf(TEXT("reinforcements=%d released=%d"), M_ReinforcementsBroadcasts, M_ReleasedUnitCount));
	CheckNothingVisibleInGame(M_Strongpoint, TEXT("strongpoint"));
	CheckNothingVisibleInGame(M_ConvoyRoute, TEXT("convoy_route"));
	// Dug-in defenders die first: losses reach the reinforcement and release fractions, the squad is released.
	KillDefenders(true);
}

void UEnemyPlacementTestSubsystem::CheckDefenderOnPost(const AActor* Defender, const int32 PostIndex)
{
	using namespace EnemyPlacementTestPrivate;
	if (not IsValid(Defender) || not M_Strongpoint->Posts.IsValidIndex(PostIndex))
	{
		Check(false, FString::Printf(TEXT("defender_post_%d"), PostIndex), TEXT("no defender"));
		return;
	}
	const FEnemyStrongpointPost& StrongpointPost = M_Strongpoint->Posts[PostIndex];
	const FVector PostLocation = M_Strongpoint->GetPostWorldLocation(StrongpointPost);
	FVector DefenderLocation = Defender->GetActorLocation();
	FString Diagnostics;
	if (ASquadController* const Squad = Cast<ASquadController>(const_cast<AActor*>(Defender)))
	{
		// A squad stands where its soldiers are; the controller actor itself may stay at the spawn point.
		DefenderLocation = Squad->GetSquadLocation();
		const UEnemyBaseTrenchComponent* const BaseTrenches = GetIsValidEnemyController()
			                                                      ? M_EnemyController->GetEnemyBaseTrenchComponent()
			                                                      : nullptr;
		Diagnostics = FString::Printf(TEXT(" controller %.0f cm away, command %s, offset from post %s, trenches %d"),
		                              FVector::Dist2D(PostLocation, Defender->GetActorLocation()),
		                              *UEnum::GetValueAsString(Squad->GetActiveCommandID()),
		                              *(DefenderLocation - PostLocation).ToCompactString(),
		                              IsValid(BaseTrenches) ? BaseTrenches->GetDugTrenches().Num() : MissingCountForLog);
	}
	const float Distance = FVector::Dist2D(PostLocation, DefenderLocation);
	Check(Distance <= PostTolerance, FString::Printf(TEXT("defender_on_post_%d"), PostIndex),
	      FString::Printf(TEXT("%.0f cm from the post%s"), Distance, *Diagnostics));
	if (not Defender->IsA<ATankMaster>())
	{
		return;
	}
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(Defender->GetActorRotation().Yaw,
	                                                               M_Strongpoint->GetPostWorldYaw(StrongpointPost)));
	Check(YawError <= FacingToleranceDegrees, FString::Printf(TEXT("defender_faces_post_%d"), PostIndex),
	      FString::Printf(TEXT("%.1f deg off"), YawError));
}

void UEnemyPlacementTestSubsystem::CheckDigIn()
{
	for (const FEnemyStrongpointDefender& Defender : M_Strongpoint->M_Defenders)
	{
		const ATrackedTankMaster* const Tank = Cast<ATrackedTankMaster>(Defender.Unit.Get());
		if (Defender.PostIndex != EnemyPlacementTestPrivate::VehiclePostIndex || Tank == nullptr)
		{
			continue;
		}
		const UDigInComponent* const DigIn = Tank->GetDigInComponent();
		Check(IsValid(DigIn) && DigIn->GetIsDiggingInOrDugIn(), TEXT("vehicle_post_digs_in"),
		      IsValid(DigIn) ? TEXT("") : TEXT("no dig-in component"));
		return;
	}
	Check(false, TEXT("vehicle_post_digs_in"), TEXT("no tracked tank on the vehicle post"));
}

void UEnemyPlacementTestSubsystem::CheckTrenchBase()
{
	using namespace EnemyPlacementTestPrivate;
	const UEnemyBaseTrenchComponent* const BaseTrenches = GetIsValidEnemyController()
		                                                      ? M_EnemyController->GetEnemyBaseTrenchComponent()
		                                                      : nullptr;
	if (not IsValid(BaseTrenches))
	{
		Check(false, TEXT("trench_base_added_once"), TEXT("no base trench component"));
		return;
	}
	constexpr float LowestPossibleDot = -1.f;
	int32 MatchingBases = 0;
	float BestDot = LowestPossibleDot;
	for (const FEnemyTrenchBase& Base : BaseTrenches->GetBases())
	{
		if (not Base.bIsAddedByDesigner
			|| FVector::Dist2D(Base.Centre, M_Strongpoint->GetActorLocation()) > TrenchCentreTolerance)
		{
			continue;
		}
		MatchingBases++;
		BestDot = FMath::Max(BestDot, static_cast<float>(FVector2D::DotProduct(Base.ThreatDirection,
		                                                                        ExpectedThreatDirection)));
	}
	Check(MatchingBases == 1 && BestDot >= ThreatDirectionMinDot && BaseTrenches->GetIsDigging(),
	      TEXT("trench_base_added_once"),
	      FString::Printf(TEXT("bases=%d facing_dot=%.3f digging=%d"), MatchingBases, BestDot,
	                      BaseTrenches->GetIsDigging()));
}

void UEnemyPlacementTestSubsystem::KillUnit(AActor* Unit) const
{
	if (not RTSFunctionLibrary::RTSIsValid(Unit))
	{
		return;
	}
	if (ASquadController* const Squad = Cast<ASquadController>(Unit))
	{
		KillSquadSoldiers(*Squad);
		return;
	}
	const FDamageEvent DamageEvent;
	Unit->TakeDamage(EnemyPlacementTestPrivate::KillDamage, DamageEvent, nullptr, nullptr);
}

void UEnemyPlacementTestSubsystem::KillSquadSoldiers(ASquadController& Squad) const
{
	const FDamageEvent DamageEvent;
	// A copy: a dying soldier may leave the squad's own list.
	const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
	for (ASquadUnit* const Soldier : Soldiers)
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		Soldier->TakeDamage(EnemyPlacementTestPrivate::KillDamage, DamageEvent, nullptr, nullptr);
	}
}

void UEnemyPlacementTestSubsystem::KillDefenders(const bool bOnlyDugIn)
{
	if (not GetIsValidStrongpoint())
	{
		return;
	}
	// A copy, so callbacks run by a death cannot change the list under this loop.
	const TArray<FEnemyStrongpointDefender> Defenders = M_Strongpoint->M_Defenders;
	for (const FEnemyStrongpointDefender& Defender : Defenders)
	{
		if (not bOnlyDugIn || Defender.bDigsIn)
		{
			KillUnit(Defender.Unit.Get());
		}
	}
}

void UEnemyPlacementTestSubsystem::CheckReleaseAndReinforcements()
{
	CheckConvoyIconMovedOffKilledTruck();
	KillRemainingConvoyTrucks();
	if (not GetIsValidStrongpoint())
	{
		return;
	}
	const bool bHasReinforcementSpawner = GetIsValidReinforcementSpawner();
	Check(M_ReinforcementsBroadcasts == 1 && bHasReinforcementSpawner
	      && (M_ReinforcementSpawner->GetIsSpawnerRunning() || M_ReinforcementSpawner->GetSpawnedWaveCount() > 0),
	      TEXT("reinforcements_called_on_losses"),
	      FString::Printf(TEXT("broadcasts=%d spawner_running=%d"), M_ReinforcementsBroadcasts,
	                      bHasReinforcementSpawner && M_ReinforcementSpawner->GetIsSpawnerRunning()));
	Check(M_ReleasedUnitCount == 1 && M_ReleasedUnitsRegistered == 1 && bM_ReleasedSquad,
	      TEXT("survivors_released_to_direct_control"),
	      FString::Printf(TEXT("released=%d registered_at_release=%d squad=%d"), M_ReleasedUnitCount,
	                      M_ReleasedUnitsRegistered, bM_ReleasedSquad));
	KillDefenders(false);
}

void UEnemyPlacementTestSubsystem::CheckCleared()
{
	if (not GetIsValidStrongpoint())
	{
		return;
	}
	Check(M_ClearedBroadcasts == 1 && M_Strongpoint->GetIsCleared() && M_Strongpoint->M_MinimapIconId.IsNone(),
	      TEXT("strongpoint_cleared_once"),
	      FString::Printf(TEXT("broadcasts=%d alive=%d icon=%s"), M_ClearedBroadcasts,
	                      M_Strongpoint->GetAliveDefenderCount(), *M_Strongpoint->M_MinimapIconId.ToString()));
}

// ------------------------------------------------------------------
// Convoy routes
// ------------------------------------------------------------------

void UEnemyPlacementTestSubsystem::SpawnConvoyRoutes()
{
	using namespace EnemyPlacementTestPrivate;
	FVector RouteStart = M_Center + ConvoyRouteOffset;
	const bool bHasDrivableRoute = FindDrivableRouteStart(RouteStart);
	Check(bHasDrivableRoute, TEXT("test_map_has_drivable_route"), RouteStart.ToCompactString());
	M_ConvoyRoute = SpawnConfiguredRoute(RouteStart, TEXT("Test_Convoy"));
	M_DeadBuildingRoute = SpawnConfiguredRoute(M_Center + DeadRouteOffset, TEXT("Test_DeadBuildingConvoy"));
	if (not GetIsValidConvoyRoute() || not GetIsValidDeadBuildingRoute())
	{
		Check(false, TEXT("spawn_convoy_routes"), TEXT("could not spawn"));
		return;
	}
	AActor* const DeadBuilding = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(M_Center));
	M_DeadBuildingRoute->Ownership.bHasOwningBuilding = true;
	M_DeadBuildingRoute->Ownership.OwningBuilding = DeadBuilding;
	if (IsValid(DeadBuilding))
	{
		DeadBuilding->Destroy();
	}
	M_ConvoyRoute->OnConvoyStarted.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnConvoyStarted);
	M_ConvoyRoute->OnConvoyFinished.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnConvoyFinished);
	M_ConvoyRoute->OnRouteFinished.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnRouteFinished);
	M_DeadBuildingRoute->OnRouteFinished.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnDeadRouteFinished);
	M_ConvoyRoute->StartRoute();
	M_DeadBuildingRoute->StartRoute();
	SpawnFallbackRoute(RouteStart);
	Check(AEnemyConvoyRoute::FindEnemyConvoyRoute(this, TEXT("Test_Convoy")) == M_ConvoyRoute,
	      TEXT("find_convoy_route_by_id"), TEXT("Test_Convoy"));
}

AEnemyConvoyRoute* UEnemyPlacementTestSubsystem::SpawnConfiguredRoute(const FVector& Location, const FName RouteId)
{
	using namespace EnemyPlacementTestPrivate;
	AEnemyConvoyRoute* const Route = GetWorld()->SpawnActorDeferred<AEnemyConvoyRoute>(
		AEnemyConvoyRoute::StaticClass(), FTransform(Location));
	if (not IsValid(Route))
	{
		return nullptr;
	}
	Route->RouteId = RouteId;
	Route->Definition = M_ConvoyDefinition;
	Route->RoutePoints = {FVector::ZeroVector, ConvoyExitPoint};
	Route->Timing.bStartOnBeginPlay = false;
	Route->Timing.FirstConvoyDelay = 0.f;
	Route->Timing.Repeat = EEnemyWaveSpawnerRepeat::FixedCount;
	Route->Timing.ConvoyCount = ConvoyCount;
	Route->Timing.bWaitForPreviousConvoy = true;
	Route->Timing.ConvoyInterval = ConvoyIntervalSeconds;
	Route->Escort.GuardTierNewToRTS = TierEasy;
	Route->Escort.GuardTierNormal = TierEasy;
	Route->Escort.GuardTierHard = TierHard;
	Route->Escort.GuardTierBrutal = TierHard;
	Route->Escort.GuardTierStepPerConvoy = TierStepPerConvoy;
	Route->FinishSpawning(FTransform(Location));
	return Route;
}

void UEnemyPlacementTestSubsystem::SpawnFallbackRoute(const FVector& DrivableStart)
{
	using namespace EnemyPlacementTestPrivate;
	// Starts at the far end of the drivable test stretch and drives it backwards, clear of Test_Convoy's forming column.
	M_FallbackRoute = SpawnConfiguredRoute(DrivableStart + ConvoyExitPoint, TEXT("Test_FallbackConvoy"));
	if (not GetIsValidFallbackRoute())
	{
		Check(false, TEXT("spawn_fallback_route"), TEXT("could not spawn"));
		return;
	}
	M_FallbackRoute->RoutePoints = {FVector::ZeroVector, UnreachableExitPoint};
	M_FallbackRoute->FallbackRoutePoints = {FVector::ZeroVector, -ConvoyExitPoint};
	M_FallbackRoute->Timing.Repeat = EEnemyWaveSpawnerRepeat::Once;
	M_FallbackRoute->OnConvoyStarted.AddDynamic(this, &UEnemyPlacementTestSubsystem::OnFallbackConvoyStarted);
	M_FallbackRoute->StartRoute();
}

void UEnemyPlacementTestSubsystem::OnFallbackConvoyStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy)
{
	M_FallbackConvoysStarted++;
	bM_FallbackConvoyUsedFallback = IsValid(Route) && Route->GetIsUsingFallbackRoute();
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST fallback convoy started, on fallback %d"),
	       bM_FallbackConvoyUsedFallback);
	// Ended next tick, not inside the route's start broadcast; it only has to prove that it launched.
	TWeakObjectPtr<AConvoy> WeakConvoy = Convoy;
	GetWorld()->GetTimerManager().SetTimerForNextTick([WeakConvoy]()
	{
		if (not WeakConvoy.IsValid())
		{
			return;
		}
		WeakConvoy->EndConvoy(true);
	});
}

void UEnemyPlacementTestSubsystem::CheckFallbackRoute()
{
	Check(M_FallbackConvoysStarted == 1 && bM_FallbackConvoyUsedFallback, TEXT("unreachable_route_drives_fallback"),
	      FString::Printf(TEXT("started=%d on_fallback=%d"), M_FallbackConvoysStarted, bM_FallbackConvoyUsedFallback));
}

bool UEnemyPlacementTestSubsystem::FindDrivableRouteStart(FVector& InOutStart) const
{
	using namespace EnemyPlacementTestPrivate;
	// The map's navmesh decides which stretches a heavy vehicle can drive end to end; try a few around the centre.
	const FVector FarRightRouteOffset(-4000.f, 6000.f, 0.f);
	const FVector FarLeftRouteOffset(-4000.f, -6000.f, 0.f);
	const FVector FarBackRouteOffset(-8000.f, 0.f, 0.f);
	// A start and an end point.
	constexpr int32 MinRoutePoints = 2;
	const FVector Candidates[] = {ConvoyRouteOffset, FarRightRouteOffset, FarLeftRouteOffset, FarBackRouteOffset};
	for (const FVector& Offset : Candidates)
	{
		const FVector Start = M_Center + Offset;
		bool bReachedEnd = false;
		const FConvoyRoute Route = UConvoyRouteLibrary::BuildNavigableRoute(
			GetWorld(), {Start, Start + ConvoyExitPoint}, RouteProbeSpacing, NAME_None, bReachedEnd);
		if (bReachedEnd && Route.Points.Num() >= MinRoutePoints)
		{
			InOutStart = Start;
			return true;
		}
	}
	return false;
}

int32 UEnemyPlacementTestSubsystem::GetExpectedGuardTier(const int32 ConvoyIndex) const
{
	using namespace EnemyPlacementTestPrivate;
	// Below the definition's last tier on every difficulty, so the second convoy proves the step per convoy.
	const int32 BaseTier = EnemyPlacement::GetIsDifficultyIncluded(M_Difficulty, ERTSGameDifficulty::Hard)
		                       ? TierHard
		                       : TierEasy;
	const int32 LastTier = FMath::Max(M_ConvoyDefinition->GuardTiers.Num() - 1, 0);
	return FMath::Clamp(BaseTier + TierStepPerConvoy * ConvoyIndex, 0, LastTier);
}

void UEnemyPlacementTestSubsystem::OnConvoyStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy)
{
	constexpr int32 SecondConvoyNumber = 2;
	M_StartedConvoys.Add(Convoy);
	M_StartedGuardTiers.Add(IsValid(Convoy) ? Convoy->GetStartParams().GuardTierIndex : INDEX_NONE);
	const bool bCanCountTrucks = IsValid(Convoy) && GetIsValidConvoyDefinition();
	M_StartedTruckCounts.Add(bCanCountTrucks
		                         ? M_ConvoyDefinition->GetTruckColumn(M_StartedGuardTiers.Last()).Num()
		                         : 0);
	if (M_StartedConvoys.Num() == SecondConvoyNumber)
	{
		M_SecondConvoyStartSeconds = GetTestSeconds();
	}
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST convoy %d started, tier %d"),
	       M_StartedConvoys.Num(), M_StartedGuardTiers.Last());
}

void UEnemyPlacementTestSubsystem::OnConvoyFinished(AEnemyConvoyRoute* Route, AConvoy* Convoy, EConvoyOutcome Outcome)
{
	if (M_ConvoyOutcomes.IsEmpty() && IsValid(Convoy))
	{
		const bool bEscortAlive = Convoy->M_Members.ContainsByPredicate([](const FConvoyMember& Member)
		{
			return Member.Role != EConvoyUnitRole::Truck && Member.GetIsAlive();
		});
		Check(bEscortAlive && Outcome == EConvoyOutcome::TrucksDestroyed && not Convoy->GetIsColumnActive()
		      && Convoy->GetAliveTruckCount() == 0, TEXT("convoy_finished_with_living_escort"),
		      FString::Printf(TEXT("escort=%d outcome=%s"), bEscortAlive, *ConvoyNames::GetOutcomeName(Outcome)));
	}
	M_ConvoyOutcomes.Add(Outcome);
	Check(IsValid(Convoy) && EnemyPlacementTestPrivate::FindConvoyHighlight(*Convoy) == nullptr,
	      FString::Printf(TEXT("convoy_route_highlight_removed_%d"), M_ConvoyOutcomes.Num()),
	      ConvoyNames::GetOutcomeName(Outcome));
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST convoy finished: %s"),
	       *ConvoyNames::GetOutcomeName(Outcome));
}

void UEnemyPlacementTestSubsystem::OnRouteFinished(AEnemyConvoyRoute* Route)
{
	M_RouteFinishedBroadcasts++;
}

void UEnemyPlacementTestSubsystem::OnDeadRouteFinished(AEnemyConvoyRoute* Route)
{
	M_DeadRouteFinishedBroadcasts++;
}

void UEnemyPlacementTestSubsystem::KillFirstConvoyTruck()
{
	const bool bHasConvoy = M_StartedConvoys.Num() == 1 && M_StartedConvoys[0].IsValid();
	const bool bHasBuiltRoute = GetIsValidConvoyRoute() && M_ConvoyRoute->bM_HasBuiltRoute;
	Check(bHasConvoy && bHasBuiltRoute, TEXT("first_convoy_started"),
	      FString::Printf(TEXT("started=%d route_built=%d"), M_StartedConvoys.Num(), bHasBuiltRoute));
	if (not bHasConvoy)
	{
		return;
	}
	CheckConvoyMinimapIconAndRouteHighlight(*M_StartedConvoys[0]);
	// Kill the truck that carries the icon, so the next check sees the icon move to the next truck.
	AActor* const IconTruck = M_StartedConvoys[0]->M_IconActor.Get();
	if (IsValid(IconTruck))
	{
		M_KilledIconTruck = IconTruck;
		KillUnit(IconTruck);
		M_KilledTrucksInFirstConvoy++;
		return;
	}
	TArray<FConvoyMemberSnapshot> Snapshots;
	M_StartedConvoys[0]->GetMemberSnapshots(Snapshots);
	for (const FConvoyMemberSnapshot& Snapshot : Snapshots)
	{
		if (Snapshot.Role == EConvoyUnitRole::Truck && Snapshot.Actor.IsValid())
		{
			KillUnit(Snapshot.Actor.Get());
			M_KilledTrucksInFirstConvoy++;
			return;
		}
	}
	Check(false, TEXT("convoy_truck_to_kill"), TEXT("no living truck"));
}

void UEnemyPlacementTestSubsystem::CheckConvoyMinimapIconAndRouteHighlight(const AConvoy& Convoy)
{
	using namespace EnemyPlacementTestPrivate;
	const EMinimapIconType ExpectedIcon = GetIsValidConvoyDefinition()
		                                      ? M_ConvoyDefinition->MinimapIcon
		                                      : EMinimapIconType::None;
	const AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	const bool bIsDrawn = IsValid(FowManager) && FowManager->GetCustomMiniMapIconDrawData().ContainsByPredicate(
		[ExpectedIcon](const FRTSMinimapCustomIconDrawData& Icon)
		{
			return Icon.M_IconType == ExpectedIcon;
		});
	Check(ExpectedIcon == EMinimapIconType::Convoy && not Convoy.M_ConvoyIconId.IsNone()
	      && Convoy.M_IconActor.IsValid() && bIsDrawn, TEXT("convoy_minimap_icon_on_lead_truck"),
	      FString::Printf(TEXT("icon_type=%s id=%s icon_truck=%d drawn=%d"), *UEnum::GetValueAsString(ExpectedIcon),
	                      *Convoy.M_ConvoyIconId.ToString(), Convoy.M_IconActor.IsValid(), bIsDrawn));
	const FRTSMiniMapRouteHighlight* const Highlight = FindConvoyHighlight(Convoy);
	const bool bStarted = Highlight != nullptr && Highlight->GetHasStarted();
	constexpr double LatePaintSeconds = 120.0;
	Check(bStarted && Highlight->M_DrawSeconds == RTSMiniMapRouteHighlightConstants::DefaultDrawSeconds
	      && Highlight->M_HoldSeconds == RTSMiniMapRouteHighlightConstants::DefaultHoldSeconds
	      && not Highlight->GetHasExpired(Highlight->M_StartRealTimeSeconds + LatePaintSeconds),
	      TEXT("convoy_route_highlight_persistent_started_on_paint"),
	      FString::Printf(TEXT("id=%d started=%d"), Convoy.GetConvoyId(), bStarted));
}

void UEnemyPlacementTestSubsystem::CheckConvoyIconMovedOffKilledTruck()
{
	if (M_StartedConvoys.IsEmpty() || not M_StartedConvoys[0].IsValid())
	{
		Check(true, TEXT("convoy_icon_moves_to_next_truck"), TEXT("skipped: first convoy already ended"));
		return;
	}
	const AConvoy& Convoy = *M_StartedConvoys[0];
	TArray<FConvoyMemberSnapshot> Snapshots;
	Convoy.GetMemberSnapshots(Snapshots);
	const bool bHasLivingTruck = Snapshots.ContainsByPredicate([](const FConvoyMemberSnapshot& Snapshot)
	{
		return Snapshot.Role == EConvoyUnitRole::Truck && Snapshot.Actor.IsValid();
	});
	if (not bHasLivingTruck)
	{
		Check(true, TEXT("convoy_icon_moves_to_next_truck"), TEXT("skipped: no truck left"));
		return;
	}
	const AActor* const IconTruck = Convoy.M_IconActor.Get();
	const FRTSMiniMapRouteHighlight* const Highlight = EnemyPlacementTestPrivate::FindConvoyHighlight(Convoy);
	const FConvoyMember* const Front = Convoy.M_Members.FindByPredicate([IconTruck](const FConvoyMember& Member)
	{
		return Member.GetIsColumnTruck() && Member.Actor.Get() == IconTruck;
	});
	Check(Highlight != nullptr && Front != nullptr
	      && FMath::IsNearlyEqual(Highlight->M_FrontDistance, static_cast<double>(Front->RouteDistance)),
	      TEXT("convoy_route_highlight_follows_next_truck"),
	      FString::Printf(TEXT("line=%.2f truck=%.2f"), Highlight ? Highlight->M_FrontDistance : -1.0,
	                      Front ? Front->RouteDistance : -1.f));
	Check(not Convoy.M_ConvoyIconId.IsNone() && IsValid(IconTruck) && IconTruck != M_KilledIconTruck.Get(),
	      TEXT("convoy_icon_moves_to_next_truck"),
	      FString::Printf(TEXT("id=%s icon_truck=%s killed_truck_gone=%d"), *Convoy.M_ConvoyIconId.ToString(),
	                      IsValid(IconTruck) ? *IconTruck->GetName() : TEXT("none"), not M_KilledIconTruck.IsValid()));
}

void UEnemyPlacementTestSubsystem::KillRemainingConvoyTrucks()
{
	if (M_StartedConvoys.Num() != 1 or not M_StartedConvoys[0].IsValid())
	{
		return;
	}
	// Take a snapshot before damage triggers death and route callbacks.
	TArray<TWeakObjectPtr<AActor>> Trucks;
	for (const FConvoyMember& Member : M_StartedConvoys[0]->M_Members)
	{
		if (Member.Role == EConvoyUnitRole::Truck and Member.GetIsAlive())
		{
			Trucks.Add(Member.Actor);
		}
	}
	Check(not Trucks.IsEmpty() and M_ConvoyOutcomes.IsEmpty(), TEXT("convoy_waits_for_remaining_trucks"),
	      FString::Printf(TEXT("remaining=%d"), Trucks.Num()));
	for (const TWeakObjectPtr<AActor>& Truck : Trucks)
	{
		KillUnit(Truck.Get());
		++M_KilledTrucksInFirstConvoy;
	}
}

void UEnemyPlacementTestSubsystem::CheckFirstConvoyFinished()
{
	Check(M_ConvoyOutcomes.Num() == 1 && M_ConvoyOutcomes[0] == EConvoyOutcome::TrucksDestroyed,
	      TEXT("convoy_finishes_on_last_truck"), FString::Printf(TEXT("finished=%d"), M_ConvoyOutcomes.Num()));
	// Let the rest of the route checks run even if a regression left the first wave waiting on escorts.
	if (M_ConvoyOutcomes.IsEmpty() and M_StartedConvoys.Num() == 1)
	{
		EndNewestConvoy();
	}
}

void UEnemyPlacementTestSubsystem::EndNewestConvoy()
{
	if (M_ConvoyOutcomes.Num() == M_StartedConvoys.Num() && not M_StartedConvoys.IsEmpty())
	{
		// The newest convoy already reached its exit; nothing to end.
		return;
	}
	if (M_StartedConvoys.IsEmpty() || not M_StartedConvoys.Last().IsValid())
	{
		Check(false, FString::Printf(TEXT("convoy_%d_to_end"), M_StartedConvoys.Num()), TEXT("no convoy"));
		return;
	}
	M_StartedConvoys.Last()->EndConvoy(true);
}

void UEnemyPlacementTestSubsystem::CheckRoutes()
{
	using namespace EnemyPlacementTestPrivate;
	if (not GetIsValidConvoyRoute())
	{
		Check(false, TEXT("convoy_route_alive"), TEXT("gone"));
		return;
	}
	if (not GetIsValidConvoyDefinition())
	{
		Check(false, TEXT("convoy_definition_alive"), TEXT("gone"));
		return;
	}
	Check(M_ConvoyRoute->GetStartedConvoyCount() == ConvoyCount && M_StartedGuardTiers.Num() == ConvoyCount,
	      TEXT("convoy_fixed_count_2_waits_for_previous"),
	      FString::Printf(TEXT("started=%d"), M_ConvoyRoute->GetStartedConvoyCount()));
	for (int32 ConvoyIndex = 0; ConvoyIndex < M_StartedGuardTiers.Num(); ++ConvoyIndex)
	{
		Check(M_StartedGuardTiers[ConvoyIndex] == GetExpectedGuardTier(ConvoyIndex),
		      FString::Printf(TEXT("convoy_%d_guard_tier"), ConvoyIndex + 1),
		      FString::Printf(TEXT("%d (expected %d of %d tiers)"), M_StartedGuardTiers[ConvoyIndex],
		                      GetExpectedGuardTier(ConvoyIndex), M_ConvoyDefinition->GuardTiers.Num()));
	}
	int32 ExpectedEscapedTrucks = 0;
	bool bOutcomesValid = M_ConvoyOutcomes.Num() == ConvoyCount && M_StartedTruckCounts.Num() == ConvoyCount;
	for (int32 ConvoyIndex = 0; bOutcomesValid && ConvoyIndex < ConvoyCount; ++ConvoyIndex)
	{
		const EConvoyOutcome Outcome = M_ConvoyOutcomes[ConvoyIndex];
		bOutcomesValid = ConvoyIndex == 0 ? Outcome == EConvoyOutcome::TrucksDestroyed
		                                  : Outcome == EConvoyOutcome::Aborted || Outcome == EConvoyOutcome::Escaped;
		const int32 KilledTrucks = ConvoyIndex == 0 ? M_KilledTrucksInFirstConvoy : 0;
		ExpectedEscapedTrucks += Outcome == EConvoyOutcome::Escaped ? M_StartedTruckCounts[ConvoyIndex] - KilledTrucks : 0;
	}
	Check(bOutcomesValid && M_RouteFinishedBroadcasts == 1 && not M_ConvoyRoute->GetIsRouteRunning(),
	      TEXT("convoy_route_finishes_once"),
	      FString::Printf(TEXT("outcomes=%d route_finished=%d running=%d"), M_ConvoyOutcomes.Num(),
	                      M_RouteFinishedBroadcasts, M_ConvoyRoute->GetIsRouteRunning()));
	Check(M_ConvoyRoute->GetDestroyedTruckCount() == M_KilledTrucksInFirstConvoy
	      && not M_StartedTruckCounts.IsEmpty() && M_KilledTrucksInFirstConvoy == M_StartedTruckCounts[0]
	      && M_ConvoyRoute->GetEscapedTruckCount() == ExpectedEscapedTrucks, TEXT("convoy_truck_tally"),
	      FString::Printf(TEXT("destroyed=%d escaped=%d (expected %d; first convoy %s)"),
	                      M_ConvoyRoute->GetDestroyedTruckCount(), M_ConvoyRoute->GetEscapedTruckCount(),
	                      ExpectedEscapedTrucks,
	                      M_ConvoyOutcomes.IsEmpty() ? TEXT("?") : *ConvoyNames::GetOutcomeName(M_ConvoyOutcomes[0])));
	const bool bHasDeadBuildingRoute = GetIsValidDeadBuildingRoute();
	Check(bHasDeadBuildingRoute && M_DeadBuildingRoute->GetStartedConvoyCount() == 0
	      && M_DeadRouteFinishedBroadcasts == 1, TEXT("dead_owning_building_starts_no_convoy"),
	      bHasDeadBuildingRoute
		      ? FString::Printf(TEXT("started=%d finished=%d"), M_DeadBuildingRoute->GetStartedConvoyCount(),
		                        M_DeadRouteFinishedBroadcasts)
		      : TEXT("route gone"));
	CheckFallbackRoute();
}

void UEnemyPlacementTestSubsystem::CheckNothingVisibleInGame(const AActor* PlacedActor, const FString& Name)
{
	if (not IsValid(PlacedActor))
	{
		Check(false, TEXT("hidden_in_game_") + Name, TEXT("actor gone"));
		return;
	}
	TArray<UPrimitiveComponent*> Primitives;
	PlacedActor->GetComponents<UPrimitiveComponent>(Primitives);
	int32 VisibleInGame = 0;
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		VisibleInGame += IsValid(Primitive) && Primitive->IsVisible() && not Primitive->bHiddenInGame ? 1 : 0;
	}
	Check(PlacedActor->IsHidden() && VisibleInGame == 0, TEXT("hidden_in_game_") + Name,
	      FString::Printf(TEXT("actor_hidden=%d visible_primitives=%d of %d"), PlacedActor->IsHidden(), VisibleInGame,
	                      Primitives.Num()));
}

bool UEnemyPlacementTestSubsystem::FindNavigableCenter(FVector& OutCenter) const
{
	using namespace EnemyPlacementTestPrivate;
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	const FVector CameraLocation = IsValid(Controller) && IsValid(Controller->PlayerCameraManager)
		                               ? Controller->PlayerCameraManager->GetCameraLocation()
		                               : FVector::ZeroVector;
	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldStatic);
	FHitResult Hit;
	const FVector Top(CameraLocation.X, CameraLocation.Y, GroundTraceHalfHeight);
	const FVector Bottom(CameraLocation.X, CameraLocation.Y, -GroundTraceHalfHeight);
	const FVector Ground = GetWorld()->LineTraceSingleByObjectType(Hit, Top, Bottom, ObjectQuery)
		                       ? Hit.ImpactPoint
		                       : CameraLocation;
	UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Projected;
	if (not IsValid(NavigationSystem) || not NavigationSystem->ProjectPointToNavigation(Ground, Projected, NavExtent))
	{
		return false;
	}
	OutCenter = Projected.Location;
	return true;
}

#else

bool UEnemyPlacementTestSubsystem::GetIsStepDue(const double) const { return false; }
void UEnemyPlacementTestSubsystem::TickSteps() {}
bool UEnemyPlacementTestSubsystem::GetIsCurrentStepDue() const { return false; }
void UEnemyPlacementTestSubsystem::RunCurrentStep() {}
void UEnemyPlacementTestSubsystem::AdvanceStep(const EStep) {}
bool UEnemyPlacementTestSubsystem::GetHasLivingTruckOrFinishedFirstConvoy() const { return false; }
bool UEnemyPlacementTestSubsystem::GetHasFirstConvoyIcon() const { return false; }
void UEnemyPlacementTestSubsystem::StartTest() {}
void UEnemyPlacementTestSubsystem::SpawnReinforcementSpawner() {}
void UEnemyPlacementTestSubsystem::SpawnStrongpoint() {}
void UEnemyPlacementTestSubsystem::ConfigureStrongpoint(AEnemyStrongpoint&) const {}
void UEnemyPlacementTestSubsystem::OnGarrisonSpawned(AEnemyStrongpoint*, const TArray<AActor*>&) {}
void UEnemyPlacementTestSubsystem::OnGarrisonReleased(AEnemyStrongpoint*, const TArray<AActor*>&) {}
void UEnemyPlacementTestSubsystem::OnReinforcementsCalled(AEnemyStrongpoint*) {}
void UEnemyPlacementTestSubsystem::OnStrongpointCleared(AEnemyStrongpoint*) {}
void UEnemyPlacementTestSubsystem::CheckGarrison() {}
void UEnemyPlacementTestSubsystem::CheckDefenderOnPost(const AActor*, const int32) {}
void UEnemyPlacementTestSubsystem::CheckDigIn() {}
void UEnemyPlacementTestSubsystem::CheckTrenchBase() {}
void UEnemyPlacementTestSubsystem::KillUnit(AActor*) const {}
void UEnemyPlacementTestSubsystem::KillSquadSoldiers(ASquadController&) const {}
void UEnemyPlacementTestSubsystem::KillDefenders(const bool) {}
void UEnemyPlacementTestSubsystem::CheckReleaseAndReinforcements() {}
void UEnemyPlacementTestSubsystem::CheckCleared() {}
void UEnemyPlacementTestSubsystem::SpawnConvoyRoutes() {}
AEnemyConvoyRoute* UEnemyPlacementTestSubsystem::SpawnConfiguredRoute(const FVector&, const FName) { return nullptr; }
bool UEnemyPlacementTestSubsystem::FindDrivableRouteStart(FVector&) const { return false; }
void UEnemyPlacementTestSubsystem::SpawnFallbackRoute(const FVector&) {}
void UEnemyPlacementTestSubsystem::OnFallbackConvoyStarted(AEnemyConvoyRoute*, AConvoy*) {}
void UEnemyPlacementTestSubsystem::CheckFallbackRoute() {}
int32 UEnemyPlacementTestSubsystem::GetExpectedGuardTier(const int32) const { return 0; }
void UEnemyPlacementTestSubsystem::OnConvoyStarted(AEnemyConvoyRoute*, AConvoy*) {}
void UEnemyPlacementTestSubsystem::OnConvoyFinished(AEnemyConvoyRoute*, AConvoy*, EConvoyOutcome) {}
void UEnemyPlacementTestSubsystem::OnRouteFinished(AEnemyConvoyRoute*) {}
void UEnemyPlacementTestSubsystem::OnDeadRouteFinished(AEnemyConvoyRoute*) {}
void UEnemyPlacementTestSubsystem::KillFirstConvoyTruck() {}
void UEnemyPlacementTestSubsystem::KillRemainingConvoyTrucks() {}
void UEnemyPlacementTestSubsystem::CheckFirstConvoyFinished() {}
void UEnemyPlacementTestSubsystem::CheckConvoyMinimapIconAndRouteHighlight(const AConvoy&) {}
void UEnemyPlacementTestSubsystem::CheckConvoyIconMovedOffKilledTruck() {}
void UEnemyPlacementTestSubsystem::EndNewestConvoy() {}
void UEnemyPlacementTestSubsystem::CheckRoutes() {}
void UEnemyPlacementTestSubsystem::CheckNothingVisibleInGame(const AActor*, const FString&) {}
bool UEnemyPlacementTestSubsystem::FindNavigableCenter(FVector&) const { return false; }

#endif

void UEnemyPlacementTestSubsystem::Evaluate()
{
	if (M_Step == EStep::Finished)
	{
		return;
	}
	M_Lines.Add(FString::Printf(TEXT("SUMMARY %s failed=%d"), M_Failed == 0 ? TEXT("PASS") : TEXT("FAIL"), M_Failed));
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST %s"), *M_Lines.Last());
	const FString ResultsPath = FPaths::ProjectSavedDir() / TEXT("EnemyPlacementTest") / TEXT("results.txt");
	FFileHelper::SaveStringToFile(FString::Join(M_Lines, TEXT("\n")), *ResultsPath);
	M_Step = EStep::Finished;
	if (APlayerController* const Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UEnemyPlacementTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	M_Lines.Add(FString::Printf(TEXT("%s %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail));
	UE_LOG(LogRTSEnemyPlacementTest, Display, TEXT("RTS_PLACEMENT_TEST %s"), *M_Lines.Last());
	M_Failed += bCondition ? 0 : 1;
}

// ------------------------------------------------------------------
// Validators
// ------------------------------------------------------------------

bool UEnemyPlacementTestSubsystem::GetIsValidEnemyController() const
{
	if (M_EnemyController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_EnemyController", "GetIsValidEnemyController", this);
	return false;
}

bool UEnemyPlacementTestSubsystem::GetIsValidStrongpoint() const
{
	if (IsValid(M_Strongpoint))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Strongpoint", "GetIsValidStrongpoint", this);
	return false;
}

bool UEnemyPlacementTestSubsystem::GetIsValidReinforcementSpawner() const
{
	if (IsValid(M_ReinforcementSpawner))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ReinforcementSpawner", "GetIsValidReinforcementSpawner", this);
	return false;
}

bool UEnemyPlacementTestSubsystem::GetIsValidConvoyRoute() const
{
	if (IsValid(M_ConvoyRoute))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ConvoyRoute", "GetIsValidConvoyRoute", this);
	return false;
}

bool UEnemyPlacementTestSubsystem::GetIsValidDeadBuildingRoute() const
{
	if (IsValid(M_DeadBuildingRoute))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_DeadBuildingRoute", "GetIsValidDeadBuildingRoute", this);
	return false;
}

bool UEnemyPlacementTestSubsystem::GetIsValidFallbackRoute() const
{
	if (IsValid(M_FallbackRoute))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_FallbackRoute", "GetIsValidFallbackRoute", this);
	return false;
}

bool UEnemyPlacementTestSubsystem::GetIsValidConvoyDefinition() const
{
	if (IsValid(M_ConvoyDefinition))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ConvoyDefinition", "GetIsValidConvoyDefinition", this);
	return false;
}
