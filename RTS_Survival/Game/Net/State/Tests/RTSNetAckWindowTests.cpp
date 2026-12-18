// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the batch acknowledgements (FRTSNetAckMessage, FRTSNetAckReceiver, FRTSNetSentBatchRing): the bytes of
// the message, the mask a client builds from what arrived, across the wrap of the 16-bit batch number, and that
// the host tells acknowledged from lost batches when messages are lost, late or doubled.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetAckWindow.h"

namespace RTSNetAckWindowTestsPrivate
{
	/** What a client holds after it received these batches in this order. */
	FRTSNetAckMessage ReceiveAll(const TArray<int32>& BatchNumbers, FString& OutNewPattern)
	{
		FRTSNetAckReceiver Receiver;
		for (const int32 BatchNumber : BatchNumbers)
		{
			OutNewPattern += Receiver.NoteBatchReceived(static_cast<uint16>(BatchNumber)) ? TEXT("1") : TEXT("0");
		}
		return Receiver.MakeMessage();
	}

	/**
	 * @brief Receives the batches and compares with the values of the independent Python model (scratchpad
	 * netstate_model.py), which keeps the set of received numbers and derives the mask from it.
	 * @param ExpectedNewPattern One character per batch: 1 when it counted as new.
	 */
	void TestReceiver(FAutomationTestBase& Test, const TCHAR* Name, const TArray<int32>& BatchNumbers,
	                  const int32 ExpectedNewest, const uint64 ExpectedMask, const TCHAR* ExpectedNewPattern)
	{
		FString NewPattern;
		const FRTSNetAckMessage Message = ReceiveAll(BatchNumbers, NewPattern);
		if (static_cast<int32>(Message.NewestBatchNumber) != ExpectedNewest || Message.EarlierMask != ExpectedMask
			|| NewPattern != ExpectedNewPattern)
		{
			Test.AddError(FString::Printf(
				TEXT("%s: expected newest %d mask 0x%016llX new %s, got newest %d mask 0x%016llX new %s"), Name,
				ExpectedNewest, ExpectedMask, ExpectedNewPattern, static_cast<int32>(Message.NewestBatchNumber),
				Message.EarlierMask, *NewPattern));
		}
	}

