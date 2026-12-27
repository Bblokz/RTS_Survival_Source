// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSoundFile.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSampleWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"

THIRD_PARTY_INCLUDES_START
#include "opus.h"
THIRD_PARTY_INCLUDES_END

namespace WorldBuilderAttack30SoundsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	using ETrack = EWorldBuilderFilmTrack;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 MaxFrames = static_cast<int32>(MaxSeconds * SampleRate);
	constexpr double ActionBudgetSeconds = 0.1;
	constexpr double MillisecondsPerSecond = 1000.0;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Field recordings"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	}

	FWorldBuilderOwnSound MakeSound(const TCHAR* const Name, const FWorldBuilderSoundDataPtr& Data)
	{
		FWorldBuilderOwnSound Sound;
		Sound.Name = Name;
		Sound.Data = Data;
		if (Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Data);
		}
		return Sound;
	}

	FWorldBuilderOwnSound MakeShortSound(const TCHAR* const Name, const int32 Period)
	{
		constexpr int16 Level = 8000;
		FWorldBuilderSamples Samples;
		Samples.Samples.SetNumUninitialized(MinFrames);
		for (int32 Frame = 0; Frame < MinFrames; ++Frame)
		{
			Samples.Samples[Frame] = Frame % Period < Period / 2 ? Level : -Level;
		}
		return MakeSound(Name, WorldBuilderSoundCodec::Pack(Samples, ETrack::Sound));
	}

	FWorldBuilderFilmClip MakeClip(const FString& SoundId, const ETrack Track, const float Start, const float Seconds)
	{
		FWorldBuilderFilmClip Clip;
		Clip.SoundId = SoundId;
		Clip.Track = Track;
		Clip.Start = Start;
		Clip.Seconds = Seconds;
		return Clip;
	}

	template <typename ValueType>
	ValueType ReadAt(const TArray<uint8>& Bytes, const int32 Offset)
	{
		ValueType Value = {};
		FMemory::Memcpy(&Value, Bytes.GetData() + Offset, sizeof(Value));
		return Value;
	}

	TArray<FWorldBuilderFilmClip> MakeDenseMusic()
	{
		constexpr int32 ChainPieces = WorldBuilderFilmLimits::MaxClips / 2;
		constexpr int32 PlayingBackgrounds = MaxSounds;
		constexpr float PieceSeconds = 1.f;
		constexpr float ChainStart = 1.f;
		constexpr float LaterStart = 2.f * MaxSeconds;
		constexpr int32 OtherRecordings = MaxSounds - 1;
		const FString ChainId = TEXT("own:0000000000000000000000000000000000000000");
		TArray<FWorldBuilderFilmClip> Clips;
		Clips.Reserve(WorldBuilderFilmLimits::MaxClips);
		for (int32 Index = 0; Index < ChainPieces; ++Index)
		{
			const float Offset = Index * PieceSeconds;
			FWorldBuilderFilmClip Clip = MakeClip(ChainId, ETrack::Music, ChainStart + Offset, PieceSeconds);
			Clip.SoundOffset = Offset;
			Clips.Add(MoveTemp(Clip));
		}
		for (int32 Index = ChainPieces; Index < WorldBuilderFilmLimits::MaxClips; ++Index)
		{
			const FString Id = FString::Printf(TEXT("own:%040x"), static_cast<uint32>(Index % OtherRecordings + 1));
			const float Start = Index < ChainPieces + PlayingBackgrounds ? 0.f : LaterStart;
			Clips.Add(MakeClip(Id, ETrack::Music, Start, MaxSeconds));
		}
		return Clips;
	}

	TArray<uint8> MakePaddedPacket(const TArrayView<const uint8> Packet, const int32 Size)
	{
		TArray<uint8> Padded(Packet.GetData(), Packet.Num());
		Padded.SetNumZeroed(Size);
		return opus_packet_pad(Padded.GetData(), Packet.Num(), Size) == OPUS_OK ? MoveTemp(Padded) : TArray<uint8>();
	}

	FWorldBuilderSoundDataPtr MakeLongSound(const FWorldBuilderSoundData& Short, const int64 Budget)
	{
		constexpr int32 PacketCount = MaxFrames / PacketSamples;
		const int32 AudioBytes = static_cast<int32>(Budget - PacketCount * sizeof(uint16) - PeakCount);
		const int32 BaseSize = AudioBytes / PacketCount;
		const int32 ExtraBytes = AudioBytes % PacketCount;
		const TArrayView<const uint8> Source(Short.Packets.GetData(), Short.PacketSizes[0]);
		const TArray<uint8> Base = MakePaddedPacket(Source, BaseSize);
		const TArray<uint8> Extra = MakePaddedPacket(Source, BaseSize + 1);
		if (Base.IsEmpty() || Extra.IsEmpty())
		{
			return nullptr;
		}
		const auto Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
		Data->SampleCount = MaxFrames;
		Data->Peaks = Short.Peaks;
		Data->PacketSizes.Reserve(PacketCount);
		Data->Packets.Reserve(AudioBytes);
		for (int32 Index = 0; Index < PacketCount; ++Index)
		{
			const TArray<uint8>& Packet = Index < ExtraBytes ? Extra : Base;
			Data->PacketSizes.Add(static_cast<uint16>(Packet.Num()));
			Data->Packets.Append(Packet);
		}
		return Data;
	}

	bool FillSoundAndClipBudgets(FWorldBuilderDocument& Map)
	{
		constexpr int32 TonePeriod = 120;
		const FWorldBuilderOwnSound Seed = MakeShortSound(TEXT("Seed"), TonePeriod);
		if (not Seed.Data)
		{
			return false;
		}
		for (int32 Index = 1; Index < MaxSounds; ++Index)
		{
			const auto Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>(*Seed.Data);
			Data->SampleCount += Index;
			const FString Name = FString::Printf(TEXT("Take %d"), Index);
			Map.Mission.OwnSounds.Add(MakeSound(*Name, Data));
		}
		const int64 Room = MaxMapBytes - WorldBuilderOwnSounds::CountBytes(Map.Mission.OwnSounds);
		const FWorldBuilderOwnSound Long = MakeSound(TEXT("Ten minute recording"), MakeLongSound(*Seed.Data, Room));
		if (not Long.Data)
		{
			return false;
		}
		Map.Mission.OwnSounds.Add(Long);
		for (int32 Index = 0; Index < WorldBuilderFilmLimits::MaxClips; ++Index)
		{
			const FWorldBuilderOwnSound& Sound = Map.Mission.OwnSounds[Index % MaxSounds];
			Map.Mission.FilmClips.Add(MakeClip(Sound.Id, Sound.Track, static_cast<float>(Index), Sound.GetSeconds()));
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30SoundsDenseCutMusicUpdatesQuicklyTest,
	"RTS.WorldBuilder.Attack30.SoundsDenseCutMusicUpdatesQuickly", WorldBuilderAttack30SoundsPrivate::Flags)

bool FWorldBuilderAttack30SoundsDenseCutMusicUpdatesQuicklyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30SoundsPrivate;
	const TArray<FWorldBuilderFilmClip> Clips = MakeDenseMusic();
	constexpr int32 HalfwayThroughChain = WorldBuilderFilmLimits::MaxClips / 4;
	constexpr float At = HalfwayThroughChain + 0.5f;
	float Loudness = 0.f;
	const double Started = FPlatformTime::Seconds();
	// Film playback updates the live pieces' volumes at this same timeline time.
	for (int32 Index = 0; Index < Clips.Num(); ++Index)
	{
		if (Clips[Index].Start <= At && At < Clips[Index].GetEnd())
		{
			Loudness += WorldBuilderFilmClips::GetLoudness(Clips, Index, At);
		}
	}
	const double Elapsed = FPlatformTime::Seconds() - Started;
	TestTrue(TEXT("A volume update produces finite levels"), FMath::IsFinite(Loudness));
	TestTrue(FString::Printf(TEXT("One update of a full music timeline takes under 100 ms (%.1f ms)"), Elapsed * MillisecondsPerSecond),
		Elapsed < ActionBudgetSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30SoundsTrimPreviewUsesChosenStereoFramesTest,
	"RTS.WorldBuilder.Attack30.SoundsTrimPreviewUsesChosenStereoFrames", WorldBuilderAttack30SoundsPrivate::Flags)

bool FWorldBuilderAttack30SoundsTrimPreviewUsesChosenStereoFramesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30SoundsPrivate;
	constexpr int16 LeftLevel = 9000;
	constexpr int16 InvertedRightLevel = -8500;
	constexpr int16 RightTake = 6000;
	constexpr int32 TakeStart = MaxFrames - MinFrames;
	constexpr int32 ListenFrom = TakeStart + PacketSamples;
	constexpr bool bProtectCut = true;
	const auto Samples = MakeShared<FWorldBuilderSamples, ESPMode::ThreadSafe>();
	Samples->Channels = MaxChannels;
	Samples->Samples.SetNumUninitialized(MaxFrames * MaxChannels);
	for (int32 Frame = 0; Frame < MaxFrames; ++Frame)
	{
		Samples->Samples[Frame * MaxChannels] = Frame < TakeStart ? LeftLevel : 0;
		Samples->Samples[Frame * MaxChannels + 1] = Frame < TakeStart ? InvertedRightLevel : RightTake;
	}
	FWorldBuilderImportSettings Settings;
	Settings.Track = ETrack::Voice;
	Settings.Range = {TakeStart, MaxFrames};
	WorldBuilderSoundFinder::GetSoundClass(Settings.Track);
	const double Started = FPlatformTime::Seconds();
	UWorldBuilderSampleWave* const Preview = UWorldBuilderSampleWave::Make(GetTransientPackage(), Samples, Settings, 1.f,
		ListenFrom, bProtectCut);
	const double Elapsed = FPlatformTime::Seconds() - Started;
	if (not TestNotNull(TEXT("The selected take has a playable preview"), Preview))
	{
		return false;
	}
	TArray<uint8> Audio;
	constexpr int32 ProbeSamples = 1;
	const int32 Generated = Preview->OnGeneratePCMAudio(Audio, ProbeSamples);
	if (TestTrue(TEXT("The mono preview produces a complete sample from the selected take"),
		Generated == ProbeSamples && Audio.Num() == sizeof(int16)))
	{
		const int16 Heard = ReadAt<int16>(Audio, 0);
		TestTrue(TEXT("The right-channel take remains audible in the mono preview"), Heard > 0);
	}
	TestTrue(FString::Printf(TEXT("Previewing the short take starts within 100 ms (%.1f ms)"), Elapsed * MillisecondsPerSecond),
		Elapsed < ActionBudgetSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30SoundsRoundTripAtCombinedLimitsTest,
	"RTS.WorldBuilder.Attack30.SoundsRoundTripAtCombinedLimits", WorldBuilderAttack30SoundsPrivate::Flags)

bool FWorldBuilderAttack30SoundsRoundTripAtCombinedLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30SoundsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	if (not TestTrue(TEXT("The full audio and timeline fixture is ready"), FillSoundAndClipBudgets(*Map)))
	{
		return false;
	}
	TestEqual(TEXT("The library uses the whole audio budget"), WorldBuilderOwnSounds::CountBytes(Map->Mission.OwnSounds), MaxMapBytes);
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (not TestTrue(TEXT("A map at the combined audio and timeline limits opens"), Reopened.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("All allowed imported sounds come back"), Reopened->Mission.OwnSounds.Num(), MaxSounds);
	TestEqual(TEXT("All allowed timeline pieces come back"), Reopened->Mission.FilmClips.Num(), WorldBuilderFilmLimits::MaxClips);
	const FWorldBuilderOwnSound& Long = Map->Mission.OwnSounds.Last();
	const FWorldBuilderOwnSound* const Restored = WorldBuilderOwnSounds::Find(Reopened->Mission.OwnSounds, Long.Id);
	TestTrue(TEXT("The ten-minute recording keeps all its packets"), Restored && Restored->Data && Restored->Data->Packets == Long.Data->Packets);
	return true;
}

#endif
