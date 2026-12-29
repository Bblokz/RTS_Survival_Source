// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailRoundhouseComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrain.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailJunctions.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishLobbyTestLaunch.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailTrainTest, Log, All);

namespace ShieldRailTrainMatchTest
{
	constexpr float TimeDilation = 3.f;
	// Real seconds.
	constexpr double StartDelay = 6.0;
	constexpr double RunLimit = 1500.0;
	constexpr double JointRunLimit = 3000.0;
	constexpr double SettleTime = 5.0;
	constexpr double AfterTime = 1.5;
	// Game seconds.
	constexpr double StepInterval = 1.0;
	constexpr float NearZoom = 3800.f;
	constexpr float GameZoom = 5500.f;
	constexpr float FarZoom = 9000.f;
	constexpr float FatalDamage = 1.0e7f;
	const TCHAR* const TargetPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");

	bool GetIsJointRun()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("ShieldRailJoint"));
	}

	FString GetMapName()
	{
		FString MapName = TEXT("SK_Greenhouse");
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishRailMap="), MapName);
		return MapName;
	}

	FString GetPictureFolder()
	{
		FString Folder;
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailTrainShots="), Folder);
		return Folder;
	}

	void Kill(AActor& Actor)
	{
		Actor.TakeDamage(FatalDamage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
	}

	void Heal(const AActor* Actor)
	{
		UHealthComponent* Health = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			Health->SetCurrentHealth(Health->GetMaxHealth());
		}
	}
}
#endif

bool UShieldRailTrainTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("ShieldRailTrain"));
#else
	return false;
#endif
}

TStatId UShieldRailTrainTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailTrainTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailTrainTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace ShieldRailTrainMatchTest;
	const double Now = FPlatformTime::Seconds();
	M_FirstTick = M_FirstTick == 0.0 ? Now : M_FirstTick;
	if (bM_IsFinished || Now - M_FirstTick < StartDelay)
	{
		return;
	}
	const USkirmishMatchSubsystem* Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		LaunchLobbySetup();
		return;
	}
	if (not bM_IsStarted)
	{
		StartMatch();
		return;
	}
	KeepAlive();
	WatchTrain();
	if (UpdatePicture())
	{
		return;
	}
	const double GameSeconds = GetWorld()->GetTimeSeconds();
	if (Now - M_FirstTick > (GetIsJointRun() ? JointRunLimit : RunLimit) || GetStepSeconds() > M_Steps[M_Step].Limit)
	{
		Check(false, FString::Printf(TEXT("%s takes too long"), M_Steps[M_Step].Name));
		Finish();
		return;
	}
	if (GameSeconds >= M_NextStepAt)
	{
		M_NextStepAt = GameSeconds + StepInterval;
		DoStep();
	}
#endif
}

#if RTS_WITH_MAP_TESTS
void UShieldRailTrainTestSubsystem::MakeSteps()
{
	using T = UShieldRailTrainTestSubsystem;
	M_Steps = {
		{TEXT("UnfoldHeadquarters"), &T::UnfoldHeadquarters}, {TEXT("WaitForHeadquarters"), &T::WaitForHeadquarters},
		{TEXT("RefuseWithoutFactory"), &T::RefuseWithoutFactory},
		{TEXT("BuyBarracks"), &T::BuyBarracks}, {TEXT("WaitForBarracks"), &T::WaitForBarracks, 400.0},
		{TEXT("BuyFactory"), &T::BuyFactory}, {TEXT("WaitForFactory"), &T::WaitForFactory, 400.0},
		{TEXT("BuyRoundhouse"), &T::BuyRoundhouse}, {TEXT("WaitForRoundhouse"), &T::WaitForRoundhouse, 400.0},
		{TEXT("RefuseRocketFirst"), &T::RefuseRocketFirst}, {TEXT("BuyWagons"), &T::BuyWagons},
		{TEXT("WaitForWagons"), &T::WaitForWagons}, {TEXT("SendOut"), &T::SendOut},
		{TEXT("WaitForCoupling"), &T::WaitForCoupling}, {TEXT("WatchPatrol"), &T::WatchPatrol, 400.0},
		{TEXT("WatchGuns"), &T::WatchGuns}, {TEXT("CutLoop"), &T::CutLoop},
		{TEXT("WatchCutPatrol"), &T::WatchCutPatrol, 400.0}, {TEXT("RepairLoop"), &T::RepairLoop, 400.0},
		{TEXT("SweepReturns"), &T::SweepReturns},
		{TEXT("OrderStop"), &T::OrderStop}, {TEXT("OrderGoTo"), &T::OrderGoTo}, {TEXT("WaitForGoTo"), &T::WaitForGoTo},
		{TEXT("BurnWagon"), &T::BurnWagon}, {TEXT("HurtTrain"), &T::HurtTrain}, {TEXT("WaitForFlight"), &T::WaitForFlight},
		{TEXT("WaitUntilAway"), &T::WaitUntilAway, 500.0}, {TEXT("WaitForRepair"), &T::WaitForRepair, 400.0},
		{TEXT("RebuyBurntWagons"), &T::RebuyBurntWagons}, {TEXT("WaitForSecondCoupling"), &T::WaitForSecondCoupling, 400.0},
		{TEXT("LoseRoundhouse"), &T::LoseRoundhouse}, {TEXT("WatchOrphan"), &T::WatchOrphan},
		{TEXT("LoseHeadquarters"), &T::LoseHeadquarters}, {TEXT("WatchStranded"), &T::WatchStranded},
		{TEXT("LoseTrain"), &T::LoseTrain}, {TEXT("WaitForWreckToGo"), &T::WaitForWreckToGo}
	};
}

void UShieldRailTrainTestSubsystem::MakeJointSteps()
{
	using T = UShieldRailTrainTestSubsystem;
	M_Steps = {
		{TEXT("UnfoldHeadquarters"), &T::UnfoldHeadquarters}, {TEXT("WaitForHeadquarters"), &T::WaitForHeadquarters},
		{TEXT("BuyBarracks"), &T::BuyBarracks}, {TEXT("WaitForBarracks"), &T::WaitForBarracks, 400.0},
		{TEXT("BuyFactory"), &T::BuyFactory}, {TEXT("WaitForFactory"), &T::WaitForFactory, 400.0},
		{TEXT("BuyRoundhouse"), &T::BuyRoundhouse}, {TEXT("WaitForRoundhouse"), &T::WaitForRoundhouse, 400.0},
		{TEXT("BuildNeighbours"), &T::BuildNeighbours}, {TEXT("WaitForNeighbours"), &T::WaitForNeighbours, 1500.0},
		{TEXT("BuyPassingPlaces"), &T::BuyPassingPlaces}, {TEXT("BuyCarsAndBays"), &T::BuyCarsAndBays, 400.0},
		{TEXT("BuyWagons"), &T::BuyWagons}, {TEXT("WaitForWagons"), &T::WaitForWagons},
		{TEXT("SendOut"), &T::SendOut}, {TEXT("WaitForCoupling"), &T::WaitForCoupling, 400.0},
		{TEXT("StartEverything"), &T::StartEverything}, {TEXT("BlockCannon"), &T::BlockCannon},
		{TEXT("WatchTogether"), &T::WatchTogether, 1000.0}
	};
}

