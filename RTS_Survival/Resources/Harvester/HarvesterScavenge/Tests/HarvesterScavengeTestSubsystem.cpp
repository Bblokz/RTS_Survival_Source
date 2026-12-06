// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvesterScavengeTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "NavigationSystem.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHarvesterScavengeTest, Log, All);

namespace HarvesterScavengeTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("HarvesterScavengeValidate");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	const TCHAR* const WreckClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/DestroyedTanks/German/Light/PZ38T/ScavObj_Ger_Pz38T.ScavObj_Ger_Pz38T_C");
	const TCHAR* const CrateClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/Radixite/BP_ScavObj_RadixiteTank.BP_ScavObj_RadixiteTank_C");
	const FName ConsumeScavengerPropertyName(TEXT("bConsumeSquadWhenFinished"));
	const FName SpeedMultiplierPropertyName(TEXT("M_ScavengingSpeedMultiplier"));
	const FName RewardMultiplierPropertyName(TEXT("M_ScavengingRewardMultiplier"));

	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartSeconds = 60.0;
	constexpr float MaxUnitWaitSeconds = 90.f;
	constexpr float UnitSettleSeconds = 3.f;
	constexpr float TechSettleSeconds = 2.f;
	constexpr float MaxScavengeSeconds = 120.f;
	// The doomed harvester saws this long before it is killed, and the test waits this long after the kill.
	constexpr float SawBeforeKillSeconds = 2.f;
	constexpr float SettleAfterKillSeconds = 2.f;
	constexpr float GroundTraceHalfHeight = 50000.f;
	const FVector NavExtent(400.f, 400.f, 2000.f);
	constexpr float KillDamage = 1000000.f;
	constexpr float MultiplierTolerance = 0.001f;
	// The timer is first read a tick after it started; game ticks are long in a -benchmark run.
	constexpr float DurationReadSlackSeconds = 0.75f;
	// Non-Blueprint resource rewards are rounded to a multiple of this (AScavengeableObject).
	constexpr int32 ResourceRewardRoundMultiple = 5;

	// The Pz IV drives to the wreck; the Pz I scavenges the crate it dies at; the late Pz IV only gets checked.
	const FVector ScavengingHarvesterOffset(0.f, 0.f, 0.f);
	const FVector DoomedHarvesterOffset(0.f, 1800.f, 0.f);
	const FVector LateHarvesterOffset(-900.f, -1800.f, 0.f);
	const FVector FinishedObjectOffset(2200.f, 0.f, 0.f);
	const FVector AbandonedObjectOffset(900.f, 1800.f, 0.f);
	const FVector BuriedObjectOffset(-1500.f, 0.f, 0.f);
	constexpr int32 FinishedObjectMetal = 40;
	constexpr float FinishedObjectSeconds = 4.f;
	constexpr int32 AbandonedObjectMetal = 25;
	constexpr float AbandonedObjectSeconds = 60.f;

	FString GetUnitLabel(const EHarvesterScavengeTestUnit Unit)
	{
		switch (Unit)
		{
		case EHarvesterScavengeTestUnit::Scavenging:
			return TEXT("pz4");
		case EHarvesterScavengeTestUnit::Doomed:
			return TEXT("pz1");
		case EHarvesterScavengeTestUnit::Late:
			return TEXT("late_pz4");
		}
		return TEXT("unknown");
	}
}

bool UHarvesterScavengeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), HarvesterScavengeTestPrivate::ValidateSwitch);
}

void UHarvesterScavengeTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs stall a frame each in unattended runs; log them instead.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	EnterPhase(EHarvesterScavengeTestPhase::WaitingForGameStart);
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST started"));
}

void UHarvesterScavengeTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

