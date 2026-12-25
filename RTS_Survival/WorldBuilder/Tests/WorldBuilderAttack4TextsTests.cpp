// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the trigger screen tells the mapmaker: formulas, names in texts, who uses a thing, and the choices of a field.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFormulaTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerSearch.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack4TextsPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 MostShown = 8;
	const FName UnitId(TEXT("test_unit"));

	const UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
		Unit.Id = UnitId;
		Unit.DisplayName = FText::FromString(TEXT("Test unit"));
		Unit.bIsForPlayer = true;
		return *Catalog;
	}

	/** Collects what is wrong, so that a test reports one line instead of hundreds. */
	struct FFindings
	{
		TArray<FString> Lines;

		FString Join() const
		{
			TArray<FString> Shown(Lines.GetData(), FMath::Min(Lines.Num(), MostShown));
			return FString::Printf(TEXT("%d in all: "), Lines.Num()) + FString::Join(Shown, TEXT(" | "));
		}
	};

	FString GetKindName(const EKind Kind)
	{
		return WorldBuilderStatements::Get(Kind).Name.ToString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4FormulaTest, "RTS.WorldBuilder.Attack4.FormulaTextsAreClear",
	WorldBuilderAttack4TextsPrivate::Flags)

/** Two formulas that read the same must have the same result: "The match works from left to right, so brackets show what comes first". */
bool FWorldBuilderAttack4FormulaTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TextsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	FWorldBuilderDocument Document;
	constexpr int32 Operations = static_cast<int32>(EWorldBuilderOperation::Count);
	const int32 Operands[] = {20, 5, 3, 2};
	constexpr int32 Joints = static_cast<int32>(UE_ARRAY_COUNT(Operands)) - 1;
	constexpr int32 Formulas = Operations * Operations * Operations;
	TMap<FString, double> Results;
	FFindings Findings;
	for (int32 Formula = 0; Formula < Formulas; ++Formula)
	{
		FWorldBuilderStatement Wait = WorldBuilderStatements::Make(EKind::Wait);
		double Result = Operands[0];
		int32 Rest = Formula;
		for (int32 Index = 0; Index <= Joints; ++Index)
		{
			FWorldBuilderNumberStep Step;
			Step.Source = WorldBuilderStatements::Make(EKind::FixedNumber);
			Step.Source.Value = Operands[Index];
			if (Index > 0)
			{
				Step.Operation = static_cast<EWorldBuilderOperation>(Rest % Operations);
				Rest /= Operations;
				Result = WorldBuilderNumbers::Work(Result, Step.Operation, Operands[Index]);
			}
			(void)WorldBuilderNumbers::Add(Wait, EField::Seconds, Step);
		}
		const FString Text = WorldBuilderFormulaTexts::Get(Document, Catalog, Wait, EField::Seconds, nullptr).ToString();
		const double* const Known = Results.Find(Text);
		if (Known && not FMath::IsNearlyEqual(*Known, Result))
		{
			Findings.Lines.Add(FString::Printf(TEXT("\"%s\" is %.3f for one formula and %.3f for another"), *Text, *Known, Result));
		}
		Results.Add(Text, Result);
	}
	TestTrue(FString::Printf(TEXT("The formulas are written out: %d texts"), Results.Num()), Results.Num() > Operations);
	TestTrue(TEXT("Formulas that read the same but give another number, ") + Findings.Join(), Findings.Lines.IsEmpty());
	return true;
}

namespace WorldBuilderAttack4TextsPrivate
{
	/** @return A message with marks, after the player has clicked into its field and typed nothing new. */
	FString PassThroughField(const FString& Text, const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger)
	{
		const FString Shown = WorldBuilderVariableTexts::FillNames(Text, Mission.Variables, &Trigger);
		return WorldBuilderVariableTexts::ReadNames(Shown, Mission.Variables, &Trigger);
	}

