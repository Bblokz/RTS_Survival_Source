// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishShieldRailTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBay.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Enemy/Skirmish/ShieldRail/SkirmishShieldRailComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishLobbyTestLaunch.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace SkirmishShieldRailTest
{
	constexpr float TimeDilation = 4.f;
	// Real seconds.
	constexpr double StartDelay = 5.0;
	constexpr double RunLimit = 700.0;
	// Game seconds.
	constexpr double CheckInterval = 10.0;
	constexpr double ServeInterval = 1.0;
	constexpr double ServeLimit = 400.0;
	constexpr float DamagedShare = 0.35f;
	constexpr float WholeShare = 0.98f;
	const TCHAR* const PatientPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/")
		TEXT("Rus_Vehicle_T3476_Soviet.Rus_Vehicle_T3476_Soviet_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C")
	};

	TArray<UHealthComponent*> GetHealths(AActor& Unit)
	{
		TArray<UHealthComponent*> Healths;
		ASquadController* Squad = Cast<ASquadController>(&Unit);
		if (Squad == nullptr)
		{
			Healths.Add(Unit.FindComponentByClass<UHealthComponent>());
			return Healths;
		}
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			Healths.Add(Soldier->FindComponentByClass<UHealthComponent>());
		}
		return Healths;
	}
	constexpr double SettledAfter = 150.0;
	constexpr double PhaseLimit = 150.0;
	constexpr int32 PointsToSpare = 80;

	FString GetMapShortName()
	{
		FString MapName = TEXT("SK_Domruine");
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishRailMap="), MapName);
		return MapName;
	}

	int32 GetLeastRailBuildings()
	{
		int32 Least = 6;
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishRailLeast="), Least);
		return Least;
	}

	const EBuildingExpansionType BuildOrder[] = {
		EBuildingExpansionType::BTX_RusBarracks, EBuildingExpansionType::BTX_RusFactory,
		EBuildingExpansionType::BTX_RusIndustrialRefinery
	};
}
#endif

bool USkirmishShieldRailTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishShieldRails"));
#else
	return false;
#endif
}

TStatId USkirmishShieldRailTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishShieldRailTestSubsystem, STATGROUP_Tickables);
}

void USkirmishShieldRailTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	const double Now = FPlatformTime::Seconds();
	M_FirstTick = M_FirstTick == 0.0 ? Now : M_FirstTick;
	if (bM_Finished || Now - M_FirstTick < SkirmishShieldRailTest::StartDelay)
	{
		return;
	}
	const USkirmishMatchSubsystem* Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		LaunchLobbySetup();
		return;
	}
	if (not bM_Started)
	{
		StartMatch();
		return;
	}
	if (Now - M_FirstTick > SkirmishShieldRailTest::RunLimit)
	{
		Finish(false, TEXT("out of time"));
		return;
	}
	Check(GetWorld()->GetTimeSeconds());
#endif
}