void UShieldRailTrainTestSubsystem::LaunchLobbySetup()
{
	bM_IsFinished = true;
	const USkirmishMapDefinition* Definition =
		SkirmishLobbyTestLaunch::FindMapDefinition(ShieldRailTrainMatchTest::GetMapName());
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	FString MapPackageName;
	if (not IsValid(GameInstance) || not IsValid(Definition) || not SkirmishLobbyTestLaunch::TryStoreLobbySetup(
		*this, *Definition, ESkirmishPersonality::Balanced, MapPackageName, false))
	{
		Check(false, TEXT("there is a lobby setup"));
		Finish();
		return;
	}
	FSkirmishMatchSetup Setup = GameInstance->GetSkirmishMatchSetup();
	Setup.Slots[Setup.GetHumanSlotIndex()].bHumanUsesShieldRails = true;
	GameInstance->SetSkirmishMatchSetup(Setup);
	GameInstance->SetPlayerChosenFaction(ERTSFaction::GerStrikeDivision);
	GameInstance->SetPlayerTeamColor(FLinearColor(0.05f, 0.25f, 0.9f));
	UGameplayStatics::OpenLevel(this, FName(*MapPackageName));
}

void UShieldRailTrainTestSubsystem::StartMatch()
{
	ACPPController* Player = GetPlayer();
	if (not IsValid(Player) || not IsValid(FindHeadquarters()))
	{
		if (FPlatformTime::Seconds() - M_FirstTick > ShieldRailTrainMatchTest::StartDelay * 10.0)
		{
			Check(false, TEXT("the player gets a Soviet HQ truck"));
			Finish();
		}
		return;
	}
	bM_IsStarted = true;
	if (UPlayerStartGameControl* Start = Player->FindComponentByClass<UPlayerStartGameControl>();
		IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
	{
		Start->PlayerStartedGame();
	}
	if (Player->GetIsGameOnPause())
	{
		Player->PauseAndLockGame(false);
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), ShieldRailTrainMatchTest::TimeDilation);
	if (ShieldRailTrainMatchTest::GetIsJointRun())
	{
		MakeJointSteps();
	}
	else
	{
		MakeSteps();
	}
	M_StepStartedAt = GetWorld()->GetTimeSeconds();
}

void UShieldRailTrainTestSubsystem::DoStep()
{
	const FStep& Step = M_Steps[M_Step];
	if (GetHasLostTrain())
	{
		Check(false, FString::Printf(TEXT("the train is still there in step %s"), Step.Name));
		Finish();
		return;
	}
	const bool bIsDone = (this->*Step.Run)();
	if (not bIsDone || bM_IsFinished)
	{
		return;
	}
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN step %s took %.0f s"), Step.Name, GetStepSeconds());
	M_StepStartedAt = GetWorld()->GetTimeSeconds();
	M_Driven = 0.0;
	if (++M_Step == M_Steps.Num())
	{
		M_Step = 0;
		Finish();
	}
}

void UShieldRailTrainTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN %s %s"), bIsRight ? TEXT("ok") : TEXT("FAULT"), *What);
}

void UShieldRailTrainTestSubsystem::Finish()
{
	if (bM_IsStarted)
	{
		Check(M_OverlapCount == 0, FString::Printf(TEXT("the train drove through nobody, %d times"), M_OverlapCount));
		Check(M_LargestSideGap < 30.0, FString::Printf(TEXT("the bogies kept to the rails, %.1f cm"), M_LargestSideGap));
	}
	bM_IsFinished = true;
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN RESULT %s faults=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount);
	FPlatformMisc::RequestExitWithStatus(false, M_FaultCount == 0 ? 0 : 1);
}

ACPPController* UShieldRailTrainTestSubsystem::GetPlayer() const
{
	return Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
}

ANomadicVehicle* UShieldRailTrainTestSubsystem::FindHeadquarters() const
{
	for (TActorIterator<ANomadicVehicle> Vehicle(GetWorld()); Vehicle; ++Vehicle)
	{
		if (Vehicle->FindComponentByClass<UShieldRailPlayerHQComponent>() != nullptr)
		{
			return *Vehicle;
		}
	}
	return nullptr;
}

AShieldRailBase* UShieldRailTrainTestSubsystem::FindBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), RTSPlayers::HumanPlayer);
}

UShieldRailRoundhouseComponent* UShieldRailTrainTestSubsystem::FindRoundhouse() const
{
	return UShieldRailRoundhouseComponent::FindForPlayer(GetWorld(), RTSPlayers::HumanPlayer);
}

double UShieldRailTrainTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartedAt;
}

void UShieldRailTrainTestSubsystem::FillStorage() const
{
	UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	for (const ERTSResourceType Resource : {
		     ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal, ERTSResourceType::Resource_VehicleParts
	     })
	{
		Resources->AddResource(Resource, Resources->GetResourceStorage(Resource) - Resources->GetResourceAmount(Resource));
	}
}

int32 UShieldRailTrainTestSubsystem::GetMetal() const
{
	return GetPlayer()->GetPlayerResourceManager()->GetResourceAmount(ERTSResourceType::Resource_Metal);
}

