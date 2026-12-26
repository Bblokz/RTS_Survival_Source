// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the players read about objectives: how far they are, their titles, and why the match is over.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCoopHud.h"
#include "WorldBuilderTriggerTestParts.h"

UE_DEFINE_PRIVATE_MEMBER_PTR(FText(EWorldBuilderCoopResult) const, GWorldBuilderAttack24EndReason, UW_WorldBuilderCoopHud, GetEndReason);
UE_DEFINE_PRIVATE_MEMBER_PTR(TArray<FWorldBuilderObjective>, GWorldBuilderAttack24HudObjectives, UW_WorldBuilderCoopHud, M_Objectives);
UE_DEFINE_PRIVATE_MEMBER_PTR(TArray<int32>, GWorldBuilderAttack24HudLeft, UW_WorldBuilderCoopHud, M_ShownLeft);

namespace WorldBuilderAttack24TextsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EObjective = EWorldBuilderObjectiveKind;
	using EResult = EWorldBuilderCoopResult;
	using FProgress = FWorldBuilderObjectiveProgress;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr float LookSeconds = 0.5f;

	FWorldBuilderObjective MakeObjective(const EObjective Kind, const float Minutes = 0.f)
	{
		FWorldBuilderObjective Objective;
		Objective.Kind = Kind;
		Objective.Title = TEXT("Attack 24");
		Objective.Minutes = Minutes;
		return Objective;
	}

	/** The list of a co-op match without a screen: only what it knows about the objectives and the end. */
	struct FHud
	{
		FHud()
			: Hud(NewObject<UW_WorldBuilderCoopHud>(GetTransientPackage()))
		{
		}

		void SetObjective(const FWorldBuilderObjective& Objective, const int32 Left) const
		{
			Hud->*GWorldBuilderAttack24HudObjectives = {Objective};
			Hud->*GWorldBuilderAttack24HudLeft = {Left};
		}

		void Note(const EKind Kind, const TCHAR* const Text = TEXT("")) const
		{
			FWorldBuilderStatement Action = MakeStatement(Kind);
			Action.Text = Text;
			Hud->NoteEnd(Action);
		}

		FString GetReason(const EResult Result) const { return (Hud->*GWorldBuilderAttack24EndReason)(Result).ToString(); }

		UW_WorldBuilderCoopHud* Hud;
	};
}

