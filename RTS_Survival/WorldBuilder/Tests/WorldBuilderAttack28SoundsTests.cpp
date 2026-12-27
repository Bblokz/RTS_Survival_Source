// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderSoundImports.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundEdit.h"
#include "Serialization/MemoryWriter.h"

namespace WorldBuilderAttack28SoundsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	using ETrack = EWorldBuilderFilmTrack;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Intro = WorldBuilderFilmList::Intro;
	constexpr double WaitSeconds = 0.6;
	constexpr float PollSeconds = 0.001f;
	constexpr float DropTime = 4.f;
	constexpr int32 LongToneFrames = 2 * SampleRate;
	constexpr int32 ShortToneFrames = SampleRate / 4;
	constexpr int32 QuietFrames = SampleRate / 3;
	constexpr int32 SquarePeriodFrames = SampleRate / 400;
	constexpr int16 ToneLevel = 6000;

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Sound edit history"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				History.Add(MoveTemp(Edit));
			});
			Editor.GetFilms().SetHasMagnet(false);
			Imports.SetDocument(*Map);
		}

		bool Undo()
		{
			const FWorldBuilderEdit* const Edit = History.Undo(*Map, Map->Terrain);
			Editor.CheckSelection(Edit ? Edit->MissionAfter.GetPtrOrNull() : nullptr);
			return Edit != nullptr;
		}

		bool Redo()
		{
			const FWorldBuilderEdit* const Edit = History.Redo(*Map, Map->Terrain);
			Editor.CheckSelection(Edit ? Edit->MissionBefore.GetPtrOrNull() : nullptr);
			return Edit != nullptr;
		}

		const TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
		FWorldBuilderSoundImports Imports;
	};

	struct FWaveFiles
	{
		FWaveFiles()
			: Folder(FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / (TEXT("Attack28Sounds_") + FGuid::NewGuid().ToString()))
			, First(Folder / TEXT("first.wav"))
			, Second(Folder / TEXT("second.wav"))
		{
		}

		~FWaveFiles()
		{
			IFileManager::Get().Delete(*First, false);
			IFileManager::Get().Delete(*Second, false);
			IFileManager::Get().DeleteDirectory(*Folder, false, false);
		}

		bool Write(const FString& Path, const TArray<uint8>& Bytes) const
		{
			return IFileManager::Get().MakeDirectory(*Folder, true) && FFileHelper::SaveArrayToFile(Bytes, *Path);
		}

		const FString Folder;
		const FString First;
		const FString Second;
	};

	bool WaitFor(const TFunctionRef<bool()> Check)
	{
		const double Deadline = FPlatformTime::Seconds() + WaitSeconds;
		do
		{
			if (Check())
			{
				return true;
			}
			FPlatformProcess::SleepNoStats(PollSeconds);
		}
		while (FPlatformTime::Seconds() < Deadline);
		return false;
	}

	bool FinishImports(FBench& Bench)
	{
		return WaitFor([&Bench]
		{
			Bench.Imports.Update(*Bench.Map, Bench.Editor);
			return not Bench.Imports.GetIsImporting();
		});
	}

	FWorldBuilderSamples MakeTone(const int32 Frames, const int32 Period = SquarePeriodFrames, const int32 Padding = 0)
	{
		FWorldBuilderSamples Result;
		Result.Samples.SetNumZeroed(Frames + Padding + Padding);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Result.Samples[Padding + Frame] = Frame % Period < Period / 2 ? ToneLevel : -ToneLevel;
		}
		return Result;
	}

	void WriteWaveFormat(FMemoryWriter& Writer, const bool bFrontLeft)
	{
		constexpr uint16 Pcm = 1;
		constexpr uint16 Extensible = 0xfffe;
		constexpr uint16 BitsPerByte = 8;
		uint16 Codec = bFrontLeft ? Extensible : Pcm;
		uint16 Channels = 1;
		uint16 FrameBytes = sizeof(int16);
		uint16 Bits = FrameBytes * BitsPerByte;
		uint32 Rate = SampleRate;
		uint32 ByteRate = Rate * FrameBytes;
		Writer << Codec << Channels << Rate << ByteRate << FrameBytes << Bits;
		if (bFrontLeft)
		{
			uint16 ExtraBytes = 22;
			uint32 FrontLeftMask = 1;
			uint8 PcmSubtype[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71};
			Writer << ExtraBytes << Bits << FrontLeftMask;
			Writer.Serialize(PcmSubtype, sizeof(PcmSubtype));
		}
	}

	TArray<uint8> MakeWave(const FWorldBuilderSamples& Samples, const bool bFrontLeft = false)
	{
		constexpr uint32 FourCCBytes = 4;
		constexpr uint32 ChunkOverhead = FourCCBytes + sizeof(uint32);
		constexpr uint32 PcmFormatBytes = 16;
		constexpr uint32 ExtensibleFormatBytes = 40;
		uint32 FormatBytes = bFrontLeft ? ExtensibleFormatBytes : PcmFormatBytes;
		uint32 DataBytes = Samples.Samples.Num() * sizeof(int16);
		uint32 RiffBytes = FourCCBytes + ChunkOverhead + FormatBytes + ChunkOverhead + DataBytes;
		ANSICHAR Riff[] = "RIFF";
		ANSICHAR Format[] = "WAVEfmt ";
		ANSICHAR Data[] = "data";
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		Writer.Serialize(Riff, FourCCBytes);
		Writer << RiffBytes;
		Writer.Serialize(Format, FourCCBytes + FourCCBytes);
		Writer << FormatBytes;
		WriteWaveFormat(Writer, bFrontLeft);
		Writer.Serialize(Data, FourCCBytes);
		Writer << DataBytes;
		for (int16 Sample : Samples.Samples)
		{
			Writer << Sample;
		}
		return Bytes;
	}

	FWorldBuilderOwnSound PackSound(const TCHAR* const Name, const FWorldBuilderSamples& Samples)
	{
		FWorldBuilderOwnSound Sound;
		Sound.Name = Name;
		Sound.Data = WorldBuilderSoundCodec::Pack(Samples, Sound.Track);
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
		}
		return Sound;
	}

	bool ReopenSource(FWorldBuilderSoundChange& Change, const FWorldBuilderOwnSound& Sound, const FWorldBuilderSoundImports& Imports)
	{
		Change.Begin(Sound, Imports.FindOrigin(Sound.Id));
		return WaitFor([&Change]
		{
			Change.Update();
			return Change.GetIsReady() || not Change.GetError().IsEmpty();
		}) && Change.GetIsReady();
	}

	struct FExpectedSound
	{
		const FWorldBuilderOwnSound* Recording = nullptr;
		ETrack Track = ETrack::Sound;
		float Volume = 1.f;
	};

	enum class EWalkAction : uint8
	{
		Undo,
		Redo,
		Replace,
		MoveRow,
		ChangeVolume,
		Remove,
		Count
	};

	bool MatchesSound(const FWorldBuilderMission& Mission, const FExpectedSound& Expected)
	{
		if (not Expected.Recording)
		{
			return Mission.OwnSounds.IsEmpty() && Mission.FilmClips.IsEmpty();
		}
		if (Mission.OwnSounds.Num() != 1 || Mission.FilmClips.Num() != 1)
		{
			return false;
		}
		const FWorldBuilderOwnSound& Stored = Mission.OwnSounds[0];
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[0];
		return Stored.Data && Stored.Id.Equals(Expected.Recording->Id, ESearchCase::CaseSensitive)
			&& Stored.Name.Equals(Expected.Recording->Name, ESearchCase::CaseSensitive)
			&& Stored.Track == Expected.Track && Stored.Volume == Expected.Volume
			&& Stored.Data->Packets == Expected.Recording->Data->Packets
			&& Stored.Data->PacketSizes == Expected.Recording->Data->PacketSizes
			&& Clip.SoundId.Equals(Stored.Id, ESearchCase::CaseSensitive) && Clip.Track == Expected.Track
			&& Clip.Start == DropTime && Clip.SoundOffset == 0.f && Clip.Seconds == Expected.Recording->GetSeconds();
	}

	bool ApplyWalkEdit(FWorldBuilderFilmEditor& Film, const FWorldBuilderOwnSound& Next, const EWalkAction Action, FExpectedSound& Expected)
	{
		FText Error;
		if (not Expected.Recording)
		{
			Expected = {&Next, Next.Track, Next.Volume};
			return Film.AddOwnSounds({Next}, DropTime, Error) == 1 && Error.IsEmpty();
		}
		const FString& Id = Expected.Recording->Id;
		if (Action == EWalkAction::Replace)
		{
			Expected = {&Next, Next.Track, Next.Volume};
			return Film.ReplaceOwnSound(Id, Next, 0.f, Error) && Error.IsEmpty();
		}
		if (Action == EWalkAction::Remove)
		{
			Film.ClearSelection();
			Film.RemoveOwnSound(Id);
			Expected = {};
			return true;
		}
		constexpr float QuietVolume = 0.25f;
		Expected.Track = Action == EWalkAction::MoveRow ? (Expected.Track == ETrack::Music ? ETrack::Sound : ETrack::Music) : Expected.Track;
		Expected.Volume = Action == EWalkAction::ChangeVolume ? (Expected.Volume == QuietVolume ? 1.f : QuietVolume) : Expected.Volume;
		Film.EditOwnSound(Id, FText::FromString(TEXT("Sound settings")), [&Expected](FWorldBuilderOwnSound& Sound)
		{
			Sound.Track = Expected.Track;
			Sound.Volume = Expected.Volume;
		});
		return true;
	}

	bool WalkStep(FBench& Bench, const FWorldBuilderOwnSound& Next, const EWalkAction Action, TArray<FExpectedSound>& States, int32& Position)
	{
		if (Action == EWalkAction::Undo)
		{
			const bool bCanUndo = Position > 0;
			Position -= bCanUndo;
			return Bench.Undo() == bCanUndo;
		}
		if (Action == EWalkAction::Redo)
		{
			const bool bCanRedo = States.IsValidIndex(Position + 1);
			Position += bCanRedo;
			return Bench.Redo() == bCanRedo;
		}
		FExpectedSound Expected = States[Position];
		if (not ApplyWalkEdit(Bench.Editor.GetFilms(), Next, Action, Expected))
		{
			return false;
		}
		States.SetNum(Position + 1);
		Position = States.Add(Expected);
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28SoundsUndoKeepsClipTargetTest,
	"RTS.WorldBuilder.Attack28.SoundsUndoKeepsClipTarget", WorldBuilderAttack28SoundsPrivate::Flags)