	FString DescribeMarks(const FString& Text)
	{
		return FString::JoinBy(WorldBuilderVariableTexts::ListIds(Text), TEXT(", "), [](const int32 Id) { return FString::FromInt(Id); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4NamesTest, "RTS.WorldBuilder.Attack4.VariableNamedLikeAnEventValue",
	WorldBuilderAttack4TextsPrivate::Flags)

/** A message names the attacker of the event and a variable that the player called "Attacker". Editing the text keeps both apart. */
bool FWorldBuilderAttack4NamesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TextsPrivate;
	using namespace WorldBuilderTriggerTestParts;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::BaseAttacked)}, {MakeMessage(TEXT("Test"))});
	const FString OfAttacker = WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(WorldBuilderFields::Attacker));
	const FString OfBuilding = WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(WorldBuilderFields::Cause));
	for (const TCHAR* const Name : {TEXT("Wave"), TEXT("Attacker"), TEXT("Attacked building")})
	{
		FWorldBuilderDocument Document;
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Mission.Triggers.Add(Trigger);
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(Document, Catalog, [](FWorldBuilderEdit&&) {});
		constexpr bool bIsFinal = true;
		(void)Editor.GetTriggers().AddVariable(EWorldBuilderVariableType::Number);
		Editor.GetTriggers().Rename(Name, bIsFinal);
		if (not TestEqual(TEXT("The map has one variable"), Document.Mission.Variables.Num(), 1))
		{
			return false;
		}
		const FString OfVariable = WorldBuilderVariableTexts::MakeMark(Document.Mission.Variables[0].Id);
		const FString Text = OfAttacker + TEXT(" hit ") + OfBuilding + TEXT(" in wave ") + OfVariable;
		const FString Passed = PassThroughField(Text, Document.Mission, Trigger);
		TestEqual(FString::Printf(TEXT("The values in a message after its field was edited, with a variable called \"%s\""), Name),
		          *DescribeMarks(Passed), *DescribeMarks(Text));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4MadeNamesTest, "RTS.WorldBuilder.Attack4.MarksOfMadeUnitsStay",
	WorldBuilderAttack4TextsPrivate::Flags)

/** The units of two equal actions and the unit of a loop, all three in one text. */
bool FWorldBuilderAttack4MadeNamesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TextsPrivate;
	using namespace WorldBuilderTriggerTestParts;
	TArray<FWorldBuilderStatement> Actions = {MakeStatement(EKind::CreateUnits), MakeStatement(EKind::CreateUnits)};
	Actions.Append(WorldBuilderBlocks::MakeEmpty(EKind::RepeatForUnits));
	FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions);
	WorldBuilderOwnIds::Give(Trigger);
	const int32 Keys[] = {WorldBuilderFields::GetKeyOfMade(Trigger.Actions[0].EventId),
		WorldBuilderFields::GetKeyOfMade(Trigger.Actions[1].EventId), WorldBuilderFields::Picked};
	FString Text;
	for (const int32 Key : Keys)
	{
		Text += WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(Key)) + TEXT(" ");
	}
	TestEqual(TEXT("Marks in the text"), WorldBuilderVariableTexts::ListIds(Text).Num(), static_cast<int32>(UE_ARRAY_COUNT(Keys)));
	FWorldBuilderMission Mission;
	TestEqual(TEXT("The values in a message after its field was edited"), *DescribeMarks(PassThroughField(Text, Mission, Trigger)),
	          *DescribeMarks(Text));
	return true;
}

namespace WorldBuilderAttack4TextsPrivate
{
	/** @return A statement of the kind for every way to find its place, or only one for a kind without a place. */
	TArray<FWorldBuilderStatement> ListPlaceKinds(const EKind Kind)
	{
		TArray<FWorldBuilderStatement> All;
		const int32 Ways = WorldBuilderStatements::GetHasPlace(Kind) ? static_cast<int32>(EWorldBuilderPlaceKind::Count) : 1;
		for (int32 Way = 0; Way < Ways; ++Way)
		{
			for (int32 Near = 0; Near < static_cast<int32>(EWorldBuilderNearKind::Count); ++Near)
			{
				FWorldBuilderStatement& Statement = All.Add_GetRef(WorldBuilderStatements::Make(Kind));
				Statement.Place.Kind = static_cast<EWorldBuilderPlaceKind>(Way);
				Statement.Place.Near = static_cast<EWorldBuilderNearKind>(Near);
			}
		}
		return All;
	}

	/** @return The fields of a statement that name a point, force or object, also those that say what it takes instead. */
	TSet<EField> ListMapFields(const FWorldBuilderStatement& Statement)
	{
		TSet<EField> Fields;
		WorldBuilderStatements::ForEachField(Statement, [&Fields, &Statement](const FWorldBuilderFieldInfo& Info)
		{
			const EField Else = WorldBuilderStatements::GetElseField(Statement.Kind, Info.Field);
			for (const EField Field : {Info.Field, Else})
			{
				if (Field != EField::Count && WorldBuilderFields::GetIsMapKey(Field))
				{
					Fields.Add(Field);
				}
			}
		});
		return Fields;
	}

