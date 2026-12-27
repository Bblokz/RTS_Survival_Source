// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStatementTable.h"

#include "WorldBuilderNumbers.h"

#include "WorldBuilderDocument.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderTextCut.h"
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
	FWorldBuilderFieldInfo MakeRoute() { return MakeField(EField::Route, LOCTEXT("Force", "Force")); }
	FWorldBuilderFieldInfo MakeObjective() { return MakeField(EField::Objective, LOCTEXT("Objective", "Objective")); }
	FWorldBuilderFieldInfo MakeTrigger() { return MakeField(EField::Trigger, LOCTEXT("Trigger", "Trigger")); }
	FWorldBuilderFieldInfo MakeResource() { return MakeField(EField::Resource, LOCTEXT("Resource", "Resource")); }
	FWorldBuilderFieldInfo MakeVariable() { return MakeField(EField::Variable, LOCTEXT("Variable", "Variable")); }
	FWorldBuilderFieldInfo MakeSwitchVariable() { return MakeField(EField::SwitchVariable, LOCTEXT("Variable", "Variable")); }
	FWorldBuilderFieldInfo MakeFilledVariable() { return MakeField(EField::FilledVariable, LOCTEXT("Variable", "Variable")); }
	FWorldBuilderFieldInfo MakeYesNo() { return MakeField(EField::Switch, LOCTEXT("YesNo", "Value")); }
	FWorldBuilderFieldInfo MakeCompare() { return MakeField(EField::Compare, LOCTEXT("Compare", "Compare")); }
	FWorldBuilderFieldInfo MakeUnit() { return MakeField(EField::Unit, LOCTEXT("Unit", "Unit")); }
	FWorldBuilderFieldInfo MakeAttackers() { return MakeField(EField::Attackers, LOCTEXT("Who", "Who")); }

	/** Older games gave no choice: the new order came instead of the others. */
	FWorldBuilderFieldInfo MakeOrderTiming()
	{
		FWorldBuilderFieldInfo Info = MakeField(EField::OrderTiming, LOCTEXT("OrderTiming", "When"));
		Info.bIsLater = true;
		return Info;
	}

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

	FWorldBuilderFieldInfo MakeSearchHealth()
	{
		constexpr float Step = 5.f;
		constexpr float MostPercent = 100.f;
		return MakeNumber(EField::SearchHealth, LOCTEXT("SearchHealth", "Health at most"), Step, MostPercent, Step);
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

	FWorldBuilderFieldInfo MakeWholeNumber(const FText& Label, const EField Field = EField::Value)
	{
		constexpr float Most = WorldBuilderVariableLimits::MaxValue;
		constexpr float LeastUseful = -10.f;
		constexpr float MostUseful = 50.f;
		FWorldBuilderFieldInfo Info = MakeNumber(Field, Label, -Most, Most, 1.f);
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
			Row.Default.Kind = Kind;
			return Row.Default;
		}
	};

	FText GetMatchCategory() { return LOCTEXT("CategoryMatch", "Match"); }
	FText GetRegionsCategory() { return LOCTEXT("CategoryRegions", "Regions"); }
	FText GetUnitsCategory() { return LOCTEXT("CategoryUnits", "Units and buildings"); }
	FText GetOrdersCategory() { return LOCTEXT("CategoryOrders", "Orders"); }
	FText GetObjectivesCategory() { return LOCTEXT("CategoryObjectives", "Objectives"); }
	FText GetPlayersCategory() { return LOCTEXT("CategoryPlayers", "Players"); }
	FText GetTriggersCategory() { return LOCTEXT("CategoryTriggers", "Triggers"); }
	FText GetScreenCategory() { return LOCTEXT("CategoryScreen", "Messages and map"); }
	FText GetVariablesCategory() { return LOCTEXT("CategoryVariables", "Variables"); }
	FText GetNumbersCategory() { return LOCTEXT("CategoryNumbers", "Numbers"); }
	FText GetTimersCategory() { return LOCTEXT("CategoryTimers", "Timers"); }
	FText GetFlowCategory() { return LOCTEXT("CategoryFlow", "If, wait and repeat"); }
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
			LOCTEXT("EveryMinutesHint", "Happens each time this much time has passed, until the trigger has reached its maximum number of "
				"runs."), {MakeMinutes(WorldBuilderMissionLimits::MinIntervalMinutes)}).Minutes = 3.f;
	}

	void AddUnitEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = false;
		const FWorldBuilderFieldInfo Side = MakeSide(LOCTEXT("UnitsOf", "Units of"), bOnlyPlayers);
		const FRows Units = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits")};
		const FRows Regions = {Rows, ERole::Event, GetRegionsCategory(), TEXT("TriggerUnits")};
		(void)Regions.Add(EKind::UnitsEnter, LOCTEXT("UnitsEnter", "Units enter a region"), LOCTEXT("UnitsEnterLine", "Units of {0} enter {1}"),
			LOCTEXT("UnitsEnterHint", "Happens when the first soldier or vehicle is in the region, and again after the region was empty."),
			{Side, MakeRegion()});
		(void)Regions.Add(EKind::UnitsLeave, LOCTEXT("UnitsLeave", "Units leave a region"),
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
		const FRows Targets = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits")};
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
		const FRows Units = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits")};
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
		(void)Variables.Add(EKind::SwitchVariableChanges, LOCTEXT("SwitchVariableChanges", "Yes/no variable changes"),
			LOCTEXT("SwitchVariableChangesLine", "{0} becomes {1}"),
			LOCTEXT("SwitchVariableChangesHint", "Happens each time that the variable gets this value and had the other one."),
			{MakeSwitchVariable(), MakeYesNo()});
	}

	void AddUnitConditions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = false;
		constexpr float MostUnits = 100.f;
		const FRows Units = {Rows, ERole::Condition, GetUnitsCategory(), TEXT("TriggerUnits")};
		const FRows Regions = {Rows, ERole::Condition, GetRegionsCategory(), TEXT("TriggerUnits")};
		(void)Regions.Add(EKind::UnitsInRegion, LOCTEXT("UnitsInRegion", "Units in a region"),
			LOCTEXT("UnitsInRegionLine", "Units of {0} in {3}: {1} {2}"),
			LOCTEXT("UnitsInRegionHint", "Each soldier of a squad counts as one unit, and so does each vehicle."),
			{MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers), MakeCompare(),
				MakeNumber(EField::Number, LOCTEXT("UnitCount", "Units"), 0.f, MostUnits, 1.f), MakeRegion()});
		(void)Regions.Add(EKind::MatchingUnitsInRegion, LOCTEXT("MatchingUnits", "Units in a region that match"),
			LOCTEXT("MatchingUnitsLine", "{1} of {0} in {3}{4}{5}: {6} {7}"),
			LOCTEXT("MatchingUnitsHint", "Only counts units of this type, health and state. A squad counts as one unit, and so does a vehicle."),
			{MakeField(EField::SearchSide, LOCTEXT("WhoseUnits", "Whose units")),
				MakeField(EField::SearchType, LOCTEXT("SearchType", "Which units")), MakeField(EField::SearchUnit, LOCTEXT("Unit", "Unit")),
				MakeRegion(), MakeField(EField::SearchState, LOCTEXT("SearchState", "In a fight")), MakeSearchHealth(), MakeCompare(),
				MakeNumber(EField::Number, LOCTEXT("UnitCount", "Units"), 0.f, MostUnits, 1.f)});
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
		(void)Triggers.Add(EKind::EventWas, LOCTEXT("EventWas", "This event set it off"), LOCTEXT("EventWasLine", "Set off by: {0}"),
			LOCTEXT("EventWasHint", "For a trigger with several events. Never true when another trigger runs this one."),
			{MakeField(EField::Event, LOCTEXT("Event", "Event"))});
		const FRows Variables = {Rows, ERole::Condition, GetVariablesCategory(), VariableIcon};
		(void)Variables.Add(EKind::VariableIs, LOCTEXT("VariableIs", "Compare a variable"), LOCTEXT("VariableIsLine", "{0} is {1} {2}"),
			LOCTEXT("VariableIsHint", "Looks at the number that the variable has at that moment."),
			{MakeVariable(), MakeCompare(), MakeWholeNumber(LOCTEXT("ComparedNumber", "Number"))});
		(void)Variables.Add(EKind::SwitchVariableIs, LOCTEXT("SwitchVariableIs", "Yes/no variable"),
			LOCTEXT("SwitchVariableIsLine", "{0} is {1}"),
			LOCTEXT("SwitchVariableIsHint", "Looks at the value that the variable has at that moment."), {MakeSwitchVariable(), MakeYesNo()});
		(void)Variables.Add(EKind::VariableIsKnown, LOCTEXT("VariableIsKnown", "Variable is filled"),
			LOCTEXT("VariableIsKnownLine", "{0} is filled"),
			LOCTEXT("VariableIsKnownHint", "True while the variable holds a text, point or unit. A unit also counts after it was destroyed."),
			{MakeFilledVariable()});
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
			LOCTEXT("ShowRouteHint", "A line along the stops of the force for about ten seconds."), {MakeRoute()});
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
		Screen.Add(EKind::FlyCamera, LOCTEXT("FlyCamera", "Fly the camera"), LOCTEXT("FlyCameraLine", "Fly the camera: {0}"),
			LOCTEXT("FlyCameraHint", "Plays a film: shots of the map that you make yourself. Four films at most play in a row."),
			{MakeField(EField::Film, LOCTEXT("Film", "Film"))}).Number = 0;
		(void)Screen.Add(EKind::ShowTitle, LOCTEXT("ShowTitle", "Show a title"), LOCTEXT("ShowTitleLine", "Show the title \"{0}\" ({1})"),
			LOCTEXT("ShowTitleHint", "Large letters over the whole screen for a few seconds. Four films at most play in a row."),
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
		(void)Units.Add(EKind::DestroyTarget, LOCTEXT("DestroyTarget", "Destroy something"), LOCTEXT("DestroyTargetLine", "Destroy {0}"),
			LOCTEXT("DestroyTargetHint", "Everything that is left of the building, unit or force dies at once."), {MakeTarget()});
		(void)Units.Add(EKind::EndQuietTime, LOCTEXT("EndQuietTime", "Let the enemy base attack"),
			LOCTEXT("EndQuietTimeLine", "The enemy base may attack from now on"),
			LOCTEXT("EndQuietTimeHint", "Ends the quiet time that is set under Enemy AI. The enemy still picks its own moment."));
	}

	/** What units can be told to do. */
	void AddOrderActions(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Orders = {Rows, ERole::Action, GetOrdersCategory(), TEXT("TriggerUnits")};
		const FWorldBuilderFieldInfo Timing = MakeOrderTiming();
		(void)Orders.Add(EKind::OrderMove, LOCTEXT("OrderMove", "Order to move"), LOCTEXT("OrderMoveLine", "{0}: move to {1}"),
			LOCTEXT("OrderMoveHint", "They go to the place without stopping to fight."), {MakeAttackers(), MakePlace(), Timing});
		(void)Orders.Add(EKind::OrderAttack, LOCTEXT("OrderAttack", "Order to attack a place"), LOCTEXT("OrderAttackLine", "{0}: attack towards {1}"),
			LOCTEXT("OrderAttackHint", "They go to the place, fight on the way, and do not come back. \"The units just created\" are "
				"those of the last action above this one that creates units or sends a force."), {MakeAttackers(), MakePlace(), Timing});
		(void)Orders.Add(EKind::OrderAttackTarget, LOCTEXT("OrderAttackTarget", "Order to attack a target"),
			LOCTEXT("OrderAttackTargetLine", "{0}: attack {1}"),
			LOCTEXT("OrderAttackTargetHint", "They go after it until it is destroyed. Units without weapons do nothing, and nobody attacks "
				"their own side."), {MakeAttackers(), MakeField(EField::Foe, LOCTEXT("Target", "Target")), Timing});
		(void)Orders.Add(EKind::OrderPatrol, LOCTEXT("OrderPatrol", "Order to patrol"), LOCTEXT("OrderPatrolLine", "{0}: patrol to {1}"),
			LOCTEXT("OrderPatrolHint", "Back and forth between where they are and the place, until they get another order. They fight on the way."),
			{MakeAttackers(), MakePlace(), Timing});
		(void)Orders.Add(EKind::OrderRetreat, LOCTEXT("OrderRetreat", "Order to retreat"), LOCTEXT("OrderRetreatLine", "{0}: retreat to {1}"),
			LOCTEXT("OrderRetreatHint", "Squads run, and vehicles drive back in reverse for the first part of the way. They stay at the place."),
			{MakeAttackers(), MakePlace(), Timing});
		(void)Orders.Add(EKind::OrderEnter, LOCTEXT("OrderEnter", "Order to enter a building"),
			LOCTEXT("OrderEnterLine", "{0}: enter the building at {1}"),
			LOCTEXT("OrderEnterHint", "Each squad takes the building closest to the place that has room for it, at most 100 m away. "
				"Vehicles and crewed guns do nothing."), {MakeAttackers(), MakePlace(), Timing});
		(void)Orders.Add(EKind::OrderDigIn, LOCTEXT("OrderDigIn", "Order to dig in"), LOCTEXT("OrderDigInLine", "{0}: dig in"),
			LOCTEXT("OrderDigInHint", "They dig in where they stand. Units that cannot dig in do nothing."), {MakeAttackers(), Timing});
		(void)Orders.Add(EKind::OrderStop, LOCTEXT("OrderStop", "Order to stop"), LOCTEXT("OrderStopLine", "{0}: stop"),
			LOCTEXT("OrderStopHint", "Ends all orders that they have. \"Stop vehicles\" holds them where they are for a while."), {MakeAttackers()});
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
			LOCTEXT("CallStrikeHint", "The players get the German one and the enemy that of its faction, at once and for free. The freeze "
				"strike is the same for both: a warning first, then hostile vehicles freeze and soldiers are hurt."),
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
		const FRows Flow = {Rows, ERole::Action, GetFlowCategory(), TEXT("TriggerTime")};
		(void)Flow.Add(EKind::Wait, LOCTEXT("Wait", "Wait"), LOCTEXT("WaitLine", "Wait {0}"),
			LOCTEXT("WaitHint", "The actions below go on after this time. The trigger cannot happen again before it is through."),
			{MakeSeconds(LOCTEXT("HowLong", "How long"))});
		const FRows Match = {Rows, ERole::Action, GetMatchCategory(), TEXT("TriggerTime")};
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
			LOCTEXT("RunTriggerHint", "Runs the other trigger without its events, also when it is turned off. Its conditions must be true. "
				"The actions below go on once it is through or waits."), {MakeTrigger()});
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
		(void)Variables.Add(EKind::SetSwitchVariable, LOCTEXT("SetSwitchVariable", "Set a yes/no variable"),
			LOCTEXT("SetSwitchVariableLine", "Set {0} to {1}"),
			LOCTEXT("SetSwitchVariableHint", "A trigger with the event \"Yes/no variable changes\" can wait for it."),
			{MakeSwitchVariable(), MakeYesNo()});
		(void)Variables.Add(EKind::SetTextVariable, LOCTEXT("SetTextVariable", "Set a text variable"),
			LOCTEXT("SetTextVariableLine", "Set {0} to \"{1}\""),
			LOCTEXT("SetTextVariableHint", "Messages and titles can show it. The text can itself have variables in it."),
			{MakeField(EField::TextVariable, LOCTEXT("Variable", "Variable")), MakeField(EField::Text, LOCTEXT("Text", "Words"))});
		(void)Variables.Add(EKind::SetPointVariable, LOCTEXT("SetPointVariable", "Remember a place"),
			LOCTEXT("SetPointVariableLine", "Remember {1} as {0}"),
			LOCTEXT("SetPointVariableHint", "Every trigger can use the place from now on. It stays where it is, also when a unit moves on."),
			{MakeField(EField::PointVariable, LOCTEXT("Variable", "Variable")), MakePlace()});
		(void)Variables.Add(EKind::SetUnitVariable, LOCTEXT("SetUnitVariable", "Remember a unit"),
			LOCTEXT("SetUnitVariableLine", "Remember {1} as {0}"),
			LOCTEXT("SetUnitVariableHint", "Every trigger can use the unit, building or force from now on, wherever it goes."),
			{MakeField(EField::UnitVariable, LOCTEXT("Variable", "Variable")), MakeField(EField::AnyUnits, LOCTEXT("Units", "Units"))});
		(void)Variables.Add(EKind::ForgetVariable, LOCTEXT("ForgetVariable", "Empty a variable"), LOCTEXT("ForgetVariableLine", "Empty {0}"),
			LOCTEXT("ForgetVariableHint", "Actions that use the variable are skipped until it is filled again."), {MakeFilledVariable()});
	}

	FWorldBuilderFieldInfo MakeTimer() { return MakeField(EField::TimerVariable, LOCTEXT("Timer", "Timer")); }

	void AddTimerRows(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float MostChange = WorldBuilderTriggerLimits::MaxSeconds;
		constexpr float UsefulChange = 120.f;
		constexpr int32 UsualChange = 30;
		const TCHAR* const Icon = TEXT("TriggerTime");
		(void)FRows{Rows, ERole::Event, GetTimersCategory(), Icon}.Add(EKind::TimerEnds, LOCTEXT("TimerEnds", "A timer ends"),
			LOCTEXT("TimerEndsLine", "{0} reaches zero"),
			LOCTEXT("TimerEndsHint", "Each time again for a timer that repeats. Not when an action stops the timer."), {MakeTimer()});
		const FRows Conditions = {Rows, ERole::Condition, GetTimersCategory(), Icon};
		(void)Conditions.Add(EKind::TimerIs, LOCTEXT("TimerIs", "A timer runs"), LOCTEXT("TimerIsLine", "{0} is {1}"),
			LOCTEXT("TimerIsHint", "A timer that has reached zero counts as stopped."),
			{MakeTimer(), MakeField(EField::TimerState, LOCTEXT("TimerState", "State"))});
		(void)Conditions.Add(EKind::TimerHasLeft, LOCTEXT("TimerHasLeft", "Time left of a timer"),
			LOCTEXT("TimerHasLeftLine", "Time left of {0}: {1} {2}"), LOCTEXT("TimerHasLeftHint", "Nothing is left of a stopped timer."),
			{MakeTimer(), MakeCompare(), MakeSeconds(LOCTEXT("TimeLeft", "Time"))});
		const FRows Actions = {Rows, ERole::Action, GetTimersCategory(), Icon};
		Actions.Add(EKind::StartTimer, LOCTEXT("StartTimer", "Start a timer"), LOCTEXT("StartTimerLine", "Start {0}: {1}, {2}"),
			LOCTEXT("StartTimerHint", "Runs unseen; \"Show a timer\" puts it on the screen. The event \"A timer ends\" waits for zero. "
				"A timer that runs already begins anew."),
			{MakeTimer(), MakeSeconds(LOCTEXT("HowLong", "How long")), MakeField(EField::TimerRepeat, LOCTEXT("TimerRepeat", "Repeat"))}).Seconds = 60.f;
		(void)Actions.Add(EKind::ControlTimer, LOCTEXT("ControlTimer", "Pause, resume, restart or stop a timer"),
			LOCTEXT("ControlTimerLine", "{0} {1}"), LOCTEXT("ControlTimerHint", "Restarting takes the time that it was started with."),
			{MakeField(EField::TimerOrder, LOCTEXT("TimerOrder", "What to do")), MakeTimer()});
		FWorldBuilderFieldInfo Change = MakeNumber(EField::Value, LOCTEXT("TimerChange", "Seconds"), -MostChange, MostChange, 1.f);
		Change.SliderMin = -UsefulChange;
		Change.SliderMax = UsefulChange;
		Actions.Add(EKind::AddTimerTime, LOCTEXT("AddTimerTime", "Add time to a timer"), LOCTEXT("AddTimerTimeLine", "Add {0} s to {1}"),
			LOCTEXT("AddTimerTimeHint", "A number below zero takes time away; the timer can end by it. Does nothing to a stopped timer."),
			{Change, MakeTimer()}).Value = UsualChange;
		(void)Actions.Add(EKind::ShowTimer, LOCTEXT("ShowTimer", "Show a timer"), LOCTEXT("ShowTimerLine", "Show {2} of {1}: \"{0}\""),
			LOCTEXT("ShowTimerHint", "Several timers stand below each other. It is on the screen while the timer runs or is paused, until \"Hide a timer\"."),
			{MakeField(EField::Text, LOCTEXT("Text", "Words")), MakeTimer(), MakeField(EField::TimerPart, LOCTEXT("TimerPart", "Shows"))});
		(void)Actions.Add(EKind::HideTimer, LOCTEXT("HideTimer", "Hide a timer"), LOCTEXT("HideTimerLine", "Hide {0}"),
			LOCTEXT("HideTimerHint", "It runs on unseen."), {MakeTimer()});
	}

	/** Which units a line looks at; each field has the same number in the sentence of every such line. */
	TArray<FWorldBuilderFieldInfo> MakeSearchFields()
	{
		return {MakeField(EField::SearchSide, LOCTEXT("WhoseUnits", "Whose units")),
			MakeField(EField::SearchType, LOCTEXT("SearchType", "Which units")), MakeField(EField::SearchUnit, LOCTEXT("Unit", "Unit")),
			MakeField(EField::SearchRegion, LOCTEXT("SearchRegion", "Where")), MakeField(EField::SearchState, LOCTEXT("SearchState", "In a fight")),
			MakeSearchHealth()};
	}

	/** The first fields of every line about one unit; each has the same number in the sentence of every such line. */
	TArray<FWorldBuilderFieldInfo> MakeOneUnitFields(const TArray<FWorldBuilderFieldInfo>& Others)
	{
		TArray<FWorldBuilderFieldInfo> Fields = {MakeField(EField::SearchSide, LOCTEXT("WhoseUnit", "Whose unit")),
			MakeField(EField::SearchType, LOCTEXT("SearchType", "Which units")), MakeField(EField::SearchUnit, LOCTEXT("Unit", "Unit"))};
		Fields.Append(Others);
		return Fields;
	}

	/** Events that happen once for every single unit, also for those that are made in the match. */
	void AddAnyUnitEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		using ESide = EWorldBuilderTriggerSide;
		const FRows Units = {Rows, ERole::Event, GetUnitsCategory(), TEXT("TriggerUnits")};
		const FRows Regions = {Rows, ERole::Event, GetRegionsCategory(), TEXT("TriggerUnits")};
		Units.Add(EKind::AnyLost, LOCTEXT("AnyLost", "Any unit is destroyed"), LOCTEXT("AnyLostLine", "{1} of {0} is destroyed{3}"),
			LOCTEXT("AnyLostHint", "Happens once for every unit or building that is lost, also for one that was made in the match. A squad is "
				"one unit, and is lost with its last soldier."),
			MakeOneUnitFields({MakeField(EField::SearchRegion, LOCTEXT("SearchRegion", "Where"))})).Place.Side = ESide::Enemy;
		Units.Add(EKind::AnyAttacked, LOCTEXT("AnyAttacked", "Any unit is attacked"), LOCTEXT("AnyAttackedLine", "{1} of {0} is attacked{3}{4}"),
			LOCTEXT("AnyAttackedHint", "Happens at the first hit, and at most every 5 seconds for the same unit. Hits do not count while the "
				"trigger waits or pauses."),
			MakeOneUnitFields({MakeField(EField::SearchRegion, LOCTEXT("SearchRegion", "Where")), MakeSearchHealth()})).Place.Side = ESide::Players;
		Regions.Add(EKind::AnyEnters, LOCTEXT("AnyEnters", "Any unit enters a region"), LOCTEXT("AnyEntersLine", "{1} of {0} enters {3}{4}"),
			LOCTEXT("AnyEntersHint", "Happens once for every unit that comes in, also when others are there already. A unit that is made in the "
				"region comes in too; one that stands there at the start does not."),
			MakeOneUnitFields({MakeRegion(), MakeSearchHealth()})).Place.Side = ESide::Players;
		Regions.Add(EKind::AnyLeaves, LOCTEXT("AnyLeaves", "Any unit leaves a region"), LOCTEXT("AnyLeavesLine", "{1} of {0} leaves {3}{4}"),
			LOCTEXT("AnyLeavesHint", "Happens once for every unit that goes out. One that is destroyed there does not leave."),
			MakeOneUnitFields({MakeRegion(), MakeSearchHealth()})).Place.Side = ESide::Players;
	}

	/** What the players do in their base, and what they find and call. */
	void AddDeedEvents(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FWorldBuilderFieldInfo Who = MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers);
		const FWorldBuilderFieldInfo Stage = MakeField(EField::Stage, LOCTEXT("Stage", "When it is"));
		const FRows Deeds = {Rows, ERole::Event, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Deeds.Add(EKind::BuildingBuilt, LOCTEXT("BuildingBuilt", "Something is built"),
			LOCTEXT("BuildingBuiltLine", "The construction of {1} by {0} is {2}"),
			LOCTEXT("BuildingBuiltHint", "Base buildings, expansions and field defences. What stands there at the start of the match does not count; "
				"what is flown in does, once it stands."),
			{MakeSide(LOCTEXT("Who", "Who"), not bOnlyPlayers), MakeField(EField::BuiltKind, LOCTEXT("BuiltKind", "What")), Stage});
		(void)Deeds.Add(EKind::UnitTrained, LOCTEXT("UnitTrained", "A unit is trained"),
			LOCTEXT("UnitTrainedLine", "The training of {1} by {0} is {3}"),
			LOCTEXT("UnitTrainedHint", "Happens once for every unit. Units that an action creates are not trained."), MakeOneUnitFields({Stage}));
		(void)Deeds.Add(EKind::TechResearched, LOCTEXT("TechResearched", "Something is researched"),
			LOCTEXT("TechResearchedLine", "The research of {1} by {0} is {2}"),
			LOCTEXT("TechResearchedHint", "Technologies and field kits. What a player brings from the campaign does not count."),
			{Who, MakeField(EField::Technology, LOCTEXT("Technology", "What")), Stage});
		(void)Deeds.Add(EKind::Scavenged, LOCTEXT("Scavenged", "Something is scavenged"), LOCTEXT("ScavengedLine", "Scavenging by {0} is {1}"),
			LOCTEXT("ScavengedHint", "Happens once for every wreck or crate, for squads and harvesters."), {Who, Stage});
		(void)Deeds.Add(EKind::StrikeCalled, LOCTEXT("StrikeCalled", "A strike is called"), LOCTEXT("StrikeCalledLine", "A call by {0} for {1}"),
			LOCTEXT("StrikeCalledHint", "Happens when a player has chosen the place for it. Strikes of triggers do not count."),
			{Who, MakeField(EField::CalledStrike, LOCTEXT("Strike", "Strike"))});
	}

	void AddFitCondition(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Units = {Rows, ERole::Condition, GetUnitsCategory(), TEXT("TriggerUnits")};
		Units.Add(EKind::UnitFits, LOCTEXT("UnitFits", "A unit matches"), LOCTEXT("UnitFitsLine", "{0} is {2} of {1}{4}{5}{6}"),
			LOCTEXT("UnitFitsHint", "Looks at the unit that set the trigger off, its attacker or a unit of the map. A destroyed unit is as it "
				"was just before."),
			{MakeTarget(), MakeField(EField::SearchSide, LOCTEXT("WhoseUnit", "Whose unit")),
				MakeField(EField::SearchType, LOCTEXT("SearchType", "Which units")), MakeField(EField::SearchUnit, LOCTEXT("Unit", "Unit")),
				MakeField(EField::SearchRegion, LOCTEXT("SearchRegion", "Where")), MakeField(EField::SearchState, LOCTEXT("SearchState", "In a fight")),
				MakeSearchHealth()}).Place.Side = EWorldBuilderTriggerSide::Everybody;
	}

	/** Where a step of a calculated number gets its number. */
	void AddNumberSources(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr bool bOnlyPlayers = true;
		const FRows Plain = {Rows, ERole::Number, GetNumbersCategory(), VariableIcon};
		(void)Plain.Add(EKind::FixedNumber, LOCTEXT("FixedNumber", "Fixed number"), LOCTEXT("OnlyNumber", "{0}"),
			LOCTEXT("FixedNumberHint", "The same number each time."),
			{MakeWholeNumber(LOCTEXT("ComparedNumber", "Number"))});
		(void)Plain.Add(EKind::NumberInVariable, LOCTEXT("NumberInVariable", "Variable"), LOCTEXT("OnlyNumber", "{0}"),
			LOCTEXT("NumberInVariableHint", "The number that it has at that moment."), {MakeVariable()});
		(void)Plain.Add(EKind::RandomNumber, LOCTEXT("RandomNumber", "Random number"), LOCTEXT("RandomNumberLine", "random {0} to {1}"),
			LOCTEXT("RandomNumberHint", "A new one each time. To use the same one twice, put it into a variable first."),
			{MakeWholeNumber(LOCTEXT("LowestNumber", "From")), MakeWholeNumber(LOCTEXT("HighestNumber", "To"), EField::SecondValue)});
		(void)Plain.Add(EKind::NumberByDifficulty, LOCTEXT("NumberByDifficulty", "By difficulty"),
			LOCTEXT("NumberByDifficultyLine", "{0}/{1}/{2}/{3}/{4} by difficulty"),
			LOCTEXT("NumberByDifficultyHint", "Another number for each difficulty that the player can choose."),
			{MakeWholeNumber(LOCTEXT("ValueNew", "New to RTS"), EField::ValueNew), MakeWholeNumber(LOCTEXT("ValueNormal", "Normal"), EField::ValueNormal),
				MakeWholeNumber(LOCTEXT("ValueHard", "Hard"), EField::ValueHard), MakeWholeNumber(LOCTEXT("ValueBrutal", "Brutal"), EField::ValueBrutal),
				MakeWholeNumber(LOCTEXT("ValueIronman", "Ironman"), EField::ValueIronman)});
		const FRows Units = {Rows, ERole::Number, GetUnitsCategory(), TEXT("TriggerUnits")};
		(void)Units.Add(EKind::NumberOfUnits, LOCTEXT("NumberOfUnits", "Units of a side"), LOCTEXT("NumberOfUnitsLine", "units of {0}"),
			LOCTEXT("SideHasUnitsHint", "A squad counts as one unit, and so does a vehicle; also harvesters and trucks, but no buildings."),
			{MakeSideOwner()});
		(void)Units.Add(EKind::NumberOfUnitType, LOCTEXT("NumberOfUnitType", "Units of one type"),
			LOCTEXT("NumberOfUnitTypeLine", "{1} of {0}"),
			LOCTEXT("SideHasKindHint", "A squad counts as one unit, also when it has lost soldiers."), {MakeSideOwner(), MakeUnit()});
		(void)Units.Add(EKind::NumberOfMatching, LOCTEXT("NumberOfMatching", "Units that match"),
			LOCTEXT("NumberOfMatchingLine", "{1} of {0}{3}{4}{5}"),
			LOCTEXT("NumberOfMatchingHint", "In a region or on the whole map. A squad counts as one unit, and so does a vehicle."), MakeSearchFields());
		const FRows Players = {Rows, ERole::Number, GetPlayersCategory(), TEXT("TriggerResources")};
		(void)Players.Add(EKind::NumberInStorage, LOCTEXT("NumberInStorage", "Resource in storage"), LOCTEXT("NumberInStorageLine", "{1} of {0}"),
			LOCTEXT("NumberInStorageHint", "Of both players in co-op it is the one who has more."),
			{MakeSide(LOCTEXT("Who", "Who"), bOnlyPlayers), MakeResource()});
		const FRows Time = {Rows, ERole::Number, GetTimersCategory(), TEXT("TriggerTime")};
		(void)Time.Add(EKind::NumberOfSeconds, LOCTEXT("NumberOfSeconds", "Seconds since the start"), LOCTEXT("NumberOfSecondsLine", "seconds of the match"),
			LOCTEXT("TimeIsAfterHint", "The time counts from the end of the intro."));
		(void)Time.Add(EKind::NumberOfTimer, LOCTEXT("NumberOfTimer", "Seconds of a timer"), LOCTEXT("NumberOfTimerLine", "{1} of {0}"),
			LOCTEXT("TimerHasLeftHint", "Nothing is left of a stopped timer."), {MakeTimer(), MakeField(EField::TimerPart, LOCTEXT("TimerPart", "Shows"))});
		const FRows Triggers = {Rows, ERole::Number, GetTriggersCategory(), TEXT("Triggers")};
		(void)Triggers.Add(EKind::NumberOfRound, LOCTEXT("NumberOfRound", "Round of the loop"), LOCTEXT("NumberOfRoundLine", "round"),
			LOCTEXT("NumberOfRoundHint", "1 in the first round of the innermost loop around the line, and 0 outside a loop."));
		(void)Triggers.Add(EKind::NumberOfRuns, LOCTEXT("NumberOfRuns", "Runs of a trigger"), LOCTEXT("NumberOfRunsLine", "runs of {0}"),
			LOCTEXT("NumberOfRunsHint", "How often it has run in this match, the present run included."), {MakeTrigger()});
		const FRows Conditions = {Rows, ERole::Condition, GetVariablesCategory(), VariableIcon};
		(void)Conditions.Add(EKind::NumbersCompare, LOCTEXT("NumbersCompare", "Compare two numbers"), LOCTEXT("NumbersCompareLine", "{0} is {1} {2}"),
			LOCTEXT("NumbersCompareHint", "Both can be calculated."),
			{MakeWholeNumber(LOCTEXT("ComparedNumber", "Number")), MakeCompare(),
				MakeWholeNumber(LOCTEXT("OtherNumber", "Compared with"), EField::SecondValue)});
	}

	/** The marks of a wait for conditions and of the loops, and what stands in a loop. */
	void AddLoopMarks(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		constexpr float MostRounds = 999.f;
		constexpr float UsefulRounds = 20.f;
		constexpr int32 UsualRounds = 5;
		const FWorldBuilderFieldInfo Needs = MakeField(EField::Needs, LOCTEXT("Needs", "Conditions"));
		const FRows Marks = {Rows, ERole::Action, GetFlowCategory(), BranchIcon};
		FWorldBuilderFieldInfo Longest = MakeSeconds(LOCTEXT("LongestWait", "At most"));
		Longest.Min = 0.f;
		Marks.Add(EKind::WaitUntil, LOCTEXT("WaitUntil", "Wait until"), LOCTEXT("WaitUntilLine", "Wait until {0}, {1}"),
			LOCTEXT("WaitUntilHint", "The actions below go on once the conditions are true, or when the longest time is over. The condition "
				"\"The wait took too long\" tells which of the two it was."), {Needs, Longest}).Seconds = 0.f;
		FWorldBuilderFieldInfo Rounds = MakeNumber(EField::Number, LOCTEXT("Rounds", "Rounds"), 0.f, MostRounds, 1.f);
		Rounds.SliderMax = UsefulRounds;
		Marks.Add(EKind::RepeatTimes, LOCTEXT("RepeatTimes", "Repeat a number of times"), LOCTEXT("RepeatTimesLine", "Repeat {0} times"),
			LOCTEXT("RepeatTimesHint", "Runs the actions in it this often. A number in them can be \"Round of the loop\"."), {Rounds}).Number = UsualRounds;
		(void)Marks.Add(EKind::RepeatWhile, LOCTEXT("RepeatWhile", "Repeat while"), LOCTEXT("RepeatWhileLine", "Repeat while {0}"),
			LOCTEXT("RepeatWhileHint", "Looks at its conditions before each round, and ends when they are no longer true."), {Needs});
		(void)Marks.Add(EKind::RepeatForever, LOCTEXT("RepeatForever", "Repeat without end"), LOCTEXT("RepeatForeverLine", "Repeat without end"),
			LOCTEXT("RepeatForeverHint", "Until the end of the match or \"Leave the loop\". Put a wait in it."));
		(void)Marks.Add(EKind::RepeatForUnits, LOCTEXT("RepeatForUnits", "Repeat for each unit"),
			LOCTEXT("RepeatForUnitsLine", "For each unit: {1} of {0}{3}{4}{5}"),
			LOCTEXT("RepeatForUnitsHint", "One round for each unit that matches when the loop begins. The actions in it can use \"Unit of this "
				"round\" and its place. A squad is one unit."), MakeSearchFields());
		(void)Marks.Add(EKind::LeaveLoop, LOCTEXT("LeaveLoop", "Leave the loop"), LOCTEXT("LeaveLoopLine", "Leave the loop"),
			LOCTEXT("LeaveLoopHint", "Goes on below the innermost loop around this line."));
		(void)Marks.Add(EKind::NextRound, LOCTEXT("NextRound", "Next round"), LOCTEXT("NextRoundLine", "Next round"),
			LOCTEXT("NextRoundHint", "Skips the rest of this round of the innermost loop."));
		(void)FRows{Rows, ERole::Condition, GetTriggersCategory(), TEXT("TriggerTime")}.Add(EKind::WaitRanOut,
			LOCTEXT("WaitRanOut", "The wait took too long"), LOCTEXT("WaitRanOutLine", "The wait took too long"),
			LOCTEXT("WaitRanOutHint", "True when the last \"Wait until\" of this trigger ended because its longest time was over."));
	}

	/** The four marks of an If/Then/Else. The editor only offers the first one, and makes all of them together. */
	void AddBlockMarks(TArray<FWorldBuilderStatementInfo>& Rows)
	{
		const FRows Marks = {Rows, ERole::Action, GetFlowCategory(), BranchIcon};
		(void)Marks.Add(EKind::IfBlock, LOCTEXT("IfBlock", "If / Then / Else"), LOCTEXT("IfBlockLine", "If {0}"),
			LOCTEXT("IfBlockHint", "Looks at its conditions when the actions get here, and runs one of its two lists of actions."),
			{MakeField(EField::Needs, LOCTEXT("Needs", "Conditions"))});
		(void)Marks.Add(EKind::ThenBlock, LOCTEXT("ThenBlock", "Then"), LOCTEXT("ThenBlockLine", "Then"),
			LOCTEXT("ThenBlockHint", "Runs when the conditions are true, or when there are none."));
		(void)Marks.Add(EKind::ElseBlock, LOCTEXT("ElseBlock", "Else"), LOCTEXT("ElseBlockLine", "Else"),
			LOCTEXT("ElseBlockHint", "Runs when the conditions are not true. Can stay empty."));
		(void)Marks.Add(EKind::EndBlock, LOCTEXT("EndBlock", "End"), LOCTEXT("EndBlockLine", "End"),
			LOCTEXT("EndBlockHint", "Here ends what is in it."));
	}

	TArray<FWorldBuilderStatementInfo> MakeAll()
	{
		TArray<FWorldBuilderStatementInfo> Rows;
		AddTimeEvents(Rows);
		AddUnitEvents(Rows);
		AddAnyUnitEvents(Rows);
		AddFightEvents(Rows);
		AddSupplyEvents(Rows);
		AddCaptureRows(Rows);
		AddOtherEvents(Rows);
		AddDeedEvents(Rows);
		AddMatchConditions(Rows);
		AddUnitConditions(Rows);
		AddFitCondition(Rows);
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
		AddOrderActions(Rows);
		AddCareActions(Rows);
		AddAirActions(Rows);
		AddEnemyBaseActions(Rows);
		AddObjectiveActions(Rows);
		AddOtherActions(Rows);
		AddGiftActions(Rows);
		AddBlockMarks(Rows);
		AddLoopMarks(Rows);
		AddTimerRows(Rows);
		AddNumberSources(Rows);
		AddVariableActions(Rows);
		return Rows;
	}
}

