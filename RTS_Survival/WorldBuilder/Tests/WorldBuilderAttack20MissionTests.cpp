// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the map check of a whole mission: how it is won, its films and its objectives that a trigger starts.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderBranchTestParts.h"

// With the scale of 1 cm that a ground without a landscape has, the check looks at millions of vertices around each start.
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack20GroundScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack20GroundOrigin, UWorldBuilderTerrain, M_Origin);

namespace WorldBuilderAttack20MissionPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EObjective = EWorldBuilderObjectiveKind;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 First = 1;
	const FName Soldiers(TEXT("attack20_soldiers"));
	const FVector2D PlayerStart(-15000.0, 0.0);
	const FVector2D EnemyStart(15000.0, 0.0);
	// Far from both starts.
	const FVector2D Bridge(0.0, -12000.0);

	/** A mission on flat ground without objectives. */
	struct FMap
	{
		explicit FMap(const TArray<FVector2D>& Starts = {PlayerStart})
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			  , Catalog(NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			FWorldBuilderUnitEntry& Own = Catalog->Units.AddDefaulted_GetRef();
			Own.Id = Soldiers;
			Own.bIsForPlayer = true;
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Document->Header.Starts.Reset();
			for (const FVector2D& Start : Starts)
			{
				Document->Header.Starts.AddDefaulted_GetRef().Position = Start;
			}
		}

		FWorldBuilderObjective& AddObjective(const EObjective Kind)
		{
			constexpr float Minutes = 5.f;
			FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
			Objective.Kind = Kind;
			Objective.Title = TEXT("Attack 20");
			Objective.Minutes = Minutes;
			return Objective;
		}

		TArray<FString> ListTexts(const bool bOnlyErrors = false) const
		{
			constexpr int32 Quads = 16;
			UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>(GetTransientPackage());
			Terrain->GetMutableData().Initialise(FIntPoint(Quads, Quads), {TEXT("Ground")});
			const double Half = Document->Header.GetHalfExtentCm();
			Terrain->*GWorldBuilderAttack20GroundScale = FVector(2.0 * Half / Quads, 2.0 * Half / Quads, 1.0);
			Terrain->*GWorldBuilderAttack20GroundOrigin = FVector(-Half, -Half, 0.0);
			TArray<FString> Texts;
			const auto GetRadiusCm = [](const FName) { return 100.f; };
			for (const FWorldBuilderIssue& Issue : WorldBuilderValidation::Check(*Document, *Terrain, *Catalog, GetRadiusCm))
			{
				if (Issue.bIsError || not bOnlyErrors)
				{
					Texts.Add(Issue.Text.ToString());
				}
			}
			return Texts;
		}

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderCatalog* Catalog;
	};

	constexpr bool bOnlyErrors = true;

	FString Join(const TArray<FString>& Texts)
	{
		return Texts.IsEmpty() ? FString(TEXT("nothing")) : FString::Join(Texts, TEXT(" | "));
	}

	/** @return A trigger that tells something and then wins the match after some minutes. */
	FWorldBuilderTrigger MakeWinning()
	{
		return MakeTrigger(First, {MakeStatement(EKind::TimePassed)}, {MakeMessage(TEXT("Well done")), MakeStatement(EKind::WinMatch)});
	}

	/** @return Triggers that look as if they win the match, by what keeps them from it. */
	TMap<FString, FTriggers> ListNotWinning()
	{
		TMap<FString, FTriggers> All;
		FWorldBuilderTrigger Disabled = MakeWinning();
		Disabled.bIsEnabled = false;
		All.Add(TEXT("The trigger that wins the match is turned off"), {Disabled});
		FWorldBuilderTrigger WithoutLine = MakeWinning();
		WithoutLine.Actions.Last().bIsEnabled = false;
		All.Add(TEXT("The line \"Win the match\" is turned off"), {WithoutLine});
		FWorldBuilderTrigger WithoutIf = MakeWinning();
		WithoutIf.Actions = {MakeMessage(TEXT("Well done"))};
		WithoutIf.Actions.Append(MakeBranch({}, {MakeStatement(EKind::WinMatch)}));
		WithoutIf.Actions[1].bIsEnabled = false;
		All.Add(TEXT("The If around \"Win the match\" is turned off"), {WithoutIf});
		return All;
	}
}

