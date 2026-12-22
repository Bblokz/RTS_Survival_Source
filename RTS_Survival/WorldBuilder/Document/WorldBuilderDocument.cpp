// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderDocument.h"

#include "Algo/BinarySearch.h"
#include "Algo/ForEach.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#define LOCTEXT_NAMESPACE "WorldBuilderDocument"

namespace WorldBuilderDocumentPrivate
{
	// "RWBM" in the first four bytes of the file.
	constexpr uint32 FileMagic = 0x4D425752;
	// Versions 1 and 2 never left the developers.
	constexpr int32 FirstVersion = 3;
	constexpr int32 CurrentVersion = FirstVersion;
	constexpr int32 MaxPreviewBytes = 4 * 1024 * 1024;
	constexpr int32 MaxLayers = 24;
	constexpr int32 MaxNameBytes = 1024;
	const FName BodyCompression = NAME_Zlib;
	constexpr double MaxCoordinateCm = 100000.0;
	// Heights are stored as whole steps of half a centimetre above the lowest allowed height.
	constexpr float HeightStepCm = 0.5f;
	constexpr int64 MaxBodyBytes = 64ll * 1024 * 1024;
	constexpr int32 MaxKey = 100000000;
	constexpr int32 MaxSections = 16;
	constexpr int32 MaxSectionBytes = 1024 * 1024;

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
		Triggers = 8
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
		case ESection::Triggers: return ESection::ObjectiveKinds;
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

