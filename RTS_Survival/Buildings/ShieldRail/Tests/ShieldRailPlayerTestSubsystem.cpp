// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "Engine/DataTable.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailBaseControls.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "Algo/AnyOf.h"
#include "Engine/DamageEvents.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailObstacles.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPathLines.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrackMask.h"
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
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace ShieldRailPlayerTest
{
	constexpr float TimeDilation = 4.f;
	// Real seconds.
	constexpr double StartDelay = 6.0;
	constexpr double RunLimit = 420.0;
	// Game seconds.
	constexpr double StepInterval = 2.0;
	constexpr double StepLimit = 240.0;
	// Two magazines, each with a trip of the ammunition car.
	constexpr double GunStepLimit = 600.0;
	constexpr double PlateDistanceStep = 700.0;
	constexpr int32 PlateDistances = 6;
	constexpr int32 PlateDirections = 12;

	FString GetMapShortName()
	{
		FString MapName = TEXT("SK_Greenhouse");
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishRailMap="), MapName);
		return MapName;
	}

	TArray<FTrainingLayoutSlot> GetSlotsOf(const TArray<const FTrainingLayoutBuilding*>& Layouts)
	{
		TArray<FTrainingLayoutSlot> Slots;
		for (const FTrainingLayoutBuilding* Layout : Layouts)
		{
			for (const FTrainingLayoutSubSection& Tab : Layout->SubSections)
			{
				Slots.Append(Tab.Slots);
			}
		}
		return Slots;
	}

	/** @return The first thing of the menus without a picture and texts; empty when all have them. */
	FString FindMissingText(const TArray<const FTrainingLayoutBuilding*>& Layouts)
	{
		const UDataTable* Texts = ShieldRailPlayerStart::LoadSharedMenuTexts();
		for (const FTrainingLayoutSlot& Slot : GetSlotsOf(Layouts))
		{
			const FString Name = Slot.ToTrainingOption().GetTrainingName();
			if (Slot.UnitType != EAllUnitType::UNType_None && not Texts->GetRowMap().Contains(FName(*Name)))
			{
				return Name;
			}
		}
		return FString();
	}

	/** @return The tanks and squads of some menus. */
	TArray<FTrainingOption> GetUnitsOf(const TArray<const FTrainingLayoutBuilding*>& Layouts)
	{
		TArray<FTrainingOption> Options;
		for (const FTrainingLayoutSlot& Slot : GetSlotsOf(Layouts))
		{
			if (Slot.UnitType == EAllUnitType::UNType_Tank)
			{
				Options.Add(FTrainingOption(Slot.UnitType, static_cast<uint8>(Slot.TankSubtype)));
			}
			if (Slot.UnitType == EAllUnitType::UNType_Squad)
			{
				Options.Add(FTrainingOption(Slot.UnitType, static_cast<uint8>(Slot.SquadSubtype)));
			}
		}
		return Options;
	}

	FTrainingOption MakeOption(const EBuildingExpansionType Type)
	{
		return FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
	}
}
#endif

bool UShieldRailPlayerTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("ShieldRailPlayer"));
#else
	return false;
#endif
}

TStatId UShieldRailPlayerTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailPlayerTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailPlayerTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace ShieldRailPlayerTest;
	const double Now = FPlatformTime::Seconds();
	M_FirstTick = M_FirstTick == 0.0 ? Now : M_FirstTick;
	if (bM_Finished || Now - M_FirstTick < StartDelay)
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
	KeepHeadquartersAlive();
	KeepCarsAlive();
	if (TryHoldForPicture())
	{
		return;
	}
	const double GameSeconds = GetWorld()->GetTimeSeconds();
	if (Now - M_FirstTick > RunLimit || GameSeconds - M_StepStartedAt > 
		(M_Step == EStep::WatchGuns || M_Step == EStep::WatchWorks || M_Step == EStep::WatchSupply ? GunStepLimit : StepLimit))
	{
		Finish(false, FString::Printf(TEXT("step %d took too long"), static_cast<int32>(M_Step)));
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
void UShieldRailPlayerTestSubsystem::LaunchLobbySetup()
{
	bM_Finished = true;
	const FString MapName = ShieldRailPlayerTest::GetMapShortName();
	const USkirmishMapDefinition* Definition = SkirmishLobbyTestLaunch::FindMapDefinition(MapName);
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	FString MapPackageName;
	if (not IsValid(GameInstance) || not IsValid(Definition) || not SkirmishLobbyTestLaunch::TryStoreLobbySetup(
		*this, *Definition, ESkirmishPersonality::Balanced, MapPackageName, false))
	{
		Finish(false, TEXT("no lobby setup for ") + MapName);
		return;
	}
	FSkirmishMatchSetup Setup = GameInstance->GetSkirmishMatchSetup();
	Setup.Slots[Setup.GetHumanSlotIndex()].bHumanUsesShieldRails = true;
	GameInstance->SetSkirmishMatchSetup(Setup);
	// As the faction screen does for this side.
	GameInstance->SetPlayerChosenFaction(ERTSFaction::GerStrikeDivision);
	// Easy to tell from the red camouflage in the pictures.
	GameInstance->SetPlayerTeamColor(FLinearColor(0.05f, 0.25f, 0.9f));
	UGameplayStatics::OpenLevel(this, FName(*MapPackageName));
}

void UShieldRailPlayerTestSubsystem::StartMatch()
{
	ACPPController* Player = GetPlayer();
	if (not IsValid(Player) || not IsValid(FindHeadquarters()))
	{
		if (FPlatformTime::Seconds() - M_FirstTick > ShieldRailPlayerTest::StartDelay * 10.0)
		{
			Finish(false, TEXT("the player got no Soviet HQ truck"));
		}
		return;
	}
	bM_Started = true;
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
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), ShieldRailPlayerTest::TimeDilation);
	EnterStep(EStep::UnfoldHQ);
}

