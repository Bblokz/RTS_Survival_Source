// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"

namespace WorldBuilderOwnSoundEditTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Start = 4.f;
	constexpr float Length = 2.f;
	constexpr float MusicFade = 0.5f;
	constexpr uint8 FirstPacket = 12;
	constexpr uint8 SecondPacket = 22;
	constexpr int32 OtherFilm = 2;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderOwnSound MakeSound(const uint8 Packet, const TCHAR* const Name)
	{
		const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
		Data->SampleCount = static_cast<int32>(Length * SampleRate);
		Data->PacketSizes.Init(1, Data->SampleCount / PacketSamples);
		Data->Packets.Init(Packet, Data->PacketSizes.Num());
		Data->Peaks.Init(Packet, PeakCount);
		FWorldBuilderOwnSound Sound;
		Sound.Name = Name;
		Sound.Track = EWorldBuilderFilmTrack::Music;
		Sound.Id = WorldBuilderOwnSounds::MakeId(*Data);
		Sound.Data = Data;
		return Sound;
	}

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Own sounds"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				History.Add(MoveTemp(Edit));
			});
			Editor.GetFilms().SetHasMagnet(false);
		}

		void Undo()
		{
			History.Undo(*Map, Map->Terrain);
			Editor.CheckSelection();
		}

		void Redo()
		{
			History.Redo(*Map, Map->Terrain);
			Editor.CheckSelection();
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	void AddPieceToAnotherFilm(FWorldBuilderMission& Mission, const FWorldBuilderOwnSound& Sound)
	{
		FWorldBuilderFilmClip& Clip = Mission.FilmClips.AddDefaulted_GetRef();
		Clip.SoundId = Sound.Id;
		Clip.Track = Sound.Track;
		Clip.Seconds = Sound.GetSeconds();
		Clip.Film = OtherFilm;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundImportEditTest, "RTS.WorldBuilder.OwnSound.ImportPiecesAndUndo",
	WorldBuilderOwnSoundEditTestsPrivate::Flags)

bool FWorldBuilderOwnSoundImportEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundEditTestsPrivate;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	const FWorldBuilderOwnSound First = MakeSound(FirstPacket, TEXT("Train"));
	const FWorldBuilderOwnSound Second = MakeSound(SecondPacket, TEXT("train"));
	FWorldBuilderOwnSound Duplicate = First;
	Duplicate.Name = TEXT("Whistle");
	Duplicate.Track = EWorldBuilderFilmTrack::Sound;
	FText Error;
	TestEqual(TEXT("An existing sound counts as imported too"), Film.AddOwnSounds({First, Second, Duplicate}, Start, Error), 3);
	TestTrue(TEXT("All pieces fit without an error"), Error.IsEmpty());
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	if (not TestTrue(TEXT("Three pieces use only two stored sounds"), Mission.FilmClips.Num() == 3 && Mission.OwnSounds.Num() == 2))
	{
		return false;
	}
	TestTrue(TEXT("A name already used with other capitals gets a number"), Mission.OwnSounds[1].Name.Equals(TEXT("train 2"),
		ESearchCase::CaseSensitive));
	TestTrue(TEXT("The sound already in the map keeps its settings"), Mission.OwnSounds[0] == First);
	TestEqual(TEXT("The first piece starts where it was dropped"), Mission.FilmClips[0].Start, Start);
	TestEqual(TEXT("The next piece starts behind the first"), Mission.FilmClips[1].Start, Mission.FilmClips[0].GetEnd());
	TestEqual(TEXT("A piece lasts as long as its sound"), Mission.FilmClips[0].Seconds, Length);
	TestEqual(TEXT("The music fades in"), Mission.FilmClips[0].FadeIn, MusicFade);
	TestEqual(TEXT("The music fades out"), Mission.FilmClips[0].FadeOut, MusicFade);
	TestTrue(TEXT("The last piece is chosen and uses the original row"), Film.GetClip() == &Mission.FilmClips.Last()
		&& Film.GetClip()->Track == EWorldBuilderFilmTrack::Music);
	Bench.Undo();
	TestTrue(TEXT("One undo removes the imported sounds and their pieces"), Mission.OwnSounds.IsEmpty() && Mission.FilmClips.IsEmpty());
	Bench.Redo();
	TestTrue(TEXT("One redo restores both the sounds and their pieces"), Mission.OwnSounds.Num() == 2 && Mission.FilmClips.Num() == 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundMoveTrackTest, "RTS.WorldBuilder.OwnSound.EditMovesPieces",
	WorldBuilderOwnSoundEditTestsPrivate::Flags)

bool FWorldBuilderOwnSoundMoveTrackTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundEditTestsPrivate;
	FBench Bench;
	const FWorldBuilderOwnSound Sound = MakeSound(FirstPacket, TEXT("Radio"));
	const FWorldBuilderOwnSound Other = MakeSound(SecondPacket, TEXT("Band"));
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	Mission.OwnSounds = {Sound, Other};
	AddPieceToAnotherFilm(Mission, Sound);
	Mission.FilmClips[0].Film = 0;
	AddPieceToAnotherFilm(Mission, Sound);
	AddPieceToAnotherFilm(Mission, Other);
	const auto MoveToVoice = [](FWorldBuilderOwnSound& Edited)
	{
		Edited.Name = TEXT("RADIO");
		Edited.Track = EWorldBuilderFilmTrack::Voice;
		Edited.Id.Reset();
		Edited.Data.Reset();
	};
	Bench.Editor.GetFilms().EditOwnSound(Sound.Id, FText::GetEmpty(), MoveToVoice);
	if (not TestTrue(TEXT("Editing keeps both sounds and all their pieces"), Mission.OwnSounds.Num() == 2 && Mission.FilmClips.Num() == 3))
	{
		return false;
	}
	TestTrue(TEXT("The name can change capitals"), Mission.OwnSounds[0].Name.Equals(TEXT("RADIO"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("The content and its id are preserved"), Mission.OwnSounds[0].Data == Sound.Data
		&& Mission.OwnSounds[0].Id.Equals(Sound.Id, ESearchCase::CaseSensitive));
	TestTrue(TEXT("Pieces in both films move to the new row"), Mission.FilmClips[0].Track == EWorldBuilderFilmTrack::Voice
		&& Mission.FilmClips[1].Track == EWorldBuilderFilmTrack::Voice);
	TestTrue(TEXT("An unrelated piece stays on its row"), Mission.FilmClips[2].Track == Other.Track);
	Bench.Undo();
	TestTrue(TEXT("One undo restores the old row and name"), Mission.FilmClips.IsValidIndex(1) && Mission.OwnSounds.IsValidIndex(0)
		&& Mission.FilmClips[1].Track == Sound.Track && Mission.OwnSounds[0] == Sound);
	Bench.Redo();
	TestTrue(TEXT("Redo moves the pieces again"), Mission.FilmClips.IsValidIndex(1) && Mission.FilmClips[1].Track == EWorldBuilderFilmTrack::Voice);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundRemoveTest, "RTS.WorldBuilder.OwnSound.RemoveUsesInAllFilms",
	WorldBuilderOwnSoundEditTestsPrivate::Flags)

bool FWorldBuilderOwnSoundRemoveTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundEditTestsPrivate;
	FBench Bench;
	const FWorldBuilderOwnSound Sound = MakeSound(FirstPacket, TEXT("Radio"));
	const FWorldBuilderOwnSound Other = MakeSound(SecondPacket, TEXT("Band"));
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	Mission.OwnSounds = {Sound, Other};
	AddPieceToAnotherFilm(Mission, Sound);
	Mission.FilmClips[0].Film = 0;
	AddPieceToAnotherFilm(Mission, Sound);
	AddPieceToAnotherFilm(Mission, Other);
	Mission.FilmClips.Last().Film = 0;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	Film.Select(FWorldBuilderFilmItem(EWorldBuilderFilmItem::Clip, Mission.FilmClips.Num() - 1));
	TestEqual(TEXT("Both films use the sound"), WorldBuilderOwnSounds::CountUses(Mission, Sound.Id), 2);
	Film.RemoveOwnSound(Sound.Id);
	TestEqual(TEXT("Removing a sound removes its pieces in all films"), WorldBuilderOwnSounds::CountUses(Mission, Sound.Id), 0);
	TestTrue(TEXT("The remaining piece is still selected"), Film.GetClip() && Film.GetClip()->SoundId.Equals(Other.Id, ESearchCase::CaseSensitive));
	TestTrue(TEXT("Only the other sound is left"), Mission.OwnSounds == TArray<FWorldBuilderOwnSound>{Other});
	Bench.Undo();
	TestEqual(TEXT("One undo restores the pieces"), WorldBuilderOwnSounds::CountUses(Mission, Sound.Id), 2);
	TestTrue(TEXT("The sound is restored with them"), WorldBuilderOwnSounds::Find(Mission.OwnSounds, Sound.Id) != nullptr);
	Bench.Redo();
	TestEqual(TEXT("Redo removes the pieces again"), WorldBuilderOwnSounds::CountUses(Mission, Sound.Id), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundNonFiniteTest, "RTS.WorldBuilder.OwnSound.EditsWithNonFiniteValues",
	WorldBuilderOwnSoundEditTestsPrivate::Flags)

bool FWorldBuilderOwnSoundNonFiniteTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundEditTestsPrivate;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	for (const float Value : {NaN, Infinity})
	{
		FWorldBuilderOwnSound Sound = MakeSound(FirstPacket, TEXT("  Radio\ncall  "));
		Sound.Track = EWorldBuilderFilmTrack::Count;
		Sound.Volume = Value;
		FText Error;
		TestEqual(TEXT("An invalid drop time does not lose the import"), Film.AddOwnSounds({Sound}, Value, Error), 1);
		const FWorldBuilderMission& Mission = Bench.Map->Mission;
		TestTrue(TEXT("No piece is placed at an invalid time"), Mission.FilmClips.IsEmpty() && not Error.IsEmpty());
		if (not TestTrue(TEXT("The sound is available"), Mission.OwnSounds.Num() == 1))
		{
			return false;
		}
		const FWorldBuilderOwnSound& Stored = Mission.OwnSounds[0];
		TestEqual(TEXT("The name appears on one line"), Stored.Name, FString(TEXT("Radio call")));
		TestEqual(TEXT("The sound is saved at normal volume"), Stored.Volume, 1.f);
		TestTrue(TEXT("An unknown row falls back to Sounds"), Stored.Track == EWorldBuilderFilmTrack::Sound);
		Bench.Undo();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundImportLimitsTest, "RTS.WorldBuilder.OwnSound.ImportLimits",
	WorldBuilderOwnSoundEditTestsPrivate::Flags)

bool FWorldBuilderOwnSoundImportLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundEditTestsPrivate;
	FBench Bench;
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	const FWorldBuilderOwnSound Sound = MakeSound(FirstPacket, TEXT("Radio"));
	const FWorldBuilderOwnSound Other = MakeSound(MAX_uint8, TEXT("Band"));
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	FText Error;
	TestEqual(TEXT("There is nothing to import from an empty list"), Film.AddOwnSounds({}, {}, Error), 0);
	Film.RemoveOwnSound(FString());
	Film.EditOwnSound(FString(), FText::GetEmpty(), [](FWorldBuilderOwnSound& Edited) { Edited.Name.Reset(); });
	TestFalse(TEXT("Commands on empty space do not add an undo step"), Bench.History.GetCanUndo());
	Mission.OwnSounds.Add(Sound);
	for (int32 Index = 1; Index < MaxSounds; ++Index)
	{
		const FString Name = FString::Printf(TEXT("Station %d"), Index);
		Mission.OwnSounds.Add(MakeSound(static_cast<uint8>(FirstPacket + Index), *Name));
	}
	TestEqual(TEXT("A full map still accepts a piece from a stored sound"), Film.AddOwnSounds({Other, Sound}, Start, Error), 1);
	TestFalse(TEXT("The sound count limit is explained"), Error.IsEmpty());
	if (not TestTrue(TEXT("Only the stored sound gets a piece"), Mission.FilmClips.Num() == 1))
	{
		return false;
	}
	TestEqual(TEXT("The new piece references the stored sound"), Mission.FilmClips[0].SoundId, Sound.Id);

	Mission.OwnSounds.Reset();
	Mission.FilmClips.SetNum(WorldBuilderFilmLimits::MaxClips);
	TestEqual(TEXT("The library can still import when the timeline is full"), Film.AddOwnSounds({Other}, Start, Error), 1);
	TestFalse(TEXT("The timeline count limit is explained"), Error.IsEmpty());
	TestEqual(TEXT("The timeline stays within its limit"), Mission.FilmClips.Num(), WorldBuilderFilmLimits::MaxClips);
	return true;
}

#endif
