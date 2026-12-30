// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMagazineTestSubsystem.h"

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

#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailMagazineComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailMagazineWreck.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailShellCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailShellReceiver.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailAmmoComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailShed.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishLobbyTestLaunch.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/BehaviourAbilityTypes/BehaviourAbilityTypes.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"
#include "ShieldRailMagazineCheck.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailMagazineTest, Log, All);

namespace ShieldRailMagazineTest
{
	constexpr int32 Player = 1;
	constexpr double StartSeconds = 3.0;
	// Real seconds.
	constexpr double LobbySeconds = 6.0;
	constexpr double StepLimit = 700.0;
	constexpr float FastTime = 3.f;
	// Real seconds.
	constexpr double SettleSeconds = 4.0;
	constexpr double AfterSeconds = 1.0;
	constexpr float NoTime = 0.0001f;

	enum EView : int32
	{
		GameNear,
		GameFar,
		LowFront,
		LowSide,
		OverHatch
	};

	struct FCameraPlace
	{
		FVector From;
		FVector To;
	};

	/** In the axes of the magazine. */
	FCameraPlace GetCameraPlace(const int32 View)
	{
		switch (View)
		{
		case LowFront:
			return {FVector(-2000.0, 1150.0, 420.0), FVector(-300.0, -500.0, 230.0)};
		case LowSide:
			return {FVector(1900.0, -2900.0, 420.0), FVector(-400.0, -900.0, 260.0)};
		default:
			return {FVector(-1500.0, -300.0, 1500.0), FVector(-900.0, -1150.0, 200.0)};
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
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailMagazineShots="), Folder);
		return Folder;
	}
}
#endif

bool UShieldRailMagazineTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("ShieldRailMagazineValidate"));
#else
	return false;
#endif
}

TStatId UShieldRailMagazineTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailMagazineTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailMagazineTestSubsystem::Tick(float DeltaSeconds)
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
	KeepAlive();
	if (HoldForPicture())
	{
		return;
	}
	if (GetStepSeconds() > ShieldRailMagazineTest::StepLimit)
	{
		Check(false, FString::Printf(TEXT("step %d ends in time"), static_cast<int32>(M_Step)));
		Finish();
		return;
	}
	CheckPose();
	DoStep();
#endif
}

#if RTS_WITH_MAP_TESTS
void UShieldRailMagazineTestSubsystem::DoStep()
{
	switch (M_Step)
	{
	case EStep::Start:
		if (GetStepSeconds() >= ShieldRailMagazineTest::StartSeconds)
		{
			FindHeadquarters();
		}
		return;
	case EStep::UnfoldHQ:
		WaitForHeadquarters();
		return;
	case EStep::BuyBarracks:
		BuyAndWait(EBuildingExpansionType::BTX_RusBarracks, EStep::BuyFactory);
		return;
	case EStep::BuyFactory:
		BuyAndWait(EBuildingExpansionType::BTX_RusFactory, EStep::BuyMagazine);
		return;
	case EStep::BuyMagazine:
		WatchMagazineStand();
		return;
	case EStep::BuyGunCar:
		BuyGunCar();
		return;
	case EStep::BuyCart:
		BuyCart();
		return;
	case EStep::FirstLoad:
		WatchFirstLoad();
		return;
	case EStep::Delivery:
		WatchDelivery();
		return;
	case EStep::Salvo:
		WatchSalvo();
		return;
	case EStep::SecondLoad:
		WatchSecondLoad();
		return;
	case EStep::BrokenOff:
		WatchBrokenOff();
		return;
	case EStep::Resumed:
		WatchResumed();
		return;
	case EStep::BuyCannon:
		BuyAndWait(EBuildingExpansionType::BTX_RusRailB4Mound, EStep::CannonDelivery);
		return;
	case EStep::CannonDelivery:
		WatchCannonDelivery();
		return;
	case EStep::LastLoad:
		WatchLastLoad();
		return;
	case EStep::BlownUp:
		WatchBlownUp();
		return;
	default:
		return;
	}
}

double UShieldRailMagazineTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UShieldRailMagazineTestSubsystem::EnterStep(const EStep Step)
{
	UE_LOG(LogShieldRailMagazineTest, Display, TEXT("RTS_SHIELD_RAIL_MAGAZINE step %d ended after %.1f s"),
	       static_cast<int32>(M_Step), GetStepSeconds());
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
	bM_HasBought = false;
	M_BuyTry = 0;
}

void UShieldRailMagazineTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	UE_LOG(LogShieldRailMagazineTest, Display, TEXT("RTS_SHIELD_RAIL_MAGAZINE %s %s"),
	       bIsRight ? TEXT("ok") : TEXT("FAULT"), *What);
}

void UShieldRailMagazineTestSubsystem::Finish()
{
	EnterStep(EStep::Done);
	UE_LOG(LogShieldRailMagazineTest, Display, TEXT("RTS_SHIELD_RAIL_MAGAZINE RESULT %s faults=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount);
	FPlatformMisc::RequestExit(false, TEXT("ShieldRailMagazineValidate"));
}

ACPPController* UShieldRailMagazineTestSubsystem::GetPlayer() const
{
	return Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
}

AShieldRailBase* UShieldRailMagazineTestSubsystem::GetBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), ShieldRailMagazineTest::Player);
}

UShieldRailShellCartComponent* UShieldRailMagazineTestSubsystem::GetCarts() const
{
	return UShieldRailShellCartComponent::FindOrAdd(*GetBase());
}

const FShieldRailShellCart* UShieldRailMagazineTestSubsystem::GetCart() const
{
	const TArray<FShieldRailShellCart>& Carts = GetCarts()->GetCarts();
	return Carts.IsEmpty() ? nullptr : &Carts[0];
}

ABuildingExpansion* UShieldRailMagazineTestSubsystem::FindBuilding(const EBuildingExpansionType Type) const
{
	const FShieldRailTenant* Tenant = GetBase()->GetTenants().FindByPredicate([Type](const FShieldRailTenant& Other)
	{
		return Other.Type == Type;
	});
	return Tenant == nullptr ? nullptr : Cast<ABuildingExpansion>(Tenant->Building.Get());
}

UWeaponState* UShieldRailMagazineTestSubsystem::GetWeapon() const
{
	AStandaloneTurret* Turret = M_Gun.IsValid() ? Cast<AStandaloneTurret>(M_Gun->GetOwner()) : nullptr;
	const TArray<UWeaponState*> Weapons = IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>();
	return Weapons.IsEmpty() ? nullptr : Weapons[0];
}

bool UShieldRailMagazineTestSubsystem::GetIsPutAway() const
{
	const FShieldRailMagazinePose& Pose = M_Magazine->GetPose();
	const double Highest = M_Magazine->GetRig().GetHighestSinkingPart();
	const bool bIsUnder = Highest > 0.0 && Highest < ShieldRailMagazineLayout::LeafBottom;
	return M_Magazine->GetIsClosed() && not Pose.bIsHolding && bIsUnder;
}

void UShieldRailMagazineTestSubsystem::StartGame() const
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

void UShieldRailMagazineTestSubsystem::LaunchLobbySetup()
{
	const USkirmishMapDefinition* Definition =
		SkirmishLobbyTestLaunch::FindMapDefinition(ShieldRailMagazineTest::GetMapName());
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

bool UShieldRailMagazineTestSubsystem::GetIsInMatch()
{
	const double Now = FPlatformTime::Seconds();
	M_FirstTick = M_FirstTick == 0.0 ? Now : M_FirstTick;
	if (Now - M_FirstTick < ShieldRailMagazineTest::LobbySeconds)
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

void UShieldRailMagazineTestSubsystem::FindHeadquarters()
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

void UShieldRailMagazineTestSubsystem::KeepAlive() const
{
	// The enemy attacks at its own time, and the test is not about that.
	TArray<const AActor*> Units = {M_Headquarters.Get(), M_Magazine.IsValid() ? M_Magazine->GetOwner() : nullptr, M_Cannon.Get()};
	for (TActorIterator<AStandaloneTurret> Turret(GetWorld()); Turret; ++Turret)
	{
		const URTSComponent* Rts = Turret->FindComponentByClass<URTSComponent>();
		if (IsValid(Rts) && Rts->GetOwningPlayer() == ShieldRailMagazineTest::Player)
		{
			Units.Add(*Turret);
		}
	}
	for (const AActor* Unit : Units)
	{
		UHealthComponent* Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			Health->SetCurrentHealth(Health->GetMaxHealth());
		}
	}
}

void UShieldRailMagazineTestSubsystem::WaitForHeadquarters()
{
	if (ANomadicVehicle* Headquarters = M_Headquarters.Get())
	{
		// Without graphics its animations never end by themselves.
		Headquarters->ShippingTest_ForceFinishConversionToBuilding();
	}
	const AShieldRailBase* Base = GetBase();
	if (IsValid(Base) && Base->GetHasHeadquarters() && GetStepSeconds() > 3.0)
	{
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), ShieldRailMagazineTest::FastTime);
		EnterStep(EStep::BuyBarracks);
	}
}

