// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "Components/BoxComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailHQBayOrders.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailRepairBayComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailGround.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Enemy/FreezeStrike/BehVehicleFrozen.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishLobbyTestLaunch.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailRepairTest, Log, All);

namespace ShieldRailRepairTest
{
	constexpr int32 Player = 1;
	constexpr double StartSeconds = 3.0;
	// Real seconds.
	constexpr double LobbySeconds = 6.0;
	constexpr double StepLimit = 500.0;
	constexpr float FastTime = 3.f;
	constexpr double SettleSeconds = 4.0;
	constexpr double AfterSeconds = 1.0;
	constexpr float NoTime = 0.0001f;

	// Of its health, when a vehicle is sent in.
	constexpr float DamagedShare = 0.6f;
	constexpr float PictureShare = 0.7f;
	constexpr double DropSeconds = 2.0;
	constexpr double ComingSeconds = 1.5;
	constexpr double ShortWay = 450.0;
	constexpr double ShortSeconds = 14.0;
	constexpr double LongestDropSeconds = 15.0;
	constexpr double StillSpeed = 5.0;
	// What a normal vehicle may lean on the open ground before the bay.
	constexpr double LargestTilt = 12.0;
	constexpr double LargestGap = 25.0;
	constexpr float FrozenSeconds = 15.f;
	constexpr double LongestThawSeconds = 60.0;
	constexpr double RolledTilt = 45.0;
	constexpr double DriveSeconds = 90.0;
	constexpr double ShortestDrive = 600.0;
	constexpr double ArrivedDistance = 300.0;

	const FVector ClickFrom(1200.0, 0.0, 2600.0);
	const FVector ClickPoints[] = {{0.0, 0.0, 0.0}, {300.0, 0.0, 0.0}, {-250.0, 150.0, 0.0}, {-100.0, -350.0, 0.0}, {450.0, 100.0, 0.0}};
	// Of this faction too, but no tanks.
	const TCHAR* const OtherVehicles[] = {
		TEXT("Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker"), TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck")};
	const FString Vehicles = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const TCHAR* const MediumTank = TEXT("Rus_Medium/T34/Rus_Vehicle_T3476");
	const TCHAR* const FleetFolders[] = {TEXT("Rus_ArmoredCar"), TEXT("Rus_Light"), TEXT("Rus_Medium"), TEXT("Rus_Heavy")};

	enum EView : int32
	{
		GameNear,
		GameFar,
		LowFront,
		LowSide,
		OverStand
	};

	struct FCameraPlace
	{
		FVector From;
		FVector To;
	};

	/** In the axes of the bay. */
	FCameraPlace GetCameraPlace(const int32 View)
	{
		switch (View)
		{
		case LowFront:
			return {FVector(1700.0, 900.0, 650.0), FVector(0.0, 0.0, 280.0)};
		case LowSide:
			return {FVector(900.0, -1500.0, 700.0), FVector(0.0, 0.0, 280.0)};
		default:
			return {FVector(300.0, 1100.0, 900.0), FVector(-30.0, 100.0, 250.0)};
		}
	}

	FString GetMapName()
	{
		FString MapName = TEXT("SK_Greenhouse");
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishRailMap="), MapName);
		return MapName;
	}

	FString GetFolder()
	{
		FString Folder;
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailRepairShots="), Folder);
		return Folder;
	}

	double GetTilt(const AActor& Vehicle)
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Vehicle.GetActorUpVector().Z, -1.0, 1.0)));
	}

	UHealthComponent* GetHealth(const AActor& Vehicle)
	{
		return Vehicle.FindComponentByClass<UHealthComponent>();
	}
}
#endif

bool UShieldRailRepairTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("ShieldRailRepairValidate"));
#else
	return false;
#endif
}

TStatId UShieldRailRepairTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailRepairTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailRepairTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Done || not GetIsInMatch())
	{
		return;
	}
	if (M_StepStart < 0.0)
	{
		M_StepStart = World->GetTimeSeconds();
	}
	StartGame();
	KeepHeadquartersAlive();
	if (HoldForPicture())
	{
		return;
	}
	if (GetStepSeconds() > ShieldRailRepairTest::StepLimit)
	{
		const ATrackedTankMaster* First = M_Vehicles.IsEmpty() ? nullptr : M_Vehicles[0].Get();
		Check(false, FString::Printf(TEXT("step %d ends in time (health %.2f, bay holds %s, %d guests, at rest %d)"),
			static_cast<int32>(M_Step), IsValid(First) ? ShieldRailRepairTest::GetHealth(*First)->GetHealthPercentage() : -1.f,
			*GetNameSafe(M_Bay.IsValid() ? M_Bay->GetVehicleInside() : nullptr), M_Bay.IsValid() ? M_Bay->GetGuestCount() : -1,
			M_Bay.IsValid() && M_Bay->GetCycle().GetIsAtRest()));
		if (M_Step < EStep::NextCase)
		{
			Finish();
			return;
		}
		EndCase();
		return;
	}
	DoStep();
#endif
}

#if RTS_WITH_MAP_TESTS
void UShieldRailRepairTestSubsystem::DoStep()
{
	switch (M_Step)
	{
	case EStep::Start:
		if (GetStepSeconds() >= ShieldRailRepairTest::StartSeconds)
		{
			FindHeadquarters();
		}
		return;
	case EStep::UnfoldHQ:
		WaitForHeadquarters();
		return;
	case EStep::BuildBay:
		WaitForBay();
		return;
	case EStep::NextCase:
		StartNextCase();
		return;
	case EStep::Settle:
		DamageAndSend();
		return;
	case EStep::Serve:
		WatchServe();
		return;
	case EStep::AfterRelease:
		WatchAfterRelease();
		return;
	case EStep::ProveDrive:
		WatchDrive();
		return;
	case EStep::ProveShot:
		WatchShot();
		return;
	default:
		return;
	}
}

double UShieldRailRepairTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UShieldRailRepairTestSubsystem::EnterStep(const EStep Step)
{
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
}

void UShieldRailRepairTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	const FString Case = M_Cases.IsValidIndex(M_CaseIndex) ? GetCase().Name : TEXT("setup");
	UE_LOG(LogShieldRailRepairTest, Display, TEXT("RTS_SHIELD_RAIL_REPAIR %s %s: %s (t=%.1f)"),
	       bIsRight ? TEXT("ok") : TEXT("FAULT"), *Case, *What, GetWorld()->GetTimeSeconds());
}

void UShieldRailRepairTestSubsystem::Finish()
{
	EnterStep(EStep::Done);
	UE_LOG(LogShieldRailRepairTest, Display, TEXT("RTS_SHIELD_RAIL_REPAIR rolled %d: %s"), M_Rolled.Num(),
	       *FString::Join(M_Rolled, TEXT(", ")));
	UE_LOG(LogShieldRailRepairTest, Display, TEXT("RTS_SHIELD_RAIL_REPAIR outside %d: %s"), M_Outside.Num(),
	       *FString::Join(M_Outside, TEXT(", ")));
	UE_LOG(LogShieldRailRepairTest, Display, TEXT("RTS_SHIELD_RAIL_REPAIR RESULT %s faults=%d cases=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount, M_Cases.Num());
	FPlatformMisc::RequestExit(false, TEXT("ShieldRailRepairValidate"));
}

ACPPController* UShieldRailRepairTestSubsystem::GetPlayer() const
{
	return Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
}

AShieldRailBase* UShieldRailRepairTestSubsystem::GetBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), ShieldRailRepairTest::Player);
}