	FWorldBuilderTrigger MakeWithLine(const FWorldBuilderStatement& Line)
	{
		FWorldBuilderTrigger Trigger;
		Trigger.Id = 1;
		Trigger.GetStatements(WorldBuilderStatements::Get(Line.Kind).Role).Add(Line);
		return Trigger;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4UsersTest, "RTS.WorldBuilder.Attack4.EveryUserIsListed",
	WorldBuilderAttack4TextsPrivate::Flags)

/** "Triggers that use it" beside a point or force must list every trigger that names it, in whatever field. */
bool FWorldBuilderAttack4UsersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TextsPrivate;
	constexpr int32 Key = 77;
	TSet<FString> Missed;
	int32 Looked = 0;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		for (const FWorldBuilderStatement& Plain : ListPlaceKinds(Info.Kind))
		{
			for (const EField Field : ListMapFields(Plain))
			{
				FWorldBuilderStatement Line = Plain;
				Line.SetKey(Field, Key);
				if (Info.Role == ERole::Number)
				{
					// Such a source stands in a number of another line.
					FWorldBuilderNumberStep Step;
					Step.Source = Line;
					Line = WorldBuilderStatements::Make(EKind::Wait);
					(void)WorldBuilderNumbers::Add(Line, EField::Seconds, Step);
				}
				const bool bIsPoint = WorldBuilderFields::GetIsPlace(Field) || WorldBuilderFields::GetIsRegion(Field);
				const FWorldBuilderTriggerUse Use = {bIsPoint ? EField::Place : EField::Target, Key};
				++Looked;
				if (not WorldBuilderTriggerSearch::GetIsUser(MakeWithLine(Line), Use))
				{
					Missed.Add(FString::Printf(TEXT("\"%s\", field %d"), *GetKindName(Info.Kind), static_cast<int32>(Field)));
				}
			}
		}
	}
	FFindings Findings;
	Findings.Lines = Missed.Array();
	TestTrue(FString::Printf(TEXT("There are fields to look at: %d"), Looked), Looked > 0);
	TestTrue(TEXT("Lines that name a point or force but are not listed as its users, ") + Findings.Join(), Findings.Lines.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4ChoiceNamesTest, "RTS.WorldBuilder.Attack4.ChoicesAndSentencesAreReadable",
	WorldBuilderAttack4TextsPrivate::Flags)

/** Every choice has a name of its own, and every line a sentence without left-over blanks. */
bool FWorldBuilderAttack4ChoiceNamesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TextsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Mission;
	FFindings Names;
	for (int32 Number = 0; Number < static_cast<int32>(EField::Count); ++Number)
	{
		const EField Field = static_cast<EField>(Number);
		// The game itself names these two.
		const bool bIsOfGame = Field == EField::Speaker || Field == EField::Technology;
		TMap<FString, int32> Known;
		for (int32 Value = 0; not bIsOfGame && Value < WorldBuilderFields::GetChoiceCount(Field); ++Value)
		{
			const FString Name = WorldBuilderFields::GetIsChoice(Field, Value)
				                     ? WorldBuilderStatementTexts::GetChoiceName(Field, static_cast<uint8>(Value)).ToString()
				                     : FString::Printf(TEXT("no choice %d"), Value);
			const int32* const Same = Known.Find(Name);
			if (Name.IsEmpty() || Same)
			{
				const int32 Other = Same ? *Same : Value;
				Names.Lines.Add(FString::Printf(TEXT("field %d: choices %d and %d are \"%s\""), Number, Other, Value, *Name));
			}
			Known.Add(Name, Value);
		}
	}
	TestTrue(TEXT("Choices without a name of their own, ") + Names.Join(), Names.Lines.IsEmpty());
	FFindings Sentences;
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		for (const FWorldBuilderStatement& Statement : ListPlaceKinds(Info.Kind))
		{
			const FString Sentence = WorldBuilderStatementTexts::GetSentence(Document, Catalog, Statement).ToString();
			if (Sentence.TrimStartAndEnd().IsEmpty() || Sentence.Contains(TEXT("{")) || Sentence.Contains(TEXT("}")))
			{
				Sentences.Lines.AddUnique(FString::Printf(TEXT("%s: \"%s\""), *GetKindName(Info.Kind), *Sentence));
			}
		}
	}
	TestTrue(TEXT("Lines without a proper sentence, ") + Sentences.Join(), Sentences.Lines.IsEmpty());
	return true;
}

namespace WorldBuilderAttack4TextsPrivate
{
	int32 AddForce(FWorldBuilderDocument& Document, const EWorldBuilderGroupType Type)
	{
		FWorldBuilderGroup Force;
		Force.Type = Type;
		Force.Position = FVector2D(3000.0, 3000.0);
		Force.FirstMinutes = Type == EWorldBuilderGroupType::Own ? 0.f : 1.f;
		Force.Units.Add({UnitId, 2});
		return Document.AddGroup(Force);
	}

