// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of the play test for the atmosphere test of the map: light, lamps, fog, sounds, ranks, repairs, stops, the freeze
// strike, ore, energy and the held camera. The test hurts the units, empties the ore and uses up the energy itself.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/EnergyComponent/EnergyComp.h"
#include "RTS_Survival/Enemy/FreezeStrike/BehVehicleFrozen.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderPlaySubsystem.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderPlayTestAtmospherePrivate
{
	using namespace WorldBuilderEditorTestPlaces;

	constexpr int32 Human = 1;
	constexpr double RadiusCm = 2000.0;

	bool GetIsAtmosphereTest(const FWorldBuilderTrigger& Trigger) { return Trigger.Name.StartsWith(AtmosphereTestName); }

	bool GetIsNear(const AActor& Actor, const FVector2D& Place)
	{
		return FVector2D::Distance(FVector2D(Actor.GetActorLocation()), Place) < RadiusCm;
	}

	bool GetIsFrozen(const AActor& Unit)
	{
		const UBehaviourComp* const Behaviours = Unit.FindComponentByClass<UBehaviourComp>();
		return IsValid(Behaviours) && Behaviours->GetBehaviours().ContainsByPredicate([](const UBehaviour* Each)
		{
			return IsValid(Each) && Each->IsA<UBehVehicleFrozen>();
		});
	}

	/** @return The squads and vehicles that the test promotes, stops, hurts and repairs. */
	TArray<AActor*> ListCared(const UWorldBuilderMissionSubsystem& Mission, const FWorldBuilderDocument& Document)
	{
		const FWorldBuilderGroup* const Care = Document.Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group)
		{
			return Group.Position == CarePlace;
		});
		return Care ? Mission.GetActors(Care->Key) : TArray<AActor*>();
	}

	/** @return Whatever has health of its own: the vehicles, and the soldiers instead of their squads. */
	TArray<UHealthComponent*> ListHealth(const TArray<AActor*>& Units)
	{
		TArray<AActor*> Bodies;
		for (AActor* const Unit : Units)
		{
			ASquadController* const Squad = Cast<ASquadController>(Unit);
			if (not IsValid(Squad))
			{
				Bodies.Add(Unit);
				continue;
			}
			Bodies.Append(Squad->GetSquadUnitsChecked());
		}
		TArray<UHealthComponent*> Found;
		for (const AActor* const Body : Bodies)
		{
			UHealthComponent* const Health = IsValid(Body) ? Body->FindComponentByClass<UHealthComponent>() : nullptr;
			if (IsValid(Health))
			{
				Found.Add(Health);
			}
		}
		return Found;
	}

	bool GetIsPromoted(const TArray<AActor*>& Units)
	{
		int32 Promoted = 0;
		for (const AActor* const Unit : Units)
		{
			const URTSExperienceComp* const Experience = Unit->FindComponentByClass<URTSExperienceComp>();
			// The first promotion is level 0.
			Promoted += IsValid(Experience) && Experience->GetCurrentLevel() >= FMath::Min(CareRank, Experience->GetLevelCount()) - 1 ? 1 : 0;
		}
		return Promoted > 0 && Promoted == Units.Num();
	}

	UResourceComponent* FindOre(const UWorld& World)
	{
		for (TActorIterator<ACPPResourceMaster> Field(&World); Field; ++Field)
		{
			if (GetIsNear(**Field, OrePlace))
			{
				return Field->GetResourceComponent();
			}
		}
		return nullptr;
	}

	/** @return How many of these a match shows in the end: what triggers turn on or off, and the rest as it was at the start. */
	template <typename ThingType>
	int32 CountAtEnd(const FWorldBuilderMission& Mission, const TArray<ThingType>& Things, bool ThingType::* const IsAway)
	{
		const auto GetIsIn = [&Mission](const FVector2D& Place, const FVector2D& Position)
		{
			const FWorldBuilderPoint* const Region = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
			{
				return Point.Position == Place;
			});
			return Region && Region->GetContains(Position);
		};
		return Things.FilterByPredicate([&](const ThingType& Thing)
		{
			return GetIsIn(CarePlace, Thing.Position) || (not(Thing.*IsAway) && not GetIsIn(LightsOffPlace, Thing.Position));
		}).Num();
	}
}

