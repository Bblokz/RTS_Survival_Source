// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of the play test for the orders of triggers: where the units are that had to follow them.

#include "WorldBuilderPlayTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderPlayTestOrdersPrivate
{
	/** @return The vehicles of the player near a place. */
	TArray<ATankMaster*> ListVehicles(const UWorld& World, const FVector2D& Place, const double RadiusCm)
	{
		constexpr int32 Human = 1;
		TArray<ATankMaster*> Vehicles;
		for (TActorIterator<ATankMaster> Each(&World); Each; ++Each)
		{
			const bool bIsNear = FVector2D::Distance(FVector2D(Each->GetActorLocation()), Place) < RadiusCm;
			if (bIsNear && FRTSPlayers::GetOwningPlayerOfActor(*Each) == Human)
			{
				Vehicles.Add(*Each);
			}
		}
		return Vehicles;
	}
}

void UWorldBuilderPlayTestSubsystem::CheckOrders(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	using namespace WorldBuilderPlayTestOrdersPrivate;
	constexpr double NearEndCm = 2500.0;
	constexpr double OnPatrolCm = 5000.0;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	const FWorldBuilderVariable* const Variable = Document.Mission.Variables.FindByPredicate([](const FWorldBuilderVariable& Each)
	{
		return Each.Name == OrderVariable;
	});
	const int32 Points = Variable ? Mission->GetVariable(Variable->Id) : INDEX_NONE;
	Check(Points / PointsForBunker == 1, TEXT("squad_enters_the_bunker"), FString::FromInt(Points));
	Check(Points % PointsForBunker > 1, TEXT("patrol_comes_back"), FString::FromInt(Points));
	// It only goes there once it has been at the corner and its target is destroyed.
	const int32 AtEnd = ListVehicles(*GetWorld(), RowEnd, NearEndCm).Num();
	Check(AtEnd == 1, TEXT("orders_come_one_after_the_other"), FString::FromInt(AtEnd));
	const TArray<ATankMaster*> Patrol = ListVehicles(*GetWorld(), (PatrolStart + PatrolEnd) / 2.0, OnPatrolCm);
	const bool bStandsStill = Patrol.Num() == 1 && Patrol[0]->GetIsUnitIdle();
	Check(bStandsStill, TEXT("patrol_is_stopped"), FString::FromInt(Patrol.Num()));
}

void UWorldBuilderPlayTestSubsystem::CheckNothingSkipped(const FWorldBuilderDocument& Document)
{
	using namespace WorldBuilderEditorTestPlaces;
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	FString Skipped;
	for (int32 Index = 0; Index < Document.Mission.Triggers.Num(); ++Index)
	{
		const FString& Name = Document.Mission.Triggers[Index].Name;
		const bool bKnowsAll = Name.StartsWith(ValueTestName) || Name.StartsWith(FlowTestName) || Name.StartsWith(OrderTestName)
			|| Name.StartsWith(EventTestName);
		Skipped += bKnowsAll && Mission->MapTest_CountSkipped(Index) > 0 ? Name + TEXT(" ") : FString();
	}
	Check(Skipped.IsEmpty(), TEXT("no_action_is_left_out"), Skipped);
}

#endif