	/** @return A mission with one thing of every sort that a field can name. */
	TSharedRef<FWorldBuilderDocument> MakeRichMission()
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		const int32 Quads = Document->Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		Document->Header.Type = EWorldBuilderMapType::Mission;
		Document->Header.Starts.Add({FVector2D::ZeroVector, 0.f});
		FWorldBuilderMission& Mission = Document->Mission;
		for (const EWorldBuilderRegionShape Shape : {EWorldBuilderRegionShape::None, EWorldBuilderRegionShape::Circle, EWorldBuilderRegionShape::Box})
		{
			FWorldBuilderPoint& Point = Mission.Points.AddDefaulted_GetRef();
			Point.Key = Document->TakeKey();
			Point.Name = FString::Printf(TEXT("Place %d"), Mission.Points.Num());
			Point.Shape = Shape;
			Point.HalfSize = Point.GetIsRegion() ? FVector2D(1000.0, 1000.0) : FVector2D::ZeroVector;
		}
		for (const EWorldBuilderGroupType Type : {EWorldBuilderGroupType::Guard, EWorldBuilderGroupType::AttackWave, EWorldBuilderGroupType::Own})
		{
			(void)AddForce(*Document, Type);
		}
		for (const EWorldBuilderObjectiveKind Kind : {EWorldBuilderObjectiveKind::Survive, EWorldBuilderObjectiveKind::ByTrigger})
		{
			FWorldBuilderObjective& Objective = Mission.Objectives.AddDefaulted_GetRef();
			Objective.Title = FString::Printf(TEXT("Goal %d"), Mission.Objectives.Num());
			Objective.Kind = Kind;
			Objective.Minutes = 5.f;
		}
		for (int32 Type = 0; Type < static_cast<int32>(EWorldBuilderVariableType::Count); ++Type)
		{
			FWorldBuilderVariable& Variable = Mission.Variables.AddDefaulted_GetRef();
			Variable.Id = Type + 1;
			Variable.Name = FString::Printf(TEXT("Variable %d"), Type + 1);
			Variable.Type = static_cast<EWorldBuilderVariableType>(Type);
		}
		return Document;
	}

	/** One value that the screen offers for a field, in a trigger of its own. */
	struct FOffer
	{
		FWorldBuilderStatementPlace Place;
		EField Field = EField::Count;
		int32 Key = INDEX_NONE;
	};

	/** Makes a trigger for each value that is offered for each field of each kind of line. */
	class FOfferMaker
	{
	public:
		FOfferMaker(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog)
			: M_Document(Document)
			, M_Catalog(Catalog)
		{
		}

		void AddKind(const EKind Kind)
		{
			FWorldBuilderTrigger Host = WorldBuilderTriggerTestParts::MakeTrigger(1,
				{WorldBuilderStatements::Make(EKind::BaseAttacked)}, {WorldBuilderStatements::Make(EKind::CreateUnits)});
			Host.Actions[0].UnitId = UnitId;
			Host.Actions[0].PointKey = M_Document.Mission.Points[0].Key;
			WorldBuilderOwnIds::Give(Host);
			const bool bIsSpecial = not WorldBuilderObjectiveTriggers::GetIsAllowed(Host, EWorldBuilderTriggerPart::Main, Kind);
			const ERole Role = WorldBuilderStatements::Get(Kind).Role;
			if (bIsSpecial || Role == ERole::Number || WorldBuilderBlocks::GetIsMark(Kind))
			{
				return;
			}
			if (Role == ERole::Event)
			{
				Host.Events.Reset();
			}
			// One kind is enough for the many ways to find a place.
			const TArray<FWorldBuilderStatement> Ways = ListPlaceKinds(Kind);
			for (const FWorldBuilderStatement& Way : Ways)
			{
				if (Kind == EKind::PingPlace || &Way == &Ways[0])
				{
					AddFields(Host, Way, {Role, Host.GetStatements(Role).Num(), EWorldBuilderTriggerPart::Main});
				}
			}
		}

		TArray<FOffer> Offers;
		TArray<FWorldBuilderTrigger> Triggers;

	private:
		void AddFields(const FWorldBuilderTrigger& Host, const FWorldBuilderStatement& Way, const FWorldBuilderStatementPlace& Place)
		{
			WorldBuilderStatements::ForEachField(Way, [&](const FWorldBuilderFieldInfo& Info)
			{
				if (WorldBuilderFields::GetType(Info.Field) != EWorldBuilderFieldType::Key)
				{
					return;
				}
				TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(M_Document, M_Catalog, Info.Field, &Host);
				Choices.Append(WorldBuilderTriggerChoices::ListOfMatch(M_Document, Host, Place, Way.Kind, Info.Field));
				for (const FWorldBuilderTriggerChoice& Choice : Choices)
				{
					AddOffer(Host, Way, {Place, Info.Field, Choice.Key});
				}
			});
		}

		void AddOffer(const FWorldBuilderTrigger& Host, const FWorldBuilderStatement& Way, const FOffer& Offer)
		{
			// The map has one trigger already.
			constexpr int32 FirstId = 2;
			FWorldBuilderTrigger& Trigger = Triggers.Add_GetRef(Host);
			Trigger.Id = Triggers.Num() - 1 + FirstId;
			FWorldBuilderStatement Line = Way;
			Line.SetKey(Offer.Field, Offer.Key);
			Trigger.GetStatements(Offer.Place.Role).Add(Line);
			Offers.Add(Offer);
		}

		const FWorldBuilderDocument& M_Document;
		const UWorldBuilderCatalog& M_Catalog;
	};
}