void UShieldRailMagazineTestSubsystem::FillStorage() const
{
	UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		Resources->AddResource(Resource, Resources->GetResourceStorage(Resource) - Resources->GetResourceAmount(Resource));
	}
}

void UShieldRailMagazineTestSubsystem::ClickMenu(const EBuildingExpansionType Type) const
{
	const UMainGameUI* GameUI = GetPlayer()->GetMainMenuUI();
	UTrainingMenuManager* Menu = IsValid(GameUI) ? GameUI->GetTrainingMenuManager() : nullptr;
	if (not IsValid(Menu))
	{
		return;
	}
	FillStorage();
	bool bIsLocked = false;
	Menu->MapTest_ClickTrainingOption(
		M_Headquarters->GetTrainerComponent(),
		FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type)), bIsLocked);
}

bool UShieldRailMagazineTestSubsystem::TryBuyPlate(const EBuildingExpansionType Type)
{
	constexpr int32 DirectionCount = 12;
	ClickMenu(Type);
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	if (not IsValid(Placement) || not Placement->GetIsPlacing())
	{
		return false;
	}
	// One ring of places in a frame, because a plan takes time; after the last ring again, between the places of before.
	constexpr double Distances[] = {4500.0, 5500.0, 6500.0, 8000.0, 9500.0, 11000.0, 12500.0};
	const int32 Round = M_BuyTry / UE_ARRAY_COUNT(Distances);
	const double Distance = Distances[M_BuyTry % UE_ARRAY_COUNT(Distances)] + 300.0 * (Round % 3);
	const double FirstYaw = 11.0 * Round;
	++M_BuyTry;
	bool bIsBought = false;
	TMap<FString, int32> Refusals;
	for (int32 Direction = 0; Direction < DirectionCount && not bIsBought; ++Direction)
	{
		const FVector Spot = M_Headquarters->GetActorLocation() +
			FRotator(0.0, FirstYaw + 360.0 / DirectionCount * Direction, 0.0).RotateVector(FVector(Distance, 0.0, 0.0));
		Placement->MapTest_SetCursorOverride(Spot);
		bIsBought = Placement->OnPrimaryClick(Spot);
		++Refusals.FindOrAdd(StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(
			static_cast<int64>(Placement->MapTest_GetPlatePlan().Purchase.Refusal)));
	}
	if (not bIsBought)
	{
		const FString Counts = FString::JoinBy(Refusals, TEXT(" "), [](const TPair<FString, int32>& Pair)
		{
			return FString::Printf(TEXT("%s=%d"), *Pair.Key, Pair.Value);
		});
		UE_LOG(LogShieldRailMagazineTest, Display, TEXT("RTS_SHIELD_RAIL_MAGAZINE no place type=%d distance=%.0f %s"),
		       static_cast<int32>(Type), Distance, *Counts);
	}
	Placement->MapTest_SetCursorOverride({});
	GetPlayer()->StopShieldRailPlacement();
	return bIsBought;
}

void UShieldRailMagazineTestSubsystem::BuyAndWait(const EBuildingExpansionType Type, const EStep Next)
{
	if (not bM_HasBought)
	{
		bM_HasBought = TryBuyPlate(Type);
		return;
	}
	ABuildingExpansion* Building = FindBuilding(Type);
	if (RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding() && GetStepSeconds() > 5.0)
	{
		EnterStep(Next);
	}
}