namespace WorldBuilderPlaceFieldsPrivate
{
	using EField = EWorldBuilderField;
	using EPlace = EWorldBuilderPlaceKind;

	FWorldBuilderFieldInfo MakeField(const EField Field, const FText& Label)
	{
		FWorldBuilderFieldInfo Info;
		Info.Field = Field;
		Info.Label = Label;
		return Info;
	}

	FWorldBuilderFieldInfo MakeHealth()
	{
		constexpr float Step = 5.f;
		constexpr float MostPercent = 100.f;
		FWorldBuilderFieldInfo Info = MakeField(EField::SearchHealth, LOCTEXT("SearchHealth", "Health at most"));
		Info.Min = Step;
		Info.Max = MostPercent;
		Info.Step = Step;
		return Info;
	}

	void VisitSearch(const FWorldBuilderPlace& Place, const TFunctionRef<void(const FWorldBuilderFieldInfo& Info)> Visitor)
	{
		static const FWorldBuilderFieldInfo Side = MakeField(EField::SearchSide, LOCTEXT("WhoseUnits", "Whose units"));
		static const FWorldBuilderFieldInfo Type = MakeField(EField::SearchType, LOCTEXT("SearchType", "Which units"));
		static const FWorldBuilderFieldInfo Unit = MakeField(EField::SearchUnit, LOCTEXT("Unit", "Unit"));
		static const FWorldBuilderFieldInfo Region = MakeField(EField::SearchRegion, LOCTEXT("SearchRegion", "Where"));
		static const FWorldBuilderFieldInfo State = MakeField(EField::SearchState, LOCTEXT("SearchState", "In a fight"));
		static const FWorldBuilderFieldInfo Health = MakeHealth();
		static const FWorldBuilderFieldInfo Pick = MakeField(EField::SearchPick, LOCTEXT("SearchPick", "Take"));
		static const FWorldBuilderFieldInfo Near = MakeField(EField::NearPoint, LOCTEXT("SearchNear", "Nearest to"));
		Visitor(Side);
		Visitor(Type);
		if (Place.Type == EWorldBuilderSearchType::OneUnit)
		{
			Visitor(Unit);
		}
		Visitor(Region);
		Visitor(State);
		Visitor(Health);
		Visitor(Pick);
		if (Place.Pick == EWorldBuilderSearchPick::Nearest)
		{
			Visitor(Near);
		}
	}

