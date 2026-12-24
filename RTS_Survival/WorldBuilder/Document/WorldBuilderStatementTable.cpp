// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStatementTable.h"

#include "WorldBuilderDocument.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderVariable.h"
#include "WorldBuilderVariableText.h"

#define LOCTEXT_NAMESPACE "WorldBuilderStatements"

namespace WorldBuilderStatementTablePrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EField = EWorldBuilderField;

	FWorldBuilderFieldInfo MakeField(const EField Field, const FText& Label)
	{
		FWorldBuilderFieldInfo Info;
		Info.Field = Field;
		Info.Label = Label;
		return Info;
	}

	FWorldBuilderFieldInfo MakeNumber(const EField Field, const FText& Label, const float Min, const float Max, const float Step)
	{
		FWorldBuilderFieldInfo Info = MakeField(Field, Label);
		Info.Min = Min;
		Info.Max = Max;
		Info.Step = Step;
		return Info;
	}

	FWorldBuilderFieldInfo MakeMinutes(const float Min)
	{
		constexpr float Step = 0.5f;
		constexpr float UsefulMinutes = 30.f;
		FWorldBuilderFieldInfo Info = MakeNumber(EField::Minutes, LOCTEXT("Minutes", "Time"), Min, WorldBuilderTriggerLimits::MaxMinutes, Step);
		Info.SliderMax = UsefulMinutes;
		return Info;
	}

	FWorldBuilderFieldInfo MakeSeconds(const FText& Label)
	{
		constexpr float Step = 1.f;
		constexpr float UsefulSeconds = 120.f;
		FWorldBuilderFieldInfo Info = MakeNumber(EField::Seconds, Label, 1.f, WorldBuilderTriggerLimits::MaxSeconds, Step);
		Info.SliderMax = UsefulSeconds;
		return Info;
	}

	FWorldBuilderFieldInfo MakeAmount()
	{
		constexpr float Step = 50.f;
		return MakeNumber(EField::Amount, LOCTEXT("Amount", "Amount"), Step, WorldBuilderTriggerLimits::MaxResource, Step);
	}

	FWorldBuilderFieldInfo MakeSide(const FText& Label, const bool bOnlyPlayers)
	{
		FWorldBuilderFieldInfo Info = MakeField(EField::Side, Label);
		Info.bOnlyPlayers = bOnlyPlayers;
		return Info;
	}

	FWorldBuilderFieldInfo MakeRegion() { return MakeField(EField::Region, LOCTEXT("Region", "Region")); }
	FWorldBuilderFieldInfo MakePlace() { return MakeField(EField::Place, LOCTEXT("Place", "Place")); }
	FWorldBuilderFieldInfo MakeTarget() { return MakeField(EField::Target, LOCTEXT("Target", "Target")); }
	FWorldBuilderFieldInfo MakeForce() { return MakeField(EField::Force, LOCTEXT("Force", "Force")); }
	FWorldBuilderFieldInfo MakeObjective() { return MakeField(EField::Objective, LOCTEXT("Objective", "Objective")); }
	FWorldBuilderFieldInfo MakeTrigger() { return MakeField(EField::Trigger, LOCTEXT("Trigger", "Trigger")); }
	FWorldBuilderFieldInfo MakeResource() { return MakeField(EField::Resource, LOCTEXT("Resource", "Resource")); }
	FWorldBuilderFieldInfo MakeVariable() { return MakeField(EField::Variable, LOCTEXT("Variable", "Variable")); }
	FWorldBuilderFieldInfo MakeCompare() { return MakeField(EField::Compare, LOCTEXT("Compare", "Compare")); }
	FWorldBuilderFieldInfo MakeUnit() { return MakeField(EField::Unit, LOCTEXT("Unit", "Unit")); }
	FWorldBuilderFieldInfo MakeAttackers() { return MakeField(EField::Attackers, LOCTEXT("Attackers", "Force")); }

	FWorldBuilderFieldInfo MakeSideOwner()
	{
		constexpr bool bOnlyPlayers = false;
		return MakeSide(LOCTEXT("WhoseUnits", "Whose units"), bOnlyPlayers);
	}

	/** How much of something is left. */
	FWorldBuilderFieldInfo MakeShare()
	{
		constexpr float Step = 5.f;
		constexpr float MostPercent = 100.f;
		return MakeNumber(EField::Percent, LOCTEXT("Share", "Less than"), Step, MostPercent, Step);
	}

	/** A number of units of a whole side. */
	FWorldBuilderFieldInfo MakeSideCount()
	{
		constexpr float MostUseful = 50.f;
		FWorldBuilderFieldInfo Info = MakeNumber(EField::Number, LOCTEXT("SideCount", "Units"), 0.f, WorldBuilderTriggerLimits::MaxSideUnits, 1.f);
		Info.SliderMax = MostUseful;
		return Info;
	}

	FWorldBuilderFieldInfo MakeMarkIcon() { return MakeField(EField::Icon, LOCTEXT("MarkIcon", "Icon")); }

	/** What a statement about the light changes, with the limits of the light panel; shares are in percent. */
	TArray<FWorldBuilderFieldInfo> MakeLightFields()
	{
		using namespace WorldBuilderLightLimits;
		constexpr float FullCircle = 360.f;
		constexpr float ToPercent = 100.f;
		constexpr float PercentStep = 5.f;
		return {
			MakeNumber(EField::Seconds, LOCTEXT("LightSeconds", "How long"), 1.f, WorldBuilderTriggerLimits::MaxLightSeconds, 1.f),
			MakeNumber(EField::SunHeight, LOCTEXT("SunHeight", "Sun height"), MinHeight, MaxHeight, 1.f),
			MakeNumber(EField::SunYaw, LOCTEXT("SunYaw", "Sun direction"), 0.f, FullCircle, 1.f),
			MakeNumber(EField::SunBrightness, LOCTEXT("SunBrightness", "Brightness"), MinBrightness * ToPercent,
				MaxBrightness * ToPercent, PercentStep),
			MakeNumber(EField::MapFog, LOCTEXT("MapFog", "Fog"), 0.f, MaxFog * ToPercent, PercentStep)
		};
	}

	FWorldBuilderFieldInfo MakeWholeNumber(const FText& Label)
	{
		constexpr float Most = WorldBuilderVariableLimits::MaxValue;
		constexpr float LeastUseful = -10.f;
		constexpr float MostUseful = 50.f;
		FWorldBuilderFieldInfo Info = MakeNumber(EField::Value, Label, -Most, Most, 1.f);
		Info.SliderMin = LeastUseful;
		Info.SliderMax = MostUseful;
		return Info;
	}

	/** Adds the rows of one category of one role. */
	struct FRows
	{
		TArray<FWorldBuilderStatementInfo>& Rows;
		ERole Role;
		FText Category;
		const TCHAR* Icon;
		bool bGivesCause = false;

		/** @return What a new statement of this kind starts with, for the caller to change. */
		FWorldBuilderStatement& Add(const EKind Kind, const FText& Name, const FText& Sentence, const FText& Hint,
		                            TArray<FWorldBuilderFieldInfo> Fields = {}) const
		{
			FWorldBuilderStatementInfo& Row = Rows.AddDefaulted_GetRef();
			Row.Kind = Kind;
			Row.Role = Role;
			Row.Category = Category;
			Row.Icon = Icon;
			Row.Name = Name;
			Row.Sentence = Sentence;
			Row.Hint = Hint;
			Row.Fields = MoveTemp(Fields);
			Row.bGivesCause = bGivesCause;
			Row.Default.Kind = Kind;
			return Row.Default;
		}
	};

	FText GetMatchCategory() { return LOCTEXT("CategoryMatch", "Match"); }
	FText GetUnitsCategory() { return LOCTEXT("CategoryUnits", "Units and buildings"); }
	FText GetObjectivesCategory() { return LOCTEXT("CategoryObjectives", "Objectives"); }
	FText GetPlayersCategory() { return LOCTEXT("CategoryPlayers", "Players"); }
	FText GetTriggersCategory() { return LOCTEXT("CategoryTriggers", "Triggers"); }
	FText GetScreenCategory() { return LOCTEXT("CategoryScreen", "Messages and map"); }
	FText GetVariablesCategory() { return LOCTEXT("CategoryVariables", "Variables"); }
	FText GetAtmosphereCategory() { return LOCTEXT("CategoryAtmosphere", "Atmosphere"); }
	const TCHAR* const AtmosphereIcon = TEXT("Light");
	const TCHAR* const VariableIcon = TEXT("TriggerVariable");
	const TCHAR* const BranchIcon = TEXT("TriggerBranch");

	void AddTimeEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Time = {Rows, ERole::Event, GetMatchCategory(), TEXT("TriggerTime")};
		(void)Time.Add(EKind::MatchStarts, LOCTEXT("MatchStarts", "Match starts"), LOCTEXT("MatchStartsLine", "The match starts"),
			LOCTEXT("MatchStartsHint", "Happens once, right after the intro."));
		Time.Add(EKind::TimePassed, LOCTEXT("TimePassed", "Time has passed"), LOCTEXT("TimePassedLine", "{0} of the match have passed"),
			LOCTEXT("TimePassedHint", "Happens once. The time counts from the end of the intro."), {MakeMinutes(0.f)}).Minutes = 2.f;
		Time.Add(EKind::EveryMinutes, LOCTEXT("EveryMinutes", "Again and again"), LOCTEXT("EveryMinutesLine", "Every {0}"),
			LOCTEXT("EveryMinutesHint", "Happens each time this much time has passed. Turn on \"May happen again\" for the trigger, or it "
				"runs only the first time."), {MakeMinutes(WorldBuilderMissionLimits::MinIntervalMinutes)}).Minutes = 3.f;
	}

	void AddUnitEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = false;
		const FWorldBuilderFieldInfo Side = MakeSide(LOCTEXT("UnitsOf", "Units of"), bOnlyPlayers);
		constexpr bool bGivesCause = true;
		const FRows Units = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits"), bGivesCause};
		(void)Units.Add(EKind::UnitsEnter, LOCTEXT("UnitsEnter", "Units enter a region"), LOCTEXT("UnitsEnterLine", "Units of {0} enter {1}"),
			LOCTEXT("UnitsEnterHint", "Happens when the first soldier or vehicle is in the region, and again after the region was empty."),
			{Side, MakeRegion()});
		(void)Units.Add(EKind::UnitsLeave, LOCTEXT("UnitsLeave", "Units leave a region"),
			LOCTEXT("UnitsLeaveLine", "The last units of {0} leave {1}"),
			LOCTEXT("UnitsLeaveHint", "Happens when nobody of them is left in the region, also when the last one died there."),
			{Side, MakeRegion()});
		(void)Units.Add(EKind::TargetDestroyed, LOCTEXT("TargetDestroyed", "Something is destroyed"),
			LOCTEXT("TargetDestroyedLine", "{0} is destroyed"),
			LOCTEXT("TargetDestroyedHint", "Happens when nothing is left of a building or unit, or of a whole force."), {MakeTarget()});
		(void)Units.Add(EKind::ForceArrived, LOCTEXT("ForceArrived", "A force arrives"), LOCTEXT("ForceArrivedLine", "{0} arrives"),
			LOCTEXT("ForceArrivedHint", "Happens when the first units of the force are on the map, each time that it comes."), {MakeForce()});
		(void)Units.Add(EKind::BaseAttacked, LOCTEXT("BaseAttacked", "The base is attacked"),
			LOCTEXT("BaseAttackedLine", "The base of {0} is attacked"),
			LOCTEXT("BaseAttackedHint", "Happens when something of the owner is hit near their start position, and again after a quiet time. "
				"One of the chosen bases is enough."), {MakeField(EField::Bases, LOCTEXT("WhoseBase", "Whose base"))});
	}

	void AddFightEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bGivesCause = true;
		const FRows Targets = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits"), bGivesCause};
		(void)Targets.Add(EKind::TargetWeakened, LOCTEXT("TargetWeakened", "Something is weakened"),
			LOCTEXT("TargetWeakenedLine", "Less than {1} of {0} is left"),
			LOCTEXT("TargetWeakenedHint", "Looks at the health of a building or vehicle, and at all soldiers and vehicles of a force "
				"together. Happens again after a repair."), {MakeTarget(), MakeShare()});
		(void)Targets.Add(EKind::TargetFights, LOCTEXT("TargetFights", "Something begins to fight"),
			LOCTEXT("TargetFightsLine", "{0} begins to fight"),
			LOCTEXT("TargetFightsHint", "Happens when the first unit of it is in combat, and again after a quiet time."), {MakeTarget()});
		const FRows Sides = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits")};
		Sides.Add(EKind::SideLostAll, LOCTEXT("SideLostAll", "A side has no units left"),
			LOCTEXT("SideLostAllLine", "Nothing is left of the units of {0}"),
			LOCTEXT("SideLostAllHint", "Counts all squads and vehicles, also harvesters and trucks, but no buildings. The side must have had "
				"units before."), {MakeSideOwner()}).Side = EWorldBuilderTriggerSide::Enemy;
		(void)Sides.Add(EKind::CraneTaken, LOCTEXT("CraneTaken", "A supply crane is captured"),
			LOCTEXT("CraneTakenLine", "The supply crane in {1} goes to {0}"),
			LOCTEXT("CraneTakenHint", "Happens when they hold the first supply crane in the region, and again after they lost it."),
			{MakeSideOwner(), MakeRegion()});
		(void)Sides.Add(EKind::SquadEntersBuilding, LOCTEXT("SquadEntersBuilding", "A squad enters a building"),
			LOCTEXT("SquadEntersBuildingLine", "A squad of {0} enters a building in {1}"),
			LOCTEXT("SquadEntersBuildingHint", "Happens when the first squad is inside a building of the region, and again after all of "
				"them were empty."), {MakeSideOwner(), MakeRegion()});
	}

	/** What the players dig out of the ground, and what they run out of. */
	void AddSupplyEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		constexpr bool bGivesCause = true;
		const FRows Units = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits"), bGivesCause};
		(void)Units.Add(EKind::VehicleDugOut, LOCTEXT("VehicleDugOut", "A buried vehicle is dug out"),
			LOCTEXT("VehicleDugOutLine", "A squad of {0} digs out the buried vehicle in {1}"),
			LOCTEXT("VehicleDugOutHint", "Happens for each vehicle that was buried in the region."), {MakeSideOwner(), MakeRegion()});
		const FRows Players = {Rows, ERole::Event, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Players.Add(EKind::ResourcesRunLow, LOCTEXT("ResourcesRunLow", "Resources run low"),
			LOCTEXT("ResourcesRunLowLine", "Less than {1} of the resources in {0} is left"),
			LOCTEXT("ResourcesRunLowHint", "Compares with the resource fields that stood in the region at the start of the match."),
			{MakeRegion(), MakeShare()});
		(void)Players.Add(EKind::ResourcesUsedUp, LOCTEXT("ResourcesUsedUp", "Resources are used up"),
			LOCTEXT("ResourcesUsedUpLine", "The resources in {0} are used up"),
			LOCTEXT("ResourcesUsedUpHint", "All resource fields that stood in the region at the start of the match."), {MakeRegion()});
		(void)Players.Add(EKind::EnergyRunsShort, LOCTEXT("EnergyRunsShort", "Energy runs short"),
			LOCTEXT("EnergyRunsShortLine", "The energy of {0} runs short"),
			LOCTEXT("EnergyRunsShortHint", "Happens when the buildings need more than there is, and again after it was enough. In co-op one of "
				"the two is enough."), {MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers)});
	}

	void AddSupplyConditions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FRows Players = {Rows, ERole::Condition, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Players.Add(EKind::ResourcesAreLow, LOCTEXT("ResourcesAreLow", "Resources are low"),
			LOCTEXT("ResourcesAreLowLine", "Less than {1} of the resources in {0} is left"),
			LOCTEXT("ResourcesAreLowHint", "Compares with the resource fields that stood in the region at the start of the match."),
			{MakeRegion(), MakeShare()});
		(void)Players.Add(EKind::ResourcesAreUsedUp, LOCTEXT("ResourcesAreUsedUp", "Resources are used up"),
			LOCTEXT("ResourcesAreUsedUpLine", "The resources in {0} are used up"),
			LOCTEXT("ResourcesAreUsedUpHint", "All resource fields that stood in the region at the start of the match."), {MakeRegion()});
		(void)Players.Add(EKind::EnergyIsShort, LOCTEXT("EnergyIsShort", "Energy is short"),
			LOCTEXT("EnergyIsShortLine", "The energy of {0} is too low"),
			LOCTEXT("EnergyIsShortHint", "The buildings need more than there is. In co-op one of the two is enough."),
			{MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers)});
	}

	/** Bunkers, guns and towers that squads capture. */
	void AddCaptureRows(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FText Hint = LOCTEXT("CaptureHint", "Bunkers, guns and towers from the capture points of the object list. Supply cranes have "
			"their own.");
		const FRows Events = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Events.Add(EKind::CaptureTaken, LOCTEXT("CaptureTaken", "Something is captured"),
			LOCTEXT("CaptureTakenLine", "Something in {1} is captured by {0}"), Hint, {MakeSideOwner(), MakeRegion()});
		const FRows Conditions = {Rows, ERole::Condition, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Conditions.Add(EKind::CaptureIsHeld, LOCTEXT("CaptureIsHeld", "A capture point is held"),
			LOCTEXT("CaptureIsHeldLine", "A capture point in {1} is held by {0}"), Hint, {MakeSideOwner(), MakeRegion()});
	}

	void AddOtherEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FRows Goals = {Rows, ERole::Event, GetObjectivesCategory(), TEXT("Objectives")};
		(void)Goals.Add(EKind::ObjectiveCompleted, LOCTEXT("ObjectiveCompleted", "Objective completed"),
			LOCTEXT("ObjectiveCompletedLine", "{0} is completed"), LOCTEXT("ObjectiveCompletedHint", "Happens once."), {MakeObjective()});
		(void)Goals.Add(EKind::ObjectiveFailed, LOCTEXT("ObjectiveFailed", "Objective failed"),
			LOCTEXT("ObjectiveFailedLine", "{0} has failed"),
			LOCTEXT("ObjectiveFailedHint", "Only a bonus objective can fail without losing the match."), {MakeObjective()});
		const FRows Players = {Rows, ERole::Event, GetPlayersCategory(), TEXT("TriggerResources")};
		Players.Add(EKind::ResourceReached, LOCTEXT("ResourceReached", "Resource reached"),
			LOCTEXT("ResourceReachedLine", "The storage of {0} holds {1} {2} or more"),
			LOCTEXT("ResourceReachedHint", "Happens when the storage holds this much, and again after it held less. In co-op one of "
				"the two is enough."), {MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers), MakeAmount(), MakeResource()}).Amount = 1000;
		const FRows Triggers = {Rows, ERole::Event, GetTriggersCategory(), TEXT("Triggers")};
		(void)Triggers.Add(EKind::TriggerRan, LOCTEXT("TriggerRan", "Another trigger ran"), LOCTEXT("TriggerRanLine", "{0} has run"),
			LOCTEXT("TriggerRanHint", "Happens each time that the other trigger has started its actions."), {MakeTrigger()});
		const FRows Variables = {Rows, ERole::Event, GetVariablesCategory(), VariableIcon};
		(void)Variables.Add(EKind::VariableReaches, LOCTEXT("VariableReaches", "Variable reaches a number"),
			LOCTEXT("VariableReachesLine", "{0} becomes {1} {2}"),
			LOCTEXT("VariableReachesHint", "Happens at the change that makes this true, and again after it was not true."),
			{MakeVariable(), MakeCompare(), MakeWholeNumber(LOCTEXT("ReachedNumber", "Number"))});
	}

	void AddUnitConditions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = false;
		constexpr float MostUnits = 100.f;
		const FRows Units = {Rows, ERole::Condition, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Units.Add(EKind::UnitsInRegion, LOCTEXT("UnitsInRegion", "Units in a region"),
			LOCTEXT("UnitsInRegionLine", "Units of {0} in {3}: {1} {2}"),
			LOCTEXT("UnitsInRegionHint", "Each soldier of a squad counts as one unit, and so does each vehicle."),
			{MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers), MakeCompare(),
				MakeNumber(EField::Number, LOCTEXT("UnitCount", "Units"), 0.f, MostUnits, 1.f), MakeRegion()});
		(void)Units.Add(EKind::TargetIsAlive, LOCTEXT("TargetIsAlive", "Something still stands"), LOCTEXT("TargetIsAliveLine", "{0} still stands"),
			LOCTEXT("TargetIsAliveHint", "True while something is left of the building, unit or force."), {MakeTarget()});
		(void)Units.Add(EKind::TargetIsDestroyed, LOCTEXT("TargetIsDestroyed", "Something is gone"),
			LOCTEXT("TargetIsDestroyedLine", "{0} is destroyed"),
			LOCTEXT("TargetIsDestroyedHint", "True when it was on the map and nothing is left of it."), {MakeTarget()});
	}

	void AddFightConditions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr int32 FewUnits = 5;
		const FRows Units = {Rows, ERole::Condition, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Units.Add(EKind::TargetIsWeakened, LOCTEXT("TargetIsWeakened", "Something is weakened"),
			LOCTEXT("TargetIsWeakenedLine", "Less than {1} of {0} is left"),
			LOCTEXT("TargetIsWeakenedHint", "Looks at the health of a building or vehicle, and at all soldiers and vehicles of a force "
				"together. Also true when it is destroyed."), {MakeTarget(), MakeShare()});
		(void)Units.Add(EKind::TargetIsFighting, LOCTEXT("TargetIsFighting", "Something is fighting"),
			LOCTEXT("TargetIsFightingLine", "{0} is in combat"),
			LOCTEXT("TargetIsFightingHint", "One unit of a force is enough."), {MakeTarget()});
		FWorldBuilderStatement& All = Units.Add(EKind::SideHasUnits, LOCTEXT("SideHasUnits", "Units of a side"),
			LOCTEXT("SideHasUnitsLine", "Units of {0}: {1} {2}"),
			LOCTEXT("SideHasUnitsHint", "A squad counts as one unit, and so does a vehicle; also harvesters and trucks, but no buildings."),
			{MakeSideOwner(), MakeCompare(), MakeSideCount()});
		All.Side = EWorldBuilderTriggerSide::Enemy;
		All.Compare = EWorldBuilderCompare::AtMost;
		All.Number = FewUnits;
		(void)Units.Add(EKind::SideHasKind, LOCTEXT("SideHasKind", "Units of one type"),
			LOCTEXT("SideHasKindLine", "Units of {0}: {1} {2} x {3}"),
			LOCTEXT("SideHasKindHint", "A squad counts as one unit, also when it has lost soldiers."),
			{MakeSideOwner(), MakeCompare(), MakeSideCount(), MakeUnit()});
		(void)Units.Add(EKind::CraneIsHeld, LOCTEXT("CraneIsHeld", "Supply crane in a region"),
			LOCTEXT("CraneIsHeldLine", "The supply crane in {1} belongs to {0}"),
			LOCTEXT("CraneIsHeldHint", "One crane is enough when the region has several."), {MakeSideOwner(), MakeRegion()});
		(void)Units.Add(EKind::SquadIsInBuilding, LOCTEXT("SquadIsInBuilding", "Squad in a building"),
			LOCTEXT("SquadIsInBuildingLine", "A squad of {0} is in a building in {1}"),
			LOCTEXT("SquadIsInBuildingHint", "Any building or bunker of the region that squads can enter."), {MakeSideOwner(), MakeRegion()});
	}

	void AddMatchConditions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float Step = 5.f;
		constexpr float MostPercent = 100.f;
		const FRows Match = {Rows, ERole::Condition, GetMatchCategory(), TEXT("TriggerTime")};
		Match.Add(EKind::TimeIsAfter, LOCTEXT("TimeIsAfter", "Later than"), LOCTEXT("TimeIsAfterLine", "More than {0} have passed"),
			LOCTEXT("TimeIsAfterHint", "The time counts from the end of the intro."), {MakeMinutes(0.f)}).Minutes = 5.f;
		Match.Add(EKind::TimeIsBefore, LOCTEXT("TimeIsBefore", "Earlier than"), LOCTEXT("TimeIsBeforeLine", "Less than {0} have passed"),
			LOCTEXT("TimeIsBeforeHint", "The time counts from the end of the intro."),
			{MakeMinutes(WorldBuilderMissionLimits::MinIntervalMinutes)}).Minutes = 5.f;
		(void)Match.Add(EKind::DifficultyIsAtLeast, LOCTEXT("DifficultyIsAtLeast", "Difficulty"),
			LOCTEXT("DifficultyIsAtLeastLine", "The difficulty is {0} or harder"),
			LOCTEXT("DifficultyIsAtLeastHint", "The player chooses the difficulty before the match."),
			{MakeField(EField::Difficulty, LOCTEXT("Difficulty", "Difficulty"))});
		(void)Match.Add(EKind::Chance, LOCTEXT("Chance", "Chance"), LOCTEXT("ChanceLine", "By chance, {0} of the time"),
			LOCTEXT("ChanceHint", "Decided anew each time that the trigger happens."),
			{MakeNumber(EField::Percent, LOCTEXT("Percent", "Chance"), Step, MostPercent - Step, Step)});
	}

	void AddOtherConditions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FRows Goals = {Rows, ERole::Condition, GetObjectivesCategory(), TEXT("Objectives")};
		(void)Goals.Add(EKind::ObjectiveIsDone, LOCTEXT("ObjectiveIsDone", "Objective is completed"),
			LOCTEXT("ObjectiveIsDoneLine", "{0} is completed"), LOCTEXT("ObjectiveIsDoneHint", "True from the moment that it is completed."),
			{MakeObjective()});
		(void)Goals.Add(EKind::ObjectiveIsOpen, LOCTEXT("ObjectiveIsOpen", "Objective is open"), LOCTEXT("ObjectiveIsOpenLine", "{0} is still open"),
			LOCTEXT("ObjectiveIsOpenHint", "True while the player sees the objective and has not completed it."), {MakeObjective()});
		const FRows Players = {Rows, ERole::Condition, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Players.Add(EKind::HasResource, LOCTEXT("HasResource", "Resource in storage"),
			LOCTEXT("HasResourceLine", "The storage of {0} holds {1} {2} or more"),
			LOCTEXT("HasResourceHint", "In co-op one of the two is enough."),
			{MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers), MakeAmount(), MakeResource()});
		const FRows Triggers = {Rows, ERole::Condition, GetTriggersCategory(), TEXT("Triggers")};
		(void)Triggers.Add(EKind::TriggerHasRun, LOCTEXT("TriggerHasRun", "Another trigger has run"),
			LOCTEXT("TriggerHasRunLine", "{0} has run before"), LOCTEXT("TriggerHasRunHint", "True once the other trigger has run at least one time."),
			{MakeTrigger()});
		const FRows Variables = {Rows, ERole::Condition, GetVariablesCategory(), VariableIcon};
		(void)Variables.Add(EKind::VariableIs, LOCTEXT("VariableIs", "Compare a variable"), LOCTEXT("VariableIsLine", "{0} is {1} {2}"),
			LOCTEXT("VariableIsHint", "Looks at the number that the variable has at that moment."),
			{MakeVariable(), MakeCompare(), MakeWholeNumber(LOCTEXT("ComparedNumber", "Number"))});
	}

	void AddScreenActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Screen = {Rows, ERole::Action, GetScreenCategory(), TEXT("TriggerMessage")};
		(void)Screen.Add(EKind::ShowMessage, LOCTEXT("ShowMessage", "Show a message"), LOCTEXT("ShowMessageLine", "{0} says \"{1}\""),
			LOCTEXT("ShowMessageHint", "A portrait with these words. Messages wait for each other; the next action does not wait."),
			{MakeField(EField::Speaker, LOCTEXT("Speaker", "Speaker")), MakeField(EField::Text, LOCTEXT("Text", "Words"))});
		(void)Screen.Add(EKind::PlayLine, LOCTEXT("PlayLine", "Play an announcer line"), LOCTEXT("PlayLineLine", "The announcer says \"{0}\""),
			LOCTEXT("PlayLineHint", "One of the spoken lines of the game."), {MakeField(EField::Line, LOCTEXT("Line", "Line"))});
		(void)Screen.Add(EKind::MoveCamera, LOCTEXT("MoveCamera", "Move the camera"), LOCTEXT("MoveCameraLine", "Move the camera to {0}"),
			LOCTEXT("MoveCameraHint", "The camera of every player jumps to the place. They can move on right away."), {MakePlace()});
		(void)Screen.Add(EKind::PingPlace, LOCTEXT("PingPlace", "Flash on the minimap"), LOCTEXT("PingPlaceLine", "Flash {0} on the minimap"),
			LOCTEXT("PingPlaceHint", "The red ring of an attack, for a few seconds."), {MakePlace()});
		FWorldBuilderFieldInfo PlaceIcon = MakeMarkIcon();
		PlaceIcon.bIsLater = true;
		(void)Screen.Add(EKind::MarkPlace, LOCTEXT("MarkPlace", "Mark on the minimap"),
			LOCTEXT("MarkPlaceLine", "Mark {0} on the minimap ({1})"),
			LOCTEXT("MarkPlaceHint", "An icon with the name of the place, until another action takes it away."), {MakePlace(), PlaceIcon});
		(void)Screen.Add(EKind::UnmarkPlace, LOCTEXT("UnmarkPlace", "Remove a mark"), LOCTEXT("UnmarkPlaceLine", "Remove the mark at {0}"),
			LOCTEXT("UnmarkPlaceHint", "Takes away the icon that \"Mark on the minimap\" has made."), {MakePlace()});
		Screen.Add(EKind::RevealRegion, LOCTEXT("RevealRegion", "Reveal a region"), LOCTEXT("RevealRegionLine", "Reveal {0} for {1}"),
			LOCTEXT("RevealRegionHint", "The players see everything in the region for that long."),
			{MakeRegion(), MakeSeconds(LOCTEXT("HowLong", "How long"))}).Seconds = WorldBuilderTriggerLimits::RevealSeconds;
	}

	/** What moves on the minimap. */
	void AddMinimapActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float PingSeconds = 10.f;
		const FRows Screen = {Rows, ERole::Action, GetScreenCategory(), TEXT("TriggerMessage")};
		Screen.Add(EKind::MarkTarget, LOCTEXT("MarkTarget", "Mark a unit or force"),
			LOCTEXT("MarkTargetLine", "Mark {0} on the minimap ({1})"),
			LOCTEXT("MarkTargetHint", "The icon moves with it, also where the players see nothing, and goes away when nothing is left. For a "
				"force it stands at its first unit."), {MakeTarget(), MakeMarkIcon()}).Icon = EWorldBuilderMarkIcon::StrongEnemy;
		(void)Screen.Add(EKind::UnmarkTarget, LOCTEXT("UnmarkTarget", "Remove the mark of a unit or force"),
			LOCTEXT("UnmarkTargetLine", "Remove the mark of {0}"),
			LOCTEXT("UnmarkTargetHint", "Takes away the icon that \"Mark a unit or force\" has made."), {MakeTarget()});
		Screen.Add(EKind::ShowReinforcements, LOCTEXT("ShowReinforcements", "Show reinforcements on the minimap"),
			LOCTEXT("ShowReinforcementsLine", "Show reinforcements at {0} for {1}"),
			LOCTEXT("ShowReinforcementsHint", "The blue ring where help arrives. It brings no units."),
			{MakePlace(), MakeSeconds(LOCTEXT("HowLong", "How long"))}).Seconds = PingSeconds;
		(void)Screen.Add(EKind::ShowRoute, LOCTEXT("ShowRoute", "Show a route on the minimap"),
			LOCTEXT("ShowRouteLine", "Show the route of {0} on the minimap"),
			LOCTEXT("ShowRouteHint", "A line along the stops of the force for about ten seconds."), {MakeForce()});
	}

	void AddSoundActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float CountdownSeconds = 60.f;
		const FRows Screen = {Rows, ERole::Action, GetScreenCategory(), TEXT("TriggerMessage")};
		Screen.Add(EKind::ShowCountdown, LOCTEXT("ShowCountdown", "Show a countdown"), LOCTEXT("ShowCountdownLine", "Count down {1}: \"{0}\""),
			LOCTEXT("ShowCountdownHint", "Only a clock on the screen; nothing happens when it ends. A second countdown takes the place of the "
				"first."), {MakeField(EField::Text, LOCTEXT("Text", "Words")), MakeSeconds(LOCTEXT("HowLong", "How long"))}).Seconds = CountdownSeconds;
		(void)Screen.Add(EKind::HideCountdown, LOCTEXT("HideCountdown", "Remove the countdown"),
			LOCTEXT("HideCountdownLine", "Remove the countdown"), LOCTEXT("HideCountdownHint", "Before its time is over."));
		(void)Screen.Add(EKind::PlayMusic, LOCTEXT("PlayMusic", "Play music"), LOCTEXT("PlayMusicLine", "Play music: {0}"),
			LOCTEXT("PlayMusicHint", "Goes on until \"Back to normal music\". The end of the match has its own music."),
			{MakeField(EField::Music, LOCTEXT("Music", "Music"))});
		(void)Screen.Add(EKind::StopMusic, LOCTEXT("StopMusic", "Back to normal music"), LOCTEXT("StopMusicLine", "Back to normal music"),
			LOCTEXT("StopMusicHint", "The music that played before \"Play music\"."));
		(void)Screen.Add(EKind::BattleMusic, LOCTEXT("BattleMusic", "Music follows the battle"),
			LOCTEXT("BattleMusicLine", "Music follows the battle: {0}"),
			LOCTEXT("BattleMusicHint", "The game picks calm or combat music by how much fighting there is. \"Play music\" goes before it."),
			{MakeField(EField::Switch, LOCTEXT("Switch", "On or off"))});
		Screen.Add(EKind::HoldCamera, LOCTEXT("HoldCamera", "Hold the camera"),
			LOCTEXT("HoldCameraLine", "Hide the interface and hold the camera for {0}"),
			LOCTEXT("HoldCameraHint", "The players cannot give orders meanwhile, but the match goes on. \"Move the camera\" still works."),
			{MakeNumber(EField::Seconds, LOCTEXT("HowLong", "How long"), 1.f, WorldBuilderTriggerLimits::MaxHoldSeconds, 1.f)}).Seconds = 5.f;
	}

	/** What takes the whole screen, and what the end screen says. */
	void AddFilmActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Screen = {Rows, ERole::Action, GetScreenCategory(), TEXT("TriggerMessage")};
		(void)Screen.Add(EKind::FlyCamera, LOCTEXT("FlyCamera", "Fly the camera"), LOCTEXT("FlyCameraLine", "Fly the camera: flight {0}"),
			LOCTEXT("FlyCameraHint", "The shots under Intro that have this flight number. Four films at most play in a row. Mission maps only."),
			{MakeNumber(EField::Number, LOCTEXT("Flight", "Flight"), 1.f, WorldBuilderShotLimits::MaxFlight, 1.f)});
		(void)Screen.Add(EKind::ShowTitle, LOCTEXT("ShowTitle", "Show a title"), LOCTEXT("ShowTitleLine", "Show the title \"{0}\" ({1})"),
			LOCTEXT("ShowTitleHint", "Large letters over the whole screen for a few seconds. Four films at most play in a row. Mission maps only."),
			{MakeField(EField::Text, LOCTEXT("Title", "Title")), MakeField(EField::DateText, LOCTEXT("Date", "Date or second line"))});
		const FRows Match = {Rows, ERole::Action, GetMatchCategory(), TEXT("TriggerTime")};
		(void)Match.Add(EKind::SetEndText, LOCTEXT("SetEndText", "Text of the end screen"),
			LOCTEXT("SetEndTextLine", "The end screen says \"{0}\""),
			LOCTEXT("SetEndTextHint", "Does not end the match. A lost headquarters keeps the text of the game."),
			{MakeField(EField::Text, LOCTEXT("Text", "Words"))});
	}

	/** The light and the sounds of the map. */
	void AddAtmosphereActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float LightSeconds = 30.f;
		const FRows Map = {Rows, ERole::Action, GetAtmosphereCategory(), AtmosphereIcon};
		(void)Map.Add(EKind::PlayAmbience, LOCTEXT("PlayAmbience", "Play background sounds"),
			LOCTEXT("PlayAmbienceLine", "Play background sounds: {0}"),
			LOCTEXT("PlayAmbienceHint", "They take the place of those that play now."), {MakeField(EField::Ambience, LOCTEXT("Ambience", "Sounds"))});
		(void)Map.Add(EKind::StopAmbience, LOCTEXT("StopAmbience", "Stop the background sounds"),
			LOCTEXT("StopAmbienceLine", "Stop the background sounds"),
			LOCTEXT("StopAmbienceHint", "Also those that the map has from the start."));
		Map.Add(EKind::ChangeLight, LOCTEXT("ChangeLight", "Change the light"),
			LOCTEXT("ChangeLightLine", "Change the light in {0}: sun height {1}, direction {2}, brightness {3}, fog {4}"),
			LOCTEXT("ChangeLightHint", "Goes there slowly from the light of that moment. The next action does not wait for it."),
			MakeLightFields()).Seconds = LightSeconds;
		(void)Map.Add(EKind::TurnLightsOn, LOCTEXT("TurnLightsOn", "Turn lights on"), LOCTEXT("TurnLightsOnLine", "Turn on the lights in {0}"),
			LOCTEXT("TurnLightsOnHint", "The lights that you placed on the map. Each one can be off at the start."), {MakeRegion()});
		(void)Map.Add(EKind::TurnLightsOff, LOCTEXT("TurnLightsOff", "Turn lights off"),
			LOCTEXT("TurnLightsOffLine", "Turn off the lights in {0}"),
			LOCTEXT("TurnLightsOffHint", "The lights that you placed on the map."), {MakeRegion()});
		(void)Map.Add(EKind::ShowFog, LOCTEXT("ShowFog", "Show local fog"), LOCTEXT("ShowFogLine", "Show the local fog in {0}"),
			LOCTEXT("ShowFogHint", "The squares of fog whose middle is in the region. Each one can be hidden at the start."), {MakeRegion()});
		(void)Map.Add(EKind::RemoveFog, LOCTEXT("RemoveFog", "Remove local fog"), LOCTEXT("RemoveFogLine", "Remove the local fog in {0}"),
			LOCTEXT("RemoveFogHint", "The squares of fog whose middle is in the region."), {MakeRegion()});
	}

	/** What is only there to be seen. */
	void AddSpectacleActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float FireSeconds = 30.f;
		const FRows Map = {Rows, ERole::Action, GetAtmosphereCategory(), AtmosphereIcon};
		(void)Map.Add(EKind::ShowExplosion, LOCTEXT("ShowExplosion", "Show an explosion"),
			LOCTEXT("ShowExplosionLine", "Show an explosion at {1}: {0}"), LOCTEXT("ShowExplosionHint", "Does no damage."),
			{MakeField(EField::ExplosionSize, LOCTEXT("Size", "Size")), MakePlace()});
		Map.Add(EKind::ShowFire, LOCTEXT("ShowFire", "Show a fire"), LOCTEXT("ShowFireLine", "Show a fire at {1} for {2}: {0}"),
			LOCTEXT("ShowFireHint", "Does no damage. Only a few fires can burn at a time; the oldest one goes out for a new one."),
			{MakeField(EField::FireSize, LOCTEXT("Size", "Size")), MakePlace(), MakeSeconds(LOCTEXT("HowLong", "How long"))}).Seconds = FireSeconds;
		(void)Map.Add(EKind::ShakeCamera, LOCTEXT("ShakeCamera", "Shake the camera"), LOCTEXT("ShakeCameraLine", "Shake the camera"),
			LOCTEXT("ShakeCameraHint", "Not for players who have turned this off in their settings."));
	}

	void AddUnitActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = false;
		const FRows Units = {Rows, ERole::Action, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Units.Add(EKind::SendForce, LOCTEXT("SendForce", "Send a force"), LOCTEXT("SendForceLine", "Send {0}"),
			LOCTEXT("SendForceHint", "The force waits for this action instead of the start of the match. Its own times count from here."),
			{MakeForce()});
		(void)Units.Add(EKind::CreateUnits, LOCTEXT("CreateUnits", "Create units"), LOCTEXT("CreateUnitsLine", "Create {0} x {1} for {2} at {3}"),
			LOCTEXT("CreateUnitsHint", "They appear at the place and stay there. A side that has 300 units gets no more, unless the map "
				"settings turn that off."),
			{MakeNumber(EField::Number, LOCTEXT("HowMany", "How many"), 1.f, WorldBuilderTriggerLimits::MaxCreatedUnits, 1.f),
				MakeField(EField::Unit, LOCTEXT("Unit", "Unit")), MakeSide(LOCTEXT("For", "For"), bOnlyPlayers), MakePlace()});
		(void)Units.Add(EKind::OrderAttack, LOCTEXT("OrderAttack", "Order an attack"), LOCTEXT("OrderAttackLine", "{0}: attack towards {1}"),
			LOCTEXT("OrderAttackHint", "What is left of the force goes to the place and fights on the way. It does not come back. \"The units "
				"just created\" are those of the last action above this one that creates units or sends a force, also for the players."),
			{MakeAttackers(), MakePlace()});
		(void)Units.Add(EKind::OrderRetreat, LOCTEXT("OrderRetreat", "Order a retreat"), LOCTEXT("OrderRetreatLine", "{0}: retreat to {1}"),
			LOCTEXT("OrderRetreatHint", "Squads run, and vehicles drive back in reverse for the first part of the way. They stay at the place."),
			{MakeAttackers(), MakePlace()});
		(void)Units.Add(EKind::OrderDigIn, LOCTEXT("OrderDigIn", "Order to dig in"), LOCTEXT("OrderDigInLine", "{0}: dig in"),
			LOCTEXT("OrderDigInHint", "They dig in where they stand. Units that cannot dig in do nothing."), {MakeAttackers()});
		(void)Units.Add(EKind::DestroyTarget, LOCTEXT("DestroyTarget", "Destroy something"), LOCTEXT("DestroyTargetLine", "Destroy {0}"),
			LOCTEXT("DestroyTargetHint", "Everything that is left of the building, unit or force dies at once."), {MakeTarget()});
		(void)Units.Add(EKind::EndQuietTime, LOCTEXT("EndQuietTime", "Let the enemy base attack"),
			LOCTEXT("EndQuietTimeLine", "The enemy base may attack from now on"),
			LOCTEXT("EndQuietTimeHint", "Ends the quiet time that is set under Enemy AI. The enemy still picks its own moment."));
	}

	/** What happens to units that are there. */
	void AddCareActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float Step = 5.f;
		constexpr float MostPercent = 100.f;
		constexpr float StopSeconds = 10.f;
		const FRows Units = {Rows, ERole::Action, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Units.Add(EKind::PromoteTarget, LOCTEXT("PromoteTarget", "Promote units"), LOCTEXT("PromoteTargetLine", "Promote {0} to rank {1}"),
			LOCTEXT("PromoteTargetHint", "Units that have this rank already do not change, and nobody goes beyond their highest rank."),
			{MakeTarget(), MakeNumber(EField::Number, LOCTEXT("Rank", "Rank"), 1.f, WorldBuilderTriggerLimits::MaxRank, 1.f)});
		Units.Add(EKind::RepairTarget, LOCTEXT("RepairTarget", "Repair something"), LOCTEXT("RepairTargetLine", "Repair {0} up to {1}"),
			LOCTEXT("RepairTargetHint", "Soldiers are healed; those that died do not come back."),
			{MakeTarget(), MakeNumber(EField::Percent, LOCTEXT("Health", "Health"), Step, MostPercent, Step)}).Percent = 100;
		Units.Add(EKind::StopTarget, LOCTEXT("StopTarget", "Stop vehicles"), LOCTEXT("StopTargetLine", "Stop {0} for {1}"),
			LOCTEXT("StopTargetHint", "They freeze where they are and take no orders. Infantry and buildings are not stopped."),
			{MakeTarget(), MakeSeconds(LOCTEXT("HowLong", "How long"))}).Seconds = StopSeconds;
	}

	/** What comes from the air. */
	void AddAirActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FText For = LOCTEXT("For", "For");
		const FRows Units = {Rows, ERole::Action, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Units.Add(EKind::CallStrike, LOCTEXT("CallStrike", "Call an air or artillery strike"),
			LOCTEXT("CallStrikeLine", "{0} at {2} for {1}"),
			LOCTEXT("CallStrikeHint", "The players get the German one and the enemy the Soviet one, at once and for free. The freeze strike "
				"is the same for both: a warning first, then hostile vehicles freeze and soldiers are hurt."),
			{MakeField(EField::Strike, LOCTEXT("Strike", "Strike")), MakeSide(For, not bOnlyPlayers), MakePlace()});
		(void)Units.Add(EKind::FlyInUnits, LOCTEXT("FlyInUnits", "Fly in units"), LOCTEXT("FlyInUnitsLine", "Fly in {0} x {1} for {2} to {3}"),
			LOCTEXT("FlyInUnitsHint", "Infantry jumps with parachutes, and planes land the others. \"The units just created\" are not these. A "
				"side that has 300 units gets no more, unless the map settings turn that off."),
			{MakeNumber(EField::Number, LOCTEXT("HowMany", "How many"), 1.f, WorldBuilderTriggerLimits::MaxCreatedUnits, 1.f), MakeUnit(),
				MakeSide(For, bOnlyPlayers), MakePlace()});
		(void)Units.Add(EKind::DeliverBuilding, LOCTEXT("DeliverBuilding", "Deliver a building"),
			LOCTEXT("DeliverBuildingLine", "Deliver {0} for {1} at {2}"),
			LOCTEXT("DeliverBuildingHint", "A plane brings the truck, which unfolds by itself. When another building stands there it comes "
				"down beside it."),
			{MakeField(EField::Building, LOCTEXT("Building", "Building")), MakeSide(For, bOnlyPlayers), MakePlace()});
	}

	/** What changes how the enemy base plays. */
	void AddEnemyBaseActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		using namespace WorldBuilderTriggerLimits;
		constexpr float Step = 10.f;
		constexpr int32 SomeUnits = 20;
		const FRows Units = {Rows, ERole::Action, GetUnitsCategory(), TEXT("TriggerUnits")};
		Units.Add(EKind::SetEnemyIncome, LOCTEXT("SetEnemyIncome", "Income of the enemy base"),
			LOCTEXT("SetEnemyIncomeLine", "The enemy base earns at {0}"),
			LOCTEXT("SetEnemyIncomeHint", "100 % is what the difficulty gives. Takes the place of the speed that is set under Enemy AI."),
			{MakeNumber(EField::Percent, LOCTEXT("Income", "Income"), MinIncomePercent, MaxIncomePercent, Step)}).Percent = 100;
		Units.Add(EKind::SetEnemyArmyLimit, LOCTEXT("SetEnemyArmyLimit", "Army limit of the enemy base"),
			LOCTEXT("SetEnemyArmyLimitLine", "Most trained units of the enemy base: {0}"),
			LOCTEXT("SetEnemyArmyLimitHint", "Counts the living units that the base has trained. 0 is no limit."),
			{MakeNumber(EField::Number, LOCTEXT("ArmyLimit", "Most units"), 0.f, WorldBuilderMissionLimits::MaxArmyLimit, 1.f)}).Number = SomeUnits;
	}

	/** The actions of a trigger that decides an objective. */
	void AddThisObjectiveActions(const FRows& Goals, const FWorldBuilderFieldInfo& Title, const FWorldBuilderFieldInfo& Description)
	{
		(void)Goals.Add(EKind::CompleteThisObjective, LOCTEXT("CompleteThisObjective", "Complete Objective"),
			LOCTEXT("CompleteThisObjectiveLine", "Complete Objective"),
			LOCTEXT("CompleteThisObjectiveHint", "Completes the objective that this trigger decides."));
		(void)Goals.Add(EKind::FailThisObjective, LOCTEXT("FailThisObjective", "Fail Objective"),
			LOCTEXT("FailThisObjectiveLine", "Fail Objective"),
			LOCTEXT("FailThisObjectiveHint", "The objective that this trigger decides fails. That loses the match, unless it is a bonus "
				"objective."));
		(void)Goals.Add(EKind::SetThisTitle, LOCTEXT("SetThisTitle", "Set Objective Title"),
			LOCTEXT("SetThisTitleLine", "Set Objective Title: \"{0}\""),
			LOCTEXT("SetThisTitleHint", "The title that the players see for the objective of this trigger."), {Title});
		(void)Goals.Add(EKind::SetThisDescription, LOCTEXT("SetThisDescription", "Set Objective Description"),
			LOCTEXT("SetThisDescriptionLine", "Set Objective Description: \"{0}\""),
			LOCTEXT("SetThisDescriptionHint", "The text below the title of the objective of this trigger."), {Description});
	}

	void AddObjectiveActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Goals = {Rows, ERole::Action, GetObjectivesCategory(), TEXT("Objectives")};
		(void)Goals.Add(EKind::StartObjective, LOCTEXT("StartObjective", "Start an objective"), LOCTEXT("StartObjectiveLine", "Start {0}"),
			LOCTEXT("StartObjectiveHint", "The player does not see the objective before this action, and has to complete it to win when it "
				"is not a bonus."),
			{MakeObjective()});
		(void)Goals.Add(EKind::CompleteObjective, LOCTEXT("CompleteObjective", "Complete an objective"),
			LOCTEXT("CompleteObjectiveLine", "Complete {0}"),
			LOCTEXT("CompleteObjectiveHint", "It counts as done, also when the player never saw it."), {MakeObjective()});
		(void)Goals.Add(EKind::FailObjective, LOCTEXT("FailObjective", "Fail an objective"), LOCTEXT("FailObjectiveLine", "Fail {0}"),
			LOCTEXT("FailObjectiveHint", "Loses the match, unless it is a bonus objective. Does nothing when it is completed already."),
			{MakeObjective()});
		Goals.Add(EKind::AddObjectiveTime, LOCTEXT("AddObjectiveTime", "Give an objective more time"),
			LOCTEXT("AddObjectiveTimeLine", "Add {0} to the time of {1}"),
			LOCTEXT("AddObjectiveTimeHint", "It takes this much longer to survive, to hold or to protect. Does nothing once it is over."),
			{MakeSeconds(LOCTEXT("MoreTime", "Time")), MakeObjective()}).Seconds = 60.f;
		const FWorldBuilderFieldInfo Title = MakeField(EField::Text, LOCTEXT("Title", "Title"));
		const FWorldBuilderFieldInfo Description = MakeField(EField::Text, LOCTEXT("Description", "Description"));
		(void)Goals.Add(EKind::SetObjectiveTitle, LOCTEXT("SetObjectiveTitle", "Change the title of an objective"),
			LOCTEXT("SetObjectiveTitleLine", "Title of {0}: \"{1}\""),
			LOCTEXT("SetObjectiveTitleHint", "The players see the new title right away, or when the objective starts."), {MakeObjective(), Title});
		(void)Goals.Add(EKind::SetObjectiveDescription, LOCTEXT("SetObjectiveDescription", "Change the description of an objective"),
			LOCTEXT("SetObjectiveDescriptionLine", "Description of {0}: \"{1}\""),
			LOCTEXT("SetObjectiveDescriptionHint", "The text below the title. The players see the new one right away, or when the objective "
				"starts."), {MakeObjective(), Description});
		AddThisObjectiveActions(Goals, Title, Description);
		const FRows Match = {Rows, ERole::Action, GetMatchCategory(), TEXT("TriggerTime")};
		(void)Match.Add(EKind::Wait, LOCTEXT("Wait", "Wait"), LOCTEXT("WaitLine", "Wait {0}"),
			LOCTEXT("WaitHint", "The actions below go on after this time. The trigger cannot happen again before it is through."),
			{MakeSeconds(LOCTEXT("HowLong", "How long"))});
		(void)Match.Add(EKind::WinMatch, LOCTEXT("WinMatch", "Win the match"), LOCTEXT("WinMatchLine", "The players win"),
			LOCTEXT("WinMatchHint", "Ends the match, whatever objectives are still open."));
		(void)Match.Add(EKind::LoseMatch, LOCTEXT("LoseMatch", "Lose the match"), LOCTEXT("LoseMatchLine", "The players lose"),
			LOCTEXT("LoseMatchHint", "Ends the match."));
	}

	void AddOtherActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FRows Players = {Rows, ERole::Action, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Players.Add(EKind::GiveResource, LOCTEXT("GiveResource", "Give resources"), LOCTEXT("GiveResourceLine", "Give {0}: {1} {2}"),
			LOCTEXT("GiveResourceHint", "In co-op each of the chosen players gets this much. What does not fit in the storage is lost."),
			{MakeSide(LOCTEXT("ToWhom", "To"), bOnlyPlayers), MakeAmount(), MakeResource()});
		(void)Players.Add(EKind::TakeResource, LOCTEXT("TakeResource", "Take resources"), LOCTEXT("TakeResourceLine", "Take from {0}: {1} {2}"),
			LOCTEXT("TakeResourceHint", "Takes what there is when the storage holds less."),
			{MakeSide(LOCTEXT("FromWhom", "From"), bOnlyPlayers), MakeAmount(), MakeResource()});
		const FWorldBuilderFieldInfo UnitKind = MakeField(EField::UnitKind, LOCTEXT("UnitKind", "Units"));
		(void)Players.Add(EKind::AllowUnits, LOCTEXT("AllowUnits", "Allow units"), LOCTEXT("AllowUnitsLine", "The players may train {0}"),
			LOCTEXT("AllowUnitsHint", "From now on, also when the map settings block them."), {UnitKind});
		(void)Players.Add(EKind::BlockUnits, LOCTEXT("BlockUnits", "Block units"), LOCTEXT("BlockUnitsLine", "The players cannot train {0}"),
			LOCTEXT("BlockUnitsHint", "From now on. Units that they have already stay."), {UnitKind});
		const FRows Triggers = {Rows, ERole::Action, GetTriggersCategory(), TEXT("Triggers")};
		(void)Triggers.Add(EKind::RunTrigger, LOCTEXT("RunTrigger", "Run a trigger"), LOCTEXT("RunTriggerLine", "Run {0}"),
			LOCTEXT("RunTriggerHint", "Runs the other trigger without its events, also when it is turned off. Its conditions must be true."), {MakeTrigger()});
		(void)Triggers.Add(EKind::TurnTriggerOn, LOCTEXT("TurnTriggerOn", "Turn a trigger on"), LOCTEXT("TurnTriggerOnLine", "Turn {0} on"),
			LOCTEXT("TurnTriggerOnHint", "What it waits for can be true already; then it runs right away."), {MakeTrigger()});
		(void)Triggers.Add(EKind::TurnTriggerOff, LOCTEXT("TurnTriggerOff", "Turn a trigger off"), LOCTEXT("TurnTriggerOffLine", "Turn {0} off"),
			LOCTEXT("TurnTriggerOffHint", "Its events no longer count, but \"Run a trigger\" still runs it. Actions that have begun go on."), {MakeTrigger()});
	}

	/** What falls from the sky or waits on a button for the players. */
	void AddGiftActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FRows Players = {Rows, ERole::Action, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Players.Add(EKind::DropCrate, LOCTEXT("DropCrate", "Drop a crate"),
			LOCTEXT("DropCrateLine", "Drop a crate with {0} {1} for {2} at {3}"),
			LOCTEXT("DropCrateHint", "Comes down with a parachute. The first unit of a player that touches it gets everything. For both "
				"players there is one crate each."),
			{MakeAmount(), MakeResource(), MakeSide(LOCTEXT("For", "For"), bOnlyPlayers), MakePlace()});
		(void)Players.Add(EKind::GrantStrike, LOCTEXT("GrantStrike", "Give a strike"), LOCTEXT("GrantStrikeLine", "{0} can call {1} ({2} x)"),
			LOCTEXT("GrantStrikeHint", "A button beside the abilities of the commander. It costs nothing. There is room for one; the next "
				"comes when it is used up. Mission maps only."),
			{MakeSide(LOCTEXT("ToWhom", "To"), bOnlyPlayers), MakeField(EField::Strike, LOCTEXT("Strike", "Strike")),
				MakeNumber(EField::Number, LOCTEXT("HowOften", "How often"), 1.f, WorldBuilderTriggerLimits::MaxGivenStrikes, 1.f)});
	}

	void AddVariableActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Variables = {Rows, ERole::Action, GetVariablesCategory(), VariableIcon};
		(void)Variables.Add(EKind::SetVariable, LOCTEXT("SetVariable", "Set a variable"), LOCTEXT("SetVariableLine", "Set {0} to {1}"),
			LOCTEXT("SetVariableHint", "Whatever number it had before."), {MakeVariable(), MakeWholeNumber(LOCTEXT("NewNumber", "Number"))});
		(void)Variables.Add(EKind::ChangeVariable, LOCTEXT("ChangeVariable", "Add to a variable"),
			LOCTEXT("ChangeVariableLine", "Add {1} to {0}"),
			LOCTEXT("ChangeVariableHint", "A number below zero takes away. A trigger with the event \"Variable reaches a number\" can "
				"wait for the result."), {MakeVariable(), MakeWholeNumber(LOCTEXT("AddedNumber", "Add"))});
	}

	/** The four marks of an If/Then/Else. The editor only offers the first one, and makes all of them together. */
	void AddBlockMarks(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Marks = {Rows, ERole::Action, GetTriggersCategory(), BranchIcon};
		(void)Marks.Add(EKind::IfBlock, LOCTEXT("IfBlock", "If / Then / Else"), LOCTEXT("IfBlockLine", "If {0}"),
			LOCTEXT("IfBlockHint", "Looks at its conditions when the actions get here, and runs one of its two lists of actions."),
			{MakeField(EField::Needs, LOCTEXT("Needs", "Conditions"))});
		(void)Marks.Add(EKind::ThenBlock, LOCTEXT("ThenBlock", "Then"), LOCTEXT("ThenBlockLine", "Then"),
			LOCTEXT("ThenBlockHint", "Runs when the conditions are true, or when there are none."));
		(void)Marks.Add(EKind::ElseBlock, LOCTEXT("ElseBlock", "Else"), LOCTEXT("ElseBlockLine", "Else"),
			LOCTEXT("ElseBlockHint", "Runs when the conditions are not true. Can stay empty."));
		(void)Marks.Add(EKind::EndBlock, LOCTEXT("EndBlock", "End"), LOCTEXT("EndBlockLine", "End"),
			LOCTEXT("EndBlockHint", "The actions below run in both cases."));
	}

	TArray<FWorldBuilderStatementInfo> MakeAll()
	{
		TArray<FWorldBuilderStatementInfo> Rows;
		AddTimeEvents(Rows);
		AddUnitEvents(Rows);
		AddFightEvents(Rows);
		AddSupplyEvents(Rows);
		AddCaptureRows(Rows);
		AddOtherEvents(Rows);
		AddMatchConditions(Rows);
		AddUnitConditions(Rows);
		AddFightConditions(Rows);
		AddSupplyConditions(Rows);
		AddOtherConditions(Rows);
		AddScreenActions(Rows);
		AddMinimapActions(Rows);
		AddSoundActions(Rows);
		AddFilmActions(Rows);
		AddAtmosphereActions(Rows);
		AddSpectacleActions(Rows);
		AddUnitActions(Rows);
		AddCareActions(Rows);
		AddAirActions(Rows);
		AddEnemyBaseActions(Rows);
		AddObjectiveActions(Rows);
		AddOtherActions(Rows);
		AddGiftActions(Rows);
		AddBlockMarks(Rows);
		AddVariableActions(Rows);
		return Rows;
	}
}

