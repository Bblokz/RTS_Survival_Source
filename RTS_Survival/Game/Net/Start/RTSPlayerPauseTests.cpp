#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../Orders/RTSOrderInbox.h"
#include "RTSPlayerPause.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"

namespace RTSPlayerPauseTests
{
	using Wish = ERTSPauseWish;
	using Rules = FRTSPauseRules;

	FRTSPauseFacts PlayerPause()
	{
		FRTSPauseFacts Facts;
		Facts.bWorldPaused = true;
		Facts.bRealPauser = true;
		Facts.bReleased = true;
		return Facts;
	}

	/** The host's side of one arriving wish: applies the decision to the shared state. */
	void Arrive(const Wish Asked, const bool bGuest, bool& bPaused, bool& bGuestPause)
	{
		constexpr bool bMayPause = true;
		const Wish Step = Rules::Decide(Asked, bPaused, bPaused && bGuestPause == bGuest, bMayPause);
		if (Step == Wish::None)
		{
			return;
		}
		bPaused = Step == Wish::Pause;
		bGuestPause = bPaused && bGuest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerPauseRuleTest, "RTS.Net.Pause.Rule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerPauseRuleTest::RunTest(const FString&)
{
	constexpr int32 Combinations = 32;
	for (int32 Bits = 0; Bits < Combinations; ++Bits)
	{
		FRTSPauseFacts Facts;
		Facts.bWorldPaused = (Bits & 1) != 0;
		Facts.bRealPauser = (Bits & 2) != 0;
		Facts.bReleased = (Bits & 4) != 0;
		Facts.bReconnecting = (Bits & 8) != 0;
		Facts.bCoopBlocked = (Bits & 16) != 0;
		constexpr int32 OnlyPlayerPause = 1 | 2 | 4;
		const bool bPlayerPause = Bits == OnlyPlayerPause;
		TestTrue(FString::Printf(TEXT("player pause %d"), Bits),
			FRTSPauseRules::IsPlayerPause(Facts) == bPlayerPause);
		TestTrue(FString::Printf(TEXT("holds orders %d"), Bits),
			FRTSPauseRules::HoldsOrders(Facts) == (Facts.bWorldPaused && not bPlayerPause));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerPauseWireTest, "RTS.Net.Pause.Wire",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerPauseWireTest::RunTest(const FString&)
{
	using namespace RTSPlayerPauseTests;
	for (const Wish Sent : {Wish::Pause, Wish::Resume, Wish::ResumeOwn})
	{
		FRTSStartWire Body = Rules::Write(Sent);
		TestEqual(TEXT("one byte"), Body.Data.Num(), 1);
		Wish Read = Wish::None;
		TestTrue(TEXT("round trip"), Rules::Read(Body, Read) && Read == Sent);
	}
	Wish Read = Wish::None;
	FRTSStartWire Empty;
	TestFalse(TEXT("empty"), Rules::Read(Empty, Read));
	FRTSStartWire Nothing = Rules::Write(Wish::None);
	TestFalse(TEXT("no wish"), Rules::Read(Nothing, Read));
	FRTSStartWire Unknown;
	Unknown.Put(uint8(Wish::ResumeOwn) + 1, 1);
	TestFalse(TEXT("unknown wish"), Rules::Read(Unknown, Read));
	FRTSStartWire Long = Rules::Write(Wish::Pause);
	Long.Put(0, 1);
	TestFalse(TEXT("trailing byte"), Rules::Read(Long, Read));
	TestTrue(TEXT("refused bodies change nothing"), Read == Wish::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerPauseConflictTest, "RTS.Net.Pause.Conflicts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerPauseConflictTest::RunTest(const FString&)
{
	using namespace RTSPlayerPauseTests;
	using Option = ERTSPauseGameOptions;
	TestTrue(TEXT("key pauses"), Rules::Wanted(Option::FlipFlop, false) == Wish::Pause);
	TestTrue(TEXT("key resumes"), Rules::Wanted(Option::FlipFlop, true) == Wish::Resume);
	TestTrue(TEXT("menu in a pause"), Rules::Wanted(Option::ForcePause, true) == Wish::None);
	TestTrue(TEXT("menu closes"), Rules::Wanted(Option::ForceUnpause, true) == Wish::ResumeOwn);
	TestTrue(TEXT("menu closes in a running game"), Rules::Wanted(Option::ForceUnpause, false) == Wish::None);

	TestTrue(TEXT("latest wins"), Rules::Merge(Wish::Pause, Wish::Resume) == Wish::Resume);
	TestTrue(TEXT("wide resume stays"), Rules::Merge(Wish::Resume, Wish::ResumeOwn) == Wish::Resume);
	TestTrue(TEXT("nothing new"), Rules::Merge(Wish::Pause, Wish::None) == Wish::Pause);

	constexpr bool bHost = false;
	constexpr bool bGuest = true;
	bool bPaused = false;
	bool bGuestPause = false;
	Arrive(Wish::Pause, bHost, bPaused, bGuestPause);
	Arrive(Wish::Pause, bGuest, bPaused, bGuestPause);
	TestTrue(TEXT("both pause: paused by the first"), bPaused && not bGuestPause);
	Arrive(Wish::ResumeOwn, bGuest, bPaused, bGuestPause);
	TestTrue(TEXT("a guest menu does not end the host's pause"), bPaused);
	Arrive(Wish::Resume, bGuest, bPaused, bGuestPause);
	Arrive(Wish::Resume, bHost, bPaused, bGuestPause);
	TestFalse(TEXT("both resume: running"), bPaused);
	Arrive(Wish::Pause, bGuest, bPaused, bGuestPause);
	TestTrue(TEXT("guest pause"), bPaused && bGuestPause);
	Arrive(Wish::Resume, bHost, bPaused, bGuestPause);
	TestFalse(TEXT("host ends the guest's pause"), bPaused);

	constexpr bool bRefused = false;
	TestTrue(TEXT("film refuses a new pause"), Rules::Decide(Wish::Pause, false, false, bRefused) == Wish::None);
	TestTrue(TEXT("a resume is never refused"), Rules::Decide(Wish::Resume, true, false, bRefused) == Wish::Resume);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerPauseOrdersTest, "RTS.Net.Pause.Orders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerPauseOrdersTest::RunTest(const FString&)
{
	using namespace RTSPlayerPauseTests;
	FRTSOrderIntent Order;
	Order.Type = ERTSPlayerCommandType::SetUnitToIdle;
	FRTSOrderAddress Unit;
	Unit.Address.Id = 2;
	Unit.Capability = Unit.Ownership = Unit.Incarnation = 1;
	Order.Sources.Add(Unit);
	TArray<uint8> Bytes;
	TestTrue(TEXT("encode"), FRTSOrderCodec::Encode(Order, Bytes));

	int32 Executions = 0;
	const auto Execute = [&Executions](FRTSOrderWork& Work)
	{
		++Executions;
		Work.Result.Accepted = 1;
	};
	const auto Deliver = [](const FRTSOrderReceipt&) {};
	FRTSOrderInbox Inbox;
	FRTSOrderReceipt Answer;
	auto Facts = PlayerPause();
	TestTrue(TEXT("player pause arrives"),
		Inbox.Receive(FRTSOrderCodec::Parts(1, Bytes)[0], 0, Answer, Rules::HoldsOrders(Facts)));
	Inbox.Drain(Execute, Deliver);
	TestEqual(TEXT("executed in a player pause"), Executions, 1);

	Facts.bRealPauser = false;
	Facts.bReconnecting = true;
	TestTrue(TEXT("freeze arrives"),
		Inbox.Receive(FRTSOrderCodec::Parts(2, Bytes)[0], 0, Answer, Rules::HoldsOrders(Facts)));
	TestTrue(TEXT("refused in a freeze"), Answer.Reason == ERTSOrderReason::Paused);
	Inbox.Drain(Execute, Deliver);
	TestEqual(TEXT("not executed in a freeze"), Executions, 1);
	return true;
}

#endif