	void VisitLine(const FWorldBuilderPlace& Place, const TFunctionRef<void(const FWorldBuilderFieldInfo& Info)> Visitor)
	{
		static const FWorldBuilderFieldInfo Start = MakeField(EField::Place, LOCTEXT("LineStart", "Line from"));
		static const FWorldBuilderFieldInfo End = MakeField(EField::SecondPoint, LOCTEXT("LineEnd", "Line to"));
		static const FWorldBuilderFieldInfo Near = MakeField(EField::NearKind, LOCTEXT("ClosestTo", "Closest to"));
		static const FWorldBuilderFieldInfo Point = MakeField(EField::NearPoint, LOCTEXT("ClosestPoint", "Point"));
		static const FWorldBuilderFieldInfo Unit = MakeField(EField::PlacedUnit, LOCTEXT("PlacedUnit", "Unit on the map"));
		Visitor(Start);
		Visitor(End);
		Visitor(Near);
		switch (Place.Near)
		{
		case EWorldBuilderNearKind::PlacedUnit:
			Visitor(Unit);
			break;
		case EWorldBuilderNearKind::FoundUnit:
			VisitSearch(Place, Visitor);
			break;
		default:
			Visitor(Point);
			break;
		}
	}

	/** Not for a plain point, which has the field of the kind itself. */
	void Visit(const FWorldBuilderPlace& Place, const TFunctionRef<void(const FWorldBuilderFieldInfo& Info)> Visitor)
	{
		static const FWorldBuilderFieldInfo Kind = MakeField(EField::PlaceKind, LOCTEXT("Place", "Place"));
		static const FWorldBuilderFieldInfo Region = MakeField(EField::Region, LOCTEXT("Region", "Region"));
		static const FWorldBuilderFieldInfo Start = MakeField(EField::Place, LOCTEXT("BetweenStart", "Between"));
		static const FWorldBuilderFieldInfo End = MakeField(EField::SecondPoint, LOCTEXT("BetweenEnd", "And"));
		static const FWorldBuilderFieldInfo Unit = MakeField(EField::PlacedUnit, LOCTEXT("PlacedUnit", "Unit on the map"));
		Visitor(Kind);
		switch (Place.Kind)
		{
		case EPlace::RandomInRegion:
			Visitor(Region);
			break;
		case EPlace::RandomBetween:
			Visitor(Start);
			Visitor(End);
			break;
		case EPlace::ClosestOnLine:
			VisitLine(Place, Visitor);
			break;
		case EPlace::PlacedUnit:
			Visitor(Unit);
			break;
		case EPlace::FoundUnit:
			VisitSearch(Place, Visitor);
			break;
		default:
			break;
		}
	}
}

