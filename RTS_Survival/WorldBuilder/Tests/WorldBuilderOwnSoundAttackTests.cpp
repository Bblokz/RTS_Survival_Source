// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundReader.h"

namespace WorldBuilderOwnSoundAttackTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr EWorldBuilderFilmTrack DropTrack = EWorldBuilderFilmTrack::Voice;
	constexpr int32 Intro = 0;
	constexpr int32 OtherFilm = 2;
	constexpr float PollSeconds = 0.001f;
	constexpr double WaitSeconds = 0.75;
	constexpr int32 BitsPerByte = 8;
	constexpr int32 FourCcBytes = 4;
	constexpr int32 RiffHeaderBytes = 12;
	constexpr int32 ChunkHeaderBytes = 8;
	constexpr int32 ExtensibleExtraBytes = 22;
	constexpr int32 SampleBytes = sizeof(int16);
	constexpr uint16 Pcm = 0x0001;
	constexpr uint16 Extensible = 0xfffe;
	constexpr uint16 Mono = 1;
	constexpr int16 AudibleLevel = 1000;

	template <typename PredicateType>
	bool WaitUntil(const PredicateType& Predicate)
	{
		const double Deadline = FPlatformTime::Seconds() + WaitSeconds;
		do
		{
			if (Predicate())
			{
				return true;
			}
			FPlatformProcess::SleepNoStats(PollSeconds);
		}
		while (FPlatformTime::Seconds() < Deadline);
		return false;
	}

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Sound import review"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [](FWorldBuilderEdit&&) {});
			Imports.SetDocument(*Map);
		}

		bool FinishImport(FWorldBuilderSoundImportsUpdate& Out)
		{
			return WaitUntil([this, &Out]
			{
				FWorldBuilderSoundImportsUpdate Update = Imports.Update(*Map, Editor);
				Out.Messages.Append(MoveTemp(Update.Messages));
				if (not Update.SelectedId.IsEmpty())
				{
					Out.SelectedId = MoveTemp(Update.SelectedId);
				}
				return not Imports.GetIsImporting();
			});
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderMissionEditor Editor;
		FWorldBuilderSoundImports Imports;
	};

	FString Fixture(const TCHAR* const Name)
	{
		return FPaths::ProjectDir() / TEXT("Source/RTS_Survival/WorldBuilder/Tests/Sounds") / Name;
	}

	FString MakeTemporaryWavePath()
	{
		const FString Folder = FPaths::ProjectSavedDir() / TEXT("WorldBuilder");
		IFileManager::Get().MakeDirectory(*Folder, true);
		return FPaths::CreateTempFilename(*Folder, TEXT("OwnSoundReview_"), TEXT("_\u00e9.wav"));
	}

	void AppendNumber(TArray<uint8>& Bytes, const uint32 Value, const int32 Count)
	{
		for (int32 Byte = 0; Byte < Count; ++Byte)
		{
			Bytes.Add(static_cast<uint8>(Value >> (Byte * BitsPerByte)));
		}
	}

	void AppendTag(TArray<uint8>& Bytes, const ANSICHAR (&Tag)[FourCcBytes + 1])
	{
		Bytes.Append(reinterpret_cast<const uint8*>(Tag), FourCcBytes);
	}

	TArray<uint8> MakeWaveFormat(const uint16 Channels, const uint32 ChannelMask)
	{
		TArray<uint8> Format;
		const int32 FrameBytes = Channels * SampleBytes;
		AppendNumber(Format, ChannelMask == 0 ? Pcm : Extensible, sizeof(uint16));
		AppendNumber(Format, Channels, sizeof(uint16));
		AppendNumber(Format, SampleRate, sizeof(uint32));
		AppendNumber(Format, SampleRate * FrameBytes, sizeof(uint32));
		AppendNumber(Format, FrameBytes, sizeof(uint16));
		AppendNumber(Format, SampleBytes * BitsPerByte, sizeof(uint16));
		if (ChannelMask != 0)
		{
			constexpr uint8 PcmSubtypeTail[] = {0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
			AppendNumber(Format, ExtensibleExtraBytes, sizeof(uint16));
			AppendNumber(Format, SampleBytes * BitsPerByte, sizeof(uint16));
			AppendNumber(Format, ChannelMask, sizeof(uint32));
			AppendNumber(Format, Pcm, sizeof(uint32));
			Format.Append(PcmSubtypeTail, UE_ARRAY_COUNT(PcmSubtypeTail));
		}
		return Format;
	}

	TArray<uint8> MakeWave(const TArray<int16>& Samples, const uint16 Channels, const uint32 ChannelMask = 0)
	{
		const TArray<uint8> Format = MakeWaveFormat(Channels, ChannelMask);
		const int32 Bytes = Samples.Num() * SampleBytes;
		TArray<uint8> File;
		File.Reserve(RiffHeaderBytes + 2 * ChunkHeaderBytes + Format.Num() + Bytes);
		AppendTag(File, "RIFF");
		AppendNumber(File, FourCcBytes + 2 * ChunkHeaderBytes + Format.Num() + Bytes, sizeof(uint32));
		AppendTag(File, "WAVE");
		AppendTag(File, "fmt ");
		AppendNumber(File, Format.Num(), sizeof(uint32));
		File.Append(Format);
		AppendTag(File, "data");
		AppendNumber(File, Bytes, sizeof(uint32));
		for (const int16 Sample : Samples)
		{
			AppendNumber(File, static_cast<uint16>(Sample), SampleBytes);
		}
		return File;
	}

	TArray<int16> MakeTone()
	{
		constexpr int32 Frames = SampleRate / 4;
		constexpr int32 HalfPeriod = SampleRate / 800;
		constexpr int16 Level = 8000;
		TArray<int16> Samples;
		Samples.Reserve(Frames);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Samples.Add((Frame / HalfPeriod) % 2 == 0 ? Level : -Level);
		}
		return Samples;
	}

	void FillLibrary(TArray<FWorldBuilderOwnSound>& Sounds)
	{
		const FWorldBuilderOwnSound First = Sounds[0];
		for (int32 Index = 1; Index < MaxSounds; ++Index)
		{
			const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data =
				MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>(*First.Data);
			Data->SampleCount -= Index;
			FWorldBuilderOwnSound Sound = First;
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Data);
			Sound.Name = FString::Printf(TEXT("Sound %d"), Index);
			Sound.Data = Data;
			Sounds.Add(MoveTemp(Sound));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundChangedSourceTest, "RTS.WorldBuilder.OwnSound.ChangedSourceKeepsMapAudio",
	WorldBuilderOwnSoundAttackTestsPrivate::Flags)

