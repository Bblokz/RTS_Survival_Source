// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the judging of objectives: forces that come back, and long random matches. No level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"

namespace WorldBuilderAttack3ObjectivesPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Done = FWorldBuilderObjectiveProgress::Done;
	constexpr int32 Lost = FWorldBuilderObjectiveProgress::Lost;
	constexpr int32 Waiting = FWorldBuilderObjectiveProgress::Waiting;
	constexpr float LookSeconds = 0.5f;
	constexpr int32 Seed = 1945;

	FWorldBuilderObjective MakeObjective(const EWorldBuilderObjectiveKind Kind, const float Minutes)
	{
		FWorldBuilderObjective Objective;
		Objective.Title = TEXT("Attack");
		Objective.Kind = Kind;
		Objective.Minutes = Minutes;
		return Objective;
	}

	/** @param Alive Targets of which something is left. @param Gone Targets that came and of which nothing is left. */
	FWorldBuilderObjectiveSight MakeSight(const int32 Alive, const int32 Gone)
	{
		FWorldBuilderObjectiveSight Sight;
		Sight.Targets = Alive;
		Sight.LostTargets = Gone;
		return Sight;
	}

	/** One force or building to protect, as the match knows it. */
	enum class ETargetState : uint8
	{
		NotCome,
		Alive,
		Gone
	};

	/** Targets of one objective, of which at most one changes between two looks: then the numbers always tell what happened. */
	struct FTargets
	{
		TArray<ETargetState> States;
		FString Story;

		FWorldBuilderObjectiveSight Look() const
		{
			FWorldBuilderObjectiveSight Sight;
			for (const ETargetState State : States)
			{
				Sight.Targets += State == ETargetState::Alive ? 1 : 0;
				Sight.LostTargets += State == ETargetState::Gone ? 1 : 0;
			}
			return Sight;
		}

		/** @return Whether a target that was alive is gone now. */
		bool ChangeOne(const FRandomStream& Random)
		{
			const int32 Index = Random.RandRange(0, States.Num() - 1);
			const bool bFalls = States[Index] == ETargetState::Alive;
			States[Index] = bFalls ? ETargetState::Gone : ETargetState::Alive;
			Story += FString::Printf(TEXT(" %s %d;"), bFalls ? TEXT("lost") : TEXT("(back) on the map"), Index + 1);
			return bFalls;
		}
	};

	FTargets MakeTargets(const FRandomStream& Random)
	{
		constexpr int32 MostTargets = 4;
		FTargets Targets;
		// One is alive when the objective begins, so that it does not begin with everything gone.
		Targets.States.Add(ETargetState::Alive);
		const int32 Others = Random.RandRange(1, MostTargets - 1);
		for (int32 Index = 0; Index < Others; ++Index)
		{
			Targets.States.Add(static_cast<ETargetState>(Random.RandRange(0, 2)));
		}
		const FWorldBuilderObjectiveSight Sight = Targets.Look();
		Targets.Story = FString::Printf(TEXT("begins with %d alive and %d gone;"), Sight.Targets, Sight.LostTargets);
		return Targets;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3ProtectBackTest, "RTS.WorldBuilder.Attack3.ProtectAfterForceComesBack",
	WorldBuilderAttack3ObjectivesPrivate::Flags)

bool FWorldBuilderAttack3ProtectBackTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ObjectivesPrivate;
	const FWorldBuilderObjective Endless = MakeObjective(EWorldBuilderObjectiveKind::Protect, 0.f);

	FWorldBuilderObjectiveProgress Plain;
	Plain.Begin(MakeSight(2, 0));
	Plain.Advance(Endless, MakeSight(2, 0), LookSeconds);
	Plain.Advance(Endless, MakeSight(1, 1), LookSeconds);
	TestEqual(TEXT("Control: with two forces alive at the start, losing one loses the objective"), Plain.Left, Lost);

	FWorldBuilderObjectiveProgress Spared;
	Spared.Begin(MakeSight(1, 1));
	Spared.Advance(Endless, MakeSight(1, 1), LookSeconds);
	TestTrue(TEXT("Control: a force that fell before the objective began does not lose it"), Spared.Left > Done);

	FWorldBuilderObjectiveProgress Back;
	Back.Begin(MakeSight(1, 1));
	Back.Advance(Endless, MakeSight(2, 0), LookSeconds);
	Back.Advance(Endless, MakeSight(1, 1), LookSeconds);
	TestEqual(FString::Printf(TEXT("Force A fell before the objective began, a trigger sent A again, and then force B was wiped out: the "
		"objective \"do not lose any of these\" must be lost, but it stands at %d"), Back.Left), Back.Left, Lost);

	const FWorldBuilderObjective OneMinute = MakeObjective(EWorldBuilderObjectiveKind::Protect, 1.f);
	FWorldBuilderObjectiveProgress Timed;
	Timed.Begin(MakeSight(1, 1));
	Timed.Advance(OneMinute, MakeSight(2, 0), LookSeconds);
	constexpr int32 LooksPerMinute = 125;
	for (int32 Look = 0; Look < LooksPerMinute; ++Look)
	{
		Timed.Advance(OneMinute, MakeSight(1, 1), LookSeconds);
	}
	TestNotEqual(TEXT("The same with a time to hold out: force B is dead for a minute, and still the players are told that they have "
		"protected it (0 means completed)"), Timed.Left, Done);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3ProtectModelTest, "RTS.WorldBuilder.Attack3.ProtectRandomMatches",
	WorldBuilderAttack3ObjectivesPrivate::Flags)

