// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetPoolSlots.h"
#include "Misc/AutomationTest.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSNetWorldRecordsTestsPrivate
{
	// From Tools/Multiplayer/world_records_model.py, which builds them from the format description alone.
	const uint8 KnownDeathMessage[] = {0x07, 0x06, 0x85, 0x01};
	const uint8 KnownObjectMessage[] = {0x07, 0x05, 0x8F, 0x03, 0x02, 0x34, 0x12, 0x02, 0x07, 0x08};
	const uint8 KnownPoolMessage[] = {0x07, 0x04, 0x02, 0x2F, 0x4C, 0x01, 0x50, 0x82, 0x01, 0x02, 0x2A, 0xE7, 0x07};
	const uint8 KnownWorldMessage[] = {0x07, 0x01, 0x17, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x54, 0x61, 0x6E, 0x6B, 0x2E, 0x54, 0x61, 0x6E, 0x6B, 0x5F, 0x43, 0x02, 0x00, 0x0F, 0x52, 0x75, 0x73, 0x5F, 0x42, 0x58, 0x50, 0x5F, 0x50, 0x69, 0x74, 0x5F, 0x43, 0x5F, 0x34, 0x01, 0x19, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x55, 0x6E, 0x69, 0x74, 0x73, 0x2F, 0x53, 0x71, 0x75, 0x61, 0x64, 0x2E, 0x53, 0x71, 0x75, 0x61, 0x64, 0x5F, 0x43};
	const uint8 KnownLongPathMessage[] = {0x07, 0x01, 0xC8, 0x01, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61, 0x61};
	const uint8 KnownUmlautNameMessage[] = {0x07, 0x02, 0x00, 0x09, 0x54, 0x72, 0xC3, 0xA4, 0x67, 0x65, 0x72, 0x5F, 0x32};
	const uint8 KnownTwoLevelsMessage[] = {0x07, 0x02, 0x10, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x4D, 0x61, 0x70, 0x73, 0x2F, 0x53, 0x75, 0x62, 0x5F, 0x41, 0x0F, 0x52, 0x75, 0x73, 0x5F, 0x42, 0x58, 0x50, 0x5F, 0x50, 0x69, 0x74, 0x5F, 0x43, 0x5F, 0x34, 0x02, 0x10, 0x2F, 0x47, 0x61, 0x6D, 0x65, 0x2F, 0x4D, 0x61, 0x70, 0x73, 0x2F, 0x53, 0x75, 0x62, 0x5F, 0x42, 0x0F, 0x52, 0x75, 0x73, 0x5F, 0x42, 0x58, 0x50, 0x5F, 0x50, 0x69, 0x74, 0x5F, 0x43, 0x5F, 0x34};
	const TCHAR* const SubLevelA = TEXT("/Game/Maps/Sub_A");
	const TCHAR* const SubLevelB = TEXT("/Game/Maps/Sub_B");
	const TCHAR* const TankPath = TEXT("/Game/Units/Tank.Tank_C");
	const TCHAR* const SquadPath = TEXT("/Game/Units/Squad.Squad_C");
	const TCHAR* const PitName = TEXT("Rus_BXP_Pit_C_4");
	const TCHAR* const UmlautName = TEXT("Tr\u00E4ger_2");

	bool GetIsSameBytes(const TArray<uint8>& Bytes, const uint8* Known, const int32 NumKnown)
	{
		return Bytes.Num() == NumKnown && FMemory::Memcmp(Bytes.GetData(), Known, NumKnown) == 0;
	}

	FString MakeLongPath()
	{
		FString Path = TEXT("/Game/");
		for (int32 Index = 0; Index < 194; ++Index)
		{
			Path.AppendChar(TEXT('a'));
		}
		return Path;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPoolSnapshotTest, "RTS.Net.State.Pools.LateJoin",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPoolSnapshotTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetWorldRecordsTestsPrivate;
	FRTSNetMapActorKey Key;
	Key.LevelPackage = TEXT("/L");
	Key.ActorName = TEXT("P");
	FRTSNetPoolSlots Pools;
	FRTSNetPoolSlot Slot;
	Slot.Index = 130;
	Slot.Generation = 2;
	Slot.Amount = 80;
	Pools.Note(Key, Slot, 4.5);
	FRTSNetHostWorldRecords Live;
	Live.CollectPools(Pools, 0.0, 5.0);
	TArray<uint8> Bytes;
	TestTrue(TEXT("first snapshot"), Live.BuildMessage(Bytes));
	Slot.Amount = 41;
	Pools.Note(Key, Slot, 4.5);
	Live.CollectPools(Pools, 1.0, 6.0);
	TestTrue(TEXT("partial harvest"), Live.BuildMessage(Bytes));
	Pools.Note(Key, Slot, 4.5);
	Live.CollectPools(Pools, 2.0, 7.0);
	TestFalse(TEXT("no repeated amount"), Live.GetHasUnsent());

	FRTSNetHostWorldRecords Joining;
	Joining.CollectPools(Pools, 2.0, 7.0);
	TestFalse(TEXT("too small a budget"), Joining.BuildMessage(Bytes, UE_ARRAY_COUNT(KnownPoolMessage) - 1));
	TestTrue(TEXT("retry"), Joining.BuildMessage(Bytes));
	TestTrue(TEXT("only the latest snapshot"), GetIsSameBytes(Bytes, KnownPoolMessage, UE_ARRAY_COUNT(KnownPoolMessage)));
	TArray<FRTSNetWorldRecord> Records;
	if (not FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Records) || Records.Num() != 1)
	{
		return false;
	}
	TestEqual(TEXT("start before first connection"), Records[0].Slot.StartMs, int64(-500));
	TestEqual(TEXT("partial"), Records[0].Slot.Amount, 41);
	TestEqual(TEXT("generation"), Records[0].Slot.Generation, 2);
	TestEqual(TEXT("index"), Records[0].Slot.Index, 130);
	TestEqual(TEXT("actor"), Records[0].Text, Key.ActorName);
	FRTSNetWorldRecord Object;
	Object.Address = (99 << 2) | 3;
	Object.Facet = 2;
	Object.Version = 0x1234;
	Object.Body = {7, 8};
	Joining.ExpectDeath((33 << 2) | 1);
	TestTrue(TEXT("departure marker"), Joining.BuildMessage(Bytes)
		&& GetIsSameBytes(Bytes, KnownDeathMessage, UE_ARRAY_COUNT(KnownDeathMessage)));
	Joining.AddObjectState(Object);
	TArray<uint8> Encoded;
	TestTrue(TEXT("object state"), Joining.BuildMessage(Encoded));
	TestTrue(TEXT("object bytes"), GetIsSameBytes(Encoded, KnownObjectMessage, UE_ARRAY_COUNT(KnownObjectMessage)));
	TArray<FRTSNetWorldRecord> Objects;
	TestTrue(TEXT("object round trip"), FRTSNetWorldRecordWire::TryRead(Encoded.GetData(), Encoded.Num(), Objects)
		&& Objects.Num() == 1 && Objects[0].Body == Object.Body && Objects[0].Version == Object.Version);
	for (int32 Cut = 2; Cut < Encoded.Num(); ++Cut)
	{
		TestFalse(TEXT("partial facet"), FRTSNetWorldRecordWire::TryRead(Encoded.GetData(), Cut, Objects));
	}
	TestEqual(TEXT("level"), Records[0].LevelPackage, Key.LevelPackage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPoolEmptyTest, "RTS.Net.State.Pools.EmptyAndDestroyed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPoolEmptyTest::RunTest(const FString& Parameters)
{
	FRTSNetMapActorKey Key;
	Key.ActorName = TEXT("Pool");
	FRTSNetPoolSlots Pools;
	FRTSNetPoolSlot Slot;
	Pools.Note(Key, Slot, 0.0);
	Slot.Index = 1;
	Slot.Amount = FRTSNetPoolSlot::Destroyed;
	Pools.Note(Key, Slot, 0.0);
	FRTSNetHostWorldRecords Joining;
	Joining.CollectPools(Pools, 8.0, 10.0);
	TArray<uint8> Bytes;
	TArray<FRTSNetWorldRecord> Records;
	if (not Joining.BuildMessage(Bytes) || not FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Records)
		|| Records.Num() != 2)
	{
		return false;
	}
	TestTrue(TEXT("two independent slots"), Records[0].Slot.Index != Records[1].Slot.Index);
	for (const FRTSNetWorldRecord& Record : Records)
	{
		TestEqual(TEXT("standing stump versus gone"), Record.Slot.Amount,
			Record.Slot.Index == 0 ? 0 : FRTSNetPoolSlot::Destroyed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetPoolReaderTest, "RTS.Net.State.Pools.Reader",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetPoolReaderTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetWorldRecordsTestsPrivate;
	TArray<FRTSNetWorldRecord> Records;
	for (int32 Length = 2; Length < UE_ARRAY_COUNT(KnownPoolMessage); ++Length)
	{
		TestFalse(TEXT("cut inside slot"), FRTSNetWorldRecordWire::TryRead(KnownPoolMessage, Length, Records));
	}
	TArray<uint8> Invalid(KnownPoolMessage, UE_ARRAY_COUNT(KnownPoolMessage));
	constexpr int32 ActorOffset = 6;
	Invalid[ActorOffset] = 0;
	TestFalse(TEXT("embedded null"), FRTSNetWorldRecordWire::TryRead(Invalid.GetData(), Invalid.Num(), Records));
	Invalid[ActorOffset] = KnownPoolMessage[ActorOffset];
	constexpr int32 GenerationOffset = 9;
	Invalid[GenerationOffset] = 0;
	TestFalse(TEXT("initial crystal cannot have a start"), FRTSNetWorldRecordWire::TryRead(Invalid.GetData(), Invalid.Num(), Records));
	constexpr int32 IndexOffset = 7;
	Invalid[IndexOffset + 1] = 0;
	Invalid[GenerationOffset] = 2;
	TestFalse(TEXT("overlong index"), FRTSNetWorldRecordWire::TryRead(Invalid.GetData(), Invalid.Num(), Records));
	Invalid[IndexOffset + 1] = 0xff;
	Invalid[GenerationOffset] = 0x7f;
	TestFalse(TEXT("oversized index"), FRTSNetWorldRecordWire::TryRead(Invalid.GetData(), Invalid.Num(), Records));
	TestTrue(TEXT("no partial output"), Records.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetWorldRecordWireTest, "RTS.Net.State.WorldRecords.Wire",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetWorldRecordWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetWorldRecordsTestsPrivate;
	TArray<uint8> Message;
	FRTSNetWorldRecordWire::Begin(Message);
	const bool bAllAppended = FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::ClassInUse, TankPath)
		&& FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::MapActorRemoved, PitName)
		&& FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::ClassInUse, SquadPath);
	TestTrue(TEXT("three records fit a message"), bAllAppended);
	TestTrue(TEXT("the message is the known bytes"),
	         GetIsSameBytes(Message, KnownWorldMessage, UE_ARRAY_COUNT(KnownWorldMessage)));

	TArray<FRTSNetWorldRecord> Records;
	TestTrue(TEXT("the known message is read"),
	         FRTSNetWorldRecordWire::TryRead(KnownWorldMessage, UE_ARRAY_COUNT(KnownWorldMessage), Records));
	const bool bIsAsWritten = Records.Num() == 3
		&& Records[0].Kind == ERTSNetWorldRecordKind::ClassInUse && Records[0].Text == TankPath
		&& Records[1].Kind == ERTSNetWorldRecordKind::MapActorRemoved && Records[1].Text == PitName
		&& Records[2].Kind == ERTSNetWorldRecordKind::ClassInUse && Records[2].Text == SquadPath;
	TestTrue(TEXT("the records are the ones written, in their order"), bIsAsWritten);

	FRTSNetWorldRecordWire::Begin(Message);
	TestTrue(TEXT("a path of 200 bytes is written"),
	         FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::ClassInUse, MakeLongPath()));
	TestTrue(TEXT("its length takes two bytes"),
	         GetIsSameBytes(Message, KnownLongPathMessage, UE_ARRAY_COUNT(KnownLongPathMessage)));

	FRTSNetWorldRecordWire::Begin(Message);
	TestTrue(TEXT("a name outside ASCII is written"),
	         FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::MapActorRemoved, UmlautName));
	TestTrue(TEXT("its length counts bytes of UTF-8"),
	         GetIsSameBytes(Message, KnownUmlautNameMessage, UE_ARRAY_COUNT(KnownUmlautNameMessage)));
	TestTrue(TEXT("and it is read back as it was"),
	         FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records) && Records.Num() == 1
	         && Records[0].Text == UmlautName);

	// A message of the version byte alone holds no record and is still a message.
	FRTSNetWorldRecordWire::Begin(Message);
	TestTrue(TEXT("an empty message is read"),
	         FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records) && Records.Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetWorldRecordWireRefusalsTest, "RTS.Net.State.WorldRecords.WireRefusals",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetWorldRecordWireRefusalsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetWorldRecordsTestsPrivate;
	TArray<FRTSNetWorldRecord> Records;
	TestFalse(TEXT("no bytes are no message"), FRTSNetWorldRecordWire::TryRead(nullptr, 0, Records));
	// Every shorter piece of the known message that ends inside a record is refused whole. The cuts that fall
	// between two records (after the version byte, after the first and after the second record) are messages.
	const int32 NumKnown = UE_ARRAY_COUNT(KnownWorldMessage);
	const int32 FirstRecordEnd = 1 + 2 + 23;
	// Kind, the empty level, the length of the name, the name.
	const int32 SecondRecordEnd = FirstRecordEnd + 3 + 15;
	int32 NumWronglyRead = 0;
	for (int32 NumBytes = 1; NumBytes < NumKnown; ++NumBytes)
	{
		const bool bIsBetweenRecords = NumBytes == 1 || NumBytes == FirstRecordEnd || NumBytes == SecondRecordEnd;
		const bool bWasRead = FRTSNetWorldRecordWire::TryRead(KnownWorldMessage, NumBytes, Records);
		NumWronglyRead += bWasRead != bIsBetweenRecords ? 1 : 0;
		NumWronglyRead += not bWasRead && Records.Num() != 0 ? 1 : 0;
	}
	TestEqual(TEXT("a message cut inside a record is refused whole, one cut between records is read"), NumWronglyRead, 0);

	const uint8 KnownMissionMessage[] = {0x07, 0x07, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
	TestTrue(TEXT("snapshot mission record"),
		FRTSNetWorldRecordWire::TryRead(KnownMissionMessage, UE_ARRAY_COUNT(KnownMissionMessage), Records)
		&& Records.Num() == 1 && Records[0].Kind == ERTSNetWorldRecordKind::MissionState && Records[0].Body.Num() == 8);
	TArray<uint8> Bytes(KnownWorldMessage, NumKnown);
	Bytes[0] = static_cast<uint8>(FRTSNetWorldRecordWire::FormatVersion + 1);
	TestFalse(TEXT("another format version is refused"), FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Records));
	Bytes[0] = FRTSNetWorldRecordWire::FormatVersion;
	Bytes[1] = 0xFF;
	TestFalse(TEXT("an unknown record kind is refused"), FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Records));
	const uint8 EmptyText[] = {FRTSNetWorldRecordWire::FormatVersion, 0x02, 0x00, 0x00};
	TestFalse(TEXT("a record without text is refused"),
	          FRTSNetWorldRecordWire::TryRead(EmptyText, UE_ARRAY_COUNT(EmptyText), Records));
	// A name may be 255 bytes long: 256 is refused although the bytes would be there.
	TArray<uint8> TooLong;
	TooLong.Add(FRTSNetWorldRecordWire::FormatVersion);
	TooLong.Add(0x02);
	TooLong.Add(0x00);
	TooLong.Add(0x80);
	TooLong.Add(0x02);
	TooLong.AddZeroed(256);
	TestFalse(TEXT("a name longer than a record holds is refused"),
	          FRTSNetWorldRecordWire::TryRead(TooLong.GetData(), TooLong.Num(), Records));
	// A length that runs on without an end.
	const uint8 EndlessLength[] = {FRTSNetWorldRecordWire::FormatVersion, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	                               0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
	TestFalse(TEXT("a length without an end is refused"),
	          FRTSNetWorldRecordWire::TryRead(EndlessLength, UE_ARRAY_COUNT(EndlessLength), Records));

	TArray<uint8> Message;
	FRTSNetWorldRecordWire::Begin(Message);
	TestFalse(TEXT("an empty text is not written"),
	          FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::ClassInUse, FString()));
	TestFalse(TEXT("a record that does not fit the limit is not written"),
	          FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::ClassInUse, TankPath, 10));
	TestEqual(TEXT("and the message is as it was"), Message.Num(), 1);
	// A level name may be 400 bytes long.
	FString TooLongLevel = TEXT("/Game/");
	TooLongLevel.Append(MakeLongPath()).Append(MakeLongPath());
	TestFalse(TEXT("a level name longer than a record holds is not written"),
	          FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::MapActorRemoved, PitName,
	                                            FRTSNetWorldRecordWire::MaxMessageBytes, TooLongLevel));
	// What a client asks the loader for: a Blueprint class of the game's own content and nothing else.
	TestTrue(TEXT("a Blueprint class of the game is loadable"), FRTSNetWorldRecordWire::GetIsLoadableClassPath(TankPath));
	TestFalse(TEXT("a native class is not asked for"),
	          FRTSNetWorldRecordWire::GetIsLoadableClassPath(TEXT("/Script/Engine.Actor")));
	TestFalse(TEXT("nor an asset that is no class"),
	          FRTSNetWorldRecordWire::GetIsLoadableClassPath(TEXT("/Game/Units/Tank.Tank")));
	TestFalse(TEXT("nor a class of other content"),
	          FRTSNetWorldRecordWire::GetIsLoadableClassPath(TEXT("/Engine/Units/Tank.Tank_C")));
	TestFalse(TEXT("nor a path that only holds the root"),
	          FRTSNetWorldRecordWire::GetIsLoadableClassPath(TEXT("X/Game/Units/Tank.Tank_C")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHostWorldRecordsTest, "RTS.Net.State.WorldRecords.HostList",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHostWorldRecordsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetWorldRecordsTestsPrivate;
	FRTSNetHostWorldRecords Host;
	TArray<uint8> Message;
	TestFalse(TEXT("nothing is owed at first"), Host.GetHasUnsent() || Host.BuildMessage(Message));
	TestTrue(TEXT("a class is new once"), Host.AddClassInUse(TankPath) && not Host.AddClassInUse(TankPath));
	TestTrue(TEXT("a removed actor is new once"), Host.AddRemovedMapActor(PitName) && not Host.AddRemovedMapActor(PitName));
	TestTrue(TEXT("a second class"), Host.AddClassInUse(SquadPath));
	TestTrue(TEXT("the three are owed in one message"), Host.GetHasUnsent() && Host.BuildMessage(Message));
	TestTrue(TEXT("which is the known one"), GetIsSameBytes(Message, KnownWorldMessage, UE_ARRAY_COUNT(KnownWorldMessage)));
	TestFalse(TEXT("nothing is owed after it"), Host.GetHasUnsent() || Host.BuildMessage(Message));
	TestEqual(TEXT("a message that was not built is empty"), Message.Num(), 0);

	// The same name in two levels: both told, each once, and the persistent level's is a third actor.
	FRTSNetHostWorldRecords TwoLevels;
	TestTrue(TEXT("the same name in two levels is two actors"), TwoLevels.AddRemovedMapActor(PitName, SubLevelA)
	         && TwoLevels.AddRemovedMapActor(PitName, SubLevelB));
	TestFalse(TEXT("each is new once"), TwoLevels.AddRemovedMapActor(PitName, SubLevelA)
	          || TwoLevels.AddRemovedMapActor(PitName, SubLevelB));
	TestTrue(TEXT("both are owed in one message"), TwoLevels.BuildMessage(Message));
	TestTrue(TEXT("which is the known one"),
	         GetIsSameBytes(Message, KnownTwoLevelsMessage, UE_ARRAY_COUNT(KnownTwoLevelsMessage)));
	TArray<FRTSNetWorldRecord> LevelRecords;
	TestTrue(TEXT("both are read with their level"),
	         FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), LevelRecords) && LevelRecords.Num() == 2
	         && LevelRecords[0].Text == PitName && LevelRecords[0].LevelPackage == SubLevelA
	         && LevelRecords[1].Text == PitName && LevelRecords[1].LevelPackage == SubLevelB);
	TestTrue(TEXT("the same name in the persistent level is a third"), TwoLevels.AddRemovedMapActor(PitName)
	         && TwoLevels.GetNumRemovedMapActors() == 3);
	FRTSNetMapActorKey KeyA;
	KeyA.ActorName = PitName;
	KeyA.LevelPackage = SubLevelA;
	FRTSNetMapActorKey KeyB = KeyA;
	KeyB.LevelPackage = SubLevelB;
	TestTrue(TEXT("a key is its level and its name"), KeyA == KeyA && not (KeyA == KeyB));
	// A text that cannot be sent is refused once and never blocks what comes after it.
	TestFalse(TEXT("an empty class path is refused"), Host.AddClassInUse(FString()));
	TestFalse(TEXT("and owes nothing"), Host.GetHasUnsent());
	TestEqual(TEXT("it is counted"), Host.GetStats().RecordsRefused, static_cast<int64>(1));

	// More records than one message holds go out over several, each record once and in order.
	FRTSNetHostWorldRecords Large;
	constexpr int32 NumNames = 200;
	for (int32 Index = 0; Index < NumNames; ++Index)
	{
		Large.AddRemovedMapActor(FString::Printf(TEXT("Rus_BXP_ML20Pit_C_%d"), Index));
	}
	int32 NumMessages = 0;
	int32 NumRead = 0;
	bool bAllInOrder = true;
	TArray<FRTSNetWorldRecord> Records;
	while (Large.BuildMessage(Message) && NumMessages < NumNames)
	{
		++NumMessages;
		bAllInOrder = bAllInOrder && Message.Num() <= FRTSNetWorldRecordWire::MaxMessageBytes
			&& FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records);
		for (const FRTSNetWorldRecord& Record : Records)
		{
			bAllInOrder = bAllInOrder && Record.Text == FString::Printf(TEXT("Rus_BXP_ML20Pit_C_%d"), NumRead);
			++NumRead;
		}
	}
	TestTrue(TEXT("every message fits a packet and reads back in order"), bAllInOrder);
	TestEqual(TEXT("every name went out once"), NumRead, NumNames);
	TestTrue(TEXT("over more than one message"), NumMessages > 1);
	TestEqual(TEXT("the removals are counted"), Large.GetStats().MapActorRemovedRecords, static_cast<int64>(NumNames));

	// A caller's limit below one record sends nothing and loses nothing.
	FRTSNetHostWorldRecords Small;
	Small.AddClassInUse(TankPath);
	TestFalse(TEXT("a limit below the record builds no message"), Small.BuildMessage(Message, 10));
	TestTrue(TEXT("the record is still owed"), Small.GetHasUnsent() && Small.BuildMessage(Message));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetWorldRulesClassTest, "RTS.Net.State.WorldRecords.ClassesWhoseRemovalIsTold",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetWorldRulesClassTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("a building expansion's removal is told"),
	         FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(*ABuildingExpansion::StaticClass()));
	TestTrue(TEXT("a pickup's removal is told"),
	         FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(*AItemsMaster::StaticClass()));
	TestFalse(TEXT("an apartment's selectable stays: its end is the garrison code's"),
	          FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(*AApartmentGarrisonSelectable::StaticClass()));
	TestFalse(TEXT("an actor without health is not told"),
	          FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(*AActor::StaticClass()));
	// Classes named ahead: only of the kinds of unit the engine brings to a client.
	TestTrue(TEXT("a tank's class is named ahead"),
	         FRTSNetWorldRules::GetIsUnitTypeAClientReceives(EAllUnitType::UNType_Tank));
	TestTrue(TEXT("a squad's class is named ahead"),
	         FRTSNetWorldRules::GetIsUnitTypeAClientReceives(EAllUnitType::UNType_Squad));
	TestFalse(TEXT("a building expansion's class is not"),
	          FRTSNetWorldRules::GetIsUnitTypeAClientReceives(EAllUnitType::UNType_BuildingExpansion));
	TestFalse(TEXT("nor a standalone turret's"),
	          FRTSNetWorldRules::GetIsUnitTypeAClientReceives(EAllUnitType::UNType_StandaloneTurret));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetWaitingMapActorsTest, "RTS.Net.State.WorldRecords.WaitingMapActors",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetWaitingMapActorsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetWorldRecordsTestsPrivate;
	FRTSNetWaitingMapActors Waiting;
	FRTSNetMapActorKey PersistentKey;
	PersistentKey.ActorName = PitName;
	TestFalse(TEXT("a record of the persistent level without an actor is not kept"),
	          Waiting.KeepIfLevelMissing(PersistentKey, ERTSNetMapActorLookup::ActorNotFound));
	TestFalse(TEXT("nor is one that was carried out"), Waiting.KeepIfLevelMissing(PersistentKey, ERTSNetMapActorLookup::Found));

	// More records than the list holds whose level is there and whose actor is not: none of them takes a place.
	for (int32 Index = 0; Index <= FRTSNetWaitingMapActors::MaxWaiting; ++Index)
	{
		FRTSNetMapActorKey Key;
		Key.LevelPackage = SubLevelA;
		Key.ActorName = FString::Printf(TEXT("Gone_%d"), Index);
		Waiting.KeepIfLevelMissing(Key, ERTSNetMapActorLookup::ActorNotFound);
	}
	TestTrue(TEXT("records that can never be carried out fill nothing"), Waiting.Num() == 0 && Waiting.GetNumDropped() == 0);

	FRTSNetMapActorKey StreamingKey;
	StreamingKey.LevelPackage = SubLevelB;
	StreamingKey.ActorName = PitName;
	TestTrue(TEXT("a record whose level is not loaded is kept after all of those"),
	         Waiting.KeepIfLevelMissing(StreamingKey, ERTSNetMapActorLookup::LevelNotLoaded) && Waiting.Num() == 1
	         && Waiting.Get(0) == StreamingKey);
	TestTrue(TEXT("and kept once"), Waiting.KeepIfLevelMissing(StreamingKey, ERTSNetMapActorLookup::LevelNotLoaded)
	         && Waiting.Num() == 1);
	Waiting.RemoveAt(0);
	TestEqual(TEXT("it leaves when its level came"), Waiting.Num(), 0);

	// The list is bounded: the record beyond its size is counted and lost.
	for (int32 Index = 0; Index <= FRTSNetWaitingMapActors::MaxWaiting; ++Index)
	{
		FRTSNetMapActorKey Key;
		Key.LevelPackage = SubLevelB;
		Key.ActorName = FString::Printf(TEXT("Later_%d"), Index);
		Waiting.KeepIfLevelMissing(Key, ERTSNetMapActorLookup::LevelNotLoaded);
	}
	TestTrue(TEXT("one record more than the list holds is dropped"),
	         Waiting.Num() == FRTSNetWaitingMapActors::MaxWaiting && Waiting.GetNumDropped() == 1);
	return true;
}

#endif
