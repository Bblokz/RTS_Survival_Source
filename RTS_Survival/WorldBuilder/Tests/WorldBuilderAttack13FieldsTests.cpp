// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the boxes and sliders of the trigger screen. They are made by the real screen but never drawn: a test puts text
// into a box and tells it that the player typed, and then compares the box with the map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderControls.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderNumberRow.h"
#include "WorldBuilderTriggerTestParts.h"

// Begin and InitScreen need a level and a player; a test puts the parts in their places by itself.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack13Catalog, UWorldBuilderEditor, M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack13Document, UWorldBuilderEditor, M_Document);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderEditor>, GWorldBuilderAttack13Editor, UW_WorldBuilderTriggers, M_Editor);
UE_DEFINE_PRIVATE_MEMBER_PTR(FWorldBuilderTriggerWidgets, GWorldBuilderAttack13Widgets, UW_WorldBuilderTriggers, M_Widgets);
UE_DEFINE_PRIVATE_MEMBER_PTR((void(UPanelWidget&, const FWorldBuilderStatement&, EWorldBuilderField)),
                             GWorldBuilderAttack13AddText, UW_WorldBuilderTriggers, AddTextField);
UE_DEFINE_PRIVATE_MEMBER_PTR((UWorldBuilderField*(UPanelWidget&, const FWorldBuilderStatement&, const FWorldBuilderFieldInfo&)),
                             GWorldBuilderAttack13AddNumber, UW_WorldBuilderTriggers, AddNumberField);
UE_DEFINE_PRIVATE_MEMBER_PTR(void(const FWorldBuilderTrigger&), GWorldBuilderAttack13AddRuns, UW_WorldBuilderTriggers, AddRunFields);
UE_DEFINE_PRIVATE_MEMBER_PTR(void(const FWorldBuilderVariable&), GWorldBuilderAttack13AddStart, UW_WorldBuilderTriggers, AddStartNumber);

namespace WorldBuilderAttack13FieldsPrivate
{
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 TriggerId = 1;
	constexpr int32 SecondsPerMinute = 60;
	constexpr int32 MostReports = 6;

	/** The trigger screen of a mission with one trigger, without a window. */
	struct FScreen
	{
		TSharedRef<FWorldBuilderDocument> Map;
		UWorldBuilderEditor& Editor;
		UW_WorldBuilderTriggers& Screen;

		FScreen()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("WBAttack13"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Screen(*NewObject<UW_WorldBuilderTriggers>(GetTransientPackage()))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
			Editor.*GWorldBuilderAttack13Catalog = Catalog;
			Editor.*GWorldBuilderAttack13Document = Map.ToSharedPtr();
			Editor.GetMission().Begin(*Map, *Catalog, [](FWorldBuilderEdit&&) {});
			Screen.WidgetTree = NewObject<UWidgetTree>(&Screen);
			Screen.*GWorldBuilderAttack13Editor = &Editor;
			Map->Mission.Triggers = {WorldBuilderTriggerTestParts::MakeTrigger(TriggerId, {}, {})};
			Commands().SelectTrigger(TriggerId);
		}

		FWorldBuilderTriggerEditor& Commands() const { return Editor.GetMission().GetTriggers(); }
		FWorldBuilderTrigger& Trigger() const { return Map->Mission.Triggers[0]; }

		/** Makes this the only line of its list, and chooses it. */
		const FWorldBuilderStatement& Choose(const ERole Role, const FWorldBuilderStatement& Line) const
		{
			constexpr int32 First = 0;
			Trigger().GetStatements(Role) = {Line};
			Commands().SelectStatement({Role, First});
			return Trigger().GetStatements(Role)[First];
		}

		UVerticalBox& MakeBody() const { return *Screen.WidgetTree->ConstructWidget<UVerticalBox>(); }

		/** @return What the box of a line shows when the player comes back to it. */
		FString GetShown(const FWorldBuilderStatement& Line) const
		{
			return WorldBuilderVariableTexts::FillNames(Line.Text, Map->Mission.Variables, &Trigger());
		}
	};