float UShieldRailPlayerTestSubsystem::GetTestSpeed()
{
	return ShieldRailPlayerTest::TimeDilation;
}

ACPPController* UShieldRailPlayerTestSubsystem::GetPlayer() const
{
	return Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
}

ANomadicVehicle* UShieldRailPlayerTestSubsystem::FindHeadquarters() const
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

AShieldRailBase* UShieldRailPlayerTestSubsystem::FindBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), RTSPlayers::HumanPlayer);
}

UTrainingMenuManager* UShieldRailPlayerTestSubsystem::GetMenu() const
{
	const ACPPController* Player = GetPlayer();
	const UMainGameUI* GameUI = IsValid(Player) ? Player->GetMainMenuUI() : nullptr;
	return IsValid(GameUI) ? GameUI->GetTrainingMenuManager() : nullptr;
}

void UShieldRailPlayerTestSubsystem::FillStorage() const
{
	UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	for (const ERTSResourceType Resource : {
		     ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		     ERTSResourceType::Resource_VehicleParts
	     })
	{
		Resources->AddResource(Resource, Resources->GetResourceStorage(Resource) - Resources->GetResourceAmount(Resource));
	}
}

void UShieldRailPlayerTestSubsystem::KeepHeadquartersAlive() const
{
	const ANomadicVehicle* Headquarters = FindHeadquarters();
	const bool bIsLosingHQ = M_Step == EStep::LoseHQ || M_Step == EStep::CheckLostHQ;
	if (bIsLosingHQ || not IsValid(Headquarters) || not IsValid(Headquarters->GetHealthComponent()))
	{
		return;
	}
	UHealthComponent* Health = Headquarters->GetHealthComponent();
	Health->SetCurrentHealth(Health->GetMaxHealth());
}

void UShieldRailPlayerTestSubsystem::KeepCarsAlive() const
{
	const AShieldRailBase* Base = M_Step <= EStep::PassCars ? FindBase() : nullptr;
	if (not IsValid(Base) || not IsValid(Base->GetTraffic()))
	{
		return;
	}
	for (const FShieldRailDriver& Driver : Base->GetTraffic()->GetDrivers())
	{
		AStandaloneTurret* Turret = IsValid(Driver.Car) ? Driver.Car->GetTurret() : nullptr;
		UHealthComponent* Health = IsValid(Turret) ? Turret->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Turret->IsUnitAlive())
		{
			Health->SetCurrentHealth(Health->GetMaxHealth());
		}
	}
}

void UShieldRailPlayerTestSubsystem::EnterStep(const EStep Step)
{
	M_Step = Step;
	M_StepStartedAt = GetWorld()->GetTimeSeconds();
	M_NextStepAt = M_StepStartedAt + ShieldRailPlayerTest::StepInterval;
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER t=%.0f step=%d"), M_StepStartedAt, static_cast<int32>(Step));
}

void UShieldRailPlayerTestSubsystem::DoStep()
{
	const AShieldRailBase* Base = FindBase();
	const UShieldRailPathLinesComponent* PathLines =
		IsValid(Base) ? Base->FindComponentByClass<UShieldRailPathLinesComponent>() : nullptr;
	bM_WasPathShown |= IsValid(PathLines) && PathLines->GetShownLineCount() > 0;
	switch (M_Step)
	{
	case EStep::UnfoldHQ:
		UnfoldHQ();
		return;
	case EStep::WaitForHQ:
		CheckHQ();
		return;
	case EStep::BuyBarracks:
		if (TryBuyPlate(EBuildingExpansionType::BTX_RusBarracks, 2500.0))
		{
			EnterStep(EStep::WaitForBarracks);
		}
		return;
	case EStep::WaitForBarracks:
		TrainSquad();
		return;
	case EStep::WaitForSquad:
		if (FRTS_Statics::GetGameUnitManager(this)->GetSquadUnitsOfPlayer(RTSPlayers::HumanPlayer).Num() > M_SquadUnitCount)
		{
			EnterStep(EStep::BuyPlate);
		}
		return;
	case EStep::BuyPlate:
		M_PlateRegionId = FindBase()->GetState().GetNextRegionId();
		if (TryBuyPlate(EBuildingExpansionType::BTX_RusRailPlate, 5500.0))
		{
			EnterStep(EStep::BuyGunCar);
		}
		return;
	case EStep::BuyGunCar:
		BuyGunCar();
		return;
	case EStep::LayTrack:
		LayTrack();
		return;
	case EStep::BuyPassing:
		BuyPassing();
		return;
	case EStep::PassCars:
		PassCars();
		return;
	case EStep::CutTrack:
		CutTrack();
		return;
	case EStep::RepairTrack:
		RepairTrack();
		return;
	case EStep::WaitForRepair:
		if (FindBase()->GetHasSupply(M_PlateRegionId))
		{
			EnterStep(EStep::SellPlate);
		}
		return;
	case EStep::SellPlate:
		SellPlate();
		return;
	case EStep::LoseHQ:
		LoseHQ();
		return;
	case EStep::CheckLostHQ:
		CheckLostHQ();
		return;
	case EStep::BuildGuns:
		BuildGuns();
		return;
	case EStep::WatchGuns:
		WatchGuns();
		return;
	case EStep::BuyBays:
		BuyBays();
		return;
	case EStep::CheckHatch:
		CheckHatch();
		return;
	case EStep::ServeUnits:
		ServeUnits();
		return;
	case EStep::TradeBays:
		TradeBays();
		return;
	case EStep::WatchBayCrane:
		WatchBayCrane();
		return;
	case EStep::BuildWorks:
		BuildWorks();
		return;
	case EStep::WatchWorks:
		WatchWorks();
		return;
	case EStep::BuildSupply:
		BuildSupply();
		return;
	case EStep::WatchSupply:
		WatchSupply();
		return;
	}
}

