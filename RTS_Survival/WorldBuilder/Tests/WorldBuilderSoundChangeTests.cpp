// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundChange.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"

namespace WorldBuilderSoundChangeTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 StoredFrames = SampleRate / 4;
	constexpr int32 EditFrames = StoredFrames + SampleRate / 8;
	constexpr int32 OriginalStart = SampleRate / 8;
	constexpr int32 TonePeriod = 120;
	constexpr int16 Level = 8000;
	constexpr float PlayingVolume = 0.7f;
	constexpr float PollSeconds = 0.001f;
	constexpr double TimeoutSeconds = 0.75;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderOwnSound MakeSound()
	{
		FWorldBuilderSamples Samples;
		Samples.Samples.Reserve(StoredFrames);
		for (int32 Frame = 0; Frame < StoredFrames; ++Frame)
		{
			const double Phase = UE_TWO_PI * (Frame % TonePeriod) / TonePeriod;
			Samples.Samples.Add(static_cast<int16>(FMath::RoundToInt(FMath::Sin(Phase) * Level)));
		}
		FWorldBuilderOwnSound Sound;
		Sound.Name = TEXT("Radio");
		Sound.Track = EWorldBuilderFilmTrack::Voice;
		Sound.Volume = PlayingVolume;
		Sound.Data = WorldBuilderSoundCodec::Pack(Samples, Sound.Track);
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
		}
		return Sound;
	}

	FWorldBuilderSoundOrigin MakeOrigin()
	{
		FWorldBuilderSoundOrigin Origin;
		Origin.FilePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() /
			TEXT("Source/RTS_Survival/WorldBuilder/Tests/Sounds/tone.wav"));
		Origin.Settings.Range = {OriginalStart, OriginalStart + StoredFrames};
		Origin.Settings.Track = EWorldBuilderFilmTrack::Voice;
		Origin.Settings.bIsLikeGame = false;
		return Origin;
	}

	bool WaitFor(FWorldBuilderSoundChange& Change, const TFunctionRef<bool()> Ended)
	{
		const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
		while (FPlatformTime::Seconds() < Deadline)
		{
			Change.Update();
			if (Ended())
			{
				return true;
			}
			FPlatformProcess::SleepNoStats(PollSeconds);
		}
		return false;
	}

	bool WaitUntilReady(FAutomationTestBase& Test, FWorldBuilderSoundChange& Change)
	{
		WaitFor(Change, [&Change] { return Change.GetIsReady() || not Change.GetError().IsEmpty(); });
		return Test.TestTrue(TEXT("The sound is available for listening and editing"), Change.GetIsReady());
	}

	bool HasAudibleSamples(const FWorldBuilderSoundDataPtr& Data)
	{
		FWorldBuilderSoundDecoder Decoder(Data);
		int16 Samples[PacketSamples * MaxChannels];
		Decoder.SeekTo(PacketSamples);
		const int32 Count = Decoder.Read(Samples, PacketSamples) * Decoder.GetChannels();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (FMath::Abs(static_cast<int32>(Samples[Index])) > 1)
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundChangeMetadataTest, "RTS.WorldBuilder.SoundChange.MetadataKeepsAudio",
	WorldBuilderSoundChangeTestsPrivate::Flags)

bool FWorldBuilderSoundChangeMetadataTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundChangeTestsPrivate;
	const FWorldBuilderOwnSound Sound = MakeSound();
	FWorldBuilderSoundChange Change;
	Change.Begin(Sound, {});
	Change.Finish();
	TestFalse(TEXT("Apply while reading does nothing"), Change.TakeResult().IsSet());
	if (not WaitUntilReady(*this, Change))
	{
		return false;
	}
	TestEqual(TEXT("The volume slider starts at the saved volume"), Change.GetSettings().Volume, PlayingVolume);
	Change.Change([](FWorldBuilderImportSettings& Settings)
	{
		Settings.Name = TEXT("RADIO");
		Settings.Track = EWorldBuilderFilmTrack::Music;
		Settings.Volume = 0.f;
	});
	Change.Finish();
	const TOptional<FWorldBuilderOwnSound> Result = Change.TakeResult();
	if (not TestTrue(TEXT("Changing the name, row and volume applies without waiting"), Result.IsSet() && not Change.GetIsPacking()))
	{
		return false;
	}
	TestTrue(TEXT("Existing pieces reference the same packed recording"), Result->Data == Sound.Data
		&& Result->Id.Equals(Sound.Id, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The name keeps the new capitals"), Result->Name.Equals(TEXT("RADIO"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("The map gets the new row and playback volume"), Result->Track == EWorldBuilderFilmTrack::Music && Result->Volume == 0.f);
	TestFalse(TEXT("The window only receives its result once"), Change.TakeResult().IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundChangeOriginTest, "RTS.WorldBuilder.SoundChange.CanRestoreTrimmedAudio",
	WorldBuilderSoundChangeTestsPrivate::Flags)

bool FWorldBuilderSoundChangeOriginTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundChangeTestsPrivate;
	FWorldBuilderSoundChange Change;
	const FWorldBuilderOwnSound Sound = MakeSound();
	const FWorldBuilderSoundOrigin Origin = MakeOrigin();
	Change.Begin(Sound, Origin);
	if (not WaitUntilReady(*this, Change))
	{
		return false;
	}
	TestTrue(TEXT("The original file shows parts outside the saved trim"), Change.GetHasFile()
		&& Change.GetSamples()->GetFrames() > StoredFrames && Change.GetSettings().Range == Origin.Settings.Range);
	Change.Change([](FWorldBuilderImportSettings& Settings)
	{
		Settings.Range = {0, EditFrames};
		Settings.Volume = 0.f;
	});
	Change.Finish();
	TestTrue(TEXT("Restoring samples starts a pack job"), Change.GetIsPacking());
	Change.Finish();
	Change.Change([](FWorldBuilderImportSettings& Settings) { Settings.Volume = 1.f; });
	WaitFor(Change, [&Change] { return not Change.GetIsPacking(); });
	const TOptional<FWorldBuilderOwnSound> Result = Change.TakeResult();
	if (not TestTrue(TEXT("Apply returns the longer sound"), Result.IsSet()))
	{
		return false;
	}
	TestTrue(TEXT("A longer sound gets new packed audio"), Result->Data && Result->Data->SampleCount == EditFrames
		&& not Result->Id.Equals(Sound.Id, ESearchCase::CaseSensitive));
	TestEqual(TEXT("Moving the trim start back also moves the timeline source back"), Change.GetStartMoved(),
		-static_cast<float>(OriginalStart) / SampleRate);
	TestTrue(TEXT("Volume is stored once and can be turned up again"), Result->Volume == 0.f && HasAudibleSamples(Result->Data)
		&& Change.MakeOrigin().IsSet()
		&& Change.MakeOrigin()->Settings.Volume == 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundChangeFallbackTest, "RTS.WorldBuilder.SoundChange.FallsBackToMapAudio",
	WorldBuilderSoundChangeTestsPrivate::Flags)

bool FWorldBuilderSoundChangeFallbackTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundChangeTestsPrivate;
	FWorldBuilderSoundChange Change;
	FWorldBuilderSoundOrigin Origin = MakeOrigin();
	Origin.Settings.Range.Start = 0;
	Origin.Settings.bIsLikeGame = true;
	Change.Begin(MakeSound(), Origin);
	if (not WaitUntilReady(*this, Change))
	{
		return false;
	}
	TestTrue(TEXT("A file that disagrees with the saved trim leaves only the map's sound available"),
		not Change.GetHasFile() && not Change.MakeOrigin().IsSet() && Change.GetSamples()->GetFrames() == StoredFrames);
	TestTrue(TEXT("The map sound starts with its whole range and its existing sound baked in"),
		Change.GetSettings().Range == FWorldBuilderSampleRange{0, StoredFrames} && not Change.GetSettings().bIsLikeGame
		&& Change.GetSettings().FadeIn == 0.f && Change.GetSettings().FadeOut == 0.f);
	Change.Change([](FWorldBuilderImportSettings& Settings)
	{
		Settings.Range = {MAX_int32, MIN_int32};
		Settings.Volume = NaN;
		Settings.FadeIn = Infinity;
		Settings.FadeOut = NaN;
		Settings.bIsLikeGame = true;
	});
	const FWorldBuilderImportSettings& Settings = Change.GetSettings();
	TestTrue(TEXT("Bad values leave a playable range and sensible levels"), Settings.Range.End == StoredFrames
		&& Settings.Range.Num() == FMath::RoundToInt(MinSeconds * SampleRate) && Settings.Volume == 1.f
		&& Settings.FadeIn == 0.f && Settings.FadeOut == 0.f && not Settings.bIsLikeGame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundChangeDamagedTest, "RTS.WorldBuilder.SoundChange.RejectsDamagedData",
	WorldBuilderSoundChangeTestsPrivate::Flags)

bool FWorldBuilderSoundChangeDamagedTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundChangeTestsPrivate;
	const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
	Data->SampleCount = MAX_int32;
	FWorldBuilderOwnSound Sound;
	Sound.Data = Data;
	FWorldBuilderSoundChange Change;
	Change.Begin(Sound, {});
	TestTrue(TEXT("An unreadable recording reports a problem"), WaitFor(Change, [&Change] { return not Change.GetError().IsEmpty(); }));
	Change.Finish();
	TestTrue(TEXT("A damaged recording cannot be applied"), not Change.GetIsReady() && not Change.GetIsPacking() && not Change.TakeResult());
	return true;
}

#endif
