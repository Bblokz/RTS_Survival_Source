// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 15: what lines above give to the lines below them: the same place, and the units of an action or a loop. The editor offers
// it, so the match has to have it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack15LinesPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EPlace = EWorldBuilderPlaceKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 PointKey = 12;
	constexpr int32 FallbackKey = 13;
	constexpr int32 SpotId = 1;
	constexpr int32 NoId = 2;
	constexpr int32 YesId = 3;

	/** Remembers the place of the last action, as the match does, and where each ping went. */
	class FPlaceWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		struct FPing
		{
			int32 Action = INDEX_NONE;
			int32 Place = INDEX_NONE;
		};
		TArray<FPing> Pings;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual TArray<int32> HoldMatching(int32, const FWorldBuilderPlace&) override { return {--M_LastUnits, --M_LastUnits}; }
		virtual void NoteBegin(int32, EWorldBuilderTriggerPart) override { M_LastPlace = INDEX_NONE; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, const int32 Action, const FWorldBuilderStatement& Statement) override
		{
			const bool bHasOwnPlace = WorldBuilderStatements::GetHasPlace(Statement.Kind) && Statement.Place.Kind != EPlace::SameAsBefore;
			M_LastPlace = bHasOwnPlace ? Statement.PointKey : M_LastPlace;
			if (Statement.Kind == EKind::PingPlace)
			{
				Pings.Add({Action, M_LastPlace});
			}
			return Statement.Kind == EKind::CreateUnits ? --M_LastUnits : INDEX_NONE;
		}

	private:
		int32 M_LastPlace = INDEX_NONE;
		int32 M_LastUnits = -100;
	};

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		return {{SpotId, TEXT("Spot"), EWorldBuilderVariableType::Point}, {NoId, TEXT("Never"), EWorldBuilderVariableType::YesNo, 0},
			{YesId, TEXT("Always"), EWorldBuilderVariableType::YesNo, 1}};
	}

	void Play(FPlaceWorld& World, const FWorldBuilderTrigger& Trigger)
	{
		constexpr int32 Looks = 10;
		constexpr float Look = 0.5f;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, MakeVariables());
		for (int32 Index = 0; Index < Looks; ++Index)
		{
			Runner.Advance(Look);
		}
	}

	struct FSame
	{
		// The editor lets the last line use the same place, and reports no problem.
		bool bIsOffered = false;
		int32 Place = INDEX_NONE;
	};

	/** @return What becomes of a ping at the same place as before below these lines. */
	FSame PingSame(FStatements Actions)
	{
		FWorldBuilderStatement Same = MakeStatement(EKind::PingPlace);
		Same.Place.Kind = EPlace::SameAsBefore;
		const int32 Line = Actions.Add(Same);
		FPlaceWorld World;
		Play(World, MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions));
		const FPlaceWorld::FPing* const Ping = World.Pings.FindByPredicate([Line](const FPlaceWorld::FPing& Each) { return Each.Action == Line; });
		return {WorldBuilderTriggerChoices::GetOffersSamePlace(Actions, Line), Ping ? Ping->Place : INDEX_NONE};
	}

	/** Makes random lines that create units, in all kinds of blocks, and lines that ping some of those units. */
	class FMaker
	{
	public:
		explicit FMaker(FRandomStream& Random)
			: M_Random(Random)
		{
		}

		FWorldBuilderTrigger Make()
		{
			constexpr bool bIsInLoop = false;
			FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, MakeLines(0, bIsInLoop));
			for (int32 Line = 0; Line < Trigger.Actions.Num(); ++Line)
			{
				if (Trigger.Actions[Line].Kind == EKind::PingPlace)
				{
					ChooseUnits(Trigger, Line);
				}
			}
			return Trigger;
		}

	private:
		bool GetIsOneIn(const int32 Count) { return M_Random.RandRange(1, Count) == 1; }

		/** Takes one of the values that the editor offers for the line, and another place for when it is unknown. */
		void ChooseUnits(FWorldBuilderTrigger& Trigger, const int32 Line)
		{
			TArray<FWorldBuilderEventValue> Values =
				WorldBuilderEventValues::ListFor(Trigger, EWorldBuilderStatementRole::Action, EWorldBuilderTriggerPart::Main, Line);
			Values.RemoveAll([](const FWorldBuilderEventValue& Value) { return not Value.bIsPlace; });
			if (not Values.IsEmpty())
			{
				Trigger.Actions[Line].PointKey = Values[M_Random.RandRange(0, Values.Num() - 1)].Key;
				Trigger.Actions[Line].ElsePlaceKey = FallbackKey;
			}
		}

		FStatements MakeLines(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostParts = 4;
			FStatements Lines;
			for (int32 Left = M_Random.RandRange(1, MostParts); Left > 0; --Left)
			{
				FStatements Part = MakePart(Depth, bIsInLoop);
				constexpr int32 OneIsOff = 10;
				Part[0].bIsEnabled = not GetIsOneIn(OneIsOff);
				Lines.Append(Part);
			}
			return Lines;
		}

		FStatements MakePart(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostDepth = 3;
			constexpr int32 OneIsBlock = 3;
			constexpr int32 OneIsJump = 8;
			constexpr int32 OneIsCreate = 2;
			if (Depth < MostDepth && GetIsOneIn(OneIsBlock))
			{
				return MakeRandomBlock(Depth, bIsInLoop);
			}
			if (bIsInLoop && GetIsOneIn(OneIsJump))
			{
				return {MakeStatement(GetIsOneIn(OneIsCreate) ? EKind::LeaveLoop : EKind::NextRound)};
			}
			if (not GetIsOneIn(OneIsCreate))
			{
				return {MakeStatement(EKind::PingPlace, PointKey)};
			}
			FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, PointKey);
			Create.UnitId = TEXT("test_unit");
			Create.EventId = ++M_LastId;
			return {Create};
		}

		FStatements MakeRandomBlock(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostRounds = 3;
			constexpr bool bIsLoop = true;
			switch (M_Random.RandRange(0, 3))
			{
			case 0: return MakeBlock(MakeStatement(EKind::RepeatForUnits), MakeLines(Depth + 1, bIsLoop));
			case 1:
			{
				FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
				Repeat.Number = M_Random.RandRange(1, MostRounds);
				return MakeBlock(Repeat, MakeLines(Depth + 1, bIsLoop));
			}
			default:
			{
				const FWorldBuilderStatement Ask = MakeVariableLine(EKind::SwitchVariableIs, GetIsOneIn(2) ? NoId : YesId, 0);
				const FStatements Then = MakeLines(Depth + 1, bIsInLoop);
				return MakeBranch({Ask}, Then, MakeLines(Depth + 1, bIsInLoop));
			}
			}
		}

		FRandomStream& M_Random;
		int32 M_LastId = 0;
	};

	/** @return The lines of a trigger with their numbers, each with the key of its units or place. */
	FString Describe(const FWorldBuilderTrigger& Trigger)
	{
		TArray<FString> Lines;
		for (const FWorldBuilderStatement& Each : Trigger.Actions)
		{
			Lines.Add(FString::Printf(TEXT("%d %s%s (place %d, id %d)"), Lines.Num(), Each.bIsEnabled ? TEXT("") : TEXT("OFF "),
			                          *WorldBuilderStatements::Get(Each.Kind).Name.ToString(), Each.PointKey, Each.EventId));
		}
		return FString::Join(Lines, TEXT(" | "));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15SpotTest, "RTS.WorldBuilder.Attack15.SamePlaceAsTheRememberedPoint",
	WorldBuilderAttack15LinesPrivate::Flags)