	template <typename WidgetType>
	TArray<WidgetType*> FindAll(UPanelWidget& Body)
	{
		TArray<WidgetType*> Found;
		UWidgetTree::ForWidgetAndChildren(&Body, [&Found](UWidget* const Widget)
		{
			if (WidgetType* const Wanted = Cast<WidgetType>(Widget))
			{
				Found.Add(Wanted);
			}
		});
		return Found;
	}

	/** Replaces all that is in the box by what the player types. */
	template <typename BoxType>
	FString TypeOver(BoxType& Box, const FString& Text)
	{
		Box.SetText(FText::FromString(Text));
		Box.OnTextChanged.Broadcast(Box.GetText());
		return Box.GetText().ToString();
	}

	/** @return What is in the text box of the panel after the player typed, or nothing when there is no box. */
	TOptional<FString> TypeText(UPanelWidget& Body, const FString& Text)
	{
		const TArray<UWorldBuilderTextArea*> Areas = FindAll<UWorldBuilderTextArea>(Body);
		const TArray<UWorldBuilderField*> Lines = FindAll<UWorldBuilderField>(Body);
		if (not Areas.IsEmpty())
		{
			return TypeOver(*Areas[0], Text);
		}
		return Lines.IsEmpty() ? TOptional<FString>() : TOptional<FString>(TypeOver(*Lines[0], Text));
	}

	/** @return Words of exactly this length, without a space at the end. */
	FString MakeWords(const int32 Length)
	{
		const FString Part = TEXT("Hold the bridge until help comes. ");
		FString Words;
		while (Words.Len() < Length)
		{
			Words += Part;
		}
		return Words.Left(Length - 1) + TEXT("x");
	}

	/** The slider and boxes of one number. */
	struct FNumberRow
	{
		TArray<UWorldBuilderField*> Boxes;
		TArray<UWorldBuilderSlider*> Sliders;

		explicit FNumberRow(UPanelWidget& Body)
			: Boxes(FindAll<UWorldBuilderField>(Body))
			, Sliders(FindAll<UWorldBuilderSlider>(Body))
		{
		}

		bool GetIsWhole() const { return Sliders.Num() == 1 && (Boxes.Num() == 1 || Boxes.Num() == 2); }
		bool GetIsTime() const { return Boxes.Num() == 2; }

		static void TypeInto(UWorldBuilderField& Box, const FString& Text, const ETextCommit::Type Ending)
		{
			(void)TypeOver(Box, Text);
			Box.OnTextCommitted.Broadcast(Box.GetText(), Ending);
		}

		/** Types a number, or the minutes, the tab key and the seconds. */
		void Type(const int32 Wanted) const
		{
			if (not GetIsTime())
			{
				TypeInto(*Boxes[0], FString::FromInt(Wanted), ETextCommit::OnEnter);
				return;
			}
			TypeInto(*Boxes[0], FString::FromInt(Wanted / SecondsPerMinute), ETextCommit::OnUserMovedFocus);
			TypeInto(*Boxes[1], FString::FromInt(Wanted % SecondsPerMinute), ETextCommit::OnEnter);
		}

		/** @return What the player reads in the boxes. */
		FString Read() const
		{
			const FString First = Boxes[0]->GetText().ToString();
			return GetIsTime() ? First + TEXT(":") + Boxes[1]->GetText().ToString() : First;
		}

		FString Format(const int32 Number) const
		{
			return GetIsTime() ? FString::Printf(TEXT("%d:%02d"), Number / SecondsPerMinute, Number % SecondsPerMinute)
			                   : FString::FromInt(Number);
		}
	};

	/** One number of one kind of line. */
	struct FNumberField
	{
		const FWorldBuilderStatementInfo& Kind;
		FWorldBuilderFieldInfo Info;

		float GetScale() const { return Info.Field == EField::Minutes ? static_cast<float>(SecondsPerMinute) : 1.f; }
		int32 GetInBoxes(const float Value) const { return FMath::RoundToInt32(Value * GetScale()); }
		int32 Get(const FWorldBuilderStatement& Line) const { return GetInBoxes(Line.GetNumber(Info.Field)); }
		FString GetName() const { return FString::Printf(TEXT("\"%s\", %s"), *Kind.Name.ToString(), *Info.Label.ToString()); }
	};