void UHarvesterScavengeTestSubsystem::Tick(float DeltaTime)
{
	if (M_Phase == EHarvesterScavengeTestPhase::Inactive || M_Phase == EHarvesterScavengeTestPhase::Done)
	{
		return;
	}
	if (M_Phase != EHarvesterScavengeTestPhase::WaitingForGameStart)
	{
		KeepGameRunning();
	}
	switch (M_Phase)
	{
	case EHarvesterScavengeTestPhase::WaitingForGameStart:
		TickWaitingForGameStart();
		break;
	case EHarvesterScavengeTestPhase::WaitingForUnits:
		TickWaitingForUnits();
		break;
	case EHarvesterScavengeTestPhase::WaitingForTech:
		TickWaitingForTech();
		break;
	case EHarvesterScavengeTestPhase::Scavenging:
		TickScavenging();
		break;
	default:
		break;
	}
}

TStatId UHarvesterScavengeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHarvesterScavengeTestSubsystem, STATGROUP_Tickables);
}

void UHarvesterScavengeTestSubsystem::TickWaitingForGameStart()
{
	using namespace HarvesterScavengeTestPrivate;
	if (GetRealSecondsInPhase() > MaxStartSeconds)
	{
		Check(false, TEXT("game_started"), TEXT("timed out"));
		Finish();
		return;
	}
	if (GetRealSecondsInPhase() < HudBuildSeconds || not TryStartGame())
	{
		return;
	}
	RequestHarvester(EHarvesterScavengeTestUnit::Scavenging, ScavengingHarvesterOffset);
	RequestHarvester(EHarvesterScavengeTestUnit::Doomed, DoomedHarvesterOffset);
	EnterPhase(EHarvesterScavengeTestPhase::WaitingForUnits);
}

void UHarvesterScavengeTestSubsystem::TickWaitingForUnits()
{
	using namespace HarvesterScavengeTestPrivate;
	if (GetGameSecondsInPhase() > MaxUnitWaitSeconds)
	{
		Check(false, TEXT("harvesters_spawned"), TEXT("timed out"));
		Finish();
		return;
	}
	if (not M_ScavengingHarvester.IsValid() || not M_DoomedHarvester.IsValid()
		|| GetGameSecondsInPhase() < UnitSettleSeconds)
	{
		return;
	}
	M_FinishedObject = SpawnScavengeObject(FinishedObjectOffset, true, FinishedObjectMetal, FinishedObjectSeconds);
	M_AbandonedObject = SpawnScavengeObject(AbandonedObjectOffset, false, AbandonedObjectMetal, AbandonedObjectSeconds);
	M_BuriedObject = SpawnScavengeObject(BuriedObjectOffset, false, AbandonedObjectMetal, FinishedObjectSeconds);
	const bool bObjectsSpawned = M_FinishedObject.IsValid() && M_AbandonedObject.IsValid() && M_BuriedObject.IsValid();
	Check(bObjectsSpawned, TEXT("objects_spawned"), TEXT("wreck, crate and buried stand-in"));
	if (not bObjectsSpawned)
	{
		Finish();
		return;
	}
	ResearchTechsAroundOrderRefusal();
	RequestHarvester(EHarvesterScavengeTestUnit::Late, LateHarvesterOffset);
	EnterPhase(EHarvesterScavengeTestPhase::WaitingForTech);
}

void UHarvesterScavengeTestSubsystem::TickWaitingForTech()
{
	if (GetGameSecondsInPhase() < HarvesterScavengeTestPrivate::TechSettleSeconds)
	{
		return;
	}
	CheckTechApplied(M_ScavengingHarvester.Get(), TEXT("pz4"));
	CheckTechApplied(M_DoomedHarvester.Get(), TEXT("pz1"));
	CheckBuriedSiteRefused();
	StartScavengeOrders();
	EnterPhase(EHarvesterScavengeTestPhase::Scavenging);
}