const FWorldBuilderFieldInfo* FWorldBuilderStatementInfo::FindField(const EWorldBuilderField Field) const
{
	return Fields.FindByPredicate([Field](const FWorldBuilderFieldInfo& Info) { return Info.Field == Field; });
}

bool FWorldBuilderStatementInfo::GetCanNameCause(const EWorldBuilderField Field) const
{
	return Role != EWorldBuilderStatementRole::Event && WorldBuilderFields::GetIsCause(Field, WorldBuilderFields::Cause)
		&& FindField(Field) != nullptr;
}

const TArray<FWorldBuilderStatementInfo>& WorldBuilderStatements::GetAll()
{
	static const TArray<FWorldBuilderStatementInfo> Rows = WorldBuilderStatementTablePrivate::MakeAll();
	return Rows;
}

const FWorldBuilderStatementInfo& WorldBuilderStatements::Get(const EWorldBuilderStatementKind Kind)
{
	const FWorldBuilderStatementInfo* const Row = GetAll().FindByPredicate([Kind](const FWorldBuilderStatementInfo& Each)
	{
		return Each.Kind == Kind;
	});
	return ensure(Row) ? *Row : GetAll()[0];
}

FWorldBuilderStatement WorldBuilderStatements::Make(const EWorldBuilderStatementKind Kind)
{
	return Get(Kind).Default;
}

