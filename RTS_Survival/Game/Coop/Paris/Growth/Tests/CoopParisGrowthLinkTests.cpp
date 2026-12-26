// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Growth/CoopParisGrowthLink.h"

namespace CoopParisGrowthLinkTestsPrivate
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using FPacket = FCoopParisGrowthPacket;

	TArray<uint8> MakeBytes(const int32 Count, const int32 Seed)
	{
		TArray<uint8> Bytes;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Bytes.Add(static_cast<uint8>((Index * 31 + Seed) % 251));
		}
		return Bytes;
	}

	/** The guest's side; its growth only writes down what it is given. */
	struct FGuest
	{
		FCoopParisGrowthLink Link;
		TArray<TArray<uint8>> Rows;
		TArray<TArray<uint8>> States;
		bool bAcceptsRows = true;
		bool bAcceptsStates = true;

		FGuest()
		{
			Link.ApplyRow = [this](const TConstArrayView<uint8> Row)
			{
				Rows.Emplace(Row);
				return bAcceptsRows;
			};
			Link.ApplyState = [this](const TConstArrayView<uint8> State)
			{
				States.Emplace(State);
				return bAcceptsStates;
			};
		}

		void Take(const TArray<FPacket>& Packets)
		{
			for (const FPacket& Packet : Packets)
			{
				Link.Receive(Packet);
			}
		}

		void TakeState(const TArray<uint8>& State, const uint32 Sequence)
		{
			Take(FCoopParisGrowthLink::Split(State, Sequence));
		}
	};

	TArray<FPacket> TakeAll(FCoopParisGrowthOutbox& Outbox)
	{
		TArray<FPacket> Packets;
		while (Outbox.GetWaiting() > 0)
		{
			Packets.Add(Outbox.Take());
		}
		return Packets;
	}

	/** The packets of one row, as the host sends them. */
	TArray<FPacket> MakeRow(const TArray<uint8>& Row, const uint32 Sequence)
	{
		FCoopParisGrowthOutbox Outbox;
		(void)Outbox.AddRow(Row, Sequence);
		return TakeAll(Outbox);
	}

	constexpr int32 LongBytes = FCoopParisGrowthOutbox::PacketBytes * 3 + 17;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthSplitTest, "RTS.Coop.Paris.Growth.Split",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthSplitTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	constexpr int32 Limit = FCoopParisGrowthOutbox::PacketBytes;
	for (const int32 Size : {0, 1, Limit - 1, Limit, Limit + 1, Limit * 40})
	{
		const TArray<uint8> State = MakeBytes(Size, 3);
		const TArray<FPacket> Packets = FCoopParisGrowthLink::Split(State, 9);
		TArray<uint8> Joined;
		for (int32 Index = 0; Index < Packets.Num(); ++Index)
		{
			TestEqual(TEXT("Part"), static_cast<int32>(Packets[Index].Part), Index);
			TestEqual(TEXT("Part count"), static_cast<int32>(Packets[Index].PartCount), Packets.Num());
			TestEqual(TEXT("Sequence"), Packets[Index].Sequence, 9u);
			TestTrue(TEXT("Fits one packet"), Packets[Index].Bytes.Num() <= Limit);
			Joined.Append(Packets[Index].Bytes);
		}
		TestEqual(TEXT("Number of packets"), Packets.Num(), FMath::Max(1, FMath::DivideAndRoundUp(Size, Limit)));
		TestTrue(TEXT("Same bytes"), Joined == State);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthJoinTest, "RTS.Coop.Paris.Growth.Join",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthJoinTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	FGuest Guest;
	const TArray<uint8> State = MakeBytes(LongBytes, 1);
	Guest.Take(MakeRow(MakeBytes(4, 4), 4));
	TestTrue(TEXT("A new guest waits"), Guest.Link.GetNeedsState());
	TestEqual(TEXT("and applies no rows"), Guest.Rows.Num(), 0);
	const TArray<FPacket> Parts = FCoopParisGrowthLink::Split(State, 5);
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		TestTrue(TEXT("Waits until the last part"), Guest.Link.GetNeedsState());
		Guest.Link.Receive(Parts[Index]);
		if (Index == 0)
		{
			// The state holds row 5 already; 6 and 7 come after it.
			Guest.Take(MakeRow(MakeBytes(4, 5), 5));
			Guest.Take(MakeRow(MakeBytes(4, 6), 6));
			Guest.Take(MakeRow(MakeBytes(LongBytes, 7), 7));
		}
	}
	TestFalse(TEXT("Has its state"), Guest.Link.GetNeedsState());
	TestTrue(TEXT("The whole state"), Guest.States.Num() == 1 && Guest.States[0] == State);
	TestTrue(TEXT("Rows 6 and 7 follow it"), Guest.Rows.Num() == 2 && Guest.Rows[0] == MakeBytes(4, 6)
		&& Guest.Rows[1] == MakeBytes(LongBytes, 7));
	Guest.TakeState(MakeBytes(5, 9), 7);
	TestEqual(TEXT("A state it does not need is ignored"), Guest.States.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthEmptyStateTest, "RTS.Coop.Paris.Growth.EmptyState",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthEmptyStateTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	FGuest Guest;
	Guest.TakeState({}, 0);
	TestFalse(TEXT("An empty state is a state"), Guest.Link.GetNeedsState());
	TestTrue(TEXT("Applied once, without bytes"), Guest.States.Num() == 1 && Guest.States[0].IsEmpty());
	Guest.Take(MakeRow({}, 1));
	Guest.Take(MakeRow(MakeBytes(3, 2), 2));
	TestEqual(TEXT("Rows follow from the first"), Guest.Rows.Num(), 2);

	FGuest Refusing;
	Refusing.bAcceptsStates = false;
	Refusing.TakeState(MakeBytes(5, 1), 3);
	TestTrue(TEXT("A refused state leaves it waiting"), Refusing.Link.GetNeedsState());
	Refusing.bAcceptsStates = true;
	Refusing.TakeState(MakeBytes(5, 1), 3);
	TestFalse(TEXT("The next one helps"), Refusing.Link.GetNeedsState());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthLossTest, "RTS.Coop.Paris.Growth.Loss",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthLossTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	FGuest Guest;
	Guest.TakeState({}, 0);
	Guest.Take(MakeRow(MakeBytes(4, 1), 1));
	Guest.Take(MakeRow(MakeBytes(4, 3), 3));
	TestTrue(TEXT("A gap needs a state"), Guest.Link.GetNeedsState());
	TestEqual(TEXT("Nothing after the gap"), Guest.Rows.Num(), 1);
	Guest.TakeState(MakeBytes(9, 2), 2);
	TestTrue(TEXT("Row 3 was kept"), not Guest.Link.GetNeedsState() && Guest.Rows.Num() == 2);

	// Nothing follows row 4, which got lost; the next state shows it.
	Guest.TakeState(MakeBytes(9, 4), 4);
	TestTrue(TEXT("A state ahead of the rows is taken"), not Guest.Link.GetNeedsState() && Guest.States.Num() == 3);

	const TArray<FPacket> Parts = FCoopParisGrowthLink::Split(MakeBytes(LongBytes, 8), 8);
	Guest.Link.Receive(Parts[0]);
	Guest.Link.Receive(Parts[2]);
	Guest.Link.Receive(Parts[3]);
	TestTrue(TEXT("A state with a hole is not used"), Guest.Link.GetNeedsState() && Guest.States.Num() == 3);
	Guest.Take(Parts);
	TestTrue(TEXT("The next one is"), not Guest.Link.GetNeedsState() && Guest.States.Num() == 4);

	Guest.bAcceptsRows = false;
	Guest.Take(MakeRow(MakeBytes(4, 9), 9));
	TestTrue(TEXT("A refused row needs a state"), Guest.Link.GetNeedsState());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthLongRowTest, "RTS.Coop.Paris.Growth.LongRow",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthLongRowTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	const TArray<uint8> Long = MakeBytes(LongBytes, 1);
	const TArray<FPacket> Pieces = MakeRow(Long, 1);
	TestEqual(TEXT("Four pieces"), Pieces.Num(), 4);
	for (int32 Missing = 0; Missing < Pieces.Num(); ++Missing)
	{
		FGuest Guest;
		Guest.TakeState({}, 0);
		TArray<FPacket> Rest = Pieces;
		Rest.RemoveAt(Missing);
		Guest.Take(Rest);
		TestEqual(TEXT("Never half a row"), Guest.Rows.Num(), 0);
		Guest.Take(MakeRow(MakeBytes(4, 2), 2));
		TestTrue(TEXT("The next row shows the loss"), Guest.Link.GetNeedsState() && Guest.Rows.IsEmpty());
	}
	FGuest Guest;
	Guest.TakeState({}, 0);
	for (const FPacket& Piece : Pieces)
	{
		Guest.Link.Receive(Piece);
		Guest.Link.Receive(Piece);
	}
	Guest.Link.Receive(Pieces[0]);
	TestTrue(TEXT("Double pieces do no harm"), Guest.Rows.Num() == 1 && Guest.Rows[0] == Long);
	Guest.Take(MakeRow(MakeBytes(4, 2), 2));
	TestEqual(TEXT("The next row follows"), Guest.Rows.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthDuplicateTest, "RTS.Coop.Paris.Growth.Duplicates",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthDuplicateTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	FGuest Guest;
	const TArray<uint8> State = MakeBytes(LongBytes, 1);
	const TArray<FPacket> Parts = FCoopParisGrowthLink::Split(State, 5);
	Guest.Take({Parts[0], Parts[1], Parts[0], Parts[1], Parts[2], Parts[2], Parts[3], Parts[3]});
	TestTrue(TEXT("One whole state"), Guest.States.Num() == 1 && Guest.States[0] == State);
	const TArray<FPacket> Row = MakeRow(MakeBytes(4, 6), 6);
	Guest.Take(Row);
	Guest.Take(Row);
	TestEqual(TEXT("A row counts once"), Guest.Rows.Num(), 1);
	TestFalse(TEXT("and is no reason for a state"), Guest.Link.GetNeedsState());

	// Two states without a row between them have the same number but not the same bytes.
	FGuest Other;
	const TArray<uint8> Later = MakeBytes(LongBytes, 2);
	Other.Take({Parts[0], Parts[1]});
	Other.TakeState(Later, 5);
	TestTrue(TEXT("States are not mixed"), Other.States.Num() == 1 && Other.States[0] == Later);

	FPacket Impossible = Parts[0];
	Impossible.Part = Impossible.PartCount;
	FPacket TooLong;
	TooLong.Sequence = 6;
	TooLong.Bytes.SetNumZeroed(FCoopParisGrowthOutbox::MaxPacketBytes + 1);
	Other.Take({Impossible, TooLong});
	TestTrue(TEXT("Damaged packets do nothing"), Other.States.Num() == 1 && Other.Rows.IsEmpty()
		&& not Other.Link.GetNeedsState());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthReturnTest, "RTS.Coop.Paris.Growth.Return",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthReturnTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	FGuest Guest;
	Guest.TakeState(MakeBytes(8, 1), 10);
	Guest.Take(MakeRow(MakeBytes(4, 11), 11));
	// The connection breaks inside a long row; the host drops the rest and sends a state to the next connection.
	Guest.Link.Receive(MakeRow(MakeBytes(LongBytes, 12), 12)[0]);
	Guest.TakeState(MakeBytes(LongBytes, 30), 30);
	Guest.Take(MakeRow(MakeBytes(4, 31), 31));
	TestTrue(TEXT("Up to date again"), not Guest.Link.GetNeedsState() && Guest.States.Num() == 2);
	TestTrue(TEXT("Row 31 follows"), Guest.Rows.Num() == 2 && Guest.Rows[1] == MakeBytes(4, 31));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisGrowthOutboxTest, "RTS.Coop.Paris.Growth.Outbox",
	CoopParisGrowthLinkTestsPrivate::Flags)

bool FCoopParisGrowthOutboxTest::RunTest(const FString&)
{
	using namespace CoopParisGrowthLinkTestsPrivate;
	using FOutbox = FCoopParisGrowthOutbox;
	FOutbox Outbox;
	Outbox.AddState(MakeBytes(FOutbox::PacketBytes * 200, 1), 1);
	(void)Outbox.AddRow(MakeBytes(4, 2), 2);
	TestTrue(TEXT("A state waits"), Outbox.GetHasState());
	TestEqual(TEXT("Nothing while too much is under way"), Outbox.GetAllowed(1000, FOutbox::MaxUnderWay), 0);
	int64 Now = 1000;
	TArray<FPacket> Sent;
	while (Outbox.GetWaiting() > 0 && Now < 60000)
	{
		constexpr int64 FrameMs = 7;
		Now += FrameMs;
		const int32 Allowed = Outbox.GetAllowed(Now, 0);
		TestTrue(TEXT("A few per frame"), Allowed <= FOutbox::MaxPerFrame);
		for (int32 Left = Allowed; Left > 0; --Left)
		{
			Sent.Add(Outbox.Take());
		}
	}
	TestEqual(TEXT("All sent"), Sent.Num(), 201);
	TestEqual(TEXT("The row after the state"), Sent.Last().Sequence, 2u);
	const double Expected = 200.0 * CoopParis::MsPerSecond / FOutbox::PacketsPerSecond;
	TestTrue(TEXT("At the set speed"), FMath::Abs(static_cast<double>(Now - 1000) - Expected) < 200.0);

	for (int32 Index = 0; Index < FOutbox::MaxWaitingRows; ++Index)
	{
		TestTrue(TEXT("Room for a row"), Outbox.AddRow(MakeBytes(1, Index), 3 + Index));
	}
	TestFalse(TEXT("Rows are no state"), Outbox.GetHasState());
	TestFalse(TEXT("Full"), Outbox.AddRow(MakeBytes(1, 0), 9999));
	(void)Outbox.Take();
	TestTrue(TEXT("Room again"), Outbox.AddRow(MakeBytes(1, 0), 9999));
	return true;
}

#endif
