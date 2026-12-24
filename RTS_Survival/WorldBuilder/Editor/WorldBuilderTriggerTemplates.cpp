// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerTemplates.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerTemplates"

namespace WorldBuilderTriggerTemplatesPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using FMakeStatement = TFunctionRef<FWorldBuilderStatement(EKind)>;

	FWorldBuilderStatement MakeMessage(const FMakeStatement MakeLine, const FText& Words)
	{
		FWorldBuilderStatement Message = MakeLine(EKind::ShowMessage);
		Message.Text = Words.ToString();
		return Message;
	}

	FWorldBuilderStatement MakeWait(const FMakeStatement MakeLine, const float Seconds)
	{
		FWorldBuilderStatement Wait = MakeLine(EKind::Wait);
		Wait.Seconds = Seconds;
		return Wait;
	}

	void FillAmbush(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		constexpr float SecondsToAttack = 5.f;
		Trigger.Events = {MakeLine(EKind::UnitsEnter)};
		Trigger.Actions = {
			MakeMessage(MakeLine, LOCTEXT("AmbushWords", "It is an ambush! Take cover!")),
			MakeLine(EKind::PingPlace),
			MakeWait(MakeLine, SecondsToAttack),
			MakeLine(EKind::SendForce)
		};
	}

	/** The first trigger starts the objective, the second one gives the reward for it. */
	TArray<FWorldBuilderTrigger> MakeExtraObjective(const FMakeStatement MakeLine)
	{
		constexpr float StartMinutes = 4.f;
		constexpr int32 Reward = 500;
		TArray<FWorldBuilderTrigger> Triggers;
		FWorldBuilderTrigger& Start = Triggers.AddDefaulted_GetRef();
		Start.Name = LOCTEXT("ExtraStartName", "Extra objective").ToString();
		FWorldBuilderStatement Time = MakeLine(EKind::TimePassed);
		Time.Minutes = StartMinutes;
		Start.Events = {Time};
		const FWorldBuilderStatement Objective = MakeLine(EKind::StartObjective);
		Start.Actions = {MakeMessage(MakeLine, LOCTEXT("ExtraWords", "Command has one more task for you.")), Objective};
		FWorldBuilderTrigger& Thanks = Triggers.AddDefaulted_GetRef();
		Thanks.Name = LOCTEXT("ExtraRewardName", "Extra objective: reward").ToString();
		FWorldBuilderStatement Done = MakeLine(EKind::ObjectiveCompleted);
		Done.Objective = Objective.Objective;
		Thanks.Events = {Done};
		FWorldBuilderStatement Gift = MakeLine(EKind::GiveResource);
		Gift.Amount = Reward;
		Thanks.Actions = {MakeMessage(MakeLine, LOCTEXT("RewardWords", "Well done. Command sends supplies for your trouble.")), Gift};
		return Triggers;
	}

	void FillReinforcements(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		constexpr float ArrivalMinutes = 5.f;
		FWorldBuilderStatement Time = MakeLine(EKind::TimePassed);
		Time.Minutes = ArrivalMinutes;
		Trigger.Events = {Time};
		Trigger.Actions = {MakeLine(EKind::CreateUnits), MakeLine(EKind::PlayLine)};
	}

	void FillAlarm(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		constexpr float SecondsToAttack = 20.f;
		Trigger.Events = {MakeLine(EKind::TargetDestroyed)};
		Trigger.Actions = {
			MakeMessage(MakeLine, LOCTEXT("AlarmWords", "They know that we are here. Expect a counterattack.")),
			MakeWait(MakeLine, SecondsToAttack),
			MakeLine(EKind::SendForce)
		};
	}

	/** FWorldBuilderTriggerEditor finds the objective for it. */
	void FillDestroyObjective(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		Trigger.bIsForObjective = true;
		FWorldBuilderStatement Title = MakeLine(EKind::SetThisTitle);
		Title.Text = LOCTEXT("DestroyTitle", "Destroy the target").ToString();
		FWorldBuilderStatement Description = MakeLine(EKind::SetThisDescription);
		Description.Text = LOCTEXT("DestroyWords", "Find it and leave nothing standing.").ToString();
		Trigger.Actions = {Title, Description};
		Trigger.Complete.Conditions = {MakeLine(EKind::TargetIsDestroyed)};
		Trigger.Complete.Actions = {MakeLine(EKind::CompleteThisObjective)};
	}

	void FillRepeatingWaves(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		Trigger.bRepeats = true;
		Trigger.Events = {MakeLine(EKind::EveryMinutes)};
		Trigger.Actions = {MakeLine(EKind::SendForce)};
	}
}