bool FWorldBuilderOwnSoundChangedSourceTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundAttackTestsPrivate;
	const FString Path = MakeTemporaryWavePath();
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Path);
	};
	const TArray<int16> Tone = MakeTone();
	if (not TestTrue(TEXT("The original recording was written"), FFileHelper::SaveArrayToFile(MakeWave(Tone, Mono), *Path)))
	{
		return false;
	}
	FBench Bench;
	Bench.Imports.Add({Path}, DropTrack, {}, Intro);
	FWorldBuilderSoundImportsUpdate Imported;
	if (not TestTrue(TEXT("The recording was imported"), Bench.FinishImport(Imported) && Bench.Map->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	const TOptional<FWorldBuilderSoundOrigin> Origin = Bench.Imports.FindOrigin(Imported.SelectedId);
	TArray<int16> Silence;
	Silence.SetNumZeroed(Tone.Num());
	if (not TestTrue(TEXT("The source was replaced by silence of the same duration"),
		Origin.IsSet() && FFileHelper::SaveArrayToFile(MakeWave(Silence, Mono), *Path)))
	{
		return false;
	}
	FWorldBuilderSoundChange Change;
	Change.Begin(Bench.Map->Mission.OwnSounds[0], Origin);
	if (not TestTrue(TEXT("The trim window can still open the sound"), WaitUntil([&Change]
	{
		Change.Update();
		return Change.GetIsReady();
	})))
	{
		return false;
	}
	TestTrue(TEXT("The trim window still hears the recording in the map"),
		Change.GetSamples()->Samples.ContainsByPredicate([](const int16 Sample) { return FMath::Abs(Sample) >= AudibleLevel; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundDropMagnetTest, "RTS.WorldBuilder.OwnSound.DelayedDropKeepsPlayheadSnap",
	WorldBuilderOwnSoundAttackTestsPrivate::Flags)

bool FWorldBuilderOwnSoundDropMagnetTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundAttackTestsPrivate;
	constexpr float Playhead = 5.f;
	constexpr float DropAt = Playhead + 0.02f;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	Bench.Map->Mission.Shots.AddDefaulted_GetRef().Seconds = WorldBuilderShotLimits::MaxSecondsBefore;
	constexpr float TimelineWidth = 1000.f;
	Film.GetView().SetWidth(TimelineWidth);
	Film.GetView().ShowAll(Playhead * 2.f);
	Film.SetPlayhead(Playhead);
	const FWorldBuilderFilmSnap Preview = Film.SnapNew(DropAt, MinSeconds);
	if (not TestEqual(TEXT("The drop preview snaps to the playhead"), Preview.Seconds, Playhead))
	{
		return false;
	}
	Bench.Imports.Add({Fixture(TEXT("tone.wav"))}, DropTrack, Preview.Seconds, Intro);
	Film.OpenFilm(OtherFilm);
	FWorldBuilderSoundImportsUpdate Imported;
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	if (not TestTrue(TEXT("The drop completes in the original film"), Bench.FinishImport(Imported) && Clips.Num() == 1 && Clips[0].Film == Intro))
	{
		return false;
	}
	TestEqual(TEXT("The piece starts at the playhead that the player dropped it on"), Clips[0].Start, Preview.Seconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundDropLimitsTest, "RTS.WorldBuilder.OwnSound.DropReportsBothLimits",
	WorldBuilderOwnSoundAttackTestsPrivate::Flags)

bool FWorldBuilderOwnSoundDropLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundAttackTestsPrivate;
	constexpr float DropAt = 4.f;
	constexpr int32 BothLimits = 2;
	const FString New = MakeTemporaryWavePath();
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*New);
	};
	if (not TestTrue(TEXT("A different recording was written"), FFileHelper::SaveArrayToFile(MakeWave(MakeTone(), Mono), *New)))
	{
		return false;
	}
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FString Existing = Fixture(TEXT("tone.wav"));
	Bench.Imports.Add({Existing}, DropTrack, {}, Intro);
	FWorldBuilderSoundImportsUpdate Seed;
	if (not TestTrue(TEXT("A sound is available to reuse"), Bench.FinishImport(Seed) && Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	FillLibrary(Mission.OwnSounds);
	Mission.FilmClips.SetNum(WorldBuilderFilmLimits::MaxClips);
	for (const bool bExistingFirst : {true, false})
	{
		const TArray<FString> Paths = bExistingFirst ? TArray<FString>{Existing, New} : TArray<FString>{New, Existing};
		Bench.Imports.Add(Paths, DropTrack, DropAt, Intro);
		FWorldBuilderSoundImportsUpdate Dropped;
		if (not TestTrue(TEXT("The existing sound is recognised and the new file is rejected"),
			Bench.FinishImport(Dropped) && Dropped.SelectedId == Seed.SelectedId && Bench.Imports.GetLines().Num() == 1))
		{
			return false;
		}
		TestEqual(TEXT("The player is told why the new sound and the existing sound's piece were left out"),
			Dropped.Messages.Num(), BothLimits);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundWaveSpeakersTest, "RTS.WorldBuilder.OwnSound.WaveUsesDeclaredSpeakers",
	WorldBuilderOwnSoundAttackTestsPrivate::Flags)

bool FWorldBuilderOwnSoundWaveSpeakersTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundAttackTestsPrivate;
	constexpr uint32 FrontCenter = 0x04;
	constexpr uint32 LowFrequency = 0x08;
	constexpr int16 CenterLevel = 12000;
	constexpr int16 SubwooferLevel = -6000;
	const TArray<uint8> Wave = MakeWave({CenterLevel, SubwooferLevel}, MaxChannels, FrontCenter | LowFrequency);
	WorldBuilderSoundReader::FResult Read;
	if (not TestTrue(TEXT("The center and subwoofer recording can be read"), WorldBuilderSoundReader::ReadWav(Wave, Read)
		&& Read.Samples.Channels == MaxChannels && Read.Samples.Samples.Num() == MaxChannels))
	{
		return false;
	}
	const TArray<int16>& Samples = Read.Samples.Samples;
	TestTrue(TEXT("The center comes through both ears and the subwoofer is left out"), Samples[0] == Samples[1] && Samples[0] > AudibleLevel);
	return true;
}

#endif
