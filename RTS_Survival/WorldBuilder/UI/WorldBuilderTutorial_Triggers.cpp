// Copyright (C) Bas Blokzijl - All rights reserved.

// What the tutorial of the trigger editor says.

#include "WorldBuilderTutorial.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerTutorial"

namespace WorldBuilderTriggerTutorialPrivate
{
	FWorldBuilderTutorialChapter MakeBasics()
	{
		return {LOCTEXT("Basics", "What a trigger is"), NullOpt, {
			{TEXT("Triggers"), LOCTEXT("BasicsARuleForYourMap", "A rule for your map"),
				LOCTEXT("BasicsARuleForYourMapText",
				        "When an event happens and the conditions are true, the actions run from top to bottom.")},
			{TEXT("TriggerEvent"), LOCTEXT("BasicsEventWhen", "Event: when"),
				LOCTEXT("BasicsEventWhenText",
				        "Such as: units enter a region, time has passed, something is destroyed. With several events, any "
				        "one of them is enough.")},
			{TEXT("TriggerCondition"), LOCTEXT("BasicsConditionOnlyIf", "Condition: only if"),
				LOCTEXT("BasicsConditionOnlyIfText",
				        "Looked at when the event happens, such as: it is later than five minutes. A trigger does not "
				        "need any.")},
			{TEXT("TriggerAction"), LOCTEXT("BasicsActionWhat", "Action: what"),
				LOCTEXT("BasicsActionWhatText",
				        "Such as: show a message, send a force, give resources, win the match.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeFirstTrigger()
	{
		return {LOCTEXT("FirstTrigger", "Your first trigger"), NullOpt, {
			{TEXT("TriggerNew"), LOCTEXT("FirstTriggerNewTriggerCtrlT", "1. New trigger (Ctrl + T)"),
				LOCTEXT("FirstTriggerNewTriggerCtrlTText",
				        "Give it a name that says what it does, for example Ambush in the village.")},
			{TEXT("TriggerEvent"), LOCTEXT("FirstTriggerNewEventCtrlE", "2. New event (Ctrl + E)"),
				LOCTEXT("FirstTriggerNewEventCtrlEText",
				        "Choose Units enter a region. When the map has no region yet, press New region, click the map, "
				        "and press Back to the trigger. The region is filled in for you.")},
			{TEXT("TriggerMessage"), LOCTEXT("FirstTriggerNewActionCtrlR", "3. New action (Ctrl + R)"),
				LOCTEXT("FirstTriggerNewActionCtrlRText",
				        "Choose a message and type what the players read.")},
			{TEXT("AttackWave"), LOCTEXT("FirstTriggerAnotherAction", "4. Another action"),
				LOCTEXT("FirstTriggerAnotherActionText",
				        "Send an attack wave: choose the force, or make one with New force.")},
			{TEXT("Play"), LOCTEXT("FirstTriggerTryIt", "5. Try it"),
				LOCTEXT("FirstTriggerTryItText",
				        "Play starts the map. Afterwards Last match on the right shows which triggers ran, and why others "
				        "did not.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeScreen()
	{
		return {LOCTEXT("Screen", "The screen"), NullOpt, {
			{TEXT("TriggerFolder"), LOCTEXT("ScreenLeftAllTriggers", "Left: all triggers"),
				LOCTEXT("ScreenLeftAllTriggersText",
				        "Grey means disabled. The sign ! means that the trigger has a problem. Folders (Ctrl + G) keep a "
				        "long list tidy. The search also finds words inside the lines.")},
			{TEXT("Triggers"), LOCTEXT("ScreenMiddleTheChosenTrigger", "Middle: the chosen trigger"),
				LOCTEXT("ScreenMiddleTheChosenTriggerText",
				        "Each line is a sentence. Click a line to see its values below, or click a value in the sentence "
				        "to change it.")},
			{TEXT("Check"), LOCTEXT("ScreenRightProblems", "Right: problems"),
				LOCTEXT("ScreenRightProblemsText",
				        "Everything that is missing or cannot work. A click takes you to the line.")},
			{TEXT("TriggerCut"), LOCTEXT("ScreenKeys", "Keys"),
				LOCTEXT("ScreenKeysText",
				        "Ctrl + C, X and V copy, cut and paste lines and whole triggers, also to another map. Ctrl + D "
				        "duplicates. Ctrl + Up and Down move a line. F2 renames. The right mouse button opens a menu.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeValues()
	{
		return {LOCTEXT("Values", "Values of a line"), NullOpt, {
			{TEXT("Points"), LOCTEXT("ValuesThingsOfTheMap", "Things of the map"),
				LOCTEXT("ValuesThingsOfTheMapText",
				        "Regions, forces, units, objectives and films are made with the tools of the map. Choose one from "
				        "the list, or click it on the map.")},
			{TEXT("New"), LOCTEXT("ValuesNew", "New ..."),
				LOCTEXT("ValuesNewText",
				        "The last row of each list makes something new. It is the only button while the map has none. "
				        "Back to the trigger returns you to the same line.")},
			{TEXT("TriggerUnits"), LOCTEXT("ValuesTheUnitsJustCreated", "The units just created"),
				LOCTEXT("ValuesTheUnitsJustCreatedText",
				        "Names what the same trigger has created or sent just before, for example to let those units "
				        "attack.")},
			{TEXT("TriggerUnits"), LOCTEXT("ValuesTheUnitThatSetThisOff", "The unit that set this off"),
				LOCTEXT("ValuesTheUnitThatSetThisOffText",
				        "Names the units of the event, such as those that entered the region.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeEventValues()
	{
		return {LOCTEXT("EventValues", "What an event knows"), NullOpt, {
			{TEXT("TriggerEvent"), LOCTEXT("EventValuesShown", "Values below a line"),
				LOCTEXT("EventValuesShownText",
				        "Some events and actions know more, such as who was attacked and by whom. The button on the line, "
				        "for example 4 values, shows them.")},
			{TEXT("TriggerAction"), LOCTEXT("EventValuesUse", "Use them"),
				LOCTEXT("EventValuesUseText",
				        "With an action chosen, From the event beside its fields lists what fits. One click on Use fills "
				        "it in.")},
			{TEXT("Check"), LOCTEXT("EventValuesUnknown", "Not always known"),
				LOCTEXT("EventValuesUnknownText",
				        "A trigger with several events may be set off by one that does not know the value. Then the "
				        "action is skipped, unless you fill in If unknown. A question mark shows which actions that can "
				        "happen to.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeAnyUnit()
	{
		return {LOCTEXT("AnyUnit", "Any unit, and what players do"), NullOpt, {
			{TEXT("TriggerUnits"), LOCTEXT("AnyUnitEvents", "Any unit"),
				LOCTEXT("AnyUnitEventsText",
				        "Any unit is destroyed, is attacked, enters or leaves a region: happens once for every single "
				        "unit, also for those made in the match. The event itself asks whose and which units.")},
			{TEXT("TriggerVariable"), LOCTEXT("AnyUnitCount", "Kill twenty tanks"),
				LOCTEXT("AnyUnitCountText",
				        "Any unit is destroyed, a tank of the enemy: add 1 to a variable. Turn off Maximum number of "
				        "runs, or only the first one counts.")},
			{TEXT("TriggerCondition"), LOCTEXT("AnyUnitMatches", "Look closer"),
				LOCTEXT("AnyUnitMatchesText",
				        "The condition A unit matches looks at the unit that set the trigger off, or at its attacker.")},
			{TEXT("TriggerResources"), LOCTEXT("AnyUnitDeeds", "What players do"),
				LOCTEXT("AnyUnitDeedsText",
				        "Building, training, research, scavenging and strikes are events too. Most can happen when it "
				        "starts, is finished or is cancelled.")}
		}};
	}

	FWorldBuilderTutorialChapter MakePlaces()
	{
		return {LOCTEXT("Places", "Where it happens"), NullOpt, {
			{TEXT("Points"), LOCTEXT("PlacesChoose", "Choose a place"),
				LOCTEXT("PlacesChooseText",
				        "Click the place in an action. The list has your points and regions, and below Found in the match "
				        "the ways to let the match find one.")},
			{TEXT("Map"), LOCTEXT("PlacesRandom", "Random"),
				LOCTEXT("PlacesRandomText",
				        "Somewhere in a region, or somewhere between two points. It is another place each time.")},
			{TEXT("Points"), LOCTEXT("PlacesLine", "On a line"),
				LOCTEXT("PlacesLineText",
				        "Two points make a line. The action happens where that line comes closest to a third point or to "
				        "a unit. Use it to let reinforcements arrive at the edge of the map nearest to the fight.")},
			{TEXT("TriggerUnits"), LOCTEXT("PlacesUnit", "At a unit"),
				LOCTEXT("PlacesUnitText",
				        "Take one that you placed on the map, or describe it: whose it is, its type, its region, its "
				        "health and whether it fights. When no unit fits, the action does nothing.")},
			{TEXT("Redo"), LOCTEXT("PlacesSame", "The same place again"),
				LOCTEXT("PlacesSameText",
				        "Lets the next action use the place that was just found, for example to flash it on the minimap.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeRuns()
	{
		return {LOCTEXT("Runs", "When a trigger runs"), NullOpt, {
			{TEXT("TriggerEnable"), LOCTEXT("RunsOnAndOff", "On and off"),
				LOCTEXT("RunsOnAndOffText",
				        "A disabled trigger is not used at all. One that is only off at the start waits until another "
				        "trigger turns it on.")},
			{TEXT("Redo"), LOCTEXT("RunsAgain", "Again"),
				LOCTEXT("RunsAgainText",
				        "Maximum number of runs says how often. When it is off, the trigger runs every time, and you "
				        "set the shortest time until it runs again.")},
			{TEXT("TriggerTime"), LOCTEXT("RunsWait", "Wait"),
				LOCTEXT("RunsWaitText",
				        "Wait stops only this trigger. The actions below it run when the time is over.")},
			{TEXT("Triggers"), LOCTEXT("RunsTriggersForTriggers", "Triggers for triggers"),
				LOCTEXT("RunsTriggersForTriggersText",
				        "A trigger can run another one, turn it on or turn it off. New trigger in the list makes one and "
				        "stays on this line.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeVariables()
	{
		return {LOCTEXT("Variables", "Variables"), NullOpt, {
			{TEXT("TriggerVariable"), LOCTEXT("VariablesANumberThatYouName", "A number that you name"),
				LOCTEXT("VariablesANumberThatYouNameText",
				        "Such as Villages freed. Make it with Ctrl + B and give it a value for the start of the match. "
				        "Others hold yes or no, a text, a point, a unit or a timer.")},
			{TEXT("TriggerAction"), LOCTEXT("VariablesCount", "Count"),
				LOCTEXT("VariablesCountText",
				        "Three triggers each add 1. A fourth has the event Variable reaches a number, with 3.")},
			{TEXT("TriggerAction"), LOCTEXT("VariablesCalculate", "Calculate"),
				LOCTEXT("VariablesCalculateText",
				        "The sign beside a number lets the match work it out: a variable, a random number, another one "
				        "for each difficulty, or a row of steps such as wave x 2 + 1.")},
			{TEXT("TriggerMessage"), LOCTEXT("VariablesInTexts", "In texts"),
				LOCTEXT("VariablesInTextsText",
				        "Insert a variable puts its present number into a message or title.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeBranches()
	{
		return {LOCTEXT("Branches", "If, Then, Else"), NullOpt, {
			{TEXT("TriggerBranch"), LOCTEXT("BranchesTwoWays", "Two ways"),
				LOCTEXT("BranchesTwoWaysText",
				        "Add it as an action. When its conditions are true the lines under Then run, otherwise those "
				        "under Else.")},
			{TEXT("TriggerDown"), LOCTEXT("BranchesMoveLinesIntoIt", "Move lines into it"),
				LOCTEXT("BranchesMoveLinesIntoItText",
				        "With the If chosen, a new condition goes into it. Choose Then or Else to add actions there. "
				        "Moving a line with Ctrl + Up or Down also moves it into and out of the If.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeLoops()
	{
		return {LOCTEXT("Loops", "Timers, waits and loops"), NullOpt, {
			{TEXT("TriggerTime"), LOCTEXT("LoopsTimer", "Timers"),
				LOCTEXT("LoopsTimerText",
				        "Make one below Variables. Start a timer lets it run, once or again and again, and A timer ends "
				        "is an event. It needs no clock on the screen: Show a timer adds one.")},
			{TEXT("TriggerTime"), LOCTEXT("LoopsWaitUntil", "Wait until"),
				LOCTEXT("LoopsWaitUntilText",
				        "Stops the trigger until its conditions are true, or until the longest time is over. So one "
				        "trigger can tell a whole scene from top to bottom.")},
			{TEXT("Redo"), LOCTEXT("LoopsRepeat", "Repeat"),
				LOCTEXT("LoopsRepeatText",
				        "A number of times, while something is true, without end, or for each unit that fits. Put a Wait "
				        "into it to spread the rounds over time.")},
			{TEXT("TriggerVariable"), LOCTEXT("LoopsRound", "Round of the loop"),
				LOCTEXT("LoopsRoundText",
				        "A calculated number: 1 in the first round, 2 in the second. Use it to let each wave be larger.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeOrders()
	{
		return {LOCTEXT("Orders", "Orders for units"), NullOpt, {
			{TEXT("TriggerUnits"), LOCTEXT("OrdersWhich", "Any units"),
				LOCTEXT("OrdersWhichText",
				        "Move, patrol, attack a target, enter a building, stop and more, for units of the map, those just "
				        "created or the one that set the trigger off.")},
			{TEXT("TriggerDown"), LOCTEXT("OrdersRow", "One after the other"),
				LOCTEXT("OrdersRowText",
				        "An order replaces the ones before it. Choose After their other orders to make a route of "
				        "several.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeObjectives()
	{
		return {LOCTEXT("Objectives", "Objectives"), NullOpt, {
			{TEXT("Objectives"), LOCTEXT("ObjectivesObjectiveDecidedByATrigger", "Objective decided by a trigger"),
				LOCTEXT("ObjectivesObjectiveDecidedByATriggerText",
				        "In the tool Objectives choose Decided by a trigger, then press New trigger. A trigger for that "
				        "objective opens here, with parts of its own.")},
			{TEXT("TriggerCondition"), LOCTEXT("ObjectivesCompleteObjective", "Complete Objective"),
				LOCTEXT("ObjectivesCompleteObjectiveText",
				        "The conditions are looked at all the time while the objective is open. When they are true, the "
				        "objective is completed and the actions run.")},
			{TEXT("Delete"), LOCTEXT("ObjectivesFailObjective", "Fail Objective"),
				LOCTEXT("ObjectivesFailObjectiveText",
				        "The same for losing it. Without conditions the objective cannot fail.")},
			{TEXT("TriggerEvent"), LOCTEXT("ObjectivesOnObjectiveStart", "On Objective Start"),
				LOCTEXT("ObjectivesOnObjectiveStartText",
				        "What happens when the objective begins. Without a condition under Objective starts when, that is "
				        "at once.")},
			{TEXT("Triggers"), LOCTEXT("ObjectivesOtherObjectives", "Other objectives"),
				LOCTEXT("ObjectivesOtherObjectivesText",
				        "A trigger can also start, complete or fail objectives that it does not belong to.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeFilms()
	{
		return {LOCTEXT("Films", "Films"), NullOpt, {
			{TEXT("Intro"), LOCTEXT("FilmsFlyTheCamera", "Fly the camera"),
				LOCTEXT("FilmsFlyTheCameraText",
				        "Shows a film. Choose one from the list or press New film.")},
			{TEXT("New"), LOCTEXT("FilmsMakeIt", "Make it"),
				LOCTEXT("FilmsMakeItText",
				        "You are taken to the map. Move the camera, press Add a shot from this view, and repeat. Then "
				        "press Back to the trigger.")},
			{TEXT("Play"), LOCTEXT("FilmsPlayAndEdit", "Play and edit"),
				LOCTEXT("FilmsPlayAndEditText",
				        "Play shows the film at once. Edit shots opens it on the map.")},
			{TEXT("TriggerMessage"), LOCTEXT("FilmsTitles", "Titles"),
				LOCTEXT("FilmsTitlesText",
				        "Show a title puts large words on the screen, without a film.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeTemplates()
	{
		return {LOCTEXT("Templates", "Templates"), NullOpt, {
			{TEXT("TriggerTemplates"), LOCTEXT("TemplatesReadyMadeTriggers", "Ready-made triggers"),
				LOCTEXT("TemplatesReadyMadeTriggersText",
				        "An ambush, reinforcements, a boss wave and more. They are ordinary triggers: change what you "
				        "like, and look at them to see how it is done.")},
			{TEXT("Check"), LOCTEXT("TemplatesAfterwards", "Afterwards"),
				LOCTEXT("TemplatesAfterwardsText",
				        "They use the regions and forces that the map has. The problems on the right show what you still "
				        "have to choose.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeTesting()
	{
		return {LOCTEXT("Testing", "Find mistakes"), NullOpt, {
			{TEXT("Check"), LOCTEXT("TestingProblemsFirst", "Problems first"),
				LOCTEXT("TestingProblemsFirstText",
				        "Read the list on the right. A trigger with an error can be left out of the match.")},
			{TEXT("Play"), LOCTEXT("TestingPlayStartingWithThisTrigger", "Play, starting with this trigger"),
				LOCTEXT("TestingPlayStartingWithThisTriggerText",
				        "In the menu of the right mouse button, on mission maps. The match begins with that trigger, so "
				        "you do not have to wait for it.")},
			{TEXT("TriggerTime"), LOCTEXT("TestingLastMatch", "Last match"),
				LOCTEXT("TestingLastMatchText",
				        "Shows after a match when each trigger ran. For one that did not run it shows the condition that "
				        "was false.")},
			{TEXT("TriggerComment"), LOCTEXT("TestingCommentsCtrl", "Comments (Ctrl + /)"),
				LOCTEXT("TestingCommentsCtrlText",
				        "Write down what a trigger is for. Players do not see it.")}
		}};
	}
}

TArray<FWorldBuilderTutorialChapter> WorldBuilderTutorials::MakeForTriggers()
{
	using namespace WorldBuilderTriggerTutorialPrivate;
	return {
		MakeBasics(),
		MakeFirstTrigger(),
		MakeScreen(),
		MakeValues(),
		MakeEventValues(),
		MakePlaces(),
		MakeAnyUnit(),
		MakeRuns(),
		MakeVariables(),
		MakeBranches(),
		MakeLoops(),
		MakeOrders(),
		MakeObjectives(),
		MakeFilms(),
		MakeTemplates(),
		MakeTesting()
	};
}

#undef LOCTEXT_NAMESPACE
