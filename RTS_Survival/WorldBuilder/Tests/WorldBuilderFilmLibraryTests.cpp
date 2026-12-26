// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmLibrary.h"

namespace WorldBuilderFilmLibraryTestsPrivate
{
	constexpr float LongMusicSeconds = WorldBuilderFilmLimits::MaxClipSeconds + 1.f;
	constexpr float LoopClipSeconds = 10.f;
	constexpr float MusicFadeSeconds = 0.5f;

	FWorldBuilderSound MakeSound(const TCHAR* const Id, const TCHAR* const Name, const EWorldBuilderSoundKind Kind)
	{
		FWorldBuilderSound Sound;
		Sound.Id = Id;
		Sound.Name = FText::FromString(Name);
		Sound.Kind = Kind;
		return Sound;
	}

	FWorldBuilderLibraryItem MakeItem(const TCHAR* const Name, const TCHAR* const Group = TEXT(""), const TCHAR* const Words = TEXT(""))
	{
		FWorldBuilderLibraryItem Item;
		Item.Name = FText::FromString(Name);
		Item.Group = FText::FromString(Group);
		Item.Words = Words;
		return Item;
	}

	const FWorldBuilderLibraryItem* FindSound(const TArray<FWorldBuilderLibraryItem>& Items, const TCHAR* const Id)
	{
		return Items.FindByPredicate([Id](const FWorldBuilderLibraryItem& Item)
		{
			return Item.Clip.SoundId.Equals(Id, ESearchCase::CaseSensitive);
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibraryEmptySearchTest, "RTS.WorldBuilder.FilmLibraryEmptySearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibraryEmptySearchTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	const TArray<FWorldBuilderLibraryItem> Items = {MakeItem(TEXT("Zulu")), MakeItem(TEXT("Alpha"))};
	const TArray<int32> InOrder = {0, 1};
	TestTrue(TEXT("An empty list stays empty"), WorldBuilderFilmLibrary::Search({}, TEXT("title"), {}).IsEmpty());
	TestTrue(TEXT("Whitespace keeps the displayed order"), WorldBuilderFilmLibrary::Search(Items, TEXT(" \t "), {}) == InOrder);
	TestTrue(TEXT("A row with no items stays empty"), WorldBuilderFilmLibrary::Search(Items, TEXT(""), EWorldBuilderFilmTrack::Voice).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibrarySearchOrderTest, "RTS.WorldBuilder.FilmLibrarySearchOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibrarySearchOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	const TArray<FWorldBuilderLibraryItem> Items =
	{
		MakeItem(TEXT("Demolition"), TEXT("Explosions")),
		MakeItem(TEXT("Heavy explosion")),
		MakeItem(TEXT("Explosion in the street")),
		MakeItem(TEXT("Explosion across the river")),
		MakeItem(TEXT("Wind"))
	};
	const TArray<int32> Expected = {2, 3, 1, 0};
	TestTrue(TEXT("Name prefixes rank first, with original order within a rank"),
	         WorldBuilderFilmLibrary::Search(Items, TEXT("EXPlosion"), {}) == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibrarySearchWordsTest, "RTS.WorldBuilder.FilmLibrarySearchWords",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibrarySearchWordsTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	FWorldBuilderLibraryItem Voice = MakeItem(TEXT("B\u00dcLOW at the bridge"), TEXT("Briefing"), TEXT("Hold the position"));
	Voice.Track = EWorldBuilderFilmTrack::Voice;
	const TArray<FWorldBuilderLibraryItem> Items = {Voice, MakeItem(TEXT("Bulow"), TEXT("Briefing"))};
	const TArray<int32> Expected = {0};
	TestTrue(TEXT("All words can match across the name, group, transcript and track"),
	         WorldBuilderFilmLibrary::Search(Items, TEXT("bulow briefing hold voices"), {}) == Expected);
	TestTrue(TEXT("An accented query matches the same word"), WorldBuilderFilmLibrary::Search(
		         Items, TEXT("Bu\u0308low"), EWorldBuilderFilmTrack::Voice) == Expected);
	TestTrue(TEXT("A missing word excludes the voice"), WorldBuilderFilmLibrary::Search(Items, TEXT("bulow retreat"), {}).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibraryExplosionSearchTest, "RTS.WorldBuilder.FilmLibraryExplosionSearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibraryExplosionSearchTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	Sounds->Sounds.Add(MakeSound(TEXT("blast"), TEXT("Distant blast"), EWorldBuilderSoundKind::Sound));
	Sounds->Sounds.Last().Group = FText::FromString(TEXT("Explosions"));
	const TArray<FWorldBuilderLibraryItem> Items = WorldBuilderFilmLibrary::MakeAll(Sounds, {});
	const TArray<int32> Audio = WorldBuilderFilmLibrary::Search(Items, TEXT("explosion"), EWorldBuilderFilmTrack::Sound);
	if (TestEqual(TEXT("The sound row contains the explosion recording"), Audio.Num(), 1))
	{
		TestEqual(TEXT("The recording can be dragged"), Items[Audio[0]].Clip.SoundId, FString(TEXT("blast")));
	}
	const TArray<int32> Effects = WorldBuilderFilmLibrary::Search(Items, TEXT("explosion"), EWorldBuilderFilmTrack::World);
	TestEqual(TEXT("The picture row has every size"), Effects.Num(), static_cast<int32>(EWorldBuilderExplosionSize::Count));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibraryTrackOrderTest, "RTS.WorldBuilder.FilmLibraryTrackOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibraryTrackOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	Sounds->Sounds =
	{
		MakeSound(TEXT("blast"), TEXT("Blast"), EWorldBuilderSoundKind::Sound),
		MakeSound(TEXT("rush"), TEXT("Rush"), EWorldBuilderSoundKind::Music),
		MakeSound(TEXT("orders"), TEXT("New orders"), EWorldBuilderSoundKind::Voice)
	};
	const TArray<FWorldBuilderLibraryItem> Items = WorldBuilderFilmLibrary::MakeAll(Sounds, {});
	TArray<EWorldBuilderFilmTrack> RowOrder;
	for (const FWorldBuilderLibraryItem& Item : Items)
	{
		if (RowOrder.IsEmpty() || RowOrder.Last() != Item.Track)
		{
			RowOrder.Add(Item.Track);
		}
	}
	const TArray<EWorldBuilderFilmTrack> Expected =
	{
		EWorldBuilderFilmTrack::Title, EWorldBuilderFilmTrack::Voice, EWorldBuilderFilmTrack::Music,
		EWorldBuilderFilmTrack::Sound, EWorldBuilderFilmTrack::World
	};
	TestTrue(TEXT("The library opens in timeline row order"), RowOrder == Expected);
	const TArray<FWorldBuilderLibraryItem> Presets = WorldBuilderFilmLibrary::MakeAll(nullptr, {});
	const TArray<int32> Titles = WorldBuilderFilmLibrary::Search(Presets, TEXT(""), EWorldBuilderFilmTrack::Title);
	TestEqual(TEXT("Every title is available without the sound asset"), Titles.Num(), static_cast<int32>(EWorldBuilderTitlePreset::Count));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibrarySoundLimitsTest, "RTS.WorldBuilder.FilmLibrarySoundLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibrarySoundLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	Sounds->Sounds =
	{
		MakeSound(TEXT("long"), TEXT("Long music"), EWorldBuilderSoundKind::Music),
		MakeSound(TEXT("nan"), TEXT("Unmeasured voice"), EWorldBuilderSoundKind::Voice),
		MakeSound(TEXT("inf"), TEXT("Unbounded sound"), EWorldBuilderSoundKind::Sound)
	};
	Sounds->Sounds[0].Seconds = LongMusicSeconds;
	Sounds->Sounds[1].Seconds = std::numeric_limits<float>::quiet_NaN();
	Sounds->Sounds[2].Seconds = std::numeric_limits<float>::infinity();

	const TArray<FWorldBuilderLibraryItem> Items = WorldBuilderFilmLibrary::MakeAll(Sounds, {});
	for (const FWorldBuilderSound& Sound : Sounds->Sounds)
	{
		const FWorldBuilderLibraryItem* const Item = FindSound(Items, *Sound.Id);
		if (not TestNotNull(TEXT("The sound is still available"), Item))
		{
			continue;
		}
		const float Expected = Sound.Kind == EWorldBuilderSoundKind::Music ?
			WorldBuilderFilmLimits::MaxClipSeconds : WorldBuilderFilmLimits::MinClipSeconds;
		TestEqual(Sound.Name.ToString(), Item->Clip.Seconds, Expected);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibraryMusicLoopTest, "RTS.WorldBuilder.FilmLibraryMusicLoop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibraryMusicLoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	constexpr float MeasuredSeconds = 30.f;
	UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	FWorldBuilderSound& Loop = Sounds->Sounds.Add_GetRef(MakeSound(TEXT("loop"), TEXT("March (loop)"), EWorldBuilderSoundKind::Music));
	Loop.bLoops = true;
	Loop.Seconds = MeasuredSeconds;
	const TArray<FWorldBuilderLibraryItem> Items = WorldBuilderFilmLibrary::MakeAll(Sounds, {});
	const FWorldBuilderLibraryItem* const Item = FindSound(Items, TEXT("loop"));
	if (not TestNotNull(TEXT("The music loop is in the library"), Item))
	{
		return false;
	}
	TestEqual(TEXT("Dragging a loop starts with ten seconds"), Item->Clip.Seconds, LoopClipSeconds);
	TestEqual(TEXT("The library shows a full pass of the loop"), Item->SoundSeconds, MeasuredSeconds);
	TestEqual(TEXT("The music comes in gently"), Item->Clip.FadeIn, MusicFadeSeconds);
	TestEqual(TEXT("The music goes out gently"), Item->Clip.FadeOut, MusicFadeSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibraryMissingEffectTest, "RTS.WorldBuilder.FilmLibraryMissingEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibraryMissingEffectTest::RunTest(const FString&)
{
	const UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	TestNull(TEXT("No explosion asset for an empty list"), Sounds->LoadExplosion(static_cast<int32>(EWorldBuilderExplosionSize::Small)));
	TestNull(TEXT("No fire asset for an empty list"), Sounds->LoadFire(static_cast<int32>(EWorldBuilderFireSize::Small)));
	TestNull(TEXT("A negative size has no explosion"), Sounds->LoadExplosion(INDEX_NONE));
	TestNull(TEXT("A size beyond the fire presets has no effect"), Sounds->LoadFire(static_cast<int32>(EWorldBuilderFireSize::Count)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibrarySoundIdTest, "RTS.WorldBuilder.FilmLibrarySoundId",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibrarySoundIdTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	TestNull(TEXT("An empty asset cannot resolve a sound"), Sounds->Find(TEXT("briefing")));
	Sounds->Sounds.Add(MakeSound(TEXT("briefing"), TEXT("Briefing"), EWorldBuilderSoundKind::Voice));
	TestNotNull(TEXT("A saved sound id resolves"), Sounds->Find(TEXT("briefing")));
	TestNull(TEXT("A different id does not resolve"), Sounds->Find(TEXT("BRIEFING")));

	Sounds->Sounds.Insert(MakeSound(TEXT("arrival"), TEXT("Arrival"), EWorldBuilderSoundKind::Voice), 0);
	FWorldBuilderFilmClip Clip;
	Clip.Track = EWorldBuilderFilmTrack::Voice;
	Clip.SoundId = TEXT("briefing");
	TestEqual(TEXT("Rebuilding the list still gives the saved sound its name"),
	          WorldBuilderFilmLibrary::GetClipName(Clip, Sounds, {}).ToString(), FString(TEXT("Briefing")));
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmLibraryMeasureMissingSoundTest, "RTS.WorldBuilder.FilmLibraryMeasureMissingSound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmLibraryMeasureMissingSoundTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmLibraryTestsPrivate;
	UWorldBuilderSoundList* const Sounds = NewObject<UWorldBuilderSoundList>();
	TestTrue(TEXT("Measuring an empty list succeeds"), Sounds->Measure().IsEmpty());
	FWorldBuilderSound& Missing = Sounds->Sounds.Add_GetRef(
		MakeSound(TEXT("missing"), TEXT("Missing sound"), EWorldBuilderSoundKind::Sound));
	Missing.Seconds = LongMusicSeconds;
	Missing.bLoops = true;
	Missing.Peaks.SetNumZeroed(UWorldBuilderSoundList::PeakCount);

	const TArray<FString> Failures = Sounds->Measure();
	TestTrue(TEXT("The rebuild reports the missing recording"), Failures == TArray<FString>{Missing.Id});
	TestTrue(TEXT("The missing recording no longer displays its old waveform"), Missing.Peaks.IsEmpty());
	TestEqual(TEXT("The missing recording no longer has its old length"), Missing.Seconds, 0.f);
	TestFalse(TEXT("The missing recording no longer appears as a loop"), Missing.bLoops);
	return true;
}
#endif

#endif
