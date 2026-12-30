// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitUnstartedMove.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadPlannedMoveOverStairsTest, "RTS.Squads.UnstartedMove.StepsOverHisGoalBesideTheStairs",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadPlannedMoveOverStairsTest::RunTest(const FString& Parameters)
{
	FSquadUnitPlannedMoveWatch Watch;
	TestFalse(TEXT("On the last steps he is still on his way"), Watch.NoteNearGoal(true, true, 1.0f, 2.0f));
	TestFalse(TEXT("However long that takes"), Watch.NoteNearGoal(true, true, 9.0f, 2.0f));
	TestFalse(TEXT("The time starts on the open floor"), Watch.NoteNearGoal(true, false, 10.0f, 2.0f));
	TestFalse(TEXT("He steps back over the stairs"), Watch.NoteNearGoal(true, true, 11.0f, 2.0f));
	TestFalse(TEXT("Never ends his walk there"), Watch.NoteNearGoal(true, true, 12.5f, 2.0f));
	TestTrue(TEXT("But does on the floor, without waiting again"), Watch.NoteNearGoal(true, false, 13.0f, 2.0f));
	TestFalse(TEXT("Then the time starts again"), Watch.NoteNearGoal(true, false, 13.5f, 2.0f));
	TestFalse(TEXT("Who walks away is no longer near"), Watch.NoteNearGoal(false, false, 15.0f, 2.0f));
	TestFalse(TEXT("And starts anew"), Watch.NoteNearGoal(true, false, 16.0f, 2.0f));
	return true;
}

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadUnstartedMoveHeldUpTest, "RTS.Squads.UnstartedMove.HeldUpTwiceAtTheSameSpot",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadUnstartedMoveHeldUpTest::RunTest(const FString& Parameters)
{
	FSquadUnstartedMove Move;
	Move.Begin(FVector::ZeroVector, FVector::ForwardVector);
	const FVector Stairs(500.0, 0.0, 180.0);
	TestFalse(TEXT("The first time he walks on"), Move.NoteHeldUpAt(Stairs));
	TestTrue(TEXT("The second time that does not help"), Move.NoteHeldUpAt(Stairs + FVector(10.0, 5.0, 3.0)));
	TestFalse(TEXT("Another spot is a first time again"), Move.NoteHeldUpAt(Stairs + FVector(200.0, 0.0, 140.0)));
	Move.Begin(FVector::ZeroVector, Stairs);
	TestFalse(TEXT("A new order starts afresh"), Move.NoteHeldUpAt(Stairs + FVector(200.0, 0.0, 140.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadUnstartedMoveUnderPathTest, "RTS.Squads.UnstartedMove.StandsUnderHisPath",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadUnstartedMoveUnderPathTest::RunTest(const FString& Parameters)
{
	FSquadUnstartedMove Move;
	Move.Begin(FVector::ZeroVector, FVector::ForwardVector);
	const FVector TopOfStairs(0.0, 0.0, 360.0);
	const FVector SideOfStairs(180.0, 0.0, 0.0);
	TestFalse(TEXT("A long way up ahead is no reason to act"), Move.NoteOtherFloorThanPath(FVector(900.0, 0.0, 0.0), TopOfStairs, 10.0));
	TestFalse(TEXT("He gets nearer"), Move.NoteOtherFloorThanPath(FVector(500.0, 0.0, 0.0), TopOfStairs, 11.9));
	TestFalse(TEXT("And nearer"), Move.NoteOtherFloorThanPath(SideOfStairs, TopOfStairs, 13.8));
	TestFalse(TEXT("There he pushes against the stairs, for a moment"),
	          Move.NoteOtherFloorThanPath(SideOfStairs + FVector(-30.0, 20.0, 0.0), TopOfStairs, 15.0));
	TestTrue(TEXT("Who comes no nearer gets a new path"), Move.NoteOtherFloorThanPath(SideOfStairs, TopOfStairs, 15.9));
	TestFalse(TEXT("And time to walk it"), Move.NoteOtherFloorThanPath(SideOfStairs, TopOfStairs, 16.0));
	TestFalse(TEXT("A new path point starts the time again"), Move.NoteOtherFloorThanPath(SideOfStairs, FVector(400.0, 0.0, 720.0), 18.5));
	Move.NoteOnPath();
	TestFalse(TEXT("So does being on the way again"), Move.NoteOtherFloorThanPath(SideOfStairs, FVector(400.0, 0.0, 720.0), 21.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadMoveReportTest, "RTS.Squads.UnstartedMove.ReportsHisMoveOnce",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadMoveReportTest::RunTest(const FString& Parameters)
{
	FSquadMoveReport Report;
	Report.BeginMove();
	TestTrue(TEXT("A walk cut short by evasion still owes its report"), Report.NoteReport(EAbilityID::IdIdle, EAbilityID::IdMove));
	Report.BeginMove();
	TestTrue(TEXT("He arrives"), Report.NoteReport(EAbilityID::IdMove, EAbilityID::IdMove));
	TestFalse(TEXT("He reloads while a mate still climbs"), Report.NoteReport(EAbilityID::IdIdle, EAbilityID::IdMove));
	TestFalse(TEXT("And again"), Report.NoteReport(EAbilityID::IdIdle, EAbilityID::IdMove));
	TestTrue(TEXT("Other orders of the squad are not touched"), Report.NoteReport(EAbilityID::IdIdle, EAbilityID::IdRepair));
	Report.BeginMove();
	TestTrue(TEXT("The next move counts again"), Report.NoteReport(EAbilityID::IdMove, EAbilityID::IdMove));
	return true;
}

#endif
