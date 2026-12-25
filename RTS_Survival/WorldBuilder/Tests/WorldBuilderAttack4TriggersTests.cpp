// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the commands of the trigger screen: full maps, triggers in a circle, and long random work with undo.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCallCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack4TriggersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FName UnitId(TEXT("test_unit"));

	const UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
		Unit.Id = UnitId;
		Unit.bIsForPlayer = true;
		return *Catalog;
	}

	int32 AddForce(FWorldBuilderDocument& Document, const EWorldBuilderGroupType Type)
	{
		FWorldBuilderGroup Force;
		Force.Type = Type;
		Force.Units.Add({UnitId, 2});
		return Document.AddGroup(Force);
	}

	/** @return A mission that can be saved, with a region, a point, three forces and objectives to survive. */
	TSharedRef<FWorldBuilderDocument> MakeMission(const int32 Objectives)
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		const int32 Quads = Document->Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		Document->Header.Type = EWorldBuilderMapType::Mission;
		Document->Header.Starts.Add({FVector2D::ZeroVector, 0.f});
		for (const EWorldBuilderRegionShape Shape : {EWorldBuilderRegionShape::Circle, EWorldBuilderRegionShape::None})
		{
			FWorldBuilderPoint& Point = Document->Mission.Points.AddDefaulted_GetRef();
			Point.Key = Document->TakeKey();
			Point.Name = FString::Printf(TEXT("Place %d"), Document->Mission.Points.Num());
			Point.Shape = Shape;
			Point.HalfSize = Point.GetIsRegion() ? FVector2D(1000.0, 1000.0) : FVector2D::ZeroVector;
		}
		for (const EWorldBuilderGroupType Type : {EWorldBuilderGroupType::AttackWave, EWorldBuilderGroupType::Guard, EWorldBuilderGroupType::Own})
		{
			(void)AddForce(*Document, Type);
		}
		for (int32 Index = 0; Index < Objectives; ++Index)
		{
			FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
			Objective.Title = FString::Printf(TEXT("Survive %d"), Index + 1);
			Objective.Kind = EWorldBuilderObjectiveKind::Survive;
			Objective.Minutes = 5.f;
		}
		return Document;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4FullPasteTest, "RTS.WorldBuilder.Attack4.PasteOnAFullMap",
	WorldBuilderAttack4TriggersPrivate::Flags)

/** With as many triggers as a map can hold, the command to paste one more must not be offered. */
bool FWorldBuilderAttack4FullPasteTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TriggersPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Mission;
	for (int32 Id = 1; Id < WorldBuilderTriggerLimits::MaxTriggers; ++Id)
	{
		Document.Mission.Triggers.Add(MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, {}));
	}
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(Document, Catalog, [](FWorldBuilderEdit&&) {});
	FWorldBuilderTriggerEditor& Triggers = Editor.GetTriggers();
	Triggers.SelectTrigger(1);
	TestTrue(TEXT("The trigger is copied"), Triggers.Copy());
	for (const TCHAR* const Room : {TEXT("With room for one trigger"), TEXT("On a full map")})
	{
		const bool bIsOffered = Triggers.GetCanPaste();
		const bool bIsPasted = Triggers.Paste();
		TestTrue(FString::Printf(TEXT("%s (now %d triggers) pasting is offered: %d, and works: %d"), Room, Document.Mission.Triggers.Num(),
		                         bIsOffered ? 1 : 0, bIsPasted ? 1 : 0), bIsPasted == bIsOffered);
	}
	TestEqual(TEXT("Triggers on the full map"), Document.Mission.Triggers.Num(), WorldBuilderTriggerLimits::MaxTriggers);
	return true;
}

namespace WorldBuilderAttack4TriggersPrivate
{
	constexpr int32 FirstId = 1;
	constexpr int32 QuickId = 2;
	constexpr int32 SlowId = 3;
	constexpr int32 LastId = 4;

	FWorldBuilderTrigger MakeEndless(const int32 Id, const float Pause, const TArray<FWorldBuilderStatement>& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, {}, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = Pause;
		return Trigger;
	}