void UShieldRailRepairTestSubsystem::StartGame() const
{
	ACPPController* Controller = GetPlayer();
	if (not IsValid(Controller))
	{
		return;
	}
	if (UPlayerStartGameControl* Start = Controller->FindComponentByClass<UPlayerStartGameControl>();
		IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
	{
		Start->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseAndLockGame(false);
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void UShieldRailRepairTestSubsystem::LaunchLobbySetup()
{
	const USkirmishMapDefinition* Definition =
		SkirmishLobbyTestLaunch::FindMapDefinition(ShieldRailRepairTest::GetMapName());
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
	M_Step = EStep::Done;
	UGameplayStatics::OpenLevel(this, FName(*MapPackageName));
}

bool UShieldRailRepairTestSubsystem::GetIsInMatch()
{
	const double Now = FPlatformTime::Seconds();
	M_FirstTick = M_FirstTick == 0.0 ? Now : M_FirstTick;
	if (Now - M_FirstTick < ShieldRailRepairTest::LobbySeconds)
	{
		return false;
	}
	const USkirmishMatchSubsystem* Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (IsValid(Match) && Match->GetIsSkirmishMatchRunning())
	{
		return true;
	}
	LaunchLobbySetup();
	return false;
}

void UShieldRailRepairTestSubsystem::FindHeadquarters()
{
	for (TActorIterator<ANomadicVehicle> Vehicle(GetWorld()); Vehicle; ++Vehicle)
	{
		if (Vehicle->FindComponentByClass<UShieldRailPlayerHQComponent>() != nullptr)
		{
			M_Headquarters = *Vehicle;
		}
	}
	if (not M_Headquarters.IsValid())
	{
		return;
	}
	Check(true, TEXT("the player gets a Soviet HQ truck"));
	const FVector Site = M_Headquarters->GetActorLocation() + M_Headquarters->GetActorForwardVector() * 1200.0;
	const FVector Up(0.0, 0.0, 3000.0);
	FHitResult Ground;
	GetWorld()->LineTraceSingleByObjectType(Ground, Site + Up, Site - Up, FCollisionObjectQueryParams(ECC_WorldStatic));
	M_Headquarters->CreateBuildingAtLocation(Ground.bBlockingHit ? Ground.ImpactPoint : Site, FRotator::ZeroRotator, true);
	EnterStep(EStep::UnfoldHQ);
}

void UShieldRailRepairTestSubsystem::KeepHeadquartersAlive() const
{
	// The enemy attacks at its own time, and the test is not about that.
	UHealthComponent* Health =
		M_Headquarters.IsValid() ? ShieldRailRepairTest::GetHealth(*M_Headquarters) : nullptr;
	if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
	{
		Health->SetCurrentHealth(Health->GetMaxHealth());
	}
	// Its freeze strikes hit the bay beside the headquarters again and again.
	UHealthComponent* BayHealth =
		M_Bay.IsValid() ? ShieldRailRepairTest::GetHealth(*M_Bay->GetOwner()) : nullptr;
	if (IsValid(BayHealth) && BayHealth->GetCurrentHealth() > 0.f)
	{
		BayHealth->SetCurrentHealth(BayHealth->GetMaxHealth());
	}
}

void UShieldRailRepairTestSubsystem::WaitForHeadquarters()
{
	if (ANomadicVehicle* Headquarters = M_Headquarters.Get())
	{
		// Without graphics its animations never end by themselves.
		Headquarters->ShippingTest_ForceFinishConversionToBuilding();
	}
	const AShieldRailBase* Base = GetBase();
	if (IsValid(Base) && Base->GetHasHeadquarters() && GetStepSeconds() > 3.0)
	{
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), ShieldRailRepairTest::FastTime);
		MakeCases();
		EnterStep(EStep::BuildBay);
	}
}

void UShieldRailRepairTestSubsystem::MakeCases()
{
	using namespace ShieldRailRepairTest;
	const FString Tank = MediumTank;
	if (FParse::Param(FCommandLine::Get(), TEXT("ShieldRailRepairFleet")))
	{
		AddFleet();
		return;
	}
	const auto Add = [&](const TCHAR* Name, const EEvent Event, const EMoment Moment)
	{
		M_Cases.Add({Name, Tank, Event, Moment, false, 1});
	};
	Add(TEXT("whole round"), EEvent::None, EMoment::Never);
	if (not GetFolder().IsEmpty())
	{
		M_Cases.Add({TEXT("heavy tank"), TEXT("Rus_Heavy/IS-1And-2/Rus_Vehicle_IS-1"), EEvent::None, EMoment::Never, false, 1});
		Add(TEXT("bay destroyed"), EEvent::BayDestroyed, EMoment::Welding);
		return;
	}
	M_Cases.Add({TEXT("comes by itself"), Tank, EEvent::None, EMoment::Never, true, 1});
	M_Cases.Add({TEXT("three in a row"), Tank, EEvent::None, EMoment::Never, false, 3});
	Add(TEXT("other order before it is there"), EEvent::OtherOrder, EMoment::Coming);
	Add(TEXT("short order before it is there"), EEvent::ShortOrder, EMoment::Coming);
	Add(TEXT("other order while it is lined up"), EEvent::OtherOrder, EMoment::Aligning);
	Add(TEXT("other order on the way in"), EEvent::OtherOrder, EMoment::DrivingIn);
	Add(TEXT("other order while it is rolled"), EEvent::OtherOrder, EMoment::Rolling);
	Add(TEXT("other order while they weld"), EEvent::OtherOrder, EMoment::Welding);
	Add(TEXT("other order while it is rolled back"), EEvent::OtherOrder, EMoment::RollingBack);
	Add(TEXT("stop on the way in"), EEvent::Stop, EMoment::DrivingIn);
	Add(TEXT("stop while it is rolled"), EEvent::Stop, EMoment::Rolling);
	Add(TEXT("frozen while they weld"), EEvent::Frozen, EMoment::Welding);
	Add(TEXT("dies on the way in"), EEvent::Death, EMoment::DrivingIn);
	Add(TEXT("dies while it is rolled"), EEvent::Death, EMoment::Rolling);
	Add(TEXT("dies while they weld"), EEvent::Death, EMoment::Welding);
	Add(TEXT("bay destroyed on the way in"), EEvent::BayDestroyed, EMoment::DrivingIn);
	Add(TEXT("bay destroyed while they weld"), EEvent::BayDestroyed, EMoment::Welding);
	Add(TEXT("bay sold while it is rolled"), EEvent::BaySold, EMoment::Rolling);
	Add(TEXT("headquarters lost while they weld"), EEvent::HeadquartersLost, EMoment::Welding);
	M_Cases.Add({TEXT("shoots afterwards"), Tank, EEvent::None, EMoment::Never, false, 1, true});
	// Slow, and a long way: more than two minutes on the road.
	M_Cases.Add({TEXT("slow tank from far away"), TEXT("Rus_Heavy/T28/Rus_Vehicle_T-28"), EEvent::None, EMoment::Never, false, 1, false, 5500.0});
	M_Cases.Add({TEXT("too large"), TEXT("Rus_Heavy/T35/Rus_Vehicle_T-35"), EEvent::None, EMoment::Never, false, 1});
}

void UShieldRailRepairTestSubsystem::AddFleet()
{
	using namespace ShieldRailRepairTest;
	const IAssetRegistry& Registry =
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	// -ShieldRailRepairOnly=T-28+KV-5: only vehicles with one of these in their name.
	FString Only;
	TArray<FString> Wanted;
	FParse::Value(FCommandLine::Get(), TEXT("ShieldRailRepairOnly="), Only);
	Only.ParseIntoArray(Wanted, TEXT("+"));
	for (const TCHAR* Folder : FleetFolders)
	{
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(Vehicles + Folder), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			const FString Name = Asset.AssetName.ToString();
			const FString Path = Asset.PackageName.ToString();
			const bool bIsVehicle = Name.StartsWith(TEXT("Rus_Vehicle_")) || Name.StartsWith(TEXT("Rus_ArmoredCar_"));
			// Two unfinished Blueprints without health: never in the game.
			if (Name == TEXT("Rus_ArmoredCar_ZilTroops") || Name == TEXT("Rus_ArmoredCar_ZIS5V"))
			{
				continue;
			}
			const UClass* Class = bIsVehicle ? LoadClass<ATrackedTankMaster>(nullptr, *(Path + TEXT(".") + Name + TEXT("_C"))) : nullptr;
			const bool bIsWanted = Wanted.IsEmpty()
				|| Wanted.ContainsByPredicate([&Name](const FString& Part) { return Name.Contains(Part); });
			if (bIsWanted && IsValid(Class))
			{
				M_Cases.Add({Name, Path.RightChop(Vehicles.Len()), EEvent::None, EMoment::Never, false, 1});
			}
		}
	}
	for (const TCHAR* Path : OtherVehicles)
	{
		const FString Name = FPaths::GetCleanFilename(Path);
		if (Wanted.IsEmpty() || Wanted.ContainsByPredicate([&Name](const FString& Part) { return Name.Contains(Part); }))
		{
			M_Cases.Add({Name, Path, EEvent::None, EMoment::Never, false, 1});
		}
	}
}

