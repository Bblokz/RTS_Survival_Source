// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSoundFile.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace WorldBuilderOwnSoundTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FixturePacketBytes = 2;
	constexpr uint8 FixtureByte = 31;
	constexpr uint8 AlteredByte = 79;
	constexpr double SaveAndOpenLimit = 2.25;
	constexpr int32 RandomSeed = 510;

	FWorldBuilderSoundData MakeData()
	{
		FWorldBuilderSoundData Data;
		Data.SampleCount = static_cast<int32>(MinSeconds * SampleRate);
		Data.PacketSizes.Init(FixturePacketBytes, Data.SampleCount / PacketSamples);
		Data.Packets.Init(FixtureByte, Data.PacketSizes.Num() * FixturePacketBytes);
		Data.Peaks.Init(FixtureByte, PeakCount);
		return Data;
	}

	FWorldBuilderOwnSound MakeSound(FWorldBuilderSoundData Data)
	{
		FWorldBuilderOwnSound Sound;
		Sound.Id = WorldBuilderOwnSounds::MakeId(Data);
		Sound.Name = TEXT("Radio");
		Sound.Track = EWorldBuilderFilmTrack::Voice;
		Sound.Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>(MoveTemp(Data));
		return Sound;
	}

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Sound map"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	}

	TArray<uint8> MakeSection(const FWorldBuilderOwnSound& Sound)
	{
		FWorldBuilderMission Mission;
		Mission.OwnSounds.Add(Sound);
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderOwnSoundFile::Serialize(Writer, Mission);
		return Bytes;
	}

	bool SectionOpens(const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes);
		FWorldBuilderMission Mission;
		WorldBuilderOwnSoundFile::Serialize(Reader, Mission);
		return not Reader.IsError() && not Mission.OwnSounds.IsEmpty();
	}

	template <typename ValueType>
	void Put(TArray<uint8>& Bytes, const int32 At, const ValueType Value)
	{
		FMemory::Memcpy(Bytes.GetData() + At, &Value, sizeof(Value));
	}

	void FillRandom(TArray<uint8>& Packets)
	{
		FRandomStream Random(RandomSeed);
		constexpr int32 WordBytes = sizeof(uint32);
		for (int32 At = 0; At < Packets.Num(); At += WordBytes)
		{
			const uint32 Word = Random.GetUnsignedInt();
			FMemory::Memcpy(Packets.GetData() + At, &Word, FMath::Min(WordBytes, Packets.Num() - At));
		}
	}

	FWorldBuilderSoundData MakeLargestSound()
	{
		constexpr int32 BytesPerFullPacket = MaxPacketBytes + sizeof(uint16);
		constexpr int32 PacketCount = static_cast<int32>((MaxMapBytes - PeakCount) / BytesPerFullPacket) + 1;
		constexpr int32 BytesOfPackets = static_cast<int32>(MaxMapBytes) - PacketCount * sizeof(uint16) - PeakCount;
		FWorldBuilderSoundData Data;
		Data.SampleCount = PacketCount * PacketSamples;
		Data.PacketSizes.Init(MaxPacketBytes, PacketCount);
		Data.PacketSizes.Last() = BytesOfPackets - (PacketCount - 1) * MaxPacketBytes;
		Data.Peaks.Init(0, PeakCount);
		Data.Packets.SetNumUninitialized(BytesOfPackets);
		FillRandom(Data.Packets);
		return Data;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundIdTest, "RTS.WorldBuilder.OwnSound.ContentId",
	WorldBuilderOwnSoundTestsPrivate::Flags)

bool FWorldBuilderOwnSoundIdTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundTestsPrivate;
	using WorldBuilderOwnSounds::MakeId;
	const FWorldBuilderSoundData Data = MakeData();
	const FString Id = MakeId(Data);
	TestTrue(TEXT("The sound has a stable lower-case id"), Id.Equals(TEXT("own:b910add67d98de043f32c8a09f37e6bfd7678ce7"),
		ESearchCase::CaseSensitive));
	FWorldBuilderSoundData Different = Data;
	Different.Peaks[0] = AlteredByte;
	TestEqual(TEXT("A different waveform picture keeps the id"), MakeId(Different), Id);
	Different.Packets[0] = AlteredByte;
	TestNotEqual(TEXT("A different packet changes the id"), MakeId(Different), Id);
	Different = Data;
	--Different.PacketSizes[0];
	++Different.PacketSizes.Last();
	TestNotEqual(TEXT("Different packet boundaries change the id"), MakeId(Different), Id);
	Different = Data;
	--Different.SampleCount;
	TestNotEqual(TEXT("A different duration changes the id"), MakeId(Different), Id);
	Different = Data;
	++Different.LeadIn;
	TestNotEqual(TEXT("Skipping a different lead-in changes the id"), MakeId(Different), Id);
	Different = Data;
	Different.Channels = MaxChannels;
	TestNotEqual(TEXT("A different channel count changes the id"), MakeId(Different), Id);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundDataTest, "RTS.WorldBuilder.OwnSound.PacketLimits",
	WorldBuilderOwnSoundTestsPrivate::Flags)

bool FWorldBuilderOwnSoundDataTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundTestsPrivate;
	const FWorldBuilderSoundData Valid = MakeData();
	TestTrue(TEXT("A sound at the minimum duration is accepted"), Valid.GetIsGood());
	FWorldBuilderSoundData Data = Valid;
	Data.SampleCount--;
	TestFalse(TEXT("A sound shorter than the minimum is refused"), Data.GetIsGood());
	Data = Valid;
	Data.SampleCount = static_cast<int32>(MaxSeconds * SampleRate) + 1;
	TestFalse(TEXT("A sound longer than the maximum is refused"), Data.GetIsGood());
	Data = Valid;
	Data.Channels = MaxChannels + 1;
	TestFalse(TEXT("Too many channels are refused"), Data.GetIsGood());
	Data = Valid;
	Data.LeadIn = MAX_int32;
	TestFalse(TEXT("A lead-in bigger than the sound is refused"), Data.GetIsGood());
	Data = Valid;
	Data.LeadIn = 1;
	TestFalse(TEXT("The lead-in must fit in the packets too"), Data.GetIsGood());
	Data.PacketSizes.Add(FixturePacketBytes);
	Data.Packets.AddZeroed(FixturePacketBytes);
	TestTrue(TEXT("A packet can make room for the lead-in"), Data.GetIsGood());
	constexpr int32 AllowedExtraPackets = 2;
	for (int32 Index = 0; Index < AllowedExtraPackets; ++Index)
	{
		Data.PacketSizes.Add(FixturePacketBytes);
		Data.Packets.AddZeroed(FixturePacketBytes);
	}
	TestTrue(TEXT("The sound may end before its last two packets"), Data.GetIsGood());
	Data.PacketSizes.Add(FixturePacketBytes);
	Data.Packets.AddZeroed(FixturePacketBytes);
	TestFalse(TEXT("Further packets past the end are refused"), Data.GetIsGood());
	Data = Valid;
	Data.Packets.Pop();
	TestFalse(TEXT("A truncated packet is refused"), Data.GetIsGood());
	Data = Valid;
	Data.PacketSizes[0] = 0;
	TestFalse(TEXT("An empty packet is refused"), Data.GetIsGood());
	Data = Valid;
	Data.PacketSizes[0] = MaxPacketBytes + 1;
	TestFalse(TEXT("A packet above the codec limit is refused"), Data.GetIsGood());
	Data = Valid;
	Data.Peaks.Reset();
	TestFalse(TEXT("A missing waveform picture is refused"), Data.GetIsGood());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundRoundTripTest, "RTS.WorldBuilder.OwnSound.RoundTrip",
	WorldBuilderOwnSoundTestsPrivate::Flags)