FText WorldBuilderStatements::GetSearchWords(const EWorldBuilderStatementKind Kind)
{
	using EKind = EWorldBuilderStatementKind;
	switch (Kind)
	{
	case EKind::CallStrike:
	case EKind::GrantStrike: return LOCTEXT("StrikeWords", "bomb, plane, barrage, rocket, recon, support, ability, mines, flare, "
		"fire, paratroopers");
	case EKind::FlyCamera: return LOCTEXT("FlightWords", "cinematic, cutscene, shot, film, intro");
	case EKind::ShowTitle: return LOCTEXT("TitleWords", "cinematic, location, date, chapter, text");
	case EKind::SetEndText: return LOCTEXT("EndWords", "victory, defeat, win, lose, debriefing, reason");
	case EKind::DropCrate: return LOCTEXT("CrateWords", "supply, air drop, parachute, pickup, resources, bonus");
	case EKind::CaptureTaken:
	case EKind::CaptureIsHeld: return LOCTEXT("CaptureWords", "bunker, tower, gun, pit, take, occupy, control");
	case EKind::FlyInUnits: return LOCTEXT("FlyInWords", "air drop, paratroopers, reinforcements, plane, spawn");
	case EKind::DeliverBuilding: return LOCTEXT("DeliverWords", "air drop, truck, plane, construct");
	case EKind::OrderRetreat: return LOCTEXT("RetreatWords", "flee, withdraw, fall back, move");
	case EKind::OrderDigIn: return LOCTEXT("DigInWords", "entrench, defend");
	case EKind::SideLostAll:
	case EKind::SideHasUnits:
	case EKind::SideHasKind: return LOCTEXT("SideWords", "count, army, number of units");
	case EKind::TargetWeakened:
	case EKind::TargetIsWeakened: return LOCTEXT("HealthWords", "health, damage, percent, hit points");
	case EKind::TargetFights:
	case EKind::TargetIsFighting: return LOCTEXT("FightWords", "combat, fight, attacked");
	case EKind::AddObjectiveTime: return LOCTEXT("TimeWords", "timer, extend, longer");
	case EKind::SetEnemyIncome: return LOCTEXT("IncomeWords", "economy, resources, difficulty");
	case EKind::SetEnemyArmyLimit: return LOCTEXT("ArmyWords", "maximum, difficulty, training");
	case EKind::ShowCountdown:
	case EKind::HideCountdown: return LOCTEXT("ClockWords", "timer, clock");
	case EKind::PlayMusic:
	case EKind::StopMusic: return LOCTEXT("MusicWords", "sound, track");
	case EKind::MarkTarget:
	case EKind::UnmarkTarget: return LOCTEXT("MarkWords", "icon, minimap, follow");
	case EKind::ShowRoute: return LOCTEXT("RouteWords", "path, line, waypoints");
	case EKind::ShowReinforcements: return LOCTEXT("PingWords", "ping, flash, help");
	case EKind::AllowUnits:
	case EKind::BlockUnits: return LOCTEXT("TrainWords", "train, unlock, lock, restrict, tech");
	case EKind::CraneTaken:
	case EKind::CraneIsHeld: return LOCTEXT("CraneWords", "supply point, capture");
	case EKind::SquadEntersBuilding:
	case EKind::SquadIsInBuilding: return LOCTEXT("BuildingWords", "garrison, bunker, house, occupy");
	case EKind::PlayAmbience:
	case EKind::StopAmbience: return LOCTEXT("AmbienceWords", "ambience, ambient, wind, birds, noise");
	case EKind::BattleMusic: return LOCTEXT("BattleMusicWords", "dynamic, sound, combat, fight");
	case EKind::ChangeLight: return LOCTEXT("LightWords", "sun, day, night, dawn, dusk, dark, weather");
	case EKind::TurnLightsOn:
	case EKind::TurnLightsOff: return LOCTEXT("LampWords", "lamp, searchlight, alarm, street light, switch");
	case EKind::ShowFog:
	case EKind::RemoveFog: return LOCTEXT("FogWords", "smoke, mist, haze, dust, weather");
	case EKind::ShowExplosion: return LOCTEXT("ExplosionWords", "blast, bomb, effect, boom");
	case EKind::ShowFire: return LOCTEXT("FireWords", "burn, flames, smoke, effect");
	case EKind::ShakeCamera: return LOCTEXT("ShakeWords", "earthquake, tremble, impact");
	case EKind::HoldCamera: return LOCTEXT("HoldWords", "cinematic, cutscene, hud, lock");
	case EKind::PromoteTarget: return LOCTEXT("PromoteWords", "veteran, experience, level, rank");
	case EKind::RepairTarget: return LOCTEXT("RepairWords", "heal, health, hit points");
	case EKind::StopTarget: return LOCTEXT("StopWords", "freeze, halt, paralyse, engine");
	case EKind::ResourcesUsedUp:
	case EKind::ResourcesRunLow:
	case EKind::ResourcesAreUsedUp:
	case EKind::ResourcesAreLow: return LOCTEXT("FieldWords", "radixite, metal, ore, crystals, empty, harvest, percent");
	case EKind::EnergyRunsShort:
	case EKind::EnergyIsShort: return LOCTEXT("EnergyWords", "power, electricity, demand");
	case EKind::VehicleDugOut: return LOCTEXT("DugOutWords", "scavenge, recover, tank, wreck");
	default: return FText();
	}
}