void UShieldRailRepairTestSubsystem::WaitForBay()
{
	UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*GetBase());
	ABuildingExpansion* Bay = Bays->FindBay(EBuildingExpansionType::BTX_RusRailRepairBay);
	if (not RTSFunctionLibrary::RTSIsValid(Bay))
	{
		Bays->StartBay(EBuildingExpansionType::BTX_RusRailRepairBay, {});
		return;
	}
	UShieldRailRepairBayComponent* Component = Bay->FindComponentByClass<UShieldRailRepairBayComponent>();
	if (not IsValid(Component))
	{
		Check(false, TEXT("the Blueprint of the bay has its component"));
		Finish();
		return;
	}
	if (Bay->GetIsStanding() && Component->GetRig().GetIsMade())
	{
		M_Bay = Component;
		M_BayPlace = Bay->GetActorTransform();
		CheckClick();
		EnterStep(EStep::NextCase);
	}
}

FVector UShieldRailRepairTestSubsystem::GetPlaceBefore(const double X, const double Y) const
{
	return M_BayPlace.TransformPositionNoScale(FVector(X, Y, 0.0));
}

ATrackedTankMaster* UShieldRailRepairTestSubsystem::SpawnVehicle(const FString& Name, const FVector& Place) const
{
	const FString Path = Name.StartsWith(TEXT("/Game/")) ? Name : ShieldRailRepairTest::Vehicles + Name;
	const FString Class = Path + TEXT(".") + FPaths::GetCleanFilename(Path) + TEXT("_C");
	// Across the way in, so that the bay has to turn it.
	const FTransform Transform(FRotator(0.0, M_BayPlace.Rotator().Yaw + 100.0, 0.0), Place);
	return Cast<ATrackedTankMaster>(
		FGrenadeTestHelpers::SpawnUnitForPlayer(*GetWorld(), *Class, Transform, ShieldRailRepairTest::Player));
}

void UShieldRailRepairTestSubsystem::StartNextCase()
{
	if (not M_Bay.IsValid() || not RTSFunctionLibrary::RTSIsValid(M_Bay->GetOwner()))
	{
		EnterStep(EStep::BuildBay);
		return;
	}
	++M_CaseIndex;
	if (not M_Cases.IsValidIndex(M_CaseIndex))
	{
		M_CaseIndex = INDEX_NONE;
		Finish();
		return;
	}
	bM_HasHappened = false;
	bM_WasTaken = false;
	bM_IsMoveOrdered = false;
	M_HighestTilt = 0.0;
	M_HeightsBefore.Reset();
	M_Repaired.Reset();
	M_Vehicles.Reset();
	for (int32 Index = 0; Index < GetCase().VehicleCount; ++Index)
	{
		M_Vehicles.Add(SpawnVehicle(GetCase().Vehicle, GetPlaceBefore(GetCase().FromX, 500.0 + 900.0 * Index)));
	}
	if (not M_Vehicles[0].IsValid())
	{
		Check(false, TEXT("the vehicle is there"));
		return;
	}
	EnterStep(EStep::Settle);
}

void UShieldRailRepairTestSubsystem::DamageAndSend()
{
	const bool bIsFalling = M_Vehicles.ContainsByPredicate([](const TWeakObjectPtr<ATrackedTankMaster>& Vehicle)
	{
		return Vehicle.IsValid() && Vehicle->GetVelocity().Size() > ShieldRailRepairTest::StillSpeed;
	});
	if (GetStepSeconds() < ShieldRailRepairTest::DropSeconds
		|| (bIsFalling && GetStepSeconds() < ShieldRailRepairTest::LongestDropSeconds))
	{
		return;
	}
	TArray<AActor*> Units;
	for (const TWeakObjectPtr<ATrackedTankMaster>& Vehicle : M_Vehicles)
	{
		if (Vehicle.IsValid())
		{
			UHealthComponent* Health = ShieldRailRepairTest::GetHealth(*Vehicle);
			Health->SetCurrentHealth(Health->GetMaxHealth() * ShieldRailRepairTest::DamagedShare);
			Units.Add(Vehicle.Get());
			M_HeightsBefore.Add(GetHeightOverGround(*Vehicle));
		}
	}
	if (not GetCase().bComesByItself)
	{
		FText Refusal;
		const TArray<AActor*> Sent = FShieldRailHQBayOrders::SendUnits(M_Bay->GetOwner(), Units, Refusal);
		Check(Sent.Num() == Units.Num() && Refusal.IsEmpty(), TEXT("a right click sends it in ") + Refusal.ToString());
	}
	EnterStep(EStep::Serve);
}

bool UShieldRailRepairTestSubsystem::GetIsAtMoment() const
{
	const FShieldRailRepairPose& Pose = M_Bay->GetCycle().GetPose();
	const bool bIsLeaving = M_Bay->GetCycle().GetIsLeaving();
	if (GetCase().Moment == EMoment::Coming)
	{
		return M_Bay->GetGuestCount() > 0 && GetStepSeconds() > ShieldRailRepairTest::ComingSeconds;
	}
	if (not IsValid(M_Bay->GetVehicleInside()))
	{
		return false;
	}
	switch (GetCase().Moment)
	{
	case EMoment::Aligning:
		return M_Bay->GetCycle().GetDriveSpeed() == 0.0 && Pose.VehicleX > 1000.0;
	case EMoment::DrivingIn:
		return Pose.VehicleX < 1000.0;
	case EMoment::Rolling:
		return Pose.Roll > 0.5 && not bIsLeaving;
	case EMoment::Welding:
		return M_Bay->GetCycle().GetIsWelding();
	case EMoment::RollingBack:
		return bIsLeaving && Pose.Roll > 0.0 && Pose.Roll < 0.6;
	default:
		return false;
	}
}