/**
 * "Remember point A as Spot", and then "Ping the same place as before". The editor offers that, because the first line has a place. The
 * match does not note the place of a line that remembers a point of the map, so there is no ping.
 */
bool FWorldBuilderAttack15SpotTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15LinesPrivate;
	const FSame AfterPing = PingSame({MakeStatement(EKind::PingPlace, PointKey)});
	TestTrue(TEXT("Below another ping it goes to the same place"), AfterPing.bIsOffered && AfterPing.Place == PointKey);
	FWorldBuilderStatement Remember = MakeStatement(EKind::SetPointVariable, PointKey);
	Remember.VariableId = SpotId;
	const FSame AfterRemember = PingSame({Remember});
	TestTrue(FString::Printf(TEXT("The editor offers the place %d of \"Remember a place\", and the match pings at %d"), PointKey,
	                         AfterRemember.Place), not AfterRemember.bIsOffered || AfterRemember.Place == PointKey);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15OffTest, "RTS.WorldBuilder.Attack15.SamePlaceAsInABlockThatIsOff",
	WorldBuilderAttack15LinesPrivate::Flags)

/**
 * The only action with a place stands in an If that the player has turned off. A line below it uses "the same place as before". The match
 * has no such place and does nothing; the editor finds this only when the action itself is off, and reports no problem for the If.
 */