bool FWorldBuilderAttack28SoundsUndoKeepsClipTargetTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28SoundsPrivate;
	constexpr int32 ExpectedPieces = 2;
	constexpr float QuietVolume = 0.25f;
	const FWorldBuilderOwnSound Removed = PackSound(TEXT("Signal"), MakeTone(ShortToneFrames));
	const FWorldBuilderOwnSound Kept = PackSound(TEXT("Radio"), MakeTone(ShortToneFrames, SquarePeriodFrames / 2));
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	FText Error;
	if (not TestEqual(TEXT("Both recordings have a piece"), Film.AddOwnSounds({Removed, Kept}, DropTime, Error), ExpectedPieces))
	{
		return false;
	}
	Film.ClearSelection();
	Film.RemoveOwnSound(Removed.Id);
	const FWorldBuilderFilmItem SurvivingPiece(EWorldBuilderFilmItem::Clip, 0);
	Film.Select(SurvivingPiece);
	if (not TestTrue(TEXT("Undo restores the removed recording and piece"), Bench.Undo()
		&& Bench.Map->Mission.FilmClips.Num() == ExpectedPieces))
	{
		return false;
	}
	const FWorldBuilderFilmClip* const Selected = Film.GetClip();
	TestTrue(TEXT("Undo keeps the chosen Radio piece or clears the choice instead of targeting the restored Signal"),
		not Selected || Selected->SoundId.Equals(Kept.Id, ESearchCase::CaseSensitive));
	Film.EditClip(FText::FromString(TEXT("Volume")), [QuietVolume](FWorldBuilderFilmClip& Clip)
	{
		Clip.Volume = QuietVolume;
	});
	const FWorldBuilderFilmClip& Restored = Bench.Map->Mission.FilmClips[0];
	TestEqual(TEXT("Adjusting the current selection after undo leaves the restored Signal at its original volume"), Restored.Volume, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28SoundsReimportRestoresSourceTest,
	"RTS.WorldBuilder.Attack28.SoundsReimportRestoresSource", WorldBuilderAttack28SoundsPrivate::Flags)

