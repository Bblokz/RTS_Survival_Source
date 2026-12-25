// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of the play test for actions that find their place in the match: whether each was where it had to be.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderPlayTestPlacesPrivate
{
	using namespace WorldBuilderEditorTestPlaces;

	constexpr double NearCm = 1500.0;

	int32 FindPlaceTest(const FWorldBuilderDocument& Document, const TCHAR* const Name)
	{
		return Document.Mission.Triggers.IndexOfByPredicate([Name](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.Name == FString::Printf(TEXT("%s: %s"), PlaceTestName, Name);
		});
	}

	/** @return How far the nearest unit of the player is from a place. */
	double GetDistanceToUnits(const UWorld& World, const FVector2D& Place)
	{
		constexpr uint8 Human = 1;
		const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&World);
		TArray<AActor*> Actors;
		if (IsValid(Units))
		{
			Actors.Append(TArray<AActor*>(Units->GetSquadUnitsOfPlayer(Human)));
			Actors.Append(TArray<AActor*>(Units->GetPlayerTanks(Human)));
		}
		double Nearest = TNumericLimits<double>::Max();
		for (const AActor* const Actor : Actors)
		{
			Nearest = IsValid(Actor) ? FMath::Min(Nearest, FVector2D::Distance(FVector2D(Actor->GetActorLocation()), Place)) : Nearest;
		}
		return Nearest;
	}
}

void UWorldBuilderPlayTestSubsystem::WatchPlaces()
{
	using namespace WorldBuilderPlayTestPlacesPrivate;
	for (TActorIterator<ASupplyCratePickup> Crate(GetWorld()); Crate; ++Crate)
	{
		const int32 Amount = Crate->GetCrateResources().FindRef(ERTSResourceType::Resource_Metal);
		if (not M_SeenCrates.Contains(Amount))
		{
			M_SeenCrates.Add(Amount, FVector2D(Crate->GetActorLocation()));
		}
	}
	for (TActorIterator<AParachutedResourcePayload> Crate(GetWorld()); Crate; ++Crate)
	{
		// They fall straight down. A unit that stands there takes the crate before anybody can see it on the ground.
		M_FallingCrates.Add(FVector2D(Crate->GetActorLocation()).IntPoint());
	}
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const TOptional<FVector2D> Found = Mission->MapTest_FindLastPlace(FindPlaceTest(*M_WatchedMap, PlaceOfFound));
	if (Found && not M_DistanceToFound)
	{
		// Right after the search: later the units have moved.
		M_DistanceToFound = GetDistanceToUnits(*GetWorld(), *Found);
		M_NearestToGift = GetDistanceToUnits(*GetWorld(), GiftPlace);
	}
}

void UWorldBuilderPlayTestSubsystem::CheckPlaces(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderPlayTestPlacesPrivate;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const auto Find = [&Document, Mission](const TCHAR* const Name) { return Mission->MapTest_FindLastPlace(FindPlaceTest(Document, Name)); };
	/** @param Amount Of the crate that must have come down there. */
	const auto CheckPlace = [this](const FString& Name, const TOptional<FVector2D>& Place, const bool bIsRight, const int32 Amount)
	{
		const FVector2D* const Crate = M_SeenCrates.Find(Amount);
		const bool bHasFallen = Place && M_FallingCrates.Contains(Place->IntPoint());
		const bool bHasCrate = bHasFallen || (Place && Crate && FVector2D::Distance(*Crate, *Place) < NearCm);
		Check(Place && bIsRight && bHasCrate, Name, FString::Printf(TEXT("%s, crate %s"), Place ? *Place->ToString() : TEXT("no place"),
		                                                            Crate ? *Crate->ToString() : TEXT("not seen")));
	};
	const FWorldBuilderPoint* const Clearing = Document.Mission.Points.FindByPredicate([](const FWorldBuilderPoint& Point)
	{
		return Point.Position == CratePlace;
	});
	const TOptional<FVector2D> InRegion = Find(PlaceInRegion);
	const bool bIsInside = InRegion && Clearing && Clearing->GetContains(*InRegion) && *InRegion != CratePlace;
	CheckPlace(TEXT("random_place_in_region"), InRegion, bIsInside, RegionCrate);
	CheckPlace(TEXT("same_place_as_before"), InRegion, bIsInside, SameCrate);
	const TOptional<FVector2D> Between = Find(PlaceBetween);
	constexpr double ToleranceCm = 1.0;
	const bool bIsBetween = Between
		&& WorldBuilderPlaces::GetClosestOnLine(GiftPlace, CratePlace, *Between).Equals(*Between, ToleranceCm);
	CheckPlace(TEXT("random_place_between_points"), Between, bIsBetween, BetweenCrate);
	const TOptional<FVector2D> OnLine = Find(PlaceOnLine);
	const FVector2D Closest = WorldBuilderPlaces::GetClosestOnLine(CratePlace, RallyPlace, FreezePlace);
	CheckPlace(TEXT("closest_place_on_a_line"), OnLine, OnLine && OnLine->Equals(Closest, ToleranceCm), LineCrate);
	CheckPlacesOfUnits(Document);
}