const FWorldBuilderFieldInfo* FWorldBuilderStatementInfo::FindField(const EWorldBuilderField Field) const
{
	return Fields.FindByPredicate([Field](const FWorldBuilderFieldInfo& Info) { return Info.Field == Field; });
}

bool FWorldBuilderStatementInfo::GetCanNameCause(const EWorldBuilderField Field) const
{
	const bool bIsInstead = Role == EWorldBuilderStatementRole::Action && WorldBuilderStatements::GetCanHaveExtra(Kind, Field);
	return Role != EWorldBuilderStatementRole::Event && WorldBuilderFields::GetCanBeOfMatch(Field)
		&& (bIsInstead || WorldBuilderStatements::GetCanUse(Kind, Field));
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

void WorldBuilderStatements::ForEachField(const FWorldBuilderStatement& Statement,
                                          const TFunctionRef<void(const FWorldBuilderFieldInfo& Info)> Visitor)
{
	for (const FWorldBuilderFieldInfo& Info : Get(Statement.Kind).Fields)
	{
		if (Info.Field == EWorldBuilderField::Place && Statement.Place.Kind != EWorldBuilderPlaceKind::Point)
		{
			WorldBuilderPlaceFieldsPrivate::Visit(Statement.Place, Visitor);
			continue;
		}
		if (Info.Field == EWorldBuilderField::SearchUnit && Statement.Place.Type != EWorldBuilderSearchType::OneUnit)
		{
			continue;
		}
		Visitor(Info);
	}
}

const FWorldBuilderFieldInfo* WorldBuilderStatements::FindField(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	const FWorldBuilderFieldInfo* Found = nullptr;
	// Every field stays where it is for as long as the game runs.
	ForEachField(Statement, [&Found, Field](const FWorldBuilderFieldInfo& Info) { Found = Info.Field == Field ? &Info : Found; });
	return Found;
}

bool WorldBuilderStatements::GetBringsUnits(const EWorldBuilderStatementKind Kind)
{
	using EKind = EWorldBuilderStatementKind;
	return Kind == EKind::CreateUnits || Kind == EKind::SendForce || Kind == EKind::FlyInUnits || Kind == EKind::DeliverBuilding;
}

bool WorldBuilderStatements::GetIsAboutOne(const EWorldBuilderStatementKind Kind)
{
	using EKind = EWorldBuilderStatementKind;
	return Kind == EKind::AnyLost || Kind == EKind::AnyAttacked || Kind == EKind::AnyEnters || Kind == EKind::AnyLeaves
		|| Kind == EKind::UnitTrained || Kind == EKind::UnitFits;
}

bool WorldBuilderStatements::GetHasPlace(const EWorldBuilderStatementKind Kind)
{
	return Get(Kind).FindField(EWorldBuilderField::Place) != nullptr;
}

bool WorldBuilderStatements::GetCanUse(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field)
{
	const bool bIsOfPlace = Field == EWorldBuilderField::Region
		|| (Field >= EWorldBuilderField::PlaceKind && Field <= EWorldBuilderField::SearchPick);
	return Get(Kind).FindField(Field) || (bIsOfPlace && GetHasPlace(Kind));
}

bool WorldBuilderStatements::GetIsRight(const int32 Seen, const EWorldBuilderCompare Compare, const int32 Wanted)
{
	switch (Compare)
	{
	case EWorldBuilderCompare::AtMost: return Seen <= Wanted;
	case EWorldBuilderCompare::Exactly: return Seen == Wanted;
	default: return Seen >= Wanted;
	}
}

bool WorldBuilderStatements::GetNamesInSource(const FWorldBuilderStatement& Source, const EWorldBuilderField Field, const int32 Key)
{
	bool bIsNamed = false;
	ForEachField(Source, [&](const FWorldBuilderFieldInfo& Info)
	{
		// All things of the map have their keys from one row of numbers.
		const bool bIsAlike = Info.Field == Field || (WorldBuilderFields::GetIsMapKey(Field) && WorldBuilderFields::GetIsMapKey(Info.Field));
		bIsNamed |= bIsAlike && Source.GetKey(Info.Field) == Key;
	});
	return bIsNamed;
}

bool WorldBuilderStatements::GetNames(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field, const int32 Key)
{
	if (Statement.GetKey(Field) == Key)
	{
		return true;
	}
	bool bIsNamed = false;
	ForEachExtra(Statement, [&](const EWorldBuilderField Extra)
	{
		bIsNamed |= WorldBuilderFields::GetIsMapKey(Field) && WorldBuilderFields::GetIsMapKey(Extra) && Statement.GetKey(Extra) == Key;
	});
	for (const FWorldBuilderNumberStep& Step : Statement.Numbers)
	{
		bIsNamed |= GetNamesInSource(Step.Source, Field, Key);
	}
	// All things of the map have their keys from one row of numbers.
	if (WorldBuilderFields::GetIsMapKey(Field))
	{
		ForEachField(Statement, [&](const FWorldBuilderFieldInfo& Info)
		{
			bIsNamed |= WorldBuilderFields::GetIsMapKey(Info.Field) && Statement.GetKey(Info.Field) == Key;
		});
	}
	return bIsNamed;
}

EWorldBuilderField WorldBuilderStatements::GetElseField(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field)
{
	using EField = EWorldBuilderField;
	const FWorldBuilderStatementInfo& Info = Get(Kind);
	if (Info.Role != EWorldBuilderStatementRole::Action || not GetCanUse(Kind, Field))
	{
		return EField::Count;
	}
	if (Field == EField::Text || Field == EField::Attackers)
	{
		return Field == EField::Text ? EField::ElseText : EField::ElseAttackers;
	}
	if (Field == EField::Target || Field == EField::AnyUnits)
	{
		return EField::ElseTarget;
	}
	return WorldBuilderFields::GetIsPlace(Field) || Field == EField::PlacedUnit ? EField::ElsePlace : EField::Count;
}

bool WorldBuilderStatements::GetCanHaveExtra(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field)
{
	using EField = EWorldBuilderField;
	switch (Field)
	{
	case EField::Event: return Get(Kind).Role == EWorldBuilderStatementRole::Event || GetBringsUnits(Kind);
	case EField::ElsePlace: return GetElseField(Kind, EField::Place) == Field;
	case EField::ElseTarget: return GetElseField(Kind, EField::Target) == Field || GetElseField(Kind, EField::AnyUnits) == Field;
	case EField::ElseAttackers: return GetElseField(Kind, EField::Attackers) == Field;
	case EField::ElseText: return GetElseField(Kind, EField::Text) == Field;
	case EField::Numbers: return Get(Kind).Role != EWorldBuilderStatementRole::Number;
	default: return false;
	}
}

void WorldBuilderStatements::ForEachExtra(const FWorldBuilderStatement& Statement,
                                          const TFunctionRef<void(EWorldBuilderField Field)> Visitor)
{
	using EField = EWorldBuilderField;
	for (const EField Field : {EField::Event, EField::ElsePlace, EField::ElseTarget, EField::ElseAttackers})
	{
		if (Statement.GetKey(Field) != INDEX_NONE && GetCanHaveExtra(Statement.Kind, Field))
		{
			Visitor(Field);
		}
	}
	if (not Statement.ElseText.IsEmpty() && GetCanHaveExtra(Statement.Kind, EField::ElseText))
	{
		Visitor(EField::ElseText);
	}
	if (not Statement.Numbers.IsEmpty() && GetCanHaveExtra(Statement.Kind, EField::Numbers))
	{
		Visitor(EField::Numbers);
	}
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
	case EKind::OrderMove: return LOCTEXT("MoveWords", "go, walk, drive, march, send, route, waypoint");
	case EKind::OrderAttack: return LOCTEXT("AttackWords", "assault, advance, fight, send");
	case EKind::OrderAttackTarget: return LOCTEXT("AttackTargetWords", "kill, destroy, shoot, hunt, fight, focus");
	case EKind::OrderPatrol: return LOCTEXT("PatrolWords", "guard, back and forth, route, walk");
	case EKind::OrderEnter: return LOCTEXT("EnterWords", "garrison, bunker, house, occupy, go in");
	case EKind::OrderStop: return LOCTEXT("OrderStopWords", "halt, cancel, wait, hold");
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
	case EKind::UnitsInRegion:
	case EKind::MatchingUnitsInRegion: return LOCTEXT("RegionWords", "area, zone, count, type, health, fight, number of units");
	case EKind::AnyLost: return LOCTEXT("AnyLostWords", "dies, killed, death, lost, kill, tanks, killer");
	case EKind::AnyAttacked: return LOCTEXT("AnyAttackedWords", "damage, hit, shot, takes damage, fight");
	case EKind::AnyEnters:
	case EKind::AnyLeaves: return LOCTEXT("AnyRegionWords", "area, zone, trap, comes, goes, vehicle");
	case EKind::BuildingBuilt: return LOCTEXT("BuiltWords", "construction, construct, barracks, factory, expansion, defence, base");
	case EKind::UnitTrained: return LOCTEXT("TrainedWords", "training, production, produce, build, recruit, squad, tank");
	case EKind::TechResearched: return LOCTEXT("ResearchWords", "research, technology, upgrade, field kit");
	case EKind::Scavenged: return LOCTEXT("ScavengeWords", "wreck, crate, salvage, loot, find");
	case EKind::StrikeCalled: return LOCTEXT("CalledWords", "ability, support, plane, barrage, bomb, rocket, uses");
	case EKind::UnitFits: return LOCTEXT("FitsWords", "type, owner, health, filter, is a, unit type, vehicle, tank");
	case EKind::EventWas: return LOCTEXT("EventWords", "which, cause, reason, triggered by");
	case EKind::SwitchVariableChanges:
	case EKind::SwitchVariableIs:
	case EKind::SetSwitchVariable: return LOCTEXT("SwitchWords", "boolean, true, false, flag, on, off");
	case EKind::SetTextVariable: return LOCTEXT("TextVariableWords", "string, name, word");
	case EKind::SetPointVariable: return LOCTEXT("PointVariableWords", "point, position, location, save, store");
	case EKind::SetUnitVariable: return LOCTEXT("UnitVariableWords", "building, force, save, store, hero");
	case EKind::VariableIsKnown:
	case EKind::ForgetVariable: return LOCTEXT("FilledWords", "empty, clear, none, set");
	case EKind::TimerEnds:
	case EKind::TimerIs:
	case EKind::TimerHasLeft:
	case EKind::StartTimer:
	case EKind::ControlTimer:
	case EKind::AddTimerTime:
	case EKind::ShowTimer:
	case EKind::HideTimer:
	case EKind::NumberOfTimer: return LOCTEXT("TimerWords", "countdown, clock, expires, remaining, elapsed, window, unpause");
	case EKind::IfBlock: return LOCTEXT("IfWords", "branch, condition, otherwise");
	case EKind::WaitUntil:
	case EKind::WaitRanOut: return LOCTEXT("WaitWords", "wait for condition, maximum duration, timeout, pause");
	case EKind::RepeatTimes:
	case EKind::RepeatWhile:
	case EKind::RepeatForever:
	case EKind::NumberOfRound: return LOCTEXT("LoopWords", "loop, for each integer, again, infinite, iteration");
	case EKind::RepeatForUnits: return LOCTEXT("PickWords", "loop, pick each unit, picked unit, group, all units");
	case EKind::LeaveLoop: return LOCTEXT("BreakWords", "break, stop, exit");
	case EKind::NextRound: return LOCTEXT("ContinueWords", "continue, skip");
	case EKind::FixedNumber: return LOCTEXT("FixedWords", "constant, value");
	case EKind::RandomNumber: return LOCTEXT("RandomWords", "chance, dice, integer");
	case EKind::NumberByDifficulty: return LOCTEXT("DifficultyWords", "easy, hard, brutal, level");
	case EKind::NumbersCompare: return LOCTEXT("CompareWords", "calculate, equal, greater, less, expression");
	case EKind::VehicleDugOut: return LOCTEXT("DugOutWords", "scavenge, recover, tank, wreck");
	default: return FText();
	}
}