void UShieldRailTrainTestSubsystem::ClickMenu(UTrainerComponent* Trainer, const EBuildingExpansionType Type) const
{
	const UMainGameUI* GameUI = GetPlayer()->GetMainMenuUI();
	UTrainingMenuManager* Menu = IsValid(GameUI) ? GameUI->GetTrainingMenuManager() : nullptr;
	if (not IsValid(Menu) || not IsValid(Trainer))
	{
		return;
	}
	bool bIsLocked = false;
	const FTrainingOption Option(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
	Menu->MapTest_ClickTrainingOption(Trainer, Option, bIsLocked);
}

void UShieldRailTrainTestSubsystem::KeepAlive() const
{
	// The enemy attacks at its own time, and the test is not about that.
	if (not bM_IsHeadquartersLost)
	{
		ShieldRailTrainMatchTest::Heal(FindHeadquarters());
	}
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	ShieldRailTrainMatchTest::Heal(IsValid(Roundhouse) ? Roundhouse->GetOwner() : nullptr);
	if (ShieldRailTrainMatchTest::GetIsJointRun())
	{
		KeepNeighboursAlive();
	}
}

bool UShieldRailTrainTestSubsystem::GetHasOrder(const EShieldRailTrainOrder Order) const
{
	return M_Train.IsValid() && M_Train->GetPilot().GetOrder() == Order;
}

void UShieldRailTrainTestSubsystem::WatchTrain()
{
	const AShieldRailTrain* Train = M_Train.Get();
	const AShieldRailBase* Base = FindBase();
	if (not IsValid(Train) || not IsValid(Base) || Train->GetMotion().GetWagonCount() == 0)
	{
		return;
	}
	const FVector Place = Train->GetWagons()[0].Hull->GetComponentLocation();
	M_Driven += M_LastPlace.IsZero() ? 0.0 : FVector::Dist2D(Place, M_LastPlace);
	M_LastPlace = Place;
	for (int32 Index = 0; Index < Train->GetMotion().GetWagonCount(); ++Index)
	{
		WatchCars(Train->GetWagons()[Index].Hull->GetComponentLocation(), Index);
		// The track goes with the HQ, and wagons that are coupled stand on the table.
		if (Train->GetIsShunting() || bM_IsHeadquartersLost)
		{
			continue;
		}
		for (const UStaticMeshComponent* Bogie : Train->GetWagons()[Index].Bogies)
		{
			WatchBogie(*Base, Bogie->GetComponentLocation());
		}
	}
}

void UShieldRailTrainTestSubsystem::WatchCars(const FVector& Wagon, const int32 Index)
{
	// Half a wagon beside half a car; end to end they need twice that.
	constexpr double LeastGap = 450.0;
	constexpr int32 LoggedCount = 5;
	for (TActorIterator<AShieldRailCar> Car(GetWorld()); Car; ++Car)
	{
		if (FVector::Dist2D(Wagon, Car->GetActorLocation()) >= LeastGap)
		{
			continue;
		}
		++M_OverlapCount;
		UE_CLOG(M_OverlapCount <= LoggedCount || M_OverlapCount % 20 == 0, LogShieldRailTrainTest, Display,
		        TEXT("RTS_SHIELD_TRAIN overlap in step %s: %s with wagon %d at %s, car at %s gap=%.0f"), M_Steps[M_Step].Name,
		        *Car->GetName(), Index, *Wagon.ToCompactString(), *Car->GetActorLocation().ToCompactString(),
		        FVector::Dist2D(Wagon, Car->GetActorLocation()));
	}
}

void UShieldRailTrainTestSubsystem::WatchBogie(const AShieldRailBase& Base, const FVector& Bogie)
{
	constexpr double LoggedGap = 30.0;
	const double Gap = GetGapToRails(Base, Bogie);
	// The last bit to the table lies on the plate, not in the network.
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	if (Gap <= M_LargestSideGap || (IsValid(Roundhouse) && Roundhouse->GetIsOnPlate(Bogie)))
	{
		return;
	}
	M_LargestSideGap = Gap;
	UE_CLOG(Gap > LoggedGap, LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN off the rails in step %s: %.0f at %s"),
	        M_Steps[M_Step].Name, Gap, *Bogie.ToCompactString());
}

double UShieldRailTrainTestSubsystem::GetGapToRails(const AShieldRailBase& Base, const FVector& Bogie)
{
	const FShieldRailNetwork& Network = Base.GetState().GetNetwork();
	if (M_BendRevision != Base.GetState().GetRevision())
	{
		M_BendRevision = Base.GetState().GetRevision();
		M_Bends.Reset();
		const FShieldRailJunctionSolver Junctions(Network);
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			for (const int32 NodeId : {Stretch.StartNodeId, Stretch.EndNodeId})
			{
				const FShieldRailJunction* Junction = Junctions.FindJunction(NodeId);
				for (int32 Index = 0; Junction != nullptr && Index < Junction->Routes.Num(); ++Index)
				{
					M_Bends.Add(Junction->Routes[Index].Curve);
				}
			}
		}
	}
	const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Bogie));
	double Gap = FVector::Dist2D(ShieldRailTravel::GetLocation(Network, Spot), Bogie);
	for (const FShieldRailCurve& Bend : M_Bends)
	{
		Gap = Bend.Segments.IsEmpty() ? Gap : FMath::Min(Gap, Bend.GetGapTo(FVector2D(Bogie)));
	}
	return Gap;
}

bool UShieldRailTrainTestSubsystem::GetHasLostTrain() const
{
	const TSet<FString> StepsWithTrain = {TEXT("WatchPatrol"), TEXT("WatchGuns"), TEXT("CutLoop"), TEXT("WatchCutPatrol"),
		TEXT("RepairLoop"), TEXT("OrderStop"), TEXT("OrderGoTo"), TEXT("WaitForGoTo"), TEXT("BurnWagon"), TEXT("HurtTrain")};
	return StepsWithTrain.Contains(M_Steps[M_Step].Name) && not M_Train.IsValid();
}

bool UShieldRailTrainTestSubsystem::UnfoldHeadquarters()
{
	ANomadicVehicle* Headquarters = FindHeadquarters();
	const FVector Site = Headquarters->GetActorLocation() + Headquarters->GetActorForwardVector() * 1200.0;
	const FVector Up(0.0, 0.0, 3000.0);
	FHitResult Ground;
	GetWorld()->LineTraceSingleByObjectType(Ground, Site + Up, Site - Up, FCollisionObjectQueryParams(ECC_WorldStatic));
	Headquarters->CreateBuildingAtLocation(Ground.bBlockingHit ? Ground.ImpactPoint : Site, FRotator::ZeroRotator, true);
	return true;
}

bool UShieldRailTrainTestSubsystem::WaitForHeadquarters()
{
	const AShieldRailBase* Base = FindBase();
	return FindHeadquarters()->GetNomadicStatus() == ENomadStatus::Building && IsValid(Base) && Base->GetHasHeadquarters();
}

bool UShieldRailTrainTestSubsystem::RefuseWithoutFactory()
{
	FillStorage();
	ClickMenu(FindHeadquarters()->GetTrainerComponent(), EBuildingExpansionType::BTX_RusRailRoundhouse);
	const UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	Check(not IsValid(Placement) || not Placement->GetIsPlacing(), TEXT("the roundhouse waits for a Factory"));
	return true;
}

bool UShieldRailTrainTestSubsystem::BuyBarracks()
{
	constexpr double NearestDistance = 2500.0;
	return PlaceBuilding(EBuildingExpansionType::BTX_RusBarracks, NearestDistance);
}

bool UShieldRailTrainTestSubsystem::WaitForBarracks()
{
	return GetStandsFor(EBuildingExpansionType::BTX_RusBarracks);
}

bool UShieldRailTrainTestSubsystem::BuyFactory()
{
	constexpr double NearestDistance = 2500.0;
	return PlaceBuilding(EBuildingExpansionType::BTX_RusFactory, NearestDistance);
}

bool UShieldRailTrainTestSubsystem::WaitForFactory()
{
	return GetStandsFor(EBuildingExpansionType::BTX_RusFactory);
}

bool UShieldRailTrainTestSubsystem::BuyRoundhouse()
{
	constexpr double NearestDistance = 4000.0;
	return PlaceBuilding(EBuildingExpansionType::BTX_RusRailRoundhouse, NearestDistance);
}

