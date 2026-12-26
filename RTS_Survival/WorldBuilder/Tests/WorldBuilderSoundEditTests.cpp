// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundEdit.h"

namespace WorldBuilderSoundEditTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	using ETrack = EWorldBuilderFilmTrack;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FramesPerMs = SampleRate / 1000;
	constexpr int16 Loud = 12000;
	constexpr int16 Background = 30;
	constexpr int16 Quiet = 1000;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderSamples MakeMono(const int32 Milliseconds, const int16 Value = 0)
	{
		FWorldBuilderSamples Sound;
		Sound.Samples.Init(Value, Milliseconds * FramesPerMs);
		return Sound;
	}

	void Fill(FWorldBuilderSamples& Sound, const int32 FirstMs, const int32 EndMs, const int16 Value = Loud)
	{
		for (int32 Index = FirstMs * FramesPerMs; Index < EndMs * FramesPerMs; ++Index)
		{
			Sound.Samples[Index] = Value;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditTrimTest, "RTS.WorldBuilder.SoundEdit.TrimNoisyEnds",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditTrimTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	FWorldBuilderSamples Sound = MakeMono(1000, Background);
	Fill(Sound, 300, 600);
	const FWorldBuilderSampleRange Found = WorldBuilderSoundEdit::FindSound(Sound);
	TestEqual(TEXT("Trim keeps 50 ms ahead of the sound"), Found.Start, 250 * FramesPerMs);
	TestEqual(TEXT("Trim keeps 150 ms behind the sound"), Found.End, 750 * FramesPerMs);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditTrimSilenceTest, "RTS.WorldBuilder.SoundEdit.KeepsSilentRecording",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditTrimSilenceTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	const FWorldBuilderSamples Sound = MakeMono(500);
	const FWorldBuilderSampleRange Found = WorldBuilderSoundEdit::FindSound(Sound);
	TestEqual(TEXT("A silent recording keeps its length when trimmed"), Found.Num(), Sound.GetFrames());
	TestEqual(TEXT("An empty file has nothing to trim"), WorldBuilderSoundEdit::FindSound({}).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditPiecesTest, "RTS.WorldBuilder.SoundEdit.SplitOnLongPauses",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditPiecesTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	FWorldBuilderSamples Sound = MakeMono(1700);
	Fill(Sound, 0, 150);
	Fill(Sound, 499, 649);
	Fill(Sound, 999, 1149);
	Fill(Sound, 1499, 1648);
	constexpr int32 PieceLimit = 5;
	const TArray<FWorldBuilderSampleRange> Parts = WorldBuilderSoundEdit::FindPieces(Sound, PieceLimit);
	if (not TestEqual(TEXT("A 350 ms pause splits the sound but a 349 ms pause does not"), Parts.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("The first two lines stay together"), Parts[0].End, 649 * FramesPerMs);
	TestEqual(TEXT("A line of 150 ms stays and a blip of 149 ms goes"), Parts[1].Num(), 150 * FramesPerMs);
	TestTrue(TEXT("Silence produces no pieces"), WorldBuilderSoundEdit::FindPieces(MakeMono(500), PieceLimit).IsEmpty());
	TestTrue(TEXT("A limit of zero produces no pieces"), WorldBuilderSoundEdit::FindPieces(Sound, 0).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditBridgeTest, "RTS.WorldBuilder.SoundEdit.BridgeShortestPauses",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditBridgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	FWorldBuilderSamples Sound = MakeMono(2000);
	Fill(Sound, 0, 200);
	Fill(Sound, 1000, 1200);
	Fill(Sound, 1550, 1750);
	const TArray<FWorldBuilderSampleRange> Parts = WorldBuilderSoundEdit::FindPieces(Sound, 2);
	if (not TestEqual(TEXT("The split fits the number of pieces left"), Parts.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("The long pause stays between pieces"), Parts[0].End, 200 * FramesPerMs);
	TestEqual(TEXT("The short pause stays inside the second piece"), Parts[1].Start, 1000 * FramesPerMs);
	TestEqual(TEXT("The second piece still includes the whole last line"), Parts[1].End, 1750 * FramesPerMs);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditCutTest, "RTS.WorldBuilder.SoundEdit.CutClampsFrameIndexes",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditCutTest::RunTest(const FString&)
{
	const FWorldBuilderSamples Sound{{11, 12, 21, 22, 31, 32}, 2};
	const FWorldBuilderSamples FromStart = WorldBuilderSoundEdit::Cut(Sound, {MIN_int32, 1});
	const FWorldBuilderSamples ToEnd = WorldBuilderSoundEdit::Cut(Sound, {1, MAX_int32});
	const TArray<int16> First = {11, 12};
	const TArray<int16> Rest = {21, 22, 31, 32};
	TestEqual(TEXT("Cut keeps both channels"), FromStart.Channels, Sound.Channels);
	TestTrue(TEXT("Cut clamps the start and keeps the first stereo frame"), FromStart.Samples == First);
	TestTrue(TEXT("Cut clamps the end and keeps the rest of the stereo frames"), ToEnd.Samples == Rest);
	TestTrue(TEXT("A backwards selection is empty"), WorldBuilderSoundEdit::Cut(Sound, {2, 1}).Samples.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditFadeTest, "RTS.WorldBuilder.SoundEdit.SoftensCutEdges",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditFadeTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	FWorldBuilderSamples Sound = MakeMono(500, Loud);
	WorldBuilderSoundEdit::Fade(Sound, NaN, Infinity);
	TestEqual(TEXT("The cut starts from silence even without a usable fade time"), Sound.Samples[0], static_cast<int16>(0));
	TestEqual(TEXT("The cut ends at silence even without a usable fade time"), Sound.Samples.Last(), static_cast<int16>(0));
	TestTrue(TEXT("The minimum fade rises over several samples"), Sound.Samples[1] > 0 && Sound.Samples[1] < Loud);
	TestEqual(TEXT("The middle of the sound stays at the same volume"), Sound.Samples[250 * FramesPerMs], Loud);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditAmplifyTest, "RTS.WorldBuilder.SoundEdit.GainSaturates",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditAmplifyTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	FWorldBuilderSamples Sound{{Quiet, Loud, -Loud}};
	const TArray<int16> Original = Sound.Samples;
	WorldBuilderSoundEdit::Amplify(Sound, NaN);
	WorldBuilderSoundEdit::Amplify(Sound, Infinity);
	TestTrue(TEXT("An unusable volume keeps the recording"), Sound.Samples == Original);
	constexpr float Gain = 4.f;
	WorldBuilderSoundEdit::Amplify(Sound, Gain);
	const TArray<int16> Expected = {static_cast<int16>(Quiet * Gain), MAX_int16, MIN_int16};
	TestTrue(TEXT("Loud peaks cannot wrap around"), Sound.Samples == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditGatedGainTest, "RTS.WorldBuilder.SoundEdit.GainFollowsLoudParts",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditGatedGainTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	const FWorldBuilderSamples Original = MakeMono(1200, Quiet);
	FWorldBuilderSamples WithPause = MakeMono(4000, Background);
	Fill(WithPause, 1400, 2600, Quiet);
	const float VoiceGain = WorldBuilderSoundEdit::GetGainLikeGame(Original, ETrack::Voice);
	const float MusicGain = WorldBuilderSoundEdit::GetGainLikeGame(Original, ETrack::Music);
	const float SoundGain = WorldBuilderSoundEdit::GetGainLikeGame(Original, ETrack::Sound);
	const float PausedGain = WorldBuilderSoundEdit::GetGainLikeGame(WithPause, ETrack::Voice);
	constexpr float GainTolerance = 0.6f;
	constexpr float ExpectedMusicGain = 3.28f;
	constexpr float ExpectedVoiceGain = 4.13f;
	constexpr float ExpectedSoundGain = 4.63f;
	constexpr float TargetTolerance = 0.1f;
	TestTrue(TEXT("Quiet room noise leaves the speech at about the same volume"), FMath::IsNearlyEqual(PausedGain, VoiceGain, GainTolerance));
	TestTrue(TEXT("Voice sits at about -18 dBFS RMS"), FMath::IsNearlyEqual(VoiceGain, ExpectedVoiceGain, TargetTolerance));
	TestTrue(TEXT("Music sits at about -20 dBFS RMS"), FMath::IsNearlyEqual(MusicGain, ExpectedMusicGain, TargetTolerance));
	TestTrue(TEXT("Effects sit at about -17 dBFS RMS"), FMath::IsNearlyEqual(SoundGain, ExpectedSoundGain, TargetTolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditGainLimitTest, "RTS.WorldBuilder.SoundEdit.GainLeavesHeadroom",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditGainLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	constexpr float PeakCeiling = 0.89125094f;
	FWorldBuilderSamples Sound = MakeMono(700, Quiet);
	Sound.Samples.Last() = MIN_int16;
	WorldBuilderSoundEdit::Amplify(Sound, WorldBuilderSoundEdit::GetGainLikeGame(Sound, ETrack::Sound));
	TestTrue(TEXT("One loud transient still leaves headroom"), Sound.Samples.Last() >= MIN_int16 * PeakCeiling);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditGainBoostTest, "RTS.WorldBuilder.SoundEdit.GainCapsQuietBoost",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditGainBoostTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	constexpr int16 Faint = 40;
	constexpr float ExpectedBoost = 7.94f;
	constexpr float BoostTolerance = 0.01f;
	const float Gain = WorldBuilderSoundEdit::GetGainLikeGame(MakeMono(500, Faint), ETrack::Music);
	TestTrue(TEXT("A faint recording gets at most 18 dB of boost"), FMath::IsNearlyEqual(Gain, ExpectedBoost, BoostTolerance));
	TestEqual(TEXT("Silence has no boost"), WorldBuilderSoundEdit::GetGainLikeGame(MakeMono(500), ETrack::Music), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditPeaksTest, "RTS.WorldBuilder.SoundEdit.WaveformShowsBothChannels",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditPeaksTest::RunTest(const FString&)
{
	const FWorldBuilderSamples Sound{{0, MIN_int16 / 4, MIN_int16, 0}, 2};
	const TArray<uint8> Expected = {128, MAX_uint8};
	TestTrue(TEXT("A quarter-height peak is drawn at half height"), WorldBuilderSoundEdit::MakePeaks(Sound, 2) == Expected);
	TestTrue(TEXT("An empty file has no waveform"), WorldBuilderSoundEdit::MakePeaks({}, 2).IsEmpty());
	TestTrue(TEXT("A negative bar count gives no waveform"), WorldBuilderSoundEdit::MakePeaks(Sound, -1).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditTrackWordsTest, "RTS.WorldBuilder.SoundEdit.TrackFromWords",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditTrackWordsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	TestTrue(TEXT("Mixed-case briefing gets the voice track"), WorldBuilderSoundEdit::GuessTrack(TEXT("2_Briefing_FINAL.wav"), {}) == ETrack::Voice);
	TestTrue(TEXT("A whole word after a hyphen counts"), WorldBuilderSoundEdit::GuessTrack(TEXT("night-March.ogg"), {}) == ETrack::Music);
	TestTrue(TEXT("Folders and pieces of words do not count"),
		WorldBuilderSoundEdit::GuessTrack(TEXT("music/avoid_post_lineage.wav"), {}) == ETrack::Sound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditSpeechTest, "RTS.WorldBuilder.SoundEdit.TrackFromSpeechPauses",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditSpeechTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	FWorldBuilderSamples Sound = MakeMono(2600, Loud);
	Fill(Sound, 300, 450, 0);
	Fill(Sound, 800, 950, 0);
	Fill(Sound, 1600, 1750, 0);
	TestTrue(TEXT("An unnamed recording with short pauses goes with voices"),
		WorldBuilderSoundEdit::GuessTrack(TEXT("take17.wav"), Sound) == ETrack::Voice);
	TestTrue(TEXT("An explicit effects name takes precedence over the pauses"),
		WorldBuilderSoundEdit::GuessTrack(TEXT("sfx_take17.wav"), Sound) == ETrack::Sound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditMusicTest, "RTS.WorldBuilder.SoundEdit.TrackFromContinuousSound",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditMusicTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	constexpr int32 LongRecordingMs = 46000;
	FWorldBuilderSamples Sound = MakeMono(LongRecordingMs, Loud);
	TestTrue(TEXT("A long continuous recording goes with music"), WorldBuilderSoundEdit::GuessTrack(TEXT("take17.wav"), Sound) == ETrack::Music);
	Fill(Sound, LongRecordingMs / 2, LongRecordingMs, 0);
	TestTrue(TEXT("A long recording with a lot of silence goes with effects"),
		WorldBuilderSoundEdit::GuessTrack(TEXT("take17.wav"), Sound) == ETrack::Sound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundEditNameTest, "RTS.WorldBuilder.SoundEdit.NameFromFile",
	WorldBuilderSoundEditTestsPrivate::Flags)

bool FWorldBuilderSoundEditNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundEditTestsPrivate;
	TestTrue(TEXT("The title drops its track number and keeps the original capitals"),
		WorldBuilderSoundEdit::MakeName(TEXT("D:/folder/03 - night_march_FINAL.mp3")).Equals(TEXT("Night march FINAL"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("A number inside the first word stays"),
		WorldBuilderSoundEdit::MakeName(TEXT("2nd_take.wav")).Equals(TEXT("2nd take"), ESearchCase::CaseSensitive));
	TestFalse(TEXT("A file without a usable name gets a title"), WorldBuilderSoundEdit::MakeName(TEXT("___ .mp3")).IsEmpty());
	const FString LongName = FString::ChrN(MaxNameLength + 1, TEXT('A')) + TEXT(".ogg");
	TestEqual(TEXT("A long name fits in the map"), WorldBuilderSoundEdit::MakeName(LongName).Len(), MaxNameLength);
	return true;
}

#endif