bool FWorldBuilderAttack3ProtectModelTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ObjectivesPrivate;
	constexpr int32 Matches = 500;
	constexpr int32 Changes = 12;
	const FRandomStream Random(Seed);
	const FWorldBuilderObjective Objective = MakeObjective(EWorldBuilderObjectiveKind::Protect, 0.f);
	int32 Wrong = 0;
	FString First;
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		FTargets Targets = MakeTargets(Random);
		FWorldBuilderObjectiveProgress Progress;
		Progress.Begin(Targets.Look());
		bool bHasFallen = false;
		for (int32 Change = 0; Change < Changes && not bHasFallen; ++Change)
		{
			bHasFallen = Targets.ChangeOne(Random);
			Progress.Advance(Objective, Targets.Look(), LookSeconds);
		}
		if ((Progress.Left == Lost) != bHasFallen)
		{
			First = Wrong == 0 ? Targets.Story : First;
			++Wrong;
		}
	}
	TestEqual(FString::Printf(TEXT("Matches out of %d in which a force to protect fell and the objective did not notice, or the other way "
		"round. The first one %s"), Matches, *First), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3DecidedTest, "RTS.WorldBuilder.Attack3.DecidedObjectiveStaysDecided",
	WorldBuilderAttack3ObjectivesPrivate::Flags)

bool FWorldBuilderAttack3DecidedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ObjectivesPrivate;
	constexpr int32 Matches = 600;
	constexpr int32 Looks = 80;
	const TArray<EWorldBuilderObjectiveKind> Kinds = {EWorldBuilderObjectiveKind::Destroy, EWorldBuilderObjectiveKind::Survive,
		EWorldBuilderObjectiveKind::Reach, EWorldBuilderObjectiveKind::Hold, EWorldBuilderObjectiveKind::Protect,
		EWorldBuilderObjectiveKind::ByTrigger};
	const FRandomStream Random(Seed);
	FString Problem;
	for (int32 Match = 0; Match < Matches && Problem.IsEmpty(); ++Match)
	{
		const EWorldBuilderObjectiveKind Kind = Kinds[Match % Kinds.Num()];
		const FWorldBuilderObjective Objective = MakeObjective(Kind, static_cast<float>(Random.FRandRange(0.0, 0.5)));
		FWorldBuilderObjectiveProgress Progress;
		const bool bWaits = Random.RandRange(0, 9) == 0;
		Progress.Left = bWaits ? Waiting : Progress.Left;
		for (int32 Look = 0; Look < Looks && Problem.IsEmpty(); ++Look)
		{
			const int32 Before = Progress.Left;
			FWorldBuilderObjectiveSight Sight = MakeSight(Random.RandRange(0, 3), Random.RandRange(0, 3));
			Sight.PlayerUnits = Random.RandRange(0, 2);
			Sight.EnemyUnits = Random.RandRange(0, 1);
			Progress.Advance(Objective, Sight, LookSeconds);
			const bool bWasFixed = Before == Done || Before == Lost || Before == Waiting;
			const bool bIsWrong = bWasFixed ? Progress.Left != Before : Progress.Left < Lost;
			if (bIsWrong)
			{
				Problem = FString::Printf(TEXT("objective of kind %d went from %d to %d at look %d"), static_cast<int32>(Kind), Before,
				                          Progress.Left, Look);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("What is completed (0), lost (-1) or waits for a trigger (-2) stays that way: %s"),
	                         Problem.IsEmpty() ? TEXT("yes") : *Problem), Problem.IsEmpty());
	return true;
}

#endif
