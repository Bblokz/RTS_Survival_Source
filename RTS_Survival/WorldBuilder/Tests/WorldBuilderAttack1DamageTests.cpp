// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 1: map files that somebody changed or that were cut off. Players share these files, so every one of them must be
// refused or give a map that can be saved and opened again.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack1DamagePrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using EPlace = EWorldBuilderPlaceKind;

	constexpr int32 Seed = 1945;
	constexpr int32 IntSize = static_cast<int32>(sizeof(int32));
	// Size, checksum and packed size of the body.
	constexpr int32 SizesLength = 3 * IntSize;
	// The number of a section and its size.
	constexpr int32 SectionHead = 1 + IntSize;
	constexpr int32 VersionAt = IntSize;
	constexpr int32 NewerVersion = 999;

	int32 ReadInt(const TArray<uint8>& Bytes, const int32 At)
	{
		int32 Value = INDEX_NONE;
		if (At >= 0 && At + IntSize <= Bytes.Num())
		{
			FMemory::Memcpy(&Value, &Bytes[At], sizeof(Value));
		}
		return Value;
	}

	template <typename NumberType>
	void WriteAt(TArray<uint8>& Bytes, const int32 At, const NumberType Value)
	{
		if (At >= 0 && At + static_cast<int32>(sizeof(Value)) <= Bytes.Num())
		{
			FMemory::Memcpy(&Bytes[At], &Value, sizeof(Value));
		}
	}

	template <typename NumberType>
	void Append(TArray<uint8>& Bytes, const NumberType Value)
	{
		Bytes.Append(reinterpret_cast<const uint8*>(&Value), static_cast<int32>(sizeof(Value)));
	}

	/** A map file taken apart: what stands before the sizes of the body, and the body unpacked. */
	struct FOpenFile
	{
		TArray<uint8> Front;
		TArray<uint8> Body;
		uint8 Rules[3] = {0, 0, 0};

		bool Open(const TArray<uint8>& File)
		{
			FWorldBuilderMapHeader Header;
			if (not FWorldBuilderDocument::ReadHeader(File, Header))
			{
				return false;
			}
			Rules[0] = static_cast<uint8>(Header.Type);
			Rules[1] = Header.bIsPlayable ? 1 : 0;
			Rules[2] = Header.bIsFitForLan ? 1 : 0;
			for (int32 At = 0; At + SizesLength < File.Num(); ++At)
			{
				if (ReadInt(File, At + SizesLength - IntSize) == File.Num() - At - SizesLength && Unpack(File, At))
				{
					return true;
				}
			}
			return false;
		}

		TArray<uint8> Close() const
		{
			int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, Body.Num());
			TArray<uint8> Packed;
			Packed.SetNumUninitialized(PackedSize);
			if (not FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedSize, Body.GetData(), Body.Num()))
			{
				return {};
			}
			TArray<uint8> File = Front;
			Append(File, Body.Num());
			Append(File, FCrc::MemCrc32(Body.GetData(), Body.Num(), FCrc::MemCrc32(Rules, static_cast<int32>(sizeof(Rules)))));
			Append(File, PackedSize);
			File.Append(Packed.GetData(), PackedSize);
			return File;
		}

	private:
		bool Unpack(const TArray<uint8>& File, const int32 SizesAt)
		{
			constexpr int32 MostBytes = 1024 * 1024;
			const int32 Size = ReadInt(File, SizesAt);
			if (Size <= 0 || Size > MostBytes)
			{
				return false;
			}
			Front = TArray<uint8>(File.GetData(), SizesAt);
			Body.SetNumUninitialized(Size);
			const int32 PackedAt = SizesAt + SizesLength;
			return FCompression::UncompressMemory(NAME_Zlib, Body.GetData(), Size, &File[PackedAt], File.Num() - PackedAt);
		}
	};

	struct FFileSection
	{
		uint8 Id = 0;
		TArray<uint8> Bytes;
	};

	/** Without a terrain and objects: a layer count, the light (a yes or no and four numbers) and an object count come first. */
	constexpr int32 SectionsAt = 7 * IntSize;

	/** @return The sections of a body without terrain and objects; empty when it is not built like that. */
	TArray<FFileSection> ListSections(const TArray<uint8>& Body)
	{
		TArray<FFileSection> Sections;
		const int32 Count = ReadInt(Body, SectionsAt);
		int32 At = SectionsAt + IntSize;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Size = ReadInt(Body, At + 1);
			if (Size < 0 || At + SectionHead + Size > Body.Num())
			{
				return {};
			}
			FFileSection& Section = Sections.AddDefaulted_GetRef();
			Section.Id = Body[At];
			Section.Bytes = TArray<uint8>(Body.GetData() + At + SectionHead, Size);
			At += SectionHead + Size;
		}
		return At == Body.Num() ? Sections : TArray<FFileSection>();
	}

	void PutSections(TArray<uint8>& Body, const TArray<FFileSection>& Sections)
	{
		Body.SetNum(SectionsAt);
		Append(Body, Sections.Num());
		for (const FFileSection& Section : Sections)
		{
			Body.Add(Section.Id);
			Append(Body, Section.Bytes.Num());
			Body.Append(Section.Bytes);
		}
	}

	/** Without a terrain, so that a file is small and thousands can be tried. */
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		Map->Header.Starts.AddDefaulted();
		return Map;
	}

	FWorldBuilderStatement MakeRepeatedGift(const int32 Steps)
	{
		FWorldBuilderStatement Gift = WorldBuilderStatements::Make(EKind::GiveResource);
		FWorldBuilderNumberStep Step;
		Step.Field = EField::Amount;
		Step.Source = WorldBuilderStatements::Make(EKind::RandomNumber);
		Gift.Numbers.Init(Step, Steps);
		return Gift;
	}

	void AddThings(FWorldBuilderDocument& Map)
	{
		constexpr int32 ObjectCount = 4;
		for (int32 Index = 0; Index < ObjectCount; ++Index)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = TEXT("Test");
			Object.Pitch = static_cast<float>(Index);
			Map.AddObject(Object);
		}
		FWorldBuilderPoint& Region = Map.Mission.Points.AddDefaulted_GetRef();
		Region.Key = Map.TakeKey();
		Region.Name = TEXT("Mill");
		Region.Shape = EWorldBuilderRegionShape::Circle;
		for (const EWorldBuilderGroupType Type : {EWorldBuilderGroupType::Guard, EWorldBuilderGroupType::Patrol})
		{
			FWorldBuilderGroup Force;
			Force.Type = Type;
			Force.Units = {{FName(TEXT("Test")), 3}};
			Force.Route.SetNum(2);
			Map.AddGroup(Force);
		}
		FWorldBuilderRoad& Road = Map.Roads.AddDefaulted_GetRef();
		Road.Key = Map.TakeKey();
		Road.Points = {FVector2D::ZeroVector, FVector2D(1000.0, 1000.0)};
		Map.Fog.AddDefaulted_GetRef().Key = Map.TakeKey();
		Map.Lamps.AddDefaulted_GetRef().Key = Map.TakeKey();
		Map.Lamps[0].bIsOffAtStart = true;
		Map.Mission.Shots.SetNum(2);
		Map.Mission.Shots[1].Flight = 1;
	}

	/** @return A map with something in every section, whose triggers have blocks, places and calculated numbers. */
	TSharedRef<FWorldBuilderDocument> MakeFullMap()
	{
		using namespace WorldBuilderTriggerTestParts;
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		AddThings(*Map);
		FWorldBuilderMission& Mission = Map->Mission;
		FWorldBuilderObjective& Objective = Mission.Objectives.AddDefaulted_GetRef();
		Objective.Title = TEXT("Hold out");
		Objective.Targets = {Map->Objects[0].Key, Mission.Groups[0].Key};
		Mission.Objectives.AddDefaulted_GetRef().Kind = EWorldBuilderObjectiveKind::ByTrigger;
		for (int32 Type = 0; Type < static_cast<int32>(EWorldBuilderVariableType::Count); ++Type)
		{
			Mission.Variables.Add({Type + 1, FString::Printf(TEXT("Value %d"), Type), static_cast<EWorldBuilderVariableType>(Type)});
		}
		TArray<FWorldBuilderStatement> Actions = WorldBuilderBlocks::MakeEmpty(EKind::IfBlock);
		Actions.Insert(MakeStatement(EKind::TargetIsAlive, Map->Objects[1].Key), 1);
		Actions.Append(WorldBuilderBlocks::MakeEmpty(EKind::RepeatForUnits));
		Actions.Add(MakeRepeatedGift(2));
		Actions.Add(MakeMessage(TEXT("Hold the bridge")));
		for (int32 Place = 0; Place < static_cast<int32>(EPlace::Count); ++Place)
		{
			Actions.Add_GetRef(MakeStatement(EKind::CreateUnits, Mission.Points[0].Key)).Place.Kind = static_cast<EPlace>(Place);
		}
		Mission.TriggerFolders = {{1, TEXT("Town")}};
		Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::AnyLost), MakeStatement(EKind::TimerEnds, 6)}, Actions),
			MakeTrigger(2, {MakeStatement(EKind::TriggerRan, 1)}, {MakeStatement(EKind::RunTrigger, 1), MakeStatement(EKind::RunTrigger, 2)}),
			MakeTrigger(3, {}, {})};
		Mission.Triggers[0].MaxRuns = 5;
		Mission.Triggers[0].FolderId = 1;
		Mission.Triggers[2].bIsForObjective = true;
		Mission.Triggers[2].Objective = 1;
		Mission.Triggers[2].Complete.Conditions = {MakeStatement(EKind::TriggerHasRun, 1)};
		return Map;
	}

	TSharedPtr<FWorldBuilderDocument> Load(const TArray<uint8>& File)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(File, Error);
	}

	/** @return What is wrong with a map that was read from a damaged file; empty when it is a possible map. */
	FString FindProblem(const FWorldBuilderDocument& Map)
	{
		const auto GetIsReal = [](const FVector2D& Place) { return FMath::IsFinite(Place.X) && FMath::IsFinite(Place.Y); };
		bool bIsReal = not Map.Header.Starts.ContainsByPredicate([&](const FWorldBuilderStart& Start)
		{
			return not GetIsReal(Start.Position) || not FMath::IsFinite(Start.Yaw);
		});
		for (const FWorldBuilderObject& Object : Map.Objects)
		{
			bIsReal &= GetIsReal(Object.Position) && FMath::IsFinite(Object.LiftCm + Object.Yaw + Object.Pitch + Object.Roll)
				&& not Object.Stretch.ContainsNaN() && Object.Scale > 0.f;
		}
		for (const FWorldBuilderGroup& Group : Map.Mission.Groups)
		{
			bIsReal &= GetIsReal(Group.Position) && FMath::IsFinite(Group.Yaw + Group.FirstMinutes + Group.IntervalMinutes);
		}
		for (const FWorldBuilderPoint& Point : Map.Mission.Points)
		{
			bIsReal &= GetIsReal(Point.Position) && GetIsReal(Point.HalfSize);
		}
		for (const FWorldBuilderLamp& Lamp : Map.Lamps)
		{
			const FWorldBuilderLampLook& Look = Lamp.Look;
			bIsReal &= GetIsReal(Lamp.Position)
				&& FMath::IsFinite(Lamp.Yaw + Look.Brightness + Look.RadiusCm + Look.HeightCm + Look.Tilt + Look.Cone);
		}
		if (not bIsReal)
		{
			return TEXT("it has a place, size or time that is no number");
		}
		TSet<int32> Ids;
		for (const FWorldBuilderTrigger& Trigger : Map.Mission.Triggers)
		{
			Ids.Add(Trigger.Id);
			if (not WorldBuilderBlocks::GetIsRight(Trigger.Actions) || not FMath::IsFinite(Trigger.PauseSeconds))
			{
				return TEXT("a trigger has a broken block or a pause that is no number");
			}
		}
		return Ids.Num() == Map.Mission.Triggers.Num() ? FString() : FString(TEXT("two triggers have the same number"));
	}

	/** @return Why the map cannot be saved and opened like any other; empty when it can. */
	FString FindSaveProblem(const FWorldBuilderDocument& Map)
	{
		// The first save may still clear up what the damage left, such as the name of a thing that is not there.
		const TSharedPtr<FWorldBuilderDocument> Second = Load(Map.ToBytes());
		if (not Second.IsValid())
		{
			return TEXT("it opens, but once it is saved it does not open any more");
		}
		const TArray<uint8> SecondFile = Second->ToBytes();
		const TSharedPtr<FWorldBuilderDocument> Third = Load(SecondFile);
		if (not Third.IsValid())
		{
			return TEXT("it opens and saves, but after the second save it does not open any more");
		}
		const bool bHasAll = Third->Objects.Num() == Map.Objects.Num() && Third->Mission.Triggers.Num() == Map.Mission.Triggers.Num()
			&& Third->Mission.Groups.Num() == Map.Mission.Groups.Num() && Third->Mission.Variables.Num() == Map.Mission.Variables.Num();
		if (not bHasAll)
		{
			return TEXT("saving loses objects, forces, triggers or variables");
		}
		return Third->ToBytes() == SecondFile ? FString() : FString(TEXT("it changes again each time it is saved"));
	}

	/** Writes nonsense somewhere: one byte, or a number that is as large, small or strange as it gets. */
	void Damage(TArray<uint8>& Bytes, FRandomStream& Random)
	{
		constexpr uint32 NoNumber = 0x7FC00000;
		constexpr uint32 Infinity = 0x7F800000;
		const uint32 Numbers[] = {0u, 1u, MAX_uint32, static_cast<uint32>(MAX_int32), 0x80000000u, NoNumber, Infinity};
		if (Random.RandRange(0, 1) == 0)
		{
			Bytes[Random.RandRange(0, Bytes.Num() - 1)] = static_cast<uint8>(Random.RandRange(0, MAX_uint8));
			return;
		}
		const int32 Which = Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Numbers)) - 1);
		WriteAt(Bytes, Random.RandRange(0, Bytes.Num() - IntSize), Numbers[Which]);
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
}

