// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundEdit.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundReader.h"
#include "Serialization/MemoryWriter.h"

namespace WorldBuilderAttack27SoundsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	using ETrack = EWorldBuilderFilmTrack;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = 0;
	constexpr int16 ToneLevel = 8000;
	constexpr int32 TonePeriod = SampleRate / 400;
	constexpr float PollSeconds = 0.001f;
	constexpr double WaitSeconds = 0.65;

	FString WaveFixture()
	{
		return FPaths::ProjectDir() / TEXT("Source/RTS_Survival/WorldBuilder/Tests/Sounds/tone.wav");
	}

	struct FSoundFile
	{
		explicit FSoundFile(const TCHAR* const Name)
			: Folder(FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / (TEXT("Attack27Sounds_") + FGuid::NewGuid().ToString()))
			, Path(Folder / Name)
		{
		}

		~FSoundFile()
		{
			IFileManager::Get().Delete(*Path, false);
			IFileManager::Get().DeleteDirectory(*Folder, false, false);
		}

		bool Save(const TArray<uint8>& Bytes) const
		{
			return IFileManager::Get().MakeDirectory(*Folder, true) && FFileHelper::SaveArrayToFile(Bytes, *Path);
		}

		const FString Folder;
		const FString Path;
	};

	bool WaitUntil(const TFunctionRef<bool()> Ready)
	{
		const double Deadline = FPlatformTime::Seconds() + WaitSeconds;
		do
		{
			if (Ready())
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
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Sound promises"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [](FWorldBuilderEdit&&) {});
			Editor.GetFilms().SetHasMagnet(false);
			Imports.SetDocument(*Map);
		}

		bool FinishImport()
		{
			return WaitUntil([this]
			{
				Imports.Update(*Map, Editor);
				return not Imports.GetIsImporting();
			});
		}

		const TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderMissionEditor Editor;
		FWorldBuilderSoundImports Imports;
	};

	int16 ToneAt(const int32 Frame)
	{
		return static_cast<int16>(FMath::RoundToInt(FMath::Sin(UE_TWO_PI * (Frame % TonePeriod) / TonePeriod) * ToneLevel));
	}

	FWorldBuilderSamples MakeTone(const int32 Frames, const bool bOppositeStereo = false)
	{
		FWorldBuilderSamples Tone;
		Tone.Channels = bOppositeStereo ? MaxChannels : 1;
		Tone.Samples.Reserve(Frames * Tone.Channels);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const int16 Sample = ToneAt(Frame);
			Tone.Samples.Add(Sample);
			if (bOppositeStereo)
			{
				Tone.Samples.Add(static_cast<int16>(-Sample));
			}
		}
		return Tone;
	}

	TArray<uint8> MakeWaveWithSilence()
	{
		constexpr uint32 FormatBytes = 16;
		constexpr uint32 TagBytes = 4;
		constexpr uint32 ChunkHeaderBytes = 8;
		constexpr uint32 BitsPerByte = 8;
		constexpr int32 AudibleFrames = SampleRate / 4;
		constexpr int32 QuietFrames = SampleRate / 2;
		uint32 DataBytes = (QuietFrames + AudibleFrames + QuietFrames) * sizeof(int16);
		uint32 RiffBytes = TagBytes + ChunkHeaderBytes + FormatBytes + ChunkHeaderBytes + DataBytes;
		uint32 FormatSize = FormatBytes;
		uint16 PcmFormat = 1;
		uint16 Channels = 1;
		uint32 Rate = SampleRate;
		uint16 FrameBytes = sizeof(int16);
		uint32 ByteRate = Rate * FrameBytes;
		uint16 Bits = FrameBytes * BitsPerByte;
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		ANSICHAR Riff[] = "RIFF";
		ANSICHAR WaveFormat[] = "WAVEfmt ";
		ANSICHAR Data[] = "data";
		Writer.Serialize(Riff, TagBytes);
		Writer << RiffBytes;
		Writer.Serialize(WaveFormat, TagBytes + TagBytes);
		Writer << FormatSize << PcmFormat << Channels << Rate << ByteRate << FrameBytes << Bits;
		Writer.Serialize(Data, TagBytes);
		Writer << DataBytes;
		for (int32 Frame = -QuietFrames; Frame < AudibleFrames + QuietFrames; ++Frame)
		{
			int16 Sample = Frame >= 0 && Frame < AudibleFrames ? ToneAt(Frame) : 0;
			Writer << Sample;
		}
		return Bytes;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27SoundsVoiceSurvivesDownmixTest, "RTS.WorldBuilder.Attack27.SoundsVoiceSurvivesDownmix",
	WorldBuilderAttack27SoundsPrivate::Flags)

