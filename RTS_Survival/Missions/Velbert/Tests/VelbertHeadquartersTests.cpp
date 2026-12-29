// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Velbert/Rules/VelbertHeadquartersRule.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertHeadquartersTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Step = 0.25f;

	/** Plays a start in which no headquarters comes; @return after how many seconds the spare one does, or -1. */
	float FindSpareSecond(const float ProfileDoneAt, const float Until)
	{
		for (float Now = Step; Now <= Until; Now += Step)
		{
			constexpr bool bHasHadOne = false;
			if (FVelbertHeadquartersRule::GetNeed(bHasHadOne, Now >= ProfileDoneAt, Now) == EVelbertHeadquartersNeed::Spare)
			{
				return Now;
			}
		}
		return -1.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHeadquartersSlowProfileTest, "RTS.Velbert.Headquarters.SlowProfileGetsNoSpare",
                                 VelbertHeadquartersTestsPrivate::Flags)

bool FVelbertHeadquartersSlowProfileTest::RunTest(const FString&)
{
	constexpr float Never = 1000.f;
	constexpr float Slow = 29.f;
	TestEqual(TEXT("no spare while the profile still loads"), VelbertHeadquartersTestsPrivate::FindSpareSecond(Never, Slow), -1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHeadquartersNoProfileTest, "RTS.Velbert.Headquarters.WithoutProfileTheSpareComes",
                                 VelbertHeadquartersTestsPrivate::Flags)

bool FVelbertHeadquartersNoProfileTest::RunTest(const FString&)
{
	constexpr float Never = 1000.f;
	constexpr float Long = 60.f;
	TestEqual(TEXT("the spare comes after the longest wait"), VelbertHeadquartersTestsPrivate::FindSpareSecond(Never, Long),
	          FVelbertHeadquartersRule::LongestWaitSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHeadquartersEmptyProfileTest, "RTS.Velbert.Headquarters.ProfileWithoutOneGetsTheSpareSoon",
                                 VelbertHeadquartersTestsPrivate::Flags)

bool FVelbertHeadquartersEmptyProfileTest::RunTest(const FString&)
{
	constexpr float DoneAt = 5.f;
	constexpr float Long = 60.f;
	TestEqual(TEXT("done after 5 s without one"), VelbertHeadquartersTestsPrivate::FindSpareSecond(DoneAt, Long), DoneAt);
	TestEqual(TEXT("done before the start, one step is not enough"), VelbertHeadquartersTestsPrivate::FindSpareSecond(0.f, Long),
	          FVelbertHeadquartersRule::SettleSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHeadquartersLostTest, "RTS.Velbert.Headquarters.LostOnlyWhenOneStood",
                                 VelbertHeadquartersTestsPrivate::Flags)

bool FVelbertHeadquartersLostTest::RunTest(const FString&)
{
	constexpr float Moment = 0.5f;
	constexpr float Long = 100.f;
	for (const bool bIsProfileDone : {false, true})
	{
		TestTrue(TEXT("gone for a moment is not lost"),
		         FVelbertHeadquartersRule::GetNeed(true, bIsProfileDone, Moment) == EVelbertHeadquartersNeed::None);
		TestTrue(TEXT("one that stood and is gone is lost"),
		         FVelbertHeadquartersRule::GetNeed(true, bIsProfileDone, FVelbertHeadquartersRule::SettleSeconds) == EVelbertHeadquartersNeed::Lost);
		TestTrue(TEXT("one that never came is not lost"),
		         FVelbertHeadquartersRule::GetNeed(false, bIsProfileDone, Long) != EVelbertHeadquartersNeed::Lost);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertHeadquartersRoomTest, "RTS.Velbert.Headquarters.RoomForTheOtherStock",
                                 VelbertHeadquartersTestsPrivate::Flags)

bool FVelbertHeadquartersRoomTest::RunTest(const FString&)
{
	TestEqual(TEXT("the first truck got the starting resources"), FVelbertHeadquartersRule::GetMissingRoom(1600, 1000), 600);
	TestEqual(TEXT("ours got them"), FVelbertHeadquartersRule::GetMissingRoom(1000, 1600), 0);
	return true;
}

#endif