void UHarvesterScavengeTestSubsystem::TickScavenging()
{
	using namespace HarvesterScavengeTestPrivate;
	const float SecondsInPhase = GetGameSecondsInPhase();
	TickScavenging_ScavengingHarvester();
	TickScavenging_DoomedHarvester(SecondsInPhase);
	TickScavenging_LateHarvester(SecondsInPhase);

	const bool bDoomedDone = M_DoomedKilledAtSeconds >= 0.f
		&& SecondsInPhase - M_DoomedKilledAtSeconds >= SettleAfterKillSeconds;
	if (bM_FinishedObjectChecked && bDoomedDone && bM_LateHarvesterChecked)
	{
		CheckAbandonedObject();
		Finish();
		return;
	}
	if (SecondsInPhase > MaxScavengeSeconds)
	{
		TickScavenging_Timeout();
	}
}

void UHarvesterScavengeTestSubsystem::TickScavenging_ScavengingHarvester()
{
	ATankMaster* const Harvester = M_ScavengingHarvester.Get();
	const UHarvesterScavengeComponent* const Scavenge = IsValid(Harvester)
		                                                    ? Harvester->FindComponentByClass<UHarvesterScavengeComponent>()
		                                                    : nullptr;
	if (not bM_ScavengeDurationChecked && IsValid(Scavenge)
		&& Scavenge->GetScavengeState() == EHarvesterScavengeState::Scavenging)
	{
		CheckScavengeDurationUsesSpeed();
		bM_ScavengeDurationChecked = true;
	}
	if (not bM_FinishedObjectChecked
		&& (not M_FinishedObject.IsValid() || M_FinishedObject->GetIsScavengedOrDestroyed()))
	{
		// The reward and the command end follow the timer within the same frame.
		CheckFinishedObject();
		bM_FinishedObjectChecked = true;
	}
}

void UHarvesterScavengeTestSubsystem::TickScavenging_DoomedHarvester(const float SecondsInPhase)
{
	using namespace HarvesterScavengeTestPrivate;
	ATankMaster* const Doomed = M_DoomedHarvester.Get();
	const UHarvesterScavengeComponent* const DoomedScavenge = IsValid(Doomed)
		                                                          ? Doomed->FindComponentByClass<UHarvesterScavengeComponent>()
		                                                          : nullptr;
	if (M_DoomedKilledAtSeconds >= 0.f || not IsValid(DoomedScavenge)
		|| DoomedScavenge->GetScavengeState() != EHarvesterScavengeState::Scavenging)
	{
		return;
	}
	if (M_DoomedSawingSinceSeconds < 0.f)
	{
		M_DoomedSawingSinceSeconds = SecondsInPhase;
		Check(M_AbandonedObject.IsValid() && M_AbandonedObject->GetScavengeTimeLeft() > 0.f,
		      TEXT("pz1_saw_started_object_timer"), TEXT("object timer runs while the Pz I saws"));
		return;
	}
	if (SecondsInPhase - M_DoomedSawingSinceSeconds < SawBeforeKillSeconds)
	{
		return;
	}
	UGameplayStatics::ApplyDamage(Doomed, KillDamage, nullptr, nullptr, nullptr);
	M_DoomedKilledAtSeconds = SecondsInPhase;
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST killed the Pz I mid-scavenge"));
}

void UHarvesterScavengeTestSubsystem::TickScavenging_LateHarvester(const float SecondsInPhase)
{
	if (bM_LateHarvesterChecked || not M_LateHarvester.IsValid())
	{
		return;
	}
	if (M_LateHarvesterSeenAtSeconds < 0.f)
	{
		M_LateHarvesterSeenAtSeconds = SecondsInPhase;
		return;
	}
	if (SecondsInPhase - M_LateHarvesterSeenAtSeconds < HarvesterScavengeTestPrivate::UnitSettleSeconds)
	{
		return;
	}
	CheckTechApplied(M_LateHarvester.Get(), TEXT("late_pz4"));
	bM_LateHarvesterChecked = true;
}

void UHarvesterScavengeTestSubsystem::TickScavenging_Timeout()
{
	Check(bM_FinishedObjectChecked, TEXT("pz4_finished_in_time"), TEXT("wreck still unscavenged"));
	Check(M_DoomedKilledAtSeconds >= 0.f, TEXT("pz1_killed_while_sawing"), TEXT("Pz I never reached its saw"));
	Check(bM_LateHarvesterChecked, TEXT("late_pz4_spawned"), TEXT("late harvester never arrived"));
	if (M_DoomedKilledAtSeconds >= 0.f)
	{
		CheckAbandonedObject();
	}
	Finish();
}

