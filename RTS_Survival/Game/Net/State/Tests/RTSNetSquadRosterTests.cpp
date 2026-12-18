// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the squad roster of the state stream (RTSNetSquadSlotId.h, RTSNetSquadRoster.h,
// RTSNetClientSoldierTable.h): the bytes of known slot ids and of a known roster message against an independent
// Python model (Tools/Multiplayer/squad_roster_model.py, --check compares the arrays below), slot numbers under
// deaths and reinforcements, what the host's roster sends and what a client makes of it, and that a soldier
// movement entry only reaches the slot it names.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSoldierTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"

namespace RTSNetSquadRosterTestsPrivate
{
	// From squad_roster_model.py.
	const uint8 KnownSlotId_1_0[] = {0x20};
	const uint8 KnownSlotId_1_31[] = {0x3F};
	const uint8 KnownSlotId_3_5[] = {0x65};
	const uint8 KnownSlotId_4_0[] = {0x80, 0x01};
	const uint8 KnownSlotId_511_31[] = {0xFF, 0x7F};
	const uint8 KnownSlotId_512_0[] = {0x80, 0x80, 0x01};
	const uint8 KnownSlotId_70000_17[] = {0x91, 0xDC, 0x88, 0x01};
	const uint8 KnownRosterMessage[] = {0x03, 0x01, 0x00, 0x1F, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x52, 0x69, 0x66, 0x6C, 0x65, 0x6D, 0x61, 0x6E, 0x2E, 0x52, 0x69, 0x66, 0x6C, 0x65, 0x6D, 0x61, 0x6E, 0x5F, 0x43, 0x01, 0x01, 0x1B, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x47, 0x75, 0x6E, 0x6E, 0x65, 0x72, 0x2E, 0x47, 0x75, 0x6E, 0x6E, 0x65, 0x72, 0x5F, 0x43, 0x02, 0x01, 0x03, 0x02, 0x0D, 0x53, 0x71, 0x75, 0x61, 0x64, 0x5F, 0x57, 0x61, 0x63, 0x68, 0x65, 0x5F, 0x37, 0x07, 0x00, 0x00, 0x00, 0x01, 0x02, 0xAC, 0x02, 0x01, 0x01, 0xC0, 0xC4, 0x07, 0x81, 0x80, 0x80, 0x80, 0x08, 0x00, 0x01, 0xC8, 0x01, 0x02, 0x01, 0x00, 0x05, 0x04, 0x00, 0x01, 0x03, 0xAC, 0x02, 0x04, 0x0D, 0x53, 0x71, 0x75, 0x61, 0x64, 0x5F, 0x57, 0x61, 0x63, 0x68, 0x65, 0x5F, 0x39};
	const uint8 KnownResetMessage[] = {0x03, 0x05, 0xAC, 0x02, 0x01, 0x00, 0x1F, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x52, 0x69, 0x66, 0x6C, 0x65, 0x6D, 0x61, 0x6E, 0x2E, 0x52, 0x69, 0x66, 0x6C, 0x65, 0x6D, 0x61, 0x6E, 0x5F, 0x43};
	// The roster generation the known reset message carries (squad_roster_model.py).
	constexpr uint32 KnownResetGeneration = 300;
	const uint8 KnownSoldierBatch[] = {0x07, 0x39, 0x30, 0x00, 0x00, 0x02, 0x01, 0x01, 0x02, 0x2A, 0x65, 0x34, 0x12, 0x05, 0x91, 0x01, 0x40, 0xCE, 0xFF, 0x53, 0x00, 0x01, 0x00, 0x02};
	const uint8 KnownSixSoldierSquad[] = {0x02, 0x09, 0x00, 0x3F, 0x00, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03};
	// From move_entry_model.py: squad 3 slot 5, sequence 0x1234, epoch 5, teleport, one keyframe at 12.345 s
	// at (100, -200, 40) facing 90 degrees.
	const TCHAR* const KnownSoldierEntryHex = TEXT("65341205910140CEFF5300010002");
	constexpr uint32 KnownSoldierEntryStampMs = 12345;

	const TCHAR* const RiflemanPath = TEXT("/Game/Units/Rifleman.Rifleman_C");
	const TCHAR* const GunnerPath = TEXT("/Game/Units/Gunner.Gunner_C");