void UShieldRailPlayerTestSubsystem::UnfoldHQ()
{
	ANomadicVehicle* Headquarters = FindHeadquarters();
	const FVector Site = Headquarters->GetActorLocation() + Headquarters->GetActorForwardVector() * 1200.0;
	const FHitResult Ground = [this, &Site]()
	{
		FHitResult Hit;
		GetWorld()->LineTraceSingleByObjectType(Hit, Site + FVector(0, 0, 3000), Site - FVector(0, 0, 3000),
		                                        FCollisionObjectQueryParams(ECC_WorldStatic));
		return Hit;
	}();
	Headquarters->CreateBuildingAtLocation(Ground.bBlockingHit ? Ground.ImpactPoint : Site, FRotator::ZeroRotator, true);
	EnterStep(EStep::WaitForHQ);
}

void UShieldRailPlayerTestSubsystem::CheckHQ()
{
	ANomadicVehicle* Headquarters = FindHeadquarters();
	if (Headquarters->GetNomadicStatus() != ENomadStatus::Building)
	{
		return;
	}
	const AShieldRailBase* Base = FindBase();
	if (not IsValid(Base) || not Base->GetHasHeadquarters())
	{
		Finish(false, TEXT("the HQ stands without a rail base"));
		return;
	}
	const UTrainerComponent* Trainer = Headquarters->GetTrainerComponent();
	if (not IsValid(Trainer) || Trainer->GetTrainingSubSections().Num() != ShieldRailMenus::GetHeadquartersLayout().SubSections.Num())
	{
		Finish(false, FString::Printf(TEXT("the Depot menu has %d tabs"),
		                              IsValid(Trainer) ? Trainer->GetTrainingSubSections().Num() : -1));
		return;
	}
	if (not UShieldRailPlayerHQComponent::GetIsRooted(Headquarters))
	{
		Finish(false, TEXT("the HQ can still pack up"));
		return;
	}
	const UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER storage radixite=%d metal=%d"),
	       Resources->GetResourceStorage(ERTSResourceType::Resource_Radixite),
	       Resources->GetResourceStorage(ERTSResourceType::Resource_Metal));
	FString Fault = FindOwnerFault();
	if (Fault.IsEmpty())
	{
		Fault = FindLogoFault();
	}
	if (not Fault.IsEmpty())
	{
		Finish(false, Fault);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("ShieldRailBays")))
	{
		EnterStep(EStep::BuyBays);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("ShieldRailSupply")))
	{
		EnterStep(EStep::BuildSupply);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("ShieldRailWorks")))
	{
		EnterStep(EStep::BuildWorks);
		return;
	}
	EnterStep(FParse::Param(FCommandLine::Get(), TEXT("ShieldRailGuns")) ? EStep::BuildGuns : EStep::BuyBarracks);
}

namespace ShieldRailPlayerTest
{
	/** @return Whether this run may miss the unit: -ShieldRailMayMissUnits=Train_Tank_A+Train_Tank_B. */
	bool GetMayMissUnit(const FString& TrainingName)
	{
		FString Names;
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailMayMissUnits="), Names);
		TArray<FString> Units;
		Names.ParseIntoArray(Units, TEXT("+"));
		return Units.Contains(TrainingName);
	}
}

FString UShieldRailPlayerTestSubsystem::FindOwnerFault() const
{
	const UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	if (Units->GetSquadUnitsOfPlayer(RTSPlayers::HumanPlayer).IsEmpty())
	{
		return TEXT("the starting squad is not the player's");
	}
	ARTSAsyncSpawner* Spawner = GetPlayer()->GetRTSAsyncSpawner();
	TArray<const FTrainingLayoutBuilding*> Layouts = {&ShieldRailMenus::GetHeadquartersLayout()};
	for (const EBuildingExpansionType Type : {
		     EBuildingExpansionType::BTX_RusBarracks, EBuildingExpansionType::BTX_RusFactory,
		     EBuildingExpansionType::BTX_RusAssemblyYard, EBuildingExpansionType::BTX_RusRailGunWorks,
		     EBuildingExpansionType::BTX_RusRailGuardsHouse
	     })
	{
		Layouts.Add(ShieldRailMenus::FindProductionLayout(Type));
	}
	for (const FTrainingOption& Option : ShieldRailPlayerTest::GetUnitsOf(Layouts))
	{
		if (Spawner->GetHasClassForTrainingOption(Option))
		{
			continue;
		}
		if (not ShieldRailPlayerTest::GetMayMissUnit(Option.GetTrainingName()))
		{
			return TEXT("the menu sells a unit that does not exist: ") + Option.GetTrainingName();
		}
		UE_LOG(LogTemp, Warning, TEXT("RTS_SHIELD_RAIL_PLAYER sold but not in the spawn list yet: %s"),
		       *Option.GetTrainingName());
	}
	if (const FString NoText = ShieldRailPlayerTest::FindMissingText(Layouts); not NoText.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_SHIELD_RAIL_PLAYER no picture and texts for %s"), *NoText);
	}
	for (const TPair<FName, uint8*>& Row : GetDefault<UShieldRailSettings>()->BuildingItems.LoadSynchronous()->GetRowMap())
	{
		if (not ShieldRailPlayerStart::LoadSharedBuildingItems()->GetRowMap().Contains(Row.Key))
		{
			return TEXT("the panel has no picture and texts for ") + Row.Key.ToString();
		}
	}
	for (const TPair<ETankSubtype, TSoftClassPtr<AActor>>& Vehicle : GetDefault<UShieldRailSettings>()->ExtraVehicles)
	{
		// Loaded first, so that the spawner answers at once.
		(void)Vehicle.Value.LoadSynchronous();
		const TSharedRef<bool> bIsPlayers = MakeShared<bool>(false);
		const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(Vehicle.Key));
		(void)Spawner->AsyncSpawnOptionAtLocation(
			Option, GetPlayer()->GetPawn()->GetActorLocation() + FVector(0.0, 0.0, 3000.0), Spawner, 0,
			[bIsPlayers, Option](const FTrainingOption&, AActor* Unit, const int32)
			{
				const ATankMaster* Tank = Cast<ATankMaster>(Unit);
				*bIsPlayers = IsValid(Tank) && FRTSPlayers::GetOwningPlayerOfActor(Unit) == RTSPlayers::HumanPlayer &&
					Tank->GetRTSComponent()->GetSubtypeAsTankSubtype() ==
					static_cast<ETankSubtype>(Option.SubtypeValue);
				if (IsValid(Unit))
				{
					Unit->Destroy();
				}
			}, FRotator::ZeroRotator, RTSPlayers::HumanPlayer);
		if (not *bIsPlayers)
		{
			return TEXT("does not spawn for the player: ") + Option.GetTrainingName();
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER spawned %s"), *Option.GetTrainingName());
	}
	// Loaded first, so that the spawner answers at once.
	(void)LoadClass<ABuildingExpansion>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
		"RusDShKPit/Rus_BXP_DShKPit.Rus_BXP_DShKPit_C"));
	const TSharedRef<int32> PitOwner = MakeShared<int32>(INDEX_NONE);
	(void)Spawner->AsyncSpawnFieldDefenseExpansion(EBuildingExpansionType::BTX_RusDShKPit, [PitOwner](ABuildingExpansion* Pit)
	{
		if (IsValid(Pit))
		{
			*PitOwner = FRTSPlayers::GetOwningPlayerOfActor(Pit);
			Pit->Destroy();
		}
	});
	return *PitOwner == RTSPlayers::HumanPlayer
		       ? FString()
		       : FString::Printf(TEXT("a gun pit of the player belongs to player %d"), *PitOwner);
}