bool FWorldBuilderAttack15OffTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15LinesPrivate;
	const FWorldBuilderStatement Always = MakeVariableLine(EKind::SwitchVariableIs, YesId, 0);
	FStatements Branch = MakeBranch({Always}, {MakeStatement(EKind::PingPlace, PointKey)});
	const FSame On = PingSame(Branch);
	TestTrue(TEXT("Below an If that is on it goes to the place in it"), On.bIsOffered && On.Place == PointKey);
	Branch[0].bIsEnabled = false;
	const FSame Off = PingSame(Branch);
	TestEqual(TEXT("With the If off the match knows no place"), Off.Place, static_cast<int32>(INDEX_NONE));
	TestFalse(TEXT("With the If off the editor offers its place"), Off.bIsOffered);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15BlocksTest, "RTS.WorldBuilder.Attack15.KnownUnitsInRandomBlocks",
	WorldBuilderAttack15LinesPrivate::Flags)

/**
 * Units are created in all kinds of If and loops, some of them off, and lines anywhere else use them. When the editor does not say that
 * they can be missing, they are there every time that the line runs.
 */
bool FWorldBuilderAttack15BlocksTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15LinesPrivate;
	constexpr int32 Programs = 1500;
	FRandomStream Random(Seed);
	FWorldBuilderMission Mission;
	Mission.Variables = MakeVariables();
	int32 Known = 0;
	int32 Missing = 0;
	int32 Wrong = 0;
	FString Shortest;
	for (int32 Program = 0; Program < Programs; ++Program)
	{
		const FWorldBuilderTrigger Trigger = FMaker(Random).Make();
		FPlaceWorld World;
		Play(World, Trigger);
		for (const FPlaceWorld::FPing& Ping : World.Pings)
		{
			const FWorldBuilderStatement& Line = Trigger.Actions[Ping.Action];
			constexpr bool bIsPlace = true;
			const bool bIsMissing = Ping.Place == FallbackKey;
			Known += Ping.Place < INDEX_NONE ? 1 : 0;
			Missing += bIsMissing ? 1 : 0;
			if (bIsMissing && not WorldBuilderEventValues::GetCanBeUnknown(Mission, Trigger, Line.PointKey, bIsPlace, &Line))
			{
				++Wrong;
				const FString Text = FString::Printf(TEXT("line %d of program %d: "), Ping.Action, Program) + Describe(Trigger);
				Shortest = Shortest.IsEmpty() || Text.Len() < Shortest.Len() ? Text : Shortest;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("The programs have both cases: %d pings at units, %d without them"), Known, Missing), Known > 0 && Missing > 0);
	TestEqual(FString::Printf(TEXT("Seed %d: pings without units that the editor takes for certain, such as %s"), Seed, *Shortest), Wrong, 0);
	return true;
}

#endif