	/** @return Whether the check sees that the first trigger comes back to itself, with the triggers in this order in the list. */
	bool GetSeesCircle(const TArray<int32>& Order)
	{
		constexpr float LongPause = 10.f;
		constexpr float NoPause = 1.f;
		const TArray<FWorldBuilderTrigger> All = {
			MakeEndless(FirstId, LongPause, {MakeStatement(EKind::RunTrigger, QuickId), MakeStatement(EKind::RunTrigger, SlowId)}),
			MakeEndless(QuickId, NoPause, {MakeWait(1.f), MakeStatement(EKind::RunTrigger, LastId)}),
			MakeEndless(SlowId, NoPause, {MakeWait(9.f), MakeStatement(EKind::RunTrigger, LastId)}),
			MakeEndless(LastId, NoPause, {MakeWait(2.f), MakeStatement(EKind::RunTrigger, FirstId)})
		};
		FWorldBuilderMission Mission;
		for (const int32 Id : Order)
		{
			Mission.Triggers.Add(All[Id - 1]);
		}
		const FWorldBuilderTriggerIndex Index(Mission);
		const FWorldBuilderCallCheck Check(Mission, Index);
		return Check.GetRunsItself(*WorldBuilderTriggers::Find(Mission, FirstId));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4CircleTest, "RTS.WorldBuilder.Attack4.CircleInAnyOrder",
	WorldBuilderAttack4TriggersPrivate::Flags)

/** Two ways lead back to a trigger, one too quick for its pause and one slow enough. The order of the list does not matter. */
bool FWorldBuilderAttack4CircleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TriggersPrivate;
	const TArray<int32> Orders[] = {
		TArray<int32>{FirstId, QuickId, SlowId, LastId},
		TArray<int32>{FirstId, SlowId, QuickId, LastId},
		TArray<int32>{LastId, SlowId, QuickId, FirstId}
	};
	for (const TArray<int32>& Order : Orders)
	{
		const FString Name = FString::JoinBy(Order, TEXT(", "), [](const int32 Id) { return FString::FromInt(Id); });
		TestTrue(FString::Printf(TEXT("Trigger 1 runs itself again after 11 s, also with the list in the order %s"), *Name), GetSeesCircle(Order));
	}
	return true;
}

namespace WorldBuilderAttack4TriggersPrivate
{
	struct FTemplateResult
	{
		bool bIsAdded = false;
		int32 Errors = 0;
		FString First;
	};

	FTemplateResult AddTemplateTo(const int32 Objectives, const EWorldBuilderTriggerTemplate Template)
	{
		const UWorldBuilderCatalog& Catalog = MakeCatalog();
		const TSharedRef<FWorldBuilderDocument> Document = MakeMission(Objectives);
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(*Document, Catalog, [](FWorldBuilderEdit&&) {});
		FTemplateResult Result;
		Result.bIsAdded = Editor.GetTriggers().AddTemplate(Template);
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Document, Catalog))
		{
			Result.Errors += Found.Issue.bIsError ? 1 : 0;
			Result.First = Result.First.IsEmpty() && Found.Issue.bIsError ? Found.Issue.Text.ToString() : Result.First;
		}
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4FullTemplateTest, "RTS.WorldBuilder.Attack4.TemplateWithoutRoomForObjective",
	WorldBuilderAttack4TriggersPrivate::Flags)

/** A template that needs an objective of its own, on a map that has as many as it can hold: it works or it is refused. */
bool FWorldBuilderAttack4FullTemplateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TriggersPrivate;
	for (int32 Number = 0; Number < static_cast<int32>(EWorldBuilderTriggerTemplate::Count); ++Number)
	{
		const EWorldBuilderTriggerTemplate Template = static_cast<EWorldBuilderTriggerTemplate>(Number);
		const FTemplateResult WithRoom = AddTemplateTo(1, Template);
		const FTemplateResult Full = AddTemplateTo(WorldBuilderMissionLimits::MaxObjectives, Template);
		TestTrue(FString::Printf(TEXT("Template %d is added to a map with one objective"), Number), WithRoom.bIsAdded);
		TestTrue(FString::Printf(TEXT("Template %d on a map with all objectives: added %d, errors %d instead of %d: %s"), Number,
		                         Full.bIsAdded ? 1 : 0, Full.Errors, WithRoom.Errors, *Full.First),
		         not Full.bIsAdded || Full.Errors <= WithRoom.Errors);
	}
	return true;
}