FString UShieldRailPlayerTestSubsystem::FindLogoFault() const
{
	constexpr float ShieldTile = 2.f;
	const auto GetShowsLogo = [](const UMeshComponent& Mesh)
	{
		TSet<const UTexture*> Textures;
		for (int32 Slot = 0; Slot < Mesh.GetNumMaterials(); ++Slot)
		{
			if (const UMaterialInterface* Material = Mesh.GetMaterial(Slot))
			{
#if WITH_EDITOR
				Material->GetReferencedTexturesAndOverrides(Textures);
#else
				// The function above exists in the editor only.
				TArray<UTexture*> UsedTextures;
				Material->GetUsedTextures(UsedTextures, EMaterialQualityLevel::Num, true, GMaxRHIFeatureLevel, true);
				for (const UTexture* Texture : UsedTextures)
				{
					Textures.Add(Texture);
				}
#endif
			}
		}
		return Algo::AnyOf(Textures, [](const UTexture* Texture)
		{
			return IsValid(Texture) && Texture->GetName() == TEXT("FactionAtlas");
		});
	};
	int32 CheckedMeshes = 0;
	FString Wrong;
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank; ++Tank)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Tank) != RTSPlayers::HumanPlayer)
		{
			continue;
		}
		TInlineComponentArray<UMeshComponent*> Meshes(*Tank);
		for (const UMeshComponent* Mesh : Meshes)
		{
			// Parts that come later, like the stores of the HQ, have no logo.
			if (not GetShowsLogo(*Mesh))
			{
				continue;
			}
			++CheckedMeshes;
			const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
			if (Data.IsEmpty() || Data[0] != ShieldTile)
			{
				Wrong += FString::Printf(TEXT("%s of %s wears logo %.0f; "), *Mesh->GetName(), *Tank->GetName(),
				                         Data.IsEmpty() ? -1.f : Data[0]);
			}
		}
	}
	if (not Wrong.IsEmpty())
	{
		return Wrong;
	}
	UClass* PointClass = LoadClass<ASupplyPoint>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/"
		"BP_SupplyPoint_TowerCrane.BP_SupplyPoint_TowerCrane_C"));
	ASupplyPoint* Point = GetWorld()->SpawnActor<ASupplyPoint>(PointClass, FTransform(FVector(0.0, 0.0, 50000.0)));
	if (CheckedMeshes == 0 || not IsValid(Point))
	{
		return TEXT("no vehicle or supply point to check the logo on");
	}
	const auto GetFlagName = [Point]()
	{
		TInlineComponentArray<UMeshComponent*> Meshes(Point);
		const UMeshComponent* const* Flag = Meshes.FindByPredicate([](const UMeshComponent* Mesh)
		{
			return FRTS_FactionFlags::GetIsFlagMesh(*Mesh);
		});
		return Flag ? GetNameSafe((*Flag)->GetMaterial(0)) : FString();
	};
	// The settings of a new point name the Director of Shield.
	const FString ShieldFlag = GetFlagName();
	Point->ForceCaptureByPlayer(RTSPlayers::HumanPlayer);
	const FString PlayerFlag = GetFlagName();
	const bool bHasShieldIcon = Point->GetMiniMapIconOfHolder() == EMinimapIconType::SupplyFlag_DirectorOfShield;
	Point->Destroy();
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER logo meshes=%d flag_before=%s flag_captured=%s"),
	       CheckedMeshes, *ShieldFlag, *PlayerFlag);
	if (not bHasShieldIcon)
	{
		return TEXT("the supply point of the player has no Shield icon on the minimap");
	}
	return not PlayerFlag.IsEmpty() && PlayerFlag == ShieldFlag
		       ? FString()
		       : FString::Printf(TEXT("the supply flag of the player is %s, not %s"), *PlayerFlag, *ShieldFlag);
}

