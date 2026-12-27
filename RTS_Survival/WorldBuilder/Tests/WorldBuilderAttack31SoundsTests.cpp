// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderOwnSoundWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSampleWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"

namespace WorldBuilderAttack31SoundsPrivate
{
	using ETrack = EWorldBuilderFilmTrack;
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 StereoChannels = 2;
	constexpr int32 TonePeriod = 120;
	constexpr int16 TonePeak = 12000;
	constexpr int32 ShortToneFrames = SampleRate / 4;

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Sound edits"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			Editor.GetFilms().SetHasMagnet(false);
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	struct FDropFolder
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / (TEXT("Attack31Sounds_") + FGuid::NewGuid().ToString());
		TArray<FString> MadeFiles;

		~FDropFolder()
		{
			IFileManager& Files = IFileManager::Get();
			for (const FString& File : MadeFiles)
			{
				Files.Delete(*File, false);
			}
			Files.DeleteDirectory(*Path, false, false);
		}

		bool Write(const int32 Count)
		{
			const FString Fixture = FPaths::ProjectDir() / TEXT("Source/RTS_Survival/WorldBuilder/Tests/Sounds/tone.ogg");
			TArray<uint8> Bytes;
			if (not FFileHelper::LoadFileToArray(Bytes, *Fixture) || not IFileManager::Get().MakeDirectory(*Path, true))
			{
				return false;
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FString& File = MadeFiles.Add_GetRef(Path / FString::Printf(TEXT("Recording %d.ogg"), Index + 1));
				if (not FFileHelper::SaveArrayToFile(Bytes, *File))
				{
					return false;
				}
			}
			return true;
		}
	};

	FWorldBuilderOwnSound MakeTone(const TCHAR* const Name, const ETrack Track, const int32 Frames, const int32 Period,
	                              const bool bStereo = false)
	{
		FWorldBuilderSamples Samples;
		if (bStereo)
		{
			Samples.Channels = StereoChannels;
		}
		Samples.Samples.Reserve(Frames * Samples.Channels);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const double Phase = UE_TWO_PI * (Frame % Period) / Period;
			Samples.Samples.Add(static_cast<int16>(FMath::RoundToInt(FMath::Sin(Phase) * TonePeak)));
			if (bStereo)
			{
				Samples.Samples.Add(0);
			}
		}
		FWorldBuilderOwnSound Sound;
		Sound.Name = Name;
		Sound.Track = Track;
		Sound.Data = WorldBuilderSoundCodec::Pack(Samples, Track);
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
		}
		return Sound;
	}

	bool WaitForChange(FWorldBuilderSoundChange& Change, const TFunctionRef<bool()> IsFinished)
	{
		constexpr double TimeoutSeconds = 1.0;
		constexpr float PollSeconds = 0.001f;
		const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
		do
		{
			Change.Update();
			if (IsFinished() || not Change.GetError().IsEmpty())
			{
				break;
			}
			FPlatformProcess::SleepNoStats(PollSeconds);
		}
		while (FPlatformTime::Seconds() < Deadline);
		return IsFinished() && Change.GetError().IsEmpty();
	}

	bool OpenPackedSound(FWorldBuilderSoundChange& Change, const FWorldBuilderOwnSound& Sound)
	{
		Change.Begin(Sound, {});
		return WaitForChange(Change, [&Change] { return Change.GetIsReady(); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31SoundsRowChangePreviewMatchesAcceptedAudioTest,
	"RTS.WorldBuilder.Attack31.SoundsRowChangePreviewMatchesAcceptedAudio", WorldBuilderAttack31SoundsPrivate::Flags)

bool FWorldBuilderAttack31SoundsRowChangePreviewMatchesAcceptedAudioTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31SoundsPrivate;
	constexpr bool bStereo = true;
	const FWorldBuilderOwnSound Original = MakeTone(TEXT("Radio transmission"), ETrack::Sound, ShortToneFrames, TonePeriod, bStereo);
	FWorldBuilderSoundChange Change;
	if (not TestTrue(TEXT("A stereo recording opens from the map after the original file is unavailable"),
		Original.Data && Original.Data->Channels == StereoChannels && OpenPackedSound(Change, Original)))
	{
		return false;
	}
	Change.Change([](FWorldBuilderImportSettings& Settings) { Settings.Track = ETrack::Voice; });
	const FWorldBuilderImportSettings& Settings = Change.GetSettings();
	const UWorldBuilderSampleWave* const Preview = UWorldBuilderSampleWave::Make(GetTransientPackage(), Change.GetSamples(), Settings,
		Change.GetGain(), Settings.Range.Start, Change.GetHasFile());
	Change.Finish();
	if (not TestTrue(TEXT("The sound window finishes applying the row change"),
		WaitForChange(Change, [&Change] { return not Change.GetIsPacking(); })))
	{
		return false;
	}
	const TOptional<FWorldBuilderOwnSound> Accepted = Change.TakeResult();
	if (not TestTrue(TEXT("The recording is accepted on the Voice row"), Accepted.IsSet() && Accepted->Track == ETrack::Voice))
	{
		return false;
	}
	const UWorldBuilderOwnSoundWave* const Playing = UWorldBuilderOwnSoundWave::Make(GetTransientPackage(), *Accepted, 0.f);
	if (not TestTrue(TEXT("Both the window preview and accepted recording are playable"), IsValid(Preview) && IsValid(Playing)))
	{
		return false;
	}
	TestEqual(TEXT("The preview uses the same speaker layout as the accepted recording"), Preview->NumChannels, Playing->NumChannels);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31SoundsFadeEditPreservesSmallTimelineTrimTest,
	"RTS.WorldBuilder.Attack31.SoundsFadeEditPreservesSmallTimelineTrim", WorldBuilderAttack31SoundsPrivate::Flags)

bool FWorldBuilderAttack31SoundsFadeEditPreservesSmallTimelineTrimTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31SoundsPrivate;
	constexpr float At = 1.f;
	constexpr float TailTrim = 0.03125f;
	constexpr float FadeIn = 0.125f;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	const FWorldBuilderOwnSound Original = MakeTone(TEXT("Radio transmission"), ETrack::Voice, ShortToneFrames, TonePeriod);
	FText Error;
	if (not TestTrue(TEXT("The imported recording has a piece on the timeline"),
		Film.AddOwnSounds({Original}, At, Error) == 1 && Error.IsEmpty() && Film.GetClip()))
	{
		return false;
	}
	const float NewEnd = Film.GetClip()->GetEnd() - TailTrim;
	Film.BeginDrag(Film.GetSelected(), EWorldBuilderFilmGrip::EndEdge, Film.GetClip()->GetEnd(), Original.GetSeconds());
	Film.DragTo(NewEnd, true);
	Film.EndDrag();
	FWorldBuilderSoundChange Change;
	if (not TestTrue(TEXT("The editor keeps the small timeline trim and opens the full recording in the sound window"),
		Film.GetClip() && Film.GetClip()->GetEnd() == NewEnd && OpenPackedSound(Change, Original)))
	{
		return false;
	}
	Change.Change([FadeIn](FWorldBuilderImportSettings& Settings) { Settings.FadeIn = FadeIn; });
	Change.Finish();
	if (not TestTrue(TEXT("The sound window finishes packing the new fade"),
		WaitForChange(Change, [&Change] { return not Change.GetIsPacking(); })))
	{
		return false;
	}
	const TOptional<FWorldBuilderOwnSound> Accepted = Change.TakeResult();
	if (not TestTrue(TEXT("The fade changes the recording but keeps its original duration"), Accepted.IsSet()
		&& Accepted->GetSeconds() == Original.GetSeconds() && not Accepted->Id.Equals(Original.Id, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	if (not TestTrue(TEXT("Applying the fade updates the piece to the new recording"),
		Film.ReplaceOwnSound(Original.Id, *Accepted, Change.GetStartMoved(), Error) && Error.IsEmpty() && Film.GetClip()
		&& Film.GetClip()->SoundId.Equals(Accepted->Id, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	TestEqual(TEXT("Applying a fade leaves the hand-trimmed timeline edge where the player put it"), Film.GetClip()->GetEnd(), NewEnd);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31SoundsMutedBladeTailDoesNotExtendCrossfadeTest,
	"RTS.WorldBuilder.Attack31.SoundsMutedBladeTailDoesNotExtendCrossfade", WorldBuilderAttack31SoundsPrivate::Flags)

bool FWorldBuilderAttack31SoundsMutedBladeTailDoesNotExtendCrossfadeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31SoundsPrivate;
	constexpr int32 MusicFrames = SampleRate * 4;
	constexpr int32 SecondTonePeriod = 96;
	constexpr float IncomingAt = 2.f;
	constexpr float CutAt = 3.f;
	constexpr float ListenAt = 2.75f;
	constexpr int32 IncomingIndex = 1;
	const FWorldBuilderOwnSound Outgoing = MakeTone(TEXT("Departure"), ETrack::Music, MusicFrames, TonePeriod);
	const FWorldBuilderOwnSound Incoming = MakeTone(TEXT("Arrival"), ETrack::Music, MusicFrames, SecondTonePeriod);
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	FText Error;
	if (not TestTrue(TEXT("Two recordings overlap during the opening shot"),
		Film.AddShot({}) && Film.AddOwnSounds({Outgoing}, 0.f, Error) == 1 && Error.IsEmpty()
		&& Film.AddOwnSounds({Incoming}, IncomingAt, Error) == 1 && Error.IsEmpty()))
	{
		return false;
	}
	const FWorldBuilderFilmItem OutgoingItem(EWorldBuilderFilmItem::Clip, 0);
	if (not TestTrue(TEXT("The blade cuts the outgoing recording during the overlap"), Film.Split(OutgoingItem, CutAt)
		&& Film.GetClip() && Film.GetClip()->Start == CutAt))
	{
		return false;
	}
	Film.EditClip(FText::FromString(TEXT("Volume")), [](FWorldBuilderFilmClip& Clip) { Clip.Volume = 0.f; });
	if (not TestTrue(TEXT("The volume edit mutes the cut tail"), Film.GetClip() && Film.GetClip()->Volume == 0.f))
	{
		return false;
	}
	const TArray<FWorldBuilderFilmClip>& Clips = Bench.Map->Mission.FilmClips;
	const float IncomingWithMutedTail = WorldBuilderFilmClips::GetLoudness(Clips, IncomingIndex, ListenAt);
	Film.DeleteSelected();
	if (not TestEqual(TEXT("Deleting the muted tail leaves the other two pieces"), Clips.Num(), 2))
	{
		return false;
	}
	const float IncomingWithoutTail = WorldBuilderFilmClips::GetLoudness(Clips, IncomingIndex, ListenAt);
	TestEqual(TEXT("Muting or deleting the outgoing tail gives the same crossfade into the next song"),
		IncomingWithMutedTail, IncomingWithoutTail);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31SoundsFolderDropKeepsPerDropLimitTest,
	"RTS.WorldBuilder.Attack31.SoundsFolderDropKeepsPerDropLimit", WorldBuilderAttack31SoundsPrivate::Flags)

bool FWorldBuilderAttack31SoundsFolderDropKeepsPerDropLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31SoundsPrivate;
	constexpr int32 Limit = FWorldBuilderSoundImport::MaxFiles;
	constexpr int32 ExtraFiles = 3;
	constexpr int32 OverflowLines = 1;
	FDropFolder Folder;
	if (not TestTrue(TEXT("The dropped folder has more sound files than fit in one import"), Folder.Write(Limit + ExtraFiles)))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("Folder drop"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	FWorldBuilderSoundImports Imports;
	Imports.SetDocument(*Map);
	TestTrue(TEXT("The folder drop can queue the files that fit"), Imports.Add({Folder.Path}, {}, {}, WorldBuilderFilmList::Intro).IsEmpty());
	const TArray<FWorldBuilderSoundImportLine> Lines = Imports.GetLines();
	const int32 FailureCount = Lines.FilterByPredicate([](const FWorldBuilderSoundImportLine& Line) { return not Line.Error.IsEmpty(); }).Num();
	TestEqual(TEXT("The folder gets one explanation for the files left out"), FailureCount, OverflowLines);
	TestEqual(TEXT("The folder queues no more recordings than a multi-file drop"), Lines.Num() - FailureCount, Limit);
	return true;
}

#endif