bool FWorldBuilderOwnSoundRoundTripTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const FWorldBuilderOwnSound Sound = MakeSound(MakeData());
	Map->Mission.OwnSounds.Add(Sound);
	FWorldBuilderShot& Shot = Map->Mission.Shots.AddDefaulted_GetRef();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (not TestTrue(TEXT("A map can keep its own sound without a timeline"), Opened && Opened->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	const FWorldBuilderOwnSound& Restored = Opened->Mission.OwnSounds[0];
	TestTrue(TEXT("The sound's name, row and volume survive"), Restored == Sound);
	const bool bSameData = Restored.Data && Restored.Data->GetSeconds() == Sound.GetSeconds()
		&& Restored.Data->PacketSizes == Sound.Data->PacketSizes && Restored.Data->Packets == Sound.Data->Packets
		&& Restored.Data->Peaks == Sound.Data->Peaks;
	TestTrue(TEXT("The reopened map carries the same sound and waveform picture"), bSameData);
	const FWorldBuilderDocument Copy = *Opened;
	TestTrue(TEXT("Copies share the sound data"), Copy.Mission.OwnSounds[0].Data == Restored.Data);

	Shot.Seconds = WorldBuilderShotLimits::MaxSeconds;
	FWorldBuilderFilmClip& Clip = Map->Mission.FilmClips.AddDefaulted_GetRef();
	Clip.Track = Sound.Track;
	Clip.SoundId = Sound.Id;
	Clip.Seconds = Sound.GetSeconds();
	const TSharedPtr<FWorldBuilderDocument> Film = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (not TestTrue(TEXT("A map can open with both sections"), Film && Film->Mission.Shots.Num() == 1))
	{
		return false;
	}
	TestEqual(TEXT("The long timeline shot keeps its duration"), Film->Mission.Shots[0].Seconds, Shot.Seconds);
	TestEqual(TEXT("The film still uses the imported sound"), WorldBuilderOwnSounds::CountUses(Film->Mission, Sound.Id), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundLengthsTest, "RTS.WorldBuilder.OwnSound.DamagedLengths",
	WorldBuilderOwnSoundTestsPrivate::Flags)

bool FWorldBuilderOwnSoundLengthsTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundTestsPrivate;
	const FWorldBuilderOwnSound Sound = MakeSound(MakeData());
	const TArray<uint8> Section = MakeSection(Sound);
	if (not TestTrue(TEXT("The original section opens"), SectionOpens(Section)))
	{
		return false;
	}
	constexpr int32 IntBytes = sizeof(int32);
	constexpr int32 Count = sizeof(uint8);
	constexpr int32 Id = Count + IntBytes;
	const int32 Name = Id + IntBytes + Sound.Id.Len();
	const int32 Sizes = Name + IntBytes + Sound.Name.Len() + sizeof(uint8) + sizeof(float) + 3 * IntBytes;
	const int32 Packets = Sizes + IntBytes + Sound.Data->PacketSizes.Num() * sizeof(uint16);
	const int32 Peaks = Packets + IntBytes + Sound.Data->Packets.Num();
	for (const int32 At : {Count, Id, Name, Sizes, Packets, Peaks})
	{
		for (const int32 Value : {MAX_int32, -1, 0})
		{
			if (At == Name && Value == 0)
			{
				continue;
			}
			TArray<uint8> Changed = Section;
			Put(Changed, At, Value);
			TestFalse(FString::Printf(TEXT("An impossible length at byte %d is refused"), At), SectionOpens(Changed));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundIdDamageTest, "RTS.WorldBuilder.OwnSound.DamagedIds",
	WorldBuilderOwnSoundTestsPrivate::Flags)

bool FWorldBuilderOwnSoundIdDamageTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundTestsPrivate;
	const TArray<uint8> Section = MakeSection(MakeSound(MakeData()));
	if (not TestTrue(TEXT("The original section opens"), SectionOpens(Section)))
	{
		return false;
	}
	constexpr int32 CountAt = sizeof(uint8);
	constexpr int32 SoundAt = CountAt + sizeof(int32);
	constexpr int32 DigestAt = SoundAt + sizeof(int32) + UE_ARRAY_COUNT(TEXT("own:")) - 1;
	TArray<uint8> Changed = Section;
	Changed[DigestAt] = Changed[DigestAt] == '1' ? '0' : '1';
	TestFalse(TEXT("A well-formed id for different content is refused"), SectionOpens(Changed));
	Changed = Section;
	Put(Changed, CountAt, int32(2));
	Changed.Append(Section.GetData() + SoundAt, Section.Num() - SoundAt);
	TestFalse(TEXT("A sound that appears twice is refused"), SectionOpens(Changed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundLargeMapTest, "RTS.WorldBuilder.OwnSound.SaveAndOpenAtByteLimit",
	WorldBuilderOwnSoundTestsPrivate::Flags)

bool FWorldBuilderOwnSoundLargeMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const FWorldBuilderOwnSound Sound = MakeSound(MakeLargestSound());
	Map->Mission.OwnSounds.Add(Sound);
	TestEqual(TEXT("The sound fills the map's sound budget"), Sound.Data->GetBytes(), MaxMapBytes);
	FText Error;
	const double Start = FPlatformTime::Seconds();
	const TArray<uint8> Bytes = Map->ToBytes();
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Bytes, Error);
	const double Elapsed = FPlatformTime::Seconds() - Start;
	TestTrue(FString::Printf(TEXT("A full sound map saves and opens in about two seconds (%.2f seconds)"), Elapsed), Elapsed <= SaveAndOpenLimit);
	if (not TestTrue(TEXT("A map at the sound byte limit opens"), Reopened && Reopened->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	const FWorldBuilderSoundDataPtr& Restored = Reopened->Mission.OwnSounds[0].Data;
	TestTrue(TEXT("The full sound survives sharing"), Restored && Restored->Packets == Sound.Data->Packets);
	Map->Mission.OwnSounds.Add(MakeSound(MakeData()));
	TestTrue(TEXT("Even one more sound is too much at the byte limit"), Map->ToBytes().IsEmpty());
	return true;
}

#endif
