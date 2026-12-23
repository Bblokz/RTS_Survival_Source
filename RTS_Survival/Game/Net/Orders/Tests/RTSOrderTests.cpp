#include "Misc/AutomationTest.h"
#include "../RTSOrderInbox.h"
#include "../RTSOrderLines.h"
#include "../RTSOrderResolver.h"
#include "../RTSOrderReservation.h"
#include "../RTSPlacementValidator.h"
#include <limits>
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace RTSOrderTests
{
	using T = ERTSPlayerCommandType;
	using K = ERTSUnitOrderKind;
	using C = FRTSOrderCodec;
	using R = ERTSOrderReason;
	static_assert(int32(T::ExecuteGlobalAbility) == 21 && int32(K::CreateBuildingAtLocation) == 47);

	FRTSOrderAddress Key(const uint64 Id)
	{
		FRTSOrderAddress Result;
		Result.Address.Id = Id;
		Result.Capability = Result.Ownership = Result.Incarnation = 1;
		return Result;
	}

	FRTSOrderIntent Example(const T Type, const K Kind = K::None)
	{
		FRTSOrderIntent Order;
		Order.Type = Type;
		Order.Kind = Kind;
		Order.Yaw = 90;
		Order.Point = FVector(-1, 2, 3);
		if (Type != T::StartResearch && Type != T::ExecuteGlobalAbility)
		{
			Order.Sources.Add(Key(2));
		}
		if (Type >= T::SetTrenchModification && Type <= T::CancelBxpConstruction)
		{
			Order.Revision = 1;
		}
		if (Type == T::SetAggroStance || Type == T::SetWeaponShellType || C::HasSubtype(Kind))
		{
			Order.Subtype = 1;
		}
		if (C::ActorTarget(Kind))
		{
			Order.Target = Key(3);
		}
		if (Type == T::StartFieldTrench || Type == T::StartBarrierLine)
		{
			Order.Anchors = {Order.Point, FVector::ZeroVector};
		}
		return Order;
	}

	bool RoundTrip(FRTSOrderIntent Order, const uint16 Flags)
	{
		Order.Flags = Flags;
		if (Flags & RTSPlayerCommandFlags::AbilityLine)
		{
			Order.Anchors.Add(FVector::OneVector);
		}
		FRTSOrderIntent Read;
		TArray<uint8> Encoded;
		TArray<uint8> Copy;
		if (not C::Encode(Order, Encoded) || not C::Decode(Encoded, Read) || not C::Encode(Read, Copy) || Encoded != Copy)
		{
			return false;
		}
		Copy.Add(0);
		if (C::Decode(Copy, Read))
		{
			return false;
		}
		while (not Encoded.IsEmpty())
		{
			Encoded.Pop(EAllowShrinking::No);
			if (C::Decode(Encoded, Read))
			{
				return false;
			}
		}
		return true;
	}

	void CheckFlags(FAutomationTestBase& Test, const FRTSOrderIntent& Order)
	{
		const uint16 Mask = C::AllowedFlags(Order.Type);
		for (uint16 Flags = Mask; ; Flags = (Flags - 1) & Mask)
		{
			Test.TestTrue(TEXT("Canonical round trip, all truncations and trailing fields"), RoundTrip(Order, Flags));
			if (not Flags)
			{
				break;
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderShapesTest, "RTS.Net.Orders.Shapes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderShapesTest::RunTest(const FString&)
{
	using namespace RTSOrderTests;
	for (int32 Type = 0; Type <= int32(T::ExecuteGlobalAbility); ++Type)
	{
		if (T(Type) != T::UnitOrder)
		{
			CheckFlags(*this, Example(T(Type)));
		}
	}
	for (int32 Kind = 1; Kind <= int32(K::CreateBuildingAtLocation); ++Kind)
	{
		CheckFlags(*this, Example(T::UnitOrder, K(Kind)));
	}
	auto Order = Example(T::MoveUnits);
	Order.Flags = RTSPlayerCommandFlags::ResetQueue;
	TArray<uint8> Bytes;
	TestTrue(TEXT("move"), C::Encode(Order, Bytes));
	TestEqual(TEXT("Known SHA256"), FRTSStartWire::Hash(Bytes),
		FString(TEXT("A506E2DE0A84EF3B016A0E55990E5C8E056FBCBDD973A861BA176620782B7AEE")));
	Order.Sources.Add(Key(2));
	TestFalse(TEXT("duplicate"), C::Encode(Order, Bytes));
	Order.Sources.Pop();
	Order.Point.X = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("NaN"), C::Encode(Order, Bytes));
	Order.Point.X = double(MAX_int32) + 1;
	TestFalse(TEXT("overflow"), C::Encode(Order, Bytes));
	Order.Point.X = 0;
	Order.Sources[0].Address.Id = 1;
	TestFalse(TEXT("reserved pawn"), C::Encode(Order, Bytes));
	Order.Sources[0] = Key(2);
	Order.Flags = MAX_uint16;
	TestFalse(TEXT("flags"), C::Encode(Order, Bytes));
	TestTrue(TEXT("wrap"), C::Parts(MAX_uint32, Bytes).IsEmpty());
	auto Stale = Key(2);
	++Stale.Incarnation;
	TestFalse(TEXT("stale incarnation"), Stale.Matches(Key(2)));
	FRTSOrderResolver Resolver;
	FRTSStartWire Binding;
	FRTSOrderResolver::FBinding Layout;
	Layout.Key = Key(2);
	Layout.Owner = 2;
	Layout.WriteLayout(Binding);
	TestEqual(TEXT("pawn layout with guest owner"), BytesToHex(Binding.Data.GetData(), Binding.Data.Num()),
		FString(TEXT("080000000000000001000000010000000100000002")));
	FRTSStartWire Invalid = Binding;
	Invalid.Data.Last() = 4;
	TestFalse(TEXT("inactive owner rejected"), Resolver.Apply(Invalid, false));
	Invalid.Data.Pop();
	TestFalse(TEXT("missing owner rejected"), Resolver.Apply(Invalid, false));
	TestTrue(TEXT("bind"), Resolver.Apply(Binding, false));
	TestTrue(TEXT("guest binding queued before pawn channel"), Resolver.PendingPawnOwners.Contains(8));
	TestFalse(TEXT("old binding"), Resolver.Apply(Binding, false));
	TestNull(TEXT("no actor"), Resolver.Resolve(Key(2)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderInboxTest, "RTS.Net.Orders.Inbox",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderInboxTest::RunTest(const FString&)
{
	using namespace RTSOrderTests;
	FRTSOrderInbox Inbox;
	TArray<uint8> Bytes;
	C::Encode(Example(T::SetUnitToIdle), Bytes);
	FRTSOrderReceipt Answer;
	int32 Executions = 0;
	int32 Throttles = 0;
	const auto Execute = [&Executions](FRTSOrderWork& Work)
	{
		++Executions;
		Work.Result.Accepted = 1;
	};
	const auto Deliver = [](const FRTSOrderReceipt&) {};
	for (uint32 Id = 1; Id <= 60; ++Id)
	{
		TestTrue(TEXT("burst"), Inbox.Receive(C::Parts(Id, Bytes)[0], 0, Answer));
		Throttles += Answer.Reason == R::RateLimited && Answer.RetryMs > 0;
		Inbox.Drain(Execute, Deliver);
	}
	TestEqual(TEXT("burst limit"), Throttles, 20);
	for (int32 Repeat = 0; Repeat < 10; ++Repeat)
	{
		Inbox.Receive(C::Parts(1, Bytes)[0], 1, Answer);
		TestTrue(TEXT("identical receipt"), Answer.Id == 1 && Answer.Accepted == 1);
	}
	Inbox.Drain(Execute, Deliver);
	TestEqual(TEXT("one execution"), Executions, 40);
	FRTSStartWire Query;
	Query.Put(1);
	FRTSStartWire Reply;
	TestTrue(TEXT("query"), Inbox.Query(Query, 2, Reply));
	TestTrue(TEXT("reply"), Reply.Number() == 60 && Answer.Read(Reply) && Answer.Accepted == 1);
	Bytes.Add(0);
	Inbox.Receive(C::Parts(1, Bytes)[0], 3, Answer);
	TestTrue(TEXT("different bytes"), Answer.Reason == R::Conflict);
	Inbox.Receive(C::Parts(61, Bytes)[0], 3, Answer);
	TestTrue(TEXT("forged price"), Answer.Reason == R::Invalid);
	Query.Put(1);
	TestFalse(TEXT("third strike"), Inbox.Query(Query, 3, Reply));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderLimitsTest, "RTS.Net.Orders.Limits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderLimitsTest::RunTest(const FString&)
{
	using namespace RTSOrderTests;
	auto Intent = Example(T::MoveUnits);
	for (int32 Index = 1; Index < RTSOrders::MaxSources; ++Index)
	{
		Intent.Sources.Add(Key(Index + 2));
	}
	TArray<uint8> Bytes;
	TestTrue(TEXT("maximum selection"), C::Encode(Intent, Bytes));
	Intent.Sources.Add(Key(1000));
	TestFalse(TEXT("oversized"), C::Encode(Intent, Bytes));
	auto Parts = C::Parts(1, Bytes);
	FRTSOrderInbox Inbox;
	FRTSOrderReceipt Answer;
	Inbox.Receive(Parts[0], 0, Answer);
	TestFalse(TEXT("not yet"), Inbox.Expire(1.99, Answer));
	TestTrue(TEXT("expired"), Inbox.Expire(2, Answer) && Answer.Reason == R::Expired);
	for (const auto& Part : Parts)
	{
		Inbox.Receive(Part, 3, Answer);
	}
	TestTrue(TEXT("expired replay"), Answer.Reason == R::Expired);
	const auto Paused = C::Parts(2, Bytes);
	for (int32 Index = 0; Index < Paused.Num(); ++Index)
	{
		Inbox.Receive(Paused[Index], 3, Answer, Index == 0);
	}
	TestTrue(TEXT("pause persists through assembly"), Answer.Reason == R::Paused);
	Parts[0].Data.Pop();
	TestTrue(TEXT("short"), Inbox.Receive(Parts[0], 4, Answer));
	TestTrue(TEXT("out of order"), Inbox.Receive(Parts[1], 4, Answer));
	TestFalse(TEXT("malformed query"), Inbox.Query(FRTSStartWire(), 4, Parts[0]));
	FRTSOrderQuota Bucket;
	TestTrue(TEXT("framing"), Bucket.Charge(0, RTSOrders::MaxBytes, true) > 0);
	TestEqual(TEXT("refill"), Bucket.Charge(1, 1, true), uint16(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderHistoryTest, "RTS.Net.Orders.History",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderHistoryTest::RunTest(const FString&)
{
	using namespace RTSOrderTests;
	FRTSOrderInbox Inbox;
	TArray<uint8> Bytes;
	C::Encode(Example(T::SetUnitToIdle), Bytes);
	FRTSOrderReceipt Answer;
	constexpr uint32 BeyondHistory = 257;
	for (uint32 Id = 1; Id <= BeyondHistory; ++Id)
	{
		Inbox.Receive(C::Parts(Id, Bytes)[0], Id, Answer);
		Inbox.Drain([](FRTSOrderWork& Work)
		{
			Work.Result.Accepted = 1;
		}, [](const FRTSOrderReceipt&) {});
	}
	Inbox.Receive(C::Parts(1, Bytes)[0], BeyondHistory, Answer);
	TestTrue(TEXT("evicted"), Answer.Reason == R::Expired);
	Inbox.Receive(C::Parts(2, Bytes)[0], BeyondHistory, Answer);
	TestTrue(TEXT("oldest cached"), Answer.Accepted == 1);
	Inbox.Receive(C::Parts(BeyondHistory + 2, Bytes)[0], BeyondHistory, Answer);
	TestTrue(TEXT("gap"), Answer.Reason == R::Gap && Inbox.Processed() == BeyondHistory);
	Answer.Id = 1;
	Answer.Reason = R::Queue;
	Answer.Errors = {0, 1};
	Answer.Accepted = 1;
	FRTSStartWire Wire;
	Answer.Write(Wire);
	TestTrue(TEXT("partial"), Answer.Read(Wire) && Answer.Status() == ERTSOrderStatus::Partial);
	Wire.Cursor = 0;
	Wire.Data.Last() = 0;
	TestFalse(TEXT("inconsistent results"), Answer.Read(Wire));
	TMap<ERTSResourceType, int32> Price;
	Price.Add(ERTSResourceType::Resource_Metal, MAX_int32);
	TestTrue(TEXT("exact limit"), FRTSPlacementValidator::ValidCost(Price, 1));
	TestFalse(TEXT("cost overflow"), FRTSPlacementValidator::ValidCost(Price, 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderReservationTest, "RTS.Net.Orders.Reservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderReservationTest::RunTest(const FString&)
{
	constexpr int32 Steps = 3;
	for (int32 FailAfter = 0; FailAfter <= Steps; ++FailAfter)
	{
		int32 Outstanding = 0;
		FRTSOrderReservation Reservation;
		for (int32 Step = 0; Step < FailAfter; ++Step)
		{
			++Outstanding;
			Reservation.Acquire([this, &Outstanding, &Reservation, Step]()
			{
				Reservation.Revert();
				TestEqual(TEXT("reverse order"), --Outstanding, Step);
			});
		}
		Reservation.Revert();
		Reservation.Revert();
		TestEqual(TEXT("release exactly once"), Outstanding, 0);
	}
	bool bReleased = false;
	{
		FRTSOrderReservation Reservation;
		Reservation.Acquire([&bReleased]()
		{
			bReleased = true;
		});
		Reservation.Commit();
	}
	TestFalse(TEXT("accepted ownership transferred"), bReleased);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderLineTest, "RTS.Net.Orders.Lines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderLineTest::RunTest(const FString&)
{
	FRTSNetRuntimeActorRecordData Record;
	Record.ActorId = 1;
	Record.ClassNumber = 1;
	Record.Kind = ERTSNetRuntimeActorKind::FieldTrench;
	TArray<FRTSNetLinePiece> Pieces;
	Pieces.SetNum(39);
	for (auto& Piece : Pieces)
	{
		Piece.LengthScaleMilli = 1000;
	}
	Pieces.Last().RelativeLocationCm.X = 90000;
	FRTSNetLinePieceWire::Write(Pieces, 0, Record.State.Extra);
	const auto Bytes = FRTSOrderLines::Split(Record, 1);
	if (not TestEqual(TEXT("split"), Bytes.Num(), 2))
	{
		return false;
	}
	FRTSOrderLines Receiver;
	FRTSNetRuntimeActorRecordData Part;
	FRTSNetRuntimeActorRecordData Complete;
	TestTrue(TEXT("first"), Receiver.Parse(Bytes[0].GetData(), Bytes[0].Num(), Part) && Receiver.Accept(Part, Complete));
	TestFalse(TEXT("no partial spawn"), Complete.ActorId != 0);
	TestFalse(TEXT("overlap"), Receiver.Accept(Part, Complete));
	TestTrue(TEXT("second"), Receiver.Parse(Bytes[1].GetData(), Bytes[1].Num(), Part) && Receiver.Accept(Part, Complete));
	TestTrue(TEXT("all pieces"), Complete.State == Record.State);
	TestTrue(TEXT("old ignored"), Receiver.Accept(Part, Complete) && not Complete.ActorId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOrderSocketTest, "RTS.Net.Orders.AttachmentPoint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOrderSocketTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Points = {FVector(0, 0, 0), FVector(60, 0, 0), FVector(MAX_dbl)};
	TestEqual(TEXT("Rounded guest pose"), RTSOrderSockets::Nearest(Points, FVector(2, -2, 3)), 0);
	TestEqual(TEXT("Closest of two"), RTSOrderSockets::Nearest(Points, FVector(40, 0, 0)), 1);
	TestEqual(TEXT("Nothing in reach"), RTSOrderSockets::Nearest(Points, FVector(0, 200, 0)), int32(INDEX_NONE));
	TestEqual(TEXT("No free point"), RTSOrderSockets::Nearest({}, FVector::ZeroVector), int32(INDEX_NONE));
	return true;
}
#endif
