// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the client's unit table (FRTSNetClientUnitTable): a prediction for an id without an actor is kept and
// drawn once the actor is found however long that takes, only the longest waiting of too many such units are
// dropped, a unit whose actor went away is dropped after a while, and a unit that is dropped in the middle of
// the table leaves the others findable.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientUnitTable.h"

namespace RTSNetClientUnitTableTestsPrivate
{
	FRTSNetUnitId MakeId(const uint64 Value)
	{
		FRTSNetUnitId UnitId;
		UnitId.Value = Value;
		return UnitId;
	}

	/** A standing unit at X, sent at a host time. */
	FRTSMovePrediction MakeStanding(const double TimeSeconds, const double X, const uint16 Sequence)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = TimeSeconds;
		Keyframe.Position = FVector(X, 0.0, 0.0);
		FRTSMovePrediction Prediction;
		Prediction.Sequence = Sequence;
		Prediction.AddKeyframe(Keyframe);
		return Prediction;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetClientUnitTableTest, "RTS.Net.State.ClientUnitTable",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetClientUnitTableTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetClientUnitTableTestsPrivate;
	FRTSNetClientUnitTable Table;
	// Local time 100: three units get a prediction before any actor is there and before a frame was drawn.
	for (const uint64 Id : {11ull, 12ull, 13ull})
	{
		const ERTSPredictionApplyResult Result = Table.ApplyPrediction(MakeId(Id), MakeStanding(50.0, 100.0 * Id, 0),
		                                                               false, 0.0, 100.0);
		TestTrue(TEXT("a prediction for an unknown id is kept"), Result == ERTSPredictionApplyResult::Applied);
	}
	TestEqual(TEXT("units held"), Table.Num(), 3);
	TestTrue(TEXT("no unit has an actor yet"), not Table.GetUnit(0).bIsBound && not Table.GetUnit(2).bIsBound);
	TestTrue(TEXT("an id that names no unit is refused"),
	         Table.ApplyPrediction(MakeId(0), MakeStanding(50.0, 0.0, 0), false, 0.0, 100.0)
	         == ERTSPredictionApplyResult::RejectedInvalid);
	TestTrue(TEXT("an empty prediction is refused"),
	         Table.ApplyPrediction(MakeId(14), FRTSMovePrediction(), false, 0.0, 100.0)
	         == ERTSPredictionApplyResult::RejectedInvalid && Table.Num() == 3);
	TestTrue(TEXT("the same prediction again is stale"),
	         Table.ApplyPrediction(MakeId(11), MakeStanding(50.0, 1100.0, 0), true, 50.0, 100.5)
	         == ERTSPredictionApplyResult::IgnoredStale);

	// The actor of unit 12 arrives a second later: what was kept is drawn.
	const int32 IndexOfTwelve = Table.FindUnitIndex(MakeId(12));
	TestTrue(TEXT("the actor is bound once"),
	         Table.NoteActorLookup(IndexOfTwelve, true, 101.0) == ERTSNetClientBindChange::Bound
	         && Table.NoteActorLookup(IndexOfTwelve, true, 101.1) == ERTSNetClientBindChange::None);
	const FRTSMoveSample Kept = Table.GetUnit(IndexOfTwelve).Timeline.Evaluate(50.5);
	TestTrue(TEXT("the prediction from before the actor is drawn"), Kept.bIsValid && Kept.Position.X == 1200.0);
	for (const int32 OtherIndex : {Table.FindUnitIndex(MakeId(11)), Table.FindUnitIndex(MakeId(13))})
	{
		TestTrue(TEXT("a unit without an actor waits"),
		         Table.NoteActorLookup(OtherIndex, false, 101.0) == ERTSNetClientBindChange::None);
	}

	// A unit that never had an actor waits for it however long: its one prediction is all the host sends for a
	// unit that stands still.
	TestEqual(TEXT("a unit that waits for its first actor does not expire"), Table.RemoveExpired(5000.0), 0);
	TestTrue(TEXT("two units wait for their first actor"), Table.Num() == 3 && Table.GetNumNeverBound() == 2);
	const int32 IndexOfThirteen = Table.FindUnitIndex(MakeId(13));
	TestTrue(TEXT("an actor that comes late is bound"),
	         Table.NoteActorLookup(IndexOfThirteen, true, 5001.0) == ERTSNetClientBindChange::Bound
	         && Table.GetUnit(IndexOfThirteen).Timeline.Evaluate(50.5).Position.X == 1300.0
	         && Table.GetNumNeverBound() == 1);