bool UShieldRailTrainTestSubsystem::PlaceBuilding(const EBuildingExpansionType Type, const double NearestDistance)
{
	constexpr int32 DirectionCount = 16;
	constexpr int32 RingCount = 8;
	constexpr int32 TurnCount = 4;
	constexpr double RingStep = 700.0;
	const int32 Number = static_cast<int32>(Type);
	FillStorage();
	ClickMenu(FindHeadquarters()->GetTrainerComponent(), Type);
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	if (not IsValid(Placement) || not Placement->GetIsPlacing())
	{
		Check(false, FString::Printf(TEXT("the menu starts placing building %d"), Number));
		Finish();
		return false;
	}
	// -ShieldRailFactoryTry=<number>: only this place for the factory, because the layout of the base decides what is tested.
	int32 OnlyTry = INDEX_NONE;
	if (Type == EBuildingExpansionType::BTX_RusFactory)
	{
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailFactoryTry="), OnlyTry);
	}
	// SHIELD_TRAIN_TRIES="B<building>=<try> ...": the same base again.
	FParse::Value(*FPlatformMisc::GetEnvironmentVariable(TEXT("SHIELD_TRAIN_TRIES")),
	              *FString::Printf(TEXT("B%d="), Number), OnlyTry);
	bool bIsBought = false;
	int32 BoughtTry = INDEX_NONE;
	for (int32 Try = 0; Try < DirectionCount * RingCount * TurnCount && not bIsBought; ++Try)
	{
		if (OnlyTry != INDEX_NONE && Try != OnlyTry)
		{
			continue;
		}
		if (Try > 0 && Try % (DirectionCount * RingCount) == 0)
		{
			// As the player does with a key when it fits nowhere.
			Placement->Rotate(true);
			Placement->Rotate(true);
		}
		const FRotator Direction(0.0, 360.0 / DirectionCount * (Try % DirectionCount), 0.0);
		const FVector Offset(NearestDistance + RingStep * (Try / DirectionCount % RingCount), 0.0, 0.0);
		const FVector Spot = FindHeadquarters()->GetActorLocation() + Direction.RotateVector(Offset);
		Placement->MapTest_SetCursorOverride(Spot);
		bIsBought = Placement->OnPrimaryClick(Spot);
		BoughtTry = Try;
	}
	Placement->MapTest_SetCursorOverride({});
	GetPlayer()->StopShieldRailPlacement();
	if (not bIsBought && OnlyTry != INDEX_NONE)
	{
		// A unit may stand there for now.
		return false;
	}
	UE_CLOG(bIsBought, LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN building %d at try %d"), Number, BoughtTry);
	Check(bIsBought, FString::Printf(TEXT("there is a place for building %d"), Number));
	if (not bIsBought)
	{
		Finish();
	}
	return bIsBought;
}

bool UShieldRailTrainTestSubsystem::GetStandsFor(const EBuildingExpansionType Type) const
{
	// The menu hears of a new building a moment after it stands.
	constexpr double SettleSeconds = 5.0;
	const FTrainingOption Option(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
	UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	const ABuildingExpansion* Building = IsValid(Units)
		                                     ? Cast<ABuildingExpansion>(
			                                     Units->FindUnitForPlayer(Option, RTSPlayers::HumanPlayer))
		                                     : nullptr;
	return IsValid(Building) && Building->GetIsStanding() && GetStepSeconds() > SettleSeconds;
}

bool UShieldRailTrainTestSubsystem::WaitForRoundhouse()
{
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	const bool bIsReady = IsValid(Roundhouse) && Roundhouse->GetIsStanding() && not Roundhouse->GetHomes().IsEmpty() &&
		Roundhouse->CheckWagon(EShieldRailWagonKind::Motor).IsEmpty();
	if (not bIsReady || not TakePicture(TEXT("1_roundhouse"), Roundhouse->GetOwner()->GetActorLocation(),
	                                    ShieldRailTrainMatchTest::GameZoom))
	{
		return false;
	}
	ClickMenu(FindHeadquarters()->GetTrainerComponent(), EBuildingExpansionType::BTX_RusRailRoundhouse);
	Check(not GetPlayer()->GetShieldRailPlacement()->GetIsPlacing(), TEXT("a second roundhouse is refused"));
	// Its Blueprint is a copy of a hut that set a small health of its own.
	constexpr float SmallestHealth = 1000.f;
	const UHealthComponent* Health = Roundhouse->GetOwner()->FindComponentByClass<UHealthComponent>();
	const float MaxHealth = IsValid(Health) ? Health->GetMaxHealth() : 0.f;
	Check(MaxHealth > SmallestHealth, FString::Printf(TEXT("the roundhouse is a strong building, %.0f health"), MaxHealth));
	return true;
}

bool UShieldRailTrainTestSubsystem::RefuseRocketFirst()
{
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	FillStorage();
	const int32 Before = GetMetal();
	ClickMenu(Roundhouse->GetOwner()->FindComponentByClass<UTrainerComponent>(),
	          EBuildingExpansionType::BTX_RusRailWagonRocket);
	Check(not Roundhouse->GetYard().GetIsBuilding() && GetMetal() == Before,
	      TEXT("a rocket wagon before the motor wagon is refused and costs nothing"));
	return true;
}

bool UShieldRailTrainTestSubsystem::BuyWagons()
{
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	const EBuildingExpansionType Wagons[] = {
		EBuildingExpansionType::BTX_RusRailWagonMotor, EBuildingExpansionType::BTX_RusRailWagonRocket,
		EBuildingExpansionType::BTX_RusRailWagonFlak, EBuildingExpansionType::BTX_RusRailWagonTroop
	};
	FillStorage();
	const int32 Before = GetMetal();
	ClickMenu(Roundhouse->GetOwner()->FindComponentByClass<UTrainerComponent>(), Wagons[M_BoughtCount]);
	Check(GetMetal() < Before, FString::Printf(TEXT("wagon %d is paid for, %d metal"), M_BoughtCount, Before - GetMetal()));
	return ++M_BoughtCount == UE_ARRAY_COUNT(Wagons);
}

bool UShieldRailTrainTestSubsystem::WaitForWagons()
{
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	const FVector Place = Roundhouse->GetOwner()->GetActorLocation();
	if (not ShieldRailTrainMatchTest::GetPictureFolder().IsEmpty())
	{
		GetPlayer()->SelectSingleUnitFromUI(Roundhouse->GetOwner());
	}
	return TakePicture(TEXT("2_menu"), Place, ShieldRailTrainMatchTest::GameZoom) &&
		Roundhouse->GetYard().GetTrain().Num() == M_BoughtCount;
}

bool UShieldRailTrainTestSubsystem::SendOut()
{
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	ClickMenu(Roundhouse->GetOwner()->FindComponentByClass<UTrainerComponent>(),
	          EBuildingExpansionType::BTX_RusRailTrainOrder);
	M_Train = Roundhouse->GetTrain();
	// The crane may still be laying the track to the roundhouse; the player reads that and tries again.
	if (not M_Train.IsValid())
	{
		return false;
	}
	Check(true, FString::Printf(TEXT("the train leaves, %.0f s after it was asked for"), GetStepSeconds()));
	return true;
}

bool UShieldRailTrainTestSubsystem::WaitForCoupling()
{
	using namespace ShieldRailTrainMatchTest;
	if (not M_Train.IsValid())
	{
		Check(false, TEXT("the train is still there while it is coupled"));
		Finish();
		return false;
	}
	const FVector Place = FindRoundhouse()->GetOwner()->GetActorLocation();
	const int32 Coupled = M_Train->GetMotion().GetWagonCount();
	constexpr int32 PictureWagon = 2;
	if (Coupled == PictureWagon && not TakePicture(TEXT("3_coupling"), Place, NearZoom))
	{
		return false;
	}
	return not M_Train->GetIsShunting() && Coupled == M_BoughtCount;
}

bool UShieldRailTrainTestSubsystem::WatchPatrol()
{
	constexpr double FarEnough = 40000.0;
	constexpr double Bend = 25.0;
	const TArray<FShieldRailTrainWagon>& Wagons = M_Train->GetWagons();
	const double Turned = FMath::Abs(FRotator::NormalizeAxis(
		Wagons[0].Hull->GetComponentRotation().Yaw - Wagons.Last().Hull->GetComponentRotation().Yaw));
	const FVector Middle = Wagons[1].Hull->GetComponentLocation();
	if (Turned > Bend && Turned < 180.0 - Bend &&
		not TakePicture(TEXT("4_bend"), Middle, ShieldRailTrainMatchTest::NearZoom))
	{
		return false;
	}
	if (M_Driven < FarEnough || not TakePicture(TEXT("5_patrol"), Middle, ShieldRailTrainMatchTest::FarZoom))
	{
		return false;
	}
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN patrol closed loop=%d"),
	       M_Train->GetPilot().GetIsLapClosed() ? 1 : 0);
	return true;
}

bool UShieldRailTrainTestSubsystem::WatchGuns()
{
	using namespace ShieldRailTrainMatchTest;
	constexpr double LongestTime = 90.0;
	if (not M_Target.IsValid())
	{
		UClass* Class = LoadClass<AActor>(nullptr, TargetPath);
		M_Target = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), Class, FTransform(GetTargetPlace()), RTSPlayers::FirstAIPlayer);
		Check(M_Target.IsValid(), TEXT("there is a target"));
		return not M_Target.IsValid();
	}
	KeepTargetNearTrain();
	const int32 SilentCount = CountSilentWagons();
	if (GetStepSeconds() > 3.0 && not TakePicture(TEXT("6_guns"), M_Train->GetWagons()[1].Hull->GetComponentLocation(),
	                                              GameZoom))
	{
		return false;
	}
	if (SilentCount > 0 && GetStepSeconds() < LongestTime)
	{
		return false;
	}
	Check(SilentCount == 0, FString::Printf(TEXT("every wagon shoots at an enemy while it drives, %d did not"), SilentCount));
	if (M_Target.IsValid())
	{
		M_Target->Destroy();
	}
	return true;
}