void UShieldRailRepairTestSubsystem::MakeItHappen()
{
	ATrackedTankMaster& Vehicle = *M_Vehicles[0];
	bM_HasHappened = true;
	M_ReleasedAt = GetWorld()->GetTimeSeconds();
	AActor* Building = M_Bay->GetOwner();
	switch (GetCase().Event)
	{
	case EEvent::OtherOrder:
		M_DriveGoal = GetPlaceBefore(3600.0, 1500.0);
		bM_IsMoveOrdered = Vehicle.MoveToLocation(M_DriveGoal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError;
		Check(bM_IsMoveOrdered, TEXT("the other order is taken"));
		return;
	case EEvent::ShortOrder:
		// So short that it could be the game making way for another vehicle.
		M_DriveGoal = Vehicle.GetActorLocation() + M_BayPlace.GetRotation().GetRightVector() * ShieldRailRepairTest::ShortWay;
		bM_IsMoveOrdered = Vehicle.MoveToLocation(M_DriveGoal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError;
		Check(bM_IsMoveOrdered, TEXT("the short order is taken"));
		return;
	case EEvent::Stop:
		Vehicle.StopCommand();
		return;
	case EEvent::Frozen:
		{
			UBehaviourComp* Behaviours = Vehicle.FindComponentByClass<UBehaviourComp>();
			Check(IsValid(Behaviours), TEXT("it can be frozen"));
			if (IsValid(Behaviours))
			{
				Behaviours->AddBehaviourWithDuration(UBehVehicleFrozen::StaticClass(), ShieldRailRepairTest::FrozenSeconds);
			}
			return;
		}
	case EEvent::Death:
		Vehicle.TakeDamage(1000000.f, FDamageEvent(), nullptr, nullptr);
		Check(not RTSFunctionLibrary::RTSIsValid(M_Vehicles[0].Get()), TEXT("it is dead"));
		return;
	case EEvent::BayDestroyed:
		Building->TakeDamage(1000000.f, FDamageEvent(), nullptr, nullptr);
		Check(not RTSFunctionLibrary::RTSIsValid(Building), TEXT("the bay is destroyed"));
		// At once, not some time later: nothing is left that could do it.
		Check(ShieldRailRepairTest::GetTilt(Vehicle) < ShieldRailRepairTest::LargestTilt, TEXT("it is level at once"));
		return;
	case EEvent::HeadquartersLost:
		UShieldRailHQBaysComponent::FindOrAdd(*GetBase())->LoseBays();
		Check(ShieldRailRepairTest::GetTilt(Vehicle) < ShieldRailRepairTest::LargestTilt, TEXT("it is level at once"));
		return;
	default:
		Building->Destroy();
		Check(ShieldRailRepairTest::GetTilt(Vehicle) < ShieldRailRepairTest::LargestTilt, TEXT("it is level at once"));
	}
}

void UShieldRailRepairTestSubsystem::WatchServe()
{
	using namespace ShieldRailRepairTest;
	const EEvent Event = GetCase().Event;
	const bool bIsBayGone = not M_Bay.IsValid() || not RTSFunctionLibrary::RTSIsValid(M_Bay->GetOwner());
	const ATrackedTankMaster* Vehicle = M_Vehicles[0].Get();
	if (not bIsBayGone && not bM_HasHappened && Event != EEvent::None && GetIsAtMoment())
	{
		MakeItHappen();
		return;
	}
	if (Event == EEvent::Death && bM_HasHappened)
	{
		if (not IsValid(M_Bay->GetVehicleInside()) && M_Bay->GetCycle().GetIsAtRest())
		{
			Check(not M_Bay->GetIsWorking(), TEXT("the bay is free again"));
			EndCase();
		}
		return;
	}
	if (not IsValid(Vehicle))
	{
		Check(false, TEXT("the vehicle is still there"));
		EndCase();
		return;
	}
	M_HighestTilt = FMath::Max(M_HighestTilt, GetTilt(*Vehicle));
	if (bIsBayGone)
	{
		EnterStep(EStep::AfterRelease);
		return;
	}
	bM_WasTaken |= M_Bay->GetVehicleInside() == Vehicle;
	WatchPictures(*Vehicle);
	if (M_CaseIndex == 0 && not bM_WasClickedAtWork && M_Bay->GetCycle().GetIsWelding())
	{
		bM_WasClickedAtWork = true;
		CheckClick();
	}
	const bool bIsDone = Event == EEvent::None ? GetHaveAllBeenRepaired() : bM_HasHappened;
	if (not bIsDone || M_Bay->GetVehicleInside() == Vehicle || (Event == EEvent::None && M_Bay->GetGuestCount() > 0)
		|| (Event == EEvent::None && M_Bay->GetIsWorking()))
	{
		return;
	}
	M_ReleasedAt = GetWorld()->GetTimeSeconds();
	EnterStep(EStep::AfterRelease);
}

bool UShieldRailRepairTestSubsystem::GetHaveAllBeenRepaired()
{
	bool bAreAll = true;
	for (const TWeakObjectPtr<ATrackedTankMaster>& Vehicle : M_Vehicles)
	{
		// Whole once is enough: the enemy may hit it again on its way out.
		if (Vehicle.IsValid() && not ShieldRailRepairTest::GetHealth(*Vehicle)->GetHasDamageToRepair())
		{
			M_Repaired.Add(Vehicle);
		}
		bAreAll &= M_Repaired.Contains(Vehicle);
	}
	return bAreAll;
}

void UShieldRailRepairTestSubsystem::WatchPictures(const ATrackedTankMaster& Vehicle)
{
	using namespace ShieldRailRepairTest;
	if (M_CaseIndex != 0 && GetFolder().IsEmpty())
	{
		return;
	}
	const FShieldRailRepairPose& Pose = M_Bay->GetCycle().GetPose();
	const FString Name = GetCase().Name.Replace(TEXT(" "), TEXT("_"));
	if (M_CaseIndex == 0 && M_Bay->GetCycle().GetIsAtRest())
	{
		Shoot(TEXT("rest"), {GameNear, LowFront});
	}
	if (M_Bay->GetVehicleInside() == &Vehicle && Pose.VehicleX < 700.0 && Pose.Clamps <= 0.0)
	{
		Shoot(Name + TEXT("_1_in"), {GameNear, LowFront});
	}
	// Not in the first moment: the sparks have to fly.
	if (M_Bay->GetCycle().GetIsWelding() && GetHealth(Vehicle)->GetHealthPercentage() > PictureShare)
	{
		Shoot(Name + TEXT("_2_weld"), {GameNear, GameFar, LowFront, LowSide, OverStand});
	}
}

void UShieldRailRepairTestSubsystem::CheckClick()
{
	// The player's click is a line of sight from a high camera; what it meets first is what was clicked.
	const AActor* Inside = M_Bay->GetVehicleInside();
	for (const FVector& Point : ShieldRailRepairTest::ClickPoints)
	{
		const FVector Target = GetPlaceBefore(Point.X, Point.Y);
		const FVector Eye = Target + M_BayPlace.TransformVectorNoScale(ShieldRailRepairTest::ClickFrom);
		FHitResult Hit;
		GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target - (Eye - Target) * 0.1, ECC_Visibility);
		const AActor* Met = Hit.GetActor();
		const bool bIsVehicle = IsValid(Inside) && Met == Inside;
		Check(bIsVehicle || FShieldRailHQBayOrders::FindBay(Met) == M_Bay.Get(), FString::Printf(
			TEXT("a click at %s meets the bay (%s, %s)"), *Point.ToCompactString(), *GetNameSafe(Met),
			*GetNameSafe(Hit.GetComponent())));
	}
	M_Bay->GetOwner()->ForEachComponent<UBoxComponent>(false, [this](const UBoxComponent* Box)
	{
		const bool bIsWall = Box->GetCollisionEnabled() != ECollisionEnabled::NoCollision
			&& (Box->GetCollisionResponseToChannel(COLLISION_OBJ_PLAYER) == ECR_Block
				|| Box->GetCollisionResponseToChannel(COLLISION_OBJ_ENEMY) == ECR_Block);
		Check(not bIsWall, FString::Printf(TEXT("%s stops nobody"), *Box->GetName()));
	});
}

void UShieldRailRepairTestSubsystem::WatchAfterRelease()
{
	if (GetStepSeconds() < ShieldRailRepairTest::DropSeconds)
	{
		return;
	}
	if (GetCase().Event == EEvent::BayDestroyed)
	{
		Shoot(TEXT("wreck"), {ShieldRailRepairTest::GameNear, ShieldRailRepairTest::LowFront});
	}
	// A freeze strike of the enemy holds its orders as well; that has to end by itself.
	const UCommandData* Commands = M_Vehicles[0].IsValid() ? M_Vehicles[0]->GetIsValidCommandData() : nullptr;
	if (IsValid(Commands) && Commands->GetIsCommandExecutionHeld() && GetStepSeconds() < ShieldRailRepairTest::LongestThawSeconds)
	{
		return;
	}
	const bool bWasRolled = M_HighestTilt > ShieldRailRepairTest::RolledTilt;
	if (GetCase().Event == EEvent::None)
	{
		(bWasRolled ? M_Rolled : M_Outside).AddUnique(FString::Printf(TEXT("%s %.0f"), *FPaths::GetCleanFilename(GetCase().Vehicle), M_HighestTilt));
		Check(bWasRolled == bM_WasTaken, FString::Printf(TEXT("rolled in the rings %d, tilt %.0f"), bWasRolled, M_HighestTilt));
	}
	for (const TWeakObjectPtr<ATrackedTankMaster>& Vehicle : M_Vehicles)
	{
		if (not RTSFunctionLibrary::RTSIsValid(Vehicle.Get()))
		{
			Check(false, TEXT("the vehicle lives"));
			EndCase();
			return;
		}
		CheckIsNormal(*Vehicle);
		if (GetCase().Event == EEvent::None)
		{
			Check(M_Repaired.Contains(Vehicle), FString::Printf(
				TEXT("it is repaired (now %.0f percent)"), ShieldRailRepairTest::GetHealth(*Vehicle)->GetHealthPercentage() * 100.f));
		}
	}
	ATrackedTankMaster& Vehicle = *M_Vehicles[0];
	M_DriveFrom = Vehicle.GetActorLocation();
	if (not bM_IsMoveOrdered)
	{
		M_DriveGoal = GetPlaceBefore(3600.0, 1500.0);
		Check(Vehicle.MoveToLocation(M_DriveGoal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError,
		      TEXT("it takes an order"));
	}
	EnterStep(EStep::ProveDrive);
}

void UShieldRailRepairTestSubsystem::CheckIsNormal(ATrackedTankMaster& Vehicle)
{
	using namespace ShieldRailRepairTest;
	const double Tilt = GetTilt(Vehicle);
	const int32 Index = M_Vehicles.IndexOfByKey(&Vehicle);
	const double Gap = GetHeightOverGround(Vehicle) - (M_HeightsBefore.IsValidIndex(Index) ? M_HeightsBefore[Index] : 0.0);
	const USkeletalMeshComponent* Chassis = Vehicle.GetTankMesh();
	const UCommandData* Commands = Vehicle.GetIsValidCommandData();
	bool bDoTurretsWork = true;
	for (const ACPPTurretsMaster* Turret : Vehicle.GetTurrets())
	{
		bDoTurretsWork &= not IsValid(Turret) || Turret->IsActorTickEnabled();
	}
	Check(Tilt < LargestTilt, FString::Printf(TEXT("level (%.1f degrees)"), Tilt));
	Check(FMath::Abs(Gap) < LargestGap, FString::Printf(TEXT("as high over the ground as before (%.0f cm more, now %.0f)"), Gap,
	                                                         GetHeightOverGround(Vehicle)));
	Check(IsValid(Chassis) && Chassis->IsSimulatingPhysics() && Vehicle.GetCanBePushedAside(), TEXT("its own physics"));
	Check(IsValid(Commands) && not Commands->GetIsCommandExecutionHeld(), TEXT("its orders are not held"));
	Check(bDoTurretsWork, TEXT("its turrets work"));
}

void UShieldRailRepairTestSubsystem::WatchDrive()
{
	using namespace ShieldRailRepairTest;
	const ATrackedTankMaster* Vehicle = M_Vehicles[0].Get();
	if (not IsValid(Vehicle))
	{
		Check(false, TEXT("it drives away"));
		EndCase();
		return;
	}
	const double Driven = FVector::Dist2D(Vehicle->GetActorLocation(), M_DriveFrom);
	const double Left = FVector::Dist2D(Vehicle->GetActorLocation(), M_DriveGoal);
	if (GetCase().Event == EEvent::ShortOrder)
	{
		if (GetStepSeconds() > ShortSeconds)
		{
			Check(not bM_WasTaken && M_Bay->GetGuestCount() == 0 && not M_Bay->GetIsWorking(), TEXT("the bay lets it go"));
			Check(Left < ArrivedDistance, FString::Printf(TEXT("it stands where it was sent (%.0f cm off)"), Left));
			EndCase();
		}
		return;
	}
	// The bay needs a moment to see that the way is not a short one.
	const bool bIsLetGo = GetCase().Moment != EMoment::Coming || M_Bay->GetGuestCount() == 0;
	const bool bIsThere = bIsLetGo && (Driven > ShortestDrive || Left < ShortestDrive);
	if (bIsThere || GetStepSeconds() > DriveSeconds)
	{
		if (GetCase().Moment == EMoment::Coming)
		{
			Check(not bM_WasTaken && M_Bay->GetGuestCount() == 0, TEXT("the bay lets it go"));
		}
		Check(bIsThere, FString::Printf(TEXT("it drives (%.0f cm, %.0f left)"), Driven, Left));
		if (bIsThere && GetCase().bHasToShoot)
		{
			StartShooting();
			return;
		}
		EndCase();
	}
}

double UShieldRailRepairTestSubsystem::GetHeightOverGround(const AActor& Vehicle) const
{
	FShieldRailGround Ground(*GetWorld());
	return Vehicle.GetActorLocation().Z - Ground.GetHeight(FVector2D(Vehicle.GetActorLocation()));
}

int32 UShieldRailRepairTestSubsystem::GetLoadedShots() const
{
	int32 Shots = 0;
	for (ACPPTurretsMaster* Turret : M_Vehicles[0]->GetTurrets())
	{
		for (const UWeaponState* Weapon : IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>())
		{
			Shots += IsValid(Weapon) ? Weapon->GetCurrentMagCapacity() : 0;
		}
	}
	return Shots;
}

void UShieldRailRepairTestSubsystem::StartShooting()
{
	const FString Path = ShieldRailRepairTest::Vehicles + ShieldRailRepairTest::MediumTank;
	const FString Class = Path + TEXT(".") + FPaths::GetCleanFilename(Path) + TEXT("_C");
	const FVector Place = M_Vehicles[0]->GetActorLocation() + M_BayPlace.GetRotation().GetForwardVector() * 1800.0;
	M_Enemy = FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), *Class, FTransform(M_BayPlace.Rotator(), Place), ShieldRailRepairTest::Player + 1);
	M_ShotsBefore = GetLoadedShots();
	Check(M_Enemy.IsValid() && M_Vehicles[0]->AttackActor(M_Enemy.Get(), true) == ECommandQueueError::NoError,
	      TEXT("it takes an order to attack"));
	EnterStep(EStep::ProveShot);
}