/** @brief Whatever stands in a file with a right checksum: it is refused, or the map in it is possible and can be saved and opened. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1BodyTest, "RTS.WorldBuilder.Attack1.ChangedFileIsRefusedOrWhole",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1BodyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	constexpr int32 AnyNumber = 0;
	AddExpectedMessagePlain(TEXT("Invalid boolean encountered"), EAutomationExpectedMessageFlags::Contains, AnyNumber);
	ReadImpossibleYesNo();
	const TSharedPtr<FWorldBuilderDocument> Map = Load(MakeFullMap()->ToBytes());
	FOpenFile File;
	if (not TestTrue(TEXT("The whole map opens and its file can be taken apart"), Map.IsValid() && File.Open(Map->ToBytes())))
	{
		return false;
	}
	const TSharedPtr<FWorldBuilderDocument> Same = Load(File.Close());
	const bool bIsSame = Same.IsValid() && Same->Mission == Map->Mission && Same->Objects == Map->Objects;
	TestTrue(TEXT("Taken apart and put together again it is the same map"), bIsSame);

	constexpr int32 Tries = 3000;
	constexpr int32 MostChanges = 3;
	constexpr int32 MostReports = 6;
	FRandomStream Random(Seed);
	TSet<FString> Problems;
	int32 Opened = 0;
	for (int32 Try = 0; Try < Tries && Problems.Num() < MostReports; ++Try)
	{
		FOpenFile Changed = File;
		for (int32 Left = Random.RandRange(1, MostChanges); Left > 0; --Left)
		{
			Damage(Changed.Body, Random);
		}
		const TSharedPtr<FWorldBuilderDocument> Loaded = Load(Changed.Close());
		Opened += Loaded.IsValid() ? 1 : 0;
		const FString Problem = Loaded.IsValid() ? FindProblem(*Loaded) : FString();
		const FString SaveProblem = Loaded.IsValid() && Problem.IsEmpty() ? FindSaveProblem(*Loaded) : Problem;
		if (not SaveProblem.IsEmpty() && not Problems.Contains(SaveProblem))
		{
			Problems.Add(SaveProblem);
			AddError(FString::Printf(TEXT("Try %d: a map from a changed file is opened although %s"), Try, *SaveProblem));
		}
	}
	TestTrue(FString::Printf(TEXT("Some changed files open and some do not; %d of %d opened"), Opened, Tries), Opened > 0 && Opened < Tries);
	return true;
}

/** @brief A file that was cut off anywhere, by a full disk or a broken download, is refused with a reason. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1CutTest, "RTS.WorldBuilder.Attack1.CutFileIsRefused",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1CutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	const TArray<uint8> File = MakeFullMap()->ToBytes();
	TestTrue(TEXT("The whole file opens"), Load(File).IsValid());
	int32 Opened = 0;
	int32 Silent = 0;
	for (int32 Length = 0; Length < File.Num(); ++Length)
	{
		FText Error;
		const bool bIsOpened = FWorldBuilderDocument::FromBytes(TArray<uint8>(File.GetData(), Length), Error).IsValid();
		Opened += bIsOpened ? 1 : 0;
		Silent += not bIsOpened && Error.IsEmpty() ? 1 : 0;
	}
	TestEqual(TEXT("No file that was cut off opens"), Opened, 0);
	TestEqual(TEXT("The player is always told why"), Silent, 0);
	return true;
}

/** @brief The reason for refusing a file must be true: a version from before the first one is not a newer game. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1ReasonTest, "RTS.WorldBuilder.Attack1.OldVersionIsNotCalledNewer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1ReasonTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	const auto GetReason = [](const int32 Version)
	{
		TArray<uint8> File = MakeMap()->ToBytes();
		WriteAt(File, VersionAt, Version);
		FText Error;
		const bool bIsOpened = FWorldBuilderDocument::FromBytes(File, Error).IsValid();
		return bIsOpened ? FString(TEXT("opened")) : Error.ToString();
	};
	const FString Newer = GetReason(NewerVersion);
	for (const int32 Version : {2, 0, -5})
	{
		TestNotEqual(FString::Printf(TEXT("A file with version %d is refused with another reason than one of a newer game"), Version),
		             GetReason(Version), Newer);
	}
	return true;
}

/** @brief A file with its sections in another order is refused, or read right; the variables may not silently leave the triggers. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OrderTest, "RTS.WorldBuilder.Attack1.VariablesBehindTriggers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	using namespace WorldBuilderTriggerTestParts;
	constexpr uint8 VariablesSection = 20;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Mission.Variables = {{1, TEXT("Points"), EWorldBuilderVariableType::Number, 3}};
	Map->Mission.Triggers = {MakeTrigger(1, {}, {MakeStatement(EKind::SetVariable, 1)})};
	FOpenFile File;
	TArray<FFileSection> Sections;
	if (File.Open(Map->ToBytes()))
	{
		Sections = ListSections(File.Body);
	}
	const int32 Variables = Sections.IndexOfByPredicate([](const FFileSection& Section) { return Section.Id == VariablesSection; });
	if (not TestTrue(TEXT("The file has a section with variables"), Variables != INDEX_NONE))
	{
		return false;
	}
	PutSections(File.Body, Sections);
	const TSharedPtr<FWorldBuilderDocument> Same = Load(File.Close());
	TestTrue(TEXT("With the sections in their own order it opens as it was"), Same.IsValid() && Same->Mission.Triggers == Map->Mission.Triggers);

	const FFileSection Moved = Sections[Variables];
	Sections.RemoveAt(Variables);
	Sections.Add(Moved);
	PutSections(File.Body, Sections);
	const TSharedPtr<FWorldBuilderDocument> Loaded = Load(File.Close());
	const bool bIsRight = not Loaded.IsValid() || Loaded->Mission.Triggers == Map->Mission.Triggers;
	TestTrue(TEXT("With the variables behind the triggers the file is refused, or \"Set Points\" is still about Points"), bIsRight);
	return true;
}

/** @brief "Either side" is only for lines about one unit; the editor never offers it for the side of any other line. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1SideTest, "RTS.WorldBuilder.Attack1.FileCannotGiveToEitherSide",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1SideTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		const bool bIsLine = Info.Role != ERole::Number && not WorldBuilderBlocks::GetIsMark(Info.Kind);
		if (not bIsLine || not Info.FindField(EField::Side))
		{
			continue;
		}
		FWorldBuilderStatement Line = WorldBuilderStatements::Make(Info.Kind);
		Line.Side = EWorldBuilderTriggerSide::Everybody;
		TArray<FWorldBuilderStatement> Lines = {Line};
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::SerializeStatements(Writer, Lines, Info.Role);
		FMemoryReader Reader(Bytes);
		TArray<FWorldBuilderStatement> Loaded;
		WorldBuilderTriggerFile::SerializeStatements(Reader, Loaded, Info.Role);
		const bool bIsKept = not Reader.IsError() && Loaded.Num() == 1 && Loaded[0].Side == EWorldBuilderTriggerSide::Everybody;
		TestFalse(FString::Printf(TEXT("A file gives \"%s\" the side \"either side\", which the editor does not have for it"),
		                          *Info.Name.ToString()), bIsKept);
	}
	return true;
}

/** @brief The list of maps reads only the header; it may not offer a map that is not playable once it is opened. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1PlayableTest, "RTS.WorldBuilder.Attack1.ListAndMapAgreeOnPlayable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1PlayableTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Header.bIsPlayable = true;
	for (const bool bHasBase : {false, true})
	{
		Map->Mission.EnemyAI.bHasBase = bHasBase;
		const TArray<uint8> File = Map->ToBytes();
		FWorldBuilderMapHeader Header;
		const bool bIsRead = FWorldBuilderDocument::ReadHeader(File, Header);
		const TSharedPtr<FWorldBuilderDocument> Loaded = Load(File);
		if (TestTrue(TEXT("The map opens"), bIsRead && Loaded.IsValid()))
		{
			TestEqual(FString::Printf(TEXT("The list of maps says the same as the opened map; one start position, enemy base: %s"),
			                          bHasBase ? TEXT("yes") : TEXT("no")), Header.bIsPlayable, Loaded->Header.bIsPlayable);
		}
	}
	return true;
}

/** @brief A name with an end-of-text sign in it is shown as less than it holds, and loses the rest at the next save. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1ZeroSignTest, "RTS.WorldBuilder.Attack1.TextWithZeroSign",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1ZeroSignTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	TArray<uint8> Bytes;
	const uint8 Letters[] = {'A', 'B', 0, 'C', 'D'};
	Append(Bytes, static_cast<int32>(sizeof(Letters)));
	Bytes.Append(Letters, static_cast<int32>(sizeof(Letters)));
	FMemoryReader Reader(Bytes);
	FString Text;
	WorldBuilderTriggerFile::SerializeText(Reader, Text, WorldBuilderTriggerLimits::MaxNameLength);
	TestEqual(FString::Printf(TEXT("A loaded text is as long as what the game shows of it (\"%s\")"), *Text), Text.Len(), FCString::Strlen(*Text));
	return true;
}

/** @brief A line may not keep the memory for hundreds of steps that a file claims and that it cannot have. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1StepsTest, "RTS.WorldBuilder.Attack1.TooManyStepsKeepNoMemory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1StepsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1DamagePrivate;
	// As many as the reader lets through for one line.
	constexpr int32 ClaimedSteps = WorldBuilderNumbers::MaxSteps * static_cast<int32>(EField::Count);
	constexpr int32 FairSteps = 4 * WorldBuilderNumbers::MaxSteps;
	TArray<FWorldBuilderStatement> Lines = {MakeRepeatedGift(ClaimedSteps)};
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	WorldBuilderTriggerFile::SerializeStatements(Writer, Lines, ERole::Action);
	FMemoryReader Reader(Bytes);
	TArray<FWorldBuilderStatement> Loaded;
	WorldBuilderTriggerFile::SerializeStatements(Reader, Loaded, ERole::Action);
	if (Reader.IsError() || Loaded.Num() != 1)
	{
		// Refusing such a file is right as well.
		return true;
	}
	TestTrue(FString::Printf(TEXT("A number has at most %d steps, not %d"), WorldBuilderNumbers::MaxSteps, Loaded[0].Numbers.Num()),
	         Loaded[0].Numbers.Num() <= WorldBuilderNumbers::MaxSteps);
	const int64 Kept = static_cast<int64>(Loaded[0].Numbers.GetAllocatedSize());
	const int64 Fair = static_cast<int64>(FairSteps) * static_cast<int64>(sizeof(FWorldBuilderNumberStep));
	TestTrue(FString::Printf(TEXT("%d bytes of a file make one line hold %lld bytes of memory; for its %d steps %lld are plenty"), Bytes.Num(), Kept,
	                         Loaded[0].Numbers.Num(), Fair), Kept <= Fair);
	return true;
}

#endif