	/** Reads or writes the length of a list and fails the archive when a file claims an impossible one. */
	bool SerializeCount(FArchive& Archive, int32& Count, const int32 MaxCount)
	{
		Archive << Count;
		if (Archive.IsLoading() && (Archive.IsError() || Count < 0 || Count > MaxCount))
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
			const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Utf8.GetData()), Count);
			Text = FString(Converted.Length(), Converted.Get());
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
		Header.Name.LeftInline(WorldBuilderLimits::MaxNameLength);
		Header.Description.LeftInline(WorldBuilderLimits::MaxDescriptionLength);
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
		Objective.Title.LeftInline(MaxTitleLength);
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
			Point.Name.LeftInline(WorldBuilderMissionLimits::MaxPointNameLength);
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

	void SerializePlayerRules(FArchive& Archive, FWorldBuilderPlayerRules& Rules)
	{
		using namespace WorldBuilderMissionLimits;
		Archive << Rules.bSetsResources << Rules.Radixite << Rules.Metal << Rules.VehicleParts << Rules.BlockedKinds;
		Rules.Radixite = FMath::Clamp(Rules.Radixite, MinStartRadixite, MaxStartResource);
		Rules.Metal = FMath::Clamp(Rules.Metal, 0, MaxStartResource);
		Rules.VehicleParts = FMath::Clamp(Rules.VehicleParts, 0, MaxStartResource);
	}

	/** What a trigger waits for; comes after everything that it can name. */
	void SerializeTrigger(FArchive& Archive, FWorldBuilderTrigger& Trigger, const int32 ObjectiveCount)
	{
		using namespace WorldBuilderTriggerLimits;
		SerializeEnum(Archive, Trigger.Cause);
		Archive << Trigger.Minutes << Trigger.PointKey << Trigger.TargetKey << Trigger.Objective;
		Archive << Trigger.StartedObjective << Trigger.RevealedKey;
		Archive << Trigger.Radixite << Trigger.Metal << Trigger.VehicleParts;
		Trigger.Minutes = ToSafeFloat(Trigger.Minutes, MinMinutes, WorldBuilderMissionLimits::MaxMinutes);
		for (int32* const Place : {&Trigger.Objective, &Trigger.StartedObjective})
		{
			*Place = *Place >= 0 && *Place < ObjectiveCount ? *Place : INDEX_NONE;
		}
		for (int32* const Amount : {&Trigger.Radixite, &Trigger.Metal, &Trigger.VehicleParts})
		{
			*Amount = FMath::Clamp(*Amount, 0, MaxResource);
		}
		int32 ForceCount = Trigger.Forces.Num();
		SerializeCount(Archive, ForceCount, MaxForces);
		Trigger.Forces.SetNumZeroed(ForceCount);
		for (int32& Force : Trigger.Forces)
		{
			SerializeKey(Archive, Force);
		}
		SerializeText(Archive, Trigger.Message, MaxNameBytes);
		Trigger.Message.LeftInline(MaxMessageLength);
		uint8 Speaker = static_cast<uint8>(Trigger.Speaker);
		Archive << Speaker;
		// The game owns this list; a later version can have more faces.
		const bool bIsKnown = Speaker != 0 && StaticEnum<ERTSPortraitTypes>()->IsValidEnumValue(Speaker)
			&& Speaker <= static_cast<uint8>(ERTSPortraitTypes::SovietSturmovikPilot);
		Trigger.Speaker = bIsKnown ? static_cast<ERTSPortraitTypes>(Speaker) : ERTSPortraitTypes::GermanAnnouncer;
	}

	void SerializeTriggers(FArchive& Archive, FWorldBuilderMission& Mission)
	{
		int32 Count = Mission.Triggers.Num();
		SerializeCount(Archive, Count, WorldBuilderTriggerLimits::MaxTriggers);
		Mission.Triggers.SetNum(Count);
		for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			SerializeTrigger(Archive, Trigger, Mission.Objectives.Num());
		}
		Mission.FollowPoints();
	}

	void WriteSection(FArchive& Archive, const ESection Id, const TFunctionRef<void(FArchive&)> Write)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		Write(Writer);
		uint8 RawId = static_cast<uint8>(Id);
		int32 Size = Bytes.Num();
		Archive << RawId << Size;
		Archive.Serialize(Bytes.GetData(), Size);
	}

	void WriteSections(FArchive& Archive, FWorldBuilderDocument& Document)
	{
		int32 SectionCount = 8;
		Archive << SectionCount;
		WriteSection(Archive, ESection::Mission, [&](FArchive& Section) { SerializeMission(Section, Document.Mission); });
		WriteSection(Archive, ESection::EnemyAI, [&](FArchive& Section) { SerializeEnemyAI(Section, Document.Mission.EnemyAI); });
		WriteSection(Archive, ESection::Points, [&](FArchive& Section) { SerializePoints(Section, Document.Mission); });
		WriteSection(Archive, ESection::Regions, [&](FArchive& Section) { SerializeRegions(Section, Document.Mission); });
		WriteSection(Archive, ESection::ObjectiveKinds, [&](FArchive& Section) { SerializeObjectiveKinds(Section, Document.Mission); });
		WriteSection(Archive, ESection::Difficulties, [&](FArchive& Section) { SerializeDifficulties(Section, Document.Mission); });
		WriteSection(Archive, ESection::PlayerRules, [&](FArchive& Section) { SerializePlayerRules(Section, Document.Mission.PlayerRules); });
		WriteSection(Archive, ESection::Triggers, [&](FArchive& Section) { SerializeTriggers(Section, Document.Mission); });
	}

	/** @return False when the section is damaged; one of a later version is no error. */
	bool ReadSection(const ESection Id, FArchive& Section, FWorldBuilderDocument& Document)
	{
		switch (Id)
		{
		case ESection::Mission:
			SerializeMission(Section, Document.Mission);
			break;
		case ESection::EnemyAI:
			SerializeEnemyAI(Section, Document.Mission.EnemyAI);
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
		case ESection::Triggers:
			SerializeTriggers(Section, Document.Mission);
			break;
		default:
			break;
		}
		return not Section.IsError();
	}

	void ReadSections(FArchive& Archive, FWorldBuilderDocument& Document)
	{
		int32 SectionCount = 0;
		SerializeCount(Archive, SectionCount, MaxSections);
		TSet<uint8> Read;
		for (int32 Index = 0; Index < SectionCount && not Archive.IsError(); ++Index)
		{
			uint8 Id = 0;
			int32 Size = 0;
			Archive << Id;
			SerializeCount(Archive, Size, MaxSectionBytes);
			TArray<uint8> Bytes;
			Bytes.SetNumUninitialized(Size);
			SerializeBytes(Archive, Bytes.GetData(), Size);
			FMemoryReader Section(Bytes);
			const bool bIsTwice = Read.Contains(Id);
			Read.Add(Id);
			const bool bIsTooEarly = not Read.Contains(static_cast<uint8>(GetSectionBefore(static_cast<ESection>(Id))));
			if (Archive.IsError() || bIsTwice || bIsTooEarly || not ReadSection(static_cast<ESection>(Id), Section, Document))
			{
				Archive.SetError();
			}
		}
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

	void SerializeBody(FArchive& Archive, FWorldBuilderDocument& Document)
	{
		SerializeTerrain(Archive, Document.Header, Document.Terrain);
		SerializeLighting(Archive, Document.Lighting);
		int32 ObjectCount = Document.Objects.Num();
		SerializeCount(Archive, ObjectCount, WorldBuilderLimits::MaxObjects);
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
		if (Archive.IsSaving())
		{
			Document.Objects = MoveTemp(Objects);
			WriteSections(Archive, Document);
			return;
		}
		ReadSections(Archive, Document);
		if (Archive.IsError() || not GetHasUniqueKeys(Objects, Document.Mission))
		{
			Archive.SetError();
			return;
		}
		Document.Objects.Reset();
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

	/** Unpacks into memory of a checked size and compares the checksum, so what comes out is what was saved. */
	bool ReadBody(FArchive& Reader, const TArray<uint8>& File, const FWorldBuilderMapHeader& Header, TArray<uint8>& OutBody)
	{
		int32 BodySize = 0;
		uint32 BodyCrc = 0;
		int32 PackedSize = 0;
		Reader << BodySize << BodyCrc << PackedSize;
		const bool bHasValidSizes = not Reader.IsError() && BodySize > 0 && BodySize <= MaxBodyBytes && PackedSize > 0
			&& PackedSize <= Reader.TotalSize() - Reader.Tell();
		if (not bHasValidSizes)
		{
			return false;
		}
		OutBody.SetNumUninitialized(BodySize);
		return FCompression::UncompressMemory(BodyCompression, OutBody.GetData(), BodySize, File.GetData() + Reader.Tell(), PackedSize)
			&& GetChecksum(OutBody, Header) == BodyCrc;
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

bool FWorldBuilderMapHeader::GetHasUsableStarts() const
{
	// Positions are saved as floats.
	constexpr double RoundingCm = 1.0;
	const double Limit = GetHalfExtentCm() - WorldBuilderLimits::StartEdgeMarginCm + RoundingCm;
	return Starts.Num() >= GetMinStarts() && not Starts.ContainsByPredicate([Limit](const FWorldBuilderStart& Start)
	{
		return Start.Position.GetAbsMax() > Limit;
	});
}

TSharedRef<FWorldBuilderDocument> FWorldBuilderDocument::MakeNew(const FString& Name, const FName LandscapeId,
                                                                 const int32 ComponentsPerSide)
{
	TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
	Document->Header.Id = FGuid::NewGuid();
	Document->Header.Name = Name.Left(WorldBuilderLimits::MaxNameLength);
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
	TArray<uint8> Body;
	FMemoryWriter BodyWriter(Body);
	SerializeBody(BodyWriter, Copy);
	int32 PackedSize = FCompression::CompressMemoryBound(BodyCompression, Body.Num());
	TArray<uint8> Packed;
	Packed.SetNumUninitialized(PackedSize);
	if (not ensure(FCompression::CompressMemory(BodyCompression, Packed.GetData(), PackedSize, Body.GetData(), Body.Num())))
	{
		return {};
	}

	TArray<uint8> File;
	FMemoryWriter Writer(File);
	int32 Version = CurrentVersion;
	SerializeMagicAndVersion(Writer, Version);
	SerializeHeader(Writer, Copy.Header);
	int32 BodySize = Body.Num();
	uint32 BodyCrc = GetChecksum(Body, Copy.Header);
	Writer << BodySize << BodyCrc << PackedSize;
	Writer.Serialize(Packed.GetData(), PackedSize);
	return File;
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
	if (Version > CurrentVersion || Version < FirstVersion)
	{
		OutError = LOCTEXT("NewerVersion", "This map was made with a newer version of the game.");
		return nullptr;
	}
	TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
	SerializeHeader(Reader, Document->Header);
	const bool bHasUsableStarts = Document->Header.GetHasUsableStarts();
	TArray<uint8> Body;
	if (not ReadBody(Reader, Bytes, Document->Header, Body))
	{
		OutError = Damaged;
		return nullptr;
	}
	FMemoryReader BodyReader(Body);
	SerializeBody(BodyReader, *Document);
	if (BodyReader.IsError())
	{
		OutError = Damaged;
		return nullptr;
	}
	Document->KeepForcesOnMap();
	Document->RenumberKeys();
	// The file only claims that it passed the map check.
	const bool bIsAboutBase = Document->Header.Type == EWorldBuilderMapType::Coop && Document->Mission.Objectives.IsEmpty();
	const bool bCanBeWon = Document->Header.Type == EWorldBuilderMapType::Skirmish || bIsAboutBase || Document->Mission.GetCanBeWon();
	Document->Header.bIsPlayable = Document->Header.bIsPlayable && bHasUsableStarts && bCanBeWon;
	return Document;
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
	OutHeader.bIsPlayable = OutHeader.bIsPlayable && OutHeader.GetHasUsableStarts();
	return not Reader.IsError();
}

void FWorldBuilderDocument::KeepForcesOnMap()
{
	const double Edge = Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
	const auto Clamp = [Edge](FVector2D& Position)
	{
		Position = FVector2D(FMath::Clamp(Position.X, -Edge, Edge), FMath::Clamp(Position.Y, -Edge, Edge));
	};
	for (FWorldBuilderPoint& Point : Mission.Points)
	{
		Clamp(Point.Position);
	}
	for (FWorldBuilderGroup& Group : Mission.Groups)
	{
		Group.ForEachPlace([&Clamp](FVector2D& Position, int32&) { Clamp(Position); });
	}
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
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Renew(Trigger.PointKey);
		Renew(Trigger.TargetKey);
		Renew(Trigger.RevealedKey);
		RenewList(Trigger.Forces);
	}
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
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		Trigger.Forces.RemoveAll(GetIsMissing);
		Trigger.TargetKey = GetIsMissing(Trigger.TargetKey) ? INDEX_NONE : Trigger.TargetKey;
	}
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

#undef LOCTEXT_NAMESPACE