void UHarvesterScavengeTestSubsystem::EnterPhase(const EHarvesterScavengeTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartRealSeconds = FPlatformTime::Seconds();
	M_PhaseStartGameSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

double UHarvesterScavengeTestSubsystem::GetRealSecondsInPhase() const
{
	return FPlatformTime::Seconds() - M_PhaseStartRealSeconds;
}

float UHarvesterScavengeTestSubsystem::GetGameSecondsInPhase() const
{
	return (IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f) - M_PhaseStartGameSeconds;
}

bool UHarvesterScavengeTestSubsystem::TryStartGame()
{
	UWorld* World = GetWorld();
	M_PlayerController = IsValid(World) ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
	if (not M_PlayerController.IsValid())
	{
		return false;
	}
	UPlayerStartGameControl* StartGameControl = M_PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	KeepGameRunning();
	// The camera looks at playable ground; the PlayerStart of the small test map is off the landscape.
	M_TestOrigin = IsValid(M_PlayerController->PlayerCameraManager)
		               ? M_PlayerController->PlayerCameraManager->GetCameraLocation()
		               : FVector::ZeroVector;
	M_TestOrigin = GetGroundLocation(FVector::ZeroVector);
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST game started, origin %s"),
	       *M_TestOrigin.ToCompactString());
	return true;
}

void UHarvesterScavengeTestSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		if (UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(HarvesterScavengeTestPrivate::DifficultyButtonName)))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	if (M_PlayerController.IsValid() && M_PlayerController->GetIsGameOnPause())
	{
		M_PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void UHarvesterScavengeTestSubsystem::RequestHarvester(const EHarvesterScavengeTestUnit Unit, const FVector& Offset)
{
	const FString Label = HarvesterScavengeTestPrivate::GetUnitLabel(Unit);
	ARTSAsyncSpawner* Spawner = M_PlayerController.IsValid() ? M_PlayerController->GetRTSAsyncSpawner() : nullptr;
	if (not IsValid(Spawner))
	{
		Check(false, TEXT("spawner_valid"), Label);
		return;
	}
	const ETankSubtype Subtype = Unit == EHarvesterScavengeTestUnit::Doomed
		                             ? ETankSubtype::Tank_PzI_Harvester
		                             : ETankSubtype::Tank_PzIV_Harvester;
	const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype));
	TWeakObjectPtr<UHarvesterScavengeTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		Option, GetGroundLocation(Offset), this, static_cast<int32>(Unit) + 1,
		[WeakThis, Unit](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			ATankMaster* const Tank = Cast<ATankMaster>(SpawnedActor);
			switch (Unit)
			{
			case EHarvesterScavengeTestUnit::Scavenging:
				WeakThis->M_ScavengingHarvester = Tank;
				break;
			case EHarvesterScavengeTestUnit::Doomed:
				WeakThis->M_DoomedHarvester = Tank;
				break;
			case EHarvesterScavengeTestUnit::Late:
				WeakThis->M_LateHarvester = Tank;
				break;
			}
		},
		FRotator::ZeroRotator);
	Check(bRequested, TEXT("spawn_requested_") + Label, Option.GetTrainingName());
}

FVector UHarvesterScavengeTestSubsystem::GetGroundLocation(const FVector& Offset) const
{
	using namespace HarvesterScavengeTestPrivate;
	const FVector Location = M_TestOrigin + Offset;
	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldStatic);
	FHitResult GroundHit;
	const FVector Top(Location.X, Location.Y, GroundTraceHalfHeight);
	const FVector Bottom(Location.X, Location.Y, -GroundTraceHalfHeight);
	const FVector Ground = GetWorld()->LineTraceSingleByObjectType(GroundHit, Top, Bottom, ObjectQuery)
		                       ? GroundHit.ImpactPoint
		                       : Location;
	UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Projected;
	if (IsValid(NavigationSystem) && NavigationSystem->ProjectPointToNavigation(Ground, Projected, NavExtent))
	{
		return Projected.Location;
	}
	return Ground;
}