void WorldBuilderStatements::KeepWithinLimits(FWorldBuilderStatement& Statement)
{
	for (const FWorldBuilderFieldInfo& Info : Get(Statement.Kind).Fields)
	{
		if (WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Number)
		{
			// Damaged files can hold infinities.
			const float Value = Statement.GetNumber(Info.Field);
			Statement.SetNumber(Info.Field, FMath::IsFinite(Value) ? FMath::Clamp(Value, Info.Min, Info.Max) : Info.Min);
		}
		if (Info.bOnlyPlayers && Statement.Side == EWorldBuilderTriggerSide::Enemy)
		{
			Statement.Side = EWorldBuilderTriggerSide::Players;
		}
	}
	Statement.Bases &= WorldBuilderFields::EveryOwner;
	WorldBuilderVariableTexts::Shorten(Statement.Text, GetMaxTextLength(Statement.Kind));
	Statement.DateText.LeftInline(GetMaxTextLength(Statement.Kind, EWorldBuilderField::DateText));
}

int32 WorldBuilderStatements::GetMaxTextLength(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field)
{
	if (Kind == EWorldBuilderStatementKind::ShowTitle || Field == EWorldBuilderField::DateText)
	{
		return WorldBuilderShotLimits::MaxCaptionLength;
	}
	if (Kind == EWorldBuilderStatementKind::SetEndText)
	{
		return WorldBuilderTriggerLimits::MaxEndTextLength;
	}
	const bool bIsTitle = Kind == EWorldBuilderStatementKind::SetObjectiveTitle || Kind == EWorldBuilderStatementKind::SetThisTitle
		|| Kind == EWorldBuilderStatementKind::ShowCountdown;
	return bIsTitle ? WorldBuilderMissionLimits::MaxTitleLength : WorldBuilderTriggerLimits::MaxMessageLength;
}