FVector UShieldRailTrainTestSubsystem::GetTargetPlace() const
{
	const TArray<FShieldRailTrainWagon>& Wagons = M_Train->GetWagons();
	const FTransform Hull = Wagons[Wagons.Num() / 2].Hull->GetComponentTransform();
	return Hull.TransformPositionNoScale(FVector(0.0, 5000.0, 200.0));
}

// The train drives on, and an enemy that stays behind proves nothing.
void UShieldRailTrainTestSubsystem::KeepTargetNearTrain() const
{
	constexpr double TooFar = 8000.0;
	ShieldRailTrainMatchTest::Heal(M_Target.Get());
	if (FVector::Dist2D(M_Target->GetActorLocation(), GetTargetPlace()) > TooFar)
	{
		M_Target->SetActorLocation(GetTargetPlace(), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

int32 UShieldRailTrainTestSubsystem::CountSilentWagons()
{
	constexpr int32 LogEvery = 10;
	const bool bIsLogged = M_GunLooks++ % LogEvery == 0;
	int32 SilentCount = 0;
	for (int32 Index = 0; Index < M_Train->GetWagons().Num(); ++Index)
	{
		const FShieldRailTrainWagon& Wagon = M_Train->GetWagons()[Index];
		for (const UChildActorComponent* Mount : Wagon.Mounts)
		{
			ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(Mount->GetChildActor());
			if (not IsValid(Turret) || Turret->GetWeapons().IsEmpty())
			{
				continue;
			}
			const int32 Rounds = Turret->GetWeapons()[0]->GetCurrentMagCapacity();
			const UWeaponStateRocketProjectile* Rockets = Cast<UWeaponStateRocketProjectile>(Turret->GetWeapons()[0]);
			UE_CLOG(bIsLogged && IsValid(Rockets), LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN gun %s shows %d rockets"),
			        *Turret->GetName(), IsValid(Rockets) ? Rockets->GetAttachedRocketInstanceCount() : 0);
			int32& Before = M_RoundsBefore.FindOrAdd(Turret, Rounds);
			if (Rounds < Before && not M_WagonsThatShot.Contains(Index))
			{
				M_WagonsThatShot.Add(Index);
				UE_LOG(LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN wagon %d shoots with %s"), Index, *Turret->GetName());
			}
			Before = Rounds;
			UE_CLOG(bIsLogged, LogShieldRailTrainTest, Display,
			        TEXT("RTS_SHIELD_TRAIN gun %s armed=%d player=%d range=%.0f target=%s turned=%d rounds=%d; enemy at %.0f hidden=%d"),
			        *Turret->GetName(), Wagon.bIsArmed ? 1 : 0, Turret->GetOwningPlayer(), Turret->GetTurretRange(),
			        *GetNameSafe(Turret->GetCurrentTargetActor()), Turret->GetIsRotatedToEngage() ? 1 : 0, Rounds,
			        FVector::Dist2D(Turret->GetActorLocation(), M_Target->GetActorLocation()), M_Target->IsHidden() ? 1 : 0);
		}
		SilentCount += M_WagonsThatShot.Contains(Index) ? 0 : 1;
	}
	return SilentCount;
}

bool UShieldRailTrainTestSubsystem::CutLoop()
{
	const AShieldRailBase* Base = FindBase();
	const FShieldRailNetwork& Network = Base->GetState().GetNetwork();
	const FVector Train = M_Train->GetWagons()[0].Hull->GetComponentLocation();
	double Farthest = 0.0;
	for (const FShieldRailTrack& Track : Network.GetTracks())
	{
		const int32 Middle = Track.GetSectionCount() / 2;
		const FVector Place = Base->GetState().GetSectionLocation({Track.Id, Middle});
		const bool bIsOnLoop = M_Train->GetPilot().GetIsLapClosed() ? Track.GetSectionCount() > 3 : true;
		if (Track.bIsBuilt && bIsOnLoop && FVector::Dist2D(Place, Train) > Farthest)
		{
			Farthest = FVector::Dist2D(Place, Train);
			M_Cut = {Track.Id, Middle};
		}
	}
	AActor* Enemy = nullptr;
	for (TActorIterator<ASkirmishEnemyController> Controller(GetWorld()); Controller; ++Controller)
	{
		Enemy = *Controller;
	}
	constexpr float Radius = 250.f;
	constexpr float Damage = 5000.f;
	FRTS_AOE::DealDamageInRadiusAsync(Enemy, Base->GetState().GetSectionLocation(M_Cut), Radius, Damage, 1.f,
	                                  ERTSDamageType::Kinetic, FAoeInstigator::HostilesOf(RTSPlayers::FirstAIPlayer),
	                                  EShieldDamageSource::AreaOfEffect);
	return true;
}

bool UShieldRailTrainTestSubsystem::WatchCutPatrol()
{
	constexpr double FarEnough = 25000.0;
	if (GetStepSeconds() < 5.0 || M_Driven < FarEnough)
	{
		return false;
	}
	Check(not FindBase()->GetState().GetCuts().IsEmpty(), TEXT("the track is cut"));
	Check(true, FString::Printf(TEXT("it goes on driving on what is left, closed loop=%d"),
	                            M_Train->GetPilot().GetIsLapClosed() ? 1 : 0));
	return true;
}

bool UShieldRailTrainTestSubsystem::RepairLoop()
{
	AShieldRailBase* Base = FindBase();
	if (Base->GetState().GetCuts().IsEmpty())
	{
		return true;
	}
	const FShieldRailSectionId Cut = Base->GetState().GetCuts()[0].Section;
	if (not Base->GetState().GetCuts()[0].bIsBeingRepaired && Base->GetCanRepair(Cut))
	{
		Base->StartRepair(Cut);
	}
	return false;
}

bool UShieldRailTrainTestSubsystem::OrderStop()
{
	constexpr double TimeToStop = 8.0;
	if (not GetHasOrder(EShieldRailTrainOrder::Stand))
	{
		M_Train->StopCommand();
		return false;
	}
	if (GetStepSeconds() < TimeToStop)
	{
		return false;
	}
	Check(M_Train->GetMotion().GetIsStanding(), TEXT("it stops when told to"));
	return true;
}

bool UShieldRailTrainTestSubsystem::OrderGoTo()
{
	const FShieldRailNetwork& Network = FindBase()->GetState().GetNetwork();
	const FVector From = M_Train->GetWagons()[0].Hull->GetComponentLocation();
	FVector Goal = From;
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, 1500.0))
	{
		const FVector Place = ShieldRailTravel::GetLocation(Network, Spot);
		Goal = FVector::Dist2D(Place, From) > FVector::Dist2D(Goal, From) ? Place : Goal;
	}
	Check(M_Train->MoveToLocation(Goal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError,
	      TEXT("it takes a move order"));
	return true;
}

bool UShieldRailTrainTestSubsystem::WaitForGoTo()
{
	if (GetStepSeconds() < 5.0 || not M_Train->GetPilot().GetIsDone())
	{
		return false;
	}
	Check(M_Driven > 1000.0, FString::Printf(TEXT("it drove to the place, %.0f m"), M_Driven / 100.0));
	return true;
}

bool UShieldRailTrainTestSubsystem::BurnWagon()
{
	constexpr float Share = 0.55f;
	if (M_Train->GetBurntCount() == 0)
	{
		UHealthComponent* Health = M_Train->GetHealthComponent();
		M_Train->TakeDamage(Health->GetCurrentHealth() - Health->GetMaxHealth() * Share,
		                    FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
	}
	if (GetStepSeconds() < 4.0)
	{
		return false;
	}
	Check(M_Train->GetBurntCount() == 1, FString::Printf(TEXT("the last wagon burns out, %d of %d at %.2f"),
	                                                     M_Train->GetBurntCount(), M_BoughtCount, M_Train->GetHealthShare()));
	Check(not GetHasOrder(EShieldRailTrainOrder::Home), TEXT("it is not on its way home yet"));
	return TakePicture(TEXT("7_burnt"), M_Train->GetWagons().Last(1).Hull->GetComponentLocation(),
	                   ShieldRailTrainMatchTest::NearZoom);
}

bool UShieldRailTrainTestSubsystem::HurtTrain()
{
	constexpr float Share = 0.3f;
	UHealthComponent* Health = M_Train->GetHealthComponent();
	M_Train->TakeDamage(Health->GetCurrentHealth() - Health->GetMaxHealth() * Share,
	                    FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
	return true;
}

bool UShieldRailTrainTestSubsystem::WaitForFlight()
{
	if (not GetHasOrder(EShieldRailTrainOrder::Home) && GetStepSeconds() < 10.0)
	{
		return false;
	}
	Check(GetHasOrder(EShieldRailTrainOrder::Home), TEXT("it goes home by itself when it is badly damaged"));
	return true;
}

void UShieldRailTrainTestSubsystem::KeepTrainAlive() const
{
	// Below the step at which the train flees, above the one at which the next wagon burns.
	constexpr float Floor = 0.27f;
	if (not M_Train.IsValid() || M_Train->GetHealthShare() >= Floor)
	{
		return;
	}
	UHealthComponent* Health = M_Train->GetHealthComponent();
	Health->SetCurrentHealth(Health->GetMaxHealth() * Floor);
}

namespace ShieldRailTrainMatchTest
{
	bool Obey(const FShieldRailBaseState& State, const TArray<FShieldRailTrainHome>& Homes, const EShieldRailTrainOrder Order,
	          const FVector2D& Goal, FShieldRailTrainMotion& Motion)
	{
		constexpr double Step = 0.25;
		constexpr double LongestDrive = 600.0;
		constexpr double NoLimit = 1.0e9;
		FShieldRailTrainPilot Pilot;
		Pilot.Order(Order, Goal);
		for (double Time = 0.0; Time < LongestDrive && not Pilot.GetIsDone(); Time += Step)
		{
			Pilot.Drive(State.GetNetwork(), State.GetTravelRevision(), Homes, Step, NoLimit, Motion);
			if (Pilot.GetFault() != EShieldRailTrainFault::None)
			{
				return false;
			}
		}
		return Pilot.GetIsDone();
	}
}

bool UShieldRailTrainTestSubsystem::SweepReturns()
{
	using namespace ShieldRailTrainMatchTest;
	constexpr double Spacing = 1500.0;
	const FShieldRailBaseState& State = FindBase()->GetState();
	const TArray<FShieldRailTrainHome> Homes = FindRoundhouse()->GetHomes();
	const FShieldRailTrainMotion Start = M_Train->GetMotion();
	int32 ReachedCount = 0;
	int32 LostCount = 0;
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(State.GetNetwork(), Spacing))
	{
		const FVector2D Goal(ShieldRailTravel::GetLocation(State.GetNetwork(), Spot));
		for (const bool bTurned : {false, true})
		{
			FShieldRailTrainMotion Motion = bTurned ? Start.GetTurnedAt(Start.GetFront()) : Start;
			if (not Obey(State, Homes, EShieldRailTrainOrder::GoTo, Goal, Motion))
			{
				continue;
			}
			++ReachedCount;
			const FShieldRailTrainMotion There = Motion;
			if (Obey(State, Homes, EShieldRailTrainOrder::Home, Goal, Motion))
			{
				continue;
			}
			++LostCount;
			UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP lost at %s turned=%d motor_leads=%d"), *Goal.ToString(),
			       bTurned ? 1 : 0, There.GetIsMotorLeading() ? 1 : 0);
			DumpTrackWithoutWay(There);
		}
	}
	Check(ReachedCount > 0 && LostCount == 0, FString::Printf(
		      TEXT("it comes home from every place that it reaches, %d places, %d lost"), ReachedCount, LostCount));
	return true;
}

void UShieldRailTrainTestSubsystem::DumpTrackWithoutWay(const FShieldRailTrainMotion& Motion)
{
	if (bM_HasDumpedTrack)
	{
		return;
	}
	bM_HasDumpedTrack = true;
	const FShieldRailNetwork& Network = FindBase()->GetState().GetNetwork();
	const FShieldRailTrainLine& Line = Motion.GetLine();
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP train back=%.0f at %s front=%.0f at %s line=%.0f motor_leads=%d"),
	       Motion.GetBack(), *Line.GetLocation(Motion.GetBack()).ToCompactString(), Motion.GetFront(),
	       *Line.GetLocation(Motion.GetFront()).ToCompactString(), Line.GetLength(), Motion.GetIsMotorLeading() ? 1 : 0);
	for (const FVector2D& Bend : Line.Bends)
	{
		UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP bend %.0f %.0f"), Bend.X, Bend.Y);
	}
	for (const FShieldRailTrainHome& Home : FindRoundhouse()->GetHomes())
	{
		UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP home track=%d stretch=%d distance=%.0f exit=%d"), Home.TrackId,
		       Home.InnerEnd.StretchId, Home.InnerEnd.Distance, Home.ExitIndex);
	}
	const FShieldRailTrainMotion Turned = Motion.GetTurnedAt(Motion.GetFront());
	FShieldRailTrainAccess Access;
	Access.OwnTrackIds.Add(FindRoundhouse()->GetHomes()[0].TrackId);
	const double Start = Turned.GetPlanStart();
	const FShieldRailHeading Heading = ShieldRailTrainRoutes::FindHeading(
		Network, FVector2D(Turned.GetLine().GetLocation(Start)), Turned.GetLine().GetDirection(Start), Access);
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP turned start=%.0f of %.0f at %s stretch=%d distance=%.0f forward=%d"), Start,
	       Turned.GetLine().GetLength(), *Turned.GetLine().GetLocation(Start).ToCompactString(), Heading.Spot.StretchId,
	       Heading.Spot.Distance, Heading.bForward ? 1 : 0);
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		FShieldRailTrainLine Way;
		const bool bIsReached = ShieldRailTrainRoutes::FindWay(
			Network, Heading, {Stretch.Id, Stretch.Curve.GetLength() * 0.5}, Access, Way);
		UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP reach stretch=%d %d way=%.0f"), Stretch.Id, bIsReached ? 1 : 0,
		       Way.GetLength());
	}
	const FShieldRailJunctionSolver Junctions(Network);
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		UE_LOG(LogShieldRailTrainTest, Display,
		       TEXT("DUMP stretch=%d track=%d source=%d built=%d cuts=%d nodes=%d,%d length=%.0f from=%s to=%s yaws=%.0f,%.0f"),
		       Stretch.Id, Stretch.TrackId, static_cast<int32>(Track->Source), Track->bIsBuilt ? 1 : 0,
		       Network.GetCutsOnStretch(Stretch).Num(), Stretch.StartNodeId, Stretch.EndNodeId, Stretch.Curve.GetLength(),
		       *Stretch.Curve.GetPoint(0.0).ToString(), *Stretch.Curve.GetPoint(Stretch.Curve.GetLength()).ToString(),
		       FMath::RadiansToDegrees(Stretch.Curve.GetYawAt(0.0)),
		       FMath::RadiansToDegrees(Stretch.Curve.GetYawAt(Stretch.Curve.GetLength())));
	}
	for (const FShieldRailNode& Node : Network.GetNodes())
	{
		const FShieldRailJunction* Junction = Junctions.FindJunction(Node.Id);
		for (int32 Index = 0; Junction != nullptr && Index < Junction->Routes.Num(); ++Index)
		{
			const FShieldRailRoute& Route = Junction->Routes[Index];
			const FShieldRailStretchEnd& First = Junction->GetArms()[Route.FirstArm].End;
			const FShieldRailStretchEnd& Second = Junction->GetArms()[Route.SecondArm].End;
			UE_LOG(LogShieldRailTrainTest, Display, TEXT("DUMP node=%d route=%d%s-%d%s trim=%.0f tight=%d straight=%d"), Node.Id,
			       First.StretchId, First.bAtStart ? TEXT("s") : TEXT("e"), Second.StretchId,
			       Second.bAtStart ? TEXT("s") : TEXT("e"), Route.Trim, Route.bIsTooTight ? 1 : 0,
			       Route.GetIsStraightOn() ? 1 : 0);
		}
	}
}

