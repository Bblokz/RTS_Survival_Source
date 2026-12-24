// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderTriggerTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	constexpr int32 RegionKey = 11;
	constexpr int32 ForceKey = 12;

	/** @return A mission with one region, one force, two objectives and no triggers. */
	FWorldBuilderMission MakeMission()
	{
		FWorldBuilderMission Mission;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = RegionKey;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(1000.0, 1000.0);
		FWorldBuilderGroup& Wave = Mission.Groups.AddDefaulted_GetRef();
		Wave.Key = ForceKey;
		Wave.Type = EWorldBuilderGroupType::AttackWave;
		Mission.Objectives.SetNum(2);
		Mission.Variables = {{1, TEXT("Test"), 0}};
		return Mission;
	}

	/** Gives every field of a statement a value that differs from what a new one starts with. */
	void FillFields(FWorldBuilderStatement& Statement)
	{
		for (const FWorldBuilderFieldInfo& Info : WorldBuilderStatements::Get(Statement.Kind).Fields)
		{
			switch (WorldBuilderFields::GetType(Info.Field))
			{
			case EWorldBuilderFieldType::Number:
				Statement.SetNumber(Info.Field, Info.Max);
				break;
			case EWorldBuilderFieldType::Choice:
				Statement.SetChoice(Info.Field, 1);
				break;
			case EWorldBuilderFieldType::Text:
				Statement.Text = TEXT("Gr\u00FC\u00DFe \u041F\u0440\u0438\u0432\u0435\u0442");
				break;
			case EWorldBuilderFieldType::Unit:
				Statement.UnitId = TEXT("test_unit");
				break;
			case EWorldBuilderFieldType::Owners:
				Statement.Bases = WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Enemy);
				break;
			default:
				break;
			}
		}
		WorldBuilderStatements::ForEachKey(Statement, [](const EField Field, int32& Key)
		{
			const bool bIsPoint = Field == EField::Region || Field == EField::Place;
			const bool bIsForce = Field == EField::Target || Field == EField::Force || Field == EField::Attackers;
			Key = bIsPoint ? RegionKey : (bIsForce ? ForceKey : 1);
		});
	}

	/** Adds a trigger with every event and every condition, and one for every few actions, as far as the limits go. */
	void AddEveryKind(FWorldBuilderMission& Mission)
	{
		for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
		{
			const bool bIsFull = Mission.Triggers.IsEmpty()
				|| Mission.Triggers.Last().GetStatements(Info.Role).Num() >= FWorldBuilderTrigger::GetLimit(Info.Role);
			if (bIsFull)
			{
				Mission.Triggers.Add(MakeTrigger(Mission.Triggers.Num() + 1, {}, {}));
			}
			FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Info.Kind);
			FillFields(Statement);
			Statement.bIsNegated = Info.Role == EWorldBuilderStatementRole::Condition;
			Mission.Triggers.Last().GetStatements(Info.Role).Add(Statement);
		}
	}

	TArray<uint8> Write(FWorldBuilderMission& Mission)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::Serialize(Writer, Mission);
		return Bytes;
	}

	/** @return Whether the bytes were read without a problem into a mission that has everything but triggers. */
	bool Read(const TArray<uint8>& Bytes, FWorldBuilderMission& OutMission)
	{
		OutMission = MakeMission();
		FMemoryReader Reader(Bytes);
		WorldBuilderTriggerFile::Serialize(Reader, OutMission);
		return not Reader.IsError() && Reader.AtEnd();
	}

	/** Writes one trigger the way maps had them before the trigger editor. */
	void WriteOld(FArchive& Archive, uint8 Cause, float Minutes, int32 PointKey, int32 TargetKey, int32 Objective, int32 Started,
	              int32 Radixite, TArray<int32> Forces, const ANSICHAR* const Message)
	{
		int32 Revealed = RegionKey;
		int32 NoResource = 0;
		Archive << Cause << Minutes << PointKey << TargetKey << Objective << Started << Revealed;
		Archive << Radixite << NoResource << NoResource;
		int32 ForceCount = Forces.Num();
		Archive << ForceCount;
		for (int32& Force : Forces)
		{
			Archive << Force;
		}
		int32 Length = FCStringAnsi::Strlen(Message);
		Archive << Length;
		Archive.Serialize(const_cast<ANSICHAR*>(Message), Length);
		uint8 Speaker = static_cast<uint8>(ERTSPortraitTypes::SovietMosin);
		Archive << Speaker;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderStatementTableTest, "RTS.WorldBuilder.TriggerTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderStatementTableTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerTestsPrivate;
	const TArray<FWorldBuilderStatementInfo>& Rows = WorldBuilderStatements::GetAll();
	TestEqual(TEXT("Every kind has one row"), Rows.Num(), static_cast<int32>(EKind::Count));
	TSet<EKind> Seen;
	for (const FWorldBuilderStatementInfo& Row : Rows)
	{
		const FString Name = Row.Name.ToString();
		Seen.Add(Row.Kind);
		TestTrue(Name + TEXT(" has words and an icon"), not Name.IsEmpty() && not Row.Category.IsEmpty() && not Row.Hint.IsEmpty()
		         && not Row.Sentence.IsEmpty() && FCString::Strlen(Row.Icon) > 0);
		for (int32 Index = 0; Index < Row.Fields.Num(); ++Index)
		{
			const FWorldBuilderFieldInfo& Field = Row.Fields[Index];
			const bool bIsNumber = WorldBuilderFields::GetType(Field.Field) == EWorldBuilderFieldType::Number;
			TestTrue(Name + TEXT(" shows each field in its sentence"), Row.Sentence.ToString().Contains(FString::Printf(TEXT("{%d}"), Index)));
			TestFalse(Name + TEXT(" names each field"), Field.Label.IsEmpty());
			TestTrue(Name + TEXT(" has limits for its numbers"), not bIsNumber || (Field.Min < Field.Max && Field.Step > 0.f));
		}
		TestFalse(Name + TEXT(" has no field for every blank"), Row.Sentence.ToString().Contains(FString::Printf(TEXT("{%d}"), Row.Fields.Num())));
		FWorldBuilderStatement Kept = Row.Default;
		WorldBuilderStatements::KeepWithinLimits(Kept);
		TestTrue(Name + TEXT(" starts with values within its limits"), Kept == Row.Default && Kept.Kind == Row.Kind);
	}
	TestEqual(TEXT("No kind is there twice"), Seen.Num(), Rows.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerFileTest, "RTS.WorldBuilder.TriggerFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerTestsPrivate;
	FWorldBuilderMission Mission = MakeMission();
	AddEveryKind(Mission);
	Mission.TriggerFolders = {{3, TEXT("The river")}, {1, TEXT("The town")}};
	FWorldBuilderTrigger& First = Mission.Triggers[0];
	First.FolderId = 3;
	First.Comment = TEXT("For the bridge");
	First.bIsEnabled = false;
	First.bIsInitiallyOn = false;
	First.bRepeats = true;
	First.PauseSeconds = 45.f;
	First.bNeedsAllConditions = false;
	First.Events[0].bIsEnabled = false;
	FWorldBuilderStatement Attack = MakeStatement(EKind::OrderAttack, RegionKey);
	Attack.TargetKey = WorldBuilderFields::JustCreated;
	Mission.Triggers.Add(MakeTrigger(Mission.Triggers.Num() + 1, {}, {Attack}));
	FWorldBuilderMission Loaded;
	const bool bIsRead = Read(Write(Mission), Loaded);
	TestTrue(TEXT("The triggers are read"), bIsRead);
	TestTrue(TEXT("The folders come back in their order"), Loaded.TriggerFolders == Mission.TriggerFolders);
	if (not TestEqual(TEXT("Every trigger is there"), Loaded.Triggers.Num(), Mission.Triggers.Num()))
	{
		return false;
	}
	for (int32 Index = 0; Index < Loaded.Triggers.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("Trigger %d comes back"), Index), Loaded.Triggers[Index] == Mission.Triggers[Index]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerDamageTest, "RTS.WorldBuilder.TriggerDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerDamageTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerTestsPrivate;
	FWorldBuilderMission Mission = MakeMission();
	FWorldBuilderStatement Gift = MakeStatement(EKind::GiveResource);
	Gift.Amount = 1000000;
	Gift.Side = EWorldBuilderTriggerSide::Enemy;
	FWorldBuilderStatement Time = MakeStatement(EKind::TimePassed);
	Time.Minutes = std::numeric_limits<float>::infinity();
	Mission.Triggers = {MakeTrigger(1, {Time, MakeStatement(EKind::UnitsEnter, 999)}, {Gift, MakeStatement(EKind::StartObjective, 7)})};
	Mission.Triggers[0].PauseSeconds = -5.f;
	Mission.Triggers[0].FolderId = 4;
	FWorldBuilderMission Loaded;
	if (TestTrue(TEXT("Odd values are no reason to refuse a map"), Read(Write(Mission), Loaded)) && Loaded.Triggers.Num() == 1)
	{
		const FWorldBuilderTrigger& Trigger = Loaded.Triggers[0];
		TestEqual(TEXT("Too much is cut down"), Trigger.Actions[0].Amount, WorldBuilderTriggerLimits::MaxResource);
		TestTrue(TEXT("The enemy gets nothing"), Trigger.Actions[0].Side == EWorldBuilderTriggerSide::Players);
		TestTrue(TEXT("The time is a real one"), FMath::IsFinite(Trigger.Events[0].Minutes));
		TestTrue(TEXT("What is not on the map is empty"), Trigger.Events[1].PointKey == INDEX_NONE && Trigger.Actions[1].Objective == INDEX_NONE
		         && Trigger.FolderId == INDEX_NONE);
		TestEqual(TEXT("There is always a pause"), Trigger.PauseSeconds, WorldBuilderTriggerLimits::MinPauseSeconds);
	}
	const FWorldBuilderTrigger Good = Mission.Triggers[0];
	Mission.Triggers = {Good, Good};
	TestFalse(TEXT("Two triggers with one id are refused"), Read(Write(Mission), Loaded));
	Mission.Triggers = {Good};
	Mission.Triggers[0].Events[0] = MakeStatement(EKind::WinMatch);
	TestFalse(TEXT("An action among the events is refused"), Read(Write(Mission), Loaded));
	Mission.Triggers = {Good};
	const TArray<uint8> Whole = Write(Mission);
	int32 Accepted = 0;
	for (int32 Length = 0; Length < Whole.Num(); ++Length)
	{
		Accepted += Read(TArray<uint8>(Whole.GetData(), Length), Loaded) ? 1 : 0;
	}
	TestEqual(TEXT("A file that ends too early is refused"), Accepted, 0);
	TArray<uint8> Long = Whole;
	// Behind the layout stands the number of folders.
	constexpr int32 CountByte = 4;
	Long[CountByte] = 0x7F;
	TestFalse(TEXT("An impossible number of folders is refused"), Read(Long, Loaded));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOldTriggerTest, "RTS.WorldBuilder.OldTriggers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOldTriggerTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerTestsPrivate;
	constexpr int32 None = INDEX_NONE;
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	int32 Count = 4;
	Writer << Count;
	WriteOld(Writer, 0, 2.5f, None, None, None, None, 300, {ForceKey}, "Hold the line.");
	WriteOld(Writer, 1, 0.f, RegionKey, None, None, 1, 0, {}, "");
	WriteOld(Writer, 2, 0.f, None, ForceKey, None, None, 0, {}, "");
	WriteOld(Writer, 3, 0.f, None, None, 0, None, 0, {}, "");
	FWorldBuilderMission Mission = MakeMission();
	FMemoryReader Reader(Bytes);
	WorldBuilderTriggerFile::ReadOld(Reader, Mission);
	const TArray<FWorldBuilderTrigger>& Triggers = Mission.Triggers;
	if (not TestTrue(TEXT("Old triggers are read"), not Reader.IsError() && Reader.AtEnd() && Triggers.Num() == Count))
	{
		return false;
	}
	const FWorldBuilderTrigger& Timed = Triggers[0];
	TestTrue(TEXT("The time is an event"), Timed.Events.Num() == 1 && Timed.Events[0].Kind == EKind::TimePassed && Timed.Events[0].Minutes == 2.5f);
	TestEqual(TEXT("It sends the force"), FindAction(Timed, EKind::SendForce).TargetKey, ForceKey);
	TestEqual(TEXT("It gives the resources"), FindAction(Timed, EKind::GiveResource).Amount, 300);
	TestEqual(TEXT("It reveals the region"), FindAction(Timed, EKind::RevealRegion).PointKey, RegionKey);
	TestEqual(TEXT("It says the same"), FindAction(Timed, EKind::ShowMessage).Text, FString(TEXT("Hold the line.")));
	TestTrue(TEXT("The same person says it"), FindAction(Timed, EKind::ShowMessage).Speaker == ERTSPortraitTypes::SovietMosin);
	TestTrue(TEXT("The region is an event"), Triggers[1].Events[0].Kind == EKind::UnitsEnter && Triggers[1].Events[0].PointKey == RegionKey);
	TestEqual(TEXT("It starts the objective"), FindAction(Triggers[1], EKind::StartObjective).Objective, 1);
	TestTrue(TEXT("The target is an event"), Triggers[2].Events[0].Kind == EKind::TargetDestroyed && Triggers[2].Events[0].TargetKey == ForceKey);
	TestTrue(TEXT("The objective is an event"), Triggers[3].Events[0].Kind == EKind::ObjectiveCompleted && Triggers[3].Events[0].Objective == 0);
	TestTrue(TEXT("Each has an id and a name"), Triggers[3].Id == Count && not Triggers[3].Name.IsEmpty());
	TestFalse(TEXT("They still run once"), Triggers[0].bRepeats);
	return true;
}

#endif