AScavengeableObject* UHarvesterScavengeTestSubsystem::SpawnScavengeObject(const FVector& Offset, const bool bAsWreck,
                                                                         const int32 MetalReward,
                                                                         const float ScavengeSeconds)
{
	using namespace HarvesterScavengeTestPrivate;
	UClass* const ObjectClass = LoadClass<AScavengeableObject>(nullptr, bAsWreck ? WreckClassPath : CrateClassPath);
	if (not IsValid(ObjectClass))
	{
		Check(false, TEXT("object_class_loaded"), bAsWreck ? WreckClassPath : CrateClassPath);
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AScavengeableObject* const Object = GetWorld()->SpawnActor<AScavengeableObject>(
		ObjectClass, FTransform(GetGroundLocation(Offset)), SpawnParameters);
	if (not IsValid(Object))
	{
		return nullptr;
	}
	Object->SetFixedScavengeRewards({{ERTSResourceType::Resource_Metal, MetalReward}}, ScavengeSeconds);
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST spawned %s at %s, footprint radius %.0f cm"),
	       *Object->GetName(), *Object->GetActorLocation().ToCompactString(), Object->GetScavengeFootprintRadius());
	return Object;
}

float UHarvesterScavengeTestSubsystem::GetEffectFloat(const ETechnology Technology, const FName PropertyName)
{
	if (not M_PlayerController.IsValid())
	{
		return 1.f;
	}
	// The controller returns the map by value; keep the copy alive while its entry is read.
	const TMap<ETechnology, TSoftClassPtr<UTechnologyEffect>> EffectsMap = M_PlayerController->GetTechnologyEffectsMap();
	const TSoftClassPtr<UTechnologyEffect>* const EffectClass = EffectsMap.Find(Technology);
	UClass* const LoadedClass = EffectClass ? EffectClass->LoadSynchronous() : nullptr;
	const FFloatProperty* const Property = IsValid(LoadedClass)
		                                       ? FindFProperty<FFloatProperty>(LoadedClass, PropertyName)
		                                       : nullptr;
	if (not Property)
	{
		Check(false, TEXT("effect_value_") + PropertyName.ToString(), Global_GetTechAsString(Technology));
		return 1.f;
	}
	return Property->GetPropertyValue_InContainer(LoadedClass->GetDefaultObject());
}

bool UHarvesterScavengeTestSubsystem::ResearchTechnology(const ETechnology Technology)
{
	const bool bInMap = M_PlayerController.IsValid()
		&& M_PlayerController->GetTechnologyEffectsMap().Contains(Technology);
	UPlayerTechManager* const TechManager = M_PlayerController.IsValid()
		                                        ? M_PlayerController->FindComponentByClass<UPlayerTechManager>()
		                                        : nullptr;
	Check(bInMap && IsValid(TechManager), TEXT("research_") + Global_GetTechAsString(Technology),
	      TEXT("controller map has the TEBP and the tech manager researched it"));
	if (not bInMap || not IsValid(TechManager))
	{
		return false;
	}
	TechManager->OnTechResearched(Technology);
	return true;
}

void UHarvesterScavengeTestSubsystem::ResearchTechsAroundOrderRefusal()
{
	using namespace HarvesterScavengeTestPrivate;
	M_ExpectedSpeedMultiplier = GetEffectFloat(ETechnology::Tech_ScavengingSpeed, SpeedMultiplierPropertyName);
	M_ExpectedRewardMultiplier = GetEffectFloat(ETechnology::Tech_ScavengingReward, RewardMultiplierPropertyName);
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST expected speed x%.2f reward x%.2f"),
	       M_ExpectedSpeedMultiplier, M_ExpectedRewardMultiplier);
	// Speed before the tech: the bonus must be kept once Harvester Scavenging arrives. Reward after it.
	ResearchTechnology(ETechnology::Tech_ScavengingSpeed);
	CheckOrderRefusedWithoutTech();
	ResearchTechnology(ETechnology::Tech_HarvesterScavenging);
	ResearchTechnology(ETechnology::Tech_ScavengingReward);
}

