// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Async/Async.h"
#include "Engine/World.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmLibrary.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilmShow.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMatchFilm.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderOwnSoundWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSamples.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"

#include <limits>

namespace WorldBuilderOwnSoundPlayTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 Stereo = 2;
	constexpr int32 TestFrames = PacketSamples * 6;
	constexpr int32 MiddleFrame = TestFrames / 2 + 17;
	constexpr int32 ReadFrames = PacketSamples / 2;
	constexpr int32 ReadSamples = ReadFrames * Stereo;
	constexpr int32 SampleBytes = sizeof(int16);
	constexpr int32 SamplesPerCycle = 120;
	constexpr int32 LeftAmplitude = 14000;
	constexpr int32 RightAmplitude = 6500;
	constexpr float OwnVolume = 0.5f;
	constexpr float MusicFadeSeconds = 0.5f;
	constexpr float FilmSeconds = 2.f;
	constexpr float LaterSeconds = 1.f;
	constexpr int32 Intro = 0;

	FWorldBuilderOwnSound MakeOwnSound()
	{
		FWorldBuilderOwnSound Sound;
		Sound.Name = TEXT("Bridge Radio");
		Sound.Track = EWorldBuilderFilmTrack::Music;
		Sound.Volume = OwnVolume;
		Sound.Data = Async(EAsyncExecution::ThreadPool, []
		{
			FWorldBuilderSamples PCM;
			PCM.Channels = Stereo;
			PCM.Samples.Reserve(TestFrames * Stereo);
			for (int32 Frame = 0; Frame < TestFrames; ++Frame)
			{
				const float Phase = UE_TWO_PI * static_cast<float>(Frame) / SamplesPerCycle;
				PCM.Samples.Add(static_cast<int16>(LeftAmplitude * FMath::Sin(Phase)));
				PCM.Samples.Add(static_cast<int16>(RightAmplitude * FMath::Cos(Phase)));
			}
			return WorldBuilderSoundCodec::Pack(PCM, EWorldBuilderFilmTrack::Music);
		}).Get();
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
		}
		return Sound;
	}

	UWorldBuilderSoundList* MakeGameList()
	{
		UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
		FWorldBuilderSound& Sound = Sounds->Sounds.AddDefaulted_GetRef();
		Sound.Id = TEXT("GameSong");
		Sound.Name = FText::FromString(TEXT("Game Song"));
		Sound.Kind = EWorldBuilderSoundKind::Music;
		Sound.Seconds = FilmSeconds;
		Sound.bLoops = true;
		Sound.Peaks = {MAX_uint8};
		return Sounds;
	}

	FWorldBuilderFilmClip MakeClip(const FWorldBuilderOwnSound& Sound)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = Sound.Track;
		Clip.SoundId = Sound.Id;
		Clip.Seconds = Sound.GetSeconds();
		Clip.Film = Intro;
		return Clip;
	}

	bool MatchesPCM(const TArray<uint8>& Bytes, const TArray<int16>& Reference, const int32 FirstSample, const int32 Samples)
	{
		return Bytes.Num() == Samples * SampleBytes && Reference.IsValidIndex(FirstSample)
			&& Reference.IsValidIndex(FirstSample + Samples - 1)
			&& FMemory::Memcmp(Bytes.GetData(), Reference.GetData() + FirstSample, Bytes.Num()) == 0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundFindTest, "RTS.WorldBuilder.OwnSound.Find",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundFindTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	const TArray<FWorldBuilderOwnSound> OwnSounds = {MakeOwnSound()};
	const UWorldBuilderSoundList* const Sounds = MakeGameList();
	const TOptional<FWorldBuilderFoundSound> Own = WorldBuilderSoundFinder::Find(OwnSounds[0].Id, nullptr, OwnSounds);
	if (TestTrue(TEXT("An imported sound is available without the catalog"), Own.IsSet()))
	{
		TestEqual(TEXT("An imported sound uses the player's name"), Own->GetName().ToString(), OwnSounds[0].Name);
		TestEqual(TEXT("The recording can be trimmed to its full length"), Own->GetTrimSeconds(), OwnSounds[0].GetSeconds());
		TestEqual(TEXT("The recording has a waveform"), Own->GetPeaks().Num(), WorldBuilderOwnSoundLimits::PeakCount);
		TestEqual(TEXT("The sound has its own gain"), Own->GetVolume(), OwnVolume);
	}
	const TOptional<FWorldBuilderFoundSound> Game = WorldBuilderSoundFinder::Find(TEXT("GameSong"), Sounds, OwnSounds);
	if (TestTrue(TEXT("Built-in sounds remain available"), Game.IsSet()))
	{
		TestEqual(TEXT("A loop keeps its length for display"), Game->GetSeconds(), FilmSeconds);
		TestEqual(TEXT("A loop can be trimmed beyond its first turn"), Game->GetTrimSeconds(), 0.f);
	}
	TestFalse(TEXT("Changing the spelling of an id never finds a different sound"),
	          WorldBuilderSoundFinder::Find(TEXT("gamesong"), Sounds, OwnSounds).IsSet());
	TestFalse(TEXT("An empty map and catalog contain no sounds"), WorldBuilderSoundFinder::Find(TEXT("missing"), nullptr, {}).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundLibraryTest, "RTS.WorldBuilder.OwnSound.Library",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundLibraryTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	TArray<FWorldBuilderOwnSound> OwnSounds = {MakeOwnSound()};
	const UWorldBuilderSoundList* const Sounds = MakeGameList();
	const TArray<FWorldBuilderLibraryItem> Items = WorldBuilderFilmLibrary::MakeAll(Sounds, OwnSounds);
	const TArray<int32> Music = WorldBuilderFilmLibrary::Search(Items, FString(), EWorldBuilderFilmTrack::Music);
	if (not TestEqual(TEXT("Both songs appear on the music track"), Music.Num(), 2) || not Items.IsValidIndex(Music[0]))
	{
		return false;
	}
	const FWorldBuilderLibraryItem& Own = Items[Music[0]];
	TestEqual(TEXT("The recording is listed before the game's music"), Own.Name.ToString(), OwnSounds[0].Name);
	TestEqual(TEXT("Dragging the recording keeps its id"), Own.Clip.SoundId, OwnSounds[0].Id);
	TestEqual(TEXT("The new piece covers the recording"), Own.Clip.Seconds, OwnSounds[0].GetSeconds());
	const float Fade = FMath::Min(MusicFadeSeconds, Own.Clip.Seconds);
	TestEqual(TEXT("Music comes in with its usual fade"), Own.Clip.FadeIn, Fade);
	TestEqual(TEXT("Music goes out with its usual fade"), Own.Clip.FadeOut, Fade);
	const TArray<int32> Group = WorldBuilderFilmLibrary::Search(Items, TEXT("my sounds"), {});
	TestTrue(TEXT("Searching My sounds finds the player's recording"), Group.Num() == 1 && Group[0] == Music[0]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundLibraryKeyTest, "RTS.WorldBuilder.OwnSound.LibraryRefresh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundLibraryKeyTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	TArray<FWorldBuilderOwnSound> OwnSounds = {MakeOwnSound()};
	const TArray<FWorldBuilderLibraryItem> Items = WorldBuilderFilmLibrary::MakeAll(MakeGameList(), OwnSounds);
	TestTrue(TEXT("The same list can keep its current rows"), WorldBuilderFilmLibrary::GetHasSameOwnSounds(Items, OwnSounds));
	const FString Name = OwnSounds[0].Name;
	OwnSounds[0].Name = Name.ToUpper();
	TestFalse(TEXT("A change of capitals refreshes the name"), WorldBuilderFilmLibrary::GetHasSameOwnSounds(Items, OwnSounds));
	OwnSounds[0].Name = Name;
	OwnSounds[0].Track = EWorldBuilderFilmTrack::Voice;
	TestFalse(TEXT("A track change refreshes the list"), WorldBuilderFilmLibrary::GetHasSameOwnSounds(Items, OwnSounds));
	TestFalse(TEXT("Undoing the import removes the line"), WorldBuilderFilmLibrary::GetHasSameOwnSounds(Items, {}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundWaveSeekTest, "RTS.WorldBuilder.OwnSound.WaveSeek",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundWaveSeekTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	const FWorldBuilderOwnSound Sound = MakeOwnSound();
	const float Offset = static_cast<float>(MiddleFrame) / WorldBuilderOwnSoundLimits::SampleRate;
	UWorldBuilderOwnSoundWave* const Start = UWorldBuilderOwnSoundWave::Make(GetTransientPackage(), Sound, 0.f);
	UWorldBuilderOwnSoundWave* const Middle = UWorldBuilderOwnSoundWave::Make(GetTransientPackage(), Sound, Offset);
	if (not TestNotNull(TEXT("The recording plays from its start"), Start)
		|| not TestNotNull(TEXT("The recording plays from the middle"), Middle))
	{
		return false;
	}
	FWorldBuilderSoundDecoder Decoder(Sound.Data);
	TArray<int16> Reference;
	Reference.SetNumZeroed(TestFrames * Stereo);
	TestEqual(TEXT("The recording has stereo frames to compare"), Decoder.GetChannels(), Stereo);
	TestEqual(TEXT("The entire recording decodes"), Decoder.Read(Reference.GetData(), TestFrames), TestFrames);
	TestEqual(TEXT("The wave keeps the stereo channels"), Start->NumChannels, Stereo);
	TestEqual(TEXT("The wave plays at the recording rate"), Start->GetSampleRateForCurrentPlatform(),
	          static_cast<float>(WorldBuilderOwnSoundLimits::SampleRate));
	TestEqual(TEXT("Only the remaining part plays after a jump"), Middle->Duration, Sound.GetSeconds() - Offset);
	TArray<uint8> Bytes;
	TestEqual(TEXT("A callback counts both channels"), Start->OnGeneratePCMAudio(Bytes, ReadSamples), ReadSamples);
	TestTrue(TEXT("Playback begins with the first interleaved samples"), MatchesPCM(Bytes, Reference, 0, ReadSamples));
	TestEqual(TEXT("A jump still fills the buffer"), Middle->OnGeneratePCMAudio(Bytes, ReadSamples), ReadSamples);
	TestTrue(TEXT("A jump starts at the selected frame"), MatchesPCM(Bytes, Reference, MiddleFrame * Stereo, ReadSamples));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundWaveEndTest, "RTS.WorldBuilder.OwnSound.WaveEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundWaveEndTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	const FWorldBuilderOwnSound Sound = MakeOwnSound();
	constexpr int32 TailFrames = ReadFrames / 2;
	constexpr float NearEnd = static_cast<float>(TestFrames - TailFrames) / WorldBuilderOwnSoundLimits::SampleRate;
	UWorldBuilderOwnSoundWave* const Wave = UWorldBuilderOwnSoundWave::Make(GetTransientPackage(), Sound, NearEnd);
	if (not TestNotNull(TEXT("The last part can still be heard"), Wave))
	{
		return false;
	}
	TArray<uint8> Bytes;
	TestEqual(TEXT("The callback leaves room for silence after the last frame"), Wave->OnGeneratePCMAudio(Bytes, ReadSamples), ReadSamples);
	TArray<uint8> Silence;
	Silence.SetNumZeroed(ReadSamples * SampleBytes);
	if (TestEqual(TEXT("The PCM buffer includes the whole request"), Bytes.Num(), Silence.Num()))
	{
		const int32 TailBytes = TailFrames * Stereo * SampleBytes;
		TestTrue(TEXT("The recording is still audible before the end"), FMemory::Memcmp(Bytes.GetData(), Silence.GetData(), TailBytes) != 0);
		TestTrue(TEXT("The buffer ends in silence"),
		         FMemory::Memcmp(Bytes.GetData() + TailBytes, Silence.GetData(), Silence.Num() - TailBytes) == 0);
	}
	TestEqual(TEXT("The next callback still supplies samples"), Wave->OnGeneratePCMAudio(Bytes, ReadSamples), ReadSamples);
	TestTrue(TEXT("The film hears silence until it removes the piece"), Bytes == Silence);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundWaveRejectTest, "RTS.WorldBuilder.OwnSound.WaveRejectsBadInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundWaveRejectTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	FWorldBuilderOwnSound Sound = MakeOwnSound();
	UObject* const Outer = GetTransientPackage();
	TestNull(TEXT("Playback cannot begin at the exact end"), UWorldBuilderOwnSoundWave::Make(Outer, Sound, Sound.GetSeconds()));
	TestNull(TEXT("NaN cannot be used as a playhead"), UWorldBuilderOwnSoundWave::Make(Outer, Sound, std::numeric_limits<float>::quiet_NaN()));
	TestNull(TEXT("Infinity cannot be used as a playhead"), UWorldBuilderOwnSoundWave::Make(Outer, Sound, std::numeric_limits<float>::infinity()));
	if (not TestTrue(TEXT("The recording is available to damage"), Sound.Data.IsValid()))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Damaged = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>(*Sound.Data);
	Damaged->SampleCount = MAX_int32;
	Sound.Data = Damaged;
	TestNull(TEXT("An impossible frame count cannot play"), UWorldBuilderOwnSoundWave::Make(Outer, Sound, 0.f));
	Damaged->SampleCount = TestFrames;
	Damaged->Packets.Reset();
	TestNull(TEXT("A recording with missing packets cannot play"), UWorldBuilderOwnSoundWave::Make(Outer, Sound, 0.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundSilentFilmTest, "RTS.WorldBuilder.OwnSound.FilmWithoutAudio",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundSilentFilmTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	UWorld* const World = NewObject<UWorld>();
	World->bAllowAudioPlayback = false;
	UWorldBuilderFilmShow* const Show = NewObject<UWorldBuilderFilmShow>(World);
	TArray<FWorldBuilderOwnSound> OwnSounds = {MakeOwnSound()};
	Show->Begin(*World, {MakeClip(OwnSounds[0])}, OwnSounds, FilmSeconds, {});
	OwnSounds.Reset();
	Show->ShowAt(0.f, true);
	Show->ShowAt(0.f, false);
	Show->ShowAt(LaterSeconds, true);
	Show->ShowAt(0.f, true);
	TestTrue(TEXT("The film keeps playing without audio"), Show->GetIsShowing());
	TestEqual(TEXT("The film creates no audio component"), Show->GetSoundCount(), 0);
	Show->End(0.f);
	TestFalse(TEXT("The film can still be stopped"), Show->GetIsShowing());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundMatchFlightTest, "RTS.WorldBuilder.OwnSound.LocalFlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundMatchFlightTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	FWorldBuilderMission Map;
	Map.OwnSounds.Add(MakeOwnSound());
	Map.Shots.AddDefaulted_GetRef().Seconds = FilmSeconds;
	Map.FilmClips.Add(MakeClip(Map.OwnSounds[0]));
	const FWorldBuilderFilm Film = FWorldBuilderMatchFilm::MakeFlight(Map, Intro, [](const FVector2D&) { return 0.0; });
	Map.OwnSounds.Reset();
	if (TestEqual(TEXT("The local flight keeps its sound piece"), Film.Clips.Num(), 1))
	{
		const TOptional<FWorldBuilderFoundSound> Sound = WorldBuilderSoundFinder::Find(Film.Clips[0].SoundId, nullptr, Film.OwnSounds);
		TestTrue(TEXT("The local PC can play the recording after the map goes away"), Sound.IsSet() && Sound->GetSeconds() > 0.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundTimelineNameTest, "RTS.WorldBuilder.OwnSound.TimelineName",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnSoundTimelineNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundPlayTestsPrivate;
	TArray<FWorldBuilderOwnSound> OwnSounds = {MakeOwnSound()};
	const FWorldBuilderFilmClip Clip = MakeClip(OwnSounds[0]);
	TestEqual(TEXT("The timeline uses the imported name"), WorldBuilderFilmLibrary::GetClipName(Clip, nullptr, OwnSounds).ToString(),
	          OwnSounds[0].Name);
	OwnSounds[0].Name = TEXT("Bridge Radio Take Two");
	TestEqual(TEXT("Renaming the recording updates the piece's name"),
	          WorldBuilderFilmLibrary::GetClipName(Clip, nullptr, OwnSounds).ToString(), OwnSounds[0].Name);
	TestEqual(TEXT("Deleting the recording leaves the usual missing sound label"),
	          WorldBuilderFilmLibrary::GetClipName(Clip, nullptr, {}).ToString(), FString(TEXT("Missing sound")));
	return true;
}

#endif
