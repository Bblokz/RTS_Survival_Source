#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/AI/PDMergePlanner.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeAIPlanTest, "RTS.PDMerge.AI.Plan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeAIPlanTest::RunTest(const FString&)
{
	using namespace PDMerge::AI;
	FPDMergeSettings Settings;
	Settings.Shape = EPDGiftShape::Wire;
	Settings.Weight = 1;
	Settings.TrialFraction = 0.5f;
	Settings.AIStartSeconds = 360;
	Settings.AIQuietSeconds = 8;
	Settings.AIHostHealthFraction = 0.65f;
	Settings.AIRadiusCm = 2500;
	Settings.AIMemorySeconds = 30;
	Settings.AIThreatRangeCm = 1200;
	Settings.AIKeepPacks = 1;

	FMergeFacts Facts;
	Facts.bAuthority = true;
	Facts.bStrategyAllows = true;
	Facts.bOrdersFree = true;
	Facts.bSafeRoute = true;
	Facts.bClosingInfantry = true;
	Facts.InfantryAgeSeconds = 30;
	Facts.InfantryDistanceCm = 1200;
	Facts.NowSeconds = 360;
	Facts.QuietSeconds = 8;
	Facts.TripCm = 1500;
	Facts.HostHealthFraction = 0.65f;
	Facts.OtherFreePacks = 1;
	FPDMergeQuote Quote;
	Quote.Result = EPDMergeResult::Allowed;
	Quote.Capacity = 12;
	Quote.Offer.Limit = 6;

	const FMergePlan Walker = PlanMerge(Facts, Settings, Quote, 5);
	TestTrue(TEXT("Spare pack reaches a close Walker trial"), Walker.Result == ERefusal::Allowed && Walker.Members == 6);

	// The defender was last seen at 400s. A visible hostile gate can still mark the gap after the infantry is lost.
	FMergeFacts Gap = Facts;
	Gap.bDefendedGap = true;
	Gap.bClosingInfantry = false;
	FPDMergeSettings FanSettings = Settings;
	FanSettings.Shape = EPDGiftShape::Fan;
	FMergeFacts Approach = Facts;
	for (const double Now : {408.0, 409.0, 431.0})
	{
		constexpr double Seen = 400.0;
		const bool bWouldCancel = IsRecentDanger(Seen, Now, Settings);
		Gap.NowSeconds = Approach.NowSeconds = Now;
		Gap.InfantryAgeSeconds = Approach.InfantryAgeSeconds = Now - Seen;
		const bool bRamWouldOrder = PlanMerge(Gap, FanSettings, Quote, 3).Result == ERefusal::Allowed;
		const bool bWalkerWouldOrder = PlanMerge(Approach, Settings, Quote, 5).Result == ERefusal::Allowed;
		const bool bMayInvest = Now == 409.0;
		TestTrue(TEXT("Both roles wait past current danger and before memory expires"),
			bRamWouldOrder == bMayInvest && bWalkerWouldOrder == bMayInvest);
		TestFalse(TEXT("The same sighting cannot both start and cancel an investment"),
			bWouldCancel && (bRamWouldOrder || bWalkerWouldOrder));
	}
	TestFalse(TEXT("A renewed close sighting cancels a viable claim"),
		CanKeepClaim(1, 6, 5, not IsRecentDanger(409.5, 410.0, Settings)));

	const auto Check = [this, &Settings, &Quote](const FMergeFacts& Candidate, const ERefusal Expected)
	{
		TestEqual(TEXT("Merge decision"), uint8(PlanMerge(Candidate, Settings, Quote, 5).Result), uint8(Expected));
	};
	FMergeFacts Blocked = Facts;
	Blocked.OtherFreePacks = 0;
	Check(Blocked, ERefusal::LastPack);
	Blocked = Facts;
	Blocked.bDanger = true;
	Check(Blocked, ERefusal::Danger);
	Blocked = Facts;
	Blocked.bStrategyAllows = false;
	Check(Blocked, ERefusal::Locked);
	Blocked = Facts;
	Blocked.bOrdersFree = false;
	Check(Blocked, ERefusal::Locked);
	Blocked = Facts;
	Blocked.bGroupClaimed = true;
	Check(Blocked, ERefusal::Locked);
	Blocked = Facts;
	Blocked.bSafeRoute = false;
	Check(Blocked, ERefusal::Route);
	Blocked = Facts;
	Blocked.NowSeconds = 359;
	Check(Blocked, ERefusal::TooEarly);
	Blocked = Facts;
	Blocked.InfantryAgeSeconds = -1;
	Check(Blocked, ERefusal::NoInfantry);
	Blocked.InfantryAgeSeconds = 31;
	Check(Blocked, ERefusal::NoInfantry);
	Blocked = Facts;
	Blocked.InfantryDistanceCm = 1201;
	Check(Blocked, ERefusal::WrongRole);
	Quote.Offer.Limit = 5;
	Check(Facts, ERefusal::TooFewBodies);
	Quote.Offer.Limit = 6;
	Quote.Reserved = 1;
	Check(Facts, ERefusal::Quote);

	Quote.Reserved = 0;
	Settings.Shape = EPDGiftShape::Fan;
	Check(Facts, ERefusal::WrongRole);
	Facts.bDefendedGap = true;
	const FMergePlan RamPlan = PlanMerge(Facts, Settings, Quote, 3);
	TestTrue(TEXT("Defended gap has a Ram plan; Walker preferred under close pressure"),
		RamPlan.Result == ERefusal::Allowed && Prefer(Walker, RamPlan));
	Facts.TripCm = 1501;
	Quote.Paid = 6;
	TestTrue(TEXT("Finish beats starting the preferred host"), Prefer(PlanMerge(Facts, Settings, Quote, 3), Walker));
	TestTrue(TEXT("Stable ID breaks equal plans"),
		Prefer(PlanMerge(Facts, Settings, Quote, 2), PlanMerge(Facts, Settings, Quote, 3)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeAIGiftTest, "RTS.PDMerge.AI.Gift",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeAIGiftTest::RunTest(const FString&)
{
	using namespace PDMerge::AI;
	FPDMergeSettings Settings;
	Settings.AIMinFanTargets = 2;
	const auto Check = [this, &Settings](EPDGiftShape Shape, bool bStationary, bool bClosing, int32 Visible,
	                                    EPDMergeResult AimResult, ERefusal Expected)
	{
		TestEqual(TEXT("Gift decision"), uint8(CheckGift(Shape, bStationary, bClosing, Visible, AimResult, Settings)),
		          uint8(Expected));
	};
	Check(EPDGiftShape::Wire, true, true, 1, EPDMergeResult::Allowed, ERefusal::Allowed);
	Check(EPDGiftShape::Wire, false, true, 1, EPDMergeResult::Allowed, ERefusal::TooFewTargets);
	Check(EPDGiftShape::Wire, true, false, 1, EPDMergeResult::Allowed, ERefusal::TooFewTargets);
	Check(EPDGiftShape::Wire, true, true, 0, EPDMergeResult::Allowed, ERefusal::TooFewTargets);
	Check(EPDGiftShape::Fan, true, false, 2, EPDMergeResult::Allowed, ERefusal::Allowed);
	Check(EPDGiftShape::Fan, true, false, 1, EPDMergeResult::Allowed, ERefusal::TooFewTargets);
	Check(EPDGiftShape::Fan, true, false, 0, EPDMergeResult::Allowed, ERefusal::TooFewTargets);
	Check(EPDGiftShape::Fan, true, false, 2, EPDMergeResult::OutOfRange, ERefusal::Aim);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeAIGroupTest, "RTS.PDMerge.AI.GroupAndEvidence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeAIGroupTest::RunTest(const FString&)
{
	using namespace PDMerge::AI;
	const TArray<FDonation> Packs = {{0, 4, 500.0, 10, true}, {1, 2, 400.0, 11, true},
	                               {2, 1, 300.0, 12, true}, {3, 6, 100.0, 13, false}};
	const auto Group = SelectDonors(Packs, 1, 3, 6, 12);
	TestTrue(TEXT("Mixed wounded packs reach half while a combat pack remains and protected pack is ignored"),
		Group.Num() == 2 && Group[0].Index == 0 && Group[0].Bodies == 4 && Group[1].Index == 1 && Group[1].Bodies == 2);
	TestTrue(TEXT("Keeping two packs blocks an undersized offer"), SelectDonors(Packs, 2, 3, 6, 12).IsEmpty());
	TestTrue(TEXT("Single source cannot use two wounded packs"), SelectDonors(Packs, 1, 1, 6, 12).IsEmpty());
	const auto Finish = SelectDonors(Packs, 1, 3, 5, 5);
	TestTrue(TEXT("Finish limits the second pack at the exact remaining ceiling"),
		Finish.Num() == 2 && Finish[1].Bodies == 1);
	TestTrue(TEXT("Live reservations still cover the goal"), CanKeepClaim(2, 6, 4, true));
	TestFalse(TEXT("Lose a claimed pack, stop when the remaining bodies cannot cover the goal"), CanKeepClaim(2, 6, 3, true));
	TestFalse(TEXT("Strategic override ends a healthy claim"), CanKeepClaim(2, 6, 4, false));
	TestFalse(TEXT("No lease remains after completing the group"), CanKeepClaim(6, 6, 0, true));
	TestTrue(TEXT("Last visible sample remains evidence through the memory boundary"), IsFreshEvidence(100.0, 130.0, 30.0));
	TestFalse(TEXT("Hidden movement cannot refresh expired evidence"), IsFreshEvidence(100.0, 130.1, 30.0));
	TestFalse(TEXT("An unobserved contact cannot qualify"), IsFreshEvidence(-1.0, 100.0, 30.0));
	const double AfterFailedAim = GiftReviewDeadline(0.0, 100.0, 10.0, false);
	TestTrue(TEXT("Failed shot does not hold a later valid host"), CanReviewGift(100.5, AfterFailedAim));
	const double AfterCast = GiftReviewDeadline(AfterFailedAim, 100.5, 10.0, true);
	TestFalse(TEXT("Successful cast keeps the owner gift cadence"), CanReviewGift(101.0, AfterCast));
	return true;
}

#endif
