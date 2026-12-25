// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of the play test for events about any unit and what a player does: it does those things in the name of the player.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderStrikeAbilities.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerWorld.h"
#include "WorldBuilderEditorTestPlaces.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderEventTest, Log, All);

namespace WorldBuilderPlayTestEventsPrivate
{
	constexpr int32 HumanOwner = 1;
	const TCHAR* const WreckClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/DestroyedTanks/German/Light/PZ38T/ScavObj_Ger_Pz38T.ScavObj_Ger_Pz38T_C");

	/** @return A squad of the player that can take wrecks apart; not every squad can. */
	ASquadController* FindScavengers(const UWorld& World)
	{
		for (TActorIterator<ASquadController> Squad(&World); Squad; ++Squad)
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(*Squad) == HumanOwner && Squad->HasAbility(EAbilityID::IdScavenge))
			{
				return *Squad;
			}
		}
		return nullptr;
	}

	ANomadicVehicle* FindTruck(const UWorld& World)
	{
		for (TActorIterator<ANomadicVehicle> Truck(&World); Truck; ++Truck)
		{
			if (Truck->GetIsInTruckMode() && FRTSPlayers::GetOwningPlayerOfActor(*Truck) == HumanOwner)
			{
				return *Truck;
			}
		}
		return nullptr;
	}

	/** @return How often the trigger with this name in the event test has run, or INDEX_NONE without it. */
	int32 CountEventRuns(const FWorldBuilderDocument& Document, const UWorldBuilderMissionSubsystem& Mission, const TCHAR* const Name)
	{
		const FString Full = FString::Printf(TEXT("%s: %s"), WorldBuilderEditorTestPlaces::EventTestName, Name);
		const int32 Trigger = Document.Mission.Triggers.IndexOfByPredicate([&Full](const FWorldBuilderTrigger& Each) { return Each.Name == Full; });
		return Trigger == INDEX_NONE ? INDEX_NONE : Mission.CountTriggerRuns(Trigger);
	}
}

void UWorldBuilderPlayTestSubsystem::DoDeeds()
{
	// By then the units of the event test are there, and the trucks have landed.
	constexpr double DeedSeconds = 45.0;
	constexpr double UnfoldSeconds = 50.0;
	ShowDuelToEnemy();
	if (not bM_HasDoneDeeds && M_MatchSeconds > DeedSeconds)
	{
		bM_HasDoneDeeds = true;
		DoDeedsInBase();
		DoDeedsInField();
	}
	if (M_MatchSeconds > UnfoldSeconds && M_BuildingTruck.IsValid())
	{
		// The animation of the truck waits for pictures, which a test without a screen never draws.
		(void)M_BuildingTruck->ShippingTest_ForceFinishConversionToBuilding();
		M_BuildingTruck.Reset();
	}
	if (bM_HasDoneDeeds && not bM_HasTrained)
	{
		TrainForEvents();
	}
}

void UWorldBuilderPlayTestSubsystem::ShowDuelToEnemy() const
{
	constexpr double DuelCm = 3000.0;
	for (TActorIterator<AActor> Unit(GetWorld()); Unit; ++Unit)
	{
		const bool bIsUnit = Unit->IsA<ATankMaster>() || Unit->IsA<ASquadUnit>();
		const bool bIsNear = FVector2D::Distance(FVector2D(Unit->GetActorLocation()), WorldBuilderEditorTestPlaces::DuelPlace) < DuelCm;
		if (bIsUnit && bIsNear && FRTSPlayers::GetOwningPlayerOfActor(*Unit) == WorldBuilderPlayTestEventsPrivate::HumanOwner)
		{
			Unit->Tags.AddUnique(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision);
		}
	}
}

