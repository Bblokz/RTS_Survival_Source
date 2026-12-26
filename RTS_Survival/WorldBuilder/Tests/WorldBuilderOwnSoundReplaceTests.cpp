// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"

namespace WorldBuilderOwnSoundReplaceTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 OldSeconds = 4;
	constexpr int32 NewSeconds = 2;
	constexpr float Start = 8.f;
	constexpr float Moved = 1.f;
	constexpr float NearZero = 0.02f;
	constexpr float ShortPart = 0.5f;
	constexpr float Fade = 0.8f;
	constexpr int32 OtherFilm = 2;
	constexpr uint8 OldPacket = 1;
	constexpr uint8 NewPacket = 2;
	constexpr uint8 OtherPacket = 3;

	FWorldBuilderOwnSound MakeSound(const int32 Seconds, const uint8 Packet, const TCHAR* const Name, const int32 PacketBytes = 1)
	{
		const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
		Data->SampleCount = Seconds * SampleRate;
		Data->PacketSizes.Init(static_cast<uint16>(PacketBytes), Data->SampleCount / PacketSamples);
		Data->Packets.Init(Packet, Data->PacketSizes.Num() * PacketBytes);
		Data->Peaks.Init(Packet, PeakCount);
		FWorldBuilderOwnSound Sound;
		Sound.Name = Name;
		Sound.Track = EWorldBuilderFilmTrack::Voice;
		Sound.Id = WorldBuilderOwnSounds::MakeId(*Data);
		Sound.Data = Data;
		return Sound;
	}

	struct FBench
	{
		FBench()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Replace sound"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	FWorldBuilderFilmClip MakePiece(const FWorldBuilderOwnSound& Sound, const float Offset, const float Length, const int32 Film = 0)
	{
		FWorldBuilderFilmClip Clip;
		Clip.SoundId = Sound.Id;
		Clip.Track = Sound.Track;
		Clip.Start = Start;
		Clip.SoundOffset = Offset;
		Clip.Seconds = Length;
		Clip.Film = Film;
		return Clip;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundReplaceWholeTest, "RTS.WorldBuilder.OwnSound.ReplaceUpdatesWholeClipsAndKeepsSelection",
	WorldBuilderOwnSoundReplaceTestsPrivate::Flags)

bool FWorldBuilderOwnSoundReplaceWholeTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundReplaceTestsPrivate;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderOwnSound Old = MakeSound(OldSeconds, OldPacket, TEXT("Train"));
	const FWorldBuilderOwnSound Other = MakeSound(NewSeconds, OtherPacket, TEXT("Whistle"));
	FWorldBuilderOwnSound New = MakeSound(NewSeconds, NewPacket, TEXT("whistle"));
	New.Track = EWorldBuilderFilmTrack::Sound;
	Mission.OwnSounds = {Old, Other};
	Mission.FilmClips = {MakePiece(Old, NearZero, OldSeconds - NearZero), MakePiece(Old, 0.f, OldSeconds, OtherFilm)};
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	const FWorldBuilderFilmItem Selected(EWorldBuilderFilmItem::Clip, 0);
	Film.Select(Selected);
	Film.SetPlayhead(Start);
	const float Before = Film.GetPlayhead();
	FText Error;
	TestTrue(TEXT("The replacement is accepted"), Film.ReplaceOwnSound(Old.Id, New, Moved, Error) && Error.IsEmpty());
	if (not TestEqual(TEXT("The sound keeps its place in the list"), Mission.OwnSounds.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("The replacement gets a distinct name"), Mission.OwnSounds[0].Name.Equals(TEXT("whistle 2"), ESearchCase::CaseSensitive));
	for (const FWorldBuilderFilmClip& Clip : Mission.FilmClips)
	{
		TestTrue(TEXT("Each film plays all of the new recording from its original start"), Clip.Start == Start && Clip.SoundOffset == 0.f
			&& Clip.Seconds == NewSeconds && Clip.Track == New.Track && Clip.SoundId.Equals(New.Id, ESearchCase::CaseSensitive));
	}
	TestTrue(TEXT("The playhead and the chosen piece stay put"), Film.GetPlayhead() == Before && Film.GetSelected() == Selected);
	Bench.History.Undo(*Bench.Map, Bench.Map->Terrain);
	TestTrue(TEXT("One undo restores the recording and both of its references"), WorldBuilderOwnSounds::CountUses(Mission, Old.Id) == 2
		&& WorldBuilderOwnSounds::Find(Mission.OwnSounds, Old.Id) != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundReplaceOverlapTest, "RTS.WorldBuilder.OwnSound.ReplaceKeepsSurvivingAudioInTime",
	WorldBuilderOwnSoundReplaceTestsPrivate::Flags)

bool FWorldBuilderOwnSoundReplaceOverlapTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundReplaceTestsPrivate;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderOwnSound Old = MakeSound(OldSeconds, OldPacket, TEXT("Radio"));
	const FWorldBuilderOwnSound New = MakeSound(NewSeconds, NewPacket, TEXT("Edited radio"));
	Mission.OwnSounds.Add(Old);
	Mission.FilmClips = {MakePiece(Old, ShortPart, OldSeconds - ShortPart), MakePiece(Old, NewSeconds, NewSeconds),
		MakePiece(Old, 0.f, ShortPart)};
	Mission.FilmClips[1].FadeIn = Fade;
	Mission.FilmClips[1].FadeOut = Fade;
	FText Error;
	TestTrue(TEXT("The shorter recording replaces the old one"), Bench.Editor.GetFilms().ReplaceOwnSound(Old.Id, New, Moved, Error));
	if (not TestEqual(TEXT("All pieces still exist"), Mission.FilmClips.Num(), 3))
	{
		return false;
	}
	const FWorldBuilderFilmClip& Head = Mission.FilmClips[0];
	TestTrue(TEXT("A piece missing its beginning waits for the surviving sound"),
		Head.Start == Start + ShortPart && Head.SoundOffset == 0.f && Head.Seconds == NewSeconds);
	const FWorldBuilderFilmClip& Tail = Mission.FilmClips[1];
	TestTrue(TEXT("A piece missing its end plays only what is left"), Tail.Start == Start && Tail.SoundOffset == Moved
		&& Tail.SoundOffset + Tail.Seconds == NewSeconds && Tail.FadeIn + Tail.FadeOut <= Tail.Seconds);
	const FWorldBuilderFilmClip& Gone = Mission.FilmClips[2];
	TestTrue(TEXT("A piece with nothing left plays the new sound from its old start"),
		Gone.Start == Start && Gone.SoundOffset == 0.f && Gone.Seconds == NewSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundReplaceMergeTest, "RTS.WorldBuilder.OwnSound.ReplaceReusesExistingSound",
	WorldBuilderOwnSoundReplaceTestsPrivate::Flags)

bool FWorldBuilderOwnSoundReplaceMergeTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundReplaceTestsPrivate;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderOwnSound Old = MakeSound(NewSeconds, OldPacket, TEXT("Old"));
	FWorldBuilderOwnSound Existing = MakeSound(OldSeconds, NewPacket, TEXT("Already here"));
	Existing.Track = EWorldBuilderFilmTrack::Music;
	Mission.OwnSounds = {Old, Existing};
	Mission.FilmClips = {MakePiece(Old, 0.f, ShortPart), MakePiece(Existing, 0.f, OldSeconds)};
	FWorldBuilderOwnSound New = Existing;
	New.Name = TEXT("Another name");
	New.Track = EWorldBuilderFilmTrack::Sound;
	FText Error;
	TestTrue(TEXT("The map reuses the same recording"), Bench.Editor.GetFilms().ReplaceOwnSound(Old.Id, New, -Moved, Error));
	TestTrue(TEXT("Only the existing copy remains, with its own name and row"), Mission.OwnSounds == TArray<FWorldBuilderOwnSound>{Existing});
	if (not TestEqual(TEXT("Both pieces use the existing copy"), WorldBuilderOwnSounds::CountUses(Mission, Existing.Id), 2))
	{
		return false;
	}
	const FWorldBuilderFilmClip& Piece = Mission.FilmClips[0];
	TestTrue(TEXT("When the new recording starts earlier, the piece still plays the same part in the same row as its sound"),
		Piece.SoundOffset == Moved && Piece.Start == Start && Piece.Seconds == ShortPart && Piece.Track == Existing.Track);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundReplaceRejectTest, "RTS.WorldBuilder.OwnSound.ReplaceRejectsMissingOrDamagedSound",
	WorldBuilderOwnSoundReplaceTestsPrivate::Flags)

bool FWorldBuilderOwnSoundReplaceRejectTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundReplaceTestsPrivate;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderOwnSound Old = MakeSound(OldSeconds, OldPacket, TEXT("Old"));
	const FWorldBuilderOwnSound New = MakeSound(NewSeconds, NewPacket, TEXT("New"));
	FWorldBuilderFilmEditor& Film = Bench.Editor.GetFilms();
	FText Error;
	TestTrue(TEXT("Applying to an empty list reports that the sound is missing"), not Film.ReplaceOwnSound(Old.Id, New, 0.f, Error)
		&& not Error.IsEmpty());
	Mission.OwnSounds.Add(Old);
	FWorldBuilderOwnSound Damaged = New;
	Damaged.Data.Reset();
	TestTrue(TEXT("Damaged audio cannot replace a working recording"), not Film.ReplaceOwnSound(Old.Id, Damaged, 0.f, Error)
		&& not Error.IsEmpty());
	for (const float Invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
	{
		TestTrue(TEXT("A damaged edit position is rejected"), not Film.ReplaceOwnSound(Old.Id, New, Invalid, Error) && not Error.IsEmpty());
	}
	TestTrue(TEXT("The map and its undo history are untouched by rejected edits"),
		Mission.OwnSounds == TArray<FWorldBuilderOwnSound>{Old} && not Bench.History.GetCanUndo());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundReplaceLimitTest, "RTS.WorldBuilder.OwnSound.ReplaceHonorsTheMapSizeLimit",
	WorldBuilderOwnSoundReplaceTestsPrivate::Flags)

bool FWorldBuilderOwnSoundReplaceLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnSoundReplaceTestsPrivate;
	constexpr int32 LongSeconds = static_cast<int32>(MaxSeconds);
	constexpr int32 LongPackets = LongSeconds * SampleRate / PacketSamples;
	constexpr int32 HeaderBytes = sizeof(uint16);
	constexpr int32 AlmostFullPacket = static_cast<int32>((MaxMapBytes - PeakCount) / LongPackets) - HeaderBytes;
	FBench Bench;
	FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderOwnSound Old = MakeSound(OldSeconds, OldPacket, TEXT("Old"));
	const FWorldBuilderOwnSound Other = MakeSound(LongSeconds, OtherPacket, TEXT("Other"), AlmostFullPacket);
	const FWorldBuilderOwnSound New = MakeSound(NewSeconds, NewPacket, TEXT("New"), MaxPacketBytes);
	Mission.OwnSounds = {Old, Other};
	Mission.FilmClips = {MakePiece(Old, 0.f, OldSeconds)};
	const FString OldId = Old.Id;
	FText Error;
	TestTrue(TEXT("The larger replacement cannot make the map too large"),
		not Bench.Editor.GetFilms().ReplaceOwnSound(OldId, New, 0.f, Error) && not Error.IsEmpty());
	TestTrue(TEXT("The old sound remains available to the film"), WorldBuilderOwnSounds::Find(Mission.OwnSounds, OldId) != nullptr
		&& WorldBuilderOwnSounds::CountUses(Mission, OldId) == 1);
	return true;
}

#endif
