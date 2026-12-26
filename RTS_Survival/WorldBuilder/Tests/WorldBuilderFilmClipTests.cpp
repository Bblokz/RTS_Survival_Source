// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

#include <limits>

namespace WorldBuilderFilmClipTestsPrivate
{
	constexpr float Tolerance = 0.001f;
	constexpr float Half = 0.5f;
	constexpr float EqualPowerMiddle = 0.707107f;
	constexpr float Quarter = 0.25f;
	constexpr float CrossfadeStart = 4.f;
	constexpr float MusicSeconds = 8.f;
	constexpr float CaptionShotStart = 5.f;
	constexpr float CaptionDelay = 0.35f;

	FWorldBuilderFilmClip MakeClip(const EWorldBuilderFilmTrack Track, const float Start, const float Duration)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Track = Track;
		Clip.Start = Start;
		Clip.Seconds = Duration;
		return Clip;
	}

	FWorldBuilderFilmClip MakeEffect(const EWorldBuilderFilmEffect Effect, const float Start, const float Duration)
	{
		FWorldBuilderFilmClip Clip = MakeClip(EWorldBuilderFilmTrack::World, Start, Duration);
		Clip.Effect = Effect;
		return Clip;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipFadesTest, "RTS.WorldBuilder.FilmClipFades",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipFadesTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetShown;
	constexpr float Start = 2.f;
	constexpr float Length = 4.f;
	constexpr float LongFadeIn = 6.f;
	constexpr float ShortFadeOut = 2.f;
	FWorldBuilderFilmClip Clip = MakeClip(EWorldBuilderFilmTrack::Title, Start, Length);
	Clip.FadeIn = LongFadeIn;
	Clip.FadeOut = ShortFadeOut;
	TestEqual(TEXT("A title is hidden before it begins"), GetShown(Clip, Start - Half), 0.f);
	TestEqual(TEXT("The longer fade uses three quarters of the title"), GetShown(Clip, Start + Length * (1.f - Quarter)), 1.f, Tolerance);
	TestEqual(TEXT("The fade in is linear"), GetShown(Clip, Start + Length * (1.f - Quarter) * Half), Half, Tolerance);
	TestEqual(TEXT("The fade out is linear"), GetShown(Clip, Clip.GetEnd() - Length * Quarter * Half), Half, Tolerance);
	TestEqual(TEXT("The title is gone at its end"), GetShown(Clip, Clip.GetEnd()), 0.f);
	TestEqual(TEXT("An unknown time shows no title"), GetShown(Clip, std::numeric_limits<float>::quiet_NaN()), 0.f);
	TestEqual(TEXT("An infinite time shows no title"), GetShown(Clip, std::numeric_limits<float>::infinity()), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipMusicTest, "RTS.WorldBuilder.FilmClipMusicCrossfade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipMusicTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetLoudness;
	const FWorldBuilderFilmClip First = MakeClip(EWorldBuilderFilmTrack::Music, 0.f, MusicSeconds);
	FWorldBuilderFilmClip Second = MakeClip(EWorldBuilderFilmTrack::Music, CrossfadeStart, MusicSeconds);
	Second.Volume = Half;
	Second.FadeIn = MusicSeconds * Half;
	const TArray<FWorldBuilderFilmClip> Clips = {Second, First};
	const float Middle = FMath::Lerp(CrossfadeStart, First.GetEnd(), Half);
	TestEqual(TEXT("List order does not change which music begins first"), GetLoudness(Clips, 1, CrossfadeStart), 1.f, Tolerance);
	TestEqual(TEXT("The later track comes in from silence"), GetLoudness(Clips, 0, CrossfadeStart), 0.f);
	TestEqual(TEXT("The first track is still audible halfway through the overlap"), GetLoudness(Clips, 1, Middle), EqualPowerMiddle, Tolerance);
	TestEqual(TEXT("The later track keeps its own fade and volume"), GetLoudness(Clips, 0, Middle), EqualPowerMiddle * Quarter, Tolerance);
	TestEqual(TEXT("The later track plays alone after the overlap"), GetLoudness(Clips, 0, First.GetEnd()), Half, Tolerance);
	const TArray<FWorldBuilderFilmClip> Tied = {First, First};
	TestEqual(TEXT("Music with the same timing starts with the first piece in the list"), GetLoudness(Tied, 0, First.Start), 1.f, Tolerance);
	TestEqual(TEXT("The next piece with the same timing fades in"), GetLoudness(Tied, 1, First.Start), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipContainedMusicTest, "RTS.WorldBuilder.FilmClipContainedMusic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipContainedMusicTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetLoudness;
	constexpr float InnerSeconds = 3.f;
	const FWorldBuilderFilmClip Outer = MakeClip(EWorldBuilderFilmTrack::Music, 0.f, MusicSeconds);
	FWorldBuilderFilmClip Inner = MakeClip(EWorldBuilderFilmTrack::Music, CrossfadeStart, InnerSeconds);
	const TArray<FWorldBuilderFilmClip> Clips = {Outer, Inner};
	TestEqual(TEXT("The background music fades down over one second"), GetLoudness(Clips, 0, Inner.Start + Half), EqualPowerMiddle, Tolerance);
	TestEqual(TEXT("The inserted music plays alone"), GetLoudness(Clips, 0, Inner.Start + 1.f), 0.f, Tolerance);
	TestEqual(TEXT("The background music returns in the last second"), GetLoudness(Clips, 0, Inner.GetEnd() - Half), EqualPowerMiddle, Tolerance);
	TestEqual(TEXT("The background music is restored"), GetLoudness(Clips, 0, Inner.GetEnd()), 1.f, Tolerance);
	Inner.Seconds = Half;
	const TArray<FWorldBuilderFilmClip> ShortClips = {Outer, Inner};
	TestEqual(TEXT("A short insert holds the same transition in half its length"), GetLoudness(ShortClips, 1, Inner.Start + Quarter), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipVoiceTest, "RTS.WorldBuilder.FilmClipVoicesMix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipVoiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetLoudness;
	const FWorldBuilderFilmClip Voice = MakeClip(EWorldBuilderFilmTrack::Voice, 0.f, MusicSeconds);
	const FWorldBuilderFilmClip Music = MakeClip(EWorldBuilderFilmTrack::Music, CrossfadeStart, MusicSeconds);
	const FWorldBuilderFilmClip Title = MakeClip(EWorldBuilderFilmTrack::Title, CrossfadeStart, MusicSeconds);
	const TArray<FWorldBuilderFilmClip> Clips = {Voice, Music, Title};
	TestEqual(TEXT("A voice keeps its full volume over music"), GetLoudness(Clips, 0, CrossfadeStart), 1.f);
	TestEqual(TEXT("A voice does not fade the music in"), GetLoudness(Clips, 1, CrossfadeStart), 1.f);
	TestEqual(TEXT("A title cannot make a sound"), GetLoudness(Clips, 2, CrossfadeStart), 0.f);
	TestEqual(TEXT("An empty film is silent"), GetLoudness({}, 0, CrossfadeStart), 0.f);
	TestEqual(TEXT("There is no sound from a missing selection"), GetLoudness(Clips, INDEX_NONE, CrossfadeStart), 0.f);
	TestEqual(TEXT("There is no sound beyond the list"), GetLoudness(Clips, Clips.Num(), CrossfadeStart), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipLightTest, "RTS.WorldBuilder.FilmClipLight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipLightTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetLightAt;
	constexpr float Start = 2.f;
	constexpr float Length = 4.f;
	constexpr float BeforeYaw = 350.f;
	constexpr float AfterYaw = 10.f;
	constexpr float FogDensity = 3.f;
	FWorldBuilderLighting Before;
	Before.SunYaw = BeforeYaw;
	FWorldBuilderFilmClip Sun = MakeEffect(EWorldBuilderFilmEffect::Light, Start, Length);
	Sun.SunYaw = AfterYaw;
	FWorldBuilderFilmClip Fog = MakeEffect(EWorldBuilderFilmEffect::Fog, Start + Length * Quarter, Length);
	Fog.FogDensity = FogDensity;
	const TArray<FWorldBuilderFilmClip> Clips = {Fog, Sun};
	TestFalse(TEXT("An empty film has no lighting tracks"), WorldBuilderFilmClips::GetHasLight({}));
	TestTrue(TEXT("The film changes the map look"), WorldBuilderFilmClips::GetHasLight(Clips));
	TestTrue(TEXT("The landscape keeps its own light before the first change"), GetLightAt(Clips, Before, 0.f) == Before);
	const FWorldBuilderLighting Middle = GetLightAt(Clips, Before, Start + Length * Half);
	TestTrue(TEXT("The film takes control of the light"), Middle.bIsCustom);
	TestEqual(TEXT("The sun turns across north even when a fog change starts"), Middle.SunYaw, 0.f, Tolerance);
	const FWorldBuilderLighting End = GetLightAt(Clips, Before, Fog.GetEnd());
	TestEqual(TEXT("The film keeps the new sunlight"), End.SunYaw, AfterYaw, Tolerance);
	TestEqual(TEXT("The film keeps the new fog"), End.FogDensity, FogDensity, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipLightContinuityTest, "RTS.WorldBuilder.FilmClipLightContinuity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipLightContinuityTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetLightAt;
	constexpr float FullChange = 4.f;
	constexpr float NewBrightness = 2.f;
	constexpr float ThirdBrightness = 0.5f;
	FWorldBuilderFilmClip First = MakeEffect(EWorldBuilderFilmEffect::Light, 0.f, FullChange);
	First.SunBrightness = NewBrightness;
	FWorldBuilderFilmClip Second = MakeEffect(EWorldBuilderFilmEffect::Light, FullChange * Half, FullChange);
	Second.SunBrightness = First.SunBrightness;
	FWorldBuilderFilmClip Third = Second;
	Third.SunBrightness = ThirdBrightness;
	const FWorldBuilderLighting Before;
	const TArray<FWorldBuilderFilmClip> Clips = {Second, Third, First};
	const float AtCut = GetLightAt(Clips, Before, Second.Start).SunBrightness;
	const float MidBrightness = FMath::Lerp(Before.SunBrightness, NewBrightness, Half);
	TestEqual(TEXT("The next light begins with the sunlight already on screen"), AtCut, MidBrightness, Tolerance);
	constexpr float EasedBrightness = 1.353553f;
	TestEqual(TEXT("The next light eases in"),
	          GetLightAt(Clips, Before, Second.Start + FullChange * Quarter).SunBrightness, EasedBrightness, Tolerance);
	TestEqual(TEXT("For the same start time the last light has priority"), GetLightAt(Clips, Before, Second.GetEnd()).SunBrightness,
	          ThirdBrightness, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipBlackTest, "RTS.WorldBuilder.FilmClipBlack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipBlackTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	using WorldBuilderFilmClips::GetBlackAt;
	constexpr float Length = 2.f;
	constexpr float LateStart = 4.f;
	const FWorldBuilderFilmClip Out = MakeEffect(EWorldBuilderFilmEffect::FadeOut, 0.f, Length);
	const FWorldBuilderFilmClip In = MakeEffect(EWorldBuilderFilmEffect::FadeIn, LateStart, Length);
	TestEqual(TEXT("An empty film leaves the picture visible"), GetBlackAt({}, 0.f), 0.f);
	TestEqual(TEXT("A fade in placed at the start opens on black"), GetBlackAt({MakeEffect(EWorldBuilderFilmEffect::FadeIn, 0.f, Length)}, 0.f),
	          1.f);
	TestEqual(TEXT("A fade in later than the start leaves the opening picture alone"), GetBlackAt({In}, 0.f), 0.f);
	TestEqual(TEXT("A delayed fade in goes black the moment it starts"), GetBlackAt({In}, LateStart), 1.f);
	const TArray<FWorldBuilderFilmClip> Clips = {In, Out};
	TestEqual(TEXT("The picture fades to black"), GetBlackAt(Clips, Length * Half), Half, Tolerance);
	TestEqual(TEXT("Black remains between fades"), GetBlackAt(Clips, Length), 1.f);
	TestEqual(TEXT("The latest fade decides"), GetBlackAt(Clips, LateStart + Length * Half), Half, Tolerance);
	TestEqual(TEXT("The picture stays visible after the fade in"), GetBlackAt(Clips, In.GetEnd()), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipCaptionTest, "RTS.WorldBuilder.FilmClipCaptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipCaptionTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	constexpr float CaptionSeconds = 3.f;
	constexpr float FadeInMiddle = 0.35f;
	constexpr float FadeOutMiddle = 0.3f;
	FWorldBuilderShot Silent;
	Silent.Seconds = CaptionShotStart;
	FWorldBuilderShot Titled;
	Titled.Seconds = CaptionSeconds;
	Titled.Caption = TEXT("The Bridge");
	const TArray<FWorldBuilderFilmClip> Captions = WorldBuilderFilmClips::MakeCaptions({Silent, Titled});
	if (not TestEqual(TEXT("Only shots with words have captions"), Captions.Num(), 1))
	{
		return false;
	}
	const FWorldBuilderFilmClip& Caption = Captions[0];
	TestTrue(TEXT("The caption keeps its own words and look"),
	         Caption.Text.Equals(Titled.Caption, ESearchCase::CaseSensitive) && Caption.Preset == EWorldBuilderTitlePreset::Caption);
	const float FadeStart = CaptionShotStart + CaptionDelay;
	TestEqual(TEXT("The caption comes after the camera begins"), Caption.Start, FadeStart, Tolerance);
	TestEqual(TEXT("The caption fades in on the tour's timing"), WorldBuilderFilmClips::GetShown(Caption, FadeStart + FadeInMiddle), Half, Tolerance);
	TestEqual(TEXT("The caption fades out before the cut"),
	          WorldBuilderFilmClips::GetShown(Caption, CaptionShotStart + CaptionSeconds - FadeOutMiddle), Half, Tolerance);
	TestEqual(TEXT("The caption is gone at the cut"), WorldBuilderFilmClips::GetShown(Caption, CaptionShotStart + CaptionSeconds), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipListTest, "RTS.WorldBuilder.FilmClipList",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipListTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmClipTestsPrivate;
	FWorldBuilderFilmClip Early = MakeClip(EWorldBuilderFilmTrack::Title, 0.f, CrossfadeStart);
	Early.Film = WorldBuilderShotLimits::MaxFlight;
	Early.Text = TEXT("Before");
	FWorldBuilderFilmClip Late = Early;
	Late.Start = CrossfadeStart;
	Late.Text = TEXT("After");
	const TArray<FWorldBuilderFilmClip> Clips = {Late, FWorldBuilderFilmClip(), Early};
	TestTrue(TEXT("The film keeps only its own pieces in edit order"),
	         WorldBuilderFilmClips::ListFilm(Clips, Early.Film) == TArray<FWorldBuilderFilmClip>({Late, Early}));
	TestTrue(TEXT("A film with no pieces has an empty list"), WorldBuilderFilmClips::ListFilm(Clips, INDEX_NONE).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmClipCaseTest, "RTS.WorldBuilder.FilmClipTextCase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmClipCaseTest::RunTest(const FString&)
{
	FWorldBuilderFilmClip Original;
	Original.SecondText = TEXT("The Bridge");
	FWorldBuilderFilmClip Edited = Original;
	Edited.SecondText = TEXT("the bridge");
	TestFalse(TEXT("Changing the capitals of a subtitle is an edit"), Original == Edited);
	Edited = Original;
	Edited.SoundId = TEXT("Music");
	Original.SoundId = TEXT("music");
	TestFalse(TEXT("Changing the capitals of a sound id is an edit"), Original == Edited);
	FWorldBuilderFilmMarker OriginalMarker;
	OriginalMarker.Note = TEXT("The Bridge");
	FWorldBuilderFilmMarker EditedMarker = OriginalMarker;
	EditedMarker.Note = TEXT("the bridge");
	TestFalse(TEXT("Changing the capitals of a flag is an edit"), OriginalMarker == EditedMarker);
	return true;
}

#endif