void UShieldRailRepairTestSubsystem::WatchShot()
{
	const bool bIsAlive = RTSFunctionLibrary::RTSIsValid(M_Vehicles[0].Get());
	// Its own magazine: the guns of the base may hit the enemy too.
	const bool bHasShot = bIsAlive && GetLoadedShots() != M_ShotsBefore;
	if (bIsAlive && not bHasShot && GetStepSeconds() < ShieldRailRepairTest::DriveSeconds)
	{
		return;
	}
	Check(bHasShot, TEXT("it shoots"));
	if (M_Enemy.IsValid())
	{
		M_Enemy->Destroy();
	}
	EndCase();
}

void UShieldRailRepairTestSubsystem::EndCase()
{
	for (const TWeakObjectPtr<ATrackedTankMaster>& Vehicle : M_Vehicles)
	{
		if (Vehicle.IsValid())
		{
			Vehicle->Destroy();
		}
	}
	M_Vehicles.Reset();
	EnterStep(EStep::NextCase);
}

void UShieldRailRepairTestSubsystem::Shoot(const FString& Name, const TArray<int32>& Views)
{
	if (ShieldRailRepairTest::GetFolder().IsEmpty() || M_PicturesDone.Contains(Name))
	{
		return;
	}
	M_PicturesDone.Add(Name);
	for (const int32 View : Views)
	{
		M_Pictures.Emplace(Name, View);
	}
}