void UWorldBuilderPlayTestSubsystem::TrainForEvents()
{
	using namespace WorldBuilderPlayTestEventsPrivate;
	constexpr int32 TrainingSeconds = 5;
	ANomadicVehicle* const Base = Cast<ANomadicVehicle>(EnemyMissionPlayers::LivingHQ(this, HumanOwner));
	UTrainerComponent* const Trainer = IsValid(Base) ? Base->GetTrainerComponent() : nullptr;
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
	{
		return;
	}
	bM_HasTrained = true;
	const TArray<FTrainingOption> Options = Trainer->GetTrainingOptions();
	const int32 Option = Options.IndexOfByPredicate([](const FTrainingOption& Each)
	{
		return Each.UnitType == EAllUnitType::UNType_Harvester || Each.UnitType == EAllUnitType::UNType_Squad
			|| Each.UnitType == EAllUnitType::UNType_Tank;
	});
	FTrainingQueueItem Item;
	Item.ItemID = Options.IsValidIndex(Option) ? Options[Option] : FTrainingOption();
	Item.TotalTrainingTime = TrainingSeconds;
	Item.RemainingTrainingTime = TrainingSeconds;
	Item.WidgetIndex = Option;
	Check(Options.IsValidIndex(Option) && Trainer->AddToQueue(Item), TEXT("event_test_trains"), Item.ItemID.GetTrainingName());
}

void UWorldBuilderPlayTestSubsystem::DoDeedsInBase()
{
	using namespace WorldBuilderPlayTestEventsPrivate;
	constexpr float ResearchSeconds = 3.f;
	ACPPController* const Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	UPlayerTechManager* const Techs = IsValid(Player) ? Player->GetPlayerTechManager() : nullptr;
	const bool bResearches = IsValid(Techs) && Techs->TryPayAndStartResearch(ETechnology::Tech_LightCalibreApcr, {}, ResearchSeconds);
	Check(bResearches, TEXT("event_test_researches"));
	ANomadicVehicle* const Truck = FindTruck(*GetWorld());
	M_BuildingTruck = Truck;
	constexpr bool bSetsIdle = true;
	const bool bBuilds = IsValid(Truck) && Truck->CreateBuildingAtLocation(Truck->GetActorLocation(), FRotator::ZeroRotator, bSetsIdle)
		== ECommandQueueError::NoError;
	Check(bBuilds, TEXT("event_test_builds"), GetNameSafe(Truck));
}

void UWorldBuilderPlayTestSubsystem::DoDeedsInField()
{
	using namespace WorldBuilderEditorTestPlaces;
	using namespace WorldBuilderPlayTestEventsPrivate;
	constexpr double WreckAwayCm = 900.0;
	constexpr float ScavengeSeconds = 3.f;
	constexpr int32 Metal = 10;
	ASquadController* const Squad = FindScavengers(*GetWorld());
	UClass* const Class = LoadClass<AScavengeableObject>(nullptr, WreckClass);
	AScavengeableObject* Wreck = nullptr;
	if (IsValid(Squad) && IsValid(Class))
	{
		const FVector Place = Squad->GetActorLocation() + FVector(WreckAwayCm, 0.0, 0.0);
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Wreck = GetWorld()->SpawnActor<AScavengeableObject>(Class, FTransform(Place), Parameters);
	}
	bool bScavenges = false;
	if (IsValid(Wreck))
	{
		Wreck->SetFixedScavengeRewards({{ERTSResourceType::Resource_Metal, Metal}}, ScavengeSeconds);
		constexpr bool bSetsIdle = true;
		bScavenges = Squad->ScavengeObject(Wreck, bSetsIdle) == ECommandQueueError::NoError;
	}
	Check(bScavenges, TEXT("event_test_scavenges"), GetNameSafe(Squad));
	constexpr bool bIsSoviet = false;
	const EGlobalAbility Wanted = WorldBuilderStrikeAbilities::Get(GivenStrike, bIsSoviet);
	const UGlobalAbilitiesManager* const Manager = GlobalAirDelivery::Manager(GetWorld(), HumanOwner);
	UGlobalAbility* Strike = nullptr;
	for (UGlobalAbility* const Ability : IsValid(Manager) ? Manager->GetLoadedAbilities() : TArray<TObjectPtr<UGlobalAbility>>())
	{
		Strike = IsValid(Ability) && Ability->GetAbilityType() == Wanted ? Ability : Strike;
	}
	Check(IsValid(Strike), TEXT("event_test_has_a_strike"));
	if (IsValid(Strike))
	{
		// As a click on the ground does. The film test counts how many of them are left.
		Strike->OnClickedAbilityLocation(FVector(FirePlace, 0.0));
	}
}

