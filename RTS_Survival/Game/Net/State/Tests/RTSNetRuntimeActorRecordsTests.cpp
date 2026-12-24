// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetComponentLooks.h"
#include "RTS_Survival/Game/Net/State/RTSNetLinePieces.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorLedger.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSNetRuntimeActorRecordsTestsPrivate
{
	// From Tools/Multiplayer/runtime_actor_records_model.py, which builds them from the format description alone.
	const uint8 KnownTrain[] = {0x02, 0x01, 0x0E, 0x02, 0x1C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x01, 0x00, 0x00, 0x24, 0xAC, 0x02, 0x00, 0x00, 0xA0, 0x86, 0x01, 0x00, 0xEC, 0xFF, 0xFF, 0xFF, 0x02, 0x00, 0x00, 0x00, 0x00, 0x40, 0x07, 0x80, 0x01, 0x00, 0xD0, 0x7E, 0x01, 0x00, 0xEC, 0xFF, 0xFF, 0xFF, 0x02, 0x00, 0x00, 0x00, 0x00, 0x40};
	const uint8 KnownPosition[] = {0x02, 0x01, 0x0F, 0x02, 0x1C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x01, 0x00, 0x00, 0x07, 0xC8, 0x01, 0xAC, 0x02, 0x02, 0xF4, 0x03};
	const uint8 KnownGlider[] = {0x02, 0x01, 0x0D, 0x02, 0x5C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x05, 0x00, 0x00, 0x1E, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x38, 0x50, 0xFF, 0xFF, 0xCC, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0xEA, 0x00, 0x00, 0xD0, 0x8A, 0xFF, 0xFF, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00};
	const uint8 KnownClassBody[] = {0x01, 0x03, 0x15, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x50, 0x69, 0x74, 0x2E, 0x50, 0x69, 0x74, 0x5F, 0x43};
	const uint8 KnownSpawnedMineBody[] = {0x02, 0xC8, 0x01, 0x05, 0x03, 0x04, 0xC0, 0xD4, 0x01, 0x00, 0x38, 0x50, 0xFF, 0xFF, 0x36, 0x01, 0x00, 0x00, 0x00, 0x40, 0x02};
	const uint8 KnownSpawnedExpansionBody[] = {0x02, 0x07, 0x01, 0x01, 0x0C, 0x3C, 0xF6, 0xFF, 0xFF, 0xD0, 0x7E, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x01, 0x03, 0x80, 0x00};
	const uint8 KnownFullStateBody[] = {0x03, 0xAC, 0x02, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0x00, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0x00, 0x01, 0x00, 0xFF, 0xDC, 0x05, 0xE8, 0x03, 0xFA, 0x00, 0x04, 0x84, 0xFF, 0x03, 0x03, 0xAA, 0xBB, 0xCC};
	const uint8 KnownRemovedBody[] = {0x04, 0x80, 0x80, 0x01};
	const uint8 KnownMapActorOwnerBody[] = {0x05, 0x10, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x4D, 0x61, 0x70, 0x73, 0x2F, 0x53, 0x75, 0x62, 0x5F, 0x41, 0x10, 0x42, 0x50, 0x5F, 0x53, 0x75, 0x70, 0x70, 0x6C, 0x79, 0x50, 0x6F, 0x69, 0x6E, 0x74, 0x5F, 0x32, 0x02};
	const uint8 KnownPersistentOwnerBody[] = {0x05, 0x00, 0x10, 0x42, 0x50, 0x5F, 0x53, 0x75, 0x70, 0x70, 0x6C, 0x79, 0x50, 0x6F, 0x69, 0x6E, 0x74, 0x5F, 0x32, 0x00};
	const uint8 KnownPieceChanges[] = {0x06, 0xAC, 0x02, 0x00, 0x02, 0x01, 0x01};
	const uint8 KnownIndexedLook[] = {0x01, 0x61, 0x01, 0x06, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00};
	const uint8 KnownLooks[] = {0x03, 0x1B, 0x05, 0x06, 0x07, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0xE8, 0x03, 0xE8, 0x03, 0xE8, 0x03, 0x04, 0xC8, 0x01, 0x18, 0x09, 0x01, 0x80, 0xFF, 0x7F, 0x0C, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xC4, 0x09};
	const uint8 KnownLinePieces[] = {0x02, 0x81, 0x02, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0xE8, 0x03, 0x19, 0x00, 0x07, 0x01, 0xFA, 0x00, 0x4F, 0xFE, 0x12, 0x00, 0x00, 0xE0, 0xF4, 0x7F, 0x7E, 0x04, 0x58, 0x02};
	const uint8 KnownWorldMessage[] = {0x07, 0x03, 0x18, 0x01, 0x03, 0x15, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x50, 0x69, 0x74, 0x2E, 0x50, 0x69, 0x74, 0x5F, 0x43, 0x03, 0x15, 0x02, 0xC8, 0x01, 0x05, 0x03, 0x04, 0xC0, 0xD4, 0x01, 0x00, 0x38, 0x50, 0xFF, 0xFF, 0x36, 0x01, 0x00, 0x00, 0x00, 0x40, 0x02, 0x03, 0x04, 0x04, 0x80, 0x80, 0x01};

	bool GetIsSameBytes(const TArray<uint8>& Bytes, const uint8* Known, const int32 NumKnown)
	{
		return Bytes.Num() == NumKnown && FMemory::Memcmp(Bytes.GetData(), Known, NumKnown) == 0;
	}

	FRTSNetRuntimeActorState MakeMineState()
	{
		FRTSNetRuntimeActorState State;
		State.LocationCm = FIntVector(120000, -45000, 310);
		State.Yaw = 0x4000;
		State.OwningPlayer = 2;
		return State;
	}

	FRTSNetRuntimeActorState MakeFullState()
	{
		FRTSNetRuntimeActorState State;
		State.LocationCm = FIntVector(-1, MAX_int32, MIN_int32);
		State.Yaw = 0xFFFF;
		State.Pitch = 0x0100;
		State.Roll = 0xFF00;
		State.ScaleMilli = FIntVector(1500, 1000, 250);
		State.OwningPlayer = 4;
		State.Status = 0x84;
		State.Progress = 255;
		State.LevelPlusOne = 3;
		State.Extra = {0xAA, 0xBB, 0xCC};
		State.bIsHidden = true;
		State.bIsMoving = true;
		return State;
	}

	/** Reads the bodies a feed hands out, in order. */
	struct FCollected
	{
		TArray<FRTSNetRuntimeActorRecordData> Records;
		bool bAllReadable = true;

		void Collect(FRTSNetRuntimeActorFeed& Feed, const FRTSNetRuntimeActorLedger& Ledger, const int32 MaxChanges = MAX_int32)
		{
			Records.Reset();
			Feed.Collect(Ledger, [this](const TArray<uint8>& Body)
			{
				FRTSNetRuntimeActorRecordData Data;
				bAllReadable = FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data) && bAllReadable;
				Records.Add(Data);
			}, MaxChanges);
		}

		int32 Count(const ERTSNetRuntimeActorRecord Record) const
		{
			int32 Num = 0;
			for (const FRTSNetRuntimeActorRecordData& Data : Records)
			{
				Num += Data.Record == Record ? 1 : 0;
			}
			return Num;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeActorWireTest, "RTS.Net.State.RuntimeActors.Wire",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeActorWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	TArray<uint8> Body;
	FRTSNetRuntimeActorRecordData Data;

	TestTrue(TEXT("a class body is written"), FRTSNetRuntimeActorWire::MakeClassBody(3, TEXT("/Game/Units/Pit.Pit_C"), Body));
	TestTrue(TEXT("the class body is the known bytes"), GetIsSameBytes(Body, KnownClassBody, UE_ARRAY_COUNT(KnownClassBody)));
	TestTrue(TEXT("the class body reads back"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestEqual(TEXT("class number"), Data.ClassNumber, 3u);
	TestEqual(TEXT("class path"), Data.Text, FString(TEXT("/Game/Units/Pit.Pit_C")));

	FRTSNetRuntimeActorWire::MakeSpawnedBody(200, ERTSNetRuntimeActorKind::FieldConstruction, 3, MakeMineState(), Body);
	TestTrue(TEXT("the mine spawn is the known bytes"),
	         GetIsSameBytes(Body, KnownSpawnedMineBody, UE_ARRAY_COUNT(KnownSpawnedMineBody)));
	TestTrue(TEXT("the mine spawn reads back"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestEqual(TEXT("mine id"), Data.ActorId, 200u);
	TestTrue(TEXT("mine kind"), Data.Kind == ERTSNetRuntimeActorKind::FieldConstruction);
	TestTrue(TEXT("mine state"), Data.State == MakeMineState());

	FRTSNetRuntimeActorState ExpansionState;
	ExpansionState.LocationCm = FIntVector(-2500, 98000, 0);
	ExpansionState.Yaw = 0xC000;
	ExpansionState.OwningPlayer = 1;
	ExpansionState.Status = 3;
	ExpansionState.Progress = 128;
	FRTSNetRuntimeActorWire::MakeSpawnedBody(7, ERTSNetRuntimeActorKind::BuildingExpansion, 1, ExpansionState, Body);
	TestTrue(TEXT("the expansion spawn is the known bytes"),
	         GetIsSameBytes(Body, KnownSpawnedExpansionBody, UE_ARRAY_COUNT(KnownSpawnedExpansionBody)));

	FRTSNetRuntimeActorWire::MakeStateBody(300, MakeFullState(), Body);
	TestTrue(TEXT("the full state is the known bytes"),
	         GetIsSameBytes(Body, KnownFullStateBody, UE_ARRAY_COUNT(KnownFullStateBody)));
	TestTrue(TEXT("the full state reads back"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestTrue(TEXT("every field of the state survives"), Data.State == MakeFullState());
	TestEqual(TEXT("state id"), Data.ActorId, 300u);

	FRTSNetRuntimeActorWire::MakeRemovedBody(16384, Body);
	TestTrue(TEXT("the removal is the known bytes"), GetIsSameBytes(Body, KnownRemovedBody, UE_ARRAY_COUNT(KnownRemovedBody)));
	TestTrue(TEXT("the removal reads back"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestEqual(TEXT("removed id"), Data.ActorId, 16384u);

	TestTrue(TEXT("an owner body is written"),
	         FRTSNetRuntimeActorWire::MakeMapActorOwnerBody(TEXT("/Game/Maps/Sub_A"), TEXT("BP_SupplyPoint_2"), 2, Body));
	TestTrue(TEXT("the owner body is the known bytes"),
	         GetIsSameBytes(Body, KnownMapActorOwnerBody, UE_ARRAY_COUNT(KnownMapActorOwnerBody)));
	TestTrue(TEXT("the owner body reads back"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestEqual(TEXT("owner level"), Data.LevelPackage, FString(TEXT("/Game/Maps/Sub_A")));
	TestEqual(TEXT("owner actor"), Data.Text, FString(TEXT("BP_SupplyPoint_2")));
	TestEqual(TEXT("owner"), static_cast<int32>(Data.OwningPlayer), 2);
	TestTrue(TEXT("an owner body of the persistent level is written"),
	         FRTSNetRuntimeActorWire::MakeMapActorOwnerBody(FString(), TEXT("BP_SupplyPoint_2"), 0, Body));
	TestTrue(TEXT("the persistent owner body is the known bytes"),
	         GetIsSameBytes(Body, KnownPersistentOwnerBody, UE_ARRAY_COUNT(KnownPersistentOwnerBody)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeActorWireRefusalsTest, "RTS.Net.State.RuntimeActors.WireRefusals",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeActorWireRefusalsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	FRTSNetRuntimeActorRecordData Data;
	TArray<uint8> Body;
	FRTSNetRuntimeActorWire::MakeStateBody(300, MakeFullState(), Body);
	// Every shorter body ends inside a field.
	bool bAnyShortBodyRead = false;
	for (int32 NumBytes = 0; NumBytes < Body.Num(); ++NumBytes)
	{
		bAnyShortBodyRead = bAnyShortBodyRead || FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), NumBytes, Data);
	}
	TestFalse(TEXT("no cut-off body is read"), bAnyShortBodyRead);
	TArray<uint8> Longer = Body;
	Longer.Add(0x00);
	TestFalse(TEXT("a body with a byte left over is refused"),
	          FRTSNetRuntimeActorWire::TryReadBody(Longer.GetData(), Longer.Num(), Data));
	TArray<uint8> UnknownRecord = Body;
	UnknownRecord[0] = 0x07;
	TestFalse(TEXT("an unknown record kind is refused"),
	          FRTSNetRuntimeActorWire::TryReadBody(UnknownRecord.GetData(), UnknownRecord.Num(), Data));
	TArray<uint8> UnknownFlag = Body;
	// The flags byte follows the two bytes of id 300.
	UnknownFlag[3] |= 0x80;
	TestFalse(TEXT("an unknown state flag is refused"),
	          FRTSNetRuntimeActorWire::TryReadBody(UnknownFlag.GetData(), UnknownFlag.Num(), Data));
	const uint8 IdZero[] = {0x04, 0x00};
	TestFalse(TEXT("id zero names no actor"), FRTSNetRuntimeActorWire::TryReadBody(IdZero, UE_ARRAY_COUNT(IdZero), Data));
	FRTSNetRuntimeActorWire::MakeSpawnedBody(200, ERTSNetRuntimeActorKind::FieldConstruction, 3, MakeMineState(), Body);
	TArray<uint8> UnknownKind = Body;
	// The kind byte follows the record byte and the two bytes of id 200.
	UnknownKind[3] = static_cast<uint8>(ERTSNetRuntimeActorKind::Count);
	TestFalse(TEXT("an unknown actor kind is refused"),
	          FRTSNetRuntimeActorWire::TryReadBody(UnknownKind.GetData(), UnknownKind.Num(), Data));
	UnknownKind[3] = 0;
	TestFalse(TEXT("kind zero is refused"), FRTSNetRuntimeActorWire::TryReadBody(UnknownKind.GetData(), UnknownKind.Num(), Data));
	// An extra over the limit is left out by the writer, so the state still reads.
	FRTSNetRuntimeActorState TooMuch = MakeMineState();
	TooMuch.Extra.SetNumZeroed(FRTSNetRuntimeActorWire::MaxExtraBytes + 1);
	FRTSNetRuntimeActorWire::MakeStateBody(5, TooMuch, Body);
	TestTrue(TEXT("a state with too long an extra still reads"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestEqual(TEXT("and carries no extra"), Data.State.Extra.Num(), 0);
	FRTSNetRuntimeActorState Largest = MakeFullState();
	Largest.Extra.SetNumZeroed(FRTSNetRuntimeActorWire::MaxExtraBytes);
	FRTSNetRuntimeActorWire::MakeSpawnedBody(MAX_uint32, ERTSNetRuntimeActorKind::FieldTrench, MAX_uint32, Largest, Body);
	TestTrue(TEXT("the largest record fits a world record body"), Body.Num() <= FRTSNetRuntimeActorWire::MaxBodyBytes);
	TestTrue(TEXT("and reads back"), FRTSNetRuntimeActorWire::TryReadBody(Body.GetData(), Body.Num(), Data));
	TestTrue(TEXT("whole"), Data.State == Largest && Data.ActorId == MAX_uint32 && Data.ClassNumber == MAX_uint32);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeActorTransformTest, "RTS.Net.State.RuntimeActors.Transform",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeActorTransformTest::RunTest(const FString& Parameters)
{
	const FTransform Placed(FRotator(0.0, 90.0, 0.0), FVector(120000.4, -45000.6, 310.0), FVector(1.5, 1.0, 0.25));
	FRTSNetRuntimeActorState State;
	FRTSNetRuntimeActorWire::SetTransform(State, Placed);
	TestEqual(TEXT("whole centimetres"), State.LocationCm, FIntVector(120000, -45001, 310));
	TestEqual(TEXT("a quarter turn"), static_cast<int32>(State.Yaw), 0x4000);
	TestEqual(TEXT("scale in thousandths"), State.ScaleMilli, FIntVector(1500, 1000, 250));
	const FTransform Back = FRTSNetRuntimeActorWire::MakeTransform(State);
	TestTrue(TEXT("the place comes back within a centimetre"), Back.GetLocation().Equals(Placed.GetLocation(), 1.0));
	TestTrue(TEXT("the facing comes back"), Back.Rotator().Equals(Placed.Rotator(), 0.01));
	TestTrue(TEXT("the scale comes back"), Back.GetScale3D().Equals(Placed.GetScale3D(), 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetComponentLookWireTest, "RTS.Net.State.RuntimeActors.ComponentLooks",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetComponentLookWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	TArray<FRTSNetComponentLook> Looks;
	FRTSNetComponentLook& Wall = Looks.AddDefaulted_GetRef();
	Wall.NameNumber = 5;
	Wall.MeshNumber = 6;
	Wall.MaterialNumber = 7;
	Wall.bHasRelativeLocation = true;
	Wall.RelativeLocationCm = FIntVector(0, 0, -150);
	Wall.bHasRelativeScale = true;
	FRTSNetComponentLook& Cleared = Looks.AddDefaulted_GetRef();
	Cleared.NameNumber = 200;
	Cleared.bClearsMaterial = true;
	FRTSNetComponentLook& Moved = Looks.AddDefaulted_GetRef();
	Moved.NameNumber = 9;
	Moved.bHasRelativeLocation = true;
	Moved.RelativeLocationCm = FIntVector(-32767, 32767, 12);
	Moved.bHasRelativeScale = true;
	Moved.RelativeScaleMilli = FIntVector(0, 65535, 2500);
	TArray<uint8> Bytes;
	FRTSNetComponentLookWire::Write(Looks, Bytes);
	TestTrue(TEXT("the looks are the known bytes"), GetIsSameBytes(Bytes, KnownLooks, UE_ARRAY_COUNT(KnownLooks)));
	TArray<FRTSNetComponentLook> Read;
	TestTrue(TEXT("the looks read back"), FRTSNetComponentLookWire::TryRead(Bytes.GetData(), Bytes.Num(), Read));
	TestTrue(TEXT("alike"), Read == Looks);
	bool bAnyShortRead = false;
	for (int32 NumBytes = 1; NumBytes < Bytes.Num(); ++NumBytes)
	{
		bAnyShortRead = bAnyShortRead || FRTSNetComponentLookWire::TryRead(Bytes.GetData(), NumBytes, Read);
	}
	TestFalse(TEXT("no cut-off looks are read"), bAnyShortRead);
	TestTrue(TEXT("no bytes are no looks"), FRTSNetComponentLookWire::TryRead(nullptr, 0, Read) && Read.IsEmpty());
	TArray<uint8> UnknownFlag = Bytes;
	UnknownFlag[1] |= 0x80;
	TestFalse(TEXT("an unknown look flag is refused"), FRTSNetComponentLookWire::TryRead(UnknownFlag.GetData(), UnknownFlag.Num(), Read));
	TArray<uint8> TooMany = Bytes;
	TooMany[0] = FRTSNetComponentLookWire::MaxLooks + 1;
	TestFalse(TEXT("more looks than the limit are refused"), FRTSNetComponentLookWire::TryRead(TooMany.GetData(), TooMany.Num(), Read));
	TArray<FRTSNetComponentLook> None;
	FRTSNetComponentLookWire::Write(None, Bytes);
	TestEqual(TEXT("no looks are no bytes"), Bytes.Num(), 0);
	// The fullest set of looks fits the extra of a state.
	TArray<FRTSNetComponentLook> Fullest;
	for (int32 Index = 0; Index < FRTSNetComponentLookWire::MaxLooks + 3; ++Index)
	{
		FRTSNetComponentLook& Look = Fullest.AddDefaulted_GetRef();
		Look.NameNumber = MAX_uint32;
		Look.MeshNumber = MAX_uint32;
		Look.MaterialNumber = MAX_uint32;
		Look.bHasRelativeLocation = true;
		Look.bHasRelativeScale = true;
	}
	FRTSNetComponentLookWire::Write(Fullest, Bytes);
	TestTrue(TEXT("the fullest looks fit an extra"), Bytes.Num() <= FRTSNetRuntimeActorWire::MaxExtraBytes);
	TestTrue(TEXT("and are cut at the limit"),
	         FRTSNetComponentLookWire::TryRead(Bytes.GetData(), Bytes.Num(), Read) && Read.Num() == FRTSNetComponentLookWire::MaxLooks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetLinePieceWireTest, "RTS.Net.State.RuntimeActors.LinePieces",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetLinePieceWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	TArray<FRTSNetLinePiece> Pieces;
	FRTSNetLinePiece& Built = Pieces.AddDefaulted_GetRef();
	Built.Type = 2;
	Built.State = 2;
	Built.Yaw = 0x2000;
	Built.RiseDeciSeconds = 25;
	FRTSNetLinePiece& Rising = Pieces.AddDefaulted_GetRef();
	Rising.Type = 7;
	Rising.State = 1;
	Rising.RelativeLocationCm = FIntVector(250, -433, 18);
	Rising.Yaw = 0xE000;
	Rising.PitchHalfDegrees = -12;
	Rising.RollHalfDegrees = 127;
	Rising.LengthScaleMilli = 1150;
	Rising.RiseDeciSeconds = 600;
	TArray<uint8> Bytes;
	FRTSNetLinePieceWire::Write(Pieces, 0x81, Bytes);
	TestTrue(TEXT("the pieces are the known bytes"), GetIsSameBytes(Bytes, KnownLinePieces, UE_ARRAY_COUNT(KnownLinePieces)));
	TArray<FRTSNetLinePiece> Read;
	uint8 Header = 0;
	TestTrue(TEXT("the pieces read back"), FRTSNetLinePieceWire::TryRead(Bytes.GetData(), Bytes.Num(), Read, Header));
	TestTrue(TEXT("alike"), Read == Pieces);
	TestEqual(TEXT("with their header"), static_cast<int32>(Header), 0x81);
	TestFalse(TEXT("a byte short is refused"), FRTSNetLinePieceWire::TryRead(Bytes.GetData(), Bytes.Num() - 1, Read, Header));
	TArray<uint8> Longer = Bytes;
	Longer.Add(0);
	TestFalse(TEXT("a byte over is refused"), FRTSNetLinePieceWire::TryRead(Longer.GetData(), Longer.Num(), Read, Header));
	TArray<FRTSNetLinePiece> Many;
	Many.SetNum(FRTSNetLinePieceWire::MaxPieces + 5);
	FRTSNetLinePieceWire::Write(Many, 0, Bytes);
	TestTrue(TEXT("long layouts retain all pieces for the multipart feed"),
	         FRTSNetLinePieceWire::TryRead(Bytes.GetData(), Bytes.Num(), Read, Header) && Read.Num() == Many.Num());
	// A piece on a slope, away from its line: it comes back where it lay.
	const FVector LineLocation(50000.0, -20000.0, 400.0);
	const FTransform Ground(FRotator(-6.0, 135.0, 3.5), LineLocation + FVector(250.0, -433.0, 18.0), FVector(1.15, 1.0, 1.0));
	FRTSNetLinePiece Piece;
	Piece.SetGroundTransform(Ground, LineLocation);
	const FTransform Back = Piece.MakeGroundTransform(LineLocation);
	TestTrue(TEXT("the place comes back within a centimetre"), Back.GetLocation().Equals(Ground.GetLocation(), 1.0));
	TestTrue(TEXT("the lean comes back within half a degree"), Back.Rotator().Equals(Ground.Rotator(), 0.5));
	TestTrue(TEXT("the stretch comes back"), Back.GetScale3D().Equals(Ground.GetScale3D(), 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeActorLedgerTest, "RTS.Net.State.RuntimeActors.Ledger",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeActorLedgerTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	FRTSNetRuntimeActorLedger Ledger;
	const uint32 PitClass = Ledger.GetOrAddClass(TEXT("/Game/Units/Pit.Pit_C"));
	TestEqual(TEXT("class numbers start at one"), PitClass, 1u);
	TestEqual(TEXT("the same path has the same number"), Ledger.GetOrAddClass(TEXT("/Game/Units/Pit.Pit_C")), PitClass);
	TestEqual(TEXT("another path has the next"), Ledger.GetOrAddClass(TEXT("/Game/Units/Mine.Mine_C")), 2u);
	TestTrue(TEXT("a number that was never given names nothing"), Ledger.FindClassPath(3) == nullptr && Ledger.FindClassPath(0) == nullptr);
	const uint32 First = Ledger.AddActor(ERTSNetRuntimeActorKind::FieldConstruction, PitClass, MakeMineState());
	const uint32 Second = Ledger.AddActor(ERTSNetRuntimeActorKind::FieldConstruction, PitClass, MakeMineState());
	TestEqual(TEXT("ids start at one"), First, 1u);
	TestEqual(TEXT("and count up"), Second, 2u);
	TestTrue(TEXT("an actor leaves"), Ledger.RemoveActor(First));
	TestFalse(TEXT("only once"), Ledger.RemoveActor(First));
	const uint32 Third = Ledger.AddActor(ERTSNetRuntimeActorKind::FieldConstruction, PitClass, MakeMineState());
	TestEqual(TEXT("the id of an actor that left is never given out again"), Third, 3u);
	const int32 NumChangesBefore = Ledger.GetNumChanges();
	TestFalse(TEXT("the same state is no change"), Ledger.SetState(Second, MakeMineState()));
	TestEqual(TEXT("and is not logged"), Ledger.GetNumChanges(), NumChangesBefore);
	TestTrue(TEXT("another state is a change"), Ledger.SetState(Second, MakeFullState()));
	TestFalse(TEXT("an actor that left takes no state"), Ledger.SetState(First, MakeFullState()));
	Ledger.SetMapActorOwner(FString(), TEXT("BP_SupplyPoint_2"), 2);
	const int32 NumChangesWithOwner = Ledger.GetNumChanges();
	Ledger.SetMapActorOwner(FString(), TEXT("BP_SupplyPoint_2"), 2);
	TestEqual(TEXT("the same owner is no change"), Ledger.GetNumChanges(), NumChangesWithOwner);
	const uint32 Fourth = Ledger.AddActor(ERTSNetRuntimeActorKind::Pickup, PitClass, MakeMineState());
	TestEqual(TEXT("an owner entry takes an id of its own"), Fourth, 5u);
	TestFalse(TEXT("an owner entry is not removed as an actor"), Ledger.RemoveActor(4));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeActorFeedTest, "RTS.Net.State.RuntimeActors.Feed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeActorFeedTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	FRTSNetRuntimeActorLedger Ledger;
	FRTSNetRuntimeActorFeed Feed;
	FCollected Told;
	const uint32 MineClass = Ledger.GetOrAddClass(TEXT("/Game/Units/Mine.Mine_C"));

	Told.Collect(Feed, Ledger);
	// Spawned and destroyed between two visits of the feed: the client hears nothing.
	const uint32 Brief = Ledger.AddActor(ERTSNetRuntimeActorKind::FieldConstruction, MineClass, MakeMineState());
	Ledger.RemoveActor(Brief);
	Told.Collect(Feed, Ledger);
	TestEqual(TEXT("an actor that came and went is not told"), Told.Records.Num(), 0);
	TestEqual(TEXT("and is counted"), static_cast<int32>(Feed.GetStats().NeverTold), 1);

	// Two actors of one class: the class once, before the first spawn.
	const uint32 MineA = Ledger.AddActor(ERTSNetRuntimeActorKind::FieldConstruction, MineClass, MakeMineState());
	const uint32 MineB = Ledger.AddActor(ERTSNetRuntimeActorKind::FieldConstruction, MineClass, MakeMineState());
	Told.Collect(Feed, Ledger);
	TestTrue(TEXT("every body reads"), Told.bAllReadable);
	TestEqual(TEXT("class, spawn, spawn"), Told.Records.Num(), 3);
	TestTrue(TEXT("the class comes first"), Told.Records.Num() == 3 && Told.Records[0].Record == ERTSNetRuntimeActorRecord::Class
		         && Told.Records[0].ClassNumber == MineClass);
	TestTrue(TEXT("then the spawns in order"), Told.Records.Num() == 3 && Told.Records[1].ActorId == MineA
		         && Told.Records[2].ActorId == MineB && Told.Records[2].Record == ERTSNetRuntimeActorRecord::Spawned);

	// Three changes of one actor between two visits: one state record, the newest.
	FRTSNetRuntimeActorState Changing = MakeMineState();
	for (uint8 Progress = 1; Progress <= 3; ++Progress)
	{
		Changing.Progress = Progress;
		Ledger.SetState(MineA, Changing);
	}
	Told.Collect(Feed, Ledger);
	TestEqual(TEXT("three changes are one record"), Told.Records.Num(), 1);
	TestTrue(TEXT("with the newest state"), Told.Records.Num() == 1 && Told.Records[0].Record == ERTSNetRuntimeActorRecord::State
		         && Told.Records[0].State.Progress == 3);

	// A state that names paths: their texts go first, each once.
	const uint32 MeshPath = Ledger.GetOrAddClass(TEXT("/Game/Meshes/Wall.Wall"));
	const uint32 ComponentName = Ledger.GetOrAddClass(TEXT("WallMesh"));
	const TArray<uint32> Named = {ComponentName, MeshPath};
	Changing.Extra = {0x01};
	Ledger.SetState(MineB, Changing, &Named);
	Told.Collect(Feed, Ledger);
	TestEqual(TEXT("two texts and the state"), Told.Records.Num(), 3);
	TestTrue(TEXT("the texts before the state"), Told.Records.Num() == 3 && Told.Records[0].Record == ERTSNetRuntimeActorRecord::Class
		         && Told.Records[1].Record == ERTSNetRuntimeActorRecord::Class && Told.Records[2].Record == ERTSNetRuntimeActorRecord::State);
	TestTrue(TEXT("a component name travels as it is"), Told.Records.Num() == 3 && Told.Records[0].Text == TEXT("WallMesh"));
	Changing.Progress = 9;
	Ledger.SetState(MineB, Changing, &Named);
	Told.Collect(Feed, Ledger);
	TestEqual(TEXT("texts that were told are not told again"), Told.Records.Num(), 1);

	// Removal, and a map actor that changes hands twice.
	Ledger.RemoveActor(MineA);
	Ledger.SetMapActorOwner(FString(), TEXT("BP_SupplyPoint_2"), 1);
	Ledger.SetMapActorOwner(FString(), TEXT("BP_SupplyPoint_2"), 2);
	Told.Collect(Feed, Ledger);
	TestEqual(TEXT("a removal and one owner"), Told.Records.Num(), 2);
	TestTrue(TEXT("the removal names the actor"), Told.Records.Num() == 2 && Told.Records[0].Record == ERTSNetRuntimeActorRecord::Removed
		         && Told.Records[0].ActorId == MineA);
	TestTrue(TEXT("the owner is the last one"), Told.Records.Num() == 2 && Told.Records[1].Record == ERTSNetRuntimeActorRecord::MapActorOwner
		         && Told.Records[1].OwningPlayer == 2);
	TestFalse(TEXT("the feed is up to date"), Feed.GetIsBehind(Ledger));

	// A client that joins now: every actor that stands, once, with what it looks like now; nothing of the dead.
	FRTSNetRuntimeActorFeed LateFeed;
	FCollected LateTold;
	LateTold.Collect(LateFeed, Ledger);
	TestTrue(TEXT("every late body reads"), LateTold.bAllReadable);
	TestEqual(TEXT("the late client: one spawn"), LateTold.Count(ERTSNetRuntimeActorRecord::Spawned), 1);
	TestEqual(TEXT("no state records"), LateTold.Count(ERTSNetRuntimeActorRecord::State), 0);
	TestEqual(TEXT("no removals"), LateTold.Count(ERTSNetRuntimeActorRecord::Removed), 0);
	TestEqual(TEXT("one owner"), LateTold.Count(ERTSNetRuntimeActorRecord::MapActorOwner), 1);
	TestEqual(TEXT("the class and the two texts its state names"), LateTold.Count(ERTSNetRuntimeActorRecord::Class), 3);
	const FRTSNetRuntimeActorRecordData* const LateSpawn = LateTold.Records.FindByPredicate(
		[](const FRTSNetRuntimeActorRecordData& Data) { return Data.Record == ERTSNetRuntimeActorRecord::Spawned; });
	TestTrue(TEXT("the spawn carries the newest state"), LateSpawn != nullptr && LateSpawn->ActorId == MineB && LateSpawn->State.Progress == 9);
	TestTrue(TEXT("the spawn is the last of its texts"),
	         LateTold.Records.Num() >= 4 && LateTold.Records.Last(1).Record == ERTSNetRuntimeActorRecord::Spawned);

	// A walk in steps tells the same as a walk at once.
	FRTSNetRuntimeActorFeed SteppedFeed;
	FCollected SteppedTold;
	int32 NumSteppedRecords = 0;
	for (int32 Step = 0; Step < 64 && SteppedFeed.GetIsBehind(Ledger); ++Step)
	{
		SteppedTold.Collect(SteppedFeed, Ledger, 1);
		NumSteppedRecords += SteppedTold.Records.Num();
	}
	TestEqual(TEXT("one change at a time tells as many records"), NumSteppedRecords, LateTold.Records.Num());
	TestEqual(TEXT("and as many actors"), SteppedFeed.GetNumActorsTold(), LateFeed.GetNumActorsTold());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeActorWorldMessageTest, "RTS.Net.State.RuntimeActors.WorldMessage",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeActorWorldMessageTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	TArray<uint8> ClassBody;
	TArray<uint8> SpawnBody;
	TArray<uint8> RemovedBody;
	FRTSNetRuntimeActorWire::MakeClassBody(3, TEXT("/Game/Units/Pit.Pit_C"), ClassBody);
	FRTSNetRuntimeActorWire::MakeSpawnedBody(200, ERTSNetRuntimeActorKind::FieldConstruction, 3, MakeMineState(), SpawnBody);
	FRTSNetRuntimeActorWire::MakeRemovedBody(16384, RemovedBody);
	TArray<uint8> Message;
	FRTSNetWorldRecordWire::Begin(Message);
	const bool bAllAppended = FRTSNetWorldRecordWire::TryAppendBody(Message, ClassBody)
		&& FRTSNetWorldRecordWire::TryAppendBody(Message, SpawnBody) && FRTSNetWorldRecordWire::TryAppendBody(Message, RemovedBody);
	TestTrue(TEXT("three runtime actor records fit a message"), bAllAppended);
	TestTrue(TEXT("the message is the known bytes"), GetIsSameBytes(Message, KnownWorldMessage, UE_ARRAY_COUNT(KnownWorldMessage)));
	TArray<FRTSNetWorldRecord> Records;
	TestTrue(TEXT("the message reads back"), FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records));
	TestEqual(TEXT("three records"), Records.Num(), 3);
	TestTrue(TEXT("of the runtime actor kind, with their bodies"),
	         Records.Num() == 3 && Records[0].Kind == ERTSNetWorldRecordKind::RuntimeActor && Records[0].Body == ClassBody
		         && Records[1].Body == SpawnBody && Records[2].Body == RemovedBody);
	TArray<uint8> Empty;
	TestFalse(TEXT("an empty body is not a record"), FRTSNetWorldRecordWire::TryAppendBody(Message, Empty));
	TArray<uint8> TooLong;
	TooLong.SetNumZeroed(FRTSNetWorldRecordWire::MaxBodyBytes + 1);
	TestFalse(TEXT("a body over the limit is not a record"), FRTSNetWorldRecordWire::TryAppendBody(Message, TooLong));
	// A message that ends inside a body is refused whole.
	TestFalse(TEXT("a cut-off message is refused"), FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num() - 2, Records));
	// The host's records for one client: 200 mines go out in messages of at most the message limit.
	FRTSNetHostWorldRecords HostRecords;
	for (uint32 MineId = 1; MineId <= 200; ++MineId)
	{
		FRTSNetRuntimeActorWire::MakeSpawnedBody(MineId, ERTSNetRuntimeActorKind::FieldConstruction, 3, MakeMineState(), SpawnBody);
		HostRecords.AddRuntimeActorRecord(SpawnBody);
	}
	int32 NumMessages = 0;
	int32 NumRecordsRead = 0;
	int32 NumBytesSent = 0;
	while (HostRecords.GetHasUnsent() && NumMessages < 64)
	{
		if (not HostRecords.BuildMessage(Message))
		{
			break;
		}
		++NumMessages;
		NumBytesSent += Message.Num();
		TestTrue(TEXT("a built message is within the limit"), Message.Num() <= FRTSNetWorldRecordWire::MaxMessageBytes);
		if (FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records))
		{
			NumRecordsRead += Records.Num();
		}
	}
	TestEqual(TEXT("all 200 mines arrive"), NumRecordsRead, 200);
	TestTrue(TEXT("in at most 6 messages"), NumMessages <= 6);
	TestTrue(TEXT("and under 5 kB"), NumBytesSent < 5000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetIndexedLookTest, "RTS.Net.State.RuntimeActors.IndexedLook",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetIndexedLookTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	TArray<FRTSNetComponentLook> Looks;
	FRTSNetComponentLook& Part = Looks.AddDefaulted_GetRef();
	Part.bByIndex = true;
	Part.bActorSpace = true;
	Part.NameNumber = 1;
	Part.MeshNumber = 6;
	Part.RotationShort.Y = 16384;
	TArray<uint8> Bytes;
	FRTSNetComponentLookWire::Write(Looks, Bytes);
	TestTrue(TEXT("indexed pose"), GetIsSameBytes(Bytes, KnownIndexedLook, UE_ARRAY_COUNT(KnownIndexedLook)));
	TArray<FRTSNetComponentLook> Read;
	TestTrue(TEXT("slot and rotation survive"), FRTSNetComponentLookWire::TryRead(Bytes.GetData(), Bytes.Num(), Read)
		&& Read == Looks);
	Part.NameNumber = 0;
	FRTSNetComponentLookWire::Write(Looks, Bytes);
	TestFalse(TEXT("slot zero"), FRTSNetComponentLookWire::TryRead(Bytes.GetData(), Bytes.Num(), Read));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPieceChangesTest, "RTS.Net.State.RuntimeActors.PieceChanges",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPieceChangesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	using Wire = FRTSNetRuntimeActorWire;
	using Kind = ERTSNetRuntimeActorKind;
	FRTSNetRuntimeActorState Before;
	TArray<FRTSNetLinePiece> Pieces;
	Pieces.SetNum(2);
	FRTSNetLinePieceWire::Write(Pieces, 0, Before.Extra);
	Pieces[0].State = 2;
	Pieces[1].State = 1;
	FRTSNetRuntimeActorState After;
	FRTSNetLinePieceWire::Write(Pieces, 0, After.Extra);
	TArray<uint8> Body;
	TestTrue(TEXT("two changes"), Wire::TryMakePieceChanges(300, Before, After, Body));
	TestTrue(TEXT("known pairs"), GetIsSameBytes(Body, KnownPieceChanges, UE_ARRAY_COUNT(KnownPieceChanges)));
	FRTSNetRuntimeActorRecordData Data;
	TestTrue(TEXT("pairs read"), Wire::TryReadBody(Body.GetData(), Body.Num(), Data) && Data.ActorId == 300
		&& Data.Record == ERTSNetRuntimeActorRecord::PieceChanges);
	const TArray<uint8> Changes = Data.State.Extra;
	TestFalse(TEXT("partial pair"), Wire::TryReadBody(Body.GetData(), Body.Num() - 1, Data));
	TArray<uint8> Layout = Before.Extra;
	TestFalse(TEXT("out of range is atomic"), Wire::ApplyPieceChanges(Kind::FieldTrench, {0, 1, 2, 1}, Layout));
	TestTrue(TEXT("unchanged"), Layout == Before.Extra);
	TestFalse(TEXT("duplicate"), Wire::ApplyPieceChanges(Kind::FieldTrench, {0, 1, 0, 2}, Layout));
	TestFalse(TEXT("wrong family"), Wire::ApplyPieceChanges(Kind::Pickup, Changes, Layout));
	for (const Kind Line : {Kind::FieldTrench, Kind::BarrierLine})
	{
		Layout = Before.Extra;
		TestTrue(TEXT("merged layout"), Wire::ApplyPieceChanges(Line, Changes, Layout) && Layout == After.Extra);
		FRTSNetRuntimeActorLedger Ledger;
		const uint32 Id = Ledger.AddActor(Line, Ledger.GetOrAddClass(TEXT("Line")), Before);
		FRTSNetRuntimeActorFeed Feed;
		FCollected Told;
		Told.Collect(Feed, Ledger);
		Ledger.SetState(Id, After);
		Told.Collect(Feed, Ledger);
		TestTrue(TEXT("only pairs"), Told.Records.Num() == 1 && Told.Records[0].State.Extra == Changes);
		FRTSNetRuntimeActorFeed Late;
		Told.Collect(Late, Ledger);
		TestTrue(TEXT("late layout"), Told.Records.Num() == 2 && Told.Records.Last().State == After);
	}
	After.OwningPlayer = 2;
	TestFalse(TEXT("other changes require full state"), Wire::TryMakePieceChanges(300, Before, After, Body));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetCompactLedgerTest, "RTS.Net.State.RuntimeActors.CompactLedger",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetCompactLedgerTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	FRTSNetRuntimeActorLedger Ledger;
	FRTSNetRuntimeActorFeed Slow;
	FCollected Told;
	const uint32 Class = Ledger.GetOrAddClass(TEXT("Mine"));
	constexpr auto Kind = ERTSNetRuntimeActorKind::FieldConstruction;
	FRTSNetRuntimeActorState State = MakeMineState();
	const uint32 Dead = Ledger.AddActor(Kind, Class, State);
	const uint32 First = Ledger.AddActor(Kind, Class, State);
	Told.Collect(Slow, Ledger, 1);
	Ledger.RemoveActor(Dead);
	const uint32 Last = Ledger.AddActor(Kind, Class, State);
	constexpr int32 History = 30000;
	for (int32 Change = 1; Change <= History; ++Change)
	{
		State.LocationCm.X = Change;
		Ledger.SetState(First, State);
	}
	TestEqual(TEXT("only live ids"), Ledger.GetNumChanges(), 2);
	FRTSNetRuntimeActorFeed Late;
	Told.Collect(Late, Ledger, 2);
	TestTrue(TEXT("class then live ids in creation order"), Told.Records.Num() == 3
		&& Told.Records[0].Record == ERTSNetRuntimeActorRecord::Class && Told.Records[1].ActorId == First
		&& Told.Records[1].State == State && Told.Records[2].ActorId == Last && not Late.GetIsBehind(Ledger));
	Told.Collect(Slow, Ledger, 3);
	TestTrue(TEXT("slow feed keeps removal once"), Told.Count(ERTSNetRuntimeActorRecord::Removed) == 1
		&& Told.Count(ERTSNetRuntimeActorRecord::Spawned) == 2 && not Slow.GetIsBehind(Ledger));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPathRefusalTest, "RTS.Net.State.RuntimeActors.PathRefusal",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPathRefusalTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	FRTSNetRuntimeActorLedger Ledger;
	FRTSNetRuntimeActorFeed Feed;
	FCollected Told;
	const uint32 Bad = Ledger.GetOrAddClass(FString());
	const uint32 Good = Ledger.GetOrAddClass(TEXT("Mine"));
	const TArray<uint32> Paths = {Bad};
	constexpr auto Kind = ERTSNetRuntimeActorKind::FieldConstruction;
	const uint32 Id = Ledger.AddActor(Kind, Good, MakeMineState(), &Paths);
	Ledger.AddActor(Kind, Bad, MakeMineState());
	Told.Collect(Feed, Ledger);
	TestTrue(TEXT("failed path stays untold on second use"), Told.Records.IsEmpty() && Feed.GetStats().PathsRefused == 2
		&& Feed.GetNumActorsTold() == 0);
	Ledger.SetState(Id, MakeFullState());
	Told.Collect(Feed, Ledger);
	TestTrue(TEXT("first valid state still needs class then spawn"), Told.Records.Num() == 2
		&& Told.Records[0].Record == ERTSNetRuntimeActorRecord::Class
		&& Told.Records[1].Record == ERTSNetRuntimeActorRecord::Spawned);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetVisibleActorsTest, "RTS.Net.State.RuntimeActors.VisibleActors",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetVisibleActorsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	using Kind = ERTSNetRuntimeActorKind;
	using Wire = FRTSNetRuntimeActorWire;
	TArray<uint8> Body;
	FRTSNetRuntimeActorState Train;
	Train.OwningPlayer = 3;
	Train.Status = 1;
	FRTSNetCargoCar Car;
	Car.Mesh = 300;
	Car.Pose.LocationCm = FIntVector(100000, -20, 2);
	Car.Pose.Yaw = 0x4000;
	Car.AppendTo(Train.Extra);
	Car.Mesh = 7;
	Car.Cargo = 128;
	Car.Pose.LocationCm.X = 98000;
	Car.AppendTo(Train.Extra);
	Wire::MakeSpawnedBody(1, Kind::CargoTrain, 2, Train, Body);
	TestTrue(TEXT("train bytes"), GetIsSameBytes(Body, KnownTrain, UE_ARRAY_COUNT(KnownTrain)));
	FRTSNetRuntimeActorRecordData Record;
	TestTrue(TEXT("train kind"), Wire::TryReadBody(Body.GetData(), Body.Num(), Record) && Record.Kind == Kind::CargoTrain);
	TArray<FRTSNetCargoCar> Cars;
	TestTrue(TEXT("late consist"), FRTSNetCargoCar::Decode(Record.State.Extra, Cars) && Cars.Num() == 2
		&& Cars[0].Cargo == 0 && Cars[1].Cargo == Car.Cargo && Cars[1].Pose == Car.Pose);
	Train.Extra.Pop();
	TestFalse(TEXT("partial last car"), FRTSNetCargoCar::Decode(Train.Extra, Cars));
	TestTrue(TEXT("no partial consist"), Cars.IsEmpty());

	FRTSNetRuntimeActorState Position;
	Position.OwningPlayer = 2;
	Position.Status = 1;
	FRTSNetPositionLink Link;
	Link.Line = 200;
	Link.Piece = 300;
	Link.Paid.Add(2, 500);
	Link.Write(Position.Extra);
	Wire::MakeSpawnedBody(1, Kind::TrenchPosition, 2, Position, Body);
	TestTrue(TEXT("position bytes"), GetIsSameBytes(Body, KnownPosition, UE_ARRAY_COUNT(KnownPosition)));
	FRTSNetPositionLink Shown;
	TestTrue(TEXT("piece and price"), Wire::TryReadBody(Body.GetData(), Body.Num(), Record)
		&& Record.Kind == Kind::TrenchPosition && Shown.Read(Record.State.Extra)
		&& Shown.Piece == Link.Piece && Shown.Line == Link.Line && Shown.Paid.FindRef(2) == 500);
	Position.Extra.Pop();
	TestFalse(TEXT("partial price"), Shown.Read(Position.Extra));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSGliderPhaseTest, "RTS.Net.State.RuntimeActors.GliderPhase",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSGliderPhaseTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRuntimeActorRecordsTestsPrivate;
	using Wire = FRTSNetRuntimeActorWire;
	FRTSNetRuntimeActorState State;
	State.OwningPlayer = 1;
	State.bIsMoving = true;
	FTransform Tug;
	FVector Touchdown;
	State.Status = RTSNetGlider::Cable | RTSNetGlider::Tug;
	TestTrue(TEXT("towed from layout"), RTSNetGlider::Decode(State, Tug, Touchdown));
	State.Status = RTSNetGlider::Tug | RTSNetGlider::Skidding;
	TestFalse(TEXT("missing tug and touchdown"), RTSNetGlider::Decode(State, Tug, Touchdown));
	FRTSNetRuntimeActorState Pose;
	const FVector Released(100000, -45000, 4300);
	const FVector Ground(60000, -30000, 250);
	Wire::SetTransform(Pose, FTransform(Released));
	Wire::AppendState(State.Extra, Pose);
	TestFalse(TEXT("missing touchdown"), RTSNetGlider::Decode(State, Tug, Touchdown));
	Wire::SetTransform(Pose, FTransform(Ground));
	Wire::AppendState(State.Extra, Pose);
	TArray<uint8> Body;
	Wire::MakeSpawnedBody(1, ERTSNetRuntimeActorKind::Follower, 2, State, Body);
	TestTrue(TEXT("glider flags and poses"), GetIsSameBytes(Body, KnownGlider, UE_ARRAY_COUNT(KnownGlider)));
	TestTrue(TEXT("late skid beyond short offsets"), RTSNetGlider::Decode(State, Tug, Touchdown)
		&& Tug.GetLocation().Equals(Released) && Touchdown.Equals(Ground));
	State.Status = 0;
	State.Progress = MAX_uint8;
	TestFalse(TEXT("stale tug bytes"), RTSNetGlider::Decode(State, Tug, Touchdown));
	State.Extra.Reset();
	TestTrue(TEXT("open and alone"), RTSNetGlider::Decode(State, Tug, Touchdown));
	return true;
}

#endif