void WorldBuilderStatements::KeepWithinLimits(FWorldBuilderStatement& Statement)
{
	ForEachField(Statement, [&Statement](const FWorldBuilderFieldInfo& Info)
	{
		if (WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Number)
		{
			// Damaged files can hold infinities.
			const float Value = Statement.GetNumber(Info.Field);
			Statement.SetNumber(Info.Field, FMath::IsFinite(Value) ? FMath::Clamp(Value, Info.Min, Info.Max) : Info.Min);
		}
		if (Info.Field == EWorldBuilderField::Film)
		{
			Statement.Number = FMath::Clamp(Statement.Number, 0, WorldBuilderShotLimits::MaxFlight);
		}
		const bool bIsImpossible = Statement.Side == EWorldBuilderTriggerSide::Everybody
			|| (Info.bOnlyPlayers && Statement.Side == EWorldBuilderTriggerSide::Enemy);
		if (Info.Field == EWorldBuilderField::Side && bIsImpossible)
		{
			Statement.Side = EWorldBuilderTriggerSide::Players;
		}
	});
	Statement.Bases &= WorldBuilderFields::EveryOwner;
	WorldBuilderNumbers::KeepWithinLimits(Statement);
	WorldBuilderVariableTexts::Shorten(Statement.Text, GetMaxTextLength(Statement.Kind));
	WorldBuilderTextCut::Shorten(Statement.DateText, GetMaxTextLength(Statement.Kind, EWorldBuilderField::DateText));
	WorldBuilderTextCut::Shorten(Statement.ElseText, GetMaxTextLength(Statement.Kind, EWorldBuilderField::ElseText));
}

