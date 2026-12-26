// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilmShow.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderOwnSoundWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSamples.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "WorldBuilderTestChecks.h"

/**
 * These ask the mixer what it still plays, not the film what it thinks it plays. They need one: run them with
 * WB_SOUND=-deterministicaudio, without it they only say so.
 */
namespace WorldBuilderFilmSoundStopTestsPrivate
{
	constexpr float FilmSeconds = 2.f;
	constexpr float SoundSeconds = 20.f;
	constexpr int32 Presses = 6;
	constexpr int32 SamplesPerCycle = 120;
	constexpr int32 Amplitude = 9000;

	FWorldBuilderOwnSound MakeLongSound()
	{
		FWorldBuilderSamples PCM;
		PCM.Channels = 1;
		const int32 Frames = static_cast<int32>(SoundSeconds) * WorldBuilderOwnSoundLimits::SampleRate;
		PCM.Samples.Reserve(Frames);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			PCM.Samples.Add(static_cast<int16>(Amplitude * FMath::Sin(UE_TWO_PI * (Frame % SamplesPerCycle) / SamplesPerCycle)));
		}
		FWorldBuilderOwnSound Sound;
		Sound.Name = TEXT("Long");
		Sound.Track = EWorldBuilderFilmTrack::Sound;
		Sound.Data = WorldBuilderSoundCodec::Pack(PCM, EWorldBuilderFilmTrack::Sound);
		Sound.Id = Sound.Data ? WorldBuilderOwnSounds::MakeId(*Sound.Data) : FString();
		return Sound;
	}

	TArray<FString> ListGameSounds()
	{
		TArray<FString> Ids;
		const UWorldBuilderSoundList* const List = UWorldBuilderSoundList::Get();
		if (not IsValid(List))
		{
			return Ids;
		}
		TSet<EWorldBuilderSoundKind> Kinds;
		for (const FWorldBuilderSound& Sound : List->Sounds)
		{
			if (Sound.Seconds > FilmSeconds && not Kinds.Contains(Sound.Kind))
			{
				Kinds.Add(Sound.Kind);
				Ids.Add(Sound.Id);
			}
		}
		return Ids;
	}

	/** Lets the mixer do one frame. @return How many sounds of this world it still plays. */
	int32 CountHeard(FAudioDevice& Device, const UWorld& World)
	{
		constexpr bool bOnlyOwn = false;
		Device.Update(true);
		return WorldBuilderTestChecks::CountSoundsInMixer(World, bOnlyOwn).Get(INDEX_NONE);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmSoundStopTest, "RTS.WorldBuilder.FilmSound.MixerIsQuietAfterStop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmSoundStopTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmSoundStopTestsPrivate;
	FAudioDevice* const Device = GEngine->GetMainAudioDeviceRaw();
	if (not Device)
	{
		AddInfo(TEXT("There is no mixer to ask"));
		return true;
	}
	UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false);
	const TArray<FWorldBuilderOwnSound> OwnSounds = {MakeLongSound()};
	TArray<FString> Ids = ListGameSounds();
	Ids.Add(OwnSounds[0].Id);
	for (const FString& Id : Ids)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = EWorldBuilderFilmTrack::Sound;
		Clip.SoundId = Id;
		Clip.Seconds = SoundSeconds;
		UWorldBuilderFilmShow* const Show = NewObject<UWorldBuilderFilmShow>(World);
		Show->Begin(*World, {Clip}, OwnSounds, FilmSeconds, {});
		Show->ShowAt(0.f, true);
		TestEqual(Id + TEXT(" is heard"), CountHeard(*Device, *World), 1);
		Show->ShowAt(FilmSeconds, false);
		CountHeard(*Device, *World);
		TestEqual(Id + TEXT(" stops where the film ends"), CountHeard(*Device, *World), 0);
		for (int32 Press = 0; Press < Presses; ++Press)
		{
			Show->ShowAt(0.f, true);
			Show->ShowAt(0.f, false);
		}
		Show->ShowAt(0.f, true);
		CountHeard(*Device, *World);
		TestEqual(Id + TEXT(" does not stack"), CountHeard(*Device, *World), 1);
		Show->End(0.f);
		CountHeard(*Device, *World);
		TestEqual(Id + TEXT(" stops with the film"), CountHeard(*Device, *World), 0);
	}
	World->DestroyWorld(false);
	return true;
}

#endif