void UWorldBuilderPlayTestSubsystem::CheckEvents(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	using namespace WorldBuilderPlayTestEventsPrivate;
	const UWorldBuilderMissionSubsystem& Mission = *GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const auto CheckRuns = [&](const TCHAR* const Trigger, const TCHAR* const Name, const int32 Least, const int32 Most)
	{
		const int32 Runs = CountEventRuns(Document, Mission, Trigger);
		Check(Runs >= Least && Runs <= Most, FString::Printf(TEXT("event_%s"), Name), FString::FromInt(Runs));
	};
	constexpr int32 Many = MAX_int32;
	// The tank and not the squad beside it; both of them come.
	CheckRuns(EventLost, TEXT("one_tank_is_lost"), 1, 1);
	// Sometimes the crew of the tank gets out, and is a new unit there.
	CheckRuns(EventEnters, TEXT("each_unit_enters"), 2, 3);
	CheckRuns(EventAttacked, TEXT("units_are_attacked"), 1, Many);
	// The base, and the building that a trigger of the field test flies in.
	CheckRuns(EventBuilt, TEXT("a_building_is_built"), 2, 2);
	CheckRuns(EventStarted, TEXT("training_begins"), 1, 1);
	CheckRuns(EventTrained, TEXT("a_unit_is_trained"), 1, 1);
	CheckRuns(EventResearched, TEXT("a_technology_is_researched"), 1, 1);
	CheckRuns(EventScavenged, TEXT("a_wreck_is_scavenged"), 1, 1);
	CheckRuns(EventStrike, TEXT("a_strike_is_called"), 1, 1);
	ReportUnitsNear(DuelPlace, TEXT("duel"));
	ReportUnitsNear(RowCorner, TEXT("row"));
	ReportUnitsNear(EventSquadPlace, TEXT("scavengers"));
}

void UWorldBuilderPlayTestSubsystem::ReportUnitsNear(const FVector2D& Place, const TCHAR* const Name) const
{
	constexpr double RadiusCm = 11000.0;
	for (TActorIterator<AActor> Unit(GetWorld()); Unit; ++Unit)
	{
		ICommands* const Commands = Cast<ICommands>(*Unit);
		const bool bIsWhole = Unit->IsA<ASquadController>() || Unit->IsA<ATankMaster>();
		const FVector2D At = bIsWhole ? FWorldBuilderTriggerWorld::GetPlaceOf(**Unit) : FVector2D::ZeroVector;
		if (not Commands || not bIsWhole || FVector2D::Distance(At, Place) > RadiusCm)
		{
			continue;
		}
		const UHealthComponent* const Health = Unit->FindComponentByClass<UHealthComponent>();
		UE_LOG(LogWorldBuilderEventTest, Display, TEXT("RTS_WORLDBUILDER_UNITS %s: %s of %d at %s, health %.2f, idle %d, fights %d"), Name,
			*Unit->GetName(), FRTSPlayers::GetOwningPlayerOfActor(*Unit), *At.ToString(),
			IsValid(Health) ? Health->GetHealthPercentage() : -1.f, Commands->GetIsUnitIdle() ? 1 : 0, Commands->GetIsUnitInCombat() ? 1 : 0);
	}
}

#endif
