// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 11, the parts of a map file. Behind the ground and the objects a file has sections, one for each subject. Other versions
// of the game leave some of them out, have more of them, or write them in another order. None of that may change the rest of the map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "Serialization/MemoryReader.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack11PartsPrivate
{
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 IntSize = static_cast<int32>(sizeof(int32));
	// The number of a section and its size.
	constexpr int32 SectionHead = 1 + IntSize;
	constexpr int32 MostReports = 5;

	/** The numbers of the sections in the files. */
	namespace Id
	{
		constexpr uint8 EnemyAI = 2;
		constexpr uint8 PlayerRules = 7;
		constexpr uint8 Roads = 9;
		constexpr uint8 Shots = 10;
		constexpr uint8 LocalFog = 13;
		constexpr uint8 Triggers = 14;
		constexpr uint8 Lamps = 16;
		constexpr uint8 LightFunction = 17;
		constexpr uint8 ObjectiveDetails = 18;
		constexpr uint8 MatchRules = 19;
		constexpr uint8 Variables = 20;
		constexpr uint8 ShotFlights = 22;
		constexpr uint8 Films = 24;
		constexpr uint8 OwnSounds = 25;
		constexpr uint8 Highest = OwnSounds;
	}

	int32 ReadInt(const TArray<uint8>& Bytes, const int32 At)
	{
		int32 Value = INDEX_NONE;
		if (At >= 0 && At + IntSize <= Bytes.Num())
		{
			FMemory::Memcpy(&Value, &Bytes[At], sizeof(Value));
		}
		return Value;
	}

	template <typename ValueType>
	void Append(TArray<uint8>& Bytes, const ValueType Value)
	{
		Bytes.Append(reinterpret_cast<const uint8*>(&Value), static_cast<int32>(sizeof(Value)));
	}

	struct FSection
	{
		uint8 Id = 0;
		TArray<uint8> Bytes;

		bool operator==(const FSection& Other) const = default;
	};

	/** A map file in pieces: the head, the ground with the objects, and the sections. */
	struct FPieces
	{
		TArray<uint8> Head;
		uint8 Rules[3] = {0, 0, 0};
		// The ground, the light and the objects.
		TArray<uint8> Front;
		TArray<FSection> Sections;

		const FSection* Find(const uint8 Id) const
		{
			return Sections.FindByPredicate([Id](const FSection& Section) { return Section.Id == Id; });
		}

		bool Open(const TArray<uint8>& File)
		{
			constexpr int32 SizesLength = 3 * IntSize;
			FWorldBuilderMapHeader Header;
			int32 At = 0;
			while (At + SizesLength < File.Num() && ReadInt(File, At + 2 * IntSize) != File.Num() - At - SizesLength)
			{
				++At;
			}
			if (At + SizesLength >= File.Num() || not FWorldBuilderDocument::ReadHeader(File, Header))
			{
				return false;
			}
			Rules[0] = static_cast<uint8>(Header.Type);
			Rules[1] = Header.bIsPlayable ? 1 : 0;
			Rules[2] = Header.bIsFitForLan ? 1 : 0;
			Head = TArray<uint8>(File.GetData(), At);
			constexpr int32 MostBytes = 1024 * 1024;
			TArray<uint8> Body;
			Body.SetNumUninitialized(FMath::Clamp(ReadInt(File, At), 1, MostBytes));
			const int32 PackedAt = At + SizesLength;
			return FCompression::UncompressMemory(NAME_Zlib, Body.GetData(), Body.Num(), &File[PackedAt], File.Num() - PackedAt)
				&& Split(Body);
		}

		TArray<uint8> Close(const bool bSealsHead = false) const
		{
			TArray<uint8> Body = Front;
			Append(Body, Sections.Num());
			for (const FSection& Section : Sections)
			{
				Body.Add(Section.Id);
				Append(Body, Section.Bytes.Num());
				Body.Append(Section.Bytes);
			}
			int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, Body.Num());
			TArray<uint8> Packed;
			Packed.SetNumUninitialized(PackedSize);
			if (not FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedSize, Body.GetData(), Body.Num()))
			{
				return {};
			}
			TArray<uint8> File = Head;
			Append(File, Body.Num());
			Append(File, FCrc::MemCrc32(Body.GetData(), Body.Num(), FCrc::MemCrc32(Rules, static_cast<int32>(sizeof(Rules)))));
			constexpr uint32 SealMark = 0x4C534257;
			constexpr int32 SealSize = 2 * sizeof(uint32);
			Append(File, bSealsHead ? PackedSize + SealSize : PackedSize);
			File.Append(Packed.GetData(), PackedSize);
			if (bSealsHead)
			{
				Append(File, SealMark);
				Append(File, FCrc::MemCrc32(Head.GetData(), Head.Num()));
			}
			return File;
		}

	private:
		/** Only for maps without a ground: a count of layers and the light stand before the objects. */
		bool Split(const TArray<uint8>& Body)
		{
			constexpr int32 ObjectsAt = 6 * IntSize;
			// Two places, the lift, the yaw and the scale come after the key and the name.
			constexpr int32 NumbersPerObject = 5;
			int32 At = ObjectsAt + IntSize;
			for (int32 Left = ReadInt(Body, ObjectsAt); Left > 0; --Left)
			{
				At += IntSize;
				At += IntSize + FMath::Max(ReadInt(Body, At), 0) + NumbersPerObject * IntSize;
			}
			Front = TArray<uint8>(Body.GetData(), FMath::Min(At, Body.Num()));
			const int32 Count = ReadInt(Body, At);
			At += IntSize;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 Size = ReadInt(Body, At + 1);
				if (Size < 0 || At + SectionHead + Size > Body.Num())
				{
					return false;
				}
				Sections.Add({Body[At], TArray<uint8>(Body.GetData() + At + SectionHead, Size)});
				At += SectionHead + Size;
			}
			return At == Body.Num();
		}
	};

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("WBAttack11_Parts"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Coop;
		Map->Header.Starts.SetNum(WorldBuilderLimits::MinCoopStarts);
		return Map;
	}

	void AddOwnSound(FWorldBuilderMission& Mission)
	{
		using namespace WorldBuilderOwnSoundLimits;
		const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
		Data->SampleCount = static_cast<int32>(MinSeconds * SampleRate);
		Data->PacketSizes.Init(1, Data->SampleCount / PacketSamples);
		Data->Packets.Init(0, Data->PacketSizes.Num());
		Data->Peaks.Init(0, PeakCount);
		FWorldBuilderOwnSound& Sound = Mission.OwnSounds.AddDefaulted_GetRef();
		Sound.Id = WorldBuilderOwnSounds::MakeId(*Data);
		Sound.Name = TEXT("Radio");
		Sound.Data = Data;
	}

	void AddLook(FWorldBuilderDocument& Map)
	{
		FWorldBuilderRoad& Road = Map.Roads.AddDefaulted_GetRef();
		Road.Key = Map.TakeKey();
		Road.Kind = EWorldBuilderRoadKind::Cobbles;
		Road.Points = {FVector2D::ZeroVector, FVector2D(4000.0, 2000.0)};
		Map.Fog.AddDefaulted_GetRef().Key = Map.TakeKey();
		Map.Fog[0].bIsHiddenAtStart = true;
		Map.Lamps.AddDefaulted_GetRef().Key = Map.TakeKey();
		Map.Lamps[0].bIsOffAtStart = true;
		Map.Ambience = EWorldBuilderAmbience::Horror;
		Map.LightFunction = WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::Masks);
		Map.Lighting.bIsCustom = true;
		Map.Mission.Shots.SetNum(2);
		Map.Mission.Shots[1].Flight = 1;
	}

	void AddForces(FWorldBuilderDocument& Map)
	{
		FWorldBuilderObject Mill;
		Mill.CatalogId = TEXT("Test");
		Mill.Pitch = 5.f;
		Mill.Owner = EWorldBuilderOwner::Enemy;
		Map.AddObject(Mill);
		FWorldBuilderPoint& Ford = Map.Mission.Points.AddDefaulted_GetRef();
		Ford.Key = Map.TakeKey();
		Ford.Name = TEXT("Ford");
		Ford.Shape = EWorldBuilderRegionShape::Circle;
		Ford.HalfSize = FVector2D(1000.0, 1000.0);
		for (const EWorldBuilderGroupType Type : {EWorldBuilderGroupType::Guard, EWorldBuilderGroupType::Own})
		{
			FWorldBuilderGroup Force;
			Force.Type = Type;
			Force.Units = {{FName(TEXT("Test")), 3}};
			Force.Route.SetNum(Type == EWorldBuilderGroupType::Own ? 2 : 0);
			Force.MinDifficulty = ERTSGameDifficulty::Hard;
			Force.bForSecondPlayer = Type == EWorldBuilderGroupType::Own;
			Map.AddGroup(Force);
		}
		FWorldBuilderMission& Mission = Map.Mission;
		Mission.EnemyAI.Faction = EWorldBuilderEnemyFaction::Breakthrough;
		Mission.EnemyAI.ArmyLimit = 12;
		Mission.PlayerRules.bSetsResources = true;
		Mission.PlayerRules.Metal = 700;
		Mission.MatchRules.bHasUnitLimit = false;
	}

	/** @return A map with something in every section, as it is after it was saved and opened: its keys count from 1. */
	TSharedPtr<FWorldBuilderDocument> MakeFullMap()
	{
		using namespace WorldBuilderTriggerTestParts;
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		AddForces(*Map);
		AddLook(*Map);
		FWorldBuilderMission& Mission = Map->Mission;
		FWorldBuilderObjective& Raid = Mission.Objectives.AddDefaulted_GetRef();
		Raid.Title = TEXT("Take the mill");
		Raid.Description = TEXT("It stands behind the ford.");
		Raid.Targets = {Map->Objects[0].Key};
		Mission.Objectives.AddDefaulted_GetRef().Kind = EWorldBuilderObjectiveKind::ByTrigger;
		Mission.Variables = {{1, TEXT("Trucks lost"), EWorldBuilderVariableType::Number, 3}};
		Mission.TriggerFolders = {{1, TEXT("Town")}};
		Mission.Triggers = {
			MakeTrigger(1, {MakeStatement(EKind::UnitsEnter, Mission.Points[0].Key)},
			            {MakeMessage(TEXT("Hold the ford")), MakeStatement(EKind::ChangeVariable, 1)}),
			MakeTrigger(2, {}, {})
		};
		Mission.Triggers[1].bIsForObjective = true;
		Mission.Triggers[1].Objective = 1;
		Mission.Triggers[1].Complete.Conditions = {MakeStatement(EKind::TriggerHasRun, 1)};
		FWorldBuilderFilmClip& Title = Mission.FilmClips.AddDefaulted_GetRef();
		Title.Track = EWorldBuilderFilmTrack::Title;
		Title.Text = TEXT("The *ford*");
		Mission.FilmMarkers.AddDefaulted_GetRef().Note = TEXT("First shot");
		AddOwnSound(Mission);
		FText Error;
		return FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	}

	/** @return The pieces of the file after it was opened and saved again; without sections when it does not open. */
	FPieces SaveAgain(const TArray<uint8>& File)
	{
		FPieces Pieces;
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Map = FWorldBuilderDocument::FromBytes(File, Error);
		if (Map.IsValid())
		{
			(void)Pieces.Open(Map->ToBytes());
		}
		return Pieces;
	}

	/** @return The first section that is not the same in both; empty when all of them are. */
	FString FindDifference(const FPieces& Saved, const FPieces& Opened, const TSet<uint8>& Skipped)
	{
		if (Saved.Front != Opened.Front)
		{
			return TEXT("the light or the objects have changed");
		}
		for (const FSection& Section : Saved.Sections)
		{
			const FSection* const Other = Opened.Find(Section.Id);
			if (not Skipped.Contains(Section.Id) && (Other == nullptr || Other->Bytes != Section.Bytes))
			{
				return FString::Printf(TEXT("section %d has changed"), Section.Id);
			}
		}
		return FString();
	}

	/** @return The sections that may change when this one is left out, because they name what was in it or count on from its keys. */
	TSet<uint8> ListFollowers(const uint8 Left)
	{
		switch (Left)
		{
		case Id::Roads: return {Left, Id::LocalFog, Id::Lamps};
		case Id::LocalFog: return {Left, Id::Lamps};
		case Id::Variables: return {Left, Id::Triggers, Id::ObjectiveDetails};
		case Id::ObjectiveDetails: return {Left, Id::Triggers};
		default: return {Left};
		}
	}

	/** Lets the engine complain once about a yes or no that is neither, so that a test can expect that for sure. */
	void ReadImpossibleYesNo()
	{
		TArray<uint8> Bytes;
		constexpr uint32 Neither = 2;
		Append(Bytes, Neither);
		FMemoryReader Reader(Bytes);
		bool bValue = false;
		Reader << bValue;
	}

	bool GetIsBetween(const double Value, const double Min, const double Max)
	{
		return FMath::IsFinite(Value) && Value >= Min && Value <= Max;
	}

	bool GetIsOnMap(const FWorldBuilderDocument& Map, const FVector2D& Place)
	{
		const double Half = Map.Header.GetHalfExtentCm();
		return GetIsBetween(Place.X, -Half, Half) && GetIsBetween(Place.Y, -Half, Half);
	}

	bool GetIsPossible(const FWorldBuilderView& View)
	{
		using namespace WorldBuilderShotLimits;
		return FMath::IsFinite(View.Yaw) && GetIsBetween(View.Pitch, MinPitch, MaxPitch)
			&& GetIsBetween(View.DistanceCm, MinDistanceCm, MaxDistanceCm);
	}

	/** @return What of the look of the map is no possible value; empty when all is well. */
	FString FindImpossibleLook(const FWorldBuilderDocument& Map)
	{
		using namespace WorldBuilderRoadLimits;
		for (const FWorldBuilderRoad& Road : Map.Roads)
		{
			const bool bIsOff = Road.Points.ContainsByPredicate([&Map](const FVector2D& Point) { return not GetIsOnMap(Map, Point); });
			if (bIsOff || not GetIsBetween(Road.WidthCm, MinWidthCm, MaxWidthCm))
			{
				return TEXT("a road");
			}
		}
		for (const FWorldBuilderFog& Square : Map.Fog)
		{
			FWorldBuilderFog Limited = Square;
			WorldBuilderFogs::KeepInLimits(Limited);
			if (not (Limited == Square) || not GetIsOnMap(Map, Square.Position))
			{
				return TEXT("a square of fog");
			}
		}
		for (const FWorldBuilderLamp& Lamp : Map.Lamps)
		{
			FWorldBuilderLamp Limited = Lamp;
			WorldBuilderLamps::KeepInLimits(Limited);
			if (not (Limited == Lamp) || not GetIsOnMap(Map, Lamp.Position))
			{
				return TEXT("a light");
			}
		}
		FWorldBuilderLightFunction Limited = Map.LightFunction;
		WorldBuilderLightFunctions::KeepInLimits(Limited);
		return Limited == Map.LightFunction ? FString() : FString(TEXT("the shadows of the clouds"));
	}

	/** @return What of the rules, the light and the films is no possible value; empty when all is well. */
	FString FindImpossibleRule(const FWorldBuilderDocument& Map)
	{
		using namespace WorldBuilderMissionLimits;
		const FWorldBuilderLighting& Light = Map.Lighting;
		constexpr float MostHeight = 90.f;
		constexpr float MostTimes = 10.f;
		const bool bHasSun = FMath::IsFinite(Light.SunYaw) && GetIsBetween(Light.SunHeight, 0.0, MostHeight)
			&& GetIsBetween(Light.SunBrightness, 0.0, MostTimes) && GetIsBetween(Light.FogDensity, 0.0, MostTimes);
		if (not bHasSun)
		{
			return TEXT("the sun or the haze");
		}
		const FWorldBuilderEnemyAI& Enemy = Map.Mission.EnemyAI;
		if (not GetIsBetween(Enemy.QuietMinutes, 0.0, MaxQuietMinutes) || not GetIsBetween(Enemy.EconomySpeed, MinEconomySpeed, MaxEconomySpeed)
			|| not GetIsBetween(Enemy.ArmyLimit, 0.0, MaxArmyLimit))
		{
			return TEXT("the base of the enemy");
		}
		const FWorldBuilderPlayerRules& Rules = Map.Mission.PlayerRules;
		if (not GetIsBetween(Rules.Radixite, MinStartRadixite, MaxStartResource) || not GetIsBetween(Rules.Metal, 0.0, MaxStartResource)
			|| not GetIsBetween(Rules.VehicleParts, 0.0, MaxStartResource))
		{
			return TEXT("what the players begin with");
		}
		const bool bHasShots = not Map.Mission.Shots.ContainsByPredicate([&Map](const FWorldBuilderShot& Shot)
		{
			using namespace WorldBuilderShotLimits;
			return not GetIsPossible(Shot.From) || not GetIsPossible(Shot.To) || not GetIsOnMap(Map, Shot.From.Focus)
				|| not GetIsOnMap(Map, Shot.To.Focus) || not GetIsBetween(Shot.Seconds, MinSeconds, MaxSeconds)
				|| not GetIsBetween(Shot.Flight, 0.0, MaxFlight);
		});
		return bHasShots ? FString() : FString(TEXT("a shot of the camera"));
	}

	const TArray<FName>& GetLayers()
	{
		static const TArray<FName> Layers = {TEXT("WBAttack11_Grass"), TEXT("WBAttack11_Mud"), TEXT("WBAttack11_Rock")};
		return Layers;
	}

	/** Ground with the deepest and highest places, slopes of the finest step that a file has, and three layers over each other. */
	void ShapeGround(FWorldBuilderDocument& Map)
	{
		constexpr float StepCm = 0.5f;
		constexpr int32 PaintEvery = 3;
		FWorldBuilderTerrainData& Ground = Map.Terrain;
		const int32 Quads = Map.Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Ground.Initialise(FIntPoint(Quads, Quads), GetLayers());
		TArray<float>& Heights = Ground.GetMutableHeights();
		constexpr int32 Steps = static_cast<int32>((FWorldBuilderTerrainData::MaxHeightCm - FWorldBuilderTerrainData::MinHeightCm) / StepCm);
		for (int32 Index = 0; Index < Heights.Num(); ++Index)
		{
			Heights[Index] = FWorldBuilderTerrainData::MinHeightCm + (Index % (Steps + 1)) * StepCm;
			if (Index % PaintEvery != 0)
			{
				Ground.SetLayerWeight(Index % PaintEvery, Index, static_cast<uint8>(Index % (MAX_uint8 + 1)));
			}
		}
	}
}