bool FWorldBuilderAttack28SoundsReimportRestoresSourceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28SoundsPrivate;
	const FWaveFiles Files;
	const FWorldBuilderSamples Original = MakeTone(ShortToneFrames, SquarePeriodFrames, QuietFrames);
	const TArray<uint8> Wave = MakeWave(Original);
	if (not TestTrue(TEXT("The recording can be written at both locations"), Files.Write(Files.First, Wave) && Files.Write(Files.Second, Wave)))
	{
		return false;
	}
	FBench Bench;
	Bench.Imports.Add({Files.First}, ETrack::Sound, {}, Intro);
	if (not TestTrue(TEXT("The first import stores the trimmed recording"), FinishImports(Bench) && Bench.Map->Mission.OwnSounds.Num() == 1
		&& Bench.Map->Mission.OwnSounds[0].Data && Bench.Map->Mission.OwnSounds[0].Data->SampleCount < Original.GetFrames()))
	{
		return false;
	}
	if (not TestTrue(TEXT("The original path disappears when the player moves the recording"), IFileManager::Get().Delete(*Files.First)))
	{
		return false;
	}
	Bench.Imports.Add({Files.Second}, ETrack::Sound, {}, Intro);
	if (not TestTrue(TEXT("Reimport from the new path keeps a single copy"), FinishImports(Bench) && Bench.Map->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Bench.Map->ToBytes(), Error);
	if (not TestTrue(TEXT("The map reopens with its recording"), Reopened && Reopened->Mission.OwnSounds.Num() == 1))
	{
		return false;
	}
	FWorldBuilderSoundChange Change;
	if (not TestTrue(TEXT("The trim window opens the reimported sound"), ReopenSource(Change, Reopened->Mission.OwnSounds[0], Bench.Imports)))
	{
		return false;
	}
	TestTrue(TEXT("The trim window has the recording at its new location and can restore the trimmed ends"), Change.GetHasFile());
	TestEqual(TEXT("The trim window can reach every frame of the reimported recording"), Change.GetSamples()->GetFrames(), Original.GetFrames());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28SoundsShortRemnantDoesNotOverlapTest,
	"RTS.WorldBuilder.Attack28.SoundsShortRemnantDoesNotOverlap", WorldBuilderAttack28SoundsPrivate::Flags)