namespace WorldBuilderAttack4TriggersPrivate
{
	/** A player who presses everything on the trigger screen and the lists beside it. */
	class FRandomPlayer
	{
	public:
		FRandomPlayer(const int32 Seed, const TSharedRef<FWorldBuilderDocument>& Document, const UWorldBuilderCatalog& Catalog)
			: M_Random(Seed)
			, M_Document(Document)
			, M_Catalog(Catalog)
		{
			M_Editor.Begin(*M_Document, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
			M_Editor.GetTriggers().UseClipboard(MakeShared<FWorldBuilderTriggerClipboard>(), M_Document);
		}

		/** @return What was done, for the message of a test. */
		FString Act()
		{
			constexpr int32 LastAct = 11;
			switch (M_Random.RandRange(0, LastAct))
			{
			case 0: return AddThing();
			case 1:
			case 2:
			case 3: return AddLine();
			case 4: return CopyOrPaste();
			case 5: return DeleteSomething();
			case 6: return MoveSomething();
			case 7:
			case 8: return ChangeField();
			case 9: return ChangeNumbers();
			case 10: return ChangeMission();
			default: return WriteText();
			}
		}

		bool Undo() { return Step(true); }
		bool Redo() { return Step(false); }
		void Finish() { M_Editor.FinishEdit(); }

		FWorldBuilderHistory History;

	private:
		bool Step(const bool bIsUndo)
		{
			M_Editor.FinishEdit();
			const bool bIsDone = (bIsUndo ? History.Undo(*M_Document, M_Document->Terrain)
				                          : History.Redo(*M_Document, M_Document->Terrain)) != nullptr;
			M_Editor.CheckSelection();
			M_Editor.GetTriggers().FollowObjectives();
			return bIsDone;
		}

		/** @return A place in a list, or one beside it when that is empty. */
		int32 Choose(const int32 Num) const { return Num > 0 ? M_Random.RandRange(0, Num - 1) : INDEX_NONE; }
		bool Toss() const { return M_Random.RandRange(0, 1) == 1; }

		void ChooseTrigger()
		{
			const TArray<FWorldBuilderTrigger>& All = M_Document->Mission.Triggers;
			if (not All.IsEmpty())
			{
				M_Editor.GetTriggers().SelectTrigger(All[Choose(All.Num())].Id);
			}
		}

		/** @return Whether a line is chosen now. */
		bool ChooseLine()
		{
			ChooseTrigger();
			const FWorldBuilderTrigger* const Trigger = M_Editor.GetTriggers().GetTrigger();
			if (not Trigger)
			{
				return false;
			}
			const FWorldBuilderStatementList List = FWorldBuilderTrigger::GetLists()[Choose(FWorldBuilderTrigger::GetLists().Num())];
			const int32 Line = Choose(Trigger->GetStatements(List.Role, List.Part).Num());
			if (Line == INDEX_NONE)
			{
				return false;
			}
			M_Editor.GetTriggers().SelectStatement({List.Role, Line, List.Part});
			return M_Editor.GetTriggers().GetLine() != nullptr;
		}

		FString AddThing()
		{
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			constexpr int32 LastThing = 4;
			switch (M_Random.RandRange(0, LastThing))
			{
			case 0: (void)Triggers.AddFolder(); return TEXT("add a folder");
			case 1:
				(void)Triggers.AddVariable(static_cast<EWorldBuilderVariableType>(Choose(static_cast<int32>(EWorldBuilderVariableType::Count))));
				return TEXT("add a variable");
			case 2:
				(void)Triggers.AddTemplate(
					static_cast<EWorldBuilderTriggerTemplate>(Choose(static_cast<int32>(EWorldBuilderTriggerTemplate::Count))));
				return TEXT("add a template");
			case 3: (void)Triggers.AddObjectiveTrigger(Choose(M_Document->Mission.Objectives.Num()));
				return TEXT("add the trigger of an objective");
			default: (void)Triggers.AddTrigger(); return TEXT("add a trigger");
			}
		}

		FString AddLine()
		{
			(void)ChooseLine();
			const TArray<FWorldBuilderStatementInfo>& All = WorldBuilderStatements::GetAll();
			const FWorldBuilderStatementInfo& Info = All[Choose(All.Num())];
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			if (Info.Role == ERole::Number || not Triggers.GetTrigger())
			{
				return TEXT("nothing");
			}
			const bool bIsAllowed = Triggers.GetIsAllowed(Info.Kind);
			const bool bIsAdded = Triggers.AddStatement(Info.Kind);
			return FString::Printf(TEXT("add the line \"%s\"%s"), *Info.Name.ToString(), bIsAllowed == bIsAdded ? TEXT("") : TEXT(", refused"));
		}

		FString CopyOrPaste()
		{
			const bool bIsLine = Toss() && ChooseLine();
			if (not bIsLine)
			{
				ChooseTrigger();
			}
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			constexpr int32 LastWay = 3;
			switch (M_Random.RandRange(0, LastWay))
			{
			case 0: (void)Triggers.Copy(); return TEXT("copy");
			case 1: (void)Triggers.Cut(); return TEXT("cut");
			case 2: (void)Triggers.Duplicate(); return TEXT("duplicate");
			default: (void)Triggers.Paste(); return TEXT("paste");
			}
		}

		FString DeleteSomething()
		{
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			const FWorldBuilderMission& Mission = M_Document->Mission;
			constexpr int32 LastThing = 5;
			switch (M_Random.RandRange(0, LastThing))
			{
			case 0:
				if (not Mission.Variables.IsEmpty())
				{
					Triggers.SelectVariable(Mission.Variables[Choose(Mission.Variables.Num())].Id);
				}
				break;
			case 1:
				if (not Mission.TriggerFolders.IsEmpty())
				{
					Triggers.SelectFolder(Mission.TriggerFolders[Choose(Mission.TriggerFolders.Num())].Id);
				}
				break;
			case 2: ChooseTrigger(); break;
			default: (void)ChooseLine(); break;
			}
			(void)Triggers.DeleteSelected();
			return TEXT("delete");
		}

		FString MoveSomething()
		{
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			const FWorldBuilderMission& Mission = M_Document->Mission;
			if (Toss() || Mission.Triggers.IsEmpty())
			{
				(void)ChooseLine();
				(void)Triggers.MoveSelected(Toss() ? 1 : -1);
				return TEXT("move a line");
			}
			const int32 Folder = Choose(Mission.TriggerFolders.Num());
			const int32 FolderId = Folder == INDEX_NONE || Toss() ? static_cast<int32>(INDEX_NONE) : Mission.TriggerFolders[Folder].Id;
			const int32 BeforeId = Toss() ? static_cast<int32>(INDEX_NONE) : Mission.Triggers[Choose(Mission.Triggers.Num())].Id;
			(void)Triggers.PlaceTrigger(Mission.Triggers[Choose(Mission.Triggers.Num())].Id, FolderId, BeforeId);
			return TEXT("drag a trigger");
		}

		FString ChangeField()
		{
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			if (not ChooseLine())
			{
				return TEXT("nothing");
			}
			TArray<EField> Fields;
			WorldBuilderStatements::ForEachField(*Triggers.GetLine(), [&Fields](const FWorldBuilderFieldInfo& Info)
			{
				if (WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Key)
				{
					Fields.Add(Info.Field);
				}
			});
			if (Fields.IsEmpty())
			{
				return TEXT("nothing");
			}
			const EField Field = Fields[Choose(Fields.Num())];
			TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*M_Document, M_Catalog, Field, Triggers.GetTrigger());
			Choices.Append(WorldBuilderTriggerChoices::ListOfMatch(*M_Document, *Triggers.GetTrigger(), Triggers.GetPlace(),
			                                                       Triggers.GetLine()->Kind, Field));
			const int32 Chosen = Choose(Choices.Num());
			const int32 Key = Chosen == INDEX_NONE ? static_cast<int32>(INDEX_NONE) : Choices[Chosen].Key;
			Triggers.EditStatement(FText::FromString(TEXT("Field")), [Field, Key](FWorldBuilderStatement& Line) { Line.SetKey(Field, Key); });
			return FString::Printf(TEXT("set field %d to %d"), static_cast<int32>(Field), Key);
		}