void UHarvesterScavengeTestSubsystem::CheckOrderRefusedWithoutTech()
{
	ATankMaster* const Harvester = M_ScavengingHarvester.Get();
	const UHarvesterScavengeComponent* const Scavenge = Harvester->FindComponentByClass<UHarvesterScavengeComponent>();
	Check(not IsValid(Scavenge) || not Scavenge->GetIsScavengingEnabled(), TEXT("not_enabled_before_tech"),
	      TEXT("Scavenging Speed alone does not enable scavenging"));
	Check(not Harvester->HasAbility(EAbilityID::IdScavenge), TEXT("no_ability_before_tech"),
	      TEXT("Scavenge is not on the command card"));
	const ECommandQueueError Error = Harvester->ScavengeObject(M_FinishedObject.Get(), true);
	Check(Error != ECommandQueueError::NoError, TEXT("order_refused_before_tech"),
	      FString::Printf(TEXT("ScavengeObject returned %d"), static_cast<int32>(Error)));
}

void UHarvesterScavengeTestSubsystem::CheckTechApplied(ATankMaster* Harvester, const FString& Label)
{
	using namespace HarvesterScavengeTestPrivate;
	if (not IsValid(Harvester))
	{
		Check(false, Label + TEXT("_alive_for_tech"), TEXT("harvester gone"));
		return;
	}
	const UHarvesterScavengeComponent* const Scavenge = Harvester->FindComponentByClass<UHarvesterScavengeComponent>();
	Check(IsValid(Scavenge) && Scavenge->GetIsScavengingEnabled(), Label + TEXT("_component_enabled"),
	      TEXT("tech gave the harvester an enabled scavenge component"));
	Check(Harvester->HasAbility(EAbilityID::IdScavenge), Label + TEXT("_ability_on_card"),
	      TEXT("Scavenge is on the command card"));
	if (not IsValid(Scavenge))
	{
		return;
	}
	Check(FMath::IsNearlyEqual(Scavenge->GetScavengeSpeedMultiplier(), M_ExpectedSpeedMultiplier, MultiplierTolerance)
	      && FMath::IsNearlyEqual(Scavenge->GetScavengeRewardMultiplier(), M_ExpectedRewardMultiplier,
	                              MultiplierTolerance),
	      Label + TEXT("_tech_multipliers"),
	      FString::Printf(TEXT("speed %.2f (want %.2f) reward %.2f (want %.2f)"), Scavenge->GetScavengeSpeedMultiplier(),
	                      M_ExpectedSpeedMultiplier, Scavenge->GetScavengeRewardMultiplier(),
	                      M_ExpectedRewardMultiplier));
}