bool FWorldBuilderAttack28SoundsShortRemnantDoesNotOverlapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28SoundsPrivate;
	constexpr float BladeOffset = 0.75f;
	constexpr float NewHead = 0.70f;
	constexpr int32 TrimFrames = static_cast<int32>(NewHead * SampleRate);
	const FWorldBuilderSamples Samples = MakeTone(LongToneFrames);
	const FWorldBuilderOwnSound Original = PackSound(TEXT("Pulse"), Samples);
	const FWorldBuilderOwnSound Trimmed = PackSound(TEXT("Pulse"), WorldBuilderSoundEdit::Cut(Samples, {TrimFrames, Samples.GetFrames()}));
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	FText Error;
	const float BladeTime = DropTime + BladeOffset;
	if (not TestTrue(TEXT("The placed recording can be cut into two adjacent pieces"), Film.AddOwnSounds({Original}, DropTime, Error) == 1
		&& Film.Split(Film.GetSelected(), BladeTime)))
	{
		return false;
	}
	if (not TestTrue(TEXT("Trimming the recording is one edit that can be undone and redone"),
		Film.ReplaceOwnSound(Original.Id, Trimmed, NewHead, Error) && Bench.Undo() && Bench.Redo()))
	{
		return false;
	}
	const TSharedPtr<FWorldBuilderDocument> Reopened = FWorldBuilderDocument::FromBytes(Bench.Map->ToBytes(), Error);
	if (not TestTrue(TEXT("The edited recording can be reopened"), Reopened.IsValid()))
	{
		return false;
	}
	const TArray<FWorldBuilderFilmClip>& Clips = Reopened->Mission.FilmClips;
	TestTrue(TEXT("The second piece is still at the original cut"),
		Clips.ContainsByPredicate([BladeTime](const FWorldBuilderFilmClip& Clip) { return Clip.Start == BladeTime; }));
	TestFalse(TEXT("The tiny remainder of the first piece never expands over the second and plays the recording twice"),
		Clips.ContainsByPredicate([BladeTime](const FWorldBuilderFilmClip& Clip)
		{
			return Clip.Start < BladeTime && Clip.GetEnd() > BladeTime;
		}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28SoundsHistoryKeepsCopiedAudioTest,
	"RTS.WorldBuilder.Attack28.SoundsHistoryKeepsCopiedAudio", WorldBuilderAttack28SoundsPrivate::Flags)

bool FWorldBuilderAttack28SoundsHistoryKeepsCopiedAudioTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28SoundsPrivate;
	constexpr int32 Seed = 28017;
	constexpr int32 Steps = 32;
	constexpr int32 ReopenEvery = 7;
	const FRandomStream Random(Seed);
	const FWorldBuilderOwnSound First = PackSound(TEXT("Signal"), MakeTone(ShortToneFrames));
	const FWorldBuilderOwnSound Other = PackSound(TEXT("Radio"), MakeTone(ShortToneFrames + PacketSamples, SquarePeriodFrames / 2));
	if (not TestTrue(TEXT("The model has two distinct recordings"), First.Data && Other.Data
		&& not First.Id.Equals(Other.Id, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	FBench Bench;
	const TArray<uint8> Initial = Bench.Map->ToBytes();
	TArray<FExpectedSound> States;
	States.AddDefaulted();
	int32 Position = 0;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const auto Action = static_cast<EWalkAction>(Random.RandHelper(static_cast<int32>(EWalkAction::Count)));
		const FWorldBuilderOwnSound& Next = States[Position].Recording == &First ? Other : First;
		if (not TestTrue(FString::Printf(TEXT("At step %d the edit history matches the ordered model"), Step),
			WalkStep(Bench, Next, Action, States, Position) && MatchesSound(Bench.Map->Mission, States[Position])))
		{
			return false;
		}
		if (Step % ReopenEvery == 0)
		{
			const FWorldBuilderDocument Copy = *Bench.Map;
			FText Error;
			const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Copy.ToBytes(), Error);
			TestTrue(TEXT("A copy saved mid-history reopens with the modeled recording and piece"),
				Opened && MatchesSound(Opened->Mission, States[Position]));
		}
	}
	for (int32 Remaining = Position; Remaining > 0; --Remaining)
	{
		TestTrue(TEXT("Each modeled edit can be undone"), Bench.Undo());
	}
	TestFalse(TEXT("Undo reaches the beginning of the modeled history"), Bench.History.GetCanUndo());
	TestTrue(TEXT("Undoing the surviving branch restores the initial map byte for byte"), Bench.Map->ToBytes() == Initial);
	return true;
}

#endif
