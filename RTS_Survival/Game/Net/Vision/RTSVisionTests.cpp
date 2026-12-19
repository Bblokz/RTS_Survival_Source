#if WITH_DEV_AUTOMATION_TESTS

#include "RTSVisionBindings.h"
#include "RTSVisionResume.h"
#include "Misc/AutomationTest.h"

namespace RTSVisionTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint64 Map = (7ull << 2) | uint8(ERTSNetAddressKind::Map);
	constexpr uint64 Now = 4;
	constexpr uint64 Expiry = 5;
	constexpr uint32 Life = 2;
	constexpr uint32 Radius = 4000;

	FRTSVisionRow Example(const bool bMine)
	{
		FRTSVisionRow Row;
		Row.Key = {Map, Life};
		Row.Revision = 3;
		Row.Effective = Now;
		Row.Expiry = Expiry;
		Row.bEnabled = true;
		if (not bMine)
		{
			Row.Owner = RTSVision::Guest;
			Row.Modifier = RTSVision::HumanPermille;
			Row.Radius = Radius;
		}
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionPolicyTest, "RTS.Net.Vision.Policy", RTSVisionTests::Flags)
bool FRTSVisionPolicyTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionTests;
	using Policy = FRTSVisionBindings;
	TestEqual(TEXT("dilated draw"), Policy::DrawTime(1500, 1000, 500, 0.5), uint64(1250));
	TestEqual(TEXT("frozen draw"), Policy::DrawTime(1500, 1000, 0, 12.0), uint64(1500));
	TestTrue(TEXT("P1"), Policy::CanSee(true, 1, 3, true));
	TestTrue(TEXT("P2"), Policy::CanSee(true, 2, 3, true));
	TestFalse(TEXT("P3"), Policy::CanSee(true, 4, 3, true));
	TestFalse(TEXT("missing"), Policy::CanSee(false, 3, 3, true));
	TestFalse(TEXT("concealed"), Policy::CanSee(true, 3, 3, false));
	TestFalse(TEXT("passenger"), Policy::Participating(true, true, false, true));
	TestFalse(TEXT("retired"), Policy::Participating(true, false, true, true));
	TestFalse(TEXT("unbound"), Policy::Participating(true, false, false, false));
	TestFalse(TEXT("stopped"), Policy::Participating(false, false, false, true));
	TestTrue(TEXT("active"), Policy::Participating(true, false, false, true));
	FRTSVisibilityGrid Grid;
	constexpr float Extent = 200;
	constexpr int32 Side = 4;
	Grid.Init(FVector2D(-Extent, -Extent), Extent, Side);
	Grid.StampCircle(FVector2D(-350, -350), 100, 1);
	TestEqual(TEXT("inclusive min"), Grid.GetMaskAtLocation(FVector2D(-400, -400)), uint8(1));
	TestEqual(TEXT("centre on edge"), Grid.GetMaskAtLocation(FVector2D(-300, -400)), uint8(1));
	TestFalse(TEXT("exclusive max"), Grid.GetIsLocationInside(FVector2D(0, -100)));
	TestFalse(TEXT("left"), Grid.GetIsLocationInside(FVector2D(-401, -100)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionMineTest, "RTS.Net.Vision.Private", RTSVisionTests::Flags)
bool FRTSVisionMineTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionTests;
	FRTSMineKnowledge Mine;
	Mine.Reset(RTSVision::Guest, RTSVision::Humans);
	TestTrue(TEXT("initial ally"), Mine.View(1, Now).Active(Now));
	Mine.Reset(RTSVision::Enemy, 4);
	TestTrue(TEXT("enemy knows own mine"), Mine.View(3, Now).Active(Now));
	TestFalse(TEXT("no enemy sight grant"), Mine.View(2, Now).Active(Now));
	TestFalse(TEXT("invalid viewer"), Mine.Reveal(0, Expiry, Now));
	TestFalse(TEXT("invalid AI"), Mine.Reveal(3, Expiry, Now));
	TestFalse(TEXT("expired"), Mine.Reveal(2, Now, Now));
	TestTrue(TEXT("grant"), Mine.Reveal(2, Expiry, Now));
	TestFalse(TEXT("private"), Mine.View(1, Now).Active(Now));
	TestTrue(TEXT("visible"), Mine.View(2, Now).Active(Now));
	TestFalse(TEXT("exclusive expiry"), Mine.View(2, Now).Active(Expiry));
	TestTrue(TEXT("permanent"), Mine.Reveal(1, 0, Now));
	TestTrue(TEXT("independent"), Mine.View(1, Expiry).Active(Expiry));
	FRTSVisionStream Stream;
	FRTSVisionRow Row = Example(true);
	TestTrue(TEXT("bind"), Stream.Apply(Row, Now));
	++Row.Key.Incarnation;
	TestFalse(TEXT("reuse"), Stream.Current.Contains(Row.Key));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionLifeTest, "RTS.Net.Vision.Lifetime", RTSVisionTests::Flags)
