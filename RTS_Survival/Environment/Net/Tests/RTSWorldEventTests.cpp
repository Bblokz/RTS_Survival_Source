// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/FrozenLake/FrozenLakeIceSubsystem.h"
#include "RTS_Survival/Environment/Net/RTSWorldCodecs.h"
#include "RTS_Survival/Environment/Net/RTSWorldTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleField.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWorldWireTest, "RTS.Net.World.BreakBodies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWorldWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSWorldEvent;
	const TPair<EFacet, int32> Sizes[] =
	{
		{EFacet::Holes, 7}, {EFacet::MoreHoles, 7}, {EFacet::Breaches, 18}, {EFacet::Slots, 11},
		{EFacet::Instances, 4}, {EFacet::Stage, 1}, {EFacet::IceHoles, 5}, {EFacet::Segments, 3},
		{EFacet::ChunkMask, MaxChunkDelta + 1}
	};
	for (const auto& Pair : Sizes)
	{
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::Break;
		Event.Address = FRTSNetAddress{1, ERTSNetAddressKind::Map};
		Event.Body[0] = uint8(Pair.Key);
		Event.Body[1] = 1;
		Event.Body[BreakHeader] = Pair.Key == EFacet::ChunkMask ? MaxChunkDelta : 0;
		Event.Size = BreakHeader + Pair.Value;
		TestTrue(TEXT("Core accepts exact delta"), FRTSNetEventWire::Valid(Event));
		--Event.Size;
		TestFalse(TEXT("Core rejects truncated delta"), FRTSNetEventWire::Valid(Event));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWorldMaskTest, "RTS.Net.World.Pieces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWorldMaskTest::RunTest(const FString& Parameters)
{
	using namespace RTSWorldEvent;
	const TArray<int32> Changed = {0, 7, 8, 63, 99};
	const auto Whole = Mask(100, [&Changed](const int32 Index)
	{
		return Changed.Contains(Index);
	});
	TestEqual(TEXT("Chunk mask"), Whole.Num(), 13);
	const auto Updated = Mask(100, [&Whole](const int32 Index)
	{
		return RTSWorldEvent::Test(Whole, Index);
	});
	TestTrue(TEXT("Read then rewrite"), Whole == Updated);
	TestFalse(TEXT("Negative slot"), RTSWorldEvent::Test(Whole, INDEX_NONE));
	TArray<uint8> FromDeltas;
	FromDeltas.Init(0, Whole.Num());
	for (const int32 Index : Changed)
	{
		FromDeltas[Index / 8] |= 1 << (Index % 8);
	}
	TestTrue(TEXT("Slots, chunks and segments converge"), Whole == FromDeltas);
	TArray<uint8> InstanceBytes;
	RTSWorldPieces::AppendIndex(InstanceBytes, 0);
	RTSWorldPieces::AppendIndex(InstanceBytes, 127);
	RTSWorldPieces::AppendIndex(InstanceBytes, 128);
	RTSWorldPieces::AppendIndex(InstanceBytes, 16384);
	const TArray<uint8> Expected = {0, 127, 128, 1, 128, 128, 1};
	TestTrue(TEXT("Sorted instance distances"), InstanceBytes == Expected);
	for (int32 Angle = -180; Angle < 180; ++Angle)
	{
		const auto Axis = Direction(FRotator::CompressAxisToByte(Angle));
		TestTrue(TEXT("Fall direction"), FMath::Abs(FMath::FindDeltaAngleDegrees(double(Angle), Axis.Rotation().Yaw)) < 1.);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWorldWallTest, "RTS.Net.World.Walls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWorldWallTest::RunTest(const FString& Parameters)
{
	using namespace RTSWorldHoles;
	for (const int32 Bits : {10, 12})
	{
		for (int32 Code = 0; Code < (1 << Bits); ++Code)
		{
			const double Centre = Unpack(Code, -600., 2100., Bits);
			TestEqual(TEXT("Whole and delta centres round trip"), Pack(Centre, -600., 2100., Bits), uint64(Code));
		}
	}
	FWallHoleFieldBreach First;
	First.GroundZ = -400;
	First.UMax = 1700;
	TArray<uint8> Whole;
	RTSWorldBreaches::Append(Whole, First, 255);
	First.TopCollapse = 0.6f;
	TArray<uint8> Delta;
	Delta.Add(0);
	RTSWorldBreaches::Append(Delta, First, 255);
	const auto Decoded = RTSWorldBreaches::Read(MakeArrayView(Delta).RightChop(1));
	TestEqual(TEXT("Signed ground"), Decoded.GroundZ, First.GroundZ);
	TestTrue(TEXT("Top fall"), FMath::IsNearlyEqual(Decoded.TopCollapse, First.TopCollapse, 0.0001f));
	Whole.Reset();
	RTSWorldBreaches::Append(Whole, Decoded, Delta.Last());
	Delta.RemoveAt(0);
	TestTrue(TEXT("Repacked breach equals delta payload"), Whole == Delta);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWorldViewerTest, "RTS.Net.World.ViewerAndTimer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWorldViewerTest::RunTest(const FString& Parameters)
{
	using namespace RTSLocalViewer;
	TestEqual(TEXT("Standalone"), Resolve(false, false, 2), 1);
	TestEqual(TEXT("Host"), Resolve(true, false, INDEX_NONE), 1);
	TestEqual(TEXT("Guest before registration"), Resolve(true, true, INDEX_NONE), 2);
	TestEqual(TEXT("Guest after registration"), Resolve(true, true, 3), 3);
	TestTrue(TEXT("Guest only"), ShouldSendNotice(2, 1, true));
	TestFalse(TEXT("Local playback only"), ShouldSendNotice(1, 1, true));
	TestFalse(TEXT("AI"), ShouldSendNotice(3, 1, false));
	TestFalse(TEXT("Neutral"), ShouldSendNotice(0, 1, true));
	using FClock = FRTSWorldTimers;
	uint8 Bytes[FClock::Size] = {};
	TestEqual(TEXT("Width"), FClock::Pack(Bytes, FClock::Flag, 0x21, 0.5f, -0.125f), FClock::Size);
	TestEqual(TEXT("Owner and capturer"), Bytes[1], uint8(0x21));
	TestEqual(TEXT("Fraction"), Bytes[2], uint8(128));
	TestEqual(TEXT("Signed rate"), int16(RTSWorldEvent::Read16(Bytes, 3)), int16(-125));
	TestEqual(TEXT("Defended"), FClock::Predict(0.5f, 0, 60), 0.5f);
	TestEqual(TEXT("Lower bound"), FClock::Predict(0.5f, -0.125f, 5), 0.f);
	TestEqual(TEXT("Upper bound"), FClock::Predict(0.5f, 0.125f, 5), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWorldIndexTest, "RTS.Net.World.InstancesAndIce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWorldIndexTest::RunTest(const FString& Parameters)
{
	using namespace RTSWorldPieces;
	const TArray<int32> Destroyed = {0, 1, 128, 256, 65536, MAX_int32};
	TArray<uint8> State;
	int32 Previous = 0;
	for (const int32 Index : Destroyed)
	{
		AppendIndex(State, Index - Previous);
		Previous = Index;
	}
	int32 Offset = 0;
	int32 Decoded = 0;
	for (const int32 Index : Destroyed)
	{
		TestTrue(TEXT("Complete index"), ReadIndex(State, Offset, Decoded, false));
		TArray<uint8> Delta;
		RTSWorldEvent::Write16(Delta, Index);
		RTSWorldEvent::Write16(Delta, Index >> 16);
		int32 Cursor = 0;
		int32 Absolute = 0;
		TestTrue(TEXT("Complete delta"), ReadIndex(Delta, Cursor, Absolute, true));
		TestEqual(TEXT("Absolute matches host"), Absolute, Index);
		TestEqual(TEXT("Distance matches absolute"), Decoded, Absolute);
	}
	State.Add(128);
	TestFalse(TEXT("Truncated distance"), ReadIndex(State, Offset, Decoded, false));
	FFrozenLakeIceDisc Disc;
	Disc.Centre = FVector2D(-12500, 725);
	Disc.Radius = 325;
	TArray<uint8> Ice;
	AppendDisc(Ice, Disc);
	TestEqual(TEXT("Ice bytes"), Ice.Num(), 5);
	const auto Result = ReadDisc(Ice);
	TestTrue(TEXT("Signed centre"), Result.Centre == Disc.Centre);
	TestEqual(TEXT("Ice radius"), Result.Radius, Disc.Radius);
	return true;
}

#endif