void UWorldBuilderPlayTestSubsystem::CheckValues(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	constexpr double NearDuelCm = 3000.0;
	// A plane lets the units down beside the place.
	constexpr double NearLandingCm = 6000.0;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const auto CheckNear = [this, &Document, Mission](const TCHAR* const Name, const FVector2D& Wanted, const double RadiusCm)
	{
		const int32 Trigger = Document.Mission.Triggers.IndexOfByPredicate([Name](const FWorldBuilderTrigger& Each)
		{
			return Each.Name == FString::Printf(TEXT("%s: %s"), ValueTestName, Name);
		});
		const TOptional<FVector2D> Place = Mission->MapTest_FindLastPlace(Trigger);
		Check(Place && FVector2D::Distance(*Place, Wanted) < RadiusCm, FString::Printf(TEXT("value_of_%s"), Name).Replace(TEXT(" "), TEXT("_")),
		      Place ? Place->ToString() : TEXT("no place"));
	};
	CheckNear(ValueOfMade, DuelEnemyPlace, NearDuelCm);
	CheckNear(ValueOfAttacker, DuelEnemyPlace, NearDuelCm);
	CheckNear(ValueOfFlown, RallyPlace, NearLandingCm);
}

void UWorldBuilderPlayTestSubsystem::CheckFlow(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const auto Get = [&Document, Mission](const TCHAR* const Name)
	{
		const FWorldBuilderVariable* const Variable = Document.Mission.Variables.FindByPredicate([Name](const FWorldBuilderVariable& Each)
		{
			return Each.Name == Name;
		});
		return Variable ? Mission->GetVariable(Variable->Id) : INDEX_NONE;
	};
	const int32 Result = Get(FlowVariable);
	Check(Result == FlowResult, TEXT("loop_timer_and_wait_give_the_number"), FString::Printf(TEXT("%d of %d"), Result, FlowResult));
	const int32 Units = Get(FlowUnits);
	Check(Units > 0 && Units == Get(FlowMatching), TEXT("one_round_for_each_unit"), FString::Printf(TEXT("%d of %d"), Units, Get(FlowMatching)));
}

void UWorldBuilderPlayTestSubsystem::CheckPlacesOfUnits(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderPlayTestPlacesPrivate;
	constexpr double ForceCm = 3000.0;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const auto Find = [&Document, Mission](const TCHAR* const Name) { return Mission->MapTest_FindLastPlace(FindPlaceTest(Document, Name)); };
	const auto CheckNear = [this](const FString& Name, const TOptional<FVector2D>& Place, const FVector2D& Wanted)
	{
		Check(Place && FVector2D::Distance(*Place, Wanted) < ForceCm, Name, Place ? Place->ToString() : TEXT("no place"));
	};
	CheckNear(TEXT("place_of_a_force"), Find(PlaceOfForce), CarePlace);
	CheckNear(TEXT("place_of_an_enemy_that_fits"), Find(PlaceOfEnemy), StrikePlace);
	const TOptional<FVector2D> Found = Find(PlaceOfFound);
	const double FromGift = Found ? FVector2D::Distance(*Found, GiftPlace) : 0.0;
	Check(Found && M_DistanceToFound.Get(ForceCm) < NearCm && FromGift < M_NearestToGift + NearCm, TEXT("place_of_the_nearest_unit"),
	      FString::Printf(TEXT("%s, unit at %.0f cm, %.0f and %.0f cm from the gift"), Found ? *Found->ToString() : TEXT("no place"),
	                      M_DistanceToFound.Get(-1.0), FromGift, M_NearestToGift));
	Check(FindPlaceTest(Document, PlaceOfNobody) != INDEX_NONE && not Find(PlaceOfNobody), TEXT("no_unit_no_action"));
}

#endif