void UShieldRailMagazineTestSubsystem::CheckMaterials(const AActor& Building)
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Building);
	bool bIsFound = false;
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		const UStaticMesh* Asset = Mesh->GetStaticMesh();
		if (not IsValid(Asset) ||
			not (Asset->GetName() == TEXT("SM_RailMag_Bunker") || Asset->GetName() == TEXT("SM_RailMag_Closed")))
		{
			continue;
		}
		bIsFound = true;
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			const FString Worn = GetNameSafe(Mesh->GetMaterial(Slot));
			Check(Mesh->GetMaterial(Slot) == Asset->GetMaterial(Slot), FString::Printf(
				      TEXT("%s wears its own material in slot %d: %s"), *Asset->GetName(), Slot, *Worn));
		}
	}
	Check(bIsFound, TEXT("the bunker has its mesh"));
}

void UShieldRailMagazineTestSubsystem::WatchMagazineStand()
{
	if (not bM_HasBought)
	{
		bM_HasBought = TryBuyPlate(EBuildingExpansionType::BTX_RusRailMagazine);
		return;
	}
	const ABuildingExpansion* Building = FindBuilding(EBuildingExpansionType::BTX_RusRailMagazine);
	M_Magazine = IsValid(Building) ? Building->FindComponentByClass<UShieldRailMagazineComponent>() : nullptr;
	if (not M_Magazine.IsValid() || not M_Magazine->GetCanWork() || not M_Magazine->GetRig().GetIsMade())
	{
		return;
	}
	Check(GetIsPutAway(), TEXT("a new magazine is shut"));
	M_MagazinePlace = FTransform(Building->GetActorRotation(), Building->GetActorLocation());
	const UHealthComponent* Health = Building->FindComponentByClass<UHealthComponent>();
	Check(IsValid(Health) && Health->GetMaxHealth() > 1000.f, FString::Printf(
		      TEXT("it has the health of its data: %.0f"), IsValid(Health) ? Health->GetMaxHealth() : 0.f));
	CheckMaterials(*Building);
	Shoot(TEXT("1_closed"), {ShieldRailMagazineTest::GameNear, ShieldRailMagazineTest::GameFar,
	                         ShieldRailMagazineTest::LowFront, ShieldRailMagazineTest::LowSide,
	                         ShieldRailMagazineTest::OverHatch});
	EnterStep(EStep::BuyGunCar);
}

void UShieldRailMagazineTestSubsystem::BuyGunCar()
{
	const UShieldRailTrafficComponent* Traffic = GetBase()->GetTraffic();
	if (Traffic->GetGunCarCount() == 0)
	{
		if (M_Headquarters->GetTrainerComponent()->GetIsQueueEmpty())
		{
			ClickMenu(EBuildingExpansionType::BTX_RusRailGunCar50MM);
		}
		return;
	}
	EnterStep(EStep::BuyCart);
}

void UShieldRailMagazineTestSubsystem::BuyCart()
{
	if (GetCarts()->GetCartCount() == 0)
	{
		if (M_Headquarters->GetTrainerComponent()->GetIsQueueEmpty())
		{
			ClickMenu(EBuildingExpansionType::BTX_RusRailShellCart);
		}
		return;
	}
	Check(GetIsPutAway(), TEXT("it stays shut while the cart is far"));
	EnterStep(EStep::FirstLoad);
}

