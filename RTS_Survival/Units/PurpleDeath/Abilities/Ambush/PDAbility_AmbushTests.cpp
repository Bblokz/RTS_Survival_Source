// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: when a Crawler pack in Ambush hides, springs, folds again and gives the mode up.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_Ambush.h"

namespace PDAbilityCrawlerAmbushTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityCrawlerAmbushTest, "RTS.PurpleDeath.Abilities.Ambush",
                                 PDAbilityCrawlerAmbushTestsPrivate::Flags)

bool FPDAbilityCrawlerAmbushTest::RunTest(const FString& Parameters)
{
	using EState = EPDCrawlerAmbushState;
	const FPDCrawlerAmbushRules Rules = UPDAbility_CrawlerAmbush::GetRules();
	const auto Check = [this, &Rules](const TCHAR* What, const EState State, const FPDCrawlerAmbushSense& Sense,
	                                  const EPDCrawlerAmbushStep Expected)
	{
		TestEqual(What, static_cast<int32>(UPDAbility_CrawlerAmbush::DecideStep(State, Sense, Rules)),
		          static_cast<int32>(Expected));
	};

	FPDCrawlerAmbushSense Sense;
	Check(TEXT("Alone, it is still folding"), EState::Folding, Sense, EPDCrawlerAmbushStep::Stay);
	Sense.SecondsFolding = Rules.FoldSeconds;
	Check(TEXT("Folded, it hides"), EState::Folding, Sense, EPDCrawlerAmbushStep::Hide);
	Sense.SecondsCalm = Rules.CalmSeconds * 10.f;
	Check(TEXT("Dormant, it lies for any time"), EState::Dormant, Sense, EPDCrawlerAmbushStep::Stay);

	Sense.NearestPreyCm = Rules.SpringRadiusCm + 1.f;
	Check(TEXT("Not close enough to spring"), EState::Dormant, Sense, EPDCrawlerAmbushStep::Stay);
	Sense.NearestPreyCm = Rules.SpringRadiusCm;
	Check(TEXT("Springs when dormant"), EState::Dormant, Sense, EPDCrawlerAmbushStep::Attack);
	Check(TEXT("Springs while it folds"), EState::Folding, Sense, EPDCrawlerAmbushStep::Attack);

	Sense.NearestPreyCm = TNumericLimits<float>::Max();
	Sense.bWasHurt = true;
	Check(TEXT("A hit uncovers it"), EState::Dormant, Sense, EPDCrawlerAmbushStep::Reveal);
	Sense.bWasHurt = false;

	Sense.SecondsCalm = 0.f;
	Sense.NearestPreyCm = Rules.CalmRadiusCm;
	Check(TEXT("In the open it goes for the next one"), EState::Sprung, Sense, EPDCrawlerAmbushStep::Attack);
	Sense.bIsAttacking = true;
	Check(TEXT("It keeps the prey it has"), EState::Sprung, Sense, EPDCrawlerAmbushStep::Stay);
	Sense.NearestPreyCm = TNumericLimits<float>::Max();
	Sense.SecondsCalm = Rules.CalmSeconds - 0.1f;
	Check(TEXT("Not calm yet"), EState::Sprung, Sense, EPDCrawlerAmbushStep::Stay);
	Sense.SecondsCalm = Rules.CalmSeconds;
	Check(TEXT("Calm, it folds, also out of a long chase"), EState::Sprung, Sense, EPDCrawlerAmbushStep::Fold);

	for (const EState State : {EState::Folding, EState::Dormant, EState::Sprung})
	{
		FPDCrawlerAmbushSense Ordered;
		Ordered.bHasOtherOrder = true;
		Ordered.NearestPreyCm = 0.f;
		Check(TEXT("Another order ends it"), State, Ordered, EPDCrawlerAmbushStep::End);
		FPDCrawlerAmbushSense Carried;
		Carried.bIsCarried = true;
		Check(TEXT("Boarding ends it"), State, Carried, EPDCrawlerAmbushStep::End);
	}
	return true;
}

#endif