void UShieldRailTrainTestSubsystem::LogCars()
{
	constexpr double Interval = 15.0;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < M_NextCarLogAt || not M_Train.IsValid())
	{
		return;
	}
	M_NextCarLogAt = Now + Interval;
	const FShieldRailTrainMotion& Motion = M_Train->GetMotion();
	UE_LOG(LogShieldRailTrainTest, Display, TEXT("CARS train front=%s back=%s speed=%.0f motor_leads=%d"),
	       *Motion.GetLine().GetLocation(Motion.GetFront()).ToCompactString(),
	       *Motion.GetLine().GetLocation(Motion.GetBack()).ToCompactString(), Motion.GetSpeed(),
	       Motion.GetIsMotorLeading() ? 1 : 0);
	const FShieldRailTrainPilot& Pilot = M_Train->GetPilot();
	UE_LOG(LogShieldRailTrainTest, Display,
	       TEXT("CARS train order=%d fault=%d stuck=%d done=%d room=%.0f ahead=%.0f health=%.2f revision=%d"),
	       static_cast<int32>(Pilot.GetOrder()), static_cast<int32>(Pilot.GetFault()), Pilot.GetIsStuck() ? 1 : 0,
	       Pilot.GetIsDone() ? 1 : 0, M_Train->GetRoomAhead(), Motion.GetTrackAhead(), M_Train->GetHealthShare(),
	       FindBase()->GetState().GetTravelRevision());
	for (TActorIterator<AShieldRailCar> Car(GetWorld()); Car; ++Car)
	{
		const FShieldRailWay& Route = Car->GetRoute();
		UE_LOG(LogShieldRailTrainTest, Display, TEXT("CARS %s kind=%d at=%s yaw=%.0f driving=%d held=%d to=%s left=%.0f"),
		       *Car->GetName(), static_cast<int32>(Car->GetKind()), *Car->GetActorLocation().ToCompactString(),
		       Car->GetActorRotation().Yaw, Car->GetIsDriving() ? 1 : 0, Car->GetIsHeld() ? 1 : 0,
		       Route.Points.IsEmpty() ? TEXT("-") : *Route.Points.Last().ToCompactString(),
		       Route.GetLength() - Car->GetRouteDistance());
	}
	for (const FShieldRailDriver& Driver : FindBase()->GetTraffic()->GetDrivers())
	{
		UE_LOG(LogShieldRailTrainTest, Display,
		       TEXT("CARS driver %s waiting=%d for=%s seconds=%.0f busy=%d ordered=%d for_train=%d held_by_train=%d train_s=%.0f goal=%s"),
		       *GetNameSafe(Driver.Car), Driver.bIsWaiting ? 1 : 0, *GetNameSafe(Driver.WaitsFor.Get()), Driver.WaitSeconds,
		       Driver.bIsBusy ? 1 : 0, Driver.bIsOrdered ? 1 : 0, Driver.bMakesWayForTrain ? 1 : 0,
		       Driver.bIsHeldByTrain ? 1 : 0, Driver.TrainSeconds,
		       Driver.bHasGoal ? *Driver.Goal.ToCompactString() : TEXT("-"));
	}
}