		FString ChangeNumbers()
		{
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			if (not ChooseLine())
			{
				return TEXT("nothing");
			}
			TArray<EKind> Sources;
			for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
			{
				if (Info.Role == ERole::Number)
				{
					Sources.Add(Info.Kind);
				}
			}
			TArray<EField> Fields;
			WorldBuilderStatements::ForEachField(*Triggers.GetLine(), [&Fields, &Triggers](const FWorldBuilderFieldInfo& Info)
			{
				if (Triggers.GetCanAddStep(Info.Field))
				{
					Fields.Add(Info.Field);
				}
			});
			if (not Fields.IsEmpty())
			{
				(void)Triggers.AddStep(Fields[Choose(Fields.Num())], Sources[Choose(Sources.Num())]);
				return TEXT("calculate a number");
			}
			return Triggers.RemoveStep(0) ? TEXT("take a step out of a number") : TEXT("nothing");
		}

		FString ChangeMission()
		{
			const FWorldBuilderMission& Mission = M_Document->Mission;
			constexpr int32 LastChange = 4;
			constexpr int32 EnoughObjectives = 4;
			switch (M_Random.RandRange(0, LastChange))
			{
			case 0:
				if (Mission.Objectives.Num() < EnoughObjectives)
				{
					M_Editor.AddObjective();
				}
				return TEXT("add an objective");
			case 1:
				M_Editor.SelectObjective(Choose(Mission.Objectives.Num()));
				M_Editor.SetObjectiveKind(Toss() ? EWorldBuilderObjectiveKind::ByTrigger : EWorldBuilderObjectiveKind::Survive);
				return TEXT("change an objective");
			case 2:
				if (not Mission.Objectives.IsEmpty())
				{
					M_Editor.RemoveObjective(Choose(Mission.Objectives.Num()));
				}
				return TEXT("remove an objective");
			case 3:
				if (not Mission.Points.IsEmpty())
				{
					M_Editor.SelectPoint(Mission.Points[Choose(Mission.Points.Num())].Key);
					M_Editor.DeleteSelectedPoint();
				}
				return TEXT("delete a point");
			default:
				M_Editor.SetPlacedShape(Toss() ? EWorldBuilderRegionShape::Circle : EWorldBuilderRegionShape::None);
				M_Editor.PressPoint(FVector2D(M_Random.RandRange(-20, 20) * 1000.0, M_Random.RandRange(-20, 20) * 1000.0));
				M_Editor.ReleasePoint();
				return TEXT("place a point");
			}
		}