void UHarvesterScavengeTestSubsystem::CheckBuriedSiteRefused()
{
	using namespace HarvesterScavengeTestPrivate;
	AScavengeableObject* const Buried = M_BuriedObject.Get();
	const FBoolProperty* const ConsumeProperty = FindFProperty<FBoolProperty>(AScavengeableObject::StaticClass(),
	                                                                          ConsumeScavengerPropertyName);
	if (not IsValid(Buried) || not ConsumeProperty)
	{
		Check(false, TEXT("buried_setup"), TEXT("object or bConsumeSquadWhenFinished missing"));
		return;
	}
	// Buried vehicle sites consume the squad that digs them out; a harvester must never take one.
	ConsumeProperty->SetPropertyValue_InContainer(Buried, true);
	ATankMaster* const Harvester = M_ScavengingHarvester.Get();
	const UHarvesterScavengeComponent* const Scavenge = IsValid(Harvester)
		                                                    ? Harvester->FindComponentByClass<UHarvesterScavengeComponent>()
		                                                    : nullptr;
	Check(IsValid(Scavenge) && not Scavenge->GetCanScavengeObject(Buried), TEXT("buried_site_not_scavengeable"),
	      TEXT("GetCanScavengeObject is false for an object that consumes its scavenger"));
	if (not IsValid(Scavenge))
	{
		return;
	}
	Harvester->ScavengeObject(Buried, true);
	Check(Scavenge->GetScavengeState() == EHarvesterScavengeState::None
	      && Harvester->GetActiveCommandID() != EAbilityID::IdScavenge, TEXT("buried_site_order_ends"),
	      FString::Printf(TEXT("state %d command %d"), static_cast<int32>(Scavenge->GetScavengeState()),
	                      static_cast<int32>(Harvester->GetActiveCommandID())));
}

void UHarvesterScavengeTestSubsystem::StartScavengeOrders()
{
	PrepareRewardStorage();
	const ECommandQueueError Pz4Error = M_ScavengingHarvester.IsValid()
		                                    ? M_ScavengingHarvester->ScavengeObject(M_FinishedObject.Get(), true)
		                                    : ECommandQueueError::CommandDataInvalid;
	Check(Pz4Error == ECommandQueueError::NoError, TEXT("pz4_order_accepted"),
	      FString::Printf(TEXT("ScavengeObject returned %d"), static_cast<int32>(Pz4Error)));
	const ECommandQueueError Pz1Error = M_DoomedHarvester.IsValid()
		                                    ? M_DoomedHarvester->ScavengeObject(M_AbandonedObject.Get(), true)
		                                    : ECommandQueueError::CommandDataInvalid;
	Check(Pz1Error == ECommandQueueError::NoError, TEXT("pz1_order_accepted"),
	      FString::Printf(TEXT("ScavengeObject returned %d"), static_cast<int32>(Pz1Error)));
}

void UHarvesterScavengeTestSubsystem::PrepareRewardStorage()
{
	using namespace HarvesterScavengeTestPrivate;
	UPlayerResourceManager* const Resources = M_PlayerController.IsValid()
		                                          ? M_PlayerController->GetPlayerResourceManager()
		                                          : nullptr;
	if (not IsValid(Resources))
	{
		Check(false, TEXT("resource_manager_valid"), TEXT("no player resource manager"));
		return;
	}
	// The small test map gives the player no storage; add room so the reward is measurable.
	const int32 AddedStorage = FinishedObjectMetal * 10;
	if (Resources->GetResourceStorage(M_RewardResource) - Resources->GetResourceAmount(M_RewardResource) < AddedStorage)
	{
		// The cheat fills the new storage too; spend it again so the room stays free.
		Resources->CheatAddStorage(M_RewardResource, AddedStorage);
		Resources->SubtractResource(M_RewardResource, AddedStorage);
	}
	M_RewardBefore = Resources->GetResourceAmount(M_RewardResource);
	M_RewardRoomBefore = Resources->GetResourceStorage(M_RewardResource) - M_RewardBefore;
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST reward resource %d: before %d, room %d"),
	       static_cast<int32>(M_RewardResource), M_RewardBefore, M_RewardRoomBefore);
}

void UHarvesterScavengeTestSubsystem::CheckScavengeDurationUsesSpeed()
{
	using namespace HarvesterScavengeTestPrivate;
	const float ExpectedSeconds = FinishedObjectSeconds / M_ExpectedSpeedMultiplier;
	const float TimeLeft = M_FinishedObject.IsValid() ? M_FinishedObject->GetScavengeTimeLeft() : -1.f;
	Check(TimeLeft <= ExpectedSeconds + MultiplierTolerance && TimeLeft >= ExpectedSeconds - DurationReadSlackSeconds,
	      TEXT("pz4_duration_uses_speed"),
	      FString::Printf(TEXT("time left %.2f s at first read, base %.1f / speed %.2f = %.2f s"), TimeLeft,
	                      FinishedObjectSeconds, M_ExpectedSpeedMultiplier, ExpectedSeconds));
}