	/** @return Every number that a line of an event, condition or action can have. */
	TArray<FNumberField> ListNumbers()
	{
		TArray<FNumberField> Numbers;
		for (const FWorldBuilderStatementInfo& Kind : WorldBuilderStatements::GetAll())
		{
			if (Kind.Role == ERole::Number)
			{
				continue;
			}
			WorldBuilderStatements::ForEachField(Kind.Default, [&Numbers, &Kind](const FWorldBuilderFieldInfo& Info)
			{
				if (WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Number)
				{
					Numbers.Add({Kind, Info});
				}
			});
		}
		return Numbers;
	}

	FNumberRow MakeRow(const FScreen& Test, const FNumberField& Number, const FWorldBuilderStatement& Line)
	{
		UVerticalBox& Body = Test.MakeBody();
		(void)(Test.Screen.*GWorldBuilderAttack13AddNumber)(Body, Line, Number.Info);
		return FNumberRow(Body);
	}

	/** Calls the test for the row of each number, and writes down what it says is wrong. */
	void CheckRows(FAutomationTestBase& Test, const TFunctionRef<FString(const FScreen&, const FNumberField&, const FNumberRow&,
	                                                                     const FWorldBuilderStatement&)> Check)
	{
		const FScreen Screen;
		int32 Checked = 0;
		int32 Wrong = 0;
		for (const FNumberField& Number : ListNumbers())
		{
			const FWorldBuilderStatement& Line = Screen.Choose(Number.Kind.Role, Number.Kind.Default);
			const FNumberRow Row = MakeRow(Screen, Number, Line);
			const FString Problem = Row.GetIsWhole() ? Check(Screen, Number, Row, Line) : FString(TEXT("the row has no slider or boxes"));
			++Checked;
			Wrong += Problem.IsEmpty() ? 0 : 1;
			if (not Problem.IsEmpty() && Wrong <= MostReports)
			{
				Test.AddError(FString::Printf(TEXT("%s: %s"), *Number.GetName(), *Problem));
			}
		}
		constexpr int32 LeastNumbers = 20;
		Test.TestTrue(FString::Printf(TEXT("There are numbers to try: %d"), Checked), Checked > LeastNumbers);
		Test.TestEqual(TEXT("Numbers whose controls are wrong"), Wrong, 0);
	}

	/** @return Numbers for the boxes: the limits, just past them, and some between them. */
	TArray<int32> ListSamples(const FNumberField& Number, const bool bIsTime, FRandomStream& Random)
	{
		constexpr int32 Between = 4;
		constexpr int32 MostLetters = 6;
		constexpr int32 LongestTime = 5999;
		const int32 Least = Number.GetInBoxes(Number.Info.Min);
		const int32 Most = Number.GetInBoxes(Number.Info.Max);
		TArray<int32> Samples = {Most, Least, Most + 1, Least - 1, Most - 1, Least + 1};
		for (int32 Count = 0; Count < Between; ++Count)
		{
			Samples.Add(Random.RandRange(Least, Most));
		}
		return Samples.FilterByPredicate([&](const int32 Sample)
		{
			// A box without room for the number, or one that takes no sign, is another matter.
			const bool bFits = FString::FromInt(Sample).Len() <= MostLetters && (Sample >= 0 || Number.Info.Min < 0.f);
			return bFits && (not bIsTime || Sample <= LongestTime);
		});
	}
}