FText WorldBuilderTriggerTemplates::GetName(const EWorldBuilderTriggerTemplate Template)
{
	switch (Template)
	{
	case EWorldBuilderTriggerTemplate::Ambush: return LOCTEXT("Ambush", "Ambush in a region");
	case EWorldBuilderTriggerTemplate::ExtraObjective: return LOCTEXT("ExtraObjective", "Extra objective with a reward");
	case EWorldBuilderTriggerTemplate::Reinforcements: return LOCTEXT("Reinforcements", "Reinforcements at a set time");
	case EWorldBuilderTriggerTemplate::Alarm: return LOCTEXT("Alarm", "Counterattack when something falls");
	case EWorldBuilderTriggerTemplate::DestroyObjective: return LOCTEXT("DestroyObjective", "Objective: destroy a building");
	default: return LOCTEXT("RepeatingWaves", "Waves again and again");
	}
}

FText WorldBuilderTriggerTemplates::GetHint(const EWorldBuilderTriggerTemplate Template)
{
	switch (Template)
	{
	case EWorldBuilderTriggerTemplate::Ambush:
		return LOCTEXT("AmbushHint", "The players enter a region, get a warning, and five seconds later an attack wave is sent. "
		               "The time until the first arrival of that wave comes on top. Needs a region and an attack wave or air drop.");
	case EWorldBuilderTriggerTemplate::ExtraObjective:
		return LOCTEXT("ExtraObjectiveHint", "Two triggers: after four minutes the last objective of the list starts, and whoever "
		               "completes it gets resources. The players need it to win, unless it is a bonus objective.");
	case EWorldBuilderTriggerTemplate::Reinforcements:
		return LOCTEXT("ReinforcementsHint", "After five minutes units of the players appear at a point and the announcer says so. Needs "
		               "a point.");
	case EWorldBuilderTriggerTemplate::Alarm:
		return LOCTEXT("AlarmHint", "A building or force is destroyed, the players get a warning, and twenty seconds later an attack "
		               "wave is sent. The time until the first arrival of that wave comes on top. Needs a target and an attack wave or "
		               "air drop.");
	case EWorldBuilderTriggerTemplate::DestroyObjective:
		return LOCTEXT("DestroyObjectiveHint", "An objective that starts at once and is completed when a building or force is gone. Needs "
		               "a target.");
	default:
		return LOCTEXT("RepeatingWavesHint", "Every three minutes the same attack wave is sent again, for the whole match. The time until "
		               "its first arrival comes on top. Needs an attack wave that comes once.");
	}
}

TArray<FWorldBuilderTrigger> WorldBuilderTriggerTemplates::MakeTriggers(
	const EWorldBuilderTriggerTemplate Template, const TFunctionRef<FWorldBuilderStatement(EWorldBuilderStatementKind)> MakeLine)
{
	using namespace WorldBuilderTriggerTemplatesPrivate;
	if (Template == EWorldBuilderTriggerTemplate::ExtraObjective)
	{
		return MakeExtraObjective(MakeLine);
	}
	FWorldBuilderTrigger Trigger;
	Trigger.Name = GetName(Template).ToString().Left(WorldBuilderTriggerLimits::MaxNameLength);
	switch (Template)
	{
	case EWorldBuilderTriggerTemplate::Ambush:
		FillAmbush(Trigger, MakeLine);
		break;
	case EWorldBuilderTriggerTemplate::Reinforcements:
		FillReinforcements(Trigger, MakeLine);
		break;
	case EWorldBuilderTriggerTemplate::Alarm:
		FillAlarm(Trigger, MakeLine);
		break;
	case EWorldBuilderTriggerTemplate::DestroyObjective:
		FillDestroyObjective(Trigger, MakeLine);
		break;
	default:
		FillRepeatingWaves(Trigger, MakeLine);
		break;
	}
	return {Trigger};
}

#undef LOCTEXT_NAMESPACE