void UHarvesterScavengeTestSubsystem::CheckFinishedObject()
{
	using namespace HarvesterScavengeTestPrivate;
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST wreck finished after %.1f s"),
	       GetGameSecondsInPhase());
	Check(true, TEXT("pz4_scavenged_wreck"), TEXT("wreck is scavenged"));
	const UPlayerResourceManager* const Resources = M_PlayerController.IsValid()
		                                                ? M_PlayerController->GetPlayerResourceManager()
		                                                : nullptr;
	const int32 RewardAfter = IsValid(Resources) ? Resources->GetResourceAmount(M_RewardResource) : 0;
	// Same rounding as AScavengeableObject::CalculateMultipliedRoundedScavengeReward for non-Blueprint resources.
	const int32 ExpectedGain = FMath::RoundToInt(
		FinishedObjectMetal * M_ExpectedRewardMultiplier / ResourceRewardRoundMultiple) * ResourceRewardRoundMultiple;
	Check(RewardAfter - M_RewardBefore == ExpectedGain, TEXT("pz4_reward_uses_reward_tech"),
	      FString::Printf(TEXT("resource %d -> %d, expected +%d (base %d x %.2f, room %d)"), M_RewardBefore,
	                      RewardAfter, ExpectedGain, FinishedObjectMetal, M_ExpectedRewardMultiplier,
	                      M_RewardRoomBefore));
	ATankMaster* const Harvester = M_ScavengingHarvester.Get();
	const UHarvesterScavengeComponent* const Scavenge = IsValid(Harvester)
		                                                    ? Harvester->FindComponentByClass<UHarvesterScavengeComponent>()
		                                                    : nullptr;
	Check(IsValid(Scavenge) && Scavenge->GetScavengeState() == EHarvesterScavengeState::None
	      && Harvester->GetActiveCommandID() != EAbilityID::IdScavenge, TEXT("pz4_command_ended"),
	      FString::Printf(TEXT("state %d command %d"),
	                      IsValid(Scavenge) ? static_cast<int32>(Scavenge->GetScavengeState()) : -1,
	                      IsValid(Harvester) ? static_cast<int32>(Harvester->GetActiveCommandID()) : -1));
}

void UHarvesterScavengeTestSubsystem::CheckAbandonedObject()
{
	const AScavengeableObject* const Object = M_AbandonedObject.Get();
	Check(not RTSFunctionLibrary::RTSIsValid(M_DoomedHarvester.Get()), TEXT("pz1_dead"), TEXT("kill damage landed"));
	const bool bStillThere = IsValid(Object) && not Object->GetIsScavengedOrDestroyed();
	Check(bStillThere && Object->GetCanScavenge() && Object->GetCanHarvesterScavenge(),
	      TEXT("abandoned_object_still_scavengeable"),
	      FString::Printf(TEXT("valid %d time left %.1f"), bStillThere ? 1 : 0,
	                      IsValid(Object) ? Object->GetScavengeTimeLeft() : -1.f));
}

void UHarvesterScavengeTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	bCondition ? ++M_PassedChecks : ++M_FailedChecks;
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST CHECK %s %s (%s)"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void UHarvesterScavengeTestSubsystem::Finish()
{
	M_Phase = EHarvesterScavengeTestPhase::Done;
	UE_LOG(LogRTSHarvesterScavengeTest, Display, TEXT("RTS_HARVSCAV_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	FPlatformMisc::RequestExit(false, TEXT("HarvesterScavengeValidate"));
}

#else

bool UHarvesterScavengeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHarvesterScavengeTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UHarvesterScavengeTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UHarvesterScavengeTestSubsystem::Tick(float DeltaTime)
{
}

TStatId UHarvesterScavengeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHarvesterScavengeTestSubsystem, STATGROUP_Tickables);
}

#endif