		/** Types a text letter by letter; now and then the next command comes before the field is left. */
		FString WriteText()
		{
			FWorldBuilderTriggerEditor& Triggers = M_Editor.GetTriggers();
			const TArray<FWorldBuilderVariable>& Variables = M_Document->Mission.Variables;
			if (not ChooseLine() || WorldBuilderStatements::GetMaxTextLength(Triggers.GetLine()->Kind, EField::Text) <= 0)
			{
				ChooseTrigger();
				const bool bIsLeft = Toss();
				Triggers.Rename(TEXT("Na"), false);
				Triggers.Rename(TEXT("Name"), bIsLeft);
				return TEXT("rename a trigger");
			}
			const FString Mark = Variables.IsEmpty() ? FString() : WorldBuilderVariableTexts::MakeMark(Variables[Choose(Variables.Num())].Id);
			Triggers.EditStatement(FText::FromString(TEXT("Text")), [&Mark](FWorldBuilderStatement& Line) { Line.Text = TEXT("It is ") + Mark; },
			                       Toss());
			return TEXT("write a text");
		}

		FRandomStream M_Random;
		TSharedRef<FWorldBuilderDocument> M_Document;
		const UWorldBuilderCatalog& M_Catalog;
		FWorldBuilderMissionEditor M_Editor;
	};