bool UShieldRailPlayerTestSubsystem::TryBuyPlate(const EBuildingExpansionType Type, const double NearestDistance)
{
	using namespace ShieldRailPlayerTest;
	FillStorage();
	bool bIsLocked = false;
	GetMenu()->MapTest_ClickTrainingOption(FindHeadquarters()->GetTrainerComponent(), MakeOption(Type), bIsLocked);
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	if (not IsValid(Placement) || not Placement->GetIsPlacing())
	{
		Finish(false, FString::Printf(TEXT("the menu does not start placing type %d"), static_cast<int32>(Type)));
		return false;
	}
	const FVector Centre = FindHeadquarters()->GetActorLocation();
	for (int32 Try = 0; Try < PlateDistances * PlateDirections; ++Try)
	{
		const double Distance = NearestDistance + PlateDistanceStep * (Try / PlateDirections);
		const FRotator Direction(0.0, 360.0 / PlateDirections * (Try % PlateDirections), 0.0);
		const FVector Spot = Centre + Direction.RotateVector(FVector(Distance, 0.0, 0.0));
		Placement->MapTest_SetCursorOverride(Spot);
		if (not Placement->OnPrimaryClick(Spot))
		{
			continue;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER bought type=%d tries=%d track_m=%.0f"),
		       static_cast<int32>(Type), Try + 1, Placement->MapTest_GetPlatePlan().Purchase.NewTrackLength / 100.0);
		Placement->MapTest_SetCursorOverride({});
		GetPlayer()->StopShieldRailPlacement();
		return true;
	}
	Finish(false, FString::Printf(TEXT("no place for type %d"), static_cast<int32>(Type)));
	return false;
}

void UShieldRailPlayerTestSubsystem::TrainSquad()
{
	for (const FShieldRailTenant& Tenant : FindBase()->GetTenants())
	{
		const AActor* Building = Tenant.Building.Get();
		UTrainerComponent* Trainer = IsValid(Building) ? Building->FindComponentByClass<UTrainerComponent>() : nullptr;
		if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain() || not FindBase()->GetHasSupply(Tenant.RegionId))
		{
			continue;
		}
		FillStorage();
		M_SquadUnitCount = FRTS_Statics::GetGameUnitManager(this)->GetSquadUnitsOfPlayer(RTSPlayers::HumanPlayer).Num();
		bool bIsLocked = false;
		const FTrainingOption Squad(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
		if (not GetMenu()->MapTest_ClickTrainingOption(Trainer, Squad, bIsLocked))
		{
			Finish(false, TEXT("the barracks do not train"));
			return;
		}
		EnterStep(EStep::WaitForSquad);
		return;
	}
}

int32 UShieldRailPlayerTestSubsystem::GetCarMoney() const
{
	const UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	return Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite) +
		Resources->GetResourceAmount(ERTSResourceType::Resource_Metal);
}

void UShieldRailPlayerTestSubsystem::QueueCars()
{
	const auto GetPrice = [](const EBuildingExpansionType Type)
	{
		TMap<ERTSResourceType, int32> Costs;
		(void)ShieldRailDepot::TryGetCosts(Type, Costs);
		return Costs.FindRef(ERTSResourceType::Resource_Radixite) + Costs.FindRef(ERTSResourceType::Resource_Metal);
	};
	UTrainerComponent* Trainer = FindHeadquarters()->GetTrainerComponent();
	EmptyStorage();
	M_QueuedGunCars = FindBase()->GetTraffic()->GetGunCarLimit();
	const FTrainingOption Gun = ShieldRailPlayerTest::MakeOption(EBuildingExpansionType::BTX_RusRailGunCar50MM);
	const FTrainingOption Cart = ShieldRailPlayerTest::MakeOption(EBuildingExpansionType::BTX_RusRailDropCart);
	bool bIsLocked = false;
	// All in one frame, and one gun more than the track has room for.
	for (int32 Click = 0; Click <= M_QueuedGunCars; ++Click)
	{
		GetMenu()->MapTest_ClickTrainingOption(Trainer, Gun, bIsLocked);
	}
	GetMenu()->MapTest_ClickTrainingOption(Trainer, Cart, bIsLocked);
	M_CarPrice = M_QueuedGunCars * GetPrice(EBuildingExpansionType::BTX_RusRailGunCar50MM) +
		GetPrice(EBuildingExpansionType::BTX_RusRailDropCart);
	int32 ActiveIndex = INDEX_NONE;
	int32 SecondsLeft = 0;
	bool bIsShort = false;
	const TMap<FTrainingOption, int32> Queue = Trainer->GetCurrentTrainingQueueState(ActiveIndex, SecondsLeft, bIsShort);
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER queued guns=%d of %d carts=%d seconds=%d"), Queue.FindRef(Gun),
	       M_QueuedGunCars, Queue.FindRef(Cart), SecondsLeft);
	const bool bIsQueued = M_QueuedGunCars > 0 && Queue.FindRef(Gun) == M_QueuedGunCars && Queue.FindRef(Cart) == 1;
	if (not bIsQueued || SecondsLeft <= 0 || FindBase()->GetTraffic()->GetGunCarCount() > 0)
	{
		Finish(false, TEXT("the cars do not wait in the queue"));
	}
	constexpr double PoorSeconds = 6.0;
	M_PoorUntil = GetWorld()->GetTimeSeconds() + PoorSeconds;
}

void UShieldRailPlayerTestSubsystem::EmptyStorage() const
{
	UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	TMap<ERTSResourceType, int32> All;
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		All.Add(Resource, Resources->GetResourceAmount(Resource));
	}
	Resources->PayForCosts(All);
}

bool UShieldRailPlayerTestSubsystem::GetIsPoor()
{
	if (M_PoorUntil <= 0.0)
	{
		return false;
	}
	if (GetWorld()->GetTimeSeconds() < M_PoorUntil)
	{
		// The harvester goes on bringing some.
		EmptyStorage();
		return true;
	}
	M_PoorUntil = 0.0;
	int32 ActiveIndex = INDEX_NONE;
	int32 SecondsLeft = 0;
	bool bIsShort = false;
	const TMap<FTrainingOption, int32> Queue =
		FindHeadquarters()->GetTrainerComponent()->GetCurrentTrainingQueueState(ActiveIndex, SecondsLeft, bIsShort);
	const int32 Guns = Queue.FindRef(ShieldRailPlayerTest::MakeOption(EBuildingExpansionType::BTX_RusRailGunCar50MM));
	const int32 Carts = Queue.FindRef(ShieldRailPlayerTest::MakeOption(EBuildingExpansionType::BTX_RusRailDropCart));
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER without resources guns=%d carts=%d seconds=%d short=%d"),
	       Guns, Carts, SecondsLeft, bIsShort ? 1 : 0);
	if (Guns != M_QueuedGunCars || Carts != 1 || SecondsLeft <= 0 || not bIsShort)
	{
		Finish(false, TEXT("the queued cars do not wait for resources"));
		return true;
	}
	FillStorage();
	M_CarMoneyBefore = GetCarMoney();
	return false;
}