int32 WorldBuilderStatements::GetMaxTextLength(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field)
{
	if (Field == EWorldBuilderField::ElseText || Kind == EWorldBuilderStatementKind::SetTextVariable)
	{
		return Field == EWorldBuilderField::ElseText ? WorldBuilderTriggerLimits::MaxNameLength : WorldBuilderVariableLimits::MaxTextLength;
	}
	if (Kind == EWorldBuilderStatementKind::ShowTitle || Field == EWorldBuilderField::DateText)
	{
		return WorldBuilderShotLimits::MaxCaptionLength;
	}
	if (Kind == EWorldBuilderStatementKind::SetEndText)
	{
		return WorldBuilderTriggerLimits::MaxEndTextLength;
	}
	const bool bIsTitle = Kind == EWorldBuilderStatementKind::SetObjectiveTitle || Kind == EWorldBuilderStatementKind::SetThisTitle
		|| Kind == EWorldBuilderStatementKind::ShowCountdown || Kind == EWorldBuilderStatementKind::ShowTimer;
	return bIsTitle ? WorldBuilderMissionLimits::MaxTitleLength : WorldBuilderTriggerLimits::MaxMessageLength;
}

FString WorldBuilderStatements::FillText(const FWorldBuilderStatement& Statement, const TArray<FString>& Words)
{
	constexpr TCHAR Dots = static_cast<TCHAR>(0x2026);
	FString Text = WorldBuilderVariableTexts::Fill(Statement.Text, Words);
	const int32 MaxLength = GetMaxTextLength(Statement.Kind);
	// A message makes room for itself.
	if (MaxLength < WorldBuilderTriggerLimits::MaxMessageLength && Text.Len() > MaxLength)
	{
		WorldBuilderTextCut::Shorten(Text, MaxLength - 1);
		Text.AppendChar(Dots);
	}
	return Text;
}