	TArray<int32> MakeRange(const int32 First, const int32 Count, const int32 Step)
	{
		TArray<int32> Numbers;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Numbers.Add(First + Index * Step);
		}
		return Numbers;
	}

	/** A host ring and a client receiver with a line between them that the test decides about per message. */
	struct FAckLine
	{
		FRTSNetSentBatchRing Ring;
		FRTSNetAckReceiver Receiver;
		double NowSeconds = 100.0;
		int32 NewlyAckedTotal = 0;

		/** @return The number of the batch; the client gets it when bBatchArrives, the host its answer when bAckArrives. */
		uint16 SendBatch(const bool bBatchArrives, const bool bAckArrives)
		{
			NowSeconds += 0.1;
			const uint16 BatchNumber = Ring.NoteSent(NowSeconds, 8);
			if (not bBatchArrives)
			{
				return BatchNumber;
			}
			Receiver.NoteBatchReceived(BatchNumber);
			if (bAckArrives)
			{
				FRTSNetAckedBatches NewlyAcked;
				NewlyAckedTotal += Ring.NoteAck(Receiver.MakeMessage(), NowSeconds + 0.03, NewlyAcked);
			}
			return BatchNumber;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAckMessageKnownBytesTest, "RTS.Net.State.Ack.MessageKnownBytes",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAckMessageKnownBytesTest::RunTest(const FString& Parameters)
{
	// From the Python model: struct.pack('<BHQ', 1, 0xBEEF, 0x8000000000000036).
	const uint8 Expected[] = {0x01, 0xEF, 0xBE, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80};
	constexpr int32 NumExpected = UE_ARRAY_COUNT(Expected);
	TestEqual(TEXT("An acknowledgement is 11 bytes"), FRTSNetAckMessage::NumBytes, NumExpected);
	TestEqual(TEXT("The mask names 64 batches"), FRTSNetAckMessage::MaskBatches, 64);
	FRTSNetAckMessage Message;
	Message.NewestBatchNumber = 0xBEEF;
	Message.EarlierMask = 0x8000000000000036ull;
	TArray<uint8> Payload;
	Message.Write(Payload);
	TestEqual(TEXT("Message length"), Payload.Num(), NumExpected);
	for (int32 Index = 0; Index < Payload.Num() && Index < NumExpected; ++Index)
	{
		TestEqual(*FString::Printf(TEXT("Message byte %d"), Index), static_cast<int32>(Payload[Index]),
		          static_cast<int32>(Expected[Index]));
	}

	FRTSNetAckMessage Back;
	TestTrue(TEXT("The message is read"), FRTSNetAckMessage::TryRead(Payload.GetData(), Payload.Num(), Back));
	TestEqual(TEXT("Newest there and back"), static_cast<int32>(Back.NewestBatchNumber), 0xBEEF);
	TestTrue(TEXT("Mask there and back"), Back.EarlierMask == 0x8000000000000036ull);

	TestFalse(TEXT("A message cut short is refused"),
	          FRTSNetAckMessage::TryRead(Payload.GetData(), Payload.Num() - 1, Back));
	TestFalse(TEXT("A null message is refused"), FRTSNetAckMessage::TryRead(nullptr, FRTSNetAckMessage::NumBytes, Back));
	TArray<uint8> TooLong = Payload;
	TooLong.Add(0);
	TestFalse(TEXT("A message with a byte too many is refused"),
	          FRTSNetAckMessage::TryRead(TooLong.GetData(), TooLong.Num(), Back));
	TArray<uint8> OtherKind = Payload;
	OtherKind[0] = 2;
	TestFalse(TEXT("A message of another kind is refused"),
	          FRTSNetAckMessage::TryRead(OtherKind.GetData(), OtherKind.Num(), Back));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAckReceiverMaskTest, "RTS.Net.State.Ack.ReceiverMask",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAckReceiverMaskTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetAckWindowTestsPrivate;
	FRTSNetAckReceiver Fresh;
	TestFalse(TEXT("A receiver without batches says so"), Fresh.GetHasReceived());

	TestReceiver(*this, TEXT("In order"), {10, 11, 12, 13}, 13, 0x0000000000000007ull, TEXT("1111"));
	// 105 and 102 never arrived; 104 arrived after 106.
	TestReceiver(*this, TEXT("Gaps and a late batch"), {100, 101, 103, 106, 104}, 106, 0x0000000000000036ull,
	             TEXT("11111"));
	TestReceiver(*this, TEXT("Doubled batches"), {5, 6, 6, 5, 7}, 7, 0x0000000000000003ull, TEXT("11001"));
	// The shift by the full width of the mask: the old newest batch lands on the last bit, or falls off.
	TestReceiver(*this, TEXT("Jump of 64"), {0, 64}, 64, 0x8000000000000000ull, TEXT("11"));
	TestReceiver(*this, TEXT("Jump of 65"), {0, 65}, 65, 0x0000000000000000ull, TEXT("11"));
	// 205 lies 65 behind 270 and is not counted; 206 lies 64 behind and gets the last bit.
	TestReceiver(*this, TEXT("Older than the mask reaches"), {200, 270, 205, 206}, 270, 0x8000000000000000ull,
	             TEXT("1101"));
	const FString EightyNew = FString::ChrN(80, TEXT('1'));
	TestReceiver(*this, TEXT("Eighty in order"), MakeRange(1000, 80, 1), 1079, 0xFFFFFFFFFFFFFFFFull, *EightyNew);
	TestReceiver(*this, TEXT("Every other batch"), MakeRange(0, 80, 2), 158, 0xAAAAAAAAAAAAAAAAull, *EightyNew);

	FRTSNetAckReceiver Receiver;
	Receiver.NoteBatchReceived(9);
	Receiver.Reset();
	TestFalse(TEXT("Reset forgets what arrived"), Receiver.GetHasReceived());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAckReceiverWrapTest, "RTS.Net.State.Ack.ReceiverMaskAcrossWrap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAckReceiverWrapTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetAckWindowTestsPrivate;
	// Batch 0 follows 65535. Compared as plain numbers, 0 and 2 would be the oldest batches here, the newest
	// would stay 65534 and 65535 would count as newer than 2.
	TestReceiver(*this, TEXT("Across the wrap"), {65533, 65534, 0, 2, 65535}, 2, 0x000000000000001Eull, TEXT("11111"));
	TestReceiver(*this, TEXT("Wrap in order"), MakeRange(65530, 3, 1), 65532, 0x0000000000000003ull, TEXT("111"));

	// In order through the wrap: after each batch the mask is every batch before it.
	FRTSNetAckReceiver Receiver;
	for (int32 Count = 0; Count < 70000; ++Count)
	{
		const uint16 BatchNumber = static_cast<uint16>(65000 + Count);
		const bool bIsNew = Receiver.NoteBatchReceived(BatchNumber);
		const FRTSNetAckMessage Message = Receiver.MakeMessage();
		const uint64 ExpectedMask = Count >= 64 ? 0xFFFFFFFFFFFFFFFFull : (static_cast<uint64>(1) << Count) - 1;
		if (not bIsNew || Message.NewestBatchNumber != BatchNumber || Message.EarlierMask != ExpectedMask)
		{
			AddError(FString::Printf(TEXT("Batch %d (the %d-th): new %d newest %d mask 0x%016llX, expected mask 0x%016llX"),
			                         static_cast<int32>(BatchNumber), Count, bIsNew ? 1 : 0,
			                         static_cast<int32>(Message.NewestBatchNumber), Message.EarlierMask, ExpectedMask));
			break;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSentRingRoundTripTest, "RTS.Net.State.Ack.SentRingRoundTrip",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSentRingRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetAckWindowTestsPrivate;
	FAckLine Line;
	TestEqual(TEXT("The first batch is number 0"), static_cast<int32>(Line.Ring.GetNextBatchNumber()), 0);
	// Batches 0 to 9: batch 3 and batch 7 are lost on the way to the client.
	for (int32 Index = 0; Index < 10; ++Index)
	{
		const bool bBatchArrives = Index != 3 && Index != 7;
		const uint16 BatchNumber = Line.SendBatch(bBatchArrives, true);
		TestEqual(TEXT("Numbers are handed out in order"), static_cast<int32>(BatchNumber), Index);
	}
	for (int32 Index = 0; Index < 10; ++Index)
	{
		const bool bMustBeAcked = Index != 3 && Index != 7;
		TestEqual(*FString::Printf(TEXT("Batch %d acknowledged"), Index),
		          Line.Ring.GetIsAcked(static_cast<uint16>(Index)), bMustBeAcked);
		TestTrue(*FString::Printf(TEXT("Batch %d held"), Index), Line.Ring.GetIsHeld(static_cast<uint16>(Index)));
	}
	TestEqual(TEXT("Sent"), static_cast<int32>(Line.Ring.GetNumSent()), 10);
	TestEqual(TEXT("Acknowledged"), static_cast<int32>(Line.Ring.GetNumAcked()), 8);
	TestEqual(TEXT("Each batch was confirmed once"), Line.NewlyAckedTotal, 8);
	TestFalse(TEXT("A batch that was never sent is not held"), Line.Ring.GetIsHeld(10));
	TestFalse(TEXT("A batch that was never sent is not acknowledged"), Line.Ring.GetIsAcked(10));
	// Every answer came 30 ms after its batch.
	TestEqual(TEXT("Mean round trip"), Line.Ring.GetMeanRoundTripSeconds(), 0.03, 1.e-6);
	TestEqual(TEXT("Largest round trip"), Line.Ring.GetMaxRoundTripSeconds(), 0.03, 1.e-6);

	// The same message again, and a message that names batches that were never sent.
	FRTSNetAckedBatches NewlyAcked;
	TestEqual(TEXT("A doubled message confirms nothing"),
	          Line.Ring.NoteAck(Line.Receiver.MakeMessage(), Line.NowSeconds + 5.0, NewlyAcked), 0);
	TestEqual(TEXT("A doubled message leaves the round trip alone"), Line.Ring.GetMaxRoundTripSeconds(), 0.03, 1.e-6);
	FRTSNetAckMessage Invented;
	Invented.NewestBatchNumber = 5000;
	Invented.EarlierMask = 0xFFFFFFFFFFFFFFFFull;
	TestEqual(TEXT("A message about batches that were never sent confirms nothing"),
	          Line.Ring.NoteAck(Invented, Line.NowSeconds, NewlyAcked), 0);
	TestEqual(TEXT("Acknowledged is unchanged"), static_cast<int32>(Line.Ring.GetNumAcked()), 8);

	// A message that names the lost batch 3 after all (it was only late) confirms exactly that one.
	FRTSNetAckMessage Late;
	Late.NewestBatchNumber = 9;
	Late.EarlierMask = static_cast<uint64>(1) << 5;
	TestEqual(TEXT("A late batch is confirmed by the mask"), Line.Ring.NoteAck(Late, Line.NowSeconds, NewlyAcked), 1);
	TestEqual(TEXT("The late batch is the one reported"), static_cast<int32>(NewlyAcked.BatchNumbers[0]), 3);
	TestTrue(TEXT("Batch 3 is acknowledged now"), Line.Ring.GetIsAcked(3));
	TestFalse(TEXT("Batch 7 is still not acknowledged"), Line.Ring.GetIsAcked(7));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSentRingLostAcksTest, "RTS.Net.State.Ack.SentRingLostAndLateAcks",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSentRingLostAcksTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetAckWindowTestsPrivate;
	// Every batch arrives, but only the answer to every 50th: each answer repeats the 64 batches before it.
	FAckLine Line;
	for (int32 Index = 0; Index < 150; ++Index)
	{
		Line.SendBatch(true, Index % 50 == 49);
	}
	TestEqual(TEXT("Sent"), static_cast<int32>(Line.Ring.GetNumSent()), 150);
	TestEqual(TEXT("All acknowledged though 147 answers were lost"), static_cast<int32>(Line.Ring.GetNumAcked()), 150);

	// Only the answer to the 80th batch: 65 batches per answer, so the first 15 stay unconfirmed.
	FAckLine SparseLine;
	for (int32 Index = 0; Index < 80; ++Index)
	{
		SparseLine.SendBatch(true, Index == 79);
	}
	TestEqual(TEXT("One answer confirms 65 batches"), static_cast<int32>(SparseLine.Ring.GetNumAcked()), 65);
	TestFalse(TEXT("Batch 14 lies before the mask"), SparseLine.Ring.GetIsAcked(14));
	TestTrue(TEXT("Batch 15 is the oldest in the mask"), SparseLine.Ring.GetIsAcked(15));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSentRingCapacityTest, "RTS.Net.State.Ack.SentRingKeeps256AndWraps",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSentRingCapacityTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetAckWindowTestsPrivate;
	TestEqual(TEXT("The ring keeps 256 batches"), FRTSNetSentBatchRing::Capacity, 256);
	// 300 batches reach the client, no answer reaches the host.
	FAckLine Line;
	for (int32 Index = 0; Index < 300; ++Index)
	{
		Line.SendBatch(true, false);
	}
	TestFalse(TEXT("Batch 43 left the ring"), Line.Ring.GetIsHeld(43));
	TestTrue(TEXT("Batch 44 is the oldest held"), Line.Ring.GetIsHeld(44));
	TestTrue(TEXT("Batch 299 is held"), Line.Ring.GetIsHeld(299));
	int64 SettledSent = 0;
	int64 SettledAcked = 0;
	// The newest batch was sent at NowSeconds, the one before it 0.1 s earlier, and so on: ten batches are
	// younger than this.
	constexpr double SettleSeconds = 0.95;
	Line.Ring.GetSettledCounts(Line.NowSeconds, SettleSeconds, SettledSent, SettledAcked);
	TestEqual(TEXT("Settled: 44 that left the ring and 246 that are old enough"),
	          static_cast<int32>(SettledSent), 290);
	TestEqual(TEXT("Settled: none acknowledged"), static_cast<int32>(SettledAcked), 0);
	Line.Ring.GetSettledCounts(Line.NowSeconds + 60.0, SettleSeconds, SettledSent, SettledAcked);
	TestEqual(TEXT("Settled after a minute: all"), static_cast<int32>(SettledSent), 300);

	// An answer about batch 10, which left the ring, confirms nothing; one about batch 299 confirms what it
	// names: 299 down to 235.
	FRTSNetAckMessage Old;
	Old.NewestBatchNumber = 10;
	Old.EarlierMask = 0xFFFFFFFFFFFFFFFFull;
	FRTSNetAckedBatches NewlyAcked;
	TestEqual(TEXT("An answer about batches that left the ring confirms nothing"),
	          Line.Ring.NoteAck(Old, Line.NowSeconds, NewlyAcked), 0);
	TestEqual(TEXT("An answer confirms the 65 batches it names"),
	          Line.Ring.NoteAck(Line.Receiver.MakeMessage(), Line.NowSeconds, NewlyAcked), 65);
	TestEqual(TEXT("The list holds them all"), NewlyAcked.Num, FRTSNetAckedBatches::MaxBatches);
	TestEqual(TEXT("Newest first"), static_cast<int32>(NewlyAcked.BatchNumbers[0]), 299);
	TestEqual(TEXT("Oldest last"), static_cast<int32>(NewlyAcked.BatchNumbers[64]), 235);
	Line.Ring.GetSettledCounts(Line.NowSeconds + 60.0, SettleSeconds, SettledSent, SettledAcked);
	TestEqual(TEXT("Settled: acknowledged"), static_cast<int32>(SettledAcked), 65);

	// Through the wrap of the 16-bit number with every answer arriving: nothing is lost, and the batch after
	// 65535 is 0.
	FAckLine WrapLine;
	constexpr int32 NumWrapBatches = 65836;
	for (int32 Index = 0; Index < NumWrapBatches; ++Index)
	{
		const uint16 BatchNumber = WrapLine.SendBatch(true, true);
		if (BatchNumber != static_cast<uint16>(Index) || not WrapLine.Ring.GetIsAcked(BatchNumber))
		{
			AddError(FString::Printf(TEXT("Batch %d got number %d, acknowledged %d"), Index,
			                         static_cast<int32>(BatchNumber), WrapLine.Ring.GetIsAcked(BatchNumber) ? 1 : 0));
			break;
		}
	}
	TestEqual(TEXT("The number wrapped"), static_cast<int32>(WrapLine.Ring.GetNextBatchNumber()), 300);
	TestEqual(TEXT("Across the wrap: sent"), static_cast<int32>(WrapLine.Ring.GetNumSent()), NumWrapBatches);
	TestEqual(TEXT("Across the wrap: acknowledged"), static_cast<int32>(WrapLine.Ring.GetNumAcked()), NumWrapBatches);
	TestEqual(TEXT("Across the wrap: each confirmed once"), WrapLine.NewlyAckedTotal, NumWrapBatches);
	// The last 256 batches are the numbers 44 to 299 of the second round.
	TestTrue(TEXT("Batch 44 of the second round is held"), WrapLine.Ring.GetIsHeld(44));
	TestTrue(TEXT("Batch 299 of the second round is held"), WrapLine.Ring.GetIsHeld(299));
	TestFalse(TEXT("Batch 43 of the second round left the ring"), WrapLine.Ring.GetIsHeld(43));
	TestFalse(TEXT("Batch 65535 left the ring"), WrapLine.Ring.GetIsHeld(65535));
	TestFalse(TEXT("Batch 300 of the first round left the ring"), WrapLine.Ring.GetIsHeld(300));

	WrapLine.Ring.Reset();
	TestEqual(TEXT("Reset starts at batch 0"), static_cast<int32>(WrapLine.Ring.GetNextBatchNumber()), 0);
	TestEqual(TEXT("Reset forgets the counts"), static_cast<int32>(WrapLine.Ring.GetNumSent()), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetAckOnePerFrameTest, "RTS.Net.State.Ack.OnePerFrame",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetAckOnePerFrameTest::RunTest(const FString& Parameters)
{
	// The channel's use of the receiver: every batch is noted, and one message per frame names them all. Two
	// clients get the same batches at the same times; one answers each batch (the rule before), one each frame.
	// The host must hear of every batch from both, and measure the same round trip.
	FRTSNetSentBatchRing RingPerBatch;
	FRTSNetSentBatchRing RingPerFrame;
	FRTSNetAckReceiver PerBatch;
	FRTSNetAckReceiver PerFrame;
	TestEqual(TEXT("Nothing to report before a batch"), PerFrame.GetNumUnreported(), 0);
	constexpr double LineSeconds = 0.04;
	constexpr int32 NumFrames = 200;
	int32 NumMessagesPerBatch = 0;
	int32 NumMessagesPerFrame = 0;
	int32 NumBatches = 0;
	int32 NumAckedPerFrame = 0;
	double NowSeconds = 50.0;
	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		NowSeconds += 0.017;
		// Zero to three batches a frame; every seventh message of the per-frame client is lost on the way back.
		const int32 NumInFrame = (Frame * 7 + 3) % 4;
		for (int32 Index = 0; Index < NumInFrame; ++Index)
		{
			const uint16 BatchNumber = RingPerBatch.NoteSent(NowSeconds, 8);
			TestEqual(TEXT("Both rings hand out the same number"), static_cast<int32>(RingPerFrame.NoteSent(NowSeconds, 8)),
			          static_cast<int32>(BatchNumber));
			++NumBatches;
			PerBatch.NoteBatchReceived(BatchNumber);
			FRTSNetAckedBatches Acked;
			RingPerBatch.NoteAck(PerBatch.MakeMessage(), NowSeconds + LineSeconds, Acked);
			++NumMessagesPerBatch;
			TestTrue(TEXT("A new batch counts"), PerFrame.NoteBatchReceived(BatchNumber));
			// A batch the line doubled is not news and asks for no message.
			TestFalse(TEXT("A doubled batch does not count"), PerFrame.NoteBatchReceived(BatchNumber));
		}
		TestEqual(TEXT("The frame's batches wait for the message"), PerFrame.GetNumUnreported(), NumInFrame);
		if (PerFrame.GetNumUnreported() == 0)
		{
			continue;
		}
		const FRTSNetAckMessage Message = PerFrame.MakeMessage();
		PerFrame.NoteReported();
		TestEqual(TEXT("Nothing waits after the message"), PerFrame.GetNumUnreported(), 0);
		++NumMessagesPerFrame;
		if (NumMessagesPerFrame % 7 == 0)
		{
			continue;
		}
		FRTSNetAckedBatches Acked;
		NumAckedPerFrame += RingPerFrame.NoteAck(Message, NowSeconds + LineSeconds, Acked);
	}
	TestEqual(TEXT("Every batch is confirmed although messages were lost"), NumAckedPerFrame, NumBatches);
	TestEqual(TEXT("As many as with a message per batch"), static_cast<int32>(RingPerBatch.GetNumAcked()), NumBatches);
	TestTrue(TEXT("Fewer messages than batches"), NumMessagesPerFrame * 3 < NumMessagesPerBatch * 2);
	// The frame's message leaves when the frame's messages left before, so the round trip is the same one.
	TestTrue(TEXT("The round trip is the line's, as with a message per batch"),
	         FMath::IsNearlyEqual(RingPerFrame.GetMeanRoundTripSeconds(), LineSeconds, 1.0e-9)
	         && FMath::IsNearlyEqual(RingPerBatch.GetMeanRoundTripSeconds(), LineSeconds, 1.0e-9));
	TestTrue(TEXT("No round trip above the line's"), RingPerFrame.GetMaxRoundTripSeconds() < LineSeconds + 1.0e-9);

	// A frame after a hang: 150 batches at once. The channel sends as soon as MaxUnreportedBatches wait, so no
	// batch falls out of the 65 a message names.
	FRTSNetSentBatchRing HangRing;
	FRTSNetAckReceiver HangReceiver;
	int32 NumHangAcked = 0;
	int32 NumHangMessages = 0;
	constexpr int32 NumHangBatches = 150;
	for (int32 Index = 0; Index < NumHangBatches; ++Index)
	{
		HangReceiver.NoteBatchReceived(HangRing.NoteSent(10.0 + Index * 0.007, 8));
		const bool bIsLastOfFrame = Index == NumHangBatches - 1;
		if (HangReceiver.GetNumUnreported() >= FRTSNetAckReceiver::MaxUnreportedBatches
			|| (bIsLastOfFrame && HangReceiver.GetNumUnreported() > 0))
		{
			const FRTSNetAckMessage Message = HangReceiver.MakeMessage();
			HangReceiver.NoteReported();
			++NumHangMessages;
			// Every second message is lost: each batch is named by two.
			if (NumHangMessages % 2 == 0)
			{
				continue;
			}
			FRTSNetAckedBatches Acked;
			NumHangAcked += HangRing.NoteAck(Message, 12.0, Acked);
		}
	}
	TestEqual(TEXT("A hang's batches take five messages"), NumHangMessages, 5);
	// Messages 1, 3 and 5 arrive; they name the batches 0-31, 31-95 and 85-149.
	TestEqual(TEXT("All confirmed with every second message lost"), NumHangAcked, NumHangBatches);
	TestTrue(TEXT("The threshold leaves each batch in two messages"),
	         FRTSNetAckReceiver::MaxUnreportedBatches * 2 <= FRTSNetAckMessage::MaskBatches);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
