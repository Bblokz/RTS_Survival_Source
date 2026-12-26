// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmFile.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#include <limits>

namespace WorldBuilderFilmFileTestsPrivate
{
	constexpr int32 FirstShotCountCutoff = 8;
	constexpr int32 OldVersion = 4;
	constexpr int32 FilmVersion = 7;
	constexpr int32 TimelineVersion = 12;
	constexpr float Quarter = 0.25f;
	constexpr float Half = 0.5f;
	constexpr float ThreeQuarters = 0.75f;
	constexpr float ShortBlend = 0.1f;
	constexpr float TooLarge = 1000000.f;
	constexpr uint8 LayoutVersion = 1;
	constexpr int32 LayoutSize = sizeof(uint8);
	constexpr int32 CountSize = sizeof(int32);
	constexpr int32 ShotCountOffset = LayoutSize;
	constexpr int32 ClipCountOffsetWithoutShots = ShotCountOffset + CountSize;
	constexpr int32 FirstClipOffset = ClipCountOffsetWithoutShots + CountSize;
	constexpr int32 ClipChoices = 5;
	constexpr int32 MarkerCountOffsetWithoutClips = FirstClipOffset;
	constexpr int32 FirstMarkerOffset = MarkerCountOffsetWithoutClips + CountSize;
	constexpr uint8 UnknownChoice = MAX_uint8;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Cutting Room"), TEXT("Highlands"), WorldBuilderLimits::SmallMapComponents);
	}

	int32 ReadVersion(const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes);
		uint32 Magic = 0;
		int32 Version = 0;
		Reader << Magic << Version;
		return Version;
	}

	TSharedPtr<FWorldBuilderDocument> LoadMap(const TArray<uint8>& Bytes)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Bytes, Error);
	}

	TArray<uint8> WriteSection(FWorldBuilderMission Mission)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderFilmFile::Serialize(Writer, Mission);
		return Bytes;
	}

	bool ReadSection(const TArray<uint8>& Bytes, FWorldBuilderMission& Mission)
	{
		FMemoryReader Reader(Bytes);
		WorldBuilderFilmFile::Serialize(Reader, Mission);
		return not Reader.IsError();
	}

	template <typename ValueType>
	TArray<uint8> ChangeField(TArray<uint8> Bytes, const int32 Offset, ValueType Value)
	{
		FMemoryWriter Writer(Bytes);
		Writer.Seek(Offset);
		Writer << Value;
		return Bytes;
	}

	void WriteWildClip(FArchive& Archive)
	{
		uint8 Track = static_cast<uint8>(EWorldBuilderFilmTrack::Music);
		uint8 Preset = static_cast<uint8>(EWorldBuilderTitlePreset::Large);
		uint8 Effect = static_cast<uint8>(EWorldBuilderFilmEffect::Explosion);
		uint8 Explosion = static_cast<uint8>(EWorldBuilderExplosionSize::Medium);
		uint8 Fire = static_cast<uint8>(EWorldBuilderFireSize::Medium);
		Archive << Track << Preset << Effect << Explosion << Fire;

		int32 Film = MAX_int32;
		float BadNumber = std::numeric_limits<float>::quiet_NaN();
		float Infinite = std::numeric_limits<float>::infinity();
		float TooHigh = TooLarge;
		float Zero = 0.f;
		double BadPosition = std::numeric_limits<double>::infinity();
		double FinitePosition = 0.0;
		Archive << Film << BadNumber << TooHigh << Infinite << Zero << TooHigh << TooHigh;
		Archive << BadPosition << FinitePosition << Infinite << TooHigh << Zero << TooHigh;

		FString Id = TEXT("Mu\tSi\nC");
		FString Title = FString::ChrN(WorldBuilderFilmLimits::MaxTextLength + 1, TEXT('A'));
		FString Second = FString::ChrN(WorldBuilderFilmLimits::MaxSecondTextLength + 1, TEXT('B'));
		WorldBuilderTriggerFile::SerializeText(Archive, Id, Id.Len());
		WorldBuilderTriggerFile::SerializeText(Archive, Title, Title.Len());
		WorldBuilderTriggerFile::SerializeText(Archive, Second, Second.Len());
	}

	TArray<uint8> WriteWildSection()
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		uint8 Layout = LayoutVersion;
		int32 NoShots = 0;
		int32 OneClip = 1;
		Writer << Layout << NoShots << OneClip;
		WriteWildClip(Writer);

		int32 OneMarker = 1;
		uint8 Color = static_cast<uint8>(EWorldBuilderMarkerColor::Red);
		int32 Film = INDEX_NONE;
		float Seconds = std::numeric_limits<float>::infinity();
		FString Note = FString::ChrN(WorldBuilderFilmLimits::MaxNoteLength + 1, TEXT('C'));
		Writer << OneMarker << Color << Film << Seconds;
		WorldBuilderTriggerFile::SerializeText(Writer, Note, Note.Len());
		return Bytes;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileLegacyTest, "RTS.WorldBuilder.FilmFileLegacy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileLegacyTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Shots.SetNum(FirstShotCountCutoff);
	Map->Mission.Shots[0].Caption = TEXT("The Crossing");
	TestEqual(TEXT("An ordinary intro still plays in old games"), ReadVersion(Map->ToBytes()), OldVersion);
	Map->Mission.Shots.SetNum(WorldBuilderShotLimits::MostShotsBefore);
	const TArray<uint8> Bytes = Map->ToBytes();
	TestEqual(TEXT("A full intro within the old limits still uses the film format"), ReadVersion(Bytes), FilmVersion);
	const TSharedPtr<FWorldBuilderDocument> Loaded = LoadMap(Bytes);
	if (not TestTrue(TEXT("The ordinary film loads"), Loaded.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("An ordinary film retains the same bytes across a save"), Loaded->ToBytes() == Bytes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileVersionTest, "RTS.WorldBuilder.FilmFileTimelineVersion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileVersionTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	using namespace WorldBuilderShotLimits;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	FWorldBuilderShot Short;
	Short.Seconds = MinSeconds;
	FWorldBuilderShot Long;
	Long.Seconds = MaxSeconds;
	FWorldBuilderShot Cut;
	Cut.BlendSeconds = 0.f;
	FWorldBuilderShot Trimmed;
	Trimmed.WayStart = Quarter;
	Trimmed.WayEnd = ThreeQuarters;
	for (const FWorldBuilderShot& Shot : {Short, Long, Cut, Trimmed})
	{
		Map->Mission.Shots = {Shot};
		TestEqual(TEXT("An edit to timing or the camera path requires a timeline game"), ReadVersion(Map->ToBytes()), TimelineVersion);
	}

	Map->Mission.Shots.SetNum(MostShotsBefore + 1);
	TestEqual(TEXT("A longer list of shots requires a timeline game"), ReadVersion(Map->ToBytes()), TimelineVersion);
	Map->Mission.Shots.Reset();
	Map->Mission.FilmClips.AddDefaulted();
	TestEqual(TEXT("A piece alone requires a timeline game"), ReadVersion(Map->ToBytes()), TimelineVersion);
	Map->Mission.FilmClips.Reset();
	Map->Mission.FilmMarkers.AddDefaulted();
	TestEqual(TEXT("A flag alone requires a timeline game"), ReadVersion(Map->ToBytes()), TimelineVersion);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileRoundTripTest, "RTS.WorldBuilder.FilmFileRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileRoundTripTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	FWorldBuilderShot& Shot = Map->Mission.Shots.AddDefaulted_GetRef();
	Shot.Seconds = WorldBuilderShotLimits::MinSeconds;
	Shot.BlendSeconds = ShortBlend;
	Shot.WayStart = Quarter;
	Shot.WayEnd = ThreeQuarters;
	Shot.Flight = WorldBuilderShotLimits::MaxFlight;
	FWorldBuilderFilmClip& Clip = Map->Mission.FilmClips.AddDefaulted_GetRef();
	Clip.Track = EWorldBuilderFilmTrack::Voice;
	Clip.Film = Shot.Flight;
	Clip.Start = Quarter;
	Clip.SoundId = TEXT("TheBridge");
	Clip.SoundOffset = Half;
	Clip.Text = TEXT("The Bridge");
	Clip.SecondText = TEXT("First Watch");
	FWorldBuilderFilmMarker& Marker = Map->Mission.FilmMarkers.AddDefaulted_GetRef();
	Marker.Film = Shot.Flight;
	Marker.Seconds = Quarter;
	Marker.Color = EWorldBuilderMarkerColor::Purple;
	Marker.Note = TEXT("A Quiet Start");
	const TSharedPtr<FWorldBuilderDocument> Loaded = LoadMap(Map->ToBytes());
	if (not TestTrue(TEXT("The edited film and its shot load"), Loaded.IsValid() && Loaded->Mission.Shots.Num() == 1))
	{
		return false;
	}
	const FWorldBuilderShot& Restored = Loaded->Mission.Shots[0];
	TestEqual(TEXT("The flight keeps its shorter shot"), Restored.Seconds, Shot.Seconds);
	TestEqual(TEXT("The camera keeps its transition time"), Restored.BlendSeconds, Shot.BlendSeconds);
	TestEqual(TEXT("The camera keeps the beginning of its trimmed path"), Restored.WayStart, Shot.WayStart);
	TestEqual(TEXT("The camera keeps the end of its trimmed path"), Restored.WayEnd, Shot.WayEnd);
	TestEqual(TEXT("The camera keeps its flight"), Restored.Flight, Shot.Flight);
	TestTrue(TEXT("The film keeps its piece"), Loaded->Mission.FilmClips == Map->Mission.FilmClips);
	TestTrue(TEXT("The film keeps its flag"), Loaded->Mission.FilmMarkers == Map->Mission.FilmMarkers);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileShotLimitsTest, "RTS.WorldBuilder.FilmFileShotLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileShotLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	using namespace WorldBuilderShotLimits;
	constexpr int32 BlendOffset = ShotCountOffset + CountSize;
	constexpr int32 WayStartOffset = BlendOffset + sizeof(float);
	constexpr int32 WayEndOffset = WayStartOffset + sizeof(float);
	FWorldBuilderMission Mission;
	Mission.Shots.AddDefaulted();
	const TArray<uint8> Bytes = WriteSection(Mission);
	const float NaN = std::numeric_limits<float>::quiet_NaN();
	const float Infinity = std::numeric_limits<float>::infinity();
	const TArray<uint8> WildBlend = ChangeField(Bytes, BlendOffset, TooLarge);
	const TArray<uint8> WildWay = ChangeField(ChangeField(WildBlend, WayStartOffset, NaN), WayEndOffset, Infinity);
	if (not TestTrue(TEXT("A film with broken camera settings can still be opened"), ReadSection(WildWay, Mission)))
	{
		return false;
	}
	TestEqual(TEXT("A slow transition stops at the limit"), Mission.Shots[0].BlendSeconds, MaxBlendSeconds);
	TestEqual(TEXT("The unusable path starts at the beginning"), Mission.Shots[0].WayStart, 0.f);
	TestEqual(TEXT("The unusable path ends at the end"), Mission.Shots[0].WayEnd, 1.f);
	TestTrue(TEXT("A negative blend cuts straight to the next shot"),
	         ReadSection(ChangeField(Bytes, BlendOffset, -TooLarge), Mission) && Mission.Shots[0].BlendSeconds == 0.f);
	const TArray<uint8> TinyWay = ChangeField(ChangeField(Bytes, WayStartOffset, 0.f), WayEndOffset, MinWayPart * Half);
	TestTrue(TEXT("A path too small to travel resets to a full path"), ReadSection(TinyWay, Mission) && Mission.Shots[0].WayEnd == 1.f);
	const TArray<uint8> BackwardWay = ChangeField(ChangeField(Bytes, WayStartOffset, ThreeQuarters), WayEndOffset, Quarter);
	TestTrue(TEXT("A path running backward resets to a full path"), ReadSection(BackwardWay, Mission) && Mission.Shots[0].WayStart == 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileClipLimitsTest, "RTS.WorldBuilder.FilmFileClipLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileClipLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	using namespace WorldBuilderFilmLimits;
	FWorldBuilderMission Mission;
	if (not TestTrue(TEXT("A section with long texts and broken numbers opens"),
	                 ReadSection(WriteWildSection(), Mission) && Mission.FilmClips.Num() == 1 && Mission.FilmMarkers.Num() == 1))
	{
		return false;
	}
	const FWorldBuilderFilmClip& Clip = Mission.FilmClips[0];
	TestEqual(TEXT("A missing start defaults to the opening"), Clip.Start, 0.f);
	TestEqual(TEXT("An extra long piece ends at the length limit"), Clip.Seconds, MaxClipSeconds);
	TestEqual(TEXT("A broken fade cannot keep music silent forever"), Clip.FadeIn, 0.f);
	TestEqual(TEXT("Volume stays within the mixer limit"), Clip.Volume, MaxVolume);
	TestEqual(TEXT("The sound offset stays within the time limit"), Clip.SoundOffset, MaxStartSeconds);
	TestTrue(TEXT("The sound id keeps its spelling but loses controls"), Clip.SoundId.Equals(TEXT("MuSiC"), ESearchCase::CaseSensitive));
	TestEqual(TEXT("The title is shortened"), Clip.Text.Len(), MaxTextLength);
	TestEqual(TEXT("The subtitle is shortened"), Clip.SecondText.Len(), MaxSecondTextLength);
	TestEqual(TEXT("The piece belongs to a possible film"), Clip.Film, WorldBuilderShotLimits::MaxFlight);
	TestTrue(TEXT("The position of a world effect stays finite"), Clip.Position.IsZero());
	TestEqual(TEXT("The sun cannot rise too high"), Clip.SunHeight, WorldBuilderLightLimits::MaxHeight);
	TestEqual(TEXT("Fog stays within the map's limits"), Clip.FogDensity, WorldBuilderLightLimits::MaxFog);
	const FWorldBuilderFilmMarker& Marker = Mission.FilmMarkers[0];
	TestEqual(TEXT("The flag is moved to the first possible film"), Marker.Film, 0);
	TestEqual(TEXT("A flag with a broken time goes to the opening"), Marker.Seconds, 0.f);
	TestEqual(TEXT("The note is shortened"), Marker.Note.Len(), MaxNoteLength);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileCountsTest, "RTS.WorldBuilder.FilmFileCounts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileCountsTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	using namespace WorldBuilderFilmLimits;
	FWorldBuilderMission Mission;
	const TArray<uint8> Bytes = WriteSection(Mission);
	TestTrue(TEXT("A section with three empty lists opens"), ReadSection(Bytes, Mission));
	TestFalse(TEXT("Shot settings cannot name an extra shot"), ReadSection(ChangeField(Bytes, ShotCountOffset, 1), Mission));
	const int32 NegativeCount = INDEX_NONE;
	TestFalse(TEXT("A negative clip count is damaged"), ReadSection(ChangeField(Bytes, ClipCountOffsetWithoutShots, NegativeCount), Mission));
	TestFalse(TEXT("Too many pieces are refused"), ReadSection(ChangeField(Bytes, ClipCountOffsetWithoutShots, MaxClips + 1), Mission));
	TestFalse(TEXT("Too many flags are refused"), ReadSection(ChangeField(Bytes, MarkerCountOffsetWithoutClips, MaxMarkers + 1), Mission));
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.FilmClips.SetNum(MaxClips);
	Map->Mission.FilmMarkers.SetNum(MaxMarkers);
	TestTrue(TEXT("A map can save a full cutting room"), LoadMap(Map->ToBytes()).IsValid());
	Map->Mission.FilmMarkers.AddDefaulted();
	TestTrue(TEXT("A map cannot save flags above the limit"), Map->ToBytes().IsEmpty());
	Map->Mission.FilmMarkers.Reset();
	Map->Mission.FilmClips.AddDefaulted();
	TestTrue(TEXT("A map cannot save pieces above the limit"), Map->ToBytes().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileChoicesTest, "RTS.WorldBuilder.FilmFileChoices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileChoicesTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	FWorldBuilderMission Mission;
	TestFalse(TEXT("The game cannot load an unfamiliar cutting room layout"),
	          ReadSection(ChangeField(WriteSection(Mission), 0, UnknownChoice), Mission));
	FWorldBuilderMission WithClip;
	WithClip.FilmClips.AddDefaulted();
	const TArray<uint8> ClipBytes = WriteSection(WithClip);
	for (int32 Choice = 0; Choice < ClipChoices; ++Choice)
	{
		TestFalse(TEXT("An unknown type in a piece damages the section"),
		          ReadSection(ChangeField(ClipBytes, FirstClipOffset + Choice, UnknownChoice), Mission));
	}
	FWorldBuilderMission WithMarker;
	WithMarker.FilmMarkers.AddDefaulted();
	const TArray<uint8> MarkerBytes = WriteSection(WithMarker);
	TestFalse(TEXT("An unknown flag color damages the section"), ReadSection(ChangeField(MarkerBytes, FirstMarkerOffset, UnknownChoice), Mission));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileShortSectionTest, "RTS.WorldBuilder.FilmFileShortSection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileShortSectionTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	FWorldBuilderMission Mission;
	TArray<uint8> Bytes = WriteSection(Mission);
	Bytes.Pop();
	TestFalse(TEXT("A section that ends early cannot be opened"), ReadSection(Bytes, Mission));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFilmFileMapEdgeTest, "RTS.WorldBuilder.FilmFileMapEdge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderFilmFileMapEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderFilmFileTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	FWorldBuilderFilmClip& Clip = Map->Mission.FilmClips.AddDefaulted_GetRef();
	Clip.Track = EWorldBuilderFilmTrack::World;
	Clip.Position = FVector2D(TooLarge, -TooLarge);
	const TSharedPtr<FWorldBuilderDocument> Loaded = LoadMap(Map->ToBytes());
	if (not TestTrue(TEXT("A map with an effect outside its edge can be opened"), Loaded.IsValid() && Loaded->Mission.FilmClips.Num() == 1))
	{
		return false;
	}
	const double Edge = Map->Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
	TestTrue(TEXT("The effect is brought inside the camera's edge"), Loaded->Mission.FilmClips[0].Position.Equals(FVector2D(Edge, -Edge)));
	const TSharedRef<FWorldBuilderDocument> Larger = FWorldBuilderDocument::MakeNew(
		TEXT("Larger Cutting Room"), TEXT("Highlands"), WorldBuilderLimits::LargeMapComponents);
	Larger->Mission = Loaded->Mission;
	const TSharedPtr<FWorldBuilderDocument> Reopened = LoadMap(Larger->ToBytes());
	TestTrue(TEXT("The same film on a larger map keeps the effect where it was"), Reopened.IsValid()
	         && Reopened->Mission.FilmClips.Num() == 1 && Reopened->Mission.FilmClips[0].Position.Equals(FVector2D(Edge, -Edge)));
	return true;
}

#endif
