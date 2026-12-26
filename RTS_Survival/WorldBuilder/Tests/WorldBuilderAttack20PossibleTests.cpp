// Copyright (C) Bas Blokzijl - All rights reserved.

// Random missions in which a lot goes on: what the map check calls impossible must never happen in a match.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack20PossiblePrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EObjective = EWorldBuilderObjectiveKind;
	using EPart = EWorldBuilderTriggerPart;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 TriggerCount = 9;
	constexpr int32 ForceCount = 3;
	// Above the keys of the forces and the ids of the triggers.
	constexpr int32 FirstForceKey = 101;
	constexpr EObjective Kinds[] = {EObjective::Survive, EObjective::Protect, EObjective::ByTrigger, EObjective::Survive};
	constexpr int32 ObjectiveCount = UE_ARRAY_COUNT(Kinds);
	// Its place in the list above.
	constexpr int32 DecidedObjective = 2;
	static_assert(Kinds[DecidedObjective] == EObjective::ByTrigger);
	constexpr float LookSeconds = 0.5f;

	/** A match in which everything goes on by itself: forces arrive and fall, and objectives end some time after they began. */
	class FBusyWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		explicit FBusyWorld(const FWorldBuilderMission& Mission)
			: M_Mission(Mission)
		{
			for (int32 Index = 0; Index < ObjectiveCount; ++Index)
			{
				Left.Add(WorldBuilderTriggers::GetIsObjectiveHeld(Mission, Index) ? FWorldBuilderObjectiveProgress::Waiting : 1);
			}
			M_Open.Init(0.f, ObjectiveCount);
			M_There.Init(0.f, ForceCount);
			Arrivals.Init(0, ForceCount);
		}

		void Pass()
		{
			constexpr float SecondsToArrive = 10.f;
			constexpr float SecondsToEnd = 25.f;
			M_Seconds += LookSeconds;
			for (int32 Force = 0; Force < ForceCount; ++Force)
			{
				M_There[Force] += Arrivals[Force] > 0 ? LookSeconds : 0.f;
				const bool bComesNow = Arrivals[Force] == 0 && M_Seconds >= SecondsToArrive
					&& not WorldBuilderTriggers::GetIsForceHeld(M_Mission, FirstForceKey + Force);
				Arrivals[Force] += bComesNow ? 1 : 0;
			}
			for (int32 Index = 0; Index < ObjectiveCount; ++Index)
			{
				M_Open[Index] += Left[Index] > FWorldBuilderObjectiveProgress::Done ? LookSeconds : 0.f;
				if (Left[Index] > FWorldBuilderObjectiveProgress::Done && M_Open[Index] >= SecondsToEnd)
				{
					EndByItself(Index);
				}
			}
		}

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 1; }
		virtual int32 CountArrivals(const int32 Key) const override
		{
			return Arrivals.IsValidIndex(Key - FirstForceKey) ? Arrivals[Key - FirstForceKey] : 0;
		}
		virtual int32 CountLiving(const int32 Key) const override
		{
			constexpr float SecondsToFall = 20.f;
			return CountArrivals(Key) > 0 && M_There[Key - FirstForceKey] < SecondsToFall ? 1 : 0;
		}
		virtual int32 GetObjectiveLeft(const int32 Objective) const override
		{
			return Left.IsValidIndex(Objective) ? Left[Objective] : FWorldBuilderObjectiveProgress::Waiting;
		}
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			const int32 Now = GetObjectiveLeft(Statement.Objective);
			const bool bCanEnd = Left.IsValidIndex(Statement.Objective) && Now != FWorldBuilderObjectiveProgress::Done
				&& Now != FWorldBuilderObjectiveProgress::Lost;
			switch (Statement.Kind)
			{
			case EKind::StartObjective:
				Set(Statement.Objective, 1, bCanEnd && Now == FWorldBuilderObjectiveProgress::Waiting);
				break;
			case EKind::CompleteObjective:
				Set(Statement.Objective, FWorldBuilderObjectiveProgress::Done, bCanEnd);
				break;
			case EKind::FailObjective:
				Set(Statement.Objective, FWorldBuilderObjectiveProgress::Lost, bCanEnd);
				break;
			case EKind::SendForce:
				Arrivals[Statement.TargetKey - FirstForceKey] += 1;
				M_There[Statement.TargetKey - FirstForceKey] = 0.f;
				break;
			default:
				break;
			}
			return INDEX_NONE;
		}

		TArray<int32> Left;
		TArray<int32> Arrivals;

	private:
		void Set(const int32 Objective, const int32 Now, const bool bCan)
		{
			if (bCan)
			{
				Left[Objective] = Now;
			}
		}

		/** Time to survive runs out, and what is to be protected falls. Only its trigger ends the third kind. */
		void EndByItself(const int32 Index)
		{
			if (Kinds[Index] == EObjective::ByTrigger)
			{
				return;
			}
			Left[Index] = Kinds[Index] == EObjective::Protect ? FWorldBuilderObjectiveProgress::Lost : FWorldBuilderObjectiveProgress::Done;
		}

		const FWorldBuilderMission& M_Mission;
		TArray<float> M_Open;
		TArray<float> M_There;
		float M_Seconds = 0.f;
	};

	/** Makes missions of lines that wait for each other. */
	struct FMaker
	{
		explicit FMaker(const int32 Seed)
			: Random(Seed)
		{
		}

		FWorldBuilderStatement MakeAny(const TConstArrayView<EKind> From)
		{
			FWorldBuilderStatement Line = WorldBuilderStatements::Make(From[Random.RandHelper(From.Num())]);
			WorldBuilderStatements::ForEachKey(Line, [this](const EWorldBuilderField Field, int32& Key)
			{
				Key = Field == EWorldBuilderField::Objective ? Random.RandHelper(ObjectiveCount)
					: Field == EWorldBuilderField::Trigger ? Random.RandRange(1, TriggerCount)
					: FirstForceKey + Random.RandHelper(ForceCount);
			});
			Line.bIsEnabled = not GetIsOneIn(12);
			return Line;
		}

		bool GetIsOneIn(const int32 Times) { return Random.RandHelper(Times) == 0; }

		FWorldBuilderStatement MakeCondition()
		{
			static constexpr EKind From[] = {
				EKind::TriggerHasRun, EKind::ObjectiveIsDone, EKind::ObjectiveIsOpen, EKind::TargetIsAlive, EKind::TargetIsDestroyed
			};
			FWorldBuilderStatement Condition = MakeAny(From);
			Condition.bIsNegated = GetIsOneIn(6);
			return Condition;
		}

		FWorldBuilderStatement MakeEvent()
		{
			static constexpr EKind From[] = {
				EKind::TriggerRan, EKind::ObjectiveCompleted, EKind::ObjectiveFailed, EKind::ForceArrived, EKind::TargetDestroyed, EKind::MatchStarts
			};
			return MakeAny(From);
		}

		FStatements MakeActions()
		{
			static constexpr EKind From[] = {
				EKind::RunTrigger, EKind::TurnTriggerOn, EKind::StartObjective, EKind::CompleteObjective, EKind::FailObjective, EKind::SendForce,
				EKind::TurnTriggerOff
			};
			FStatements Lines = {MakeAny(From)};
			if (GetIsOneIn(2))
			{
				Lines.Append(MakeBranch({MakeCondition()}, {MakeAny(From)}, {MakeAny(From)}));
			}
			return Lines;
		}

		FWorldBuilderTrigger MakeOrdinary(const int32 Id)
		{
			FWorldBuilderTrigger Trigger = MakeTrigger(Id, {MakeEvent()}, MakeActions());
			Trigger.bIsEnabled = not GetIsOneIn(12);
			Trigger.bIsInitiallyOn = not GetIsOneIn(3);
			Trigger.bNeedsAllConditions = GetIsOneIn(2);
			for (int32 Count = Random.RandHelper(3); Count > 0; --Count)
			{
				Trigger.Conditions.Add(MakeCondition());
			}
			return Trigger;
		}

		/** @return The trigger that decides the objective of that kind. */
		FWorldBuilderTrigger MakeDecider(const FWorldBuilderMission& Mission, const int32 Id)
		{
			FWorldBuilderTrigger Trigger = WorldBuilderObjectiveTriggers::Make(Mission, DecidedObjective);
			Trigger.Id = Id;
			Trigger.bIsInitiallyOn = not GetIsOneIn(4);
			Trigger.Complete.Conditions = {MakeCondition()};
			Trigger.Fail.Conditions = {MakeCondition()};
			return Trigger;
		}

		FWorldBuilderMission MakeMission()
		{
			FWorldBuilderMission Mission;
			for (const EObjective Kind : Kinds)
			{
				FWorldBuilderObjective& Objective = Mission.Objectives.AddDefaulted_GetRef();
				Objective.Kind = Kind;
				Objective.Title = TEXT("Attack 20");
				Objective.Minutes = Kind == EObjective::Survive ? 1.f : 0.f;
			}
			for (int32 Force = 0; Force < ForceCount; ++Force)
			{
				FWorldBuilderGroup& Group = Mission.Groups.AddDefaulted_GetRef();
				Group.Key = FirstForceKey + Force;
				Group.Type = EWorldBuilderGroupType::AttackWave;
			}
			Mission.Triggers.Add(MakeDecider(Mission, 1));
			for (int32 Id = 2; Id <= TriggerCount; ++Id)
			{
				Mission.Triggers.Add(MakeOrdinary(Id));
			}
			return Mission;
		}

		FRandomStream Random;
	};

	FString Describe(const FWorldBuilderMission& Mission, const int32 Index)
	{
		const FWorldBuilderTrigger& Trigger = Mission.Triggers[Index];
		FString Text = FString::Printf(TEXT("trigger %d (on %d, starts on %d, all %d)"), Trigger.Id, Trigger.bIsEnabled, Trigger.bIsInitiallyOn,
		                               Trigger.bNeedsAllConditions);
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			for (const FWorldBuilderStatement& Line : Trigger.GetStatements(List.Role, List.Part))
			{
				const TCHAR* const Off = Line.bIsEnabled ? TEXT("") : TEXT("off ");
				const TCHAR* const Not = Line.bIsNegated ? TEXT("not ") : TEXT("");
				Text += FString::Printf(TEXT("; %s%s%s force %d trigger %d objective %d"), Off, Not,
				                        *WorldBuilderStatements::Get(Line.Kind).Name.ToString(), Line.TargetKey, Line.TriggerId, Line.Objective);
			}
		}
		return Text;
	}

	/** Plays a mission for five minutes. @return What has happened although the check calls it impossible, or nothing. */
	FString FindImpossible(const int32 Seed, int32& Happened)
	{
		constexpr int32 Looks = 600;
		const FWorldBuilderMission Mission = FMaker(Seed).MakeMission();
		const TArray<bool> Possible = WorldBuilderTriggers::ListPossible(Mission);
		FBusyWorld World(Mission);
		FWorldBuilderTriggerRunner Runner(Mission.Triggers, World, Seed);
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			World.Pass();
			Runner.Advance(LookSeconds);
		}
		Happened += Runner.CountHappened();
		for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
		{
			if (Runner.GetRuns(Index) > 0 && not Possible[Index])
			{
				return FString::Printf(TEXT("%s has run %d times"), *Describe(Mission, Index), Runner.GetRuns(Index));
			}
		}
		for (int32 Index = 0; Index < ObjectiveCount; ++Index)
		{
			if (World.Left[Index] > FWorldBuilderObjectiveProgress::Done && not WorldBuilderTriggers::GetCanObjectiveStart(Mission, Possible, Index))
			{
				return FString::Printf(TEXT("objective %d has started"), Index + 1);
			}
		}
		return FString();
	}
}

/**
 * Random missions of triggers that run, turn on, send and start each other, with objectives and forces. The check says of some of them that they
 * "can never happen", an error for which a player takes the map apart. None of those may run in a match.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20PossibleTest, "RTS.WorldBuilder.Attack20.WhatIsImpossibleNeverHappens",
	WorldBuilderAttack20PossiblePrivate::Flags)

bool FWorldBuilderAttack20PossibleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20PossiblePrivate;
	constexpr int32 FirstSeed = 1945;
	constexpr int32 Missions = 300;
	int32 Happened = 0;
	for (int32 Seed = FirstSeed; Seed < FirstSeed + Missions; ++Seed)
	{
		const FString Wrong = FindImpossible(Seed, Happened);
		if (not Wrong.IsEmpty())
		{
			AddError(FString::Printf(TEXT("Seed %d: the check calls it impossible, but in the match %s"), Seed, *Wrong));
			return true;
		}
	}
	TestTrue(FString::Printf(TEXT("Triggers happen in these matches (%d in %d missions)"), Happened, Missions), Happened > Missions);
	return true;
}

#endif