	// An actor that was there and went away was destroyed: its unit is dropped after five seconds. One that
	// comes back within them is bound again, the timeline kept.
	TestTrue(TEXT("a lost actor is noted"),
	         Table.NoteActorLookup(IndexOfThirteen, false, 5010.0) == ERTSNetClientBindChange::Lost);
	TestTrue(TEXT("another lost actor is noted"),
	         Table.NoteActorLookup(IndexOfTwelve, false, 5010.0) == ERTSNetClientBindChange::Lost);
	TestEqual(TEXT("a lost unit is kept for a while"), Table.RemoveExpired(5014.0), 0);
	TestTrue(TEXT("the actor is bound again"),
	         Table.NoteActorLookup(IndexOfTwelve, true, 5014.5) == ERTSNetClientBindChange::Bound);
	TestEqual(TEXT("the unit whose actor stayed away is dropped"), Table.RemoveExpired(5015.1), 1);
	TestTrue(TEXT("the others are still held and findable"),
	         Table.Num() == 2 && Table.FindUnitIndex(MakeId(13)) == INDEX_NONE
	         && Table.FindUnitIndex(MakeId(12)) != INDEX_NONE && Table.FindUnitIndex(MakeId(11)) != INDEX_NONE
	         && Table.GetUnit(Table.FindUnitIndex(MakeId(12))).UnitId.Value == 12
	         && Table.GetUnit(Table.FindUnitIndex(MakeId(11))).UnitId.Value == 11);
	TestEqual(TEXT("a bound unit never expires"), Table.RemoveExpired(9000.0), 0);
	const int32 BoundIndex = Table.FindUnitIndex(MakeId(12));
	TestTrue(TEXT("the timeline outlived the gap"), Table.GetUnit(BoundIndex).Timeline.Evaluate(50.5).bIsValid);

	// A prediction that must be jumped to: the first of a unit, a teleport, a new stay (epoch).
	TestTrue(TEXT("the first prediction of a unit is a jump"),
	         Table.GetUnit(BoundIndex).bHasJumpPending && Table.GetUnit(BoundIndex).JumpAtHostSeconds == 50.0);
	Table.GetUnit(BoundIndex).bHasJumpPending = false;
	Table.ApplyPrediction(MakeId(12), MakeStanding(60.0, 1210.0, 1), true, 59.0, 9000.0);
	TestFalse(TEXT("a correction within a stay is driven to"), Table.GetUnit(BoundIndex).bHasJumpPending);
	FRTSMovePrediction NewStay = MakeStanding(70.0, 5000.0, 2);
	NewStay.Epoch = 1;
	Table.ApplyPrediction(MakeId(12), NewStay, true, 69.0, 9000.0);
	TestTrue(TEXT("a new stay is jumped to at its time"),
	         Table.GetUnit(BoundIndex).bHasJumpPending && Table.GetUnit(BoundIndex).JumpAtHostSeconds == 70.0);
	Table.GetUnit(BoundIndex).bHasJumpPending = false;
	FRTSMovePrediction Teleport = MakeStanding(80.0, 9000.0, 3);
	Teleport.Epoch = 1;
	Teleport.bIsTeleport = true;
	Table.ApplyPrediction(MakeId(12), Teleport, true, 79.0, 9000.0);
	TestTrue(TEXT("a teleport is jumped to at its time"),
	         Table.GetUnit(BoundIndex).bHasJumpPending && Table.GetUnit(BoundIndex).JumpAtHostSeconds == 80.0);

	// A new time base: the keyframes go, the units stay.
	Table.ResetTimelines();
	TestTrue(TEXT("a reset empties the timelines"),
	         Table.Num() == 2 && not Table.GetUnit(BoundIndex).Timeline.Evaluate(80.5).bIsValid
	         && Table.GetUnit(BoundIndex).bIsBound && not Table.GetUnit(BoundIndex).bHasJumpPending);
	const FRTSNetClientUnitTableStats& Stats = Table.GetStats();
	TestTrue(TEXT("the counters"),
	         Stats.PredictionsApplied == 6 && Stats.PredictionsStale == 1 && Stats.PredictionsRejected == 2
	         && Stats.UnitsBound == 3 && Stats.UnitsLost == 2 && Stats.UnitsExpired == 1 && Stats.UnitsPushedOut == 0);

	// More units that never had an actor than the table keeps: the ones that wait longest go.
	FRTSNetClientUnitTable Crowded;
	constexpr int32 NumTooMany = 3;
	constexpr uint64 FirstCrowdId = 1000;
	const int32 NumCrowd = FRTSNetClientUnitTable::MaxUnitsNeverBound + NumTooMany;
	Crowded.ApplyPrediction(MakeId(999), MakeStanding(50.0, 0.0, 0), false, 0.0, 99.0);
	Crowded.NoteActorLookup(0, true, 99.5);
	for (int32 Index = 0; Index < NumCrowd; ++Index)
	{
		Crowded.ApplyPrediction(MakeId(FirstCrowdId + Index), MakeStanding(50.0, 10.0 * Index, 0), false, 0.0,
		                        100.0 + Index);
	}
	TestEqual(TEXT("the units over the limit are dropped"), Crowded.RemoveExpired(100.0 + NumCrowd), NumTooMany);
	bool bOldestWentOnly = Crowded.FindUnitIndex(MakeId(999)) != INDEX_NONE;
	for (int32 Index = 0; Index < NumCrowd; ++Index)
	{
		const bool bIsHeld = Crowded.FindUnitIndex(MakeId(FirstCrowdId + Index)) != INDEX_NONE;
		bOldestWentOnly = bOldestWentOnly && bIsHeld == (Index >= NumTooMany);
	}
	TestTrue(TEXT("the longest waiting went, the bound unit and the newer ones stayed"), bOldestWentOnly);
	TestTrue(TEXT("the table is at its limit"),
	         Crowded.GetNumNeverBound() == FRTSNetClientUnitTable::MaxUnitsNeverBound
	         && Crowded.Num() == FRTSNetClientUnitTable::MaxUnitsNeverBound + 1
	         && Crowded.GetStats().UnitsPushedOut == NumTooMany);
	return true;
}

#endif