/**
 * A trigger starts an objective. The plate and the list of a co-op match show how far it is; until the next look that is "0:01 left" for ten
 * minutes to survive, and "1 left" for eight targets.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24FirstProgressTest, "RTS.WorldBuilder.Attack24.ProgressOfAnObjectiveThatHasJustStarted",
	WorldBuilderAttack24TextsPrivate::Flags)

bool FWorldBuilderAttack24FirstProgressTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24TextsPrivate;
	const auto TestStart = [this](const TCHAR* const What, const FWorldBuilderObjective& Objective, const int32 Targets, const TCHAR* const Expected)
	{
		FWorldBuilderObjectiveSight Sight;
		Sight.Targets = Targets;
		FProgress Progress;
		Progress.Left = FProgress::Waiting;
		Progress.Begin(Objective, Sight);
		const FString Shown = WorldBuilderObjectiveTexts::GetProgress(Objective, Progress.Left).ToString();
		Progress.Advance(Objective, Sight, 0.f);
		const FString Next = WorldBuilderObjectiveTexts::GetProgress(Objective, Progress.Left).ToString();
		TestEqual(FString(What) + TEXT(": progress at the next look, when no time has passed"), Next, FString(Expected));
		TestEqual(FString(What) + TEXT(": progress right after the start"), Shown, FString(Expected));
	};
	constexpr float Minutes = 10.f;
	constexpr int32 ManyTargets = 8;
	constexpr int32 FewTargets = 3;
	TestStart(TEXT("Survive ten minutes"), MakeObjective(EObjective::Survive, Minutes), 0, TEXT("10:00 left"));
	TestStart(TEXT("Hold ten minutes"), MakeObjective(EObjective::Hold, Minutes), 0, TEXT("10:00 left"));
	TestStart(TEXT("Destroy eight targets"), MakeObjective(EObjective::Destroy), ManyTargets, TEXT("8 left"));
	TestStart(TEXT("Protect three buildings"), MakeObjective(EObjective::Protect), FewTargets, TEXT("3 standing"));
	return true;
}

/**
 * Units come and go in the region of "Hold a region", and "Survive" runs beside it. The clock may only count the time that the note of the kind
 * names, shows what is left of it rounded up, and ends neither sooner nor later.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24RandomClockTest, "RTS.WorldBuilder.Attack24.RandomHoldAndSurvive",
	WorldBuilderAttack24TextsPrivate::Flags)

bool FWorldBuilderAttack24RandomClockTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24TextsPrivate;
	constexpr int32 Matches = 100;
	constexpr int32 MostHalfMinutes = 6;
	constexpr int32 LooksPerHalfMinute = 60;
	constexpr int32 MostUnits = 2;
	constexpr int32 Looks = 1500;
	FRandomStream Random(Seed);
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		const EObjective Kind = Match % 2 == 0 ? EObjective::Hold : EObjective::Survive;
		const int32 HalfMinutes = Random.RandRange(1, MostHalfMinutes);
		const FWorldBuilderObjective Objective = MakeObjective(Kind, HalfMinutes * 0.5f);
		int32 LooksLeft = HalfMinutes * LooksPerHalfMinute;
		FProgress Progress;
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			FWorldBuilderObjectiveSight Sight;
			Sight.PlayerUnits = Random.RandRange(0, MostUnits);
			Sight.EnemyUnits = Random.RandRange(0, 1);
			const bool bCounts = Kind == EObjective::Survive || (Sight.PlayerUnits > 0 && Sight.EnemyUnits == 0);
			LooksLeft = FMath::Max(LooksLeft - (bCounts ? 1 : 0), 0);
			Progress.Advance(Objective, Sight, LookSeconds);
			const int32 Expected = FMath::CeilToInt32(LooksLeft * LookSeconds);
			if (Progress.Left != Expected)
			{
				AddError(FString::Printf(TEXT("Seed %d, match %d, kind %d of %d half minutes, look %d: expected %d s left, the match has %d"), Seed,
				                         Match, static_cast<int32>(Kind), HalfMinutes, Look, Expected, Progress.Left));
				return false;
			}
		}
	}
	return true;
}

/**
 * The player writes the title and the description of an objective in its trigger; the list of objectives shows that title. Then another kind is
 * chosen. A text that the player wrote stays when the kind changes, but here the list goes back to "Objective 1" or the title for the new kind.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24KindTest, "RTS.WorldBuilder.Attack24.AnotherKindKeepsTheTextsOfTheTrigger",
	WorldBuilderAttack24TextsPrivate::Flags)

bool FWorldBuilderAttack24KindTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24TextsPrivate;
	const FString Title = TEXT("Blow up the bridge");
	const FString Description = TEXT("Before the convoy is there.");
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Map->Header.Type = EWorldBuilderMapType::Mission;
	FWorldBuilderObjective Objective = MakeObjective(EObjective::ByTrigger);
	Objective.Title = WorldBuilderObjectiveTexts::MakeTitle(EObjective::ByTrigger, 1).ToString();
	Map->Mission.Objectives = {Objective};
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Map, *NewObject<UWorldBuilderCatalog>(GetTransientPackage()), [](FWorldBuilderEdit&&) {});
	Editor.SelectObjective(0);
	if (not TestTrue(TEXT("The objective gets a trigger"), Editor.GetTriggers().AddObjectiveTrigger(0)))
	{
		return false;
	}
	Editor.Edit(FText::GetEmpty(), [&Title, &Description](FWorldBuilderMission& Mission)
	{
		for (FWorldBuilderStatement& Action : Mission.Triggers[0].Actions)
		{
			Action.Text = Action.Kind == EKind::SetThisTitle ? Title : Description;
		}
	});
	TestEqual(TEXT("Title in the list of objectives"), WorldBuilderObjectiveTexts::GetTitle(Map->Mission, 0).ToString(), Title);
	Editor.SetObjectiveKind(EObjective::Destroy);
	TestTrue(TEXT("The kind has changed"), Map->Mission.Objectives[0].Kind == EObjective::Destroy);
	TestEqual(TEXT("Title in the list after another kind is chosen"), WorldBuilderObjectiveTexts::GetTitle(Map->Mission, 0).ToString(), Title);
	TestEqual(TEXT("Description after another kind is chosen"), WorldBuilderObjectiveTriggers::GetDescription(Map->Mission, 0), Description);
	return true;
}

/**
 * A trigger says "Lose the match" and nobody has written a text for the end. Both headquarters stand, but the end screen of a co-op match tells
 * both people "A headquarters was destroyed."
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24LoseReasonTest, "RTS.WorldBuilder.Attack24.CoopLostByATriggerNamesNoHeadquarters",
	WorldBuilderAttack24TextsPrivate::Flags)

bool FWorldBuilderAttack24LoseReasonTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24TextsPrivate;
	const TCHAR* const Headquarters = TEXT("headquarters");
	const FHud Destroyed;
	TestTrue(TEXT("A match that is lost with a headquarters says so"), Destroyed.GetReason(EResult::Defeat).Contains(Headquarters));
	const FHud ByTrigger;
	ByTrigger.Note(EKind::LoseMatch);
	const FString Reason = ByTrigger.GetReason(EResult::Defeat);
	TestFalse(FString::Printf(TEXT("A trigger has lost the match and both headquarters stand. Expected no word about a headquarters, both people "
	                               "read: %s"), *Reason), Reason.Contains(Headquarters));
	return true;
}

/**
 * "Protect" takes buildings and forces. The players lose the force that they had to protect; the map has no building to protect at all. The end
 * screen of a co-op match says "A building that you had to protect was destroyed."
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24ProtectReasonTest, "RTS.WorldBuilder.Attack24.CoopLostForceIsNoBuilding",
	WorldBuilderAttack24TextsPrivate::Flags)

bool FWorldBuilderAttack24ProtectReasonTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24TextsPrivate;
	constexpr int32 KeyOfForce = 7;
	FWorldBuilderObjective Objective = MakeObjective(EObjective::Protect);
	Objective.Targets = {KeyOfForce};
	const FHud Hud;
	Hud.SetObjective(Objective, FProgress::Lost);
	const FString Reason = Hud.GetReason(EResult::Defeat);
	const bool bIsRight = not Reason.Contains(TEXT("building")) || Reason.Contains(TEXT("force")) || Reason.Contains(TEXT("unit"));
	TestTrue(FString::Printf(TEXT("A force was lost, not a building. Expected words that fit both, as below the title of the objective; both people "
	                              "read: %s"), *Reason), bIsRight);
	return true;
}

/**
 * The map has its own text for the end screen. Both people read it when they win, when a trigger loses the match and when an objective fails. A lost
 * headquarters keeps the words of the game, also when a bonus objective has failed before; so does an empty text.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack24EndTextTest, "RTS.WorldBuilder.Attack24.CoopEndTextOnlyWhereItBelongs",
	WorldBuilderAttack24TextsPrivate::Flags)

bool FWorldBuilderAttack24EndTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack24TextsPrivate;
	const TCHAR* const Words = TEXT("The convoy is through");
	FWorldBuilderObjective Main = MakeObjective(EObjective::Destroy);
	FWorldBuilderObjective Bonus = Main;
	Bonus.bIsBonus = true;
	const FHud Hud;
	Hud.Note(EKind::SetEndText, Words);
	Hud.SetObjective(Main, 1);
	TestEqual(TEXT("Victory"), Hud.GetReason(EResult::Victory), FString(Words));
	TestNotEqual(TEXT("A lost headquarters"), Hud.GetReason(EResult::Defeat), FString(Words));
	TestNotEqual(TEXT("A part of the map could not start"), Hud.GetReason(EResult::Stopped), FString(Words));
	Hud.SetObjective(Bonus, FProgress::Lost);
	TestNotEqual(TEXT("A lost headquarters after a bonus has failed"), Hud.GetReason(EResult::Defeat), FString(Words));
	Hud.SetObjective(Main, FProgress::Lost);
	TestEqual(TEXT("An objective has failed"), Hud.GetReason(EResult::Defeat), FString(Words));
	Hud.SetObjective(Main, 1);
	Hud.Note(EKind::LoseMatch);
	TestEqual(TEXT("A trigger loses the match"), Hud.GetReason(EResult::Defeat), FString(Words));
	Hud.Note(EKind::SetEndText, TEXT("  "));
	TestFalse(TEXT("Without words the game has some"), Hud.GetReason(EResult::Victory).TrimStartAndEnd().IsEmpty());
	return true;
}

#endif