bool UShieldRailTrainTestSubsystem::WaitUntilAway()
{
	KeepTrainAlive();
	LogCars();
	if (M_Train.IsValid() && M_Train->GetPilot().GetFault() == EShieldRailTrainFault::NoWay)
	{
		DumpTrackWithoutWay(M_Train->GetMotion());
	}
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	if (M_Train.IsValid() && M_Train->GetIsShunting() && M_Train->GetMotion().GetWagonCount() == 2 &&
		not TakePicture(TEXT("8_home"), Roundhouse->GetOwner()->GetActorLocation(), ShieldRailTrainMatchTest::NearZoom))
	{
		return false;
	}
	return not M_Train.IsValid() && not Roundhouse->GetYard().GetIsOut();
}

bool UShieldRailTrainTestSubsystem::WaitForRepair()
{
	FillStorage();
	return not FindRoundhouse()->GetYard().GetNeedsRepair();
}

bool UShieldRailTrainTestSubsystem::RebuyBurntWagons()
{
	const UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	UTrainerComponent* Trainer = Roundhouse->GetOwner()->FindComponentByClass<UTrainerComponent>();
	const TPair<EShieldRailWagonKind, EBuildingExpansionType> Kinds[] = {
		{EShieldRailWagonKind::Rocket, EBuildingExpansionType::BTX_RusRailWagonRocket},
		{EShieldRailWagonKind::Flak, EBuildingExpansionType::BTX_RusRailWagonFlak},
		{EShieldRailWagonKind::Troop, EBuildingExpansionType::BTX_RusRailWagonTroop}
	};
	for (const TPair<EShieldRailWagonKind, EBuildingExpansionType>& Kind : Kinds)
	{
		if (Roundhouse->GetYard().FindBurnt(Kind.Key) == INDEX_NONE)
		{
			continue;
		}
		FillStorage();
		const int32 Before = GetMetal();
		ClickMenu(Trainer, Kind.Value);
		Check(GetMetal() < Before, FString::Printf(TEXT("a burnt wagon is bought again for %d metal"), Before - GetMetal()));
	}
	return true;
}

