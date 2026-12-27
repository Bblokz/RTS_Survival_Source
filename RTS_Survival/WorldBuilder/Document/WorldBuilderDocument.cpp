// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderDocument.h"

#include "Algo/AnyOf.h"
#include "Algo/BinarySearch.h"
#include "Algo/ForEach.h"
#include "Algo/Sort.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderFilmFile.h"
#include "WorldBuilderObjectiveFile.h"
#include "WorldBuilderObjectiveTrigger.h"
#include "WorldBuilderOwnSoundFile.h"
#include "WorldBuilderTextCut.h"
#include "WorldBuilderTriggerFile.h"

#define LOCTEXT_NAMESPACE "WorldBuilderDocument"

namespace WorldBuilderDocumentPrivate
{
	// "RWBM" in the first four bytes of the file.
	constexpr uint32 FileMagic = 0x4D425752;
	// Versions 1 and 2 never left the developers.
	constexpr int32 FirstVersion = 3;
	// From this one on a map says that it cannot be played only when starts are missing or blocked.
	constexpr int32 FewRulesVersion = 4;
	// Variables, If/Then/Else and what comes with them. A map without those is written as the version before, so that
	// older games can still play it; one with them they refuse, instead of playing it wrongly.
	constexpr int32 NewTriggersVersion = 5;
	// Triggers for the light, sounds, care and supplies, lamps that are off and fog that is hidden at the start.
	constexpr int32 AtmosphereVersion = 6;
	// Camera flights, titles, gifts, capture points and the strikes that came with them, and air drops with a route.
	constexpr int32 FilmVersion = 7;
	// More triggers, folders or variables than the older games can hold.
	constexpr int32 LongListVersion = 8;
	// An enemy that is not Soviet: older games would give it a Soviet base and leave out its units.
	constexpr int32 EnemyFactionVersion = 9;
	// Places that the match looks for: random ones, on a line and of units.
	constexpr int32 PlaceVersion = 10;
	// More values of events, variables that are no numbers, and triggers with a maximum number of runs.
	constexpr int32 ValueVersion = 11;
	// The cutting room, and shots outside the old camera limits.
	constexpr int32 TimelineVersion = 12;
	constexpr int32 OwnSoundVersion = 13;
	constexpr int32 CurrentVersion = OwnSoundVersion;
	// What games before ValueVersion can read.
	constexpr int32 MostObjectsBefore = 6000;
	constexpr int32 MaxPreviewBytes = 4 * 1024 * 1024;
	constexpr int32 MaxLayers = 24;
	constexpr int32 MaxNameBytes = 1024;
	const FName BodyCompression = NAME_Zlib;
	constexpr double MaxCoordinateCm = 100000.0;
	// Heights are stored as whole steps of half a centimetre above the lowest allowed height.
	constexpr float HeightStepCm = 0.5f;
	constexpr int64 MaxBodyBytes = 64ll * 1024 * 1024;
	constexpr int32 MaxKey = 100000000;
	constexpr int32 MaxSections = 64;
	// Thousands of triggers with long texts still fit.
	constexpr int32 MaxSectionBytes = 32 * 1024 * 1024;

	/** Parts of the file after the objects; a game that does not know a number skips that part. */
	enum class ESection : uint8
	{
		Mission = 1,
		EnemyAI = 2,
		Points = 3,
		Regions = 4,
		ObjectiveKinds = 5,
		Difficulties = 6,
		PlayerRules = 7,
		// Only read: maps from before the trigger editor have it.
		OldTriggers = 8,
		Roads = 9,
		Shots = 10,
		OwnForces = 11,
		ObjectOwners = 12,
		LocalFog = 13,
		Triggers = 14,
		ObjectShapes = 15,
		// Lights that the player placed.
		Lamps = 16,
		// The shadows of clouds that drift over the map.
		LightFunction = 17,
		ObjectiveDetails = 18,
		MatchRules = 19,
		TriggerVariables = 20,
		// Background sounds, and what of the lights and the local fog waits for a trigger.
		Atmosphere = 21,
		// Which shots belong to a flight instead of the intro.
		ShotFlights = 22,
		// Only there when the enemy is not Soviet.
		EnemyFaction = 23,
		Films = 24,
		OwnSounds = 25
	};

	/** @return The section that must come before this one, because this one adds to its lists; itself when there is none. */
	ESection GetSectionBefore(const ESection Id)
	{
		switch (Id)
		{
		case ESection::Points: return ESection::Mission;
		case ESection::Regions: return ESection::Points;
		case ESection::ObjectiveKinds: return ESection::Regions;
		case ESection::Difficulties: return ESection::Mission;
		case ESection::OwnForces: return ESection::Mission;
		case ESection::OldTriggers: return ESection::ObjectiveKinds;
		case ESection::Triggers: return ESection::ObjectiveKinds;
		case ESection::ObjectiveDetails: return ESection::Triggers;
		case ESection::Atmosphere: return ESection::Lamps;
		case ESection::ShotFlights: return ESection::Shots;
		case ESection::Films: return ESection::Shots;
		default: return Id;
		}
	}

	/** @return False, with the archive failed and the memory cleared, when a damaged file ends too early. */
	bool SerializeBytes(FArchive& Archive, void* Data, const int64 Size)
	{
		if (Archive.IsLoading() && (Archive.IsError() || Size > Archive.TotalSize() - Archive.Tell()))
		{
			Archive.SetError();
			FMemory::Memzero(Data, Size);
			return false;
		}
		Archive.Serialize(Data, Size);
		return true;
	}

	/** Reads or writes the length of a list. An impossible one fails the archive, so no file is written that cannot be read. */
	bool SerializeCount(FArchive& Archive, int32& Count, const int32 MaxCount)
	{
		Archive << Count;
		if (Archive.IsSaving())
		{
			if (Count > MaxCount)
			{
				Archive.SetError();
			}
			return true;
		}
		if (Archive.IsError() || Count < 0 || Count > MaxCount)
		{
			Archive.SetError();
			Count = 0;
			return false;
		}
		return true;
	}

	/** Own string format: the engine's reader allocates whatever length a damaged file claims. */
	void SerializeText(FArchive& Archive, FString& Text, const int32 MaxBytes)
	{
		TArray<uint8> Utf8;
		if (Archive.IsSaving())
		{
			const FTCHARToUTF8 Converted(*Text);
			Utf8.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
		}
		int32 Count = Utf8.Num();
		if (not SerializeCount(Archive, Count, MaxBytes))
		{
			return;
		}
		Utf8.SetNumUninitialized(Count);
		const bool bIsComplete = SerializeBytes(Archive, Utf8.GetData(), Count);
		if (Archive.IsLoading() && bIsComplete)
		{
			Text = WorldBuilderTextCut::MakeFromFile(Utf8);
		}
	}

	/** Names are never made from a file: the engine keeps every name forever. Unknown ones load as none. */
	void SerializeName(FArchive& Archive, FName& Name)
	{
		FString Text = Archive.IsSaving() ? Name.ToString() : FString();
		SerializeText(Archive, Text, NAME_SIZE - 1);
		if (Archive.IsLoading())
		{
			Name = Archive.IsError() ? FName() : FName(*Text, FNAME_Find);
		}
	}