/**
 * A message with three names of the event in it: "[Destroyed unit or building]" takes 28 letters in the box and 8 in the map,
 * so the box lets the player type that much more. The player writes a longer message without the names instead. The box shows
 * all of it, but its end is gone from the map: nothing says so until the message comes up in the match without its last words.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13LongMessageTest, "RTS.WorldBuilder.Attack13.TheMapKeepsWhatTheMessageBoxShows",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13LongMessageTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	const FScreen Test;
	const FString Name = WorldBuilderVariableTexts::MakeMark(WorldBuilderVariableTexts::GetIdOfEvent(WorldBuilderFields::Cause));
	Test.Trigger().Events = {WorldBuilderTriggerTestParts::MakeStatement(EKind::AnyLost)};
	const FWorldBuilderStatement& Line = Test.Choose(ERole::Action,
		WorldBuilderTriggerTestParts::MakeMessage(*FString::Printf(TEXT("Lost: %s, %s and %s"), *Name, *Name, *Name)));
	UVerticalBox& Body = Test.MakeBody();
	(Test.Screen.*GWorldBuilderAttack13AddText)(Body, Line, EField::Text);

	const TOptional<FString> Short = TypeText(Body, TEXT("Hold on"));
	if (not TestTrue(TEXT("A short message gets into the map"), Short.IsSet() && Line.Text.Equals(TEXT("Hold on"))))
	{
		return false;
	}
	constexpr int32 LongerThanAny = 600;
	const FString InBox = TypeText(Body, MakeWords(LongerThanAny)).Get(FString());
	const FString InMap = Test.GetShown(Line);
	TestTrue(TEXT("The box takes a message of the usual length"), InBox.Len() >= WorldBuilderTriggerLimits::MaxMessageLength);
	TestTrue(FString::Printf(TEXT("The box shows %d letters and the map keeps %d; the lost end is \"%s\""), InBox.Len(), InMap.Len(),
	                         *InBox.RightChop(InMap.Len())), InBox.Equals(InMap, ESearchCase::CaseSensitive));
	return true;
}

/**
 * The other way round: the thirteenth variable of a map is called "x". "[x]" takes three letters in the box and four in the
 * map. The player ends a full message with the three scores. The box shows them all, but the last one is gone from the map.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13ShortNameTest, "RTS.WorldBuilder.Attack13.TheMapKeepsShortNamesInAFullMessage",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13ShortNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	const FScreen Test;
	constexpr int32 VariableId = 13;
	FWorldBuilderVariable& Score = Test.Map->Mission.Variables.AddDefaulted_GetRef();
	Score.Id = VariableId;
	Score.Name = TEXT("x");
	const FWorldBuilderStatement& Line = Test.Choose(ERole::Action, WorldBuilderTriggerTestParts::MakeMessage(TEXT("Score")));
	UVerticalBox& Body = Test.MakeBody();
	(Test.Screen.*GWorldBuilderAttack13AddText)(Body, Line, EField::Text);

	(void)TypeText(Body, TEXT("Score: [x]"));
	if (not TestTrue(TEXT("The name gets into the map as the variable"), WorldBuilderVariableTexts::ListIds(Line.Text) == TArray<int32>{VariableId}))
	{
		return false;
	}
	const FString Scores = TEXT(" [x][x][x]");
	const FString Typed = MakeWords(WorldBuilderTriggerLimits::MaxMessageLength - Scores.Len()) + Scores;
	const FString InBox = TypeText(Body, Typed).Get(FString());
	const FString InMap = Test.GetShown(Line);
	TestTrue(FString::Printf(TEXT("The end of the message is \"%s\" in the box and \"%s\" in the map"), *InBox.Right(Scores.Len()),
	                         *InMap.Right(Scores.Len())), InBox.Equals(InMap, ESearchCase::CaseSensitive));
	return true;
}

/** Every other box for words, such as a title, a date or the words instead of an unknown name: it stops where the map stops. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13TextBoxesTest, "RTS.WorldBuilder.Attack13.EveryTextBoxStopsWhereTheMapStops",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13TextBoxesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	constexpr int32 LongerThanAny = 600;
	const FString Typed = MakeWords(LongerThanAny);
	const FScreen Test;
	int32 Boxes = 0;
	for (const FWorldBuilderStatementInfo& Kind : WorldBuilderStatements::GetAll())
	{
		for (const FWorldBuilderFieldInfo& Info : Kind.Fields)
		{
			if (Kind.Role == ERole::Number || WorldBuilderFields::GetType(Info.Field) != EWorldBuilderFieldType::Text)
			{
				continue;
			}
			// Such a line only exists in the trigger of an objective; an ordinary one drops it with the first change.
			Test.Trigger().bIsForObjective = WorldBuilderObjectiveTriggers::GetIsSpecial(Kind.Kind);
			const FWorldBuilderStatement& Line = Test.Choose(Kind.Role, Kind.Default);
			UVerticalBox& Body = Test.MakeBody();
			(Test.Screen.*GWorldBuilderAttack13AddText)(Body, Line, Info.Field);
			const FString InBox = TypeText(Body, Typed).Get(FString());
			const FString InMap = Line.GetText(Info.Field);
			++Boxes;
			TestTrue(FString::Printf(TEXT("\"%s\", %s: %d letters in the box, %d in the map"), *Kind.Name.ToString(), *Info.Label.ToString(),
			                         InBox.Len(), InMap.Len()), not InBox.IsEmpty() && InBox.Equals(InMap, ESearchCase::CaseSensitive));
		}
	}
	constexpr int32 LeastBoxes = 5;
	TestTrue(FString::Printf(TEXT("There are boxes to try: %d"), Boxes), Boxes > LeastBoxes);
	return true;
}

/** The player types numbers and times, with the tab key between minutes and seconds: also the limits and what lies past them. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13NumbersTest, "RTS.WorldBuilder.Attack13.EveryNumberBoxTakesWhatIsTyped",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13NumbersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	constexpr int32 Seed = 1301;
	AddInfo(FString::Printf(TEXT("Seed %d"), Seed));
	FRandomStream Random(Seed);
	CheckRows(*this, [&Random](const FScreen& Screen, const FNumberField& Number, const FNumberRow& Row, const FWorldBuilderStatement& Line)
	{
		for (const int32 Sample : ListSamples(Number, Row.GetIsTime(), Random))
		{
			Row.Type(Sample);
			const int32 Wanted = FMath::Clamp(Sample, Number.GetInBoxes(Number.Info.Min), Number.GetInBoxes(Number.Info.Max));
			const FString Again = MakeRow(Screen, Number, Line).Read();
			if (Number.Get(Line) != Wanted || Row.Read() != Row.Format(Wanted) || Again != Row.Format(Wanted))
			{
				return FString::Printf(TEXT("typed %s, expected %s; the boxes show %s, the map has %s and later the boxes show %s"),
				                       *Row.Format(Sample), *Row.Format(Wanted), *Row.Read(), *Row.Format(Number.Get(Line)), *Again);
			}
		}
		return FString();
	});
	return true;
}

/** The player pulls a slider to both ends and to places between them: the boxes and the map say the same. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13SlidersTest, "RTS.WorldBuilder.Attack13.EverySliderReachesItsEnds",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13SlidersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	constexpr int32 Seed = 1302;
	AddInfo(FString::Printf(TEXT("Seed %d"), Seed));
	FRandomStream Random(Seed);
	CheckRows(*this, [&Random](const FScreen&, const FNumberField& Number, const FNumberRow& Row, const FWorldBuilderStatement& Line)
	{
		UWorldBuilderSlider& Slider = *Row.Sliders[0];
		const float Left = Slider.GetMinValue();
		const float Right = Slider.GetMaxValue();
		const float Middle = Random.FRandRange(Left, Right);
		for (const float Place : {Right, Middle, Left})
		{
			Slider.SetValue(Place);
			Slider.OnMouseCaptureEnd.Broadcast();
			const int32 InMap = Number.Get(Line);
			const bool bIsRight = Place == Middle ? FMath::Abs(Line.GetNumber(Number.Info.Field) - Place) <= Number.Info.Step
				: InMap == Number.GetInBoxes(Place);
			if (not bIsRight || Row.Read() != Row.Format(InMap))
			{
				return FString::Printf(TEXT("the slider goes from %g to %g and is pulled to %g; the map has %s and the boxes show %s"),
				                       Left, Right, Place, *Row.Format(InMap), *Row.Read());
			}
		}
		return FString();
	});
	return true;
}

/** Letters, an empty box, a point or a sign in the middle, and Escape: the old number comes back, and the map stays as it is. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13NonsenseTest, "RTS.WorldBuilder.Attack13.NonsenseInANumberBoxChangesNothing",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13NonsenseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	CheckRows(*this, [](const FScreen&, const FNumberField& Number, const FNumberRow& Row, const FWorldBuilderStatement& Line)
	{
		const FString Shown = Row.Read();
		const int32 Before = Number.Get(Line);
		const auto GetIsSame = [&] { return Number.Get(Line) == Before && Row.Read() == Shown; };
		for (const TCHAR* const Typed : {TEXT("x"), TEXT("1."), TEXT("-"), TEXT("1-"), TEXT("+3")})
		{
			FNumberRow::TypeInto(*Row.Boxes[0], Typed, ETextCommit::OnEnter);
			if (not GetIsSame())
			{
				return FString::Printf(TEXT("typed \"%s\" over %s; now the boxes show %s"), Typed, *Shown, *Row.Read());
			}
		}
		for (UWorldBuilderField* const Box : Row.Boxes)
		{
			FNumberRow::TypeInto(*Box, TEXT("7"), ETextCommit::OnCleared);
			if (not GetIsSame())
			{
				return FString::Printf(TEXT("Escape while typing over %s; now the boxes show %s"), *Shown, *Row.Read());
			}
		}
		return FString();
	});
	return true;
}

/** The numbers of a trigger and of a variable: how often it runs, its pause, and a start value below zero. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13RunsTest, "RTS.WorldBuilder.Attack13.RunsPauseAndStartTakeTheirLimits",
	WorldBuilderAttack13FieldsPrivate::Flags)

bool FWorldBuilderAttack13RunsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13FieldsPrivate;
	const FScreen Test;
	FWorldBuilderTriggerWidgets& Widgets = Test.Screen.*GWorldBuilderAttack13Widgets;
	Widgets.Fields = Test.Screen.WidgetTree->ConstructWidget<UScrollBox>();
	Test.Trigger().MaxRuns = 2;
	(Test.Screen.*GWorldBuilderAttack13AddRuns)(Test.Trigger());
	const TArray<UWorldBuilderField*> Boxes = FindAll<UWorldBuilderField>(*Widgets.Fields);
	constexpr int32 BoxesOfTrigger = 3;
	if (not TestEqual(TEXT("Boxes for the runs, the minutes and the seconds"), Boxes.Num(), BoxesOfTrigger))
	{
		return false;
	}
	const auto Type = [](UWorldBuilderField& Box, const TCHAR* const Text) { FNumberRow::TypeInto(Box, Text, ETextCommit::OnEnter); };
	Type(*Boxes[0], TEXT("99999"));
	TestEqual(TEXT("The most runs in the map"), Test.Trigger().MaxRuns, WorldBuilderTriggerLimits::MostMaxRuns);
	TestEqual(TEXT("The most runs in the box"), Boxes[0]->GetText().ToString(), FString::FromInt(WorldBuilderTriggerLimits::MostMaxRuns));
	Type(*Boxes[1], TEXT("99"));
	Type(*Boxes[2], TEXT("59"));
	TestEqual(TEXT("The longest pause in seconds"), Test.Trigger().PauseSeconds, WorldBuilderTriggerLimits::MaxPauseSeconds);
	Type(*Boxes[1], TEXT("0"));
	Type(*Boxes[2], TEXT("0"));
	TestEqual(TEXT("The shortest pause in seconds"), Test.Trigger().PauseSeconds, WorldBuilderTriggerLimits::MinPauseSeconds);
	TestEqual(TEXT("The shortest pause in the box"), Boxes[2]->GetText().ToString(), FString(TEXT("01")));

	Test.Map->Mission.Variables = {{TriggerId, TEXT("Score")}};
	Test.Commands().SelectVariable(TriggerId);
	Widgets.Fields = Test.Screen.WidgetTree->ConstructWidget<UScrollBox>();
	(Test.Screen.*GWorldBuilderAttack13AddStart)(Test.Map->Mission.Variables[0]);
	const TArray<UWorldBuilderField*> Starts = FindAll<UWorldBuilderField>(*Widgets.Fields);
	if (not TestEqual(TEXT("Boxes for the start value"), Starts.Num(), 1))
	{
		return false;
	}
	Type(*Starts[0], TEXT("-99999"));
	TestEqual(TEXT("The least start value"), Test.Map->Mission.Variables[0].Start, -WorldBuilderVariableLimits::MaxValue);
	TestEqual(TEXT("The least start value in the box"), Starts[0]->GetText().ToString(), FString(TEXT("-99999")));
	return true;
}

#endif
