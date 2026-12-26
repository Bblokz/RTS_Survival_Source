// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitUnstartedMove.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadUnstartedMoveOrderTest, "RTS.Squads.UnstartedMove.TriesThenPlacesThenReports",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadUnstartedMoveOrderTest::RunTest(const FString& Parameters)
{
	FSquadUnstartedMove Move;
	Move.Begin(FVector(100.0, 200.0, 0.0), FVector::ZeroVector);
	TestEqual(TEXT("The goal is kept"), Move.Goal, FVector(100.0, 200.0, 0.0));
	for (int32 Try = 1; Try < FSquadUnstartedMove::TriesOnTheSpot; ++Try)
	{
		TestTrue(TEXT("First he tries again where he stands"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::TryAgain);
	}
	TestTrue(TEXT("Then he is put beside his squad"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::PlaceNearMates);
	TestTrue(TEXT("Then the order is done"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::ReportDone);
	TestTrue(TEXT("He is never placed twice for one order"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::ReportDone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadUnstartedMoveNewOrderTest, "RTS.Squads.UnstartedMove.NewOrderStartsAgain",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadUnstartedMoveNewOrderTest::RunTest(const FString& Parameters)
{
	FSquadUnstartedMove Move;
	const FVector Spot(500.0, 0.0, 0.0);
	Move.Begin(FVector::ZeroVector, Spot);
	for (int32 Try = 0; Try <= FSquadUnstartedMove::TriesOnTheSpot; ++Try)
	{
		Move.NoteFailedTry();
	}
	Move.NotePlaced();
	Move.Begin(FVector::ForwardVector, Spot * 2.0);
	TestFalse(TEXT("A new order may place him again"), Move.GetWasPlaced());
	TestTrue(TEXT("From another spot a new order gets all its tries"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::TryAgain);
	Move.Begin(FVector::UpVector, Spot * 2.0);
	TestTrue(TEXT("From the same spot the tries go on"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::TryAgain);
	Move.Begin(FVector::RightVector, Spot * 2.0);
	TestTrue(TEXT("Repeated orders do not keep him there"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::PlaceNearMates);
	Move.NoteFailedTry();
	Move.Begin(FVector::RightVector, Spot * 2.0);
	TestTrue(TEXT("A later order may still place him"), Move.NoteFailedTry() == ESquadUnstartedMoveStep::PlaceNearMates);
	return true;
}

#endif