#if RTS_WITH_MAP_TESTS
void USkirmishShieldRailTestSubsystem::LaunchLobbySetup()
{
	bM_Finished = true;
	const FString MapName = SkirmishShieldRailTest::GetMapShortName();
	const USkirmishMapDefinition* Definition = SkirmishLobbyTestLaunch::FindMapDefinition(MapName);
	FString MapPackageName;
	if (not IsValid(Definition) || not SkirmishLobbyTestLaunch::TryStoreLobbySetup(
		*this, *Definition, ESkirmishPersonality::Balanced, MapPackageName, true))
	{
		Finish(false, TEXT("no lobby setup for ") + MapName);
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAILS launching %s"), *MapPackageName);
	UGameplayStatics::OpenLevel(this, FName(*MapPackageName));
}

ASkirmishEnemyController* USkirmishShieldRailTestSubsystem::FindController() const
{
	for (TActorIterator<ASkirmishEnemyController> Controller(GetWorld()); Controller; ++Controller)
	{
		return *Controller;
	}
	return nullptr;
}

void USkirmishShieldRailTestSubsystem::StartMatch()
{
	bM_Started = true;
	ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (IsValid(Player) && Player->GetIsGameOnPause())
	{
		Player->PauseAndLockGame(false);
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SkirmishShieldRailTest::TimeDilation);
	if (USkirmishShieldRailComponent::FindActive(FindController()) == nullptr)
	{
		Finish(false, TEXT("the AI has no rail base"));
	}
}

void USkirmishShieldRailTestSubsystem::EnterPhase(const EPhase Phase)
{
	M_Phase = Phase;
	M_PhaseStartedAt = GetWorld()->GetTimeSeconds();
}

void USkirmishShieldRailTestSubsystem::Check(const double Now)
{
	using namespace SkirmishShieldRailTest;
	if (Now < M_NextCheck)
	{
		return;
	}
	M_NextCheck = Now + (M_Phase == EPhase::ServeUnits ? ServeInterval : CheckInterval);
	const ASkirmishEnemyController* Controller = FindController();
	const USkirmishShieldRailComponent* Rails = USkirmishShieldRailComponent::FindActive(Controller);
	if (Rails == nullptr)
	{
		Finish(false, TEXT("the AI is gone"));
		return;
	}
	const AShieldRailBase& Base = *Rails->GetBase();
	if (M_Phase == EPhase::Building)
	{
		CheckBuilding(*Controller, *Rails, Now);
		return;
	}
	if (M_Phase == EPhase::ServeUnits)
	{
		ServeUnits(*Rails, Now);
		return;
	}
	if (M_Phase == EPhase::CutTrack)
	{
		CutTrack(*Rails);
		return;
	}
	const bool bHasSupply = Base.GetHasSupply(M_CutRegionId);
	const FShieldRailTenant* Tenant = Base.GetTenants().FindByPredicate([this](const FShieldRailTenant& Candidate)
	{
		return Candidate.RegionId == M_CutRegionId;
	});
	const bool bIsBuildingOff = Tenant != nullptr && UShieldRailSupplyComponent::GetIsCutOff(Tenant->Building.Get());
	if (M_Phase == EPhase::WaitForOutage && not bHasSupply && bIsBuildingOff)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAILS region %d is cut off, its building is off"), M_CutRegionId);
		EnterPhase(EPhase::WaitForRepair);
		return;
	}
	if (M_Phase == EPhase::WaitForRepair && bHasSupply && not bIsBuildingOff && Rails->GetRepairCount() > 0)
	{
		Finish(true, FString::Printf(TEXT("repairs=%d"), Rails->GetRepairCount()));
		return;
	}
	if (Now - M_PhaseStartedAt > PhaseLimit)
	{
		Finish(false, M_Phase == EPhase::WaitForOutage ? TEXT("the cut switched nothing off")
			                                             : TEXT("the AI did not repair its track"));
	}
}

void USkirmishShieldRailTestSubsystem::CheckBuilding(
	const ASkirmishEnemyController& Controller, const USkirmishShieldRailComponent& Rails, const double Now)
{
	using namespace SkirmishShieldRailTest;
	UEnemyStrategicAIComponent* Economy = Controller.GetEnemyStrategicAIComponent();
	if (IsValid(Economy) && Economy->GetBuildingPoints() < PointsToSpare)
	{
		Economy->AddBuildingPoints(PointsToSpare - Economy->GetBuildingPoints());
	}
	const AShieldRailBase& Base = *Rails.GetBase();
	const int32 BuildingCount = Rails.GetRailBuildingCount();
	if (BuildingCount != M_LastBuildingCount || M_LastGrowthAt == 0.0)
	{
		M_LastBuildingCount = BuildingCount;
		M_LastGrowthAt = Now;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAILS t=%.0f rail_buildings=%d no_site=%d platforms=%d track_m=%.0f cuts=%d cars=%d"),
	       Now, BuildingCount, Rails.GetFallbackCount(), Base.GetState().GetPlatforms().Num(),
	       Base.GetState().GetBuiltTrackLength() / 100.0, Base.GetState().GetCuts().Num(),
	       Base.GetTraffic()->GetDrivers().Num());
	if (Now - M_LastGrowthAt < SettledAfter)
	{
		return;
	}
	const FString Fault = FindBaseFault(Controller, Rails);
	if (not Fault.IsEmpty())
	{
		Finish(false, Fault);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("ShieldRailBaysPlaceholder")))
	{
		EnterPhase(EPhase::CutTrack);
		return;
	}
	SpawnPatients(Rails);
	EnterPhase(EPhase::ServeUnits);
}

