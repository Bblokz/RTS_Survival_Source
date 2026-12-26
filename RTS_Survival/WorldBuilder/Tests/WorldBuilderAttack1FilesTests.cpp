// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 1: honest maps must come back from their file exactly as they were, and an older game must be told when it cannot
// read one.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack1FilesPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using FLineList = TArray<FWorldBuilderStatement>;

	constexpr int32 Seed = 1945;
	constexpr int32 RegionKey = 11;
	constexpr int32 ForceKey = 12;

	/** @return A mission with a region, a force, two objectives and a variable of each type, whose id is its type and one. */
	FWorldBuilderMission MakeMission()
	{
		FWorldBuilderMission Mission;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = RegionKey;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(WorldBuilderMissionLimits::NewRegionCm, WorldBuilderMissionLimits::NewRegionCm);
		Mission.Groups.AddDefaulted_GetRef().Key = ForceKey;
		Mission.Objectives.SetNum(2);
		for (int32 Type = 0; Type < static_cast<int32>(EWorldBuilderVariableType::Count); ++Type)
		{
			FWorldBuilderVariable& Variable = Mission.Variables.AddDefaulted_GetRef();
			Variable.Id = Type + 1;
			Variable.Name = FString::Printf(TEXT("Attack %d"), Variable.Id);
			Variable.Type = static_cast<EWorldBuilderVariableType>(Type);
		}
		return Mission;
	}

	int32 FindVariableFor(const EField Field)
	{
		constexpr int32 Types = static_cast<int32>(EWorldBuilderVariableType::Count);
		int32 Type = 0;
		while (Type < Types && not WorldBuilderVariables::GetFits(Field, static_cast<EWorldBuilderVariableType>(Type)))
		{
			++Type;
		}
		return Type + 1;
	}

	/** @return Words with letters, signs and lines that a text can really have; no halves of a pair. */
	FString MakeWords(FRandomStream& Random, const int32 MaxLength)
	{
		constexpr uint16 Signs[] = {'a', 'Z', '0', ' ', '[', ']', '{', '}', '|', '%', '"', '\n', 0x00E9, 0x0416, 0x4E2D};
		FString Words;
		for (int32 Left = Random.RandRange(0, MaxLength); Left > 0; --Left)
		{
			Words.AppendChar(static_cast<TCHAR>(Signs[Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Signs)) - 1)]));
		}
		return Words;
	}

	void FillField(FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info, FRandomStream& Random)
	{
		switch (WorldBuilderFields::GetType(Info.Field))
		{
		case EWorldBuilderFieldType::Number:
			Statement.SetNumber(Info.Field, Random.FRandRange(Info.Min, Info.Max));
			break;
		case EWorldBuilderFieldType::Choice:
			Statement.SetChoice(Info.Field, static_cast<uint8>(Random.RandRange(0, WorldBuilderFields::GetChoiceCount(Info.Field) - 1)));
			break;
		case EWorldBuilderFieldType::Text:
			Statement.EditText(Info.Field) = MakeWords(Random, WorldBuilderStatements::GetMaxTextLength(Statement.Kind, Info.Field));
			break;
		case EWorldBuilderFieldType::Unit:
			Statement.EditUnit(Info.Field) = FName(TEXT("test_unit"));
			break;
		case EWorldBuilderFieldType::Owners:
			Statement.Bases = static_cast<uint8>(Random.RandRange(1, WorldBuilderFields::EveryOwner));
			break;
		default:
			break;
		}
	}

	int32 PickKey(const EField Field, const int32 Key, FRandomStream& Random)
	{
		if (Field == EField::Event)
		{
			return Key;
		}
		if (WorldBuilderFields::GetIsVariable(Field))
		{
			return FindVariableFor(Field);
		}
		if (Field == EField::Film)
		{
			return Random.RandRange(1, WorldBuilderShotLimits::MaxFlight);
		}
		if (Field == EField::Objective || Field == EField::Trigger)
		{
			return 1;
		}
		return WorldBuilderFields::GetIsPlace(Field) || WorldBuilderFields::GetIsRegion(Field) ? RegionKey : ForceKey;
	}

	/** Gives every field that the statement shows a random value; what one choice brings along is filled after it. */
	void FillStatement(FWorldBuilderStatement& Statement, FRandomStream& Random)
	{
		if (WorldBuilderStatements::GetHasPlace(Statement.Kind))
		{
			Statement.SetChoice(EField::PlaceKind, static_cast<uint8>(Random.RandRange(0, static_cast<int32>(EWorldBuilderPlaceKind::Count) - 1)));
		}
		TSet<EField> Done = {EField::PlaceKind};
		const FWorldBuilderFieldInfo* Next = nullptr;
		do
		{
			Next = nullptr;
			WorldBuilderStatements::ForEachField(Statement, [&Next, &Done](const FWorldBuilderFieldInfo& Info)
			{
				Next = not Next && not Done.Contains(Info.Field) ? &Info : Next;
			});
			if (Next)
			{
				Done.Add(Next->Field);
				FillField(Statement, *Next, Random);
			}
		}
		while (Next);
		WorldBuilderStatements::KeepWithinLimits(Statement);
		WorldBuilderStatements::ForEachKey(Statement, [&Random](const EField Field, int32& Key) { Key = PickKey(Field, Key, Random); });
	}

	/** @return The kinds that can stand by themselves in a list for the role. */
	TArray<EKind> ListKinds(const ERole Role)
	{
		TArray<EKind> Kinds;
		for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
		{
			const bool bNeedsLoop = Info.Kind == EKind::LeaveLoop || Info.Kind == EKind::NextRound;
			if (Info.Role == Role && not bNeedsLoop && not WorldBuilderBlocks::GetIsInnerMark(Info.Kind))
			{
				Kinds.Add(Info.Kind);
			}
		}
		return Kinds;
	}

	FWorldBuilderStatement MakeRandom(const ERole Role, FRandomStream& Random)
	{
		const TArray<EKind> Kinds = ListKinds(Role);
		FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Kinds[Random.RandRange(0, Kinds.Num() - 1)]);
		FillStatement(Statement, Random);
		return Statement;
	}

	/** Lets some numbers be calculated, and gives an action something to take instead. */
	void AddExtras(FWorldBuilderStatement& Statement, FRandomStream& Random)
	{
		TArray<EField> Numbers;
		WorldBuilderStatements::ForEachField(Statement, [&Numbers, &Statement](const FWorldBuilderFieldInfo& Info)
		{
			if (WorldBuilderNumbers::GetCanCalculate(Statement.Kind, Info.Field))
			{
				Numbers.Add(Info.Field);
			}
		});
		for (const EField Field : Numbers)
		{
			for (int32 Left = Random.RandRange(0, 2); Left > 0; --Left)
			{
				const auto Operation = static_cast<EWorldBuilderOperation>(Random.RandRange(0, static_cast<int32>(EWorldBuilderOperation::Count) - 1));
				WorldBuilderNumbers::Add(Statement, Field, {Field, Operation, MakeRandom(ERole::Number, Random)});
			}
		}
		const auto GetCan = [&Statement](const EField Field) { return WorldBuilderStatements::GetCanHaveExtra(Statement.Kind, Field); };
		Statement.ElseText = GetCan(EField::ElseText) ? MakeWords(Random, WorldBuilderTriggerLimits::MaxNameLength) : FString();
		Statement.ElsePlaceKey = GetCan(EField::ElsePlace) ? RegionKey : INDEX_NONE;
		Statement.ElseTargetKey = GetCan(EField::ElseTarget) || GetCan(EField::ElseAttackers) ? ForceKey : INDEX_NONE;
	}

	/** @return One random line, or a whole block with lines in it. */
	FLineList MakeAction(FRandomStream& Random, const int32 Depth)
	{
		constexpr int32 MostInside = 3;
		FWorldBuilderStatement Line = MakeRandom(ERole::Action, Random);
		AddExtras(Line, Random);
		Line.bIsEnabled = Random.RandRange(0, 3) > 0;
		if (not WorldBuilderBlocks::GetIsOpener(Line.Kind))
		{
			return {Line};
		}
		FLineList Block = WorldBuilderBlocks::MakeEmpty(Line.Kind);
		Block[0] = Line;
		const bool bHasActions = Line.Kind != EKind::WaitUntil && Depth + 1 < WorldBuilderBlocks::MaxDepth;
		for (int32 Left = bHasActions ? Random.RandRange(0, MostInside) : 0; Left > 0; --Left)
		{
			Block.Insert(MakeAction(Random, Depth + 1), Block.Num() - 1);
		}
		if (WorldBuilderBlocks::GetHasConditions(Line.Kind))
		{
			Block.Insert(MakeRandom(ERole::Condition, Random), 1);
		}
		return Block;
	}

	FWorldBuilderTrigger MakeRandomTrigger(const int32 Id, FRandomStream& Random)
	{
		constexpr int32 MostLines = 4;
		constexpr int32 MostRuns = 4;
		constexpr int32 Tries = 14;
		FWorldBuilderTrigger Trigger;
		Trigger.Id = Id;
		Trigger.Name = MakeWords(Random, WorldBuilderTriggerLimits::MaxNameLength);
		Trigger.Comment = MakeWords(Random, WorldBuilderTriggerLimits::MaxCommentLength);
		Trigger.MaxRuns = Random.RandRange(0, MostRuns);
		Trigger.PauseSeconds = Random.FRandRange(WorldBuilderTriggerLimits::MinPauseSeconds, WorldBuilderTriggerLimits::MaxPauseSeconds);
		Trigger.bNeedsAllConditions = Random.RandRange(0, 1) == 1;
		for (int32 Left = Random.RandRange(0, MostLines); Left > 0; --Left)
		{
			Trigger.Events.Add(MakeRandom(ERole::Event, Random));
			AddExtras(Trigger.Events.Last(), Random);
			Trigger.Conditions.Add(MakeRandom(ERole::Condition, Random));
			AddExtras(Trigger.Conditions.Last(), Random);
			Trigger.Conditions.Last().bIsNegated = Random.RandRange(0, 1) == 1;
		}
		for (int32 Try = 0; Try < Tries; ++Try)
		{
			const FLineList Lines = MakeAction(Random, 0);
			if (Trigger.Actions.Num() + Lines.Num() <= WorldBuilderTriggerLimits::MaxActions)
			{
				Trigger.Actions.Append(Lines);
			}
		}
		WorldBuilderOwnIds::Give(Trigger);
		return Trigger;
	}

	TArray<uint8> Write(FWorldBuilderMission& Mission)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::Serialize(Writer, Mission);
		return Bytes;
	}

	bool Read(const TArray<uint8>& Bytes, FWorldBuilderMission& OutMission)
	{
		OutMission = MakeMission();
		FMemoryReader Reader(Bytes);
		WorldBuilderTriggerFile::Serialize(Reader, OutMission);
		return not Reader.IsError() && Reader.AtEnd();
	}

	/** @return The names of the lines that are different in two triggers; empty when all are the same. */
	FString ListChanged(const FWorldBuilderTrigger& Before, const FWorldBuilderTrigger& After)
	{
		FString Changed;
		for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
		{
			const FLineList& Lines = Before.GetStatements(List.Role, List.Part);
			const FLineList& Others = After.GetStatements(List.Role, List.Part);
			Changed += Lines.Num() == Others.Num() ? FString() : FString(TEXT("another number of lines; "));
			for (int32 Line = 0; Line < FMath::Min(Lines.Num(), Others.Num()); ++Line)
			{
				Changed += Others[Line] == Lines[Line] ? FString() : WorldBuilderStatements::Get(Lines[Line].Kind).Name.ToString() + TEXT("; ");
			}
		}
		return Changed;
	}

	/** @return The version of the game that a file asks for. */
	int32 ReadVersion(const TArray<uint8>& File)
	{
		int32 Version = INDEX_NONE;
		if (File.Num() >= static_cast<int32>(sizeof(uint32) + sizeof(Version)))
		{
			FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		}
		return Version;
	}

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		return Map;
	}

	/** @return A trigger with this kind of statement and what it cannot do without. */
	FWorldBuilderTrigger MakeTriggerWith(const FWorldBuilderStatementInfo& Info)
	{
		const FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Info.Kind);
		FWorldBuilderTrigger Trigger = WorldBuilderTriggerTestParts::MakeTrigger(1, {}, {});
		if (Info.Role == ERole::Number)
		{
			FWorldBuilderStatement Gift = WorldBuilderStatements::Make(EKind::GiveResource);
			WorldBuilderNumbers::Add(Gift, EField::Amount, {EField::Amount, EWorldBuilderOperation::Plus, Statement});
			Trigger.Actions = {Gift};
			return Trigger;
		}
		if (Info.Kind == EKind::LeaveLoop || Info.Kind == EKind::NextRound)
		{
			Trigger.Actions = WorldBuilderBlocks::MakeEmpty(EKind::RepeatForever);
			Trigger.Actions.Insert(Statement, 1);
			return Trigger;
		}
		Trigger.GetStatements(Info.Role) = WorldBuilderBlocks::GetIsOpener(Info.Kind) ? WorldBuilderBlocks::MakeEmpty(Info.Kind) : FLineList{Statement};
		return Trigger;
	}

	/** Lets a line name the object or the region in every field that can. */
	void NameOnly(FWorldBuilderStatement& Line, const int32 Object, const int32 Region)
	{
		Line.ElsePlaceKey = WorldBuilderStatements::GetCanHaveExtra(Line.Kind, EField::ElsePlace) ? Region : INDEX_NONE;
		Line.ElseTargetKey = WorldBuilderStatements::GetCanHaveExtra(Line.Kind, EField::ElseTarget) ? Object : INDEX_NONE;
		WorldBuilderStatements::ForEachKey(Line, [Object, Region](const EField Field, int32& Key)
		{
			const bool bIsPoint = WorldBuilderFields::GetIsPlace(Field) || WorldBuilderFields::GetIsRegion(Field);
			Key = WorldBuilderFields::GetIsMapKey(Field) ? (bIsPoint ? Region : Object) : Key;
		});
	}

	/** Adds a trigger for every kind of line and every way that it can find its place, which all name the same two things. */
	void AddEveryUse(FWorldBuilderMission& Mission, const int32 Object, const int32 Region)
	{
		for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
		{
			const bool bIsMark = WorldBuilderBlocks::GetIsInnerMark(Info.Kind);
			const int32 Ways = WorldBuilderStatements::GetHasPlace(Info.Kind) ? static_cast<int32>(EWorldBuilderPlaceKind::Count) : 1;
			for (int32 Way = 0; Way < Ways && not bIsMark; ++Way)
			{
				FWorldBuilderTrigger Trigger = MakeTriggerWith(Info);
				Trigger.Id = Mission.Triggers.Num() + 1;
				Trigger.ForEachStatement([Object, Region, Way](FWorldBuilderStatement& Line)
				{
					Line.Place.Kind = static_cast<EWorldBuilderPlaceKind>(Way);
					NameOnly(Line, Object, Region);
				});
				Mission.Triggers.Add(Trigger);
			}
		}
	}

	/** @return Whether a text has one half of a sign that needs two characters, which no file can hold. */
	bool GetHasHalfSign(const FString& Text)
	{
		constexpr uint32 FirstHigh = 0xD800;
		constexpr uint32 FirstLow = 0xDC00;
		constexpr uint32 LastLow = 0xDFFF;
		for (int32 At = 0; At < Text.Len(); ++At)
		{
			const uint32 Sign = static_cast<uint32>(Text[At]);
			if (Sign < FirstHigh || Sign > LastLow)
			{
				continue;
			}
			const uint32 Next = At + 1 < Text.Len() ? static_cast<uint32>(Text[At + 1]) : 0;
			if (Sign >= FirstLow || Next < FirstLow || Next > LastLow)
			{
				return true;
			}
			++At;
		}
		return false;
	}

	/** @return Letters and then one emoji, of which the first half is the last character that fits. */
	FString MakeWordsWithEmojiAt(const int32 MaxLength)
	{
		FString Words = FString::ChrN(MaxLength - 1, TEXT('a'));
		Words.AppendChar(static_cast<TCHAR>(0xD83D));
		Words.AppendChar(static_cast<TCHAR>(0xDE80));
		return Words;
	}
}