bool UShieldRailRepairTestSubsystem::HoldForPicture()
{
	using namespace ShieldRailRepairTest;
	if (M_Pictures.IsEmpty())
	{
		return false;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_PictureStagedAt == 0.0)
	{
		M_PictureStagedAt = Now;
		MakePicturesClear();
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), NoTime);
		StageView(M_Pictures[0].Value);
		return true;
	}
	// The camera of the player needs time at its new place for the height and the zoom, and something may move it away.
	if (not bM_IsPictureTaken && Now > M_ViewSetAt + SettleSeconds * 0.25)
	{
		M_ViewSetAt = Now;
		StageView(M_Pictures[0].Value);
	}
	if (not bM_IsPictureTaken && Now - M_PictureStagedAt > SettleSeconds)
	{
		bM_IsPictureTaken = true;
		UE_LOG(LogShieldRailRepairTest, Display, TEXT("RTS_SHIELD_RAIL_REPAIR picture %s_%d bay=%s camera=%s"),
		       *M_Pictures[0].Key, M_Pictures[0].Value, *M_BayPlace.GetLocation().ToCompactString(),
		       *GetPlayer()->PlayerCameraManager->GetCameraLocation().ToCompactString());
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(GetFolder(), FString::Printf(
			TEXT("%s_%d.png"), *M_Pictures[0].Key, M_Pictures[0].Value)), true, false);
	}
	if (Now - M_PictureStagedAt > SettleSeconds + AfterSeconds)
	{
		M_Pictures.RemoveAt(0);
		M_PictureStagedAt = 0.0;
		bM_IsPictureTaken = false;
		M_ViewSetAt = 0.0;
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	}
	return true;
}