void UShieldRailPlayerTestSubsystem::BuyGunCar()
{
	if (M_QueuedGunCars == INDEX_NONE)
	{
		QueueCars();
		return;
	}
	if (GetIsPoor())
	{
		return;
	}
	const AShieldRailBase* Base = FindBase();
	const UShieldRailTrafficComponent* Traffic = Base->GetTraffic();
	if (not bM_AreCarsOut)
	{
		const bool bAreAllThere = Traffic->GetGunCarCount() == M_QueuedGunCars && Base->GetCarts()->GetCartCount() == 1;
		const bool bIsAnyInHall = Traffic->GetDrivers().ContainsByPredicate(
			[](const FShieldRailDriver& Driver) { return Driver.bIsLeavingShed; });
		if (not bAreAllThere || bIsAnyInHall || not FindHeadquarters()->GetTrainerComponent()->GetIsQueueEmpty())
		{
			return;
		}
		// The harvester may have brought something in between, so less may be missing, but never more.
		const int32 Paid = M_CarMoneyBefore - GetCarMoney();
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER cars out after=%.0f paid=%d price=%d"),
		       GetWorld()->GetTimeSeconds() - M_StepStartedAt, Paid, M_CarPrice);
		if (Paid <= 0 || Paid > M_CarPrice)
		{
			Finish(false, TEXT("the queued cars cost something else than their price"));
			return;
		}
		bM_AreCarsOut = true;
		// The next steps are about the crane and one gun.
		bool bIsFirstGun = true;
		for (const FShieldRailDriver& Driver : TArray<FShieldRailDriver>(Traffic->GetDrivers()))
		{
			const EShieldRailCarKind Kind = Driver.Car->GetKind();
			const bool bIsSpare = Kind == EShieldRailCarKind::Cart || (Kind == EShieldRailCarKind::Gun && not bIsFirstGun);
			bIsFirstGun &= Kind != EShieldRailCarKind::Gun;
			if (bIsSpare)
			{
				Driver.Car->GetTurret()->TakeDamage(1.0e7f, FDamageEvent(), nullptr, nullptr);
			}
		}
		return;
	}
	if (Traffic->GetGunCarCount() == 1 && Base->GetCarts()->GetCartCount() == 0)
	{
		EnterStep(EStep::LayTrack);
	}
}

void UShieldRailPlayerTestSubsystem::LayTrack()
{
	FillStorage();
	bool bIsLocked = false;
	GetMenu()->MapTest_ClickTrainingOption(
		FindHeadquarters()->GetTrainerComponent(),
		ShieldRailPlayerTest::MakeOption(EBuildingExpansionType::BTX_RusRailTrack), bIsLocked);
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	const FVector HQ = FindHeadquarters()->GetActorLocation();
	bool bIsLaid = false;
	int32 LooseCount = 0;
	for (int32 Direction = 0; Direction < ShieldRailPlayerTest::PlateDirections && not bIsLaid; ++Direction)
	{
		const FRotator Turn(0.0, 360.0 / ShieldRailPlayerTest::PlateDirections * Direction, 0.0);
		const FVector Far = HQ + Turn.RotateVector(FVector(12000.0, 0.0, 0.0));
		if (TryLayTrack(*Placement, Far, Far + Turn.RotateVector(FVector(0.0, 3000.0, 0.0))))
		{
			const FShieldRailTrackPlan& Plan = Placement->MapTest_GetTrackPlan();
			if (not Plan.StartJoin.GetIsJoined() && not Plan.EndJoin.GetIsJoined())
			{
				Finish(false, TEXT("track that leads nowhere was sold"));
				return;
			}
		}
		LooseCount += Placement->MapTest_GetTrackPlan().GetIsAllowed() ? 1 : 0;
		const FVector End = HQ + Turn.RotateVector(FVector(7500.0, 0.0, 0.0));
		bIsLaid = TryLayTrack(*Placement, FindOnTrack(End), End);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER loose tracks refused=%d laid=%d"), LooseCount, bIsLaid ? 1 : 0);
	Placement->MapTest_SetCursorOverride({});
	GetPlayer()->StopShieldRailPlacement();
	if (not bIsLaid)
	{
		Finish(false, TEXT("no track could be laid"));
		return;
	}
	EnterStep(EStep::BuyPassing);
}

void UShieldRailPlayerTestSubsystem::BuyPassing()
{
	FillStorage();
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	int32 BoughtCount = 0;
	for (const EBuildingExpansionType Type :
	     {EBuildingExpansionType::BTX_RusRailPassingBay, EBuildingExpansionType::BTX_RusRailSiding})
	{
		bool bIsLocked = false;
		GetMenu()->MapTest_ClickTrainingOption(
			FindHeadquarters()->GetTrainerComponent(), ShieldRailPlayerTest::MakeOption(Type), bIsLocked);
		const TArray<FShieldRailStretch> Stretches = FindBase()->GetState().GetNetwork().GetStretches();
		const int32 TrackCount = FindBase()->GetState().GetNetwork().GetTracks().Num();
		bool bIsBought = false;
		for (int32 Index = 0; Index < Stretches.Num() && not bIsBought; ++Index)
		{
			const FShieldRailCurve& Curve = Stretches[Index].Curve;
			const FVector Spot = Curve.GetLocation(Curve.GetLength() * 0.5);
			if (Placement->GetIsPlacing() && Placement->MapTest_GetFitsAt(Spot))
			{
				(void)Placement->OnPrimaryClick(Spot);
				bIsBought = FindBase()->GetState().GetNetwork().GetTracks().Num() == TrackCount + 1;
				M_PassingPlace = Spot;
			}
		}
		FShieldRailPassingRequest Request;
		Request.Kind = ShieldRailDepot::GetPassingKind(Type);
		for (const FShieldRailStretch& Stretch : Stretches)
		{
			Request.Point = Stretch.Curve.GetPoint(Stretch.Curve.GetLength() * 0.5);
			const FShieldRailTrackPlan Plan = FindBase()->PlanPassing(Request);
			const FVector2D FailedAt = Plan.Failures.IsEmpty() || Plan.Curve.GetLength() <= 0.0
				? Request.Point : Plan.Curve.GetPoint(Plan.Failures[0].StartDistance);
			UE_CLOG(not bIsBought, LogTemp, Display,
			        TEXT("RTS_SHIELD_RAIL_PLAYER no passing at=%s length=%.0f refusal=%d by=%s"),
			        *Request.Point.ToString(), Stretch.Curve.GetLength(), static_cast<int32>(Plan.Refusal),
			        *ShieldRailObstacles::GetNameAt(*GetWorld(), FailedAt));
		}
		BoughtCount += bIsBought ? 1 : 0;
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER passing kind=%d bought=%d at=%s"), static_cast<int32>(Type),
		       bIsBought ? 1 : 0, *M_PassingPlace.ToCompactString());
		Placement->MapTest_SetCursorOverride({});
		GetPlayer()->StopShieldRailPlacement();
	}
	if (BoughtCount == 0)
	{
		Finish(false, TEXT("no passing track fits anywhere"));
		return;
	}
	EnterStep(EStep::PassCars);
}

