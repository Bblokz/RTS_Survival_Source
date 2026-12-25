// Copyright (C) Bas Blokzijl - All rights reserved.

// What a unit does next when it is done with an order of a trigger, and which maps older games can still open.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitOrders.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderOrderTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EOrder = EWorldBuilderUnitOrder;
	using EStep = EWorldBuilderOrderStep;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FWorldBuilderOrderState MakeState(const EOrder Kind, const bool bIsEnemy)
	{
		FWorldBuilderOrderState State;
		State.Kind = Kind;
		State.bIsEnemy = bIsEnemy;
		return State;
	}

	int32 ReadOrderVersion(const FWorldBuilderDocument& Document)
	{
		const TArray<uint8> File = Document.ToBytes();
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOrderStepTest, "RTS.WorldBuilder.OrderSteps", WorldBuilderOrderTestsPrivate::Flags)

bool FWorldBuilderOrderStepTest::RunTest(const FString&)
{
	using namespace WorldBuilderOrderTestsPrivate;
	constexpr bool bIsEnemy = true;
	constexpr double LongSeconds = 30.0;
	constexpr double VeryLongSeconds = 90.0;
	for (const EOrder Kind : {EOrder::Move, EOrder::Attack, EOrder::Retreat, EOrder::Patrol})
	{
		FWorldBuilderOrderState Own = MakeState(Kind, not bIsEnemy);
		TestTrue(TEXT("Somebody has sent it elsewhere"), Own.Decide() == EStep::GiveUp);
		Own.bIsThere = true;
		TestTrue(TEXT("It is there"), Own.Decide() == EStep::Next);
		FWorldBuilderOrderState Enemy = MakeState(Kind, bIsEnemy);
		TestTrue(TEXT("The enemy may stop for a moment"), Enemy.Decide() == EStep::Wait);
		Enemy.IdleSeconds = LongSeconds;
		TestTrue(TEXT("It cannot get there"), Enemy.Decide() == EStep::Next);
		Enemy.bIsMarch = true;
		TestTrue(TEXT("A formation waits longer"), Enemy.Decide() == EStep::Wait);
		Enemy.IdleSeconds = VeryLongSeconds;
		TestTrue(TEXT("But not forever"), Enemy.Decide() == EStep::Next);
	}
	for (const EOrder Kind : {EOrder::DigIn, EOrder::Stop, EOrder::Enter})
	{
		TestTrue(TEXT("Done as soon as it has nothing to do"), MakeState(Kind, not bIsEnemy).Decide() == EStep::Next);
	}
	FWorldBuilderOrderState Hunt = MakeState(EOrder::AttackTarget, not bIsEnemy);
	TestTrue(TEXT("Nothing is left to attack"), Hunt.Decide() == EStep::Next);
	Hunt.bHasFoe = true;
	TestTrue(TEXT("The player has called it back"), Hunt.Decide() == EStep::GiveUp);
	Hunt.bIsFoeGone = true;
	TestTrue(TEXT("The next one of the force"), Hunt.Decide() == EStep::Again);
	Hunt.bIsFoeGone = false;
	Hunt.bIsEnemy = true;
	TestTrue(TEXT("The enemy waits"), Hunt.Decide() == EStep::Wait);
	Hunt.IdleSeconds = LongSeconds;
	TestTrue(TEXT("Then it tries again"), Hunt.Decide() == EStep::Again);
	Hunt.bHasNext = true;
	TestTrue(TEXT("Or goes on with its next order"), Hunt.Decide() == EStep::Next);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOrderHeldUpTest, "RTS.WorldBuilder.OrderHeldUp", WorldBuilderOrderTestsPrivate::Flags)