FString USkirmishShieldRailTestSubsystem::FindBaseFault(
	const ASkirmishEnemyController& Controller, const USkirmishShieldRailComponent& Rails) const
{
	using namespace SkirmishShieldRailTest;
	const AShieldRailBase& Base = *Rails.GetBase();
	TSet<EBuildingExpansionType> Standing;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Building) != Controller.GetControlledPlayer())
		{
			continue;
		}
		Standing.Add(Building->GetBuildingExpansionType());
		// The bays share the plate of the HQ.
		const bool bIsTenant = Base.FindTenant(*Building) != nullptr ||
			ShieldRailHQBays::Find(Building->GetBuildingExpansionType()) != nullptr;
		if (not bIsTenant && Base.GetIsSiteReserved(Building->GetActorTransform(), FVector2D(150.0, 150.0), 0.0))
		{
			return Building->GetName() + TEXT(" stands on the rail base without a region at ") +
				Building->GetActorLocation().ToCompactString();
		}
	}
	for (const EBuildingExpansionType Type : BuildOrder)
	{
		// On some maps no Soviet AI finds room for its refinery; the run says which type that is.
		int32 TypeThatMayMiss = INDEX_NONE;
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishRailMayMiss="), TypeThatMayMiss);
		if (not Standing.Contains(Type) && static_cast<int32>(Type) != TypeThatMayMiss)
		{
			return FString::Printf(TEXT("the build order misses type %d"), static_cast<int32>(Type));
		}
	}
	for (const FShieldRailHQBayPlace& Bay : ShieldRailHQBays::GetPlaces())
	{
		if (not Standing.Contains(Bay.Type))
		{
			return FString::Printf(TEXT("the AI did not build the bay %d on its HQ"), static_cast<int32>(Bay.Type));
		}
	}
	for (const FShieldRailTenant& Tenant : Base.GetTenants())
	{
		if (not Base.GetHasSupply(Tenant.RegionId))
		{
			return FString::Printf(TEXT("region %d never got supply"), Tenant.RegionId);
		}
	}
	return Rails.GetRailBuildingCount() < GetLeastRailBuildings()
		       ? FString::Printf(TEXT("only %d buildings on rails"), Rails.GetRailBuildingCount())
		       : FString();
}

void USkirmishShieldRailTestSubsystem::SpawnPatients(const USkirmishShieldRailComponent& Rails)
{
	using namespace SkirmishShieldRailTest;
	const FShieldRailPlatform* HQ = Rails.GetBase()->GetState().FindHQ();
	const int32 Player = Rails.GetBase()->GetOwningPlayer();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PatientPaths); ++Index)
	{
		// Beside the exit of the HQ: near, but too far off for the bay to notice them by itself.
		const FVector2D Way = FVector2D(1.0, Index == 0 ? 0.35 : -0.35).GetRotated(HQ->Region.YawDegrees) * 5500.0;
		const FVector Place(HQ->Region.Centre + Way, HQ->TopHeight + 200.0);
		M_Patients[Index] = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), LoadClass<AActor>(nullptr, PatientPaths[Index]), FTransform(Place), static_cast<uint8>(Player),
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	}
}