void UWorldBuilderPlayTestSubsystem::WatchAtmosphere()
{
	using namespace WorldBuilderPlayTestAtmospherePrivate;
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 First = M_WatchedMap->Mission.Triggers.IndexOfByPredicate(GetIsAtmosphereTest);
	if (First == INDEX_NONE || Mission->CountTriggerRuns(First) == 0)
	{
		return;
	}
	bM_HasSeenLightChange |= GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>()->GetMapLook().GetIsLightChanging();
	bM_HasSeenHeldCamera |= Mission->GetScreen().GetIsHoldingView();
	const TArray<AActor*> Cared = ListCared(*Mission, *M_WatchedMap);
	bM_HasSeenStop |= Cared.ContainsByPredicate([](const AActor* Unit) { return GetIsFrozen(*Unit); });
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank && not bM_HasSeenFreezeStrike; ++Tank)
	{
		bM_HasSeenFreezeStrike = FRTSPlayers::GetOwningPlayerOfActor(*Tank) != Human && GetIsNear(**Tank, FreezePlace) && GetIsFrozen(**Tank);
	}
	if (not bM_HasHurtUnits && GetIsPromoted(Cared))
	{
		constexpr float Hurt = 0.4f;
		bM_HasHurtUnits = true;
		for (UHealthComponent* const Health : ListHealth(Cared))
		{
			Health->SetCurrentHealth(Health->GetMaxHealth() * Hurt);
		}
	}
	EmptyOre(Mission->GetVariable(AtmosphereVariable));
	UseUpEnergy(Mission->GetVariable(AtmosphereVariable));
}

void UWorldBuilderPlayTestSubsystem::EmptyOre(const int32 Points)
{
	using namespace WorldBuilderPlayTestAtmospherePrivate;
	UResourceComponent* const Ore = FindOre(*GetWorld());
	const bool bMustTakeRest = (Points & PointsForLowOre) != 0;
	if (not IsValid(Ore) || not Ore->StillContainsResources() || (bM_HasTakenOre && not bMustTakeRest))
	{
		return;
	}
	constexpr float FirstShare = 0.6f;
	const int32 Total = Ore->GetTotalAmount();
	// As one very large cut of a harvester.
	(void)Ore->HarvestResource(bM_HasTakenOre ? Total : FMath::CeilToInt32(Total * FirstShare), Total);
	bM_HasTakenOre = true;
}

void UWorldBuilderPlayTestSubsystem::UseUpEnergy(const int32 Points)
{
	using namespace WorldBuilderPlayTestAtmospherePrivate;
	const UPlayerResourceManager* const Wallet = FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(Wallet))
	{
		return;
	}
	const int32 Spare = Wallet->GetPlayerEnergySupply() - Wallet->GetPlayerEnergyDemand();
	if (M_EnergyTaken == 0 && Spare >= 0 && not Wallet->GetEnergyComponents().IsEmpty())
	{
		// Any building of the player, such as the headquarters.
		M_EnergyTakenFrom = Wallet->GetEnergyComponents()[0].Get();
		M_EnergyTaken = Spare + 1;
		M_EnergyTakenFrom->UpgradeEnergy(-M_EnergyTaken);
		return;
	}
	if (M_EnergyTakenFrom.IsValid() && (Points & PointsForEnergy) != 0)
	{
		M_EnergyTakenFrom->UpgradeEnergy(M_EnergyTaken);
		M_EnergyTakenFrom.Reset();
	}
}