bool FRTSVisionLifeTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionTests;
	FRTSVisionStream Stream;
	FRTSVisionRow Row = Example(false);
	Row.Expiry = 0;
	TestTrue(TEXT("first"), Stream.Apply(Row, Now));
	TestFalse(TEXT("duplicate"), Stream.Apply(Row, Now));
	TestEqual(TEXT("once"), Stream.Current.Num(), 1);
	const auto Old = Row;
	++Row.Revision;
	Row.Owner = RTSVision::Enemy;
	Row.Effective = Expiry;
	TestTrue(TEXT("capture"), Stream.Apply(Row, Now));
	TestEqual(TEXT("before draw"), Stream.Current.FindRef(Row.Key).Owner, RTSVision::Guest);
	Row.bEnabled = false;
	++Row.Revision;
	++Row.Effective;
	TestTrue(TEXT("second future revision"), Stream.Apply(Row, Now));
	Stream.Advance(Expiry);
	TestEqual(TEXT("after draw"), Stream.Current.FindRef(Row.Key).Owner, RTSVision::Enemy);
	TestFalse(TEXT("stale revision"), Stream.Apply(Old, Expiry));
	TestTrue(TEXT("first frame preserved"), Stream.Current.FindRef(Row.Key).Active(Expiry));
	Stream.Advance(Row.Effective);
	TestFalse(TEXT("inactive"), Stream.Current.FindRef(Row.Key).Active(Expiry));
	Row.bRemoved = true;
	++Row.Revision;
	TestTrue(TEXT("remove"), Stream.Apply(Row, Row.Effective));
	TestTrue(TEXT("gone"), Stream.Current.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionWireTest, "RTS.Net.Vision.Wire", RTSVisionTests::Flags)
bool FRTSVisionWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionTests;
	const FString Prefix = TEXT("011F0000000000000002000000030000000400000000000000050000000000000001");
	for (const bool bMine : {false, true})
	{
		const auto Kind = bMine ? RTSVision::Mine : RTSVision::Change;
		TestTrue(TEXT("reliable"), FRTSVisionBindings::Accept(Kind, true, false));
		TestFalse(TEXT("no guest input"), FRTSVisionBindings::Accept(Kind, true, true));
		TestFalse(TEXT("no sample"), FRTSVisionBindings::Accept(Kind, false, false));
		TestFalse(TEXT("guest sample"), FRTSVisionBindings::Accept(Kind, false, true));
		FRTSStartWire Wire;
		Wire.Put(1, 1);
		Example(bMine).Write(Wire, bMine);
		const FString Expected = bMine ? Prefix : Prefix + TEXT("0000000002A00F00008403");
		TestEqual(TEXT("LE bytes"), BytesToHex(Wire.Data.GetData(), Wire.Data.Num()), Expected);
		for (int32 Length = 0; Length < Wire.Data.Num(); ++Length)
		{
			auto Short = Wire;
			Short.Data.SetNum(Length);
			FRTSVisionBindings Receiver;
			TestFalse(TEXT("short"), Receiver.Receive(Kind, Short));
		}
		FRTSVisionBindings Receiver;
		auto Long = Wire;
		Long.Put(0, 1);
		TestFalse(TEXT("trailing"), Receiver.Receive(Kind, Long));
		auto Bad = Wire;
		constexpr int32 StateOffset = 33;
		Bad.Data[StateOffset] = MAX_uint8;
		TestFalse(TEXT("state"), Receiver.Receive(Kind, Bad));
		TestTrue(TEXT("valid"), Receiver.Receive(Kind, Wire));
		Wire.Cursor = 0;
		TestFalse(TEXT("replay"), Receiver.Receive(Kind, Wire));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionSnapshotTest, "RTS.Net.Vision.Restore", RTSVisionTests::Flags)
bool FRTSVisionSnapshotTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisionTests;
	FRTSVisionBindings Host, Client;
	Host.M_Viewer = RTSVision::Host;
	Host.bM_Picture = true;
	Host.M_Extent = Client.M_Extent = 25600;
	Host.M_Exploration.SetNumZeroed(RTSVision::HistoryBytes);
	Host.M_Exploration.Last() = 128;
	Host.M_Now = Now;
	Host.Publish(Example(true), true);
	Host.Publish(Example(false), false);
	FRTSVisionRow Reveal = Example(false);
	Reveal.Key = {0, Life, Life};
	Reveal.Centre = FIntPoint(-10, 20);
	Host.Publish(Reveal, false);
	FRTSStartWire Wire;
	TestTrue(TEXT("snapshot"), Host.Snapshot(Wire));
	TArray<uint8> Deferred;
	Host.Pump([&Deferred](ERTSControl, const FRTSStartWire& Body)
	{
		Deferred = Body.Data;
		return false;
	});
	TestFalse(TEXT("budget refusal"), Deferred.IsEmpty());
	Host.Pump([this, &Deferred](ERTSControl, const FRTSStartWire& Body)
	{
		TestTrue(TEXT("same retry"), Deferred == Body.Data);
		return true;
	});
	FRTSVisionResume Pages;
	TestTrue(TEXT("capture"), FRTSVisionResume::Capture(Host, [&Pages](uint64 Key, const TArray<uint8>& Row)
	{
		return Pages.Apply(Key, Row);
	}));
	TestFalse(TEXT("wrong page"), Pages.Apply(MAX_uint64, Deferred));
	auto Trailing = Wire;
	Trailing.Put(0, 1);
	TestFalse(TEXT("trailing"), Client.ReadSnapshot(Trailing, Now));
	auto Short = Wire;
	Short.Data.Pop();
	TestFalse(TEXT("truncated"), Client.ReadSnapshot(Short, Now));
	auto Mismatch = Wire;
	Mismatch.Data[0] ^= 1;
	TestFalse(TEXT("wrong geometry"), Client.ReadSnapshot(Mismatch, Now));
	auto Stale = Wire;
	TestFalse(TEXT("expired"), Client.ReadSnapshot(Stale, Expiry));
	TestTrue(TEXT("atomic failure"), Client.M_Remote.Current.IsEmpty());
	TestTrue(TEXT("restore"), Client.ReadSnapshot(Wire, Now));
	TestTrue(TEXT("history"), Client.M_Exploration == Host.M_Exploration);
	TestEqual(TEXT("source and reveal"), Client.M_Remote.Current.Num(), 2);
	TestEqual(TEXT("private"), Client.M_Known.Current.Num(), 1);
	Client.ResetConnection();
	TestTrue(TEXT("old view discarded"), Client.M_Remote.Current.IsEmpty() && Client.M_Known.Current.IsEmpty());
	return true;
}
#endif