	FString ToHex(const uint8* Bytes, const int32 NumBytes)
	{
		FString Hex;
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Hex += FString::Printf(TEXT("%02X"), Bytes[Index]);
		}
		return Hex;
	}

	FRTSNetSquadSlotId MakeSlotId(const uint32 SquadId, const uint8 Slot)
	{
		FRTSNetSquadSlotId SlotId;
		SlotId.SquadId = SquadId;
		SlotId.Slot = Slot;
		return SlotId;
	}

	template <uint32 NumKnownBytes>
	void TestSlotIdBytes(FAutomationTestBase& Test, const uint32 SquadId, const uint8 Slot,
	                     const uint8 (&Known)[NumKnownBytes])
	{
		const int32 NumKnown = static_cast<int32>(NumKnownBytes);
		const FRTSNetSquadSlotId SlotId = MakeSlotId(SquadId, Slot);
		const FString Name = FString::Printf(TEXT("squad %u slot %d"), SquadId, static_cast<int32>(Slot));
		uint8 Bytes[FRTSNetUnitIdWire::MaxBytes] = {};
		const int32 NumBytes = FRTSNetUnitIdWire::Write(SlotId.ToUnitId(), Bytes);
		Test.TestEqual(*(Name + TEXT(" bytes")), ToHex(Bytes, NumBytes), ToHex(Known, NumKnown));
		FRTSNetUnitId ReadUnitId;
		int32 NumBytesRead = 0;
		FRTSNetSquadSlotId ReadSlotId;
		const bool bReads = FRTSNetUnitIdWire::TryRead(Known, NumKnown, ReadUnitId, NumBytesRead)
			&& FRTSNetSquadSlotId::TryFromUnitId(ReadUnitId, ReadSlotId);
		Test.TestTrue(*(Name + TEXT(" reads back from the known bytes")),
		              bReads && ReadSlotId.SquadId == SquadId && ReadSlotId.Slot == Slot && NumBytesRead == NumKnown);
	}

	FRTSNetRosterSquadState MakeSquadState(const uint32 SquadId, const uint32 LiveMask)
	{
		FRTSNetRosterSquadState State;
		State.SquadId = SquadId;
		State.LiveMask = LiveMask;
		return State;
	}

	/** The known message of the Python model, written with the game's writer. */
	bool WriteKnownMessage(TArray<uint8>& OutMessage)
	{
		FRTSNetRosterWire::Begin(OutMessage);
		bool bWritten = FRTSNetRosterWire::TryAppendClass(OutMessage, 0, RiflemanPath);
		bWritten = FRTSNetRosterWire::TryAppendClass(OutMessage, 1, GunnerPath) && bWritten;
		FRTSNetRosterSquadState MapSquad = MakeSquadState(1, 0x7);
		MapSquad.ClassOfSlot[2] = 1;
		MapSquad.bHasIdentity = true;
		MapSquad.Key.bIsMapName = true;
		MapSquad.Key.MapName = TEXT("Squad_Wache_7");
		MapSquad.OwningPlayer = 2;
		bWritten = FRTSNetRosterWire::TryAppendSquad(OutMessage, MapSquad) && bWritten;
		FRTSNetRosterSquadState SpawnedSquad = MakeSquadState(300, 0x80000001u);
		SpawnedSquad.ClassOfSlot[0] = 1;
		SpawnedSquad.ClassOfSlot[31] = 200;
		SpawnedSquad.bHasIdentity = true;
		SpawnedSquad.Key.NetId = 123456;
		SpawnedSquad.OwningPlayer = 1;
		bWritten = FRTSNetRosterWire::TryAppendSquad(OutMessage, SpawnedSquad) && bWritten;
		FRTSNetRosterSquadState Change = MakeSquadState(1, 0x5);
		Change.ClassOfSlot[2] = 1;
		Change.HiddenMask = 0x4;
		bWritten = FRTSNetRosterWire::TryAppendSquad(OutMessage, Change) && bWritten;
		bWritten = FRTSNetRosterWire::TryAppendSquadRemoved(OutMessage, 300) && bWritten;
		return FRTSNetRosterWire::TryAppendMapSquadRemoved(OutMessage, TEXT("Squad_Wache_9")) && bWritten;
	}

	FRTSNetRosterSquadKey MakeMapKey(const TCHAR* MapName)
	{
		FRTSNetRosterSquadKey Key;
		Key.bIsMapName = true;
		Key.MapName = MapName;
		return Key;
	}

	FRTSNetRosterSquadKey MakeNetKey(const uint64 NetId)
	{
		FRTSNetRosterSquadKey Key;
		Key.NetId = NetId;
		return Key;
	}

	/** Sends everything the host owes in messages of at most MaxBytes; returns how many messages that took. */
	int32 SendAll(FRTSNetHostRoster& Host, FRTSNetClientRoster& Client, TArray<FRTSNetRosterChange>& OutChanges,
	              const double NowSeconds, const int32 MaxBytes = FRTSNetRosterWire::MaxMessageBytes)
	{
		constexpr int32 MaxMessages = 1000;
		int32 NumMessages = 0;
		TArray<uint8> Message;
		while (NumMessages < MaxMessages && Host.BuildMessage(Message, NowSeconds, MaxBytes))
		{
			if (Message.Num() > MaxBytes || not Client.ApplyMessage(Message.GetData(), Message.Num(), OutChanges))
			{
				return INDEX_NONE;
			}
			++NumMessages;
		}
		return NumMessages;
	}

	int32 CountChanges(const TArray<FRTSNetRosterChange>& Changes, const FRTSNetRosterChange::EKind Kind)
	{
		int32 Count = 0;
		for (const FRTSNetRosterChange& Change : Changes)
		{
			Count += Change.Kind == Kind ? 1 : 0;
		}
		return Count;
	}

	FRTSMovePrediction MakeStanding(const double TimeSeconds, const double X, const uint16 Sequence)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = TimeSeconds;
		Keyframe.Position = FVector(X, 200.0, 40.0);
		FRTSMovePrediction Prediction;
		Prediction.Sequence = Sequence;
		Prediction.AddKeyframe(Keyframe);
		return Prediction;
	}

	/** Appends one soldier entry to the bytes of a batch; false when it could not be written. */
	bool AppendEntry(TArray<uint8>& InOutBytes, const FRTSNetUnitId UnitId, const FRTSMovePrediction& Prediction,
	                 const FRTSWirePositionGrid& Grid, const uint32 BatchStampMs)
	{
		uint8 EntryBytes[FRTSNetMoveEntry::MaxEntryBytes] = {};
		const int32 NumEntryBytes = FRTSNetMoveEntry::Write(UnitId, Prediction, Grid, BatchStampMs, EntryBytes);
		InOutBytes.Append(EntryBytes, NumEntryBytes);
		return NumEntryBytes > 0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSquadSlotIdWireTest, "RTS.Net.State.SquadSlotId.Wire",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSquadSlotIdWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	TestSlotIdBytes(*this, 1, 0, KnownSlotId_1_0);
	TestSlotIdBytes(*this, 1, 31, KnownSlotId_1_31);
	TestSlotIdBytes(*this, 3, 5, KnownSlotId_3_5);
	TestSlotIdBytes(*this, 4, 0, KnownSlotId_4_0);
	TestSlotIdBytes(*this, 511, 31, KnownSlotId_511_31);
	TestSlotIdBytes(*this, 512, 0, KnownSlotId_512_0);
	TestSlotIdBytes(*this, 70000, 17, KnownSlotId_70000_17);
	TestEqual(TEXT("the largest squad id with a two-byte unit id"), FRTSNetSquadSlotId::LargestTwoByteSquadId, 511u);
	TestEqual(TEXT("the largest squad id still takes four bytes"),
	          FRTSNetUnitIdWire::GetNumBytes(MakeSlotId(FRTSNetSquadSlotId::LargestSquadId, 31).ToUnitId()), 4);

	TestTrue(TEXT("every slot id names a unit"), MakeSlotId(1, 0).ToUnitId().GetIsValid());
	TestFalse(TEXT("squad zero names no soldier"), MakeSlotId(0, 3).GetIsValid() || MakeSlotId(0, 3).ToUnitId().GetIsValid());
	TestFalse(TEXT("slot 32 names no soldier"), MakeSlotId(1, 32).GetIsValid() || MakeSlotId(1, 32).ToUnitId().GetIsValid());
	TestFalse(TEXT("a squad id past the largest names no soldier"),
	          MakeSlotId(FRTSNetSquadSlotId::LargestSquadId + 1, 0).GetIsValid());
	FRTSNetSquadSlotId ReadSlotId;
	for (const uint64 NoSlotValue : {0ull, 1ull, 31ull, 1ull << 28, MAX_uint64})
	{
		FRTSNetUnitId UnitId;
		UnitId.Value = NoSlotValue;
		TestFalse(*FString::Printf(TEXT("unit id %llu is no squad and slot"), NoSlotValue),
		          FRTSNetSquadSlotId::TryFromUnitId(UnitId, ReadSlotId));
	}
	TestTrue(TEXT("two soldiers of one squad have two unit ids"), MakeSlotId(7, 1).ToUnitId() != MakeSlotId(7, 2).ToUnitId());
	TestTrue(TEXT("the same slot of two squads has two unit ids"), MakeSlotId(7, 1).ToUnitId() != MakeSlotId(8, 1).ToUnitId());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterSlotsTest, "RTS.Net.State.Roster.SlotNumbers",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterSlotsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	FRTSNetRosterSlots Slots;
	uint8 Slot = 0xFF;
	// A squad of six: the soldiers get 0 to 5 in the order they come.
	for (uint8 Expected = 0; Expected < 6; ++Expected)
	{
		TestTrue(TEXT("a soldier of a new squad gets a slot"), Slots.TryTake(0.0, 0, Slot) && Slot == Expected);
	}
	// Two die: the gaps stay, the others keep their numbers.
	TestTrue(TEXT("a taken slot is freed"), Slots.Free(1, 10.0) && Slots.Free(4, 11.0));
	TestFalse(TEXT("a free slot is not freed again"), Slots.Free(1, 12.0));
	TestFalse(TEXT("a slot past the last is never freed"), Slots.Free(32, 12.0));
	TestEqual(TEXT("deaths leave gaps"), Slots.GetLiveMask(), 0x2Du);
	// Reinforcements, long after the deaths: numbers that were never used, not the gaps.
	TestTrue(TEXT("a reinforcement gets a new number"), Slots.TryTake(500.0, 0, Slot) && Slot == 6);
	TestTrue(TEXT("the next one the number after"), Slots.TryTake(500.0, 0, Slot) && Slot == 7);
	TestEqual(TEXT("the gaps are still there"), Slots.GetLiveMask(), 0xEDu);
	TestTrue(TEXT("live soldiers and numbers used"), Slots.GetNumLive() == 6 && Slots.GetNumEverTaken() == 8);

	// Only a squad that used every number takes an old one.
	for (int32 Expected = 8; Expected < FRTSNetSquadSlotId::MaxSlots; ++Expected)
	{
		TestTrue(TEXT("numbers are handed out up to the last"), Slots.TryTake(600.0, 0, Slot) && Slot == Expected);
	}
	TestTrue(TEXT("the longest free number is taken first"), Slots.TryTake(700.0, 0, Slot) && Slot == 1);
	TestTrue(TEXT("then the next longest"), Slots.TryTake(700.0, 0, Slot) && Slot == 4);
	TestFalse(TEXT("a full squad has no slot"), Slots.TryTake(700.0, 0, Slot));
	Slots.Free(9, 800.0);
	TestFalse(TEXT("a number freed a moment ago is not handed out"),
	          Slots.TryTake(800.0 + FRTSNetRosterSlots::ReuseWaitSeconds - 0.01, 0, Slot));
	TestFalse(TEXT("nor one the receiver still holds the old soldier of"), Slots.TryTake(900.0, 1u << 9, Slot));
	TestTrue(TEXT("after the wait it is"), Slots.TryTake(800.0 + FRTSNetRosterSlots::ReuseWaitSeconds, 0, Slot) && Slot == 9);
	TestEqual(TEXT("every slot is taken"), Slots.GetLiveMask(), MAX_uint32);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterWireTest, "RTS.Net.State.Roster.Wire",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	TArray<uint8> Message;
	TestTrue(TEXT("the known message is written"), WriteKnownMessage(Message));
	TestEqual(TEXT("the known message's bytes"), ToHex(Message.GetData(), Message.Num()),
	          ToHex(KnownRosterMessage, UE_ARRAY_COUNT(KnownRosterMessage)));

	TArray<FRTSNetRosterRecord> Records;
	TestTrue(TEXT("the known bytes are read"),
	         FRTSNetRosterWire::TryRead(KnownRosterMessage, UE_ARRAY_COUNT(KnownRosterMessage), Records));
	TestEqual(TEXT("records in the known message"), Records.Num(), 7);
	if (Records.Num() != 7)
	{
		return false;
	}
	TestTrue(TEXT("first class"), Records[0].Kind == ERTSNetRosterRecordKind::ClassDefined && Records[0].ClassIndex == 0
	         && Records[0].ClassPath == RiflemanPath);
	TestTrue(TEXT("second class"), Records[1].ClassIndex == 1 && Records[1].ClassPath == GunnerPath);
	const FRTSNetRosterSquadState& MapSquad = Records[2].Squad;
	TestTrue(TEXT("squad of the map"), Records[2].Kind == ERTSNetRosterRecordKind::Squad && MapSquad.SquadId == 1
	         && MapSquad.bHasIdentity && MapSquad.Key.bIsMapName && MapSquad.Key.MapName == TEXT("Squad_Wache_7")
	         && MapSquad.OwningPlayer == 2 && MapSquad.LiveMask == 0x7 && MapSquad.HiddenMask == 0 && MapSquad.ClassOfSlot[0] == 0
	         && MapSquad.ClassOfSlot[1] == 0 && MapSquad.ClassOfSlot[2] == 1);
	const FRTSNetRosterSquadState& SpawnedSquad = Records[3].Squad;
	TestTrue(TEXT("spawned squad"), SpawnedSquad.SquadId == 300 && SpawnedSquad.bHasIdentity
	         && not SpawnedSquad.Key.bIsMapName && SpawnedSquad.Key.NetId == 123456 && SpawnedSquad.OwningPlayer == 1
	         && SpawnedSquad.LiveMask == 0x80000001u && SpawnedSquad.ClassOfSlot[0] == 1
	         && SpawnedSquad.ClassOfSlot[31] == 200);
	TestTrue(TEXT("squad without identity"), Records[4].Squad.SquadId == 1 && not Records[4].Squad.bHasIdentity
	         && Records[4].Squad.LiveMask == 0x5 && Records[4].Squad.ClassOfSlot[2] == 1);
	TestEqual(TEXT("the soldier of slot 2 is hidden"), Records[4].Squad.HiddenMask, 0x4u);
	TestTrue(TEXT("squad removed"), Records[5].Kind == ERTSNetRosterRecordKind::SquadRemoved && Records[5].Squad.SquadId == 300);
	TestTrue(TEXT("squad of the map removed, by name"), Records[6].Kind == ERTSNetRosterRecordKind::MapSquadRemoved
	         && Records[6].MapName == TEXT("Squad_Wache_9"));

	// A reset and what follows it.
	TArray<uint8> ResetMessage;
	FRTSNetRosterWire::Begin(ResetMessage);
	TestTrue(TEXT("a reset is written"), FRTSNetRosterWire::TryAppendReset(ResetMessage, KnownResetGeneration)
	         && FRTSNetRosterWire::TryAppendClass(ResetMessage, 0, RiflemanPath));
	TestEqual(TEXT("the known reset message's bytes"), ToHex(ResetMessage.GetData(), ResetMessage.Num()),
	          ToHex(KnownResetMessage, UE_ARRAY_COUNT(KnownResetMessage)));
	TArray<FRTSNetRosterRecord> ResetRecords;
	TestTrue(TEXT("and read"), FRTSNetRosterWire::TryRead(ResetMessage.GetData(), ResetMessage.Num(), ResetRecords)
	         && ResetRecords.Num() == 2 && ResetRecords[0].Kind == ERTSNetRosterRecordKind::Reset
	         && ResetRecords[0].Generation == KnownResetGeneration);
	const uint8 ResetWithoutGeneration[] = {FRTSNetRosterWire::FormatVersion, 0x05};
	TestFalse(TEXT("a reset without its generation is refused"),
	          FRTSNetRosterWire::TryRead(ResetWithoutGeneration, UE_ARRAY_COUNT(ResetWithoutGeneration), ResetRecords));
	// Version, squad 9 without identity, slot 0 live, slot 1 hidden.
	const uint8 HiddenWithoutSoldier[] = {FRTSNetRosterWire::FormatVersion, 0x02, 0x09, 0x00, 0x01, 0x02, 0x00};
	TestFalse(TEXT("a hidden slot that holds no soldier is refused"),
	          FRTSNetRosterWire::TryRead(HiddenWithoutSoldier, UE_ARRAY_COUNT(HiddenWithoutSoldier), ResetRecords));
	const uint8 MapSquadWithoutName[] = {FRTSNetRosterWire::FormatVersion, 0x04, 0x00};
	TestFalse(TEXT("a removed squad of the map without a name is refused"),
	          FRTSNetRosterWire::TryRead(MapSquadWithoutName, UE_ARRAY_COUNT(MapSquadWithoutName), ResetRecords));

	// The record a death or a reinforcement in a squad of six costs.
	TArray<uint8> SixSoldiers;
	FRTSNetRosterSquadState Six = MakeSquadState(9, 0x3F);
	for (int32 SlotIndex = 0; SlotIndex < 6; ++SlotIndex)
	{
		Six.ClassOfSlot[SlotIndex] = 3;
	}
	TestTrue(TEXT("a squad of six is written"), FRTSNetRosterWire::TryAppendSquad(SixSoldiers, Six));
	TestEqual(TEXT("a squad of six the client knows takes eleven bytes"), ToHex(SixSoldiers.GetData(), SixSoldiers.Num()),
	          ToHex(KnownSixSoldierSquad, UE_ARRAY_COUNT(KnownSixSoldierSquad)));

	// Bytes that end early: read up to a record's end or refused, and never read past.
	const int32 RecordEnds[] = {1, 35, 65, 88, 105, 112, 115};
	for (int32 NumBytes = 0; NumBytes < Message.Num(); ++NumBytes)
	{
		const int32 EndIndex = MakeArrayView(RecordEnds).IndexOfByKey(NumBytes);
		const bool bRead = FRTSNetRosterWire::TryRead(Message.GetData(), NumBytes, Records);
		TestTrue(*FString::Printf(TEXT("%d bytes of the message"), NumBytes),
		         bRead == (EndIndex != INDEX_NONE) && Records.Num() == (bRead ? EndIndex : 0));
	}
	TArray<uint8> Broken = Message;
	Broken[0] = FRTSNetRosterWire::FormatVersion + 1;
	TestFalse(TEXT("another format version is refused"), FRTSNetRosterWire::TryRead(Broken.GetData(), Broken.Num(), Records));
	Broken = Message;
	Broken[1] = 0x09;
	TestFalse(TEXT("a record kind that is not known is refused"),
	          FRTSNetRosterWire::TryRead(Broken.GetData(), Broken.Num(), Records) || Records.Num() != 0);
	Broken = Message;
	Broken[67] = 0x07;
	TestFalse(TEXT("squad flags that are not known are refused"),
	          FRTSNetRosterWire::TryRead(Broken.GetData(), Broken.Num(), Records));
	const uint8 SquadZero[] = {FRTSNetRosterWire::FormatVersion, 0x03, 0x00};
	TestFalse(TEXT("squad zero is refused"), FRTSNetRosterWire::TryRead(SquadZero, UE_ARRAY_COUNT(SquadZero), Records));
	TestFalse(TEXT("no bytes are refused"), FRTSNetRosterWire::TryRead(nullptr, 0, Records));

	// A record that does not fit leaves the message as it was.
	TArray<uint8> Small;
	FRTSNetRosterWire::Begin(Small);
	TestFalse(TEXT("a record past the limit is not appended"), FRTSNetRosterWire::TryAppendClass(Small, 0, RiflemanPath, 20));
	TestEqual(TEXT("and the message is as it was"), Small.Num(), 1);
	TestFalse(TEXT("a squad id that cannot be sent is not appended"),
	          FRTSNetRosterWire::TryAppendSquad(Small, MakeSquadState(0, 0x1)) || Small.Num() != 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterDiffTest, "RTS.Net.State.Roster.Diff",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterDiffTest::RunTest(const FString& Parameters)
{
	uint16 OldClasses[FRTSNetSquadSlotId::MaxSlots] = {};
	uint16 NewClasses[FRTSNetSquadSlotId::MaxSlots] = {};
	// Slots 0 to 3 before; slot 1 dies, slot 4 joins, slot 3 holds another class afterwards.
	OldClasses[3] = 2;
	NewClasses[3] = 5;
	const FRTSNetRosterDiff Diff = FRTSNetRosterDiff::Make(0x0F, OldClasses, 0x1D, NewClasses);
	TestEqual(TEXT("added: the new slot and the slot whose class changed"), Diff.AddedMask, 0x18u);
	TestEqual(TEXT("removed: the dead slot and the slot whose class changed"), Diff.RemovedMask, 0x0Au);
	const FRTSNetRosterDiff Same = FRTSNetRosterDiff::Make(0x1D, NewClasses, 0x1D, NewClasses);
	TestTrue(TEXT("the same state twice changes nothing"), Same.AddedMask == 0 && Same.RemovedMask == 0);
	const FRTSNetRosterDiff Emptied = FRTSNetRosterDiff::Make(0x1D, NewClasses, 0, NewClasses);
	TestTrue(TEXT("an emptied squad loses every slot"), Emptied.AddedMask == 0 && Emptied.RemovedMask == 0x1Du);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterHostToClientTest, "RTS.Net.State.Roster.HostToClient",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterHostToClientTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	FRTSNetHostRoster Host;
	FRTSNetClientRoster Client;
	TArray<FRTSNetRosterChange> Changes;
	TArray<uint8> Message;
	TestFalse(TEXT("an empty roster owes nothing"), Host.GetHasUnsent() || Host.BuildMessage(Message, 0.0));

	const uint32 MapSquad = Host.AddSquad(MakeMapKey(TEXT("Squad_A")), 1, 0.0);
	const uint32 SpawnedSquad = Host.AddSquad(MakeNetKey(4242), 2, 0.0);
	TestTrue(TEXT("squads get the ids 1 and 2"), MapSquad == 1 && SpawnedSquad == 2);
	TestEqual(TEXT("a squad the client could not find gets no id"), Host.AddSquad(MakeNetKey(0), 1, 0.0), 0u);
	uint8 Slot = 0xFF;
	for (uint8 Expected = 0; Expected < 3; ++Expected)
	{
		TestTrue(TEXT("a soldier gets the next slot"),
		         Host.TryAddSoldier(MapSquad, Expected == 2 ? GunnerPath : RiflemanPath, 0.0, Slot) && Slot == Expected);
	}
	TestTrue(TEXT("a soldier of the second squad starts at slot 0"),
	         Host.TryAddSoldier(SpawnedSquad, GunnerPath, 0.0, Slot) && Slot == 0);
	TestFalse(TEXT("no soldier joins a squad the roster does not hold"), Host.TryAddSoldier(77, RiflemanPath, 0.0, Slot));
	TestFalse(TEXT("a slot counts as unsent before its message"), Host.GetIsSlotSent(MapSquad, 0));
	TestEqual(TEXT("one message tells it all"), SendAll(Host, Client, Changes, 1.0), 1);
	TestTrue(TEXT("a slot counts as sent after its message"),
	         Host.GetIsSlotSent(MapSquad, 0) && Host.GetIsSlotSent(MapSquad, 2) && Host.GetIsSlotSent(SpawnedSquad, 0));
	TestFalse(TEXT("nothing is owed after it"), Host.GetHasUnsent());
	TestTrue(TEXT("the client was told of two squads and four slots"),
	         Changes.Num() == 6 && CountChanges(Changes, FRTSNetRosterChange::EKind::SquadAdded) == 2
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::SlotAdded) == 4);
	const FRTSNetRosterSquadState* const ClientMapSquad = Client.FindSquad(MapSquad);
	const FRTSNetRosterSquadState* const ClientSpawnedSquad = Client.FindSquad(SpawnedSquad);
	TestTrue(TEXT("the client knows how to find both squads"), ClientMapSquad != nullptr && ClientSpawnedSquad != nullptr
	         && ClientMapSquad->Key.bIsMapName && ClientMapSquad->Key.MapName == TEXT("Squad_A")
	         && ClientMapSquad->OwningPlayer == 1 && not ClientSpawnedSquad->Key.bIsMapName
	         && ClientSpawnedSquad->Key.NetId == 4242 && ClientSpawnedSquad->OwningPlayer == 2);
	const FString* const GunnerOnClient = ClientMapSquad != nullptr ? Client.FindClassPath(ClientMapSquad->ClassOfSlot[2]) : nullptr;
	TestTrue(TEXT("the client knows the class of a slot"), GunnerOnClient != nullptr && *GunnerOnClient == GunnerPath);
	TestTrue(TEXT("a class index the host did not define has no path"), Client.FindClassPath(2) == nullptr);

	// A death and a reinforcement: the dead soldier's slot goes, the new soldier gets a number never used.
	Changes.Reset();
	Host.RemoveSoldier(MapSquad, 1, 5.0);
	TestFalse(TEXT("a dead soldier's slot is not sent any more"), Host.GetIsSlotSent(MapSquad, 1));
	TestTrue(TEXT("the reinforcement gets slot 3"), Host.TryAddSoldier(MapSquad, RiflemanPath, 5.0, Slot) && Slot == 3);
	TestFalse(TEXT("the reinforcement's movement waits for its message"), Host.GetIsSlotSent(MapSquad, 3));
	TestTrue(TEXT("the change is owed"), Host.GetHasUnsent() && Host.BuildMessage(Message, 5.0));
	// The squad's whole slot list without identity: version, record kind, id, flags, two masks, three classes.
	TestEqual(TEXT("a death and a reinforcement cost nine bytes"), Message.Num(), 9);
	TestTrue(TEXT("the client takes the change"), Client.ApplyMessage(Message.GetData(), Message.Num(), Changes));
	TestTrue(TEXT("the client removes slot 1, then adds slot 3"), Changes.Num() == 2
	         && Changes[0].Kind == FRTSNetRosterChange::EKind::SlotRemoved && Changes[0].Slot == 1
	         && Changes[1].Kind == FRTSNetRosterChange::EKind::SlotAdded && Changes[1].Slot == 3
	         && Changes[1].SquadId == MapSquad);
	TestTrue(TEXT("the client's slots are the host's"), Client.GetHasSlot(MapSquad, 0) && not Client.GetHasSlot(MapSquad, 1)
	         && Client.GetHasSlot(MapSquad, 3) && Host.GetLiveMask(MapSquad) == 0xDu);
	// The same message again, as if a state was repeated: nothing changes.
	Changes.Reset();
	TestTrue(TEXT("a repeated state changes nothing"),
	         Client.ApplyMessage(Message.GetData(), Message.Num(), Changes) && Changes.Num() == 0);
	TArray<uint8> Garbled = Message;
	Garbled.Add(0x09);
	TestFalse(TEXT("a message that cannot be read changes nothing"),
	          Client.ApplyMessage(Garbled.GetData(), Garbled.Num(), Changes) || Changes.Num() != 0);

	// The squad is destroyed: its slots go, then the squad; its id rests before it names another squad.
	Host.RemoveSquad(MapSquad, 20.0);
	TestEqual(TEXT("a new squad does not get the id of one whose removal is not sent"),
	          Host.AddSquad(MakeMapKey(TEXT("Squad_B")), 1, 500.0), 3u);
	TestEqual(TEXT("the removal and the new squad go out"), SendAll(Host, Client, Changes, 21.0), 1);
	TestTrue(TEXT("the client drops the squad's three slots and the squad"),
	         CountChanges(Changes, FRTSNetRosterChange::EKind::SlotRemoved) == 3
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::SquadRemoved) == 1 && Client.FindSquad(MapSquad) == nullptr
	         && Client.FindSquad(3) != nullptr);
	TestEqual(TEXT("the id rests after its removal was sent"),
	          Host.AddSquad(MakeMapKey(TEXT("Squad_C")), 1, 21.0 + FRTSNetRosterSlots::ReuseWaitSeconds - 0.01), 4u);
	TestEqual(TEXT("and names a new squad after the wait"),
	          Host.AddSquad(MakeMapKey(TEXT("Squad_D")), 1, 21.0 + FRTSNetRosterSlots::ReuseWaitSeconds), MapSquad);
	// A squad the client never heard of needs no removal.
	const uint32 ShortLived = Host.AddSquad(MakeNetKey(99), 1, 40.0);
	SendAll(Host, Client, Changes, 41.0);
	const int64 RemovalsBefore = Host.GetStats().RemovedRecords;
	const uint32 NeverSent = Host.AddSquad(MakeNetKey(100), 1, 42.0);
	Host.RemoveSquad(NeverSent, 43.0);
	TestFalse(TEXT("a squad that came and went between two messages is never sent"), Host.GetHasUnsent());
	Host.RemoveSquad(ShortLived, 44.0);
	TestTrue(TEXT("a squad the client knows is removed with a record"),
	         SendAll(Host, Client, Changes, 45.0) == 1 && Host.GetStats().RemovedRecords == RemovalsBefore + 1
	         && Client.FindSquad(ShortLived) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterManySquadsTest, "RTS.Net.State.Roster.ManySquadsAndSlotReuse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterManySquadsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	constexpr int32 NumSquads = 60;
	constexpr int32 SmallMessageBytes = 64;
	FRTSNetHostRoster Host;
	FRTSNetClientRoster Client;
	TArray<FRTSNetRosterChange> Changes;
	uint8 Slot = 0;
	// A join: every squad of the match at once, in messages far smaller than the real ones.
	for (int32 SquadIndex = 0; SquadIndex < NumSquads; ++SquadIndex)
	{
		const uint32 SquadId = Host.AddSquad(MakeNetKey(1000 + SquadIndex), static_cast<uint8>(1 + SquadIndex % 2), 0.0);
		for (int32 SoldierIndex = 0; SoldierIndex < 1 + SquadIndex % 7; ++SoldierIndex)
		{
			Host.TryAddSoldier(SquadId, (SquadIndex + SoldierIndex) % 3 == 0 ? GunnerPath : RiflemanPath, 0.0, Slot);
		}
	}
	const int32 NumMessages = SendAll(Host, Client, Changes, 1.0, SmallMessageBytes);
	TestTrue(TEXT("a join takes several small messages, none over the limit and each readable"), NumMessages > 10);
	TestFalse(TEXT("nothing is owed after them"), Host.GetHasUnsent());
	TestEqual(TEXT("the client holds every squad"), Client.GetSquads().Num(), NumSquads);
	bool bIsSame = true;
	for (const TPair<uint32, FRTSNetRosterSquadState>& SquadOfId : Client.GetSquads())
	{
		const uint32 LiveMask = SquadOfId.Value.LiveMask;
		bIsSame = bIsSame && LiveMask == Host.GetLiveMask(SquadOfId.Key) && LiveMask != 0;
		// A class the client was not told the path of would be a record sent before its class.
		bIsSame = bIsSame && Client.FindClassPath(SquadOfId.Value.ClassOfSlot[0]) != nullptr;
	}
	TestTrue(TEXT("with the host's slots, and every class defined"), bIsSame && Client.GetNumClasses() == 2);
	TArray<uint8> TooSmall;
	Host.AddSquad(MakeNetKey(5000), 1, 2.0);
	TestFalse(TEXT("a message smaller than its first record sends nothing"), Host.BuildMessage(TooSmall, 2.0, 3));
	TestTrue(TEXT("and the record is still owed"), Host.GetHasUnsent() && TooSmall.Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterSlotReuseTest, "RTS.Net.State.Roster.SlotReuseWaitsForTheClient",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterSlotReuseTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	FRTSNetHostRoster Host;
	FRTSNetClientRoster Client;
	TArray<FRTSNetRosterChange> Changes;
	const uint32 SquadId = Host.AddSquad(MakeMapKey(TEXT("Squad_A")), 1, 0.0);
	uint8 Slot = 0;
	for (int32 SoldierIndex = 0; SoldierIndex < FRTSNetSquadSlotId::MaxSlots; ++SoldierIndex)
	{
		Host.TryAddSoldier(SquadId, RiflemanPath, 0.0, Slot);
	}
	SendAll(Host, Client, Changes, 1.0);
	TestFalse(TEXT("a squad of 32 has no slot for another soldier"), Host.TryAddSoldier(SquadId, RiflemanPath, 2.0, Slot));
	TestEqual(TEXT("a soldier without a slot is counted"), Host.GetStats().SoldiersRefused, static_cast<int64>(1));

	// Slot 5 dies. Long after, a new soldier still gets no slot: the client was not told that the old one left,
	// and movement sent for slot 5 would move the old soldier's puppet.
	Host.RemoveSoldier(SquadId, 5, 3.0);
	TestFalse(TEXT("a slot the client still holds is not handed out"), Host.TryAddSoldier(SquadId, GunnerPath, 100.0, Slot));
	Changes.Reset();
	SendAll(Host, Client, Changes, 100.0);
	TestTrue(TEXT("the client lets slot 5 go"), Changes.Num() == 1 && Changes[0].Kind == FRTSNetRosterChange::EKind::SlotRemoved
	         && Changes[0].Slot == 5 && not Client.GetHasSlot(SquadId, 5));
	TestTrue(TEXT("then the slot is handed out"), Host.TryAddSoldier(SquadId, GunnerPath, 100.0, Slot) && Slot == 5);
	TestFalse(TEXT("and counts as unsent until its message"), Host.GetIsSlotSent(SquadId, 5));
	Changes.Reset();
	SendAll(Host, Client, Changes, 101.0);
	const FRTSNetRosterSquadState* const ClientSquad = Client.FindSquad(SquadId);
	const FString* const ClassOfFive = ClientSquad != nullptr ? Client.FindClassPath(ClientSquad->ClassOfSlot[5]) : nullptr;
	TestTrue(TEXT("the client adds the new soldier of slot 5 with its own class"), Changes.Num() == 1
	         && Changes[0].Kind == FRTSNetRosterChange::EKind::SlotAdded && Changes[0].Slot == 5 && ClassOfFive != nullptr
	         && *ClassOfFive == GunnerPath && Host.GetIsSlotSent(SquadId, 5));
	TestEqual(TEXT("one slot was used twice"), Host.GetStats().SlotsReused, static_cast<int64>(1));

	// A slot freed a moment ago rests, sent or not.
	Host.RemoveSoldier(SquadId, 7, 200.0);
	SendAll(Host, Client, Changes, 200.0);
	TestFalse(TEXT("a slot freed a moment ago rests"),
	          Host.TryAddSoldier(SquadId, RiflemanPath, 200.0 + FRTSNetRosterSlots::ReuseWaitSeconds - 0.01, Slot));
	TestTrue(TEXT("and is handed out after the wait"),
	         Host.TryAddSoldier(SquadId, RiflemanPath, 200.0 + FRTSNetRosterSlots::ReuseWaitSeconds, Slot) && Slot == 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSoldierEntryRoutingTest, "RTS.Net.State.SoldierEntry.Routing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSoldierEntryRoutingTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSquadRosterTestsPrivate;
	FRTSWirePositionGrid Grid;
	TestTrue(TEXT("the default wire values give a grid"), FRTSNetWireSetup().MakeGrid(Grid));

	// The entry of a soldier is the entry of a vehicle with a squad and slot as its id.
	FRTSMovePrediction Known;
	Known.Sequence = 0x1234;
	Known.Epoch = 5;
	Known.bIsTeleport = true;
	FRTSMoveKeyframe KnownKeyframe;
	KnownKeyframe.TimeSeconds = 12.345;
	KnownKeyframe.Position = FVector(100.0, -200.0, 40.0);
	KnownKeyframe.YawDegrees = 90.f;
	Known.AddKeyframe(KnownKeyframe);
	TArray<uint8> KnownBytes;
	TestTrue(TEXT("the known soldier entry is written"),
	         AppendEntry(KnownBytes, MakeSlotId(3, 5).ToUnitId(), Known, Grid, KnownSoldierEntryStampMs));
	TestEqual(TEXT("the known soldier entry's bytes"), ToHex(KnownBytes.GetData(), KnownBytes.Num()),
	          FString(KnownSoldierEntryHex));
	// A batch of soldier entries: the header, the byte of its roster generation, the entries.
	constexpr uint32 KnownGeneration = 298;
	FRTSNetMoveBatchWriter Writer;
	TestFalse(TEXT("no generation before the batch began"), Writer.TryAppendRosterGeneration(1));
	Writer.Begin(0x07, KnownSoldierEntryStampMs, 0x0102, ERTSNetBatchEntryKind::SquadSlotPrediction);
	TestTrue(TEXT("the generation and the entry are written"),
	         Writer.TryAppendRosterGeneration(FRTSNetRosterGeneration::ToWire(KnownGeneration))
	         && Writer.TryAppendEntry(KnownBytes.GetData(), KnownBytes.Num()));
	TestFalse(TEXT("no generation after an entry"), Writer.TryAppendRosterGeneration(1));
	TestEqual(TEXT("the known soldier batch's bytes"), ToHex(Writer.GetPayload().GetData(), Writer.GetPayload().Num()),
	          ToHex(KnownSoldierBatch, UE_ARRAY_COUNT(KnownSoldierBatch)));
	TestEqual(TEXT("the reader at generation 300 takes the byte for 298"),
	          FRTSNetRosterGeneration::FromWire(KnownSoldierBatch[FRTSNetMoveBatch::HeaderBytes], 300), 298ll);
	TestEqual(TEXT("the reader at generation 250 takes it for 298 too: ahead"),
	          FRTSNetRosterGeneration::FromWire(KnownSoldierBatch[FRTSNetMoveBatch::HeaderBytes], 250), 298ll);
	TestEqual(TEXT("a reader that has no message yet takes byte 2 for generation 2"),
	          FRTSNetRosterGeneration::FromWire(2, 0), 2ll);
	TestEqual(TEXT("a reader at generation 1 takes byte 255 for the one before its first"),
	          FRTSNetRosterGeneration::FromWire(255, 1), -1ll);

	constexpr uint32 StampMs = 5000;
	constexpr double StampSeconds = 5.0;
	FRTSNetClientSoldierTable Table;
	TestTrue(TEXT("two soldiers of squad 1 are held"), Table.AddSoldier(MakeSlotId(1, 0), 0) && Table.AddSoldier(MakeSlotId(1, 1), 0));
	TestFalse(TEXT("a slot is held once"), Table.AddSoldier(MakeSlotId(1, 1), 0));
	TestFalse(TEXT("squad zero is never held"), Table.AddSoldier(MakeSlotId(0, 1), 0));

	// One batch: slot 0 and slot 1 of squad 1, and slot 0 of squad 2, whose roster message has not arrived.
	TArray<uint8> Batch;
	bool bWritten = AppendEntry(Batch, MakeSlotId(1, 0).ToUnitId(), MakeStanding(StampSeconds, 100.0, 0), Grid, StampMs);
	bWritten = AppendEntry(Batch, MakeSlotId(2, 0).ToUnitId(), MakeStanding(StampSeconds, 900.0, 0), Grid, StampMs) && bWritten;
	bWritten = AppendEntry(Batch, MakeSlotId(1, 1).ToUnitId(), MakeStanding(StampSeconds, 300.0, 0), Grid, StampMs) && bWritten;
	TestTrue(TEXT("three entries are written"), bWritten);
	TestFalse(TEXT("a batch with an entry for an unknown slot is not acknowledged"),
	          Table.ReadMoveBatch(Batch.GetData(), Batch.Num(), 3, Grid, StampMs, false, 0.0));
	const FRTSMoveSample SlotZero = Table.GetSoldier(Table.FindIndex(MakeSlotId(1, 0))).Timeline.Evaluate(StampSeconds);
	const FRTSMoveSample SlotOne = Table.GetSoldier(Table.FindIndex(MakeSlotId(1, 1))).Timeline.Evaluate(StampSeconds);
	TestTrue(TEXT("each known slot got its own entry, the one after the unknown slot too"),
	         SlotZero.bIsValid && SlotZero.Position.X == 100.0 && SlotOne.bIsValid && SlotOne.Position.X == 300.0);
	TestTrue(TEXT("the unknown slot was kept nowhere"), Table.Num() == 2 && Table.GetStats().EntriesForUnknownSlot == 1
	         && Table.GetStats().BatchesWithUnknownSlot == 1 && Table.GetStats().BatchesRead == 0);
	TestTrue(TEXT("a first prediction is jumped to"), Table.GetSoldier(0).bHasJumpPending);

	// The roster message arrives; the host sends the batch's soldiers again.
	TestTrue(TEXT("squad 2 slot 0 is held now"), Table.AddSoldier(MakeSlotId(2, 0), 1));
	TArray<uint8> Resent;
	bWritten = AppendEntry(Resent, MakeSlotId(1, 0).ToUnitId(), MakeStanding(StampSeconds, 100.0, 1), Grid, StampMs);
	bWritten = AppendEntry(Resent, MakeSlotId(2, 0).ToUnitId(), MakeStanding(StampSeconds, 900.0, 1), Grid, StampMs) && bWritten;
	TestTrue(TEXT("a batch whose slots are all held is acknowledged"),
	         bWritten && Table.ReadMoveBatch(Resent.GetData(), Resent.Num(), 2, Grid, StampMs, true, StampSeconds));
	const FRTSMoveSample OtherSquad = Table.GetSoldier(Table.FindIndex(MakeSlotId(2, 0))).Timeline.Evaluate(StampSeconds);
	TestTrue(TEXT("slot 0 of squad 2 is not slot 0 of squad 1"), OtherSquad.bIsValid && OtherSquad.Position.X == 900.0);
	TestTrue(TEXT("the same batch twice is still acknowledged: stale is not broken"),
	         Table.ReadMoveBatch(Resent.GetData(), Resent.Num(), 2, Grid, StampMs, true, StampSeconds)
	         && Table.GetStats().PredictionsStale == 2);

	// A vehicle's id in a soldier batch names no slot.
	TArray<uint8> NoSlot;
	FRTSNetUnitId VehicleId;
	VehicleId.Value = 7;
	AppendEntry(NoSlot, VehicleId, MakeStanding(StampSeconds, 0.0, 0), Grid, StampMs);
	TestFalse(TEXT("an id that is no squad and slot is not acknowledged"),
	          Table.ReadMoveBatch(NoSlot.GetData(), NoSlot.Num(), 1, Grid, StampMs, true, StampSeconds));

	// Bytes that end inside an entry, more entries than there are, no grid.
	const int64 UnreadableBefore = Table.GetStats().BatchesUnreadable;
	TestFalse(TEXT("a batch cut short is refused"),
	          Table.ReadMoveBatch(Resent.GetData(), Resent.Num() - 1, 2, Grid, StampMs, true, StampSeconds));
	TestFalse(TEXT("a batch that claims more entries than it has is refused"),
	          Table.ReadMoveBatch(Resent.GetData(), Resent.Num(), 3, Grid, StampMs, true, StampSeconds));
	TestFalse(TEXT("without a wire grid nothing is read"),
	          Table.ReadMoveBatch(Resent.GetData(), Resent.Num(), 2, FRTSWirePositionGrid(), StampMs, true, StampSeconds));
	TestEqual(TEXT("three batches were unreadable"), Table.GetStats().BatchesUnreadable, UnreadableBefore + 3);

	// The soldier of slot 0 dies: its slot leaves, the others stay findable, and late movement for it is not kept.
	TestTrue(TEXT("a slot that leaves the roster is dropped"), Table.RemoveSoldier(MakeSlotId(1, 0)) && Table.Num() == 2);
	TestFalse(TEXT("only once"), Table.RemoveSoldier(MakeSlotId(1, 0)));
	TestTrue(TEXT("the others are still found"), Table.FindIndex(MakeSlotId(1, 0)) == INDEX_NONE
	         && Table.FindIndex(MakeSlotId(1, 1)) != INDEX_NONE && Table.FindIndex(MakeSlotId(2, 0)) != INDEX_NONE
	         && Table.GetSoldier(Table.FindIndex(MakeSlotId(2, 0))).SlotId.SquadId == 2);
	TestFalse(TEXT("movement for a slot that left is not acknowledged"),
	          Table.ReadMoveBatch(Batch.GetData(), Batch.Num(), 3, Grid, StampMs, true, StampSeconds));
	TestEqual(TEXT("and creates no soldier"), Table.Num(), 2);
	Table.ResetTimelines();
	TestTrue(TEXT("a new time base empties the timelines and keeps the soldiers"),
	         Table.Num() == 2 && Table.GetSoldier(0).Timeline.GetIsEmpty() && Table.GetSoldier(1).Timeline.GetIsEmpty());
	return true;
}

#endif