void UShieldRailRepairTestSubsystem::MakePicturesClear() const
{
	constexpr float SunPitch = -52.f;
	constexpr float SunYaw = 35.f;
	for (TActorIterator<AFowManager> Fog(GetWorld()); Fog; ++Fog)
	{
		if (UPostProcessComponent* Darkness = Fog->FindComponentByClass<UPostProcessComponent>())
		{
			Darkness->bEnabled = false;
		}
	}
	for (TObjectIterator<UDirectionalLightComponent> Sun; Sun; ++Sun)
	{
		if (Sun->GetWorld() == GetWorld())
		{
			Sun->SetUseTemperature(false);
			Sun->SetLightColor(FLinearColor::White);
			Sun->SetWorldRotation(FRotator(SunPitch, SunYaw, 0.f));
		}
	}
	for (TObjectIterator<USkyLightComponent> Sky; Sky; ++Sky)
	{
		if (Sky->GetWorld() == GetWorld())
		{
			Sky->SetLightColor(FLinearColor::White);
		}
	}
}

void UShieldRailRepairTestSubsystem::StageView(const int32 View)
{
	using namespace ShieldRailRepairTest;
	const FTransform Place(M_BayPlace.GetRotation(), M_BayPlace.GetLocation());
	// The near views are of the bay itself, without the health bars before it.
	for (TObjectIterator<UWidgetComponent> Widget; Widget; ++Widget)
	{
		if (Widget->GetWorld() == GetWorld())
		{
			Widget->SetHiddenInGame(View > GameFar);
		}
	}
	if (View == GameNear || View == GameFar)
	{
		const FVector Middle = Place.TransformPositionNoScale(FVector(100.0, 0.0, 0.0));
		GetPlayer()->SetViewTarget(GetPlayer()->GetPawn());
		// The arm follows in game time, and that stands still for the picture.
		if (USpringArmComponent* Arm = GetPlayer()->GetPawn()->FindComponentByClass<USpringArmComponent>())
		{
			Arm->bEnableCameraLag = false;
			Arm->bEnableCameraRotationLag = false;
		}
		GetPlayer()->SetCameraMovementDisabled(false);
		GetPlayer()->FocusCameraOnLocation(Middle);
		if (UPlayerCameraController* Camera = GetPlayer()->GetValidPlayerCameraController())
		{
			Camera->SetIsEdgeScrollSuppressed(true);
			Camera->SetCustomCameraZoomLevel(View == GameFar ? 7000.f : 3600.f);
		}
		return;
	}
	if (not M_Camera.IsValid())
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
	}
	const FCameraPlace Camera = GetCameraPlace(View);
	const FVector From = Place.TransformPositionNoScale(Camera.From);
	M_Camera->SetActorLocationAndRotation(From, (Place.TransformPositionNoScale(Camera.To) - From).Rotation());
	GetPlayer()->SetViewTarget(M_Camera.Get());
}
#endif