namespace WorldBuilderAttack4TextsPrivate
{
	/** Offers everything for the lines of one role, saves and loads the map, and notes what reads differently then. */
	void CompareOffers(const UWorldBuilderCatalog& Catalog, const ERole Role, int32& OutOffers, FFindings& OutFindings)
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeRichMission();
		Document->Mission.Triggers.Add(WorldBuilderTriggerTestParts::MakeTrigger(1, {WorldBuilderStatements::Make(EKind::MatchStarts)}, {}));
		FOfferMaker Maker(*Document, Catalog);
		for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
		{
			if (Info.Role == Role)
			{
				Maker.AddKind(Info.Kind);
			}
		}
		OutOffers = Maker.Offers.Num();
		Document->Mission.Triggers.Append(Maker.Triggers);
		const int32 Count = Document->Mission.Triggers.Num();
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
		if (not Loaded.IsValid() || Loaded->Mission.Triggers.Num() != Count)
		{
			OutFindings.Lines.Add(FString::Printf(TEXT("the map with %d triggers does not load: %s"), Count, *Error.ToString()));
			return;
		}
		for (int32 Index = 0; Index < Maker.Offers.Num(); ++Index)
		{
			const FOffer& Offer = Maker.Offers[Index];
			const FWorldBuilderTrigger& Old = Document->Mission.Triggers[Index + 1];
			const FWorldBuilderTrigger& New = Loaded->Mission.Triggers[Index + 1];
			const FWorldBuilderStatement& OldLine = Old.GetStatements(Role)[Offer.Place.Index];
			const TArray<FWorldBuilderStatement>& NewLines = New.GetStatements(Role);
			const FString Before = WorldBuilderStatementTexts::GetSentence(*Document, Catalog, OldLine, &Old).ToString();
			const FString After = NewLines.IsValidIndex(Offer.Place.Index)
				                      ? WorldBuilderStatementTexts::GetSentence(*Loaded, Catalog, NewLines[Offer.Place.Index], &New).ToString()
				                      : FString(TEXT("no line"));
			if (Before != After)
			{
				OutFindings.Lines.Add(FString::Printf(TEXT("%s, field %d: \"%s\" became \"%s\""), *GetKindName(OldLine.Kind),
				                                      static_cast<int32>(Offer.Field), *Before, *After));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4OffersTest, "RTS.WorldBuilder.Attack4.OfferedChoicesSurviveSaving",
	WorldBuilderAttack4TextsPrivate::Flags)

/** Whatever the screen offers for a field reads the same after saving and loading. */
bool FWorldBuilderAttack4OffersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4TextsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	for (const ERole Role : {ERole::Event, ERole::Condition, ERole::Action})
	{
		int32 Offers = 0;
		FFindings Findings;
		CompareOffers(Catalog, Role, Offers, Findings);
		// With more the map would refuse them, and the test has to be split further.
		TestTrue(FString::Printf(TEXT("The %d offered values of role %d fit on one map"), Offers, static_cast<int32>(Role)),
		         Offers > 0 && Offers < WorldBuilderTriggerLimits::MaxTriggers);
		TestTrue(FString::Printf(TEXT("Offered values of role %d that saving loses or changes, %s"), static_cast<int32>(Role), *Findings.Join()),
		         Findings.Lines.IsEmpty());
	}
	return true;
}

#endif