bool WorldBuilderStatements::GetIsEmpty(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	switch (WorldBuilderFields::GetType(Field))
	{
	// A search without a region looks at the whole map.
	case EWorldBuilderFieldType::Key:
		return Statement.GetKey(Field) == (Field == EWorldBuilderField::SearchRegion ? WorldBuilderFields::LostRegion : INDEX_NONE);
	case EWorldBuilderFieldType::Text: return Statement.GetText(Field).TrimStartAndEnd().IsEmpty();
	case EWorldBuilderFieldType::Unit: return Statement.GetUnit(Field).IsNone();
	case EWorldBuilderFieldType::Owners: return (Statement.Bases & WorldBuilderFields::EveryOwner) == 0;
	case EWorldBuilderFieldType::Number: return not WorldBuilderNumbers::GetIsComplete(Statement, Field);
	default: return false;
	}
}

void WorldBuilderStatements::ForgetHiddenPlace(FWorldBuilderStatement& Statement)
{
	using EField = EWorldBuilderField;
	if (not GetHasPlace(Statement.Kind))
	{
		return;
	}
	for (const EField Field : {EField::SecondPoint, EField::NearPoint, EField::PlacedUnit, EField::SearchRegion})
	{
		if (not FindField(Statement, Field))
		{
			Statement.SetKey(Field, INDEX_NONE);
		}
	}
	if (not FindField(Statement, EField::Place) && not FindField(Statement, EField::Region))
	{
		Statement.PointKey = INDEX_NONE;
	}
}

