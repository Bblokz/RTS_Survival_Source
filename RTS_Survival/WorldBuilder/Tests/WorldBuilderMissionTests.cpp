// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleTextTiming.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderMissionTestsPrivate
{
	constexpr float HalfMinute = 0.5f;
	constexpr int32 Done = FWorldBuilderObjectiveProgress::Done;
	constexpr int32 Lost = FWorldBuilderObjectiveProgress::Lost;

	FWorldBuilderObjective MakeObjective(const EWorldBuilderObjectiveKind Kind, const float Minutes = 0.f)
	{
		FWorldBuilderObjective Objective;
		Objective.Title = TEXT("Test");
		Objective.Kind = Kind;
		Objective.Minutes = Minutes;
		return Objective;
	}

	FWorldBuilderPoint MakeRegion(const int32 Key, const EWorldBuilderRegionShape Shape, const FVector2D& Position,
	                              const FVector2D& HalfSize)
	{
		FWorldBuilderPoint Region;
		Region.Key = Key;
		Region.Name = FString::Printf(TEXT("Region %d"), Key);
		Region.Position = Position;
		Region.Shape = Shape;
		Region.HalfSize = HalfSize;
		return Region;
	}

	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	TSharedRef<FWorldBuilderDocument> MakeMission()
	{
		// A map file only loads with a size that the dialog for a new map offers.
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), ComponentsPerSide);
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		Document->Header.Type = EWorldBuilderMapType::Mission;
		return Document;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectiveProgressTest, "RTS.WorldBuilder.ObjectiveProgress",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectiveProgressTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	const FWorldBuilderObjective Destroy = MakeObjective(EWorldBuilderObjectiveKind::Destroy);
	FWorldBuilderObjectiveProgress Progress;
	Progress.Advance(Destroy, {3, 0, 0, 0}, 1.f);
	TestEqual(TEXT("Destroy counts targets"), Progress.Left, 3);
	Progress.Advance(Destroy, {0, 0, 0, 0}, 1.f);
	TestEqual(TEXT("Destroy is done without targets"), Progress.Left, Done);

	Progress = {};
	const FWorldBuilderObjective Reach = MakeObjective(EWorldBuilderObjectiveKind::Reach);
	Progress.Advance(Reach, {0, 0, 0, 2}, 1.f);
	TestEqual(TEXT("The enemy does not reach for the player"), Progress.Left, 1);
	Progress.Advance(Reach, {0, 0, 1, 2}, 1.f);
	Progress.Advance(Reach, {0, 0, 0, 0}, 1.f);
	TestEqual(TEXT("Reached stays reached"), Progress.Left, Done);

	Progress = {};
	const FWorldBuilderObjective Hold = MakeObjective(EWorldBuilderObjectiveKind::Hold, HalfMinute);
	Progress.Advance(Hold, {0, 0, 1, 0}, 10.f);
	TestEqual(TEXT("Hold counts down"), Progress.Left, 20);
	Progress.Advance(Hold, {0, 0, 1, 1}, 10.f);
	Progress.Advance(Hold, {0, 0, 0, 0}, 10.f);
	TestEqual(TEXT("Hold waits while the enemy is there or nobody is"), Progress.Left, 20);
	Progress.Advance(Hold, {0, 0, 1, 0}, 25.f);
	TestEqual(TEXT("Hold is done"), Progress.Left, Done);

	Progress = {};
	const FWorldBuilderObjective Survive = MakeObjective(EWorldBuilderObjectiveKind::Survive, HalfMinute);
	Progress.Advance(Survive, {}, 29.5f);
	TestEqual(TEXT("Survive shows the last second"), Progress.Left, 1);
	Progress.Advance(Survive, {}, 1.f);
	TestEqual(TEXT("Survive is done"), Progress.Left, Done);

	Progress = {};
	const FWorldBuilderObjective Protect = MakeObjective(EWorldBuilderObjectiveKind::Protect);
	Progress.Advance(Protect, {1, 0, 0, 0}, 1.f);
	TestEqual(TEXT("Protect counts what stands"), Progress.Left, 1);
	Progress.Advance(Protect, {2, 0, 0, 0}, 1.f);
	TestEqual(TEXT("A force that comes later is protected too"), Progress.Left, 2);
	Progress.Advance(Protect, {1, 1, 0, 0}, 1.f);
	Progress.Advance(Protect, {2, 0, 0, 0}, 1.f);
	TestEqual(TEXT("One lost target is one too many"), Progress.Left, Lost);

	Progress = {};
	Progress.Begin({1, 1, 0, 0});
	Progress.Advance(Protect, {1, 1, 0, 0}, 1.f);
	TestEqual(TEXT("What fell before it began does not count"), Progress.Left, 1);
	Progress.Begin({0, 2, 0, 0});
	Progress.Advance(Protect, {0, 2, 0, 0}, 1.f);
	TestEqual(TEXT("Unless everything fell"), Progress.Left, Lost);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOutcomeTest, "RTS.WorldBuilder.Outcome",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOutcomeTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	const TArray<FWorldBuilderObjective> Objectives = {
		MakeObjective(EWorldBuilderObjectiveKind::Destroy), MakeObjective(EWorldBuilderObjectiveKind::Protect)
	};
	const auto GetOutcome = [&Objectives](const TArray<int32>& Left)
	{
		return WorldBuilderObjectives::GetOutcome(Objectives, Left);
	};
	TestTrue(TEXT("Open before the objectives start"), GetOutcome({}) == EWorldBuilderOutcome::Open);
	TestTrue(TEXT("Open while a target stands"), GetOutcome({1, 2}) == EWorldBuilderOutcome::Open);
	TestTrue(TEXT("Protecting for the whole match does not hold up the victory"), GetOutcome({Done, 2}) == EWorldBuilderOutcome::Won);
	TestTrue(TEXT("A lost building loses"), GetOutcome({Done, Lost}) == EWorldBuilderOutcome::Lost);
	TestTrue(TEXT("Protecting alone never ends"),
	         WorldBuilderObjectives::GetOutcome({Objectives[1]}, {2}) == EWorldBuilderOutcome::Open);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderRegionTest, "RTS.WorldBuilder.Regions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	const FVector2D Middle(5000.0, 0.0);
	const FWorldBuilderPoint Circle = MakeRegion(1, EWorldBuilderRegionShape::Circle, Middle, FVector2D(1000.0));
	const FWorldBuilderPoint Box = MakeRegion(2, EWorldBuilderRegionShape::Box, Middle, FVector2D(1000.0, 3000.0));
	const FVector2D Corner = Middle + FVector2D(900.0, 900.0);
	TestFalse(TEXT("The corner of its square is outside a circle"), Circle.GetContains(Corner));
	TestTrue(TEXT("It is inside a box"), Box.GetContains(Corner));
	TestTrue(TEXT("The long side of a box"), Box.GetContains(Middle + FVector2D(0.0, 2900.0)));
	TestFalse(TEXT("Past the short side of a box"), Box.GetContains(Middle + FVector2D(1100.0, 0.0)));
	TestFalse(TEXT("A point contains nothing"),
	          MakeRegion(3, EWorldBuilderRegionShape::None, Middle, FVector2D::ZeroVector).GetContains(Middle));

	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	FWorldBuilderPoint Source = Box;
	Source.Key = Document->TakeKey();
	Document->Mission.Points = {Source};
	FWorldBuilderMirrorOptions Options;
	Options.Way = EWorldBuilderMirrorWay::TurnFour;
	Options.Side = EWorldBuilderMirrorSide::NorthEast;
	Options.bForces = true;
	Document->Mission.Points[0].Position = FVector2D(5000.0, 4000.0);
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(Options, [](FName) { return FVector2D::ZeroVector; }, *Document, Edit);
	const TArray<FWorldBuilderPoint>& Points = Document->Mission.Points;
	TestEqual(TEXT("A quarter of the map gives four regions"), Points.Num(), 4);
	int32 Turned = 0;
	for (const FWorldBuilderPoint& Point : Points)
	{
		Turned += Point.HalfSize == FVector2D(3000.0, 1000.0) ? 1 : 0;
		TestTrue(TEXT("Every copy is a box"), Point.Shape == EWorldBuilderRegionShape::Box);
	}
	TestEqual(TEXT("Two of them lie the other way"), Turned, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMissionFileTest, "RTS.WorldBuilder.MissionFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMissionFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMission();
	FWorldBuilderMission& Mission = Document->Mission;
	const int32 Place = Document->TakeKey();
	Mission.Points = {MakeRegion(Place, EWorldBuilderRegionShape::Box, FVector2D(1000.0, 2000.0), FVector2D(400.0, 900.0))};
	FWorldBuilderGroup Group;
	Group.Key = Document->TakeKey();
	Group.Units = {{TEXT("anything"), 1}};
	Group.MinDifficulty = ERTSGameDifficulty::Hard;
	FWorldBuilderGroup Own;
	Own.Key = Document->TakeKey();
	Own.Type = EWorldBuilderGroupType::Own;
	Own.Units = {{TEXT("anything"), 2}};
	Own.bForSecondPlayer = true;
	Mission.Groups = {Group, Own};
	Mission.Objectives = {MakeObjective(EWorldBuilderObjectiveKind::Hold, 2.5f), MakeObjective(EWorldBuilderObjectiveKind::Survive, 4.f)};
	Mission.Objectives[0].PointKey = Place;
	Mission.PlayerRules.bSetsResources = true;
	Mission.PlayerRules.Metal = 1250;
	Mission.PlayerRules.SetIsBlocked(EWorldBuilderUnitKind::HeavyTanks, true);
	FWorldBuilderStatement Message = MakeMessage(TEXT("Test"));
	Message.Speaker = ERTSPortraitTypes::SovietMosin;
	FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::UnitsEnter, Place)}, {
		                                           MakeStatement(EKind::RevealRegion, Place), MakeStatement(EKind::StartObjective, 1), Message
	                                           });
	Mission.Triggers = {Trigger};
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("The file loads: ") + Error.ToString(), Loaded.IsValid()))
	{
		return false;
	}
	const FWorldBuilderMission& Read = Loaded->Mission;
	const bool bHasAll = Read.Points.Num() == 1 && Read.Groups.Num() == 2 && Read.Objectives.Num() == 2;
	if (not TestTrue(TEXT("Everything is there"), bHasAll))
	{
		return false;
	}
	TestTrue(TEXT("The region keeps its shape"), Read.Points[0].Shape == EWorldBuilderRegionShape::Box
	         && Read.Points[0].HalfSize == FVector2D(400.0, 900.0));
	TestEqual(TEXT("The objective keeps its region"), Read.Objectives[0].PointKey, Read.Points[0].Key);
	TestTrue(TEXT("The objectives keep kind and time"), Read.Objectives[0].Kind == EWorldBuilderObjectiveKind::Hold
	         && Read.Objectives[0].Minutes == 2.5f && Read.Objectives[1].Minutes == 4.f);
	TestTrue(TEXT("The force keeps its difficulty"), Read.Groups[0].MinDifficulty == ERTSGameDifficulty::Hard);
	TestTrue(TEXT("The player's units keep their owner"), Read.Groups[1].GetIsOwn() && Read.Groups[1].bForSecondPlayer
	         && not Read.Groups[0].bForSecondPlayer);
	TestTrue(TEXT("The player settings come back"), Read.PlayerRules == Mission.PlayerRules);
	if (not TestEqual(TEXT("The trigger is there"), Read.Triggers.Num(), 1))
	{
		return false;
	}
	Trigger.Events[0].PointKey = Read.Points[0].Key;
	Trigger.Actions[0].PointKey = Read.Points[0].Key;
	TestTrue(TEXT("The trigger comes back"), Read.Triggers[0] == Trigger);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerTest, "RTS.WorldBuilder.Triggers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	constexpr int32 WaveKey = 7;
	FWorldBuilderMission Mission;
	Mission.Objectives = {
		MakeObjective(EWorldBuilderObjectiveKind::Survive, 1.f), MakeObjective(EWorldBuilderObjectiveKind::Survive, 1.f),
		MakeObjective(EWorldBuilderObjectiveKind::Survive, 1.f)
	};
	// The second objective waits for the first one, and the third one for itself.
	const FWorldBuilderTrigger Second = MakeTrigger(1, {MakeStatement(EKind::ObjectiveCompleted, 0)}, {
		                                                MakeStatement(EKind::StartObjective, 1), MakeStatement(EKind::SendForce, WaveKey)
	                                                });
	const FWorldBuilderTrigger Third = MakeTrigger(2, {MakeStatement(EKind::ObjectiveCompleted, 2)},
	                                               {MakeStatement(EKind::StartObjective, 2)});
	FWorldBuilderGroup Wave;
	Wave.Key = WaveKey;
	Wave.Type = EWorldBuilderGroupType::AttackWave;
	Mission.Groups = {Wave};
	Mission.Triggers = {Third, Second};
	TestTrue(TEXT("The wave waits"), WorldBuilderTriggers::GetIsForceHeld(Mission, WaveKey));
	TestFalse(TEXT("The first objective does not wait"), WorldBuilderTriggers::GetIsObjectiveHeld(Mission, 0));
	TestTrue(TEXT("The second objective waits"), WorldBuilderTriggers::GetIsObjectiveHeld(Mission, 1));
	const TArray<bool> Possible = WorldBuilderTriggers::ListPossible(Mission);
	TestTrue(TEXT("Only a circle can never happen"), Possible.Num() > 1 && not Possible[0] && Possible[1]);
	TestTrue(TEXT("The second objective can start"), WorldBuilderTriggers::GetCanObjectiveStart(Mission, Possible, 1));
	TestFalse(TEXT("The third objective cannot"), WorldBuilderTriggers::GetCanObjectiveStart(Mission, Possible, 2));
	Mission.Objectives.RemoveAt(0);
	WorldBuilderTriggers::ForgetObjective(Mission, 0);
	TestTrue(TEXT("Triggers follow their objectives"), Mission.Triggers[1].Events[0].Objective == INDEX_NONE
	         && Mission.Triggers[1].Actions[0].Objective == 0 && Mission.Triggers[0].Actions[0].Objective == 1);
	TestFalse(TEXT("Spaces are no message"), WorldBuilderStatements::GetIsComplete(MakeMessage(TEXT("   "))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnForceTest, "RTS.WorldBuilder.OwnForces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnForceTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	constexpr int32 OwnKey = 3;
	FWorldBuilderGroup Own;
	Own.Key = OwnKey;
	Own.Type = EWorldBuilderGroupType::Own;
	Own.Position = FVector2D(500.0, 0.0);
	Own.Units.AddDefaulted();
	Own.FirstMinutes = 0.f;
	Own.MinDifficulty = ERTSGameDifficulty::Brutal;
	TestTrue(TEXT("The player's units come at every difficulty"), Own.GetComesAt(ERTSGameDifficulty::NewToRTS));
	TestTrue(TEXT("They can be protected"), Own.GetFitsObjective(EWorldBuilderObjectiveKind::Protect));
	TestFalse(TEXT("They are no target to destroy"), Own.GetFitsObjective(EWorldBuilderObjectiveKind::Destroy));
	FWorldBuilderGroup Guard;
	TestFalse(TEXT("Guards cannot be protected"), Guard.GetFitsObjective(EWorldBuilderObjectiveKind::Protect));
	TestTrue(TEXT("Guards can be destroyed"), Guard.GetFitsObjective(EWorldBuilderObjectiveKind::Destroy));

	FWorldBuilderMission Mission;
	Mission.Groups = {Own};
	const FWorldBuilderPoint Region = MakeRegion(9, EWorldBuilderRegionShape::Circle, FVector2D::ZeroVector, FVector2D(1000.0, 1000.0));
	TestTrue(TEXT("They stand on the map"), WorldBuilderTriggers::GetStandsAtStart(Mission, Mission.Groups[0]));
	const auto GetIsOwn = [](const FWorldBuilderGroup& Group) { return Group.GetIsOwn(); };
	TestTrue(TEXT("They stand in the region"), Mission.GetHasForceIn(Region, GetIsOwn));
	const FWorldBuilderTrigger Relief = MakeTrigger(1, {MakeStatement(EKind::TimePassed)}, {MakeStatement(EKind::SendForce, OwnKey)});
	Mission.Triggers = {Relief};
	TestFalse(TEXT("A trigger holds them back"), WorldBuilderTriggers::GetStandsAtStart(Mission, Mission.Groups[0]));
	TestFalse(TEXT("The region is empty until then"), Mission.GetHasForceIn(Region, GetIsOwn));
	const FWorldBuilderTrigger Fallen = MakeTrigger(2, {MakeStatement(EKind::TargetDestroyed, OwnKey)}, {});
	Mission.Triggers = {Fallen, Relief};
	TestTrue(TEXT("A trigger can wait for units that another one sends"), WorldBuilderTriggers::ListPossible(Mission)[0]);
	Mission.Triggers[0].Actions = {MakeStatement(EKind::SendForce, OwnKey)};
	Mission.Triggers.Pop();
	TestFalse(TEXT("But not for units that only it sends"), WorldBuilderTriggers::ListPossible(Mission)[0]);
	Mission.Triggers.Reset();
	Mission.Groups[0].FirstMinutes = 2.f;
	TestFalse(TEXT("Reinforcements are not there yet"), WorldBuilderTriggers::GetStandsAtStart(Mission, Mission.Groups[0]));
	TestFalse(TEXT("Reinforcements cannot be protected"), Mission.Groups[0].GetFitsObjective(EWorldBuilderObjectiveKind::Protect));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderWaitingObjectiveTest, "RTS.WorldBuilder.WaitingObjective",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderWaitingObjectiveTest::RunTest(const FString&)
{
	using namespace WorldBuilderMissionTestsPrivate;
	const FWorldBuilderObjective Survive = MakeObjective(EWorldBuilderObjectiveKind::Survive, HalfMinute);
	FWorldBuilderObjectiveProgress Progress;
	Progress.Left = FWorldBuilderObjectiveProgress::Waiting;
	constexpr float LongTime = 100.f;
	Progress.Advance(Survive, {0, 0, 0, 0}, LongTime);
	TestEqual(TEXT("Time does not pass while it waits"), Progress.Left, FWorldBuilderObjectiveProgress::Waiting);
	Progress.Begin({});
	Progress.Advance(Survive, {0, 0, 0, 0}, 1.f);
	TestTrue(TEXT("The clock starts with the objective"), Progress.Left > 0);
	Progress.Advance(Survive, {0, 0, 0, 0}, LongTime);
	TestEqual(TEXT("It can be done"), Progress.Left, Done);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderMessageTimingTest, "RTS.WorldBuilder.MessageTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderMessageTimingTest::RunTest(const FString&)
{
	TestEqual(TEXT("Blank text has no pieces"), SubtitleTextTiming::MakeSentences(TEXT("  \n ")).Num(), 0);
	const TArray<FCinematicTranscriptSentence> Short = SubtitleTextTiming::MakeSentences(TEXT("Well done."));
	TestEqual(TEXT("A short text is one piece"), Short.Num(), 1);
	// The portrait fades in over 2 s; a message must stay well after that.
	constexpr float FadeInSeconds = 2.0f;
	constexpr float ReadingSeconds = 2.0f;
	TestTrue(TEXT("A short text can be read after the fade"),
	         SubtitleTextTiming::GetSeconds(Short) >= FadeInSeconds + ReadingSeconds);
	FString Longest;
	while (Longest.Len() < WorldBuilderTriggerLimits::MaxMessageLength)
	{
		Longest += TEXT("panzer ");
	}
	const TArray<FCinematicTranscriptSentence> Long = SubtitleTextTiming::MakeSentences(Longest);
	TestTrue(TEXT("A long text is split"), Long.Num() > 1);
	TestTrue(TEXT("A long text stays longer"), SubtitleTextTiming::GetSeconds(Long) > SubtitleTextTiming::GetSeconds(Short));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderUnitRulesTest, "RTS.WorldBuilder.UnitRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderUnitRulesTest::RunTest(const FString&)
{
	const auto MakeTank = [](const ETankSubtype Tank)
	{
		return FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank));
	};
	FWorldBuilderPlayerRules Rules;
	const int32 Everything = WorldBuilderUnitRules::ListAllowed(Rules).Num();
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderUnitKind::Count); ++Index)
	{
		Rules.SetIsBlocked(static_cast<EWorldBuilderUnitKind>(Index), true);
	}
	const TArray<FTrainingOption> Left = WorldBuilderUnitRules::ListAllowed(Rules);
	TestTrue(TEXT("Blocking takes units away"), Left.Num() < Everything);
	TestFalse(TEXT("No Tiger"), Left.Contains(MakeTank(ETankSubtype::Tank_Tiger)));
	TestFalse(TEXT("No infantry"), Left.Contains(FTrainingOption(EAllUnitType::UNType_Squad,
	                                                             static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers))));
	// Without harvesters there is no game left.
	const UEnum* const Tanks = StaticEnum<ETankSubtype>();
	for (int32 Index = 0; Index < Tanks->NumEnums() - 1; ++Index)
	{
		if (Tanks->GetNameStringByIndex(Index).Contains(TEXT("Harvester")))
		{
			TestTrue(Tanks->GetNameStringByIndex(Index), Left.Contains(MakeTank(static_cast<ETankSubtype>(Tanks->GetValueByIndex(Index)))));
		}
	}
	Rules.BlockedKinds = 0;
	Rules.SetIsBlocked(EWorldBuilderUnitKind::HeavyTanks, true);
	const TArray<FTrainingOption> Lighter = WorldBuilderUnitRules::ListAllowed(Rules);
	TestTrue(TEXT("Only the heavy tanks go"), Lighter.Contains(MakeTank(ETankSubtype::Tank_T34_85))
	         && not Lighter.Contains(MakeTank(ETankSubtype::Tank_Tiger)));
	return true;
}

#endif