bool WorldBuilderStatements::GetIsEmpty(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	switch (WorldBuilderFields::GetType(Field))
	{
	case EWorldBuilderFieldType::Key: return Statement.GetKey(Field) == INDEX_NONE;
	case EWorldBuilderFieldType::Text: return Statement.GetText(Field).TrimStartAndEnd().IsEmpty();
	case EWorldBuilderFieldType::Unit: return Statement.UnitId.IsNone();
	case EWorldBuilderFieldType::Owners: return (Statement.Bases & WorldBuilderFields::EveryOwner) == 0;
	default: return false;
	}
}

bool WorldBuilderStatements::GetIsComplete(const FWorldBuilderStatement& Statement)
{
	return not Get(Statement.Kind).Fields.ContainsByPredicate([&Statement](const FWorldBuilderFieldInfo& Info)
	{
		return GetIsEmpty(Statement, Info.Field);
	});
}

void WorldBuilderStatements::ForEachKey(FWorldBuilderStatement& Statement,
                                        const TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor)
{
	for (const FWorldBuilderFieldInfo& Info : Get(Statement.Kind).Fields)
	{
		if (WorldBuilderFields::GetType(Info.Field) != EWorldBuilderFieldType::Key)
		{
			continue;
		}
		int32 Key = Statement.GetKey(Info.Field);
		Visitor(Info.Field, Key);
		Statement.SetKey(Info.Field, Key);
	}
}

#undef LOCTEXT_NAMESPACE