bool UShieldRailTrainTestSubsystem::WaitForSecondCoupling()
{
	UShieldRailRoundhouseComponent* Roundhouse = FindRoundhouse();
	if (M_Train.IsValid())
	{
		return not M_Train->GetIsShunting();
	}
	if (Roundhouse->GetYard().GetIsBuilding())
	{
		return false;
	}
	(void)Roundhouse->SendOut();
	M_Train = Roundhouse->GetTrain();
	M_LastPlace = FVector::ZeroVector;
	Check(M_Train.IsValid() && M_Train->GetWagons().Num() == M_BoughtCount && M_Train->GetHealthShare() > 0.99,
	      TEXT("it leaves again as good as new"));
	return false;
}

bool UShieldRailTrainTestSubsystem::LoseRoundhouse()
{
	ShieldRailTrainMatchTest::Kill(*FindRoundhouse()->GetOwner());
	return true;
}

bool UShieldRailTrainTestSubsystem::WatchOrphan()
{
	if (GetStepSeconds() < 20.0)
	{
		return false;
	}
	Check(M_Train.IsValid() && M_Driven > 3000.0, TEXT("it goes on without its roundhouse"));
	Check(not IsValid(FindRoundhouse()), TEXT("the roundhouse is gone"));
	return M_Train.IsValid();
}

bool UShieldRailTrainTestSubsystem::LoseHeadquarters()
{
	bM_IsHeadquartersLost = true;
	ShieldRailTrainMatchTest::Kill(*FindHeadquarters());
	return true;
}

bool UShieldRailTrainTestSubsystem::WatchStranded()
{
	if (GetStepSeconds() < 12.0)
	{
		return false;
	}
	Check(M_Train.IsValid() && M_Train->GetMotion().GetIsStanding(), TEXT("without an HQ it stands"));
	return M_Train.IsValid();
}

bool UShieldRailTrainTestSubsystem::LoseTrain()
{
	ShieldRailTrainMatchTest::Kill(*M_Train);
	return true;
}

bool UShieldRailTrainTestSubsystem::WaitForWreckToGo()
{
	if (GetStepSeconds() > 3.0 && M_Train.IsValid() && not TakePicture(
		TEXT("9_wreck"), M_Train->GetWagons()[0].Hull->GetComponentLocation(), ShieldRailTrainMatchTest::GameZoom))
	{
		return false;
	}
	return not M_Train.IsValid();
}

bool UShieldRailTrainTestSubsystem::TakePicture(const FString& Name, const FVector& Place, const float Zoom)
{
	if (M_PicturesDone.Contains(Name) || ShieldRailTrainMatchTest::GetPictureFolder().IsEmpty())
	{
		return true;
	}
	if (M_Pictures.IsEmpty())
	{
		M_Pictures.Add({Name, Place, Zoom, FPlatformTime::Seconds()});
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 0.02f);
		LookAt(Place, Zoom);
	}
	return false;
}

bool UShieldRailTrainTestSubsystem::UpdatePicture()
{
	using namespace ShieldRailTrainMatchTest;
	if (M_Pictures.IsEmpty())
	{
		return false;
	}
	FPicture& Picture = M_Pictures[0];
	const double Seconds = FPlatformTime::Seconds() - Picture.StagedAt;
	if (Seconds > SettleTime && not Picture.bIsTaken)
	{
		Picture.bIsTaken = true;
		const FString Path = FPaths::Combine(GetPictureFolder(), Picture.Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, true, false);
		UE_LOG(LogShieldRailTrainTest, Display, TEXT("RTS_SHIELD_TRAIN picture %s"), *Path);
	}
	if (Seconds > SettleTime + AfterTime)
	{
		M_PicturesDone.Add(Picture.Name);
		M_Pictures.Reset();
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	}
	return true;
}

void UShieldRailTrainTestSubsystem::LookAt(const FVector& Place, const float Zoom) const
{
	GetPlayer()->SetCameraMovementDisabled(false);
	// Goes back to the normal zoom, so the zoom comes after it.
	GetPlayer()->FocusCameraOnLocation(Place);
	if (UPlayerCameraController* Camera = GetPlayer()->GetValidPlayerCameraController())
	{
		// The real mouse may rest at the window edge, which would scroll the scene away.
		Camera->SetIsEdgeScrollSuppressed(true);
		Camera->SetCustomCameraZoomLevel(Zoom);
	}
}
#endif