void UShieldRailMagazineTestSubsystem::WatchFirstLoad()
{
	using namespace ShieldRailMagazineTest;
	const FShieldRailMagazinePose& Pose = M_Magazine->GetPose();
	if (not M_Magazine->GetIsClosed() && not bM_HasOpened)
	{
		bM_HasOpened = true;
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	}
	if (Pose.Pit > 0.4 && Pose.Pit < 1.0)
	{
		Shoot(TEXT("2_hatches"), {GameNear, LowSide, OverHatch});
	}
	if (Pose.Mast > 0.3 && Pose.Mast < 0.8)
	{
		Shoot(TEXT("3_rising"), {GameNear, LowFront, OverHatch});
	}
	const FShieldRailShellCart* Cart = GetCart();
	if (Cart == nullptr)
	{
		Check(false, TEXT("the cart is still there"));
		Finish();
		return;
	}
	if (Cart->Trays == 1 && Pose.bIsHolding && Pose.Hook >= Pose.GetTravelHook() - 1.0)
	{
		Shoot(TEXT("4_loading"), {GameNear, LowFront, LowSide, OverHatch});
	}
	if (Cart->Trays < ShieldRailMagazineLayout::TraysPerCart)
	{
		return;
	}
	Check(bM_HasOpened, TEXT("it opened for the cart"));
	Shoot(TEXT("5_full"), {GameNear});
	// The next load is of another kind; this one stays as it is.
	ICommands* Commands = Cast<ICommands>(M_Magazine->GetOwner());
	Check(Commands != nullptr && Commands->ActivateBehaviourAbility(EBehaviourAbilityType::RailShellsRadixite, true) ==
	      ECommandQueueError::NoError, TEXT("the Radixite button can be used"));
	EnterStep(EStep::Delivery);
}

void UShieldRailMagazineTestSubsystem::WatchClosedAgain()
{
	if (bM_HasClosedAgain || not M_Magazine->GetIsClosed())
	{
		return;
	}
	bM_HasClosedAgain = true;
	Check(GetIsPutAway(), FString::Printf(TEXT("shut again after the load: highest part %.0f, hatches from %.0f"),
	                                      M_Magazine->GetRig().GetHighestSinkingPart(), ShieldRailMagazineLayout::LeafBottom));
	Shoot(TEXT("6b_closed_again"), {ShieldRailMagazineTest::GameNear, ShieldRailMagazineTest::LowFront,
	                                ShieldRailMagazineTest::LowSide, ShieldRailMagazineTest::OverHatch});
}

void UShieldRailMagazineTestSubsystem::WatchDelivery()
{
	WatchClosedAgain();
	const FShieldRailMagazinePose& Pose = M_Magazine->GetPose();
	if (Pose.Mast > 0.2 && Pose.Mast < 0.7)
	{
		Shoot(TEXT("6_closing"), {ShieldRailMagazineTest::GameNear, ShieldRailMagazineTest::LowFront});
	}
	const FShieldRailShellCart* Cart = GetCart();
	if (Cart != nullptr && Cart->Gun.IsValid() && not M_Gun.IsValid())
	{
		M_Gun = Cart->Gun;
		if (GetWeapon() == nullptr)
		{
			Check(false, TEXT("the gun of the cart has a weapon"));
			Finish();
			return;
		}
		M_UsualDamage = GetWeapon()->GetRawWeaponData().BaseDamage;
		M_UsualShell = static_cast<uint8>(GetWeapon()->GetRawWeaponData().ShellType);
		Check(Cart->Kind == EShieldRailShellKind::ArmourPiercing, TEXT("a loaded cart delivers what it has"));
		Check(M_Magazine->GetKind() == EShieldRailShellKind::Radixite, TEXT("the button chose the next kind"));
	}
	if (Cart != nullptr && Cart->Step == EShieldRailShellCartStep::Unloading)
	{
		Shoot(TEXT("7_at_gun"), {});
	}
	if (Cart == nullptr || GetWeapon() == nullptr || not M_Gun->GetIsLoaded())
	{
		return;
	}
	const UWeaponState* Weapon = GetWeapon();
	Check(Weapon->GetRawWeaponData().ShellType == EWeaponShellType::Shell_APCR, TEXT("the gun has the stronger shells"));
	Check(Weapon->GetRawWeaponData().BaseDamage > M_UsualDamage, TEXT("they do more damage"));
	Check(Cart->Trays == 0, TEXT("the cart is empty"));
	Check(bM_HasClosedAgain, TEXT("the magazine shut while the cart was away"));
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), ShieldRailMagazineTest::FastTime);
	M_ShotCount = M_Gun->GetShotsLeft();
	EnterStep(EStep::Salvo);
}

