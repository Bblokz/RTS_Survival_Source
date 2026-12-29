// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Warsaw/Rules/WarsawHeadquartersRule.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WarsawHeadquartersTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Step = 0.25f;

	/** Plays a start in which no headquarters comes; @return after how many seconds the spare one does, or -1. */
	float FindSpareSecond(const float ProfileDoneAt, const float Until)
	{
		for (float Now = Step; Now <= Until; Now += Step)
		{
			constexpr bool bHasHadOne = false;
			if (FWarsawHeadquartersRule::GetNeed(bHasHadOne, Now >= ProfileDoneAt, Now) == EWarsawHeadquartersNeed::Spare)
			{
				return Now;
			}
		}
		return -1.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHeadquartersSlowProfileTest, "RTS.Warsaw.Headquarters.SlowProfileGetsNoSpare",
                                 WarsawHeadquartersTestsPrivate::Flags)

bool FWarsawHeadquartersSlowProfileTest::RunTest(const FString&)
{
	constexpr float Never = 1000.f;
	constexpr float Slow = 29.f;
	TestEqual(TEXT("no spare while the profile still loads"), WarsawHeadquartersTestsPrivate::FindSpareSecond(Never, Slow), -1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHeadquartersNoProfileTest, "RTS.Warsaw.Headquarters.WithoutProfileTheSpareComes",
                                 WarsawHeadquartersTestsPrivate::Flags)

bool FWarsawHeadquartersNoProfileTest::RunTest(const FString&)
{
	constexpr float Never = 1000.f;
	constexpr float Long = 60.f;
	TestEqual(TEXT("the spare comes after the longest wait"), WarsawHeadquartersTestsPrivate::FindSpareSecond(Never, Long),
	          FWarsawHeadquartersRule::LongestWaitSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHeadquartersEmptyProfileTest, "RTS.Warsaw.Headquarters.ProfileWithoutOneGetsTheSpareSoon",
                                 WarsawHeadquartersTestsPrivate::Flags)

bool FWarsawHeadquartersEmptyProfileTest::RunTest(const FString&)
{
	constexpr float DoneAt = 5.f;
	constexpr float Long = 60.f;
	TestEqual(TEXT("done after 5 s without one"), WarsawHeadquartersTestsPrivate::FindSpareSecond(DoneAt, Long), DoneAt);
	TestEqual(TEXT("done before the start, one step is not enough"), WarsawHeadquartersTestsPrivate::FindSpareSecond(0.f, Long),
	          FWarsawHeadquartersRule::SettleSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHeadquartersLostTest, "RTS.Warsaw.Headquarters.LostOnlyWhenOneStood",
                                 WarsawHeadquartersTestsPrivate::Flags)

bool FWarsawHeadquartersLostTest::RunTest(const FString&)
{
	constexpr float Moment = 0.5f;
	constexpr float Long = 100.f;
	for (const bool bIsProfileDone : {false, true})
	{
		TestTrue(TEXT("gone for a moment is not lost"),
		         FWarsawHeadquartersRule::GetNeed(true, bIsProfileDone, Moment) == EWarsawHeadquartersNeed::None);
		TestTrue(TEXT("one that stood and is gone is lost"),
		         FWarsawHeadquartersRule::GetNeed(true, bIsProfileDone, FWarsawHeadquartersRule::SettleSeconds) == EWarsawHeadquartersNeed::Lost);
		TestTrue(TEXT("one that never came is not lost"),
		         FWarsawHeadquartersRule::GetNeed(false, bIsProfileDone, Long) != EWarsawHeadquartersNeed::Lost);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawHeadquartersRoomTest, "RTS.Warsaw.Headquarters.RoomForTheOtherStock",
                                 WarsawHeadquartersTestsPrivate::Flags)

bool FWarsawHeadquartersRoomTest::RunTest(const FString&)
{
	TestEqual(TEXT("the first truck got the starting resources"), FWarsawHeadquartersRule::GetMissingRoom(1600, 1000), 600);
	TestEqual(TEXT("ours got them"), FWarsawHeadquartersRule::GetMissingRoom(1000, 1600), 0);
	return true;
}

#endif
