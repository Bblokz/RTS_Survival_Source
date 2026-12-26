// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Engine/StaticMeshActor.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveGiveUp.h"

namespace AttackMoveGiveUpTestsPrivate
{
	// The scan of an attack move.
	constexpr float LookSeconds = 0.8f;
	constexpr float LongSeconds = 120.f;

	/** @return Seconds until the unit leaves, or LongSeconds when it stays. */
	float FightUntilLeft(FAttackMoveGiveUp& Rule, const TFunctionRef<FAttackMoveLook(float)> Look)
	{
		for (float Seconds = 0.f; Seconds < LongSeconds; Seconds += LookSeconds)
		{
			if (Rule.GetMustLeave(Look(Seconds), LookSeconds))
			{
				return Seconds;
			}
		}
		return LongSeconds;
	}

	FAttackMoveLook MakeLook(const float Health, const bool bIsBlocked = false, const bool bIsInReach = true)
	{
		FAttackMoveLook Look;
		Look.TargetHealth = Health;
		Look.bIsLineBlocked = bIsBlocked;
		Look.bIsInReach = bIsInReach;
		return Look;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveLeavesTest, "RTS.Commands.AttackMove.LeavesTargetsItCannotHurt",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveLeavesTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const AActor* const Target = GetDefault<AActor>();
	const auto Time = [Target](const TFunctionRef<FAttackMoveLook(float)> Look)
	{
		FAttackMoveGiveUp Rule;
		Rule.BeginFight(Target);
		return FightUntilLeft(Rule, Look);
	};
	const float Blocked = Time([](float) { return MakeLook(160.f, true); });
	TestTrue(TEXT("behind a wall it leaves after about 4 seconds"), Blocked >= 4.f && Blocked < 5.f);
	const float Armour = Time([](float) { return MakeLook(465.f); });
	TestTrue(TEXT("armour it cannot hurt is left after about 12 seconds"), Armour >= 12.f && Armour < 13.f);
	const float Far = Time([](float) { return MakeLook(465.f, true, false); });
	TestTrue(TEXT("a target out of reach is left after about 12 seconds, not after 4"), Far >= 12.f && Far < 13.f);
	const float Slow = Time([](float) { FAttackMoveLook Look = MakeLook(465.f); Look.SlowestReloadSeconds = 15.f; return Look; });
	TestTrue(TEXT("a slow gun gets three reloads"), Slow >= 45.f && Slow < 46.f);
	const float Packing = Time([](const float Seconds)
	{
		FAttackMoveLook Look = MakeLook(160.f, true);
		Look.bCanFight = Seconds > 20.f;
		return Look;
	});
	TestTrue(TEXT("unpacking a gun does not count"), Packing >= 23.f && Packing < 26.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveStaysTest, "RTS.Commands.AttackMove.StaysWhileItDoesDamage",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveStaysTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const AActor* const Target = GetDefault<AActor>();
	const auto Time = [Target](const TFunctionRef<FAttackMoveLook(float)> Look)
	{
		FAttackMoveGiveUp Rule;
		Rule.BeginFight(Target);
		return FightUntilLeft(Rule, Look);
	};
	TestEqual(TEXT("one hit in ten seconds is enough"), Time([](const float Seconds)
	{
		return MakeLook(1000.f - FMath::FloorToFloat(Seconds / 10.f));
	}), LongSeconds);
	TestEqual(TEXT("so is damage through a hole in the wall every three seconds"), Time([](const float Seconds)
	{
		return MakeLook(1000.f - FMath::FloorToFloat(Seconds / 3.f), true);
	}), LongSeconds);
	const float Healed = Time([](const float Seconds) { return MakeLook(FMath::Fmod(Seconds, 4.f) < 2.f ? 100.f : 80.f); });
	TestTrue(TEXT("a target that is healed as fast as it is hurt is left"), Healed < 20.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveRemembersTest, "RTS.Commands.AttackMove.RemembersWhatItLeft",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveRemembersTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const AActor* const Target = GetDefault<AActor>();
	const AActor* const Other = GetDefault<AStaticMeshActor>();
	const auto IsClear = [] { return true; };
	const auto IsBlocked = [] { return false; };
	const FVector Near(500.0, 0.0, 0.0);
	const FVector Far(1500.0, 0.0, 0.0);

	FAttackMoveGiveUp Wall;
	Wall.BeginFight(Target);
	FightUntilLeft(Wall, [](float) { return MakeLook(160.f, true); });
	TestTrue(TEXT("it does not stop again behind the same wall"), Wall.GetIsLeftAlone(*Target, Near, IsBlocked));
	TestFalse(TEXT("other enemies still count"), Wall.GetIsLeftAlone(*Other, Near, IsBlocked));
	TestFalse(TEXT("ten metres on it tries again"), Wall.GetIsLeftAlone(*Target, Far, IsBlocked));

	FAttackMoveGiveUp Opening;
	Opening.BeginFight(Target);
	FightUntilLeft(Opening, [](float) { return MakeLook(160.f, true); });
	TestFalse(TEXT("a clear line brings the target back at once"), Opening.GetIsLeftAlone(*Target, Near, IsClear));

	FAttackMoveGiveUp Armour;
	Armour.BeginFight(Target);
	FightUntilLeft(Armour, [](float) { return MakeLook(465.f); });
	TestTrue(TEXT("armour it cannot hurt is left alone for the whole order"), Armour.GetIsLeftAlone(*Target, Far, IsClear));
	Armour.ForgetAll();
	TestFalse(TEXT("a new order forgets that"), Armour.GetIsLeftAlone(*Target, Far, IsClear));
	return true;
}

#endif