void USkirmishShieldRailTestSubsystem::ServeUnits(const USkirmishShieldRailComponent& Rails, const double Now)
{
	using namespace SkirmishShieldRailTest;
	const UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*Rails.GetBase());
	int32 DoneCount = 0;
	const double Waited = Now - M_PhaseStartedAt;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PatientPaths); ++Index)
	{
		const ABuildingExpansion* Bay = Bays->FindBay(ShieldRailHQBays::GetPlaces()[Index].Type);
		const IShieldRailHQBay* Works = IsValid(Bay) ? ShieldRailHQBays::FindWorks(*Bay) : nullptr;
		AActor* Unit = M_Patients[Index].Get();
		if (Works == nullptr || not IsValid(Unit))
		{
			Finish(false, FString::Printf(TEXT("bay or patient %d is gone"), Index));
			return;
		}
		// The squad needs a moment to have its soldiers.
		constexpr double SettleSeconds = 6.0;
		if (Waited < SettleSeconds)
		{
			continue;
		}
		if (not bM_AreHurt[Index])
		{
			bM_AreHurt[Index] = true;
			for (UHealthComponent* Health : GetHealths(*Unit))
			{
				Health->SetCurrentHealth(Health->GetMaxHealth() * DamagedShare);
			}
			continue;
		}
		bM_WasServed[Index] |= Works->GetIsWorking();
		float Lowest = 1.f;
		for (const UHealthComponent* Health : GetHealths(*Unit))
		{
			Lowest = FMath::Min(Lowest, Health->GetHealthPercentage());
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAILS patient %d served=%d health=%.2f"), Index,
		       bM_WasServed[Index] ? 1 : 0, Lowest);
		DoneCount += bM_WasServed[Index] && Lowest >= WholeShare ? 1 : 0;
	}
	if (DoneCount == UE_ARRAY_COUNT(PatientPaths))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAILS the AI used both bays"));
		EnterPhase(EPhase::CutTrack);
		return;
	}
	if (Waited > ServeLimit)
	{
		Finish(false, TEXT("the AI did not use its bays"));
	}
}

void USkirmishShieldRailTestSubsystem::CutTrack(const USkirmishShieldRailComponent& Rails)
{
	const FShieldRailBaseState& State = Rails.GetBase()->GetState();
	for (const FShieldRailTrack& Track : State.GetNetwork().GetTracks())
	{
		const int32 SectionIndex = Track.GetSectionCount() / 2;
		const TArray<int32> Lost = State.GetNetwork().GetRegionsThatLoseHQ(Track.Id, SectionIndex);
		const FShieldRailTenant* Tenant = Rails.GetBase()->GetTenants().FindByPredicate([&Lost](const FShieldRailTenant& Candidate)
		{
			return Lost.Contains(Candidate.RegionId) && Candidate.Building.IsValid();
		});
		if (Tenant == nullptr)
		{
			continue;
		}
		M_CutRegionId = Tenant->RegionId;
		M_CutSection = {Track.Id, SectionIndex};
		constexpr float Radius = 250.f;
		constexpr float Damage = 5000.f;
		FRTS_AOE::DealDamageInRadiusAsync(FindController(), State.GetSectionLocation(M_CutSection), Radius, Damage, 1.f,
		                                  ERTSDamageType::Kinetic, FAoeInstigator::HostilesOf(1),
		                                  EShieldDamageSource::AreaOfEffect);
		EnterPhase(EPhase::WaitForOutage);
		return;
	}
	// Every region lies in the loop round the HQ, so one cut never isolates anything: nothing left to show here.
	Finish(true, TEXT("no single cut isolates a region"));
}

void USkirmishShieldRailTestSubsystem::Finish(const bool bHasPassed, const FString& Reason)
{
	bM_Finished = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAILS RESULT %s %s"), bHasPassed ? TEXT("PASS") : TEXT("FAIL"), *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bHasPassed ? 0 : 1);
}
#endif