	/** Damaged files can hold infinities; one of those in a transform breaks the whole level. */
	float ToSafeFloat(const float Value, const float Min, const float Max)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : FMath::Clamp(0.f, Min, Max);
	}

	/** For enums that end with Count; an unknown value fails the archive. */
	template <typename EnumType>
	void SerializeEnum(FArchive& Archive, EnumType& Value)
	{
		uint8 Raw = static_cast<uint8>(Value);
		Archive << Raw;
		if (Raw >= static_cast<uint8>(EnumType::Count))
		{
			Archive.SetError();
			return;
		}
		Value = static_cast<EnumType>(Raw);
	}

	void SerializeKey(FArchive& Archive, int32& Key)
	{
		Archive << Key;
		if (Key <= 0 || Key > MaxKey)
		{
			Archive.SetError();
		}
	}

	void SerializePosition(FArchive& Archive, FVector2D& Position)
	{
		float X = static_cast<float>(Position.X);
		float Y = static_cast<float>(Position.Y);
		Archive << X << Y;
		constexpr float Max = MaxCoordinateCm;
		Position = FVector2D(ToSafeFloat(X, -Max, Max), ToSafeFloat(Y, -Max, Max));
	}

	void SerializeStart(FArchive& Archive, FWorldBuilderStart& Start)
	{
		SerializePosition(Archive, Start.Position);
		Archive << Start.Yaw;
		Start.Yaw = ToSafeFloat(Start.Yaw, -360.f, 360.f);
	}

	void SerializeHeader(FArchive& Archive, FWorldBuilderMapHeader& Header)
	{
		Archive << Header.Id;
		SerializeText(Archive, Header.Name, MaxNameBytes);
		SerializeText(Archive, Header.Description, MaxNameBytes * 2);
		SerializeName(Archive, Header.LandscapeId);
		Archive << Header.ComponentsPerSide;
		int64 SavedTicks = Header.SavedAt.GetTicks();
		Archive << SavedTicks;

		int32 StartCount = Header.Starts.Num();
		SerializeCount(Archive, StartCount, WorldBuilderLimits::MaxStartPositions);
		Header.Starts.SetNum(StartCount);
		for (FWorldBuilderStart& Start : Header.Starts)
		{
			SerializeStart(Archive, Start);
		}
		int32 PreviewCount = Header.PreviewPng.Num();
		SerializeCount(Archive, PreviewCount, MaxPreviewBytes);
		Header.PreviewPng.SetNumUninitialized(PreviewCount);
		SerializeBytes(Archive, Header.PreviewPng.GetData(), PreviewCount);
		Archive << Header.bIsPlayable << Header.bIsFitForLan;
		SerializeEnum(Archive, Header.Type);
		if (not Archive.IsLoading())
		{
			return;
		}
		Header.SavedAt = FDateTime(FMath::Clamp(SavedTicks, FDateTime::MinValue().GetTicks(), FDateTime::MaxValue().GetTicks()));
		WorldBuilderTextCut::Shorten(Header.Name, WorldBuilderLimits::MaxNameLength);
		WorldBuilderTextCut::Shorten(Header.Description, WorldBuilderLimits::MaxDescriptionLength);
		const bool bIsKnownSize = Header.ComponentsPerSide == WorldBuilderLimits::SmallMapComponents
			|| Header.ComponentsPerSide == WorldBuilderLimits::MediumMapComponents
			|| Header.ComponentsPerSide == WorldBuilderLimits::LargeMapComponents;
		if (not bIsKnownSize || not Header.Id.IsValid())
		{
			Archive.SetError();
		}
	}

	bool SerializeMagicAndVersion(FArchive& Archive, int32& Version)
	{
		uint32 Magic = FileMagic;
		Archive << Magic << Version;
		return Magic == FileMagic && not Archive.IsError();
	}

	void SerializeHeights(FArchive& Archive, FWorldBuilderTerrainData& Terrain)
	{
		TArray<float>& Heights = Terrain.GetMutableHeights();
		TArray<uint16> Steps;
		Steps.SetNumUninitialized(Heights.Num());
		if (Archive.IsSaving())
		{
			for (int32 Index = 0; Index < Heights.Num(); ++Index)
			{
				Steps[Index] = static_cast<uint16>(FMath::RoundToInt32((Heights[Index] - FWorldBuilderTerrainData::MinHeightCm) / HeightStepCm));
			}
		}
		const bool bIsComplete = SerializeBytes(Archive, Steps.GetData(), Steps.Num() * sizeof(uint16));
		if (not Archive.IsLoading() || not bIsComplete)
		{
			return;
		}
		for (int32 Index = 0; Index < Heights.Num(); ++Index)
		{
			Heights[Index] = FMath::Min(FWorldBuilderTerrainData::MinHeightCm + Steps[Index] * HeightStepCm,
			                            FWorldBuilderTerrainData::MaxHeightCm);
		}
	}

	void SerializeTerrain(FArchive& Archive, const FWorldBuilderMapHeader& Header, FWorldBuilderTerrainData& Terrain)
	{
		TArray<FName> LayerNames = Terrain.GetLayerNames();
		int32 LayerCount = LayerNames.Num();
		if (not SerializeCount(Archive, LayerCount, MaxLayers))
		{
			return;
		}
		LayerNames.SetNum(LayerCount);
		for (FName& LayerName : LayerNames)
		{
			SerializeName(Archive, LayerName);
		}
		if (LayerCount == 0 || Archive.IsError())
		{
			return;
		}
		if (Archive.IsLoading())
		{
			const int32 Quads = Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
			Terrain.Initialise(FIntPoint(Quads, Quads), LayerNames);
		}
		SerializeHeights(Archive, Terrain);
		for (int32 Layer = 0; Layer < LayerCount; ++Layer)
		{
			TArray<uint8>& Weights = Terrain.GetMutableWeights(Layer);
			SerializeBytes(Archive, Weights.GetData(), Weights.Num());
		}
	}

	void SerializeLighting(FArchive& Archive, FWorldBuilderLighting& Lighting)
	{
		Archive << Lighting.bIsCustom << Lighting.SunYaw << Lighting.SunHeight << Lighting.SunBrightness << Lighting.FogDensity;
		Lighting.SunYaw = ToSafeFloat(Lighting.SunYaw, -360.f, 360.f);
		Lighting.SunHeight = ToSafeFloat(Lighting.SunHeight, 5.f, 90.f);
		Lighting.SunBrightness = ToSafeFloat(Lighting.SunBrightness, 0.f, 4.f);
		Lighting.FogDensity = ToSafeFloat(Lighting.FogDensity, 0.f, 10.f);
	}

	void SerializeObject(FArchive& Archive, FWorldBuilderObject& Object)
	{
		SerializeKey(Archive, Object.Key);
		SerializeName(Archive, Object.CatalogId);
		SerializePosition(Archive, Object.Position);
		Archive << Object.LiftCm << Object.Yaw << Object.Scale;
		Object.LiftCm = ToSafeFloat(Object.LiftCm, -WorldBuilderLimits::MaxObjectLiftCm, WorldBuilderLimits::MaxObjectLiftCm);
		Object.Yaw = ToSafeFloat(Object.Yaw, -360.f, 360.f);
		Object.Scale = ToSafeFloat(Object.Scale, WorldBuilderLimits::MinObjectScale, WorldBuilderLimits::MaxObjectScale);
	}

	void SerializeUnits(FArchive& Archive, TArray<FWorldBuilderUnits>& Units)
	{
		int32 Count = Units.Num();
		SerializeCount(Archive, Count, WorldBuilderMissionLimits::MaxUnitKinds);
		Units.SetNum(Count);
		int32 Total = 0;
		for (FWorldBuilderUnits& Kind : Units)
		{
			SerializeName(Archive, Kind.UnitId);
			Archive << Kind.Count;
			Kind.Count = FMath::Clamp(Kind.Count, 1, WorldBuilderMissionLimits::MaxUnitsPerGroup);
			Total += Kind.Count;
		}
		if (Total > WorldBuilderMissionLimits::MaxUnitsPerGroup)
		{
			Archive.SetError();
		}
	}

	void SerializeGroup(FArchive& Archive, FWorldBuilderGroup& Group)
	{
		using namespace WorldBuilderMissionLimits;
		SerializeKey(Archive, Group.Key);
		SerializeEnum(Archive, Group.Type);
		SerializePosition(Archive, Group.Position);
		Archive << Group.Yaw << Group.FirstMinutes << Group.Repeats << Group.IntervalMinutes;
		Archive << Group.bGoToPlayerBase << Group.bParachute;
		Group.Yaw = ToSafeFloat(Group.Yaw, -360.f, 360.f);
		Group.FirstMinutes = ToSafeFloat(Group.FirstMinutes, 0.f, MaxMinutes);
		Group.Repeats = FMath::Clamp(Group.Repeats, 0, MaxRepeats);
		Group.IntervalMinutes = ToSafeFloat(Group.IntervalMinutes, MinIntervalMinutes, MaxMinutes);
		int32 StopCount = Group.Route.Num();
		SerializeCount(Archive, StopCount, MaxRoutePoints);
		Group.Route.SetNum(StopCount);
		for (FWorldBuilderStop& Stop : Group.Route)
		{
			SerializePosition(Archive, Stop.Position);
		}
		SerializeUnits(Archive, Group.Units);
	}

	void SerializeObjective(FArchive& Archive, FWorldBuilderObjective& Objective)
	{
		using namespace WorldBuilderMissionLimits;
		SerializeText(Archive, Objective.Title, MaxNameBytes);
		WorldBuilderTextCut::Shorten(Objective.Title, MaxTitleLength);
		int32 TargetCount = Objective.Targets.Num();
		SerializeCount(Archive, TargetCount, MaxTargets);
		Objective.Targets.SetNumZeroed(TargetCount);
		for (int32& Target : Objective.Targets)
		{
			SerializeKey(Archive, Target);
		}
	}

	void SerializeMission(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		int32 GroupCount = Mission.Groups.Num();
		SerializeCount(Archive, GroupCount, WorldBuilderMissionLimits::MaxGroups);
		Mission.Groups.SetNum(GroupCount);
		for (FWorldBuilderGroup& Group : Mission.Groups)
		{
			SerializeGroup(Archive, Group);
		}
		int32 ObjectiveCount = Mission.Objectives.Num();
		SerializeCount(Archive, ObjectiveCount, WorldBuilderMissionLimits::MaxObjectives);
		Mission.Objectives.SetNum(ObjectiveCount);
		for (FWorldBuilderObjective& Objective : Mission.Objectives)
		{
			SerializeObjective(Archive, Objective);
		}
	}

	void SerializeEnemyAI(FArchive& Archive, FWorldBuilderEnemyAI& Enemy)
	{
		using namespace WorldBuilderMissionLimits;
		uint8 Personality = static_cast<uint8>(Enemy.Personality);
		uint8 BuildFocus = static_cast<uint8>(Enemy.BuildFocus);
		Archive << Enemy.bHasBase << Personality << BuildFocus << Enemy.bIsForge;
		Archive << Enemy.QuietMinutes << Enemy.EconomySpeed << Enemy.ArmyLimit;
		// The game owns these lists; what a later version added plays as the normal kind here.
		const bool bIsKnownPersonality = StaticEnum<ESkirmishPersonality>()->IsValidEnumValue(Personality);
		const bool bIsKnownFocus = StaticEnum<ESkirmishBuildFocus>()->IsValidEnumValue(BuildFocus);
		Enemy.Personality = bIsKnownPersonality ? static_cast<ESkirmishPersonality>(Personality) : ESkirmishPersonality::Balanced;
		Enemy.BuildFocus = bIsKnownFocus ? static_cast<ESkirmishBuildFocus>(BuildFocus) : ESkirmishBuildFocus::Normal;
		Enemy.QuietMinutes = ToSafeFloat(Enemy.QuietMinutes, 0.f, MaxQuietMinutes);
		Enemy.EconomySpeed = ToSafeFloat(Enemy.EconomySpeed, MinEconomySpeed, MaxEconomySpeed);
		Enemy.ArmyLimit = FMath::Clamp(Enemy.ArmyLimit, 0, MaxArmyLimit);
	}

	void SerializeEnemyFaction(FArchive& Archive, FWorldBuilderEnemyAI& Enemy)
	{
		uint8 Faction = static_cast<uint8>(Enemy.Faction);
		Archive << Faction;
		Enemy.Faction = WorldBuilderEnemyFactions::FromFile(Faction);
	}

	/** The points, and then for every place of every group which point it is tied to. Comes after the groups. */
	void SerializePoints(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		int32 PointCount = Mission.Points.Num();
		SerializeCount(Archive, PointCount, WorldBuilderMissionLimits::MaxPoints);
		Mission.Points.SetNum(PointCount);
		for (FWorldBuilderPoint& Point : Mission.Points)
		{
			SerializeKey(Archive, Point.Key);
			SerializeText(Archive, Point.Name, MaxNameBytes);
			WorldBuilderTextCut::Shorten(Point.Name, WorldBuilderMissionLimits::MaxPointNameLength);
			SerializePosition(Archive, Point.Position);
		}
		for (FWorldBuilderGroup& Group : Mission.Groups)
		{
			Group.ForEachPlace([&Archive](FVector2D&, int32& PointKey) { Archive << PointKey; });
		}
		// A place that names a point which is not in the file keeps its own position.
		Mission.FollowPoints();
	}

	/** The shape of every point; comes after the points. */
	void SerializeRegions(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		using namespace WorldBuilderMissionLimits;
		for (FWorldBuilderPoint& Point : Mission.Points)
		{
			SerializeEnum(Archive, Point.Shape);
			SerializePosition(Archive, Point.HalfSize);
			const auto Limit = [](const double Side) { return FMath::Clamp(Side, MinRegionCm, MaxRegionCm); };
			const bool bIsCircle = Point.Shape == EWorldBuilderRegionShape::Circle;
			Point.HalfSize = Point.GetIsRegion()
				                 ? FVector2D(Limit(Point.HalfSize.X), Limit(bIsCircle ? Point.HalfSize.X : Point.HalfSize.Y))
				                 : FVector2D::ZeroVector;
		}
	}

	/** What each objective asks for; comes after the objectives and the regions. */
	void SerializeObjectiveKinds(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		using namespace WorldBuilderMissionLimits;
		for (FWorldBuilderObjective& Objective : Mission.Objectives)
		{
			SerializeEnum(Archive, Objective.Kind);
			Archive << Objective.PointKey << Objective.Minutes;
			// Only buildings to protect can go without a time.
			const bool bNeedsTime = Objective.GetHasTime() && Objective.Kind != EWorldBuilderObjectiveKind::Protect;
			Objective.Minutes = ToSafeFloat(Objective.Minutes, bNeedsTime ? MinObjectiveMinutes : 0.f, MaxMinutes);
		}
		Mission.FollowPoints();
	}

	void SerializeDifficulties(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		for (FWorldBuilderGroup& Group : Mission.Groups)
		{
			uint8 Difficulty = static_cast<uint8>(Group.MinDifficulty);
			Archive << Difficulty;
			// The game owns this list; a force of a level that is not known here always comes.
			const bool bIsKnown = StaticEnum<ERTSGameDifficulty>()->IsValidEnumValue(Difficulty)
				&& Difficulty <= static_cast<uint8>(ERTSGameDifficulty::Ironman);
			Group.MinDifficulty = bIsKnown ? static_cast<ERTSGameDifficulty>(Difficulty) : ERTSGameDifficulty::NewToRTS;
		}
	}

	/** Which player each force belongs to; the value of enemy forces means nothing. */
	void SerializeOwnForces(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		for (FWorldBuilderGroup& Group : Mission.Groups)
		{
			Archive << Group.bForSecondPlayer;
		}
	}

	void SerializePlayerRules(FArchive& Archive, FWorldBuilderPlayerRules& Rules)
	{
		using namespace WorldBuilderMissionLimits;
		Archive << Rules.bSetsResources << Rules.Radixite << Rules.Metal << Rules.VehicleParts << Rules.BlockedKinds;
		Rules.Radixite = FMath::Clamp(Rules.Radixite, MinStartRadixite, MaxStartResource);
		Rules.Metal = FMath::Clamp(Rules.Metal, 0, MaxStartResource);
		Rules.VehicleParts = FMath::Clamp(Rules.VehicleParts, 0, MaxStartResource);
	}

	void SerializeRoad(FArchive& Archive, FWorldBuilderRoad& Road)
	{
		using namespace WorldBuilderRoadLimits;
		SerializeKey(Archive, Road.Key);
		SerializeEnum(Archive, Road.Kind);
		Archive << Road.WidthCm;
		Road.WidthCm = ToSafeFloat(Road.WidthCm, MinWidthCm, MaxWidthCm);
		int32 PointCount = Road.Points.Num();
		SerializeCount(Archive, PointCount, MaxPoints);
		Road.Points.SetNumZeroed(PointCount);
		for (FVector2D& Point : Road.Points)
		{
			SerializePosition(Archive, Point);
		}
	}

	void SerializeRoads(FArchive& Archive, TArray<FWorldBuilderRoad>& Roads)
	{
		int32 Count = Roads.Num();
		SerializeCount(Archive, Count, WorldBuilderRoadLimits::MaxRoads);
		Roads.SetNum(Count);
		for (FWorldBuilderRoad& Road : Roads)
		{
			SerializeRoad(Archive, Road);
		}
		constexpr int32 LeastPoints = 2;
		if (Archive.IsLoading())
		{
			Roads.RemoveAll([](const FWorldBuilderRoad& Road) { return Road.Points.Num() < LeastPoints; });
		}
	}

	void SerializeView(FArchive& Archive, FWorldBuilderView& View)
	{
		using namespace WorldBuilderShotLimits;
		SerializePosition(Archive, View.Focus);
		Archive << View.Yaw << View.Pitch << View.DistanceCm;
		View.Yaw = ToSafeFloat(View.Yaw, -360.f, 360.f);
		View.Pitch = ToSafeFloat(View.Pitch, MinPitch, MaxPitch);
		View.DistanceCm = ToSafeFloat(View.DistanceCm, MinDistanceCm, MaxDistanceCm);
	}

	void SerializeShots(FArchive& Archive, TArray<FWorldBuilderShot>& Shots, const bool bHasTimeline)
	{
		using namespace WorldBuilderShotLimits;
		int32 Count = Shots.Num();
		SerializeCount(Archive, Count, bHasTimeline ? MaxShots : MostShotsBefore);
		Shots.SetNum(Count);
		for (FWorldBuilderShot& Shot : Shots)
		{
			SerializeView(Archive, Shot.From);
			SerializeView(Archive, Shot.To);
			Archive << Shot.Seconds;
			Shot.Seconds = bHasTimeline ? ToSafeFloat(Shot.Seconds, MinSeconds, MaxSeconds)
				: ToSafeFloat(Shot.Seconds, MinSecondsBefore, MaxSecondsBefore);
			SerializeText(Archive, Shot.Caption, MaxNameBytes);
			WorldBuilderTextCut::Shorten(Shot.Caption, MaxCaptionLength);
		}
	}

	/** The flight of each shot; as many as there are shots, or the file is damaged. */
	void SerializeShotFlights(FArchive& Archive, TArray<FWorldBuilderShot>& Shots)
	{
		int32 Count = Shots.Num();
		SerializeCount(Archive, Count, WorldBuilderShotLimits::MaxShots);
		if (Count != Shots.Num())
		{
			Archive.SetError();
			return;
		}
		for (FWorldBuilderShot& Shot : Shots)
		{
			Archive << Shot.Flight;
			Shot.Flight = FMath::Clamp(Shot.Flight, 0, WorldBuilderShotLimits::MaxFlight);
		}
	}

	void SerializeFog(FArchive& Archive, TArray<FWorldBuilderFog>& Squares)
	{
		int32 Count = Squares.Num();
		SerializeCount(Archive, Count, WorldBuilderFogLimits::MaxSquares);
		Squares.SetNum(Count);
		for (FWorldBuilderFog& Square : Squares)
		{
			FWorldBuilderFogLook& Look = Square.Look;
			SerializeKey(Archive, Square.Key);
			SerializePosition(Archive, Square.Position);
			SerializePosition(Archive, Square.SizeCm);
			Archive << Square.Yaw << Look.Color.R << Look.Color.G << Look.Color.B << Look.HeightCm << Look.Density
				<< Look.Brightness << Look.Glow << Look.Gaps << Look.CloudSizeCm << Look.DriftCm << Look.DriftYaw << Look.SoftEdge;
			WorldBuilderFogs::KeepInLimits(Square);
		}
	}

	void SerializeLamps(FArchive& Archive, TArray<FWorldBuilderLamp>& Lamps)
	{
		int32 Count = Lamps.Num();
		SerializeCount(Archive, Count, WorldBuilderLampLimits::MaxLamps);
		Lamps.SetNum(Count);
		for (FWorldBuilderLamp& Lamp : Lamps)
		{
			FWorldBuilderLampLook& Look = Lamp.Look;
			SerializeKey(Archive, Lamp.Key);
			SerializePosition(Archive, Lamp.Position);
			SerializeEnum(Archive, Look.Shape);
			SerializeEnum(Archive, Look.Rhythm);
			Archive << Lamp.Yaw << Look.Color.R << Look.Color.G << Look.Color.B << Look.Brightness << Look.RadiusCm
				<< Look.HeightCm << Look.Tilt << Look.Cone;
			WorldBuilderLamps::KeepInLimits(Lamp);
		}
	}

	void SerializeLightFunction(FArchive& Archive, FWorldBuilderLightFunction& Function)
	{
		// Room for the settings of later versions of the game; this one skips those that it does not know.
		constexpr int32 MaxSettings = 32;
		SerializeEnum(Archive, Function.Kind);
		int32 SettingCount = Function.Settings.Num();
		SerializeCount(Archive, SettingCount, MaxSettings);
		for (int32 Index = 0; Index < SettingCount; ++Index)
		{
			float Value = Index < Function.Settings.Num() ? Function.Settings[Index] : 0.f;
			Archive << Value;
			if (Index < Function.Settings.Num())
			{
				Function.Settings[Index] = Value;
			}
		}
		int32 LayerCount = Function.Layers.Num();
		SerializeCount(Archive, LayerCount, WorldBuilderCloudLimits::MaxMasks);
		Function.Layers.SetNum(LayerCount);
		for (FWorldBuilderCloudLayer& Layer : Function.Layers)
		{
			SerializeEnum(Archive, Layer.Mask);
			Archive << Layer.SizeCm << Layer.DriftCm << Layer.DriftYaw;
		}
		WorldBuilderLightFunctions::KeepInLimits(Function);
	}

	/** One yes or no for each thing of a list that was read before; as many as the list has, or the file is damaged. */
	template <typename ItemType>
	void SerializeFlags(FArchive& Archive, TArray<ItemType>& Items, bool ItemType::* Flag, const int32 MaxCount)
	{
		int32 Count = Items.Num();
		SerializeCount(Archive, Count, MaxCount);
		if (Count != Items.Num())
		{
			Archive.SetError();
			return;
		}
		for (ItemType& Item : Items)
		{
			Archive << Item.*Flag;
		}
	}

	void SerializeAtmosphere(FArchive& Archive, FWorldBuilderDocument& Document)
	{
		SerializeEnum(Archive, Document.Ambience);
		SerializeFlags(Archive, Document.Lamps, &FWorldBuilderLamp::bIsOffAtStart, WorldBuilderLampLimits::MaxLamps);
		SerializeFlags(Archive, Document.Fog, &FWorldBuilderFog::bIsHiddenAtStart, WorldBuilderFogLimits::MaxSquares);
	}

	/** The owners in the order of the objects, which stand before the sections in the file. */
	void SerializeObjectOwners(FArchive& Archive, TArray<FWorldBuilderObject>& Objects)
	{
		int32 Count = Objects.Num();
		SerializeCount(Archive, Count, WorldBuilderLimits::MaxPlaced);
		if (Count != Objects.Num())
		{
			Archive.SetError();
			return;
		}
		for (FWorldBuilderObject& Object : Objects)
		{
			SerializeEnum(Archive, Object.Owner);
			Archive << Object.bIsAirborne;
		}
	}

	/** Tilt and stretch; most objects have neither. */
	void SerializeObjectShapes(FArchive& Archive, TArray<FWorldBuilderObject>& Objects)
	{
		constexpr float HalfCircle = 180.f;
		int32 Count = Objects.Num();
		SerializeCount(Archive, Count, WorldBuilderLimits::MaxPlaced);
		if (Count != Objects.Num())
		{
			Archive.SetError();
			return;
		}
		for (FWorldBuilderObject& Object : Objects)
		{
			bool bHasShape = Object.Pitch != 0.f || Object.Roll != 0.f || Object.Stretch != FVector::OneVector;
			Archive << bHasShape;
			if (not bHasShape)
			{
				continue;
			}
			FVector3f Stretch(Object.Stretch);
			Archive << Object.Pitch << Object.Roll << Stretch.X << Stretch.Y << Stretch.Z;
			Object.Pitch = ToSafeFloat(Object.Pitch, -HalfCircle, HalfCircle);
			Object.Roll = ToSafeFloat(Object.Roll, -HalfCircle, HalfCircle);
			for (int32 Side = 0; Side < 3; ++Side)
			{
				Object.Stretch[Side] = ToSafeFloat(Stretch[Side], UE_KINDA_SMALL_NUMBER, UE_BIG_NUMBER);
			}
			Object.LimitSize();
		}
	}

	/** Writes one section and counts it. */
	void WriteSection(FArchive& Archive, int32& Count, const ESection Id, const TFunctionRef<void(FArchive&)> Write)
	{
		++Count;
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		Write(Writer);
		uint8 RawId = static_cast<uint8>(Id);
		int32 Size = Bytes.Num();
		if (Size > MaxSectionBytes)
		{
			// Reading would refuse it. ToBytes then gives no file at all.
			Archive.SetError();
		}
		Archive << RawId << Size;
		Archive.Serialize(Bytes.GetData(), Size);
	}

	void WriteFilmSections(FArchive& Archive, int32& Count, FWorldBuilderMission& Mission, const bool bHasTimeline)
	{
		WriteSection(Archive, Count, ESection::Shots, [&](FArchive& Section)
		{
			SerializeShots(Section, Mission.Shots, bHasTimeline);
		});
		const bool bHasFlights = Algo::AnyOf(Mission.Shots, [](const FWorldBuilderShot& Shot)
		{
			return Shot.Flight != 0;
		});
		if (bHasFlights)
		{
			WriteSection(Archive, Count, ESection::ShotFlights, [&](FArchive& Section) { SerializeShotFlights(Section, Mission.Shots); });
		}
		if (not bHasTimeline)
		{
			return;
		}
		WriteSection(Archive, Count, ESection::Films, [&](FArchive& Section)
		{
			WorldBuilderFilmFile::Serialize(Section, Mission);
			if (Section.IsError())
			{
				Archive.SetError();
			}
		});
	}

	void WriteOwnSounds(FArchive& Archive, int32& Count, FWorldBuilderMission& Mission)
	{
		if (Mission.OwnSounds.IsEmpty())
		{
			return;
		}
		WriteSection(Archive, Count, ESection::OwnSounds, [&](FArchive& Section)
		{
			WorldBuilderOwnSoundFile::Serialize(Section, Mission);
			if (Section.IsError())
			{
				Archive.SetError();
			}
		});
	}

	void WriteSections(FArchive& File, FWorldBuilderDocument& Document, const bool bHasTimeline)
	{
		TArray<uint8> Sections;
		FMemoryWriter Archive(Sections);
		int32 Count = 0;
		WriteSection(Archive, Count, ESection::Mission, [&](FArchive& Section) { SerializeMission(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::EnemyAI, [&](FArchive& Section) { SerializeEnemyAI(Section, Document.Mission.EnemyAI); });
		if (Document.Mission.EnemyAI.Faction != EWorldBuilderEnemyFaction::Soviet)
		{
			WriteSection(Archive, Count, ESection::EnemyFaction, [&](FArchive& Section)
			{
				SerializeEnemyFaction(Section, Document.Mission.EnemyAI);
			});
		}
		WriteSection(Archive, Count, ESection::Points, [&](FArchive& Section) { SerializePoints(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::Regions, [&](FArchive& Section) { SerializeRegions(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::ObjectiveKinds, [&](FArchive& Section) { SerializeObjectiveKinds(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::Difficulties, [&](FArchive& Section) { SerializeDifficulties(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::PlayerRules, [&](FArchive& Section) { SerializePlayerRules(Section, Document.Mission.PlayerRules); });
		if (not Document.Mission.Variables.IsEmpty())
		{
			// Before the triggers, which forget every variable that is not there.
			WriteSection(Archive, Count, ESection::TriggerVariables, [&](FArchive& Section)
			{
				WorldBuilderVariables::Serialize(Section, Document.Mission.Variables);
			});
		}
		WriteSection(Archive, Count, ESection::Triggers, [&](FArchive& Section) { WorldBuilderTriggerFile::Serialize(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::ObjectiveDetails, [&](FArchive& Section)
		{
			WorldBuilderObjectiveFile::SerializeDetails(Section, Document.Mission);
		});
		WriteSection(Archive, Count, ESection::MatchRules, [&](FArchive& Section)
		{
			WorldBuilderObjectiveFile::SerializeRules(Section, Document.Mission.MatchRules);
		});
		WriteSection(Archive, Count, ESection::Roads, [&](FArchive& Section) { SerializeRoads(Section, Document.Roads); });
		WriteFilmSections(Archive, Count, Document.Mission, bHasTimeline);
		WriteSection(Archive, Count, ESection::OwnForces, [&](FArchive& Section) { SerializeOwnForces(Section, Document.Mission); });
		WriteSection(Archive, Count, ESection::ObjectOwners, [&](FArchive& Section) { SerializeObjectOwners(Section, Document.Objects); });
		WriteSection(Archive, Count, ESection::ObjectShapes, [&](FArchive& Section) { SerializeObjectShapes(Section, Document.Objects); });
		WriteSection(Archive, Count, ESection::LocalFog, [&](FArchive& Section) { SerializeFog(Section, Document.Fog); });
		WriteSection(Archive, Count, ESection::Lamps, [&](FArchive& Section) { SerializeLamps(Section, Document.Lamps); });
		WriteSection(Archive, Count, ESection::LightFunction, [&](FArchive& Section) { SerializeLightFunction(Section, Document.LightFunction); });
		if (Document.GetHasAtmosphere())
		{
			WriteSection(Archive, Count, ESection::Atmosphere, [&](FArchive& Section) { SerializeAtmosphere(Section, Document); });
		}
		WriteOwnSounds(Archive, Count, Document.Mission);
		File << Count;
		File.Serialize(Sections.GetData(), Sections.Num());
		if (Archive.IsError())
		{
			File.SetError();
		}
	}

	void ReadPresentationSection(const ESection Id, FArchive& Section, FWorldBuilderDocument& Document, const bool bHasTimeline)
	{
		switch (Id)
		{
		case ESection::Roads:
			SerializeRoads(Section, Document.Roads);
			break;
		case ESection::Shots:
			SerializeShots(Section, Document.Mission.Shots, bHasTimeline);
			break;
		case ESection::ShotFlights:
			SerializeShotFlights(Section, Document.Mission.Shots);
			break;
		case ESection::Films:
			WorldBuilderFilmFile::Serialize(Section, Document.Mission);
			break;
		case ESection::OwnSounds:
			WorldBuilderOwnSoundFile::Serialize(Section, Document.Mission);
			break;
		case ESection::LocalFog:
			SerializeFog(Section, Document.Fog);
			break;
		case ESection::Lamps:
			SerializeLamps(Section, Document.Lamps);
			break;
		case ESection::LightFunction:
			SerializeLightFunction(Section, Document.LightFunction);
			break;
		case ESection::Atmosphere:
			SerializeAtmosphere(Section, Document);
			break;
		default:
			break;
		}
	}

	/** @return False when the section is damaged; one of a later version is no error. */
	bool ReadSection(const ESection Id, FArchive& Section, FWorldBuilderDocument& Document, const bool bHasTimeline)
	{
		switch (Id)
		{
		case ESection::Mission:
			SerializeMission(Section, Document.Mission);
			break;
		case ESection::EnemyAI:
			SerializeEnemyAI(Section, Document.Mission.EnemyAI);
			break;
		case ESection::EnemyFaction:
			SerializeEnemyFaction(Section, Document.Mission.EnemyAI);
			break;
		case ESection::Points:
			SerializePoints(Section, Document.Mission);
			break;
		case ESection::Regions:
			SerializeRegions(Section, Document.Mission);
			break;
		case ESection::ObjectiveKinds:
			SerializeObjectiveKinds(Section, Document.Mission);
			break;
		case ESection::Difficulties:
			SerializeDifficulties(Section, Document.Mission);
			break;
		case ESection::PlayerRules:
			SerializePlayerRules(Section, Document.Mission.PlayerRules);
			break;
		case ESection::ObjectiveDetails:
			WorldBuilderObjectiveFile::SerializeDetails(Section, Document.Mission);
			break;
		case ESection::MatchRules:
			WorldBuilderObjectiveFile::SerializeRules(Section, Document.Mission.MatchRules);
			break;
		case ESection::TriggerVariables:
			WorldBuilderVariables::Serialize(Section, Document.Mission.Variables);
			break;
		case ESection::OldTriggers:
			WorldBuilderTriggerFile::ReadOld(Section, Document.Mission);
			break;
		case ESection::Triggers:
			WorldBuilderTriggerFile::Serialize(Section, Document.Mission);
			break;
		case ESection::OwnForces:
			SerializeOwnForces(Section, Document.Mission);
			break;
		case ESection::ObjectOwners:
			SerializeObjectOwners(Section, Document.Objects);
			break;
		case ESection::ObjectShapes:
			SerializeObjectShapes(Section, Document.Objects);
			break;
		default:
			ReadPresentationSection(Id, Section, Document, bHasTimeline);
			break;
		}
		return not Section.IsError();
	}

	void FinishReadingSections(FArchive& Archive, const FWorldBuilderMission& Mission, const TSet<uint8>& Read, const int32 Version)
	{
		const bool bHasFilms = Read.Contains(static_cast<uint8>(ESection::Films));
		const bool bHasOwnSounds = Read.Contains(static_cast<uint8>(ESection::OwnSounds));
		const bool bNeedsOwnSounds = Version >= OwnSoundVersion;
		if (bHasOwnSounds != bNeedsOwnSounds || (not bNeedsOwnSounds && bHasFilms != (Version >= TimelineVersion)))
		{
			Archive.SetError();
			return;
		}
		// In version 13 the shot limits depend on Films, which follows Shots.
		if (bNeedsOwnSounds && not bHasFilms && not Archive.IsError()
			&& WorldBuilderFilmClips::GetNeedsTimelineGame(Mission.Shots, Mission.FilmClips, Mission.FilmMarkers))
		{
			Archive.SetError();
		}
	}

	void ReadSections(FArchive& Archive, FWorldBuilderDocument& Document, const int32 Version)
	{
		int32 SectionCount = 0;
		SerializeCount(Archive, SectionCount, MaxSections);
		TSet<uint8> Read;
		for (int32 Index = 0; Index < SectionCount && not Archive.IsError(); ++Index)
		{
			uint8 Id = 0;
			int32 Size = 0;
			Archive << Id;
			if (not SerializeCount(Archive, Size, MaxSectionBytes) || Size > Archive.TotalSize() - Archive.Tell()
				|| (Id == static_cast<uint8>(ESection::OwnSounds) && Version < OwnSoundVersion))
			{
				Archive.SetError();
				return;
			}
			const uint8 Before = static_cast<uint8>(GetSectionBefore(static_cast<ESection>(Id)));
			const bool bIsTooEarly = Before != Id && not Read.Contains(Before);
			// Most maps have no variables, so the triggers cannot ask for them; but they have already forgotten late ones.
			const bool bIsTooLate = Id == static_cast<uint8>(ESection::TriggerVariables)
				&& (Read.Contains(static_cast<uint8>(ESection::Triggers)) || Read.Contains(static_cast<uint8>(ESection::OldTriggers)));
			if (Read.Contains(Id) || bIsTooEarly || bIsTooLate)
			{
				Archive.SetError();
				return;
			}
			Read.Add(Id);
			TArray<uint8> Bytes;
			Bytes.SetNumUninitialized(Size);
			SerializeBytes(Archive, Bytes.GetData(), Size);
			FMemoryReader Section(Bytes);
			if (Archive.IsError() || not ReadSection(static_cast<ESection>(Id), Section, Document, Version >= TimelineVersion))
			{
				Archive.SetError();
			}
		}
		FinishReadingSections(Archive, Document.Mission, Read, Version);
	}

	/** Objects, groups and points share one row of keys; a file where two have the same one is damaged. */
	bool GetHasUniqueKeys(const TArray<FWorldBuilderObject>& Objects, const FWorldBuilderMission& Mission)
	{
		TSet<int32> Keys;
		for (const FWorldBuilderObject& Object : Objects)
		{
			Keys.Add(Object.Key);
		}
		for (const FWorldBuilderGroup& Group : Mission.Groups)
		{
			Keys.Add(Group.Key);
		}
		for (const FWorldBuilderPoint& Point : Mission.Points)
		{
			Keys.Add(Point.Key);
		}
		return Keys.Num() == Objects.Num() + Mission.Groups.Num() + Mission.Points.Num();
	}

	void SerializeBody(FArchive& Archive, FWorldBuilderDocument& Document, const bool bHasTimeline, const int32 Version = FirstVersion)
	{
		SerializeTerrain(Archive, Document.Header, Document.Terrain);
		SerializeLighting(Archive, Document.Lighting);
		int32 ObjectCount = Document.Objects.Num();
		SerializeCount(Archive, ObjectCount, WorldBuilderLimits::MaxPlaced);
		TArray<FWorldBuilderObject> Objects = MoveTemp(Document.Objects);
		Objects.SetNum(ObjectCount);
		for (FWorldBuilderObject& Object : Objects)
		{
			SerializeObject(Archive, Object);
			if (Archive.IsError())
			{
				return;
			}
		}
		// Some sections add to the objects.
		Document.Objects = MoveTemp(Objects);
		if (Archive.IsSaving())
		{
			WriteSections(Archive, Document, bHasTimeline);
			return;
		}
		ReadSections(Archive, Document, Version);
		WorldBuilderObjectiveTriggers::KeepRight(Document.Mission);
		Objects = MoveTemp(Document.Objects);
		if (Archive.IsError() || not GetHasUniqueKeys(Objects, Document.Mission))
		{
			Archive.SetError();
			return;
		}
		Document.Objects.Reset();
		// In their order each goes to the end of the list; a made-up file could otherwise take very long.
		Objects.StableSort([](const FWorldBuilderObject& A, const FWorldBuilderObject& B) { return A.Key < B.Key; });
		for (const FWorldBuilderObject& Object : Objects)
		{
			Document.AddObject(Object);
		}
	}

	/** The checksum also covers what the header says about the rules of the match. */
	uint32 GetChecksum(const TArray<uint8>& Body, const FWorldBuilderMapHeader& Header)
	{
		const uint8 Rules[] = {static_cast<uint8>(Header.Type), static_cast<uint8>(Header.bIsPlayable ? 1 : 0),
			static_cast<uint8>(Header.bIsFitForLan ? 1 : 0)};
		return FCrc::MemCrc32(Body.GetData(), Body.Num(), FCrc::MemCrc32(Rules, sizeof(Rules)));
	}

	/**
	 * The checksum of the body says nothing about the start positions, the name and the landscape. This one stands behind the packed
	 * body and counts as a part of it: unpacking stops before it, so games from before it open the file as well.
	 */
	struct FHeadSeal
	{
		static constexpr uint32 Mark = 0x4C534257;
		static constexpr int32 Size = 2 * sizeof(uint32);

		static uint32 GetChecksum(const TArray<uint8>& File, const int64 HeadSize)
		{
			return FCrc::MemCrc32(File.GetData(), static_cast<int32>(HeadSize));
		}

		/** @param End Where the packed body ends, with the seal. @return Whether the head is as it was saved, or has no seal. */
		static bool GetIsRight(const TArray<uint8>& File, const int64 HeadSize, const int64 End)
		{
			uint32 Seal[2] = {};
			if (End - HeadSize < Size)
			{
				return true;
			}
			FMemory::Memcpy(Seal, File.GetData() + End - Size, Size);
			return Seal[0] != Mark || Seal[1] == GetChecksum(File, HeadSize);
		}
	};

	/** The lists, the lobby and the match all read the head of a file, so all of them get it like this. */
	void TidyHeader(FWorldBuilderMapHeader& Header)
	{
		WorldBuilderTextCut::MakeOneLine(Header.Name);
		if (Header.Name.IsEmpty())
		{
			Header.Name = LOCTEXT("NoName", "Unnamed map").ToString();
		}
		Header.Description.GetCharArray().RemoveAll(&WorldBuilderTextCut::GetTurnsText);
		Algo::ForEach(Header.Starts, [&Header](FWorldBuilderStart& Start) { Start.Position = Header.ClampStart(Start.Position); });
	}

	/** Unpacks into memory of a checked size and compares the checksum, so what comes out is what was saved. */
	bool ReadBody(FArchive& Reader, const TArray<uint8>& File, const FWorldBuilderMapHeader& Header, TArray<uint8>& OutBody)
	{
		int32 BodySize = 0;
		uint32 BodyCrc = 0;
		int32 PackedSize = 0;
		const int64 HeadSize = Reader.Tell();
		Reader << BodySize << BodyCrc << PackedSize;
		const bool bHasValidSizes = not Reader.IsError() && BodySize > 0 && BodySize <= MaxBodyBytes && PackedSize > 0
			&& PackedSize <= Reader.TotalSize() - Reader.Tell();
		if (not bHasValidSizes)
		{
			return false;
		}
		OutBody.SetNumUninitialized(BodySize);
		return FCompression::UncompressMemory(BodyCompression, OutBody.GetData(), BodySize, File.GetData() + Reader.Tell(), PackedSize)
			&& GetChecksum(OutBody, Header) == BodyCrc && FHeadSeal::GetIsRight(File, HeadSize, Reader.Tell() + PackedSize);
	}

	int32 GetFileVersion(const FWorldBuilderDocument& Document, const bool bHasTimeline)
	{
		const FWorldBuilderMission& Mission = Document.Mission;
		if (not Mission.OwnSounds.IsEmpty())
		{
			return OwnSoundVersion;
		}
		if (bHasTimeline)
		{
			return TimelineVersion;
		}
		int32 Version = WorldBuilderTriggers::GetNeedsNewGame(Mission) ? NewTriggersVersion : FewRulesVersion;
		Version = Document.GetHasAtmosphere() || WorldBuilderTriggers::GetNeedsNewestGame(Mission) ? AtmosphereVersion : Version;
		Version = WorldBuilderTriggers::GetNeedsFilmGame(Mission) ? FilmVersion : Version;
		Version = WorldBuilderTriggers::GetNeedsLongListGame(Mission) ? LongListVersion : Version;
		Version = Mission.EnemyAI.Faction != EWorldBuilderEnemyFaction::Soviet ? EnemyFactionVersion : Version;
		Version = WorldBuilderTriggers::GetNeedsPlaceGame(Mission) ? PlaceVersion : Version;
		const bool bIsLarge = Document.Objects.Num() > MostObjectsBefore;
		return bIsLarge || WorldBuilderTriggers::GetNeedsValueGame(Mission) ? ValueVersion : Version;
	}
}

float FWorldBuilderMapHeader::GetHalfExtentCm() const
{
	constexpr float QuadCm = 100.f;
	return ComponentsPerSide * WorldBuilderLimits::ComponentQuads * QuadCm * 0.5f;
}

int32 FWorldBuilderMapHeader::GetMinStarts() const
{
	switch (Type)
	{
	case EWorldBuilderMapType::Mission: return WorldBuilderLimits::MinMissionStarts;
	case EWorldBuilderMapType::Coop: return WorldBuilderLimits::MinCoopStarts;
	default: return WorldBuilderLimits::MinStartPositions;
	}
}

void FWorldBuilderObject::LimitSize()
{
	using namespace WorldBuilderLimits;
	Scale = FMath::Clamp(Scale, MinObjectScale, MaxObjectScale);
	for (int32 Side = 0; Side < 3; ++Side)
	{
		Stretch[Side] = FMath::Clamp(Stretch[Side], MinObjectSideScale / Scale, MaxObjectSideScale / Scale);
	}
}

bool FWorldBuilderMapHeader::GetHasEnoughStarts() const
{
	return Starts.Num() >= GetMinStarts();
}

FVector2D FWorldBuilderMapHeader::ClampStart(const FVector2D& Position) const
{
	const double Limit = GetHalfExtentCm() - WorldBuilderLimits::StartEdgeMarginCm;
	return FVector2D(FMath::Clamp(Position.X, -Limit, Limit), FMath::Clamp(Position.Y, -Limit, Limit));
}

TSharedRef<FWorldBuilderDocument> FWorldBuilderDocument::MakeNew(const FString& Name, const FName LandscapeId,
                                                                 const int32 ComponentsPerSide)
{
	TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
	Document->Header.Id = FGuid::NewGuid();
	Document->Header.Name = WorldBuilderTextCut::Left(Name, WorldBuilderLimits::MaxNameLength);
	Document->Header.LandscapeId = LandscapeId;
	Document->Header.ComponentsPerSide = ComponentsPerSide;
	return Document;
}

TArray<uint8> FWorldBuilderDocument::ToBytes() const
{
	using namespace WorldBuilderDocumentPrivate;
	// The archive functions both read and write; saving never changes the copy.
	FWorldBuilderDocument Copy = *this;
	Copy.DropMissingTargets();
	const bool bHasTimeline = WorldBuilderFilmClips::GetNeedsTimelineGame(Copy.Mission.Shots, Copy.Mission.FilmClips, Copy.Mission.FilmMarkers);
	// The list of maps only reads the header, which cannot tell whether a mission has an enemy base.
	Copy.Header.bIsPlayable &= Copy.Header.Starts.Num() >= Copy.GetNeededStarts();
	TArray<uint8> Body;
	FMemoryWriter BodyWriter(Body);
	SerializeBody(BodyWriter, Copy, bHasTimeline);
	if (BodyWriter.IsError() || Body.Num() > MaxBodyBytes)
	{
		// The game could never open it again.
		return {};
	}
	int32 PackedSize = FCompression::CompressMemoryBound(BodyCompression, Body.Num());
	TArray<uint8> Packed;
	Packed.SetNumUninitialized(PackedSize);
	if (not ensure(FCompression::CompressMemory(BodyCompression, Packed.GetData(), PackedSize, Body.GetData(), Body.Num())))
	{
		return {};
	}

	TArray<uint8> File;
	FMemoryWriter Writer(File);
	int32 Version = GetFileVersion(Copy, bHasTimeline);
	SerializeMagicAndVersion(Writer, Version);
	SerializeHeader(Writer, Copy.Header);
	int32 BodySize = Body.Num();
	uint32 BodyCrc = GetChecksum(Body, Copy.Header);
	uint32 SealMark = FHeadSeal::Mark;
	uint32 HeadCrc = FHeadSeal::GetChecksum(File, File.Num());
	int32 SealedSize = PackedSize + FHeadSeal::Size;
	Writer << BodySize << BodyCrc << SealedSize;
	Writer.Serialize(Packed.GetData(), PackedSize);
	Writer << SealMark << HeadCrc;
	return File;
}

bool FWorldBuilderDocument::GetHasAtmosphere() const
{
	return Ambience != EWorldBuilderAmbience::None || Algo::AnyOf(Lamps, &FWorldBuilderLamp::bIsOffAtStart)
		|| Algo::AnyOf(Fog, &FWorldBuilderFog::bIsHiddenAtStart);
}

TSharedPtr<FWorldBuilderDocument> FWorldBuilderDocument::FromBytes(const TArray<uint8>& Bytes, FText& OutError)
{
	using namespace WorldBuilderDocumentPrivate;
	const FText Damaged = LOCTEXT("Damaged", "This map file is damaged.");
	FMemoryReader Reader(Bytes);
	int32 Version = 0;
	if (not SerializeMagicAndVersion(Reader, Version))
	{
		OutError = LOCTEXT("NotAMap", "This is not a map file.");
		return nullptr;
	}
	if (Version < FirstVersion)
	{
		// No game has ever written it.
		OutError = Damaged;
		return nullptr;
	}
	if (Version > CurrentVersion)
	{
		OutError = LOCTEXT("NewerVersion", "This map was made with a newer version of the game.");
		return nullptr;
	}
	TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
	SerializeHeader(Reader, Document->Header);
	TArray<uint8> Body;
	if (not ReadBody(Reader, Bytes, Document->Header, Body))
	{
		OutError = Damaged;
		return nullptr;
	}
	FMemoryReader BodyReader(Body);
	SerializeBody(BodyReader, *Document, false, Version);
	if (BodyReader.IsError())
	{
		OutError = Damaged;
		return nullptr;
	}
	TidyHeader(Document->Header);
	Document->KeepContentOnMap();
	Document->RenumberKeys();
	// The file only claims that it passed the map check.
	const bool bMayBePlayable = Document->Header.bIsPlayable || Version < FewRulesVersion;
	Document->Header.bIsPlayable = bMayBePlayable && Document->Header.GetHasEnoughStarts()
		&& Document->Header.Starts.Num() >= Document->GetNeededStarts();
	return Document;
}

bool FWorldBuilderDocument::GetMayBeOfNewerGame(const TArray<uint8>& Bytes)
{
	using namespace WorldBuilderDocumentPrivate;
	constexpr int32 BytesOfMagicAndVersion = sizeof(uint32) + sizeof(int32);
	// A power cut can leave a file with nothing but zeros.
	const TConstArrayView<uint8> Head = TConstArrayView<uint8>(Bytes).Left(BytesOfMagicAndVersion);
	const bool bHasContent = Head.ContainsByPredicate([](const uint8 Byte) { return Byte != 0; });
	FMemoryReader Reader(Bytes);
	int32 Version = 0;
	return bHasContent && Bytes.Num() >= BytesOfMagicAndVersion && (not SerializeMagicAndVersion(Reader, Version) || Version > CurrentVersion);
}

bool FWorldBuilderDocument::GetIsOfNewerGame(const TArray<uint8>& Bytes)
{
	using namespace WorldBuilderDocumentPrivate;
	FMemoryReader Reader(Bytes);
	int32 Version = 0;
	// Every version begins with the same sign; without it the file is damaged.
	return SerializeMagicAndVersion(Reader, Version) && Version > CurrentVersion;
}

bool FWorldBuilderDocument::GetIsWhole(const TArray<uint8>& Bytes)
{
	using namespace WorldBuilderDocumentPrivate;
	FMemoryReader Reader(Bytes);
	int32 Version = 0;
	if (not SerializeMagicAndVersion(Reader, Version) || Version > CurrentVersion || Version < FirstVersion)
	{
		return false;
	}
	FWorldBuilderMapHeader Header;
	SerializeHeader(Reader, Header);
	TArray<uint8> Body;
	return ReadBody(Reader, Bytes, Header, Body);
}

bool FWorldBuilderDocument::ReadHeader(const TArray<uint8>& Bytes, FWorldBuilderMapHeader& OutHeader)
{
	using namespace WorldBuilderDocumentPrivate;
	FMemoryReader Reader(Bytes);
	int32 Version = 0;
	if (not SerializeMagicAndVersion(Reader, Version) || Version > CurrentVersion || Version < FirstVersion)
	{
		return false;
	}
	SerializeHeader(Reader, OutHeader);
	TidyHeader(OutHeader);
	OutHeader.bIsPlayable = (OutHeader.bIsPlayable || Version < FewRulesVersion) && OutHeader.GetHasEnoughStarts();
	return not Reader.IsError();
}

void FWorldBuilderDocument::KeepContentOnMap()
{
	const auto ClampTo = [](FVector2D& Position, const double Edge)
	{
		Position = FVector2D(FMath::Clamp(Position.X, -Edge, Edge), FMath::Clamp(Position.Y, -Edge, Edge));
	};
	const double Half = Header.GetHalfExtentCm();
	Algo::ForEach(Header.Starts, [this](FWorldBuilderStart& Start) { Start.Position = Header.ClampStart(Start.Position); });
	const auto Clamp = [&](FVector2D& Position) { ClampTo(Position, Half - WorldBuilderMissionLimits::EdgeMarginCm); };
	for (FWorldBuilderPoint& Point : Mission.Points)
	{
		Clamp(Point.Position);
	}
	for (FWorldBuilderGroup& Group : Mission.Groups)
	{
		Group.ForEachPlace([&Clamp](FVector2D& Position, int32&) { Clamp(Position); });
	}
	for (FWorldBuilderShot& Shot : Mission.Shots)
	{
		// The match camera stops at the edge.
		ClampTo(Shot.From.Focus, Half);
		ClampTo(Shot.To.Focus, Half);
	}
	for (FWorldBuilderFilmClip& Clip : Mission.FilmClips)
	{
		ClampTo(Clip.Position, Half);
	}
	Algo::ForEach(Objects, [&](FWorldBuilderObject& Object) { ClampTo(Object.Position, Half); });
	for (FWorldBuilderRoad& Road : Roads)
	{
		// A road may leave the map, so it reaches up to the edge.
		Algo::ForEach(Road.Points, [&](FVector2D& Point) { ClampTo(Point, Half); });
	}
	for (FWorldBuilderFog& Square : Fog)
	{
		// Only the middle: fog may reach over the edge.
		ClampTo(Square.Position, Half);
	}
	Algo::ForEach(Lamps, [&](FWorldBuilderLamp& Lamp) { ClampTo(Lamp.Position, Half); });
}

void FWorldBuilderDocument::RenumberKeys()
{
	M_NextKey = 1;
	TMap<int32, int32> NewKeys;
	for (FWorldBuilderObject& Object : Objects)
	{
		Object.Key = NewKeys.Add(Object.Key, TakeKey());
	}
	for (FWorldBuilderGroup& Group : Mission.Groups)
	{
		Group.Key = NewKeys.Add(Group.Key, TakeKey());
	}
	for (FWorldBuilderPoint& Point : Mission.Points)
	{
		Point.Key = NewKeys.Add(Point.Key, TakeKey());
	}
	for (FWorldBuilderRoad& Road : Roads)
	{
		// Nothing points at a road.
		Road.Key = TakeKey();
	}
	for (FWorldBuilderFog& Square : Fog)
	{
		Square.Key = TakeKey();
	}
	Algo::ForEach(Lamps, [this](FWorldBuilderLamp& Lamp) { Lamp.Key = TakeKey(); });
	const auto Renew = [&NewKeys](int32& Key)
	{
		const int32* const NewKey = NewKeys.Find(Key);
		Key = NewKey ? *NewKey : INDEX_NONE;
	};
	const auto RenewList = [&Renew](TArray<int32>& Keys)
	{
		Algo::ForEach(Keys, Renew);
		Keys.Remove(INDEX_NONE);
	};
	for (FWorldBuilderGroup& Group : Mission.Groups)
	{
		Group.ForEachPlace([&Renew](FVector2D&, int32& PointKey) { Renew(PointKey); });
	}
	for (FWorldBuilderObjective& Objective : Mission.Objectives)
	{
		Renew(Objective.PointKey);
		RenewList(Objective.Targets);
	}
	WorldBuilderTriggers::ForEachKey(Mission, [&Renew](const EWorldBuilderField Field, int32& Key)
	{
		if (WorldBuilderFields::GetIsMapKey(Field) && not WorldBuilderFields::GetIsOfMatch(Field, Key))
		{
			const int32 Before = Key;
			Renew(Key);
			Key = Key == INDEX_NONE ? WorldBuilderFields::GetLost(Field, Before) : Key;
		}
	});
}

int32 FWorldBuilderDocument::TakeKey()
{
	return M_NextKey++;
}

int32 FWorldBuilderDocument::AddGroup(FWorldBuilderGroup Group)
{
	Group.Key = TakeKey();
	return Mission.Groups.Add_GetRef(MoveTemp(Group)).Key;
}

void FWorldBuilderDocument::DropMissingTargets()
{
	const auto GetIsMissing = [this](const int32 Key) { return not FindObject(Key) && not Mission.FindGroup(Key); };
	for (FWorldBuilderObjective& Objective : Mission.Objectives)
	{
		Objective.Targets.RemoveAll(GetIsMissing);
	}
	WorldBuilderTriggers::ForEachKey(Mission, [&GetIsMissing](const EWorldBuilderField Field, int32& Key)
	{
		const bool bIsPoint = WorldBuilderFields::GetIsPlace(Field) || WorldBuilderFields::GetIsRegion(Field);
		const bool bNamesThing = WorldBuilderFields::GetIsMapKey(Field) && not WorldBuilderFields::GetIsOfMatch(Field, Key);
		const bool bIsGone = bNamesThing && not bIsPoint && GetIsMissing(Key);
		Key = bIsGone ? INDEX_NONE : Key;
	});
}

int32 FWorldBuilderDocument::AddObject(FWorldBuilderObject Object)
{
	if (Object.Key == INDEX_NONE)
	{
		Object.Key = M_NextKey;
	}
	M_NextKey = FMath::Max(M_NextKey, Object.Key + 1);
	// Sorted by key, so an object that undo brings back takes its old place in the list.
	const int32 Index = Algo::LowerBoundBy(Objects, Object.Key, &FWorldBuilderObject::Key);
	Objects.Insert(Object, Index);
	return Object.Key;
}

FWorldBuilderObject* FWorldBuilderDocument::FindObject(const int32 Key)
{
	const int32 Index = Algo::LowerBoundBy(Objects, Key, &FWorldBuilderObject::Key);
	return Objects.IsValidIndex(Index) && Objects[Index].Key == Key ? &Objects[Index] : nullptr;
}

const FWorldBuilderObject* FWorldBuilderDocument::FindObject(const int32 Key) const
{
	return const_cast<FWorldBuilderDocument*>(this)->FindObject(Key);
}

bool FWorldBuilderDocument::GetHasEnemyBase() const
{
	return Header.Type == EWorldBuilderMapType::Coop || (Header.Type == EWorldBuilderMapType::Mission && Mission.EnemyAI.bHasBase);
}

int32 FWorldBuilderDocument::GetNeededStarts() const
{
	// The enemy base of a mission stands at the second start.
	const int32 WithBase = GetHasEnemyBase() ? WorldBuilderLimits::MinMissionStarts + 1 : 0;
	return FMath::Max(Header.GetMinStarts(), WithBase);
}

bool FWorldBuilderDocument::GetUsesStart(const int32 Start) const
{
	return Header.Type == EWorldBuilderMapType::Skirmish || Start < GetNeededStarts();
}

bool FWorldBuilderDocument::RemoveObject(const int32 Key)
{
	const FWorldBuilderObject* const Object = FindObject(Key);
	if (not Object)
	{
		return false;
	}
	Objects.RemoveAt(static_cast<int32>(Object - Objects.GetData()));
	return true;
}

void FWorldBuilderDocument::RemoveObjects(const TSet<int32>& Keys)
{
	Objects.RemoveAll([&Keys](const FWorldBuilderObject& Object) { return Keys.Contains(Object.Key); });
}

void FWorldBuilderDocument::ApplyObjects(TMap<int32, TOptional<FWorldBuilderObject>>&& Latest)
{
	TSet<int32> Gone;
	for (FWorldBuilderObject& Object : Objects)
	{
		const TOptional<FWorldBuilderObject>* const Change = Latest.Find(Object.Key);
		if (not Change)
		{
			continue;
		}
		if (not Change->IsSet())
		{
			Gone.Add(Object.Key);
			continue;
		}
		Object = Change->GetValue();
		Latest.Remove(Object.Key);
	}
	RemoveObjects(Gone);
	// What is left was not on the map.
	const int32 NumBefore = Objects.Num();
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Each : Latest)
	{
		if (Each.Value.IsSet())
		{
			Objects.Add(Each.Value.GetValue());
			M_NextKey = FMath::Max(M_NextKey, Each.Key + 1);
		}
	}
	if (Objects.Num() > NumBefore)
	{
		Algo::SortBy(Objects, &FWorldBuilderObject::Key);
	}
}

#undef LOCTEXT_NAMESPACE