/** @brief Random triggers with every kind of line, way to find a place, calculated number and block come back the same. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1RandomTriggersTest, "RTS.WorldBuilder.Attack1.RandomTriggersComeBack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1RandomTriggersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1FilesPrivate;
	constexpr int32 Rounds = 25;
	constexpr int32 TriggersEach = 8;
	constexpr int32 MostReports = 5;
	FRandomStream Random(Seed);
	int32 Reports = 0;
	for (int32 Round = 0; Round < Rounds && Reports < MostReports; ++Round)
	{
		FWorldBuilderMission Mission = MakeMission();
		for (int32 Id = 1; Id <= TriggersEach; ++Id)
		{
			Mission.Triggers.Add(MakeRandomTrigger(Id, Random));
		}
		const TArray<uint8> File = Write(Mission);
		FWorldBuilderMission Loaded;
		if (not Read(File, Loaded) || Loaded.Triggers.Num() != Mission.Triggers.Num())
		{
			AddError(FString::Printf(TEXT("Round %d: triggers that are within every limit are refused after saving"), Round));
			++Reports;
			continue;
		}
		for (int32 Index = 0; Index < Loaded.Triggers.Num(); ++Index)
		{
			if (not (Loaded.Triggers[Index] == Mission.Triggers[Index]))
			{
				AddError(FString::Printf(TEXT("Round %d: trigger %d is not the same after saving and loading; different lines: %s"), Round, Index,
				                         *ListChanged(Mission.Triggers[Index], Loaded.Triggers[Index])));
				++Reports;
			}
		}
		TestTrue(FString::Printf(TEXT("Round %d: saving the loaded triggers gives the same bytes"), Round), Write(Loaded) == File);
	}
	return true;
}

/** @brief A map with something new must be refused by the released game (file version 7) as newer, and not as damaged. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1KindVersionsTest, "RTS.WorldBuilder.Attack1.EveryKindAsksForTheRightGame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1KindVersionsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1FilesPrivate;
	// The first kind that the released game does not know, and the newest file that it opens.
	constexpr EKind FirstNew = EKind::SetSwitchVariable;
	constexpr int32 ReleasedVersion = 7;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		if (WorldBuilderBlocks::GetIsInnerMark(Info.Kind))
		{
			continue;
		}
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		Map->Mission.Triggers = {MakeTriggerWith(Info)};
		const int32 Version = ReadVersion(Map->ToBytes());
		const bool bIsNew = Info.Kind >= FirstNew;
		TestEqual(FString::Printf(TEXT("A map with only \"%s\" has file version %d; the released game reads up to %d and %s this line"),
		                          *Info.Name.ToString(), Version, ReleasedVersion, bIsNew ? TEXT("does not know") : TEXT("knows")),
		          Version > ReleasedVersion, bIsNew);
	}
	return true;
}

/** @brief What named a deleted thing is empty after loading and does not name another thing that got its number. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1GoneTest, "RTS.WorldBuilder.Attack1.DeletedThingsStayGone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1GoneTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1FilesPrivate;
	constexpr int32 ObjectCount = 3;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	for (int32 Index = 0; Index < ObjectCount; ++Index)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = TEXT("Test");
		Map->AddObject(Object);
	}
	for (int32 Index = 0; Index < ObjectCount; ++Index)
	{
		FWorldBuilderPoint& Point = Map->Mission.Points.AddDefaulted_GetRef();
		Point.Key = Map->TakeKey();
		Point.Shape = EWorldBuilderRegionShape::Circle;
	}
	const int32 OldObject = Map->Objects[1].Key;
	const int32 OldRegion = Map->Mission.Points[1].Key;
	AddEveryUse(Map->Mission, OldObject, OldRegion);
	FWorldBuilderObjective& Objective = Map->Mission.Objectives.AddDefaulted_GetRef();
	Objective.Targets = {OldObject};
	Map->Mission.Variables = {{1, TEXT("Tank"), EWorldBuilderVariableType::Unit}};
	Map->Mission.Variables[0].StartKey = OldObject;

	Map->RemoveObject(OldObject);
	Map->Mission.Points.RemoveAt(1);
	Map->Mission.FollowPoints();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (not TestTrue(TEXT("The map opens again: ") + Error.ToString(), Loaded.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The objective has no target left"), Loaded->Mission.Objectives.Num() == 1 && Loaded->Mission.Objectives[0].Targets.IsEmpty());
	TSet<EField> Wrong;
	WorldBuilderTriggers::ForEachKey(Loaded->Mission, [&Wrong](const EField Field, const int32& Key)
	{
		const bool bIsEmpty = Key == INDEX_NONE || Key == WorldBuilderFields::LostRegion;
		if (WorldBuilderFields::GetIsMapKey(Field) && not bIsEmpty)
		{
			Wrong.Add(Field);
		}
	});
	for (const EField Field : Wrong)
	{
		AddError(FString::Printf(TEXT("A field of the type %d named a deleted thing, and names another thing of the map after loading"),
		                         static_cast<int32>(Field)));
	}
	return true;
}

/** @brief A text that is cut off at its longest length may not keep one half of an emoji: the file makes another sign of it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1EmojiTest, "RTS.WorldBuilder.Attack1.CutTextKeepsWholeSigns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1EmojiTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1FilesPrivate;
	FWorldBuilderStatement Message = WorldBuilderStatements::Make(EKind::ShowMessage);
	Message.Text = MakeWordsWithEmojiAt(WorldBuilderTriggerLimits::MaxMessageLength);
	Message.ElseText = MakeWordsWithEmojiAt(WorldBuilderTriggerLimits::MaxNameLength);
	TestFalse(TEXT("The words are right before they are cut"), GetHasHalfSign(Message.Text) || GetHasHalfSign(Message.ElseText));
	WorldBuilderStatements::KeepWithinLimits(Message);
	TestFalse(TEXT("A message that was cut to 240 characters ends in half an emoji"), GetHasHalfSign(Message.Text));
	TestFalse(TEXT("Words for when the match does not know a value end in half an emoji"), GetHasHalfSign(Message.ElseText));
	const FString Variable = WorldBuilderVariables::MakeName({}, MakeWordsWithEmojiAt(WorldBuilderVariableLimits::MaxNameLength), INDEX_NONE);
	TestFalse(TEXT("The name of a variable ends in half an emoji"), GetHasHalfSign(Variable));

	const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(MakeWordsWithEmojiAt(WorldBuilderLimits::MaxNameLength),
	                                                                             TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
	if (TestTrue(TEXT("The map opens again: ") + Error.ToString(), Loaded.IsValid()))
	{
		TestTrue(FString::Printf(TEXT("The name of the map is the same after loading, not \"%s\""), *Loaded->Header.Name),
		         Loaded->Header.Name.Equals(Map->Header.Name, ESearchCase::CaseSensitive));
	}
	return true;
}

/** @brief A line with the highest allowed number of its own may not push the next line over what a file and a text can hold. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack1OwnNumberTest, "RTS.WorldBuilder.Attack1.OwnNumbersStayPossible",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack1OwnNumberTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack1FilesPrivate;
	FWorldBuilderStatement First = WorldBuilderStatements::Make(EKind::CreateUnits);
	First.EventId = WorldBuilderTriggerLimits::MaxId;
	FWorldBuilderMission Mission = MakeMission();
	Mission.Triggers = {WorldBuilderTriggerTestParts::MakeTrigger(1, {}, {First, WorldBuilderStatements::Make(EKind::CreateUnits)})};
	FWorldBuilderMission Loaded;
	if (not Read(Write(Mission), Loaded) || Loaded.Triggers.Num() != 1 || Loaded.Triggers[0].Actions.Num() != 2)
	{
		// Refusing such a file is right as well.
		return true;
	}
	FWorldBuilderTrigger& Trigger = Loaded.Triggers[0];
	WorldBuilderOwnIds::Give(Trigger);
	const int32 Id = Trigger.Actions[1].EventId;
	TestTrue(FString::Printf(TEXT("The second action gets a number that a file can hold; it got %d and the most is %d"), Id,
	                         WorldBuilderTriggerLimits::MaxId), Id > 0 && Id <= WorldBuilderTriggerLimits::MaxId);
	const int32 Key = WorldBuilderFields::GetKeyOfMade(Id);
	const int32 KeyInText = WorldBuilderVariableTexts::GetEventKey(WorldBuilderVariableTexts::GetIdOfEvent(Key));
	TestEqual(TEXT("Its units keep their meaning in a text, and do not become the unit of this round"), KeyInText, Key);

	FWorldBuilderStatement Order = WorldBuilderStatements::Make(EKind::OrderAttack);
	Order.PointKey = RegionKey;
	Order.TargetKey = Key;
	Trigger.Actions.Add(Order);
	FWorldBuilderMission Again;
	if (TestTrue(TEXT("The triggers open again"), Read(Write(Loaded), Again)) && Again.Triggers[0].Actions.Num() == Trigger.Actions.Num())
	{
		TestEqual(TEXT("The order still names the units of the second action after saving and loading"), Again.Triggers[0].Actions.Last().TargetKey, Key);
	}
	return true;
}

#endif