bool WorldBuilderStatements::GetIsComplete(const FWorldBuilderStatement& Statement)
{
	bool bIsComplete = true;
	ForEachField(Statement, [&Statement, &bIsComplete](const FWorldBuilderFieldInfo& Info)
	{
		bIsComplete &= not GetIsEmpty(Statement, Info.Field);
	});
	return bIsComplete;
}

void WorldBuilderStatements::ForEachKey(FWorldBuilderStatement& Statement,
                                        const TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor)
{
	ForEachField(Statement, [&Statement, &Visitor](const FWorldBuilderFieldInfo& Info)
	{
		if (WorldBuilderFields::GetType(Info.Field) != EWorldBuilderFieldType::Key)
		{
			return;
		}
		int32 Key = Statement.GetKey(Info.Field);
		Visitor(Info.Field, Key);
		Statement.SetKey(Info.Field, Key);
	});
	ForEachExtra(Statement, [&Statement, &Visitor](const EWorldBuilderField Field)
	{
		if (WorldBuilderFields::GetIsMapKey(Field))
		{
			int32 Key = Statement.GetKey(Field);
			Visitor(Field, Key);
			Statement.SetKey(Field, Key);
		}
	});
	for (FWorldBuilderNumberStep& Step : Statement.Numbers)
	{
		ForEachKey(Step.Source, Visitor);
	}
}

#undef LOCTEXT_NAMESPACE