void UShieldRailMagazineTestSubsystem::WatchSalvo()
{
	UWeaponState* Weapon = GetWeapon();
	if (Weapon == nullptr)
	{
		Check(false, TEXT("the gun is still there"));
		Finish();
		return;
	}
	if (M_Gun->GetIsLoaded())
	{
		const AActor* Turret = M_Gun->GetOwner();
		Weapon->Fire(Turret->GetActorLocation() + Turret->GetActorForwardVector() * 6000.0);
		return;
	}
	Check(M_ShotCount > 0, FString::Printf(TEXT("the salvo had %d shots"), M_ShotCount));
	Check(static_cast<uint8>(Weapon->GetRawWeaponData().ShellType) == M_UsualShell &&
	      FMath::IsNearlyEqual(Weapon->GetRawWeaponData().BaseDamage, M_UsualDamage, 0.1f),
	      TEXT("after it the gun is as before"));
	EnterStep(EStep::SecondLoad);
}

void UShieldRailMagazineTestSubsystem::WatchSecondLoad()
{
	const FShieldRailShellCart* Cart = GetCart();
	if (Cart == nullptr || Cart->Trays < 1 || Cart->Step != EShieldRailShellCartStep::Loading ||
		not M_Magazine->GetPose().bIsHolding)
	{
		return;
	}
	Check(Cart->Kind == EShieldRailShellKind::Radixite, TEXT("the new load is of the new kind"));
	M_Magazine->GetOwner()->FindComponentByClass<UShieldRailSupplyComponent>()->SetHasSupply(false);
	EnterStep(EStep::BrokenOff);
}

void UShieldRailMagazineTestSubsystem::WatchBrokenOff()
{
	constexpr double LongestClosing = 15.0;
	if (GetStepSeconds() < LongestClosing)
	{
		return;
	}
	Check(GetIsPutAway(), TEXT("cut off in the middle of a load it put everything away and shut"));
	M_Magazine->GetOwner()->FindComponentByClass<UShieldRailSupplyComponent>()->SetHasSupply(true);
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	EnterStep(EStep::Resumed);
}

void UShieldRailMagazineTestSubsystem::WatchResumed()
{
	const FShieldRailShellCart* Cart = GetCart();
	const FShieldRailMagazinePose& Pose = M_Magazine->GetPose();
	if (Cart == nullptr || Cart->Trays < 2 || not Pose.bIsHolding)
	{
		return;
	}
	Check(true, TEXT("with supply it goes on with the same cart"));
	Shoot(TEXT("8_radixite"), {ShieldRailMagazineTest::GameNear, ShieldRailMagazineTest::LowFront});
	if (not M_Pictures.IsEmpty())
	{
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), ShieldRailMagazineTest::FastTime);
	EnterStep(EStep::BuyCannon);
}

void UShieldRailMagazineTestSubsystem::DescribeCannon(const UShieldRailAmmoComponent& Ammo)
{
	constexpr double Every = 10.0;
	const AShieldRailCar* Car = Ammo.GetCar();
	if (GetStepSeconds() < M_NextDescription || not IsValid(Car))
	{
		return;
	}
	M_NextDescription = GetStepSeconds() + Every;
	const FShieldRailBaseState& State = GetBase()->GetState();
	const FVector Place = Ammo.FindPlaceAtGun().Get(M_Cannon->GetActorLocation());
	FShieldRailWay Way;
	const bool bHasRoute = ShieldRailTravel::FindRoute(
		State.GetNetwork(), ShieldRailTravel::FindNearestSpot(State.GetNetwork(), FVector2D(Car->GetActorLocation())),
		ShieldRailTravel::FindNearestSpot(State.GetNetwork(), FVector2D(Place)), Way);
	const AShieldRailShed* Shed = GetBase()->GetShed();
	UE_LOG(LogShieldRailMagazineTest, Display,
	       TEXT("RTS_SHIELD_RAIL_MAGAZINE cannon t=%.0f ammo_step=%d reserved=%d car=%s driving=%d in_hall=%d route=%d cuts=%d shed_open=%d"),
	       GetStepSeconds(), static_cast<int32>(Ammo.GetStep()), Ammo.GetIsReserved() ? 1 : 0,
	       *Car->GetActorLocation().ToCompactString(), Car->GetIsDriving() ? 1 : 0,
	       GetBase()->GetTraffic()->GetIsInHall(*Car) ? 1 : 0, bHasRoute ? 1 : 0, State.GetCuts().Num(),
	       IsValid(Shed) && Shed->GetIsOpen() ? 1 : 0);
	for (TActorIterator<AShieldRailCar> It(GetWorld()); It; ++It)
	{
		const bool bIsWaiting = GetBase()->GetTraffic()->GetIsMakingWay(**It);
		UE_LOG(LogShieldRailMagazineTest, Display, TEXT("RTS_SHIELD_RAIL_MAGAZINE other_car=%s kind=%d at=%s driving=%d makes_way=%d"),
		       *It->GetName(), static_cast<int32>(It->GetKind()), *It->GetActorLocation().ToCompactString(),
		       It->GetIsDriving() ? 1 : 0, bIsWaiting ? 1 : 0);
	}
}