/**
 * The only way to win a mission is a trigger, and the player turns that trigger, its line or the If around it off. The docs say that the match and
 * the map check leave it out then. The match does and can never be won; the check says nothing about it.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20DisabledWinTest, "RTS.WorldBuilder.Attack20.MissionThatADisabledTriggerWins",
	WorldBuilderAttack20MissionPrivate::Flags)

bool FWorldBuilderAttack20DisabledWinTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20MissionPrivate;
	FMap Map;
	TestTrue(TEXT("The check has an error about a mission without anything to win"), Map.ListTexts(bOnlyErrors).Num() > 0);
	Map.Document->Mission.Triggers = {MakeWinning()};
	TestEqual(TEXT("Errors about a mission that a trigger wins"), Join(Map.ListTexts(bOnlyErrors)), FString(TEXT("nothing")));
	for (const TPair<FString, FTriggers>& Each : ListNotWinning())
	{
		Map.Document->Mission.Triggers = Each.Value;
		TestTrue(FString::Printf(TEXT("%s, so the mission can never be won. Expected an error, the check says: %s"), *Each.Key,
		                         *Join(Map.ListTexts())), Map.ListTexts(bOnlyErrors).Num() > 0);
	}
	return true;
}

/**
 * A mission without objectives is won when the enemy base falls. The map has a trigger that wins the match, which is turned off. The match still
 * asks GetIsWonByTrigger, so it goes on for ever after the base has fallen, and the check no longer tells how the mission is won.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20BaseTest, "RTS.WorldBuilder.Attack20.EnemyBaseAndADisabledWin",
	WorldBuilderAttack20MissionPrivate::Flags)

bool FWorldBuilderAttack20BaseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20MissionPrivate;
	FMap Map({PlayerStart, EnemyStart});
	Map.Document->Mission.EnemyAI.bHasBase = true;
	const TArray<FString> Usual = Map.ListTexts();
	TestTrue(TEXT("The check says how a mission with only an enemy base is won"), Usual.Num() > 0);
	for (const TPair<FString, FTriggers>& Each : ListNotWinning())
	{
		Map.Document->Mission.Triggers = Each.Value;
		TestFalse(Each.Key + TEXT(": the match thinks that a trigger wins it, and does not end when the enemy base falls"),
		          Map.Document->Mission.GetIsWonByTrigger());
		TestEqual(Each.Key + TEXT(": what the check says"), Join(Map.ListTexts()), Join(Usual));
	}
	return true;
}

/**
 * Nothing but a trigger wins the mission, and that trigger has the condition "the difficulty is Hard or harder". Friends who play the map at an
 * easier difficulty can never win it. The check asks of targets and objectives that they work at every difficulty, but not of this.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20HardWinTest, "RTS.WorldBuilder.Attack20.MissionThatIsOnlyWonWhenItIsHard",
	WorldBuilderAttack20MissionPrivate::Flags)

bool FWorldBuilderAttack20HardWinTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20MissionPrivate;
	FWorldBuilderStatement Hard = MakeStatement(EKind::DifficultyIsAtLeast);
	Hard.Difficulty = ERTSGameDifficulty::Hard;
	FWorldBuilderTrigger Winning = MakeWinning();
	Winning.Conditions = {Hard};
	FMap Map;
	Map.Document->Mission.Triggers = {MakeWinning()};
	const int32 Usual = Map.ListTexts().Num();
	Map.Document->Mission.Triggers = {Winning};
	const TArray<FString> Texts = Map.ListTexts();
	TestTrue(FString::Printf(TEXT("The mission can only be won at Hard. Expected a remark about that, the check says: %s"), *Join(Texts)),
	         Texts.Num() > Usual);

	// With an objective that can be won the same trigger is only an extra.
	(void)Map.AddObjective(EObjective::Survive);
	TestEqual(TEXT("Remarks when an objective wins the mission too"), Map.ListTexts().Num(), Usual);
	return true;
}

/**
 * The only trigger that plays a film is turned off, or its line is. The film never plays, and the check has a text for that. It does not say it,
 * because it looks at triggers and lines that are off too.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20FilmTest, "RTS.WorldBuilder.Attack20.FilmOfADisabledTrigger",
	WorldBuilderAttack20MissionPrivate::Flags)

bool FWorldBuilderAttack20FilmTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20MissionPrivate;
	constexpr int32 Film = 1;
	FMap Map;
	(void)Map.AddObjective(EObjective::Survive);
	Map.Document->Mission.Shots.AddDefaulted_GetRef().Flight = Film;
	const int32 Unused = Map.ListTexts().Num();
	FWorldBuilderTrigger Playing = MakeTrigger(First, {MakeStatement(EKind::TimePassed)},
	                                           {MakeMessage(TEXT("Look")), MakeStatement(EKind::FlyCamera, Film)});
	Map.Document->Mission.Triggers = {Playing};
	TestEqual(TEXT("Remarks when a trigger plays the film, against a film that nothing plays"), Map.ListTexts().Num(), Unused - 1);

	Playing.Actions.Last().bIsEnabled = false;
	Map.Document->Mission.Triggers = {Playing};
	TestEqual(FString::Printf(TEXT("Remarks when the line that plays the film is turned off; the check says: %s"), *Join(Map.ListTexts())),
	          Map.ListTexts().Num(), Unused);
	Playing.Actions.Last().bIsEnabled = true;
	Playing.bIsEnabled = false;
	Map.Document->Mission.Triggers = {Playing};
	TestEqual(FString::Printf(TEXT("Remarks when the trigger that plays the film is turned off; the check says: %s"), *Join(Map.ListTexts())),
	          Map.ListTexts().Num(), Unused);
	return true;
}

/**
 * "Hold the bridge" begins ten minutes into the match, by a trigger, and units of the player stand at the bridge. The check says that "its time
 * runs from the start". It runs from when the trigger starts the objective, as the player wants it.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20HeldTest, "RTS.WorldBuilder.Attack20.HoldThatATriggerStarts",
	WorldBuilderAttack20MissionPrivate::Flags)

bool FWorldBuilderAttack20HeldTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20MissionPrivate;
	constexpr double RadiusCm = 3000.0;
	constexpr float StartMinutes = 10.f;
	FMap Map;
	FWorldBuilderPoint& Region = Map.Document->Mission.Points.AddDefaulted_GetRef();
	Region.Key = Map.Document->TakeKey();
	Region.Name = TEXT("Bridge");
	Region.Position = Bridge;
	Region.Shape = EWorldBuilderRegionShape::Circle;
	Region.HalfSize = FVector2D(RadiusCm);
	FWorldBuilderGroup Force;
	Force.Type = EWorldBuilderGroupType::Own;
	Force.Position = Bridge;
	Force.Units = {{Soldiers, 1}};
	Force.FirstMinutes = 0.f;
	Map.AddObjective(EObjective::Hold).PointKey = Region.Key;
	const TArray<FString> WithoutForce = Map.ListTexts();
	(void)Map.Document->AddGroup(Force);
	const TArray<FString> AtStart = Map.ListTexts().FilterByPredicate([&WithoutForce](const FString& Text)
	{
		return not WithoutForce.Contains(Text);
	});
	TestEqual(FString::Printf(TEXT("Remarks about units in the region when the objective begins with the match; the check says: %s"),
	                          *Join(AtStart)), AtStart.Num(), 1);

	FWorldBuilderStatement Later = MakeStatement(EKind::TimePassed);
	Later.Minutes = StartMinutes;
	Map.Document->Mission.Triggers = {MakeTrigger(First, {Later}, {MakeStatement(EKind::StartObjective, 0)})};
	const TArray<FString> Held = Map.ListTexts();
	const bool bSaysTheSame = AtStart.Num() > 0 && Held.Contains(AtStart[0]);
	TestFalse(FString::Printf(TEXT("The objective begins after ten minutes, so its time does not run from the start. The check says: %s"),
	                          *Join(Held)), bSaysTheSame);
	return true;
}

#endif