/**
 * A map of a game that did not have some part yet, such as the shadows of the clouds or the limit of units. The part gets what a new
 * map has, and everything else stays as the player made it. When the game cannot do without the part, it must say so.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11LeftOutTest, "RTS.WorldBuilder.Attack11.MissingPartChangesNothingElse",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderAttack11LeftOutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeFullMap();
	FPieces Whole;
	FPieces Empty;
	const bool bIsReady = Map.IsValid() && Whole.Open(Map->ToBytes()) && Empty.Open(MakeMap()->ToBytes());
	if (not TestTrue(TEXT("The full and the empty map can be taken apart"), bIsReady))
	{
		return false;
	}
	const TSet<uint8> WithUsualValue = {Id::EnemyAI, Id::PlayerRules, Id::LightFunction, Id::MatchRules};
	int32 Opened = 0;
	for (int32 Index = 0; Index < Whole.Sections.Num(); ++Index)
	{
		const uint8 Left = Whole.Sections[Index].Id;
		FPieces Changed = Whole;
		Changed.Sections.RemoveAt(Index);
		const FPieces Again = SaveAgain(Changed.Close());
		if (Again.Sections.IsEmpty())
		{
			continue;
		}
		++Opened;
		const FString Difference = FindDifference(Whole, Again, ListFollowers(Left));
		TestTrue(FString::Printf(TEXT("Without section %d the rest of the map stays as it was; what differs: %s"), Left, *Difference),
		         Difference.IsEmpty());
		const FSection* const Usual = Empty.Find(Left);
		const FSection* const Real = Again.Find(Left);
		const bool bIsUsual = not WithUsualValue.Contains(Left) || (Usual && Real && Usual->Bytes == Real->Bytes);
		TestTrue(FString::Printf(TEXT("Without section %d the map has there what a new map has"), Left), bIsUsual);
	}
	constexpr int32 LeastOpened = 8;
	TestTrue(FString::Printf(TEXT("A map opens without each of at least %d parts; it did so for %d"), LeastOpened, Opened), Opened >= LeastOpened);
	return true;
}

/** A later game has more sections. As long as the version of the file is known here, this game must step over them, wherever they stand. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11UnknownTest, "RTS.WorldBuilder.Attack11.UnknownPartIsSteppedOver",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderAttack11UnknownTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeFullMap();
	FPieces Whole;
	if (not TestTrue(TEXT("The full map can be taken apart"), Map.IsValid() && Whole.Open(Map->ToBytes())))
	{
		return false;
	}
	const TArray<uint8> Nonsense = {255, 255, 255, 127, 0, 1, 2};
	for (const uint8 Unknown : {static_cast<uint8>(Id::Highest + 1), static_cast<uint8>(MAX_uint8), static_cast<uint8>(0)})
	{
		for (int32 Place = 0; Place <= Whole.Sections.Num(); ++Place)
		{
			FPieces Changed = Whole;
			Changed.Sections.Insert({Unknown, Place % 2 == 0 ? Nonsense : TArray<uint8>()}, Place);
			const FPieces Again = SaveAgain(Changed.Close());
			const FString Difference = Again.Sections.IsEmpty() ? FString(TEXT("the file is refused")) : FindDifference(Whole, Again, {});
			if (not Difference.IsEmpty())
			{
				AddError(FString::Printf(TEXT("With an unknown section %d at place %d the map must open the same, but %s"),
				                         Unknown, Place, *Difference));
				break;
			}
		}
	}
	return true;
}

/**
 * Another version of the game writes the sections in another order. A map may be refused for that, but it may not open with something
 * missing: the player sees no message, saves, and what was missing is gone for good.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11OrderTest, "RTS.WorldBuilder.Attack11.OtherOrderLosesNothing",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderAttack11OrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeFullMap();
	FPieces Whole;
	if (not TestTrue(TEXT("The full map can be taken apart"), Map.IsValid() && Whole.Open(Map->ToBytes())))
	{
		return false;
	}
	int32 Opened = 0;
	int32 Reports = 0;
	for (int32 From = 0; From < Whole.Sections.Num(); ++From)
	{
		for (int32 To = 0; To < Whole.Sections.Num() && Reports < MostReports; ++To)
		{
			FPieces Changed = Whole;
			const FSection Moved = Changed.Sections[From];
			Changed.Sections.RemoveAt(From);
			Changed.Sections.Insert(Moved, To);
			const FPieces Again = SaveAgain(Changed.Close());
			Opened += Again.Sections.IsEmpty() ? 0 : 1;
			const FString Difference = Again.Sections.IsEmpty() ? FString() : FindDifference(Whole, Again, {});
			if (not Difference.IsEmpty())
			{
				++Reports;
				AddError(FString::Printf(TEXT("With section %d at place %d instead of %d the map opens, but %s"), Moved.Id, To, From, *Difference));
				break;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("More orders than the usual one open; %d did"), Opened), Opened > Whole.Sections.Num());
	return true;
}

/**
 * A section that ends too early, with a checksum that is right: what a fault in another version of the game or a tool of a player
 * leaves. The rest of that section would be nothing or left over from before, so the file must be refused, with a reason.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11ShortTest, "RTS.WorldBuilder.Attack11.PartThatEndsTooEarlyIsRefused",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderAttack11ShortTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeFullMap();
	FPieces Whole;
	if (not TestTrue(TEXT("The full map can be taken apart"), Map.IsValid() && Whole.Open(Map->ToBytes())))
	{
		return false;
	}
	for (int32 Index = 0; Index < Whole.Sections.Num(); ++Index)
	{
		const int32 FullSize = Whole.Sections[Index].Bytes.Num();
		int32 Opened = 0;
		int32 Silent = 0;
		for (int32 Size = 0; Size < FullSize; ++Size)
		{
			FPieces Changed = Whole;
			Changed.Sections[Index].Bytes.SetNum(Size);
			FText Error;
			const bool bIsOpened = FWorldBuilderDocument::FromBytes(Changed.Close(), Error).IsValid();
			Opened += bIsOpened ? 1 : 0;
			Silent += not bIsOpened && Error.IsEmpty() ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("Lengths below %d at which a cut section %d opens"), FullSize, Whole.Sections[Index].Id), Opened, 0);
		TestEqual(FString::Printf(TEXT("Lengths at which section %d is refused without a reason"), Whole.Sections[Index].Id), Silent, 0);
	}
	return true;
}

/**
 * A file with a number that is none, or one that is far too large, in the light, the fog, the roads, the shots or the rules. One of
 * those makes the whole screen black, sends the camera away for good, or gives a base that never builds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11NumberTest, "RTS.WorldBuilder.Attack11.ImpossibleNumbersAreTamed",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderAttack11NumberTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	constexpr int32 AnyNumber = 0;
	AddExpectedMessagePlain(TEXT("Invalid boolean encountered"), EAutomationExpectedMessageFlags::Contains, AnyNumber);
	ReadImpossibleYesNo();
	const TSharedPtr<FWorldBuilderDocument> Map = MakeFullMap();
	FPieces Whole;
	if (not TestTrue(TEXT("The full map can be taken apart"), Map.IsValid() && Whole.Open(Map->ToBytes())))
	{
		return false;
	}
	constexpr uint32 NoNumber = 0x7FC00000;
	constexpr uint32 Infinity = 0x7F800000;
	constexpr uint32 MinusInfinity = 0xFF800000;
	constexpr uint32 Huge = 0x7E967699;
	const TSet<uint8> WithNumbers = {Id::EnemyAI, Id::PlayerRules, Id::Roads, Id::Shots, Id::LocalFog, Id::Lamps, Id::LightFunction,
		Id::ShotFlights};
	TSet<FString> Found;
	int32 Opened = 0;
	const auto Try = [&](const FPieces& Changed, const FString& Where)
	{
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Changed.Close(), Error);
		Opened += Loaded.IsValid() ? 1 : 0;
		const FString Look = Loaded.IsValid() ? FindImpossibleLook(*Loaded) : FString();
		const FString Problem = Loaded.IsValid() && Look.IsEmpty() ? FindImpossibleRule(*Loaded) : Look;
		if (not Problem.IsEmpty() && not Found.Contains(Problem))
		{
			Found.Add(Problem);
			AddError(FString::Printf(TEXT("A file with an impossible number at %s opens, and %s has it"), *Where, *Problem));
		}
	};
	for (const uint32 Number : {NoNumber, Infinity, MinusInfinity, Huge})
	{
		for (int32 At = 0; At + IntSize <= Whole.Front.Num(); ++At)
		{
			FPieces Changed = Whole;
			FMemory::Memcpy(&Changed.Front[At], &Number, sizeof(Number));
			Try(Changed, FString::Printf(TEXT("byte %d of the light and the objects"), At));
		}
		for (int32 Index = 0; Index < Whole.Sections.Num(); ++Index)
		{
			const int32 Size = WithNumbers.Contains(Whole.Sections[Index].Id) ? Whole.Sections[Index].Bytes.Num() : 0;
			for (int32 At = 0; At + IntSize <= Size; ++At)
			{
				FPieces Changed = Whole;
				FMemory::Memcpy(&Changed.Sections[Index].Bytes[At], &Number, sizeof(Number));
				Try(Changed, FString::Printf(TEXT("byte %d of section %d"), At, Whole.Sections[Index].Id));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("Many of the changed files open; %d did"), Opened), Opened > Whole.Sections.Num());
	return true;
}

/**
 * The ground is most of the work on a map, and most of the file. The deepest and highest places, the finest slopes and the mixed
 * layers must come back, and saving a map again without a change must give the same file, or the ground would creep with each save.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11GroundTest, "RTS.WorldBuilder.Attack11.GroundComesBackFromTheFile",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderAttack11GroundTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	const TSharedPtr<FWorldBuilderDocument> Map = MakeFullMap();
	if (not TestTrue(TEXT("The full map opens"), Map.IsValid()))
	{
		return false;
	}
	ShapeGround(*Map);
	const TArray<uint8> File = Map->ToBytes();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(File, Error);
	if (not TestTrue(TEXT("The map with a ground opens"), Loaded.IsValid()))
	{
		return false;
	}
	const bool bHasSize = Loaded->Terrain.GetVertexCount() == Map->Terrain.GetVertexCount() && Loaded->Terrain.GetLayerNames() == GetLayers();
	if (not TestTrue(TEXT("The ground has its size and its layers"), bHasSize))
	{
		return false;
	}
	float Largest = 0.f;
	for (int32 Index = 0; Index < Map->Terrain.GetHeights().Num(); ++Index)
	{
		Largest = FMath::Max(Largest, FMath::Abs(Map->Terrain.GetHeights()[Index] - Loaded->Terrain.GetHeights()[Index]));
	}
	constexpr float AllowedCm = 0.01f;
	TestTrue(FString::Printf(TEXT("Every height comes back; the largest difference is %.3f cm"), Largest), Largest <= AllowedCm);
	for (int32 Layer = 0; Layer < GetLayers().Num(); ++Layer)
	{
		const bool bIsSame = Map->Terrain.GetWeights(Layer) == Loaded->Terrain.GetWeights(Layer);
		TestTrue(FString::Printf(TEXT("The paint of layer %d comes back"), Layer), bIsSame);
	}
	TestTrue(TEXT("What stands on the ground comes back"), Loaded->Mission == Map->Mission && Loaded->Objects == Map->Objects
		&& Loaded->Roads == Map->Roads && Loaded->Fog == Map->Fog && Loaded->Lamps == Map->Lamps);
	TestTrue(TEXT("Saved again without a change it is the same file"), Loaded->ToBytes() == File);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundOldFileTest, "RTS.WorldBuilder.OwnSound.LegacyBytes",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderOwnSoundOldFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	constexpr int32 VersionAt = sizeof(uint32);
	constexpr int32 LegacyVersion = 4;
	constexpr int32 SoundVersion = 13;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const TArray<uint8> NoSounds = Map->ToBytes();
	TestEqual(TEXT("An empty map still uses its original version"), ReadInt(NoSounds, VersionAt), LegacyVersion);
	AddOwnSound(Map->Mission);
	const TArray<uint8> WithSounds = Map->ToBytes();
	TestEqual(TEXT("A map with imported sound requires version 13"), ReadInt(WithSounds, VersionAt), SoundVersion);
	FPieces Pieces;
	if (not TestTrue(TEXT("The version 13 map has a sound section but no Films"), Pieces.Open(WithSounds)
		&& Pieces.Find(Id::OwnSounds) && not Pieces.Find(Id::Films)))
	{
		return false;
	}
	Pieces.Sections.RemoveAll([](const FSection& Section) { return Section.Id == Id::OwnSounds; });
	FText Error;
	TestFalse(TEXT("Version 13 is damaged if its sound section is missing"), FWorldBuilderDocument::FromBytes(Pieces.Close(), Error).IsValid());
	FMemory::Memcpy(Pieces.Head.GetData() + VersionAt, &LegacyVersion, sizeof(LegacyVersion));
	const TArray<uint8> OldSections = {1, 2, 3, 4, 5, 6, 7, 14, 18, 19, 9, 10, 11, 12, 15, 13, 16, 17};
	TArray<uint8> ActualSections;
	for (const FSection& Section : Pieces.Sections)
	{
		ActualSections.Add(Section.Id);
	}
	TestTrue(TEXT("The same original sections remain in their original order"), ActualSections == OldSections);
	TestTrue(TEXT("The version 4 file has the original sections, compression and checksum, byte for byte"), NoSounds == Pieces.Close(true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnSoundFilmsRequiredTest, "RTS.WorldBuilder.OwnSound.FilmSectionRequirements",
	WorldBuilderAttack11PartsPrivate::Flags)

bool FWorldBuilderOwnSoundFilmsRequiredTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11PartsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Shots.SetNum(WorldBuilderShotLimits::MostShotsBefore + 1);
	FPieces LegacyTimeline;
	FPieces TimelineWithSound;
	const bool bOpen = LegacyTimeline.Open(Map->ToBytes());
	AddOwnSound(Map->Mission);
	if (not TestTrue(TEXT("Both timeline maps have a Films section"), bOpen && LegacyTimeline.Find(Id::Films)
		&& TimelineWithSound.Open(Map->ToBytes()) && TimelineWithSound.Find(Id::Films)))
	{
		return false;
	}
	FText Error;
	for (FPieces* const Pieces : {&LegacyTimeline, &TimelineWithSound})
	{
		Pieces->Sections.RemoveAll([](const FSection& Section) { return Section.Id == Id::Films; });
		TestFalse(TEXT("The timeline shot count is refused when Films is missing"),
			FWorldBuilderDocument::FromBytes(Pieces->Close(), Error).IsValid());
	}
	Map->Mission.Shots.SetNum(1);
	Map->Mission.Shots[0].Seconds = WorldBuilderShotLimits::MaxSeconds;
	FPieces LongShot;
	if (not TestTrue(TEXT("A single long shot also needs Films"), LongShot.Open(Map->ToBytes()) && LongShot.Find(Id::Films)))
	{
		return false;
	}
	LongShot.Sections.RemoveAll([](const FSection& Section) { return Section.Id == Id::Films; });
	TestFalse(TEXT("The long shot is refused when Films is missing"), FWorldBuilderDocument::FromBytes(LongShot.Close(), Error).IsValid());
	return true;
}

#endif