void UShieldRailMagazineTestSubsystem::WatchCannonDelivery()
{
	M_Cannon = FindBuilding(EBuildingExpansionType::BTX_RusRailB4Mound);
	UShieldRailAmmoComponent* Ammo = M_Cannon.IsValid() ? M_Cannon->FindComponentByClass<UShieldRailAmmoComponent>() : nullptr;
	const TArray<UWeaponState*> Weapons = M_Cannon.IsValid() ? M_Cannon->GetAllWeapons() : TArray<UWeaponState*>();
	const UShieldRailShellReceiver* Receiver =
		M_Cannon.IsValid() ? M_Cannon->FindComponentByClass<UShieldRailShellReceiver>() : nullptr;
	if (not IsValid(Ammo) || Weapons.IsEmpty() || not IsValid(Receiver))
	{
		return;
	}
	DescribeCannon(*Ammo);
	UWeaponState* Weapon = Weapons[0];
	const int32 Rounds = Weapon->GetCurrentMagCapacity();
	if (bM_IsCannonLoaded)
	{
		if (Rounds < Weapon->GetRawWeaponData().MagCapacity)
		{
			return;
		}
		Check(Receiver->GetIsLoaded(), TEXT("the reloaded cannon still has the stronger shells"));
		Check(not Ammo->GetIsReserved(), TEXT("its own car may come again"));
		EnterStep(EStep::LastLoad);
		return;
	}
	if (Receiver->GetIsLoaded())
	{
		bM_IsCannonLoaded = true;
		Check(Rounds == 0, TEXT("the cannon was empty when the cart came"));
		Check(Weapon->GetRawWeaponData().ShellType == EWeaponShellType::Shell_Radixite, TEXT("the cannon has Radixite shells"));
		Check(Ammo->GetDeliveryCount() == M_CannonDeliveries + 1, TEXT("only the cart brought them, not its own car"));
		return;
	}
	// A new cannon is full and its own car waits beside it; only after some shots that car leaves and a cart can come.
	if (Rounds > 0)
	{
		Weapon->Fire(M_Cannon->GetActorLocation() + M_Cannon->GetActorForwardVector() * 9000.0);
	}
	if (not Ammo->GetIsReserved())
	{
		M_CannonDeliveries = Ammo->GetDeliveryCount();
		return;
	}
	const FShieldRailShellCart* Cart = GetCart();
	if (Cart != nullptr && Cart->Step == EShieldRailShellCartStep::Unloading)
	{
		Shoot(TEXT("7b_at_cannon"), {INDEX_NONE});
	}
}

