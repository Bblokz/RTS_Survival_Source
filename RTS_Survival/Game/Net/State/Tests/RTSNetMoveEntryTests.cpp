// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the unit id and the movement entry on the wire (FRTSNetUnitIdWire, FRTSNetMoveEntry): the bytes of
// known ids and entries against an independent Python model (scratchpad slice2/move_entry_model.py), that what
// is read is bit for bit what the keyframe core's quantization gives, and that the reader refuses bytes that
// end inside an entry.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"

namespace RTSNetMoveEntryTestsPrivate
{
	FString ToHex(const uint8* Bytes, const int32 NumBytes)
	{
		FString Hex;
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Hex += FString::Printf(TEXT("%02X"), Bytes[Index]);
		}
		return Hex;
	}

	FRTSNetUnitId MakeId(const uint64 Value)
	{
		FRTSNetUnitId UnitId;
		UnitId.Value = Value;
		return UnitId;
	}

	void TestIdBytes(FAutomationTestBase& Test, const uint64 Value, const TCHAR* ExpectedHex)
	{
		uint8 Bytes[FRTSNetUnitIdWire::MaxBytes] = {};
		const int32 NumBytes = FRTSNetUnitIdWire::Write(MakeId(Value), Bytes);
		const FString Name = FString::Printf(TEXT("id %llu"), Value);
		Test.TestEqual(*(Name + TEXT(" bytes")), ToHex(Bytes, NumBytes), FString(ExpectedHex));
		Test.TestEqual(*(Name + TEXT(" length")), FRTSNetUnitIdWire::GetNumBytes(MakeId(Value)), NumBytes);
		FRTSNetUnitId ReadId;
		int32 NumBytesRead = 0;
		Test.TestTrue(*(Name + TEXT(" reads")), FRTSNetUnitIdWire::TryRead(Bytes, NumBytes, ReadId, NumBytesRead));
		Test.TestTrue(*(Name + TEXT(" reads the same id")), ReadId.Value == Value && NumBytesRead == NumBytes);
		for (int32 Shorter = 0; Shorter < NumBytes; ++Shorter)
		{
			Test.TestFalse(*(Name + TEXT(" cut short is refused")),
			               FRTSNetUnitIdWire::TryRead(Bytes, Shorter, ReadId, NumBytesRead));
		}
	}

	FRTSMoveKeyframe MakeKeyframe(const double TimeSeconds, const FVector& Position, const float YawDegrees)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = TimeSeconds;
		Keyframe.Position = Position;
		Keyframe.YawDegrees = YawDegrees;
		return Keyframe;
	}

	bool GetAreSame(const FRTSMovePrediction& Left, const FRTSMovePrediction& Right)
	{
		if (Left.NumKeyframes != Right.NumKeyframes || Left.Sequence != Right.Sequence || Left.Epoch != Right.Epoch
			|| Left.bIsTeleport != Right.bIsTeleport)
		{
			return false;
		}
		for (int32 Index = 0; Index < Left.NumKeyframes; ++Index)
		{
			const FRTSMoveKeyframe& A = Left.Keyframes[Index];
			const FRTSMoveKeyframe& B = Right.Keyframes[Index];
			// Bit for bit: the host's record of what the client holds must be what the client holds.
			if (A.TimeSeconds != B.TimeSeconds || A.Position != B.Position || A.YawDegrees != B.YawDegrees)
			{
				return false;
			}
		}
		return true;
	}

	/** @return The stamp of the batch a prediction travels in: the time of its first keyframe. */
	uint32 GetStampOf(const FRTSMovePrediction& Prediction)
	{
		return FRTSKeyframeWire::PackTime(Prediction.Keyframes[0].TimeSeconds);
	}

	/** Writes, compares with the model's bytes, reads back and compares with the core's own round trip. */
	void TestEntry(FAutomationTestBase& Test, const TCHAR* Name, const uint64 IdValue,
	               const FRTSMovePrediction& Prediction, const FRTSWirePositionGrid& Grid, const TCHAR* ExpectedHex)
	{
		const uint32 StampMs = GetStampOf(Prediction);
		uint8 Bytes[FRTSNetMoveEntry::MaxEntryBytes] = {};
		const int32 NumBytes = FRTSNetMoveEntry::Write(MakeId(IdValue), Prediction, Grid, StampMs, Bytes);
		const FString Label(Name);
		if (ExpectedHex != nullptr)
		{
			Test.TestEqual(*(Label + TEXT(": bytes")), ToHex(Bytes, NumBytes), FString(ExpectedHex));
		}
		// GetNumBytes is the longest form; an entry of one keyframe has no other.
		const int32 MostBytes = FRTSNetMoveEntry::GetNumBytes(MakeId(IdValue), Prediction.NumKeyframes, Grid);
		Test.TestTrue(*(Label + TEXT(": length")),
		              NumBytes > 0 && (Prediction.NumKeyframes == 1 ? NumBytes == MostBytes : NumBytes <= MostBytes));
		FRTSNetUnitId ReadId;
		FRTSMovePrediction ReadPrediction;
		int32 NumBytesRead = 0;
		const bool bWasRead = FRTSNetMoveEntry::TryRead(Bytes, NumBytes, Grid, StampMs, ReadId, ReadPrediction,
		                                                NumBytesRead);
		Test.TestTrue(*(Label + TEXT(": reads")), bWasRead && NumBytesRead == NumBytes && ReadId.Value == IdValue);
		const FRTSMovePrediction CoreRoundTrip = FRTSKeyframeWire::RoundTripPrediction(Prediction, Grid);
		Test.TestTrue(*(Label + TEXT(": same values as the core's quantization")),
		              GetAreSame(ReadPrediction, CoreRoundTrip));
		// Written again, the read values give the same bytes: nothing is lost a second time.
		uint8 BytesAgain[FRTSNetMoveEntry::MaxEntryBytes] = {};
		const int32 NumBytesAgain = FRTSNetMoveEntry::Write(ReadId, ReadPrediction, Grid, StampMs, BytesAgain);
		Test.TestEqual(*(Label + TEXT(": stable")), ToHex(BytesAgain, NumBytesAgain), ToHex(Bytes, NumBytes));
		for (int32 Shorter = 0; Shorter < NumBytes; ++Shorter)
		{
			// A buffer of exactly the shorter length, so reading past it is also a memory error a checker sees.
			TArray<uint8> Cut(Bytes, Shorter);
			if (FRTSNetMoveEntry::TryRead(Cut.GetData(), Cut.Num(), Grid, StampMs, ReadId, ReadPrediction,
			                              NumBytesRead))
			{
				Test.AddError(FString::Printf(TEXT("%s: read from %d of %d bytes"), Name, Shorter, NumBytes));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetUnitIdWireTest, "RTS.Net.State.UnitId.Wire",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetUnitIdWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveEntryTestsPrivate;
	TestIdBytes(*this, 1, TEXT("01"));
	TestIdBytes(*this, 127, TEXT("7F"));
	TestIdBytes(*this, 128, TEXT("8001"));
	TestIdBytes(*this, 300, TEXT("AC02"));
	TestIdBytes(*this, 16383, TEXT("FF7F"));
	TestIdBytes(*this, 16384, TEXT("808001"));
	TestIdBytes(*this, 4294967296ull, TEXT("8080808010"));
	TestIdBytes(*this, 18446744073709551615ull, TEXT("FFFFFFFFFFFFFFFFFF01"));

	FRTSNetUnitId ReadId;
	int32 NumBytesRead = 0;
	// More than 64 bits, and a run that never ends.
	const uint8 TooLarge[FRTSNetUnitIdWire::MaxBytes] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x02};
	TestFalse(TEXT("an id of more than 64 bits is refused"),
	          FRTSNetUnitIdWire::TryRead(TooLarge, FRTSNetUnitIdWire::MaxBytes, ReadId, NumBytesRead));
	const uint8 Endless[12] = {0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
	TestFalse(TEXT("an id that runs on is refused"), FRTSNetUnitIdWire::TryRead(Endless, 12, ReadId, NumBytesRead));
	TestFalse(TEXT("no bytes are refused"), FRTSNetUnitIdWire::TryRead(nullptr, 0, ReadId, NumBytesRead));
	TestFalse(TEXT("zero names no unit"), MakeId(0).GetIsValid());
	TestFalse(TEXT("one, the engine's default id, names no unit"), MakeId(1).GetIsValid());
	TestTrue(TEXT("two names a unit"), MakeId(2).GetIsValid());
	TestTrue(TEXT("ids compare by value"), MakeId(7) == MakeId(7) && MakeId(7) != MakeId(8));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveEntryWireTest, "RTS.Net.State.MoveEntry.Wire",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveEntryWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetMoveEntryTestsPrivate;
	const FRTSNetWireSetup Setup;
	FRTSWirePositionGrid Grid;
	TestTrue(TEXT("the default wire values give a grid"), Setup.MakeGrid(Grid));
	TestTrue(TEXT("the default grid packs a position in 20 + 20 + 16 bits"),
	         Grid.GetBitsX() == 20 && Grid.GetBitsY() == 20 && Grid.GetBitsZ() == 16);

	FRTSMovePrediction OneKeyframe;
	OneKeyframe.Sequence = 0x1234;
	OneKeyframe.Epoch = 5;
	OneKeyframe.bIsTeleport = true;
	OneKeyframe.AddKeyframe(MakeKeyframe(12.345, FVector(100.0, -200.0, 40.0), 90.f));
	TestEntry(*this, TEXT("one keyframe"), 300, OneKeyframe, Grid, TEXT("AC02341205910140CEFF5300010002"));

	// The corners of the box, the largest sequence and epoch, a yaw just below a full turn.
	FRTSMovePrediction TwoKeyframes;
	TwoKeyframes.Sequence = 0xFFFE;
	TwoKeyframes.Epoch = 255;
	TwoKeyframes.AddKeyframe(MakeKeyframe(3600.0, FVector(-1048576.0, 1048574.0, 229372.0), 359.f));
	TwoKeyframes.AddKeyframe(MakeKeyframe(3604.0, FVector(0.0, 2.0, -32768.0), 180.f));
	// Too far apart for the near form and turned too far for the yaw change: the longest form.
	TestEntry(*this, TEXT("two keyframes"), 70000, TwoKeyframes, Grid,
	          TEXT("F0A204FEFFFF020080FFFFFFFF57FA077D00001800800000020002"));

	// The forms of a later keyframe, each against move_entry_model.py.
	const auto MakeLater = [](const TArray<FRTSMoveKeyframe>& Keyframes)
	{
		FRTSMovePrediction Prediction;
		Prediction.Sequence = 7;
		Prediction.Epoch = 1;
		for (const FRTSMoveKeyframe& Keyframe : Keyframes)
		{
			Prediction.AddKeyframe(Keyframe);
		}
		return Prediction;
	};
	// A march straight on: near, the same yaw. 21 bytes where the plain form took 25.
	TestEntry(*this, TEXT("march"), 300,
	          MakeLater({MakeKeyframe(100.0, FVector(5000.0, -3000.0, 120.0), 45.f),
	                     MakeKeyframe(103.7, FVector(6480.0, -1520.0, 124.0), 45.f)}),
	          Grid, TEXT("AC02070001224E4012FDF3000100A1F3E4825C0400"));
	// A gentle curve: near, the yaw as a change. 22 bytes.
	TestEntry(*this, TEXT("curve"), 300,
	          MakeLater({MakeKeyframe(100.0, FVector(5000.0, -3000.0, 120.0), 45.f),
	                     MakeKeyframe(102.0, FVector(5600.0, -2500.0, 116.0), 47.5f)}),
	          Grid, TEXT("AC02070001224E4012FDF300010081BE2C411FFCDF71"));
	// A turn through north (350 to 10 degrees is 20 degrees, not 340) and on to 100: the yaw in full both times.
	TestEntry(*this, TEXT("turn"), 5,
	          MakeLater({MakeKeyframe(100.0, FVector(5000.0, -3000.0, 120.0), 350.f),
	                     MakeKeyframe(100.5, FVector(5010.0, -3004.0, 120.0), 10.f),
	                     MakeKeyframe(101.5, FVector(5010.0, -3004.0, 120.0), 100.f)}),
	          Grid, TEXT("05070001244E4012FDF30021C7A78F05C0FF0320C701FA0400000000398E00"));
	// The largest near steps: +4095 and -4096 along the ground, +511 up. The way back is one step too far in Y.
	TestEntry(*this, TEXT("edge of near"), 300,
	          MakeLater({MakeKeyframe(7.0, FVector(0.0, 0.0, 0.0), 0.f),
	                     MakeKeyframe(8.0, FVector(8190.0, -8192.0, 2044.0), 0.f),
	                     MakeKeyframe(9.0, FVector(0.0, 0.0, -4.0), 0.f)}),
	          Grid, TEXT("AC02070001040040000004000100409FFF0F00FE07FA0000400000FCFF00"));
	// One step past near on each axis in turn: all three in the grid's bits.
	TestEntry(*this, TEXT("past near"), 300,
	          MakeLater({MakeKeyframe(7.0, FVector(0.0, 0.0, 0.0), 0.f),
	                     MakeKeyframe(8.0, FVector(8192.0, 0.0, 0.0), 0.f),
	                     MakeKeyframe(9.0, FVector(8192.0, -8194.0, 0.0), 0.f),
	                     MakeKeyframe(10.0, FVector(8192.0, -8194.0, 2048.0), 0.f)}),
	          Grid, TEXT("AC02070001060040000004000100401F00100800800020A00F0008FC7F3F0010D0070004FEBF1F8008"));

	// Values between the steps, and outside the box: whatever the core makes of them is what is read.
	FRTSMovePrediction OffGrid;
	OffGrid.Sequence = 77;
	OffGrid.Epoch = 3;
	OffGrid.AddKeyframe(MakeKeyframe(1.23456, FVector(1234.56, -7890.12, 345.67), 12.3456f));
	OffGrid.AddKeyframe(MakeKeyframe(2.34567, FVector(5.0e6, -5.0e6, 1.0e6), -170.5f));
	OffGrid.AddKeyframe(MakeKeyframe(3.0, FVector(-0.99, 0.99, -40000.0), 720.25f));
	OffGrid.AddKeyframe(MakeKeyframe(4.0005, FVector(3.0, 3.0, 2.0), 359.999f));
	TestEntry(*this, TEXT("four keyframes off the grid"), 1, OffGrid, Grid, nullptr);
	TestEqual(TEXT("an entry of one keyframe and a two-byte id"), FRTSNetMoveEntry::GetNumBytes(MakeId(300), 1, Grid), 15);
	TestEqual(TEXT("an entry of two keyframes and a two-byte id, at most"), FRTSNetMoveEntry::GetNumBytes(MakeId(300), 2, Grid), 26);
	TestEqual(TEXT("an entry of four keyframes and a one-byte id, at most"), FRTSNetMoveEntry::GetNumBytes(MakeId(1), 4, Grid), 46);

	const uint32 OneStamp = GetStampOf(OneKeyframe);
	const uint32 TwoStamp = GetStampOf(TwoKeyframes);
	uint8 Bytes[FRTSNetMoveEntry::MaxEntryBytes] = {};
	TestEqual(TEXT("an empty prediction writes nothing"),
	          FRTSNetMoveEntry::Write(MakeId(2), FRTSMovePrediction(), Grid, OneStamp, Bytes), 0);
	const FRTSWirePositionGrid NoGrid;
	TestEqual(TEXT("nothing is written without a grid"),
	          FRTSNetMoveEntry::Write(MakeId(2), OneKeyframe, NoGrid, OneStamp, Bytes), 0);
	FRTSNetUnitId ReadId;
	FRTSMovePrediction ReadPrediction;
	int32 NumBytesRead = 0;
	const int32 NumBytes = FRTSNetMoveEntry::Write(MakeId(2), OneKeyframe, Grid, OneStamp, Bytes);
	TestFalse(TEXT("nothing is read without a grid"),
	          FRTSNetMoveEntry::TryRead(Bytes, NumBytes, NoGrid, OneStamp, ReadId, ReadPrediction, NumBytesRead));

	// The first keyframe is the batch stamp: read in a batch of another stamp, the whole prediction moves along.
	TestTrue(TEXT("the first keyframe is read at the stamp of its batch"),
	         FRTSNetMoveEntry::TryRead(Bytes, NumBytes, Grid, 20000, ReadId, ReadPrediction, NumBytesRead)
	         && ReadPrediction.Keyframes[0].TimeSeconds == 20.0);
	// Times an entry cannot say exactly are not written at all.
	TestEqual(TEXT("a prediction that does not start at the stamp is not written"),
	          FRTSNetMoveEntry::Write(MakeId(2), OneKeyframe, Grid, OneStamp + 1, Bytes), 0);
	FRTSMovePrediction Gap;
	Gap.AddKeyframe(MakeKeyframe(100.0, FVector(0.0, 0.0, 0.0), 0.f));
	Gap.AddKeyframe(MakeKeyframe(104.095, FVector(100.0, 0.0, 0.0), 0.f));
	TestEntry(*this, TEXT("the longest gap between two keyframes"), 2, Gap, Grid, nullptr);
	Gap.Keyframes[1].TimeSeconds = 104.096;
	TestEqual(TEXT("a gap of more than 4.095 s is not written"),
	          FRTSNetMoveEntry::Write(MakeId(2), Gap, Grid, GetStampOf(Gap), Bytes), 0);
	Gap.Keyframes[1].TimeSeconds = 99.999;
	TestEqual(TEXT("a keyframe before the one before it is not written"),
	          FRTSNetMoveEntry::Write(MakeId(2), Gap, Grid, GetStampOf(Gap), Bytes), 0);
	// A stamp at the end of its range: the times stop there instead of starting again at zero.
	FRTSMovePrediction Late;
	Late.AddKeyframe(MakeKeyframe(FRTSKeyframeWire::MaxTimeSeconds - 1.0, FVector(0.0, 0.0, 0.0), 0.f));
	Late.AddKeyframe(MakeKeyframe(FRTSKeyframeWire::MaxTimeSeconds, FVector(100.0, 0.0, 0.0), 0.f));
	TestEntry(*this, TEXT("the last second of the stamps"), 2, Late, Grid, nullptr);

	// Two entries back to back: the first read says where the second starts.
	uint8 Both[FRTSNetMoveEntry::MaxEntryBytes * 2] = {};
	const int32 NumFirst = FRTSNetMoveEntry::Write(MakeId(300), OneKeyframe, Grid, OneStamp, Both);
	const int32 NumSecond = FRTSNetMoveEntry::Write(MakeId(70000), TwoKeyframes, Grid, TwoStamp, Both + NumFirst);
	TestTrue(TEXT("the first of two entries reads"),
	         FRTSNetMoveEntry::TryRead(Both, NumFirst + NumSecond, Grid, OneStamp, ReadId, ReadPrediction, NumBytesRead)
	         && NumBytesRead == NumFirst && ReadId.Value == 300);
	TestTrue(TEXT("the second of two entries reads"),
	         FRTSNetMoveEntry::TryRead(Both + NumFirst, NumSecond, Grid, TwoStamp, ReadId, ReadPrediction, NumBytesRead)
	         && NumBytesRead == NumSecond && ReadId.Value == 70000 && ReadPrediction.NumKeyframes == 2);

	// A wire setup of another box gives other bits; values that give no grid are refused.
	FRTSNetWireSetup SmallSetup;
	SmallSetup.BoxMin = FVector(0.0, 0.0, 0.0);
	SmallSetup.BoxMax = FVector(1000.0, 1000.0, 100.0);
	FRTSWirePositionGrid SmallGrid;
	TestTrue(TEXT("a small box gives a grid"), SmallSetup.MakeGrid(SmallGrid));
	TestTrue(TEXT("a small box needs fewer bits"),
	         SmallGrid.GetBitsX() == 9 && SmallGrid.GetBitsY() == 9 && SmallGrid.GetBitsZ() == 5);
	FRTSNetWireSetup BadSetup;
	BadSetup.StepXYCm = 0.f;
	FRTSWirePositionGrid BadGrid;
	TestFalse(TEXT("a step of zero gives no grid"), BadSetup.MakeGrid(BadGrid));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveEntryMalformedTest, "RTS.Net.State.MoveEntry.Malformed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveEntryMalformedTest::RunTest(const FString& Parameters)
{
	FRTSWirePositionGrid Grid;
	const FRTSNetWireSetup Setup;
	TestTrue(TEXT("valid grid"), Setup.MakeGrid(Grid));
	// Known march from Wire. After the two-byte id, 99 first bits, 12 time, 1 near and 36
	// position bits put the second yaw form at bits 4 and 5 of byte 20. Pad for a full yaw so
	// truncation cannot explain a refusal.
	uint8 March[] =
	{
		0xAC, 0x02, 0x07, 0x00, 0x01, 0x22, 0x4E, 0x40, 0x12, 0xFD, 0xF3,
		0x00, 0x01, 0x00, 0xA1, 0xF3, 0xE4, 0x82, 0x5C, 0x04, 0x00, 0x00, 0x00
	};
	FRTSNetUnitId UnitId;
	FRTSMovePrediction Prediction;
	int32 Read = 0;
	constexpr uint32 Stamp = 100000;
	constexpr int32 Length = UE_ARRAY_COUNT(March);
	TestTrue(TEXT("control entry reads"), FRTSNetMoveEntry::TryRead(March, Length, Grid, Stamp, UnitId, Prediction, Read));
	constexpr int32 FormByte = 20;
	constexpr uint8 FullYawForm = 0x20;
	constexpr uint8 ReservedYawForm = 0x30;
	March[FormByte] = FullYawForm;
	TestTrue(TEXT("full yaw fits"), FRTSNetMoveEntry::TryRead(March, Length, Grid, Stamp, UnitId, Prediction, Read));
	March[FormByte] = ReservedYawForm;
	TestFalse(TEXT("yaw form 3 refused"), FRTSNetMoveEntry::TryRead(March, Length, Grid, Stamp, UnitId, Prediction, Read));

	constexpr int32 Trials = 10000;
	FRandomStream Random(0x51CE05);
	for (int32 Trial = 0; Trial < Trials; ++Trial)
	{
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(Random.RandRange(0, FRTSNetMoveEntry::MaxEntryBytes));
		for (uint8& Byte : Bytes)
		{
			Byte = static_cast<uint8>(Random.GetUnsignedInt() >> 24);
		}
		Read = 0;
		if (FRTSNetMoveEntry::TryRead(Bytes.GetData(), Bytes.Num(), Grid, Stamp, UnitId, Prediction, Read)
			&& (Read <= 0 || Read > Bytes.Num()))
		{
			AddError(FString::Printf(TEXT("invalid consumed length on buffer %d"), Trial));
			return false;
		}
	}
	return true;
}

#endif