void UShieldRailPlayerTestSubsystem::PassCars()
{
	constexpr double FarEnough = 3500.0;
	UShieldRailTrafficComponent* Traffic = FindBase()->GetTraffic();
	const TArray<FShieldRailDriver>& Drivers = Traffic->GetDrivers();
	const bool bIsAllBuilt = not FindBase()->GetState().GetNetwork().GetTracks().ContainsByPredicate(
		[](const FShieldRailTrack& Track) { return not Track.bIsBuilt; });
	const bool bHasTwo = Drivers.Num() >= 2 && not Drivers[0].bIsLeavingShed && not Drivers[1].bIsLeavingShed;
	if (not bIsAllBuilt || not bHasTwo)
	{
		return;
	}
	AShieldRailCar& First = *Drivers[0].Car;
	AShieldRailCar& Second = *Drivers[1].Car;
	const FVector FirstLocation = First.GetActorLocation();
	const FVector SecondLocation = Second.GetActorLocation();
	const double Gap = FVector::Dist2D(FirstLocation, SecondLocation);
	if (bM_AreCarsSent)
	{
		M_SmallestCarGap = FMath::Min(M_SmallestCarGap, Gap);
		if (First.GetIsDriving() || Second.GetIsDriving() || Drivers[0].bIsWaiting || Drivers[1].bIsWaiting)
		{
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER cars passed waits=%d through=%d smallest_gap=%.0f"),
		       Traffic->GetWaitCount(), Traffic->GetDroveThroughCount(), M_SmallestCarGap);
		if (Traffic->GetDroveThroughCount() > 0 || Traffic->GetWaitCount() == 0)
		{
			Finish(false, TEXT("the cars did not wait for each other"));
			return;
		}
		Traffic->ReleaseCar(First);
		Traffic->ReleaseCar(Second);
		// Before the explosion: that leaves a car behind a cut.
		EnterStep(EStep::WatchBayCrane);
		return;
	}
	if (First.GetIsDriving() || Second.GetIsDriving())
	{
		return;
	}
	if (Gap > FarEnough)
	{
		bM_AreCarsSent = Traffic->OrderCar(First, SecondLocation) && Traffic->OrderCar(Second, FirstLocation);
		return;
	}
	// First as far apart as the track goes.
	const FShieldRailNetwork& Network = FindBase()->GetState().GetNetwork();
	FVector Farthest = FirstLocation;
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, FarEnough))
	{
		const FVector Location = ShieldRailTravel::GetLocation(Network, Spot);
		Farthest = FVector::Dist2D(Location, SecondLocation) > FVector::Dist2D(Farthest, SecondLocation) ? Location : Farthest;
	}
	Traffic->OrderCar(Second, SecondLocation);
	Traffic->OrderCar(First, Farthest);
}

bool UShieldRailPlayerTestSubsystem::TryLayTrack(
	UShieldRailPlacementComponent& Placement, const FVector& Start, const FVector& End) const
{
	const int32 TrackBefore = FindBase()->GetState().GetNetwork().GetTracks().Num();
	for (const FVector& Spot : {Start, End, End})
	{
		Placement.MapTest_SetCursorOverride(Spot);
		(void)Placement.OnPrimaryClick(Spot);
	}
	const bool bIsLaid = FindBase()->GetState().GetNetwork().GetTracks().Num() > TrackBefore;
	while (not bIsLaid && Placement.TryTakeBackPoint())
	{
	}
	return bIsLaid;
}

FVector UShieldRailPlayerTestSubsystem::FindOnTrack(const FVector& Point) const
{
	FVector Nearest = Point;
	double SmallestGap = TNumericLimits<double>::Max();
	for (const FShieldRailStretch& Stretch : FindBase()->GetState().GetNetwork().GetStretches())
	{
		double Gap = 0.0;
		const double Distance = Stretch.Curve.GetNearestDistance(FVector2D(Point), Gap);
		if (Gap < SmallestGap)
		{
			SmallestGap = Gap;
			Nearest = FVector(Stretch.Curve.GetPoint(Distance), Point.Z);
		}
	}
	return Nearest;
}