void UWorldBuilderPlayTestSubsystem::CheckAtmosphere(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderPlayTestAtmospherePrivate;
	Check(Document.Mission.Triggers.ContainsByPredicate(GetIsAtmosphereTest), TEXT("mission_has_an_atmosphere_test"));
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const int32 Points = Mission->GetVariable(AtmosphereVariable);
	Check((Points & PointsForLowOre) != 0, TEXT("resources_run_low"), FString::FromInt(Points));
	Check((Points & PointsForNoOre) != 0, TEXT("resources_are_used_up"), FString::FromInt(Points));
	Check((Points & PointsForEnergy) != 0, TEXT("energy_runs_short"), FString::Printf(TEXT("%d, took %d"), Points, M_EnergyTaken));

	const TArray<AActor*> Cared = ListCared(*Mission, Document);
	FString Levels;
	for (const AActor* const Unit : Cared)
	{
		const URTSExperienceComp* const Experience = Unit->FindComponentByClass<URTSExperienceComp>();
		Levels += FString::Printf(TEXT("%s %d "), *Unit->GetName(), IsValid(Experience) ? Experience->GetCurrentLevel() : INDEX_NONE);
	}
	Check(GetIsPromoted(Cared), TEXT("units_are_promoted"), Levels);
	constexpr float WholePercent = 100.f;
	constexpr float RoundingPercent = 1.f;
	float Weakest = WholePercent;
	for (const UHealthComponent* const Health : ListHealth(Cared))
	{
		Weakest = FMath::Min(Weakest, Health->GetHealthPercentage() * WholePercent);
	}
	const bool bIsRepaired = bM_HasHurtUnits && (Points & PointsForRepair) != 0 && Weakest > RepairedPercent - RoundingPercent;
	Check(bIsRepaired, TEXT("units_are_repaired"), FString::Printf(TEXT("%d, the weakest has %.0f percent"), Points, Weakest));
	const bool bIsStillStopped = Cared.ContainsByPredicate([](const AActor* Unit) { return GetIsFrozen(*Unit); });
	Check(bM_HasSeenStop && not bIsStillStopped, TEXT("vehicles_stop_and_drive_on"));
	Check(bM_HasSeenFreezeStrike, TEXT("freeze_strike_hits"));
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(this);
	const bool bIsGivenBack = not Mission->GetScreen().GetIsHoldingView() && IsValid(Controller) && Controller->GetCanStartScreenTakeover();
	Check(bM_HasSeenHeldCamera && bIsGivenBack, TEXT("camera_is_held_and_given_back"),
	      FString::Printf(TEXT("seen %d, given back %d"), bM_HasSeenHeldCamera, bIsGivenBack));
	Check(Mission->GetScreen().GetMusicFollowsBattle(*GetWorld()), TEXT("music_follows_the_battle"));
	CheckLook(Document);
}

void UWorldBuilderPlayTestSubsystem::CheckLook(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderPlayTestAtmospherePrivate;
	constexpr float Close = 0.1f;
	UWorldBuilderPlaySubsystem* const Play = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>();
	const FWorldBuilderMapLook& Look = Play->GetMapLook();
	const FWorldBuilderLighting& Light = Look.GetLighting();
	const bool bIsWanted = FMath::IsNearlyEqual(Light.SunHeight, static_cast<float>(LastSunHeight), Close)
		&& FMath::IsNearlyEqual(Light.SunYaw, static_cast<float>(LastSunYaw), Close);
	Check(bM_HasSeenLightChange && not Look.GetIsLightChanging() && bIsWanted, TEXT("light_changes_and_settles"),
	      FString::Printf(TEXT("height %.1f, direction %.1f"), Light.SunHeight, Light.SunYaw));
	Check(Document.Ambience != LastAmbience && Look.GetAmbience() == LastAmbience, TEXT("background_sounds_change"),
	      FString::FromInt(static_cast<int32>(Look.GetAmbience())));
	const int32 Lamps = Play->GetLampLights() ? Play->GetLampLights()->GetShownCount() : 0;
	const int32 WantedLamps = CountAtEnd(Document.Mission, Document.Lamps, &FWorldBuilderLamp::bIsOffAtStart);
	Check(Lamps == WantedLamps, TEXT("lamps_go_on_and_off"), FString::Printf(TEXT("%d of %d"), Lamps, WantedLamps));
	const int32 Fog = Play->GetFogSheets() ? Play->GetFogSheets()->GetShownCount() : 0;
	const int32 WantedFog = CountAtEnd(Document.Mission, Document.Fog, &FWorldBuilderFog::bIsHiddenAtStart);
	Check(Fog == WantedFog, TEXT("fog_comes_and_goes"), FString::Printf(TEXT("%d of %d"), Fog, WantedFog));
}

#endif