void UShieldRailMagazineTestSubsystem::WatchLastLoad()
{
	const FShieldRailShellCart* Cart = GetCart();
	if (Cart == nullptr || Cart->Trays < 2 || not M_Magazine->GetPose().bIsHolding)
	{
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	M_CutsBeforeBlast = GetBase()->GetState().GetCuts();
	M_Magazine->GetOwner()->TakeDamage(1.0e7f, FDamageEvent(), nullptr, nullptr);
	EnterStep(EStep::BlownUp);
}

void UShieldRailMagazineTestSubsystem::WatchBlownUp()
{
	if (GetStepSeconds() > 0.9)
	{
		Shoot(TEXT("9_blast"), {ShieldRailMagazineTest::GameFar});
	}
	if (GetStepSeconds() < 20.0)
	{
		return;
	}
	Shoot(TEXT("10_wreck"), {ShieldRailMagazineTest::GameNear, ShieldRailMagazineTest::LowFront});
	if (not M_Pictures.IsEmpty())
	{
		return;
	}
	int32 WreckCount = 0;
	for (TActorIterator<AShieldRailMagazineWreck> Wreck(GetWorld()); Wreck; ++Wreck)
	{
		++WreckCount;
	}
	Check(WreckCount == 1, TEXT("a wreck is left"));
	Check(GetCarts()->GetCartCount() == 0, TEXT("the cart in it is lost, so another can be bought"));
	bool bIsLoopCut = false;
	for (const FShieldRailCut& Cut : GetBase()->GetState().GetCuts())
	{
		const FShieldRailTrack* Track = GetBase()->GetState().GetNetwork().FindTrack(Cut.Section.TrackId);
		const bool bIsOld = M_CutsBeforeBlast.ContainsByPredicate([&Cut](const FShieldRailCut& Old)
		{
			return Old.Section == Cut.Section;
		});
		// Farther away it was an enemy: the blast reaches 8 m from the shafts.
		const bool bIsNear = FVector::Dist2D(Cut.Location, M_MagazinePlace.GetLocation()) < 3000.0;
		bIsLoopCut |= Track != nullptr && Track->Source != EShieldRailTrackSource::Spur && bIsNear && not bIsOld;
	}
	Check(not bIsLoopCut, TEXT("the explosion cut no track but its own"));
	Finish();
}

void UShieldRailMagazineTestSubsystem::CheckPose()
{
	const TCHAR* Fault = M_Magazine.IsValid() ? ShieldRailMagazineCheck::FindFault(M_Magazine->GetPose()) : nullptr;
	if (Fault != nullptr)
	{
		Check(false, Fault);
		Finish();
	}
}

void UShieldRailMagazineTestSubsystem::Shoot(const FString& Name, const TArray<int32>& Views)
{
	if (ShieldRailMagazineTest::GetFolder().IsEmpty() || M_PicturesDone.Contains(Name))
	{
		return;
	}
	M_PicturesDone.Add(Name);
	for (const int32 View : Views)
	{
		M_Pictures.Emplace(Name, View);
	}
	if (Name == TEXT("7_at_gun"))
	{
		M_Pictures.Emplace(Name, INDEX_NONE);
	}
}

bool UShieldRailMagazineTestSubsystem::HoldForPicture()
{
	using namespace ShieldRailMagazineTest;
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
		UE_LOG(LogShieldRailMagazineTest, Display, TEXT("RTS_SHIELD_RAIL_MAGAZINE picture %s_%d magazine=%s camera=%s"),
		       *M_Pictures[0].Key, M_Pictures[0].Value, *M_MagazinePlace.GetLocation().ToCompactString(),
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

void UShieldRailMagazineTestSubsystem::MakePicturesClear() const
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

void UShieldRailMagazineTestSubsystem::StageView(const int32 View)
{
	using namespace ShieldRailMagazineTest;
	const FTransform& Place = M_MagazinePlace;
	if (View == GameNear || View == GameFar || View == INDEX_NONE)
	{
		const FShieldRailShellCart* Cart = GetCart();
		const FVector Middle = Place.TransformPositionNoScale(FVector(-450.0, -700.0, 0.0));
		GetPlayer()->SetViewTarget(GetPlayer()->GetPawn());
		// The arm follows in game time, and that stands still for the picture.
		if (USpringArmComponent* Arm = GetPlayer()->GetPawn()->FindComponentByClass<USpringArmComponent>())
		{
			Arm->bEnableCameraLag = false;
			Arm->bEnableCameraRotationLag = false;
		}
		GetPlayer()->SetCameraMovementDisabled(false);
		GetPlayer()->FocusCameraOnLocation(View == INDEX_NONE && Cart != nullptr ? Cart->LastLocation : Middle);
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
