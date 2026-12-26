// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 15: what the editor says about values that the match may not know, against what the match does without them. An action
// without its value is skipped; then the question mark has to be there, and the field "If unknown".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLineCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderUnknownValues.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack15UnknownPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using EType = EWorldBuilderVariableType;
	using FVariables = TArray<FWorldBuilderVariable>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 RegionKey = 11;
	constexpr int32 PointKey = 12;
	constexpr int32 ForceKey = 13;
	constexpr int32 HeldId = 1;
	constexpr int32 MadeId = 4;
	constexpr int32 Seed = 1945;

	/** A match in which nobody is seen attacking. Every event that is about a unit is about the same one. */
	class FQuietWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		bool bIsForceLost = false;
		FStatements Done;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return bIsForceLost ? 0 : 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 NoteCause(const FWorldBuilderStatement& Event, const int32 Known) override
		{
			constexpr int32 SomeUnit = -100;
			return WorldBuilderEventValues::List(Event.Kind).IsEmpty() ? Known : SomeUnit;
		}
		virtual TOptional<FString> GetNameOf(int32) const override { return FString(TEXT("Tiger")); }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			constexpr int32 FirstMade = -300;
			Done.Add(Statement);
			return Statement.Kind == EKind::CreateUnits ? FirstMade - Done.Num() : INDEX_NONE;
		}

		int32 CountDone(const EKind Kind) const
		{
			return Done.FilterByPredicate([Kind](const FWorldBuilderStatement& Each) { return Each.Kind == Kind; }).Num();
		}
	};

	/** A map with one trigger: what the editor says about its lines, and what the match does with them. */
	struct FOneTrigger
	{
		TSharedRef<FWorldBuilderDocument> Map;
		const UWorldBuilderCatalog& Catalog;
		FQuietWorld World;

		FOneTrigger(const FStatements& Events, const FStatements& Actions, const FVariables& Variables = {})
			: Map(FWorldBuilderDocument::MakeNew(TEXT("WBAttack15"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Map->Mission.Variables = Variables;
			Map->Mission.Triggers = {MakeTrigger(1, Events, Actions)};
		}

		const FWorldBuilderTrigger& GetTrigger() const { return Map->Mission.Triggers[0]; }

		/** @return Whether the field "If unknown" stands below an action. */
		bool GetOffersElse(const int32 Line) const
		{
			return not WorldBuilderUnknownValues::ListElseFields(*Map, GetTrigger(), GetTrigger().Actions[Line]).IsEmpty();
		}

		/** @return The tooltip of the question mark; empty when there is none. */
		FString Explain(const int32 Line) const
		{
			return WorldBuilderUnknownValues::ExplainLine(*Map, Catalog, GetTrigger(), GetTrigger().Actions[Line]).ToString();
		}

		/** Plays a little more than a minute. @return How many actions the match has skipped. */
		int32 Play()
		{
			constexpr float Look = 0.5f;
			constexpr int32 Looks = 130;
			FWorldBuilderTriggerRunner Runner(Map->Mission.Triggers, World, Seed, Map->Mission.Variables);
			for (int32 Index = 0; Index < Looks; ++Index)
			{
				Runner.Advance(Look);
			}
			return Runner.GetSkipped(0);
		}
	};

	/** @return Units that come in, which never happens here, and a minute that passes, which is about no unit. */
	FStatements MakeEnterOrTime()
	{
		FWorldBuilderStatement Later = MakeStatement(EKind::TimePassed);
		Later.Minutes = 1.f;
		return {MakeStatement(EKind::UnitsEnter, RegionKey), Later};
	}

	FWorldBuilderStatement MakeCreate()
	{
		FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, PointKey);
		Create.UnitId = TEXT("test_unit");
		Create.EventId = MadeId;
		return Create;
	}

	FString MakeMarkOf(const int32 EventKey)
	{
		return WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(EventKey));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15EmptiedTest, "RTS.WorldBuilder.Attack15.EmptiedVariableCanBeUnknown",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * A variable starts with a unit, place or text, and an action empties it. "Actions that use the variable are skipped until it is filled
 * again", says that action. Yet the lines that use the variable get no "If unknown" and no question mark: the editor only looks at how
 * the variable starts.
 */
bool FWorldBuilderAttack15EmptiedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	struct FCase
	{
		const TCHAR* Name;
		EType Type;
		FWorldBuilderStatement Use;
	};
	const int32 Key = WorldBuilderFields::GetKeyOfVariable(HeldId);
	const FString Words = WorldBuilderVariableTexts::MakeMark(HeldId) + TEXT(" reports");
	const FCase Cases[] = {
		{TEXT("unit"), EType::Unit, MakeStatement(EKind::OrderStop, Key)},
		{TEXT("point"), EType::Point, MakeStatement(EKind::PingPlace, Key)},
		{TEXT("text"), EType::Text, MakeMessage(*Words)}
	};
	for (const FCase& Each : Cases)
	{
		FWorldBuilderVariable Held{HeldId, TEXT("Falke"), Each.Type};
		Held.StartKey = Each.Type == EType::Text ? INDEX_NONE : ForceKey;
		Held.StartText = Each.Type == EType::Text ? TEXT("Falke") : TEXT("");
		FOneTrigger One({MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::ForgetVariable, HeldId), Each.Use}, {Held});
		TestEqual(FString::Printf(TEXT("The match skips the action that uses the emptied %s"), Each.Name), One.Play(), 1);
		TestTrue(FString::Printf(TEXT("An action empties the %s, so the line that uses it has \"If unknown\""), Each.Name), One.GetOffersElse(1));
		TestFalse(FString::Printf(TEXT("An action empties the %s, so the line that uses it has a question mark"), Each.Name),
		          One.Explain(1).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15NobodyTest, "RTS.WorldBuilder.Attack15.DestroyedByNobody",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * "When the bridge is destroyed, ping the place of the attacker." Another trigger blows the bridge up with "Destroy", so nobody attacked
 * it: the match skips the ping. The editor says that the attacker is always known, so the player cannot choose something else.
 */
bool FWorldBuilderAttack15NobodyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	const FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace, WorldBuilderFields::Attacker);
	FOneTrigger Played({MakeStatement(EKind::TargetDestroyed, ForceKey)}, {Ping});
	Played.World.bIsForceLost = true;
	TestEqual(TEXT("Nobody attacked what is destroyed, so the match skips the ping at the attacker"), Played.Play(), 1);
	for (const EKind Event : {EKind::TargetDestroyed, EKind::AnyLost})
	{
		const FOneTrigger One({MakeStatement(Event, ForceKey)}, {Ping});
		const FString Name = WorldBuilderStatements::Get(Event).Name.ToString();
		TestTrue(FString::Printf(TEXT("\"%s\" can happen without an attacker, so an action at the attacker has \"If unknown\""), *Name),
		         One.GetOffersElse(0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15NoneTest, "RTS.WorldBuilder.Attack15.CreatesNobody",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * "Create as many units as the variable says, and ping them." With 0 in the variable nobody is created and the ping is skipped. The
 * editor takes the units for certain, because the action stands in no If.
 */
bool FWorldBuilderAttack15NoneTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	FWorldBuilderStatement Create = MakeCreate();
	FWorldBuilderNumberStep Step;
	Step.Source = MakeStatement(EKind::NumberInVariable, HeldId);
	(void)WorldBuilderNumbers::Add(Create, EField::Number, Step);
	const FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace, WorldBuilderFields::GetKeyOfMade(MadeId));
	FOneTrigger One({MakeStatement(EKind::MatchStarts)}, {Create, Ping}, {{HeldId, TEXT("Wave"), EType::Number, 0}});
	TestEqual(TEXT("With 0 units the match skips the ping"), One.Play(), 1);
	TestEqual(TEXT("Nobody is created"), One.World.CountDone(EKind::CreateUnits), 0);
	TestTrue(TEXT("The number of created units is calculated and can be 0, so the ping at them has \"If unknown\""), One.GetOffersElse(1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15JustTest, "RTS.WorldBuilder.Attack15.UnitsJustCreatedCanBeMissing",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * Units are only created in an If, and the line below it gives an order to "the units just created". Without the units the match skips the
 * order, and it knows what to do with a fallback. The editor shows neither the question mark nor "If unknown", while it does for the same
 * order to "the created units".
 */
bool FWorldBuilderAttack15JustTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	const FVariables Never = {{HeldId, TEXT("Attack"), EType::YesNo, 0}};
	const FWorldBuilderStatement IsYes = MakeVariableLine(EKind::SwitchVariableIs, HeldId, 0);
	const auto Make = [&](const int32 Attackers)
	{
		FStatements Actions = MakeBranch({IsYes}, {MakeCreate()});
		Actions.Add(MakeStatement(EKind::OrderStop, Attackers));
		return FOneTrigger({MakeStatement(EKind::MatchStarts)}, Actions, Never);
	};
	const FOneTrigger Named = Make(WorldBuilderFields::GetKeyOfMade(MadeId));
	const int32 Order = Named.GetTrigger().Actions.Num() - 1;
	TestTrue(TEXT("An order to \"the created units\" has \"If unknown\""), Named.GetOffersElse(Order));
	FOneTrigger Just = Make(WorldBuilderFields::JustCreated);
	TestEqual(TEXT("Nothing is created, so the match skips the order to \"the units just created\""), Just.Play(), 1);
	TestFalse(TEXT("The order to \"the units just created\" has a question mark"), Just.Explain(Order).IsEmpty());
	TestTrue(TEXT("The order to \"the units just created\" has \"If unknown\""), Just.GetOffersElse(Order));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15LateTest, "RTS.WorldBuilder.Attack15.FallbackThatComesTooLate",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * The ping goes to the unit that set the trigger off, and "If unknown" to the created units. Then the player moves "Create units" below
 * the ping. The fallback can never work now, so the ping is skipped; but the question mark goes away and no problem is reported.
 */
bool FWorldBuilderAttack15LateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace, WorldBuilderFields::Cause);
	Ping.ElsePlaceKey = WorldBuilderFields::GetKeyOfMade(MadeId);
	FOneTrigger InTime(MakeEnterOrTime(), {MakeCreate(), Ping});
	TestEqual(TEXT("Units created above the ping are there for it"), InTime.Play(), 0);
	FOneTrigger TooLate(MakeEnterOrTime(), {Ping, MakeCreate()});
	TestEqual(TEXT("Units created below the ping are not there yet, so the match skips it"), TooLate.Play(), 1);
	const FWorldBuilderMission& Mission = TooLate.Map->Mission;
	const FWorldBuilderTriggerIndex Index(Mission);
	const int32 Problems = WorldBuilderLineCheck::Find(Mission, Index, TooLate.GetTrigger(), {ERole::Action, 0}).Num();
	TestTrue(FString::Printf(TEXT("The editor says that the fallback comes too late; it has %d problems and the question mark says \"%s\""), Problems,
	                         *TooLate.Explain(0)), Problems > 0 || not TooLate.Explain(0).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15TurnedTest, "RTS.WorldBuilder.Attack15.TurnedAroundWithoutItsUnit",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * "If the unit that set this off is alive", with the check "Must not be true". When no unit set it off, the match takes this turned around
 * condition for true. The question mark beside it says the opposite: "Not true when: 1:00 of the match have passed".
 */
bool FWorldBuilderAttack15TurnedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	constexpr int32 AskLine = 1;
	const auto Make = [](const bool bIsNegated)
	{
		FWorldBuilderStatement Ask = MakeStatement(EKind::TargetIsAlive, WorldBuilderFields::Cause);
		Ask.bIsNegated = bIsNegated;
		return FOneTrigger(MakeEnterOrTime(), MakeBranch({Ask}, {MakeStatement(EKind::WinMatch)}, {MakeStatement(EKind::LoseMatch)}));
	};
	FOneTrigger Plain = Make(false);
	FOneTrigger Turned = Make(true);
	(void)Plain.Play();
	(void)Turned.Play();
	const bool bIsPlainTrue = Plain.World.CountDone(EKind::WinMatch) > 0;
	const bool bIsTurnedTrue = Turned.World.CountDone(EKind::WinMatch) > 0;
	TestTrue(TEXT("Both conditions are asked"), Plain.World.Done.Num() == 1 && Turned.World.Done.Num() == 1);
	TestFalse(TEXT("Without a unit \"it is alive\" is not true"), bIsPlainTrue);
	const bool bSaysTheSame = Plain.Explain(AskLine).Equals(Turned.Explain(AskLine));
	TestTrue(FString::Printf(TEXT("Without a unit the turned around condition is %s in the match, and the editor says \"%s\""),
	                         bIsTurnedTrue ? TEXT("true") : TEXT("not true"), *Turned.Explain(AskLine).Replace(TEXT("\n"), TEXT(" "))),
	         bIsTurnedTrue == bIsPlainTrue || not bSaysTheSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15BlankTest, "RTS.WorldBuilder.Attack15.BlankWordForAnUnknownUnit",
	WorldBuilderAttack15UnknownPrivate::Flags)

/**
 * A message names the unit that set the trigger off, and in "If the name is unknown" only spaces are left. The editor takes that for empty
 * and says that the message is skipped; the match shows it with a hole: "    has come".
 */
bool FWorldBuilderAttack15BlankTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15UnknownPrivate;
	FWorldBuilderStatement Message = MakeMessage(*(MakeMarkOf(WorldBuilderFields::Cause) + TEXT(" has come")));
	for (const TCHAR* const Else : {TEXT(""), TEXT("Somebody"), TEXT("   ")})
	{
		Message.ElseText = Else;
		FOneTrigger One(MakeEnterOrTime(), {Message});
		(void)One.Play();
		const bool bIsShown = One.World.CountDone(EKind::ShowMessage) > 0;
		TestEqual(FString::Printf(TEXT("With \"%s\" for an unknown name the editor says whether the match shows the message"), Else),
		          One.Explain(0).IsEmpty(), bIsShown);
	}
	return true;
}

#endif