void UShieldRailPlayerTestSubsystem::CutTrack()
{
	const AShieldRailBase* Base = FindBase();
	if (not Base->GetHasSupply(M_PlateRegionId))
	{
		// Its link is still being laid.
		return;
	}
	const FShieldRailNetwork& Network = Base->GetState().GetNetwork();
	for (const FShieldRailTrack& Track : Network.GetTracks())
	{
		const int32 Middle = Track.GetSectionCount() / 2;
		if (not Network.GetRegionsThatLoseHQ(Track.Id, Middle).Contains(M_PlateRegionId))
		{
			continue;
		}
		M_Cut = {Track.Id, Middle};
		BlastTrack(M_Cut);
		EnterStep(EStep::RepairTrack);
		return;
	}
	Finish(true, TEXT("the plate has two routes, so one cut does not reach it"));
}

void UShieldRailPlayerTestSubsystem::BlastTrack(const FShieldRailSectionId& Section) const
{
	constexpr float Radius = 250.f;
	constexpr float Damage = 5000.f;
	AActor* Enemy = nullptr;
	for (TActorIterator<ASkirmishEnemyController> Controller(GetWorld()); Controller; ++Controller)
	{
		Enemy = *Controller;
	}
	FRTS_AOE::DealDamageInRadiusAsync(Enemy, FindBase()->GetState().GetSectionLocation(Section), Radius, Damage, 1.f,
	                                  ERTSDamageType::Kinetic, FAoeInstigator::HostilesOf(RTSPlayers::FirstAIPlayer),
	                                  EShieldDamageSource::AreaOfEffect);
}

void UShieldRailPlayerTestSubsystem::RepairTrack()
{
	const AShieldRailBase* Base = FindBase();
	if (Base->GetHasSupply(M_PlateRegionId) || Base->GetState().GetCuts().IsEmpty())
	{
		return;
	}
	const FShieldRailSectionId Cut = Base->GetState().GetCuts()[0].Section;
	if (not Base->GetCanRepair(Cut))
	{
		return;
	}
	FillStorage();
	const UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	const int32 MetalBefore = Resources->GetResourceAmount(ERTSResourceType::Resource_Metal);
	UShieldRailBaseControls* Controls = GetPlayer()->FindComponentByClass<UShieldRailBaseControls>();
	const bool bIsTaken = IsValid(Controls) && Controls->TryRepair(Base->GetState().GetSectionLocation(Cut));
	if (not bIsTaken || Resources->GetResourceAmount(ERTSResourceType::Resource_Metal) >= MetalBefore)
	{
		Finish(false, TEXT("the click repaired nothing"));
		return;
	}
	EnterStep(EStep::WaitForRepair);
}

void UShieldRailPlayerTestSubsystem::SellPlate()
{
	const AShieldRailBase* Base = FindBase();
	const int32 Before = Base->GetState().GetPlatforms().Num();
	const FShieldRailPlatform* Plate = Base->GetState().GetPlatforms().FindByPredicate(
		[this](const FShieldRailPlatform& Platform) { return Platform.Region.Id == M_PlateRegionId; });
	UShieldRailBaseControls* Controls = GetPlayer()->FindComponentByClass<UShieldRailBaseControls>();
	if (Plate != nullptr)
	{
		Controls->TrySellPlate(FVector(Plate->Region.Centre, Plate->TopHeight));
	}
	const bool bIsSold = Base->GetState().GetPlatforms().Num() == Before - 1;
	if (not bIsSold)
	{
		Finish(false, TEXT("the plate was not sold"));
		return;
	}
	EnterStep(EStep::LoseHQ);
}

bool UShieldRailPlayerTestSubsystem::GetIsFirstTrackKeptFree() const
{
	const FShieldRailBaseState& State = FindBase()->GetState();
	if (State.GetNetwork().GetTracks().IsEmpty())
	{
		return false;
	}
	const FTransform OnTrack(State.GetSectionLocation({State.GetNetwork().GetTracks()[0].Id, 0}));
	return FShieldRailTrackMask::GetIsSiteOnTrack(GetWorld(), OnTrack, FVector2D(100.0));
}

void UShieldRailPlayerTestSubsystem::LoseHQ()
{
	// The match of the bays builds no depots, so it has no tracks.
	const bool bHasTracks = not FParse::Param(FCommandLine::Get(), TEXT("ShieldRailBays"));
	if (bHasTracks && not GetIsFirstTrackKeptFree())
	{
		Finish(false, TEXT("a defense fits on the rails"));
		return;
	}
	constexpr float FatalDamage = 1000000.f;
	FindHeadquarters()->TakeDamage(
		FatalDamage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
	EnterStep(EStep::CheckLostHQ);
}

void UShieldRailPlayerTestSubsystem::CheckLostHQ()
{
	const AShieldRailBase* Base = FindBase();
	const bool bNeedsCuts = not FParse::Param(FCommandLine::Get(), TEXT("ShieldRailBays"));
	const bool bIsLost = IsValid(Base) && Base->GetState().GetIsHQLost() &&
		(not bNeedsCuts || not Base->GetState().GetCuts().IsEmpty()) && GetAreBaysLost();
	if (not bIsLost)
	{
		// The step limit ends the test when it never happens.
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER lost HQ, cut sections=%d"), Base->GetState().GetCuts().Num());
	if (FParse::Param(FCommandLine::Get(), TEXT("ShieldRailBays")))
	{
		Finish(true, TEXT("bays bought, used and lost with the HQ; the hatch fired"));
		return;
	}
	Finish(bM_WasPathShown, bM_WasPathShown ? TEXT("every step") : TEXT("no path of a car was shown"));
}

void UShieldRailPlayerTestSubsystem::Finish(const bool bHasPassed, const FString& Reason)
{
	bM_Finished = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER RESULT %s %s"), bHasPassed ? TEXT("PASS") : TEXT("FAIL"),
	       *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bHasPassed ? 0 : 1);
}
#endif