bool FWorldBuilderAttack27SoundsVoiceSurvivesDownmixTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27SoundsPrivate;
	constexpr int32 Frames = SampleRate / 4;
	const FWorldBuilderSamples Stereo = MakeTone(Frames, true);
	const FWorldBuilderSoundDataPtr Voice = WorldBuilderSoundCodec::Pack(Stereo, ETrack::Voice);
	if (not TestTrue(TEXT("The stereo recording can be packed for the voice row"), Voice.IsValid()))
	{
		return false;
	}
	FWorldBuilderSoundDecoder Decoder(Voice);
	TArray<int16> Heard;
	Heard.SetNumZeroed(Frames * Decoder.GetChannels());
	TestEqual(TEXT("Playback decodes the entire voice recording"), Decoder.Read(Heard.GetData(), Frames), Frames);
	constexpr int32 Audible = ToneLevel / 8;
	TestTrue(TEXT("A voice audible in both headphones survives packing even when one channel has inverted polarity"),
		Heard.ContainsByPredicate([](const int16 Sample) { return FMath::Abs(static_cast<int32>(Sample)) >= Audible; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27SoundsDropKeepsTimeAfterScrubTest,
	"RTS.WorldBuilder.Attack27.SoundsDropKeepsTimeAfterScrub", WorldBuilderAttack27SoundsPrivate::Flags)

bool FWorldBuilderAttack27SoundsDropKeepsTimeAfterScrubTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27SoundsPrivate;
	constexpr float OriginalPlayhead = 5.f;
	constexpr float NearbyPlayhead = 5.04f;
	constexpr float PointerTime = 5.01f;
	constexpr float PreviewLength = 2.f;
	constexpr float TimelineWidth = 1000.f;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	Bench.Map->Mission.Shots.AddDefaulted_GetRef().Seconds = WorldBuilderShotLimits::MaxSecondsBefore;
	Film.GetView().SetWidth(TimelineWidth);
	Film.GetView().ShowAll(WorldBuilderShotLimits::MaxSecondsBefore);
	Film.SetHasMagnet(true);
	Film.SetPlayhead(OriginalPlayhead);
	const float Snapped = Film.SnapNew(PointerTime, PreviewLength).Seconds;
	if (not TestEqual(TEXT("The drop preview snaps to the playhead at the time of the drop"), Snapped, OriginalPlayhead))
	{
		return false;
	}
	Bench.Imports.Add({WaveFixture()}, ETrack::Voice, Snapped, Intro);
	Film.SetPlayhead(NearbyPlayhead);
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	if (not TestTrue(TEXT("The file drop completes while the player works in the same film"), Bench.FinishImport() && Clips.Num() == 1))
	{
		return false;
	}
	TestEqual(TEXT("Moving the playhead after the drop does not move the waiting piece"), Clips[0].Start, Snapped);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27SoundsReopenKeepsOriginalTest, "RTS.WorldBuilder.Attack27.SoundsReopenKeepsOriginal",
	WorldBuilderAttack27SoundsPrivate::Flags)

bool FWorldBuilderAttack27SoundsReopenKeepsOriginalTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27SoundsPrivate;
	const FSoundFile File(TEXT("padded.wav"));
	if (not TestTrue(TEXT("The original WAV is available"), File.Save(MakeWaveWithSilence())))
	{
		return false;
	}
	FBench Bench;
	Bench.Imports.Add({File.Path}, {}, {}, Intro);
	if (not TestTrue(TEXT("The WAV import puts one sound in the map"), Bench.FinishImport()
		&& Bench.Map->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	const FWorldBuilderOwnSound& First = Bench.Map->Mission.OwnSounds[0];
	const WorldBuilderSoundReader::FResult Original = WorldBuilderSoundReader::Read(File.Path);
	if (not TestTrue(TEXT("The original still has frames that import trimmed away"), First.Data && Original.Error.IsEmpty()
		&& First.Data->SampleCount < Original.Samples.GetFrames() && Bench.Imports.FindOrigin(First.Id).IsSet()))
	{
		return false;
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Bench.Map->ToBytes(), Error);
	if (not TestTrue(TEXT("The saved map reopens with its own sound"), Reopened && Reopened->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	Bench.Imports.SetDocument(*Reopened);
	const FWorldBuilderOwnSound& Sound = Reopened->Mission.OwnSounds[0];
	FWorldBuilderSoundChange Change;
	Change.Begin(Sound, Bench.Imports.FindOrigin(Sound.Id));
	if (not TestTrue(TEXT("The trim window can read the reopened map sound"), WaitUntil([&Change]
	{
		Change.Update();
		return Change.GetIsReady() || not Change.GetError().IsEmpty();
	}) && Change.GetIsReady()))
	{
		return false;
	}
	TestTrue(TEXT("Reopening the map during the same game still lets the player recover the trimmed frames"), Change.GetHasFile());
	TestEqual(TEXT("The trim window has the whole original recording"), Change.GetSamples()->GetFrames(), Original.Samples.GetFrames());
	return true;
}

#endif