	/** @return Every trigger with its lines, as the player reads them. */
	TArray<FString> ReadAloud(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog)
	{
		TArray<FString> Read;
		for (const FWorldBuilderTrigger& Trigger : Document.Mission.Triggers)
		{
			Read.Add(Trigger.Name);
			for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
			{
				for (const FWorldBuilderStatement& Line : Trigger.GetStatements(List.Role, List.Part))
				{
					Read.Add(WorldBuilderStatementTexts::GetSentence(Document, Catalog, Line, &Trigger).ToString());
				}
			}
		}
		return Read;
	}

	/** @return What is wrong with the triggers of a mission after any command, or an empty text. */
	FString FindFault(const FWorldBuilderMission& Mission)
	{
		TSet<int32> Ids;
		for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			if (Ids.Contains(Trigger.Id))
			{
				return FString::Printf(TEXT("two triggers have the id %d"), Trigger.Id);
			}
			Ids.Add(Trigger.Id);
			for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
			{
				const TArray<FWorldBuilderStatement>& Lines = Trigger.GetStatements(List.Role, List.Part);
				const bool bIsRight = List.Role != ERole::Action || WorldBuilderBlocks::GetIsRight(Lines);
				if (not bIsRight || Lines.Num() > FWorldBuilderTrigger::GetLimit(List.Role))
				{
					return FString::Printf(TEXT("a list of trigger %d with %d lines has broken blocks or too many lines"), Trigger.Id, Lines.Num());
				}
			}
		}
		FWorldBuilderMission Cleaned = Mission;
		Cleaned.FollowPoints();
		return Cleaned == Mission ? FString() : FString(TEXT("something names a thing that is gone: cleaning up again changes the mission"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4RandomEditTest, "RTS.WorldBuilder.Attack4.RandomTriggerWork",
	WorldBuilderAttack4TriggersPrivate::Flags)

/** Presses everything on the trigger screen. The mission stays sound, undo leads back to the start and redo to the end. */
bool FWorldBuilderAttack4RandomEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TriggersPrivate;
	constexpr int32 Players = 12;
	constexpr int32 ActsEach = 150;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	for (int32 Seed = 1; Seed <= Players; ++Seed)
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeMission(1);
		Document->Mission.FollowPoints();
		const FWorldBuilderMission Start = Document->Mission;
		FRandomPlayer Player(Seed, Document, Catalog);
		FString Before;
		for (int32 Act = 0; Act < ActsEach; ++Act)
		{
			const FString Done = Player.Act();
			const FString Fault = FindFault(Document->Mission);
			if (not TestEqual(FString::Printf(TEXT("Player %d, command %d (%s, after %s)"), Seed, Act, *Done, *Before), *Fault, TEXT("")))
			{
				return false;
			}
			Before = Done;
		}
		Player.Finish();
		const FWorldBuilderMission End = Document->Mission;
		const int32 Steps = Player.History.GetUndoCount();
		while (Player.Undo())
		{
			// Back to the start.
		}
		TestTrue(FString::Printf(TEXT("Player %d: undoing %d steps gives the mission of the start"), Seed, Steps), Document->Mission == Start);
		while (Player.Redo())
		{
			// And forward again.
		}
		TestTrue(FString::Printf(TEXT("Player %d: redoing all gives the mission of the end"), Seed), Document->Mission == End);
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
		TestTrue(FString::Printf(TEXT("Player %d: the map with %d triggers loads again: %s"), Seed, End.Triggers.Num(), *Error.ToString()),
		         Loaded.IsValid());
		if (Loaded.IsValid())
		{
			// Points and forces get new keys, and the lines follow them, so what the lines say counts.
			TestTrue(FString::Printf(TEXT("Player %d: every line says the same after loading"), Seed),
			         ReadAloud(*Loaded, Catalog) == ReadAloud(*Document, Catalog));
			const TSharedPtr<FWorldBuilderDocument> Again = FWorldBuilderDocument::FromBytes(Loaded->ToBytes(), Error);
			TestTrue(FString::Printf(TEXT("Player %d: a map that was loaded once is saved as the same file ever after"), Seed),
			         Again.IsValid() && Again->ToBytes() == Loaded->ToBytes());
			TestTrue(FString::Printf(TEXT("Player %d: the variables are the same"), Seed), Loaded->Mission.Variables == End.Variables);
		}
	}
	return true;
}

#endif