bool FWorldBuilderOrderHeldUpTest::RunTest(const FString&)
{
	using namespace WorldBuilderOrderTestsPrivate;
	constexpr bool bIsEnemy = true;
	for (const EOrder Kind : {EOrder::Move, EOrder::Attack, EOrder::Retreat, EOrder::Patrol})
	{
		FWorldBuilderOrderState State = MakeState(Kind, not bIsEnemy);
		State.bIsThere = true;
		TestFalse(TEXT("It is near, but still on its way"), State.GetIsHeldUp(EAbilityID::IdMove));
		State.bIsAtGoal = true;
		TestTrue(TEXT("Others stand on its place"), State.GetIsHeldUp(EAbilityID::IdMove));
		TestTrue(TEXT("It keeps turning to its enemies"), State.GetIsHeldUp(EAbilityID::IdRotateTowards));
		TestFalse(TEXT("The player has given it something to attack"), State.GetIsHeldUp(EAbilityID::IdAttack));
		State.bIsMarch = true;
		TestFalse(TEXT("A formation decides for itself"), State.GetIsHeldUp(EAbilityID::IdMove));
	}
	FWorldBuilderOrderState Hunt = MakeState(EOrder::AttackTarget, not bIsEnemy);
	Hunt.bIsAtGoal = true;
	TestFalse(TEXT("It turns to its target"), Hunt.GetIsHeldUp(EAbilityID::IdRotateTowards));
	Hunt.bIsFoeGone = true;
	TestTrue(TEXT("Its target is destroyed and it turns to others"), Hunt.GetIsHeldUp(EAbilityID::IdRotateTowards));
	FWorldBuilderOrderState Enter = MakeState(EOrder::Enter, not bIsEnemy);
	Enter.bIsAtGoal = true;
	TestFalse(TEXT("It is at the door"), Enter.GetIsHeldUp(EAbilityID::IdMove));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOrderFileTest, "RTS.WorldBuilder.OrderFile", WorldBuilderOrderTestsPrivate::Flags)

bool FWorldBuilderOrderFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderOrderTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Document->Header.Type = EWorldBuilderMapType::Mission;
	FWorldBuilderMission& Mission = Document->Mission;
	FWorldBuilderPoint& Point = Mission.Points.AddDefaulted_GetRef();
	Point.Key = Document->TakeKey();
	const int32 PointKey = Point.Key;
	const auto AddForce = [&Document, &Mission](const EWorldBuilderGroupType Type)
	{
		FWorldBuilderGroup& Group = Mission.Groups.AddDefaulted_GetRef();
		Group.Key = Document->TakeKey();
		Group.Type = Type;
		Group.Units = {{TEXT("test_unit"), 1}};
		return Group.Key;
	};
	const int32 Guards = AddForce(EWorldBuilderGroupType::Guard);
	const int32 Own = AddForce(EWorldBuilderGroupType::Own);
	const auto ReadVersionWith = [&](const EKind Kind, const int32 Units, const EWorldBuilderOrderTiming Timing)
	{
		FWorldBuilderStatement Order = MakeStatement(Kind);
		Order.SetKey(EWorldBuilderField::Attackers, Units);
		Order.PointKey = PointKey;
		Order.OrderTiming = Timing;
		Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Order})};
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
		const bool bIsSame = Loaded.IsValid() && Loaded->Mission.Triggers[0].Actions[0].Kind == Kind
			&& Loaded->Mission.Triggers[0].Actions[0].OrderTiming == Timing;
		TestTrue(TEXT("The order is read again: ") + Error.ToString(), bIsSame);
		return ReadOrderVersion(*Document);
	};
	const int32 Before = ReadVersionWith(EKind::OrderAttack, Guards, EWorldBuilderOrderTiming::Instead);
	const int32 ForOwn = ReadVersionWith(EKind::OrderAttack, Own, EWorldBuilderOrderTiming::Instead);
	TestTrue(TEXT("Older games know the order to a force of the enemy, and no other"), ForOwn > Before);
	TestEqual(TEXT("An order after others"), ReadVersionWith(EKind::OrderAttack, Guards, EWorldBuilderOrderTiming::After), ForOwn);
	TestEqual(TEXT("A new order"), ReadVersionWith(EKind::OrderMove, Guards, EWorldBuilderOrderTiming::Instead), ForOwn);
	return true;
}

#endif
