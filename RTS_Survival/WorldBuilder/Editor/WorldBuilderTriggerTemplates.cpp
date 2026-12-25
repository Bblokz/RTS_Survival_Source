// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerTemplates.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"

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
		Trigger.Fail.Actions = {MakeLine(EKind::FailThisObjective)};
		Trigger.Complete.Actions = {MakeLine(EKind::CompleteThisObjective)};
	}

	/** Decides an objective, and says so with a title and a description. */
	void BeginObjective(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine, const FText& TitleWords, const FText& Words)
	{
		Trigger.bIsForObjective = true;
		FWorldBuilderStatement Title = MakeLine(EKind::SetThisTitle);
		Title.Text = TitleWords.ToString();
		FWorldBuilderStatement Description = MakeLine(EKind::SetThisDescription);
		Description.Text = Words.ToString();
		Trigger.Actions = {Title, Description};
		Trigger.Fail.Actions = {MakeLine(EKind::FailThisObjective)};
	}

	void FillHoldOut(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		constexpr float HoldMinutes = 10.f;
		constexpr float SecondsPerMinute = 60.f;
		BeginObjective(Trigger, MakeLine, LOCTEXT("HoldOutTitle", "Hold out"),
		               LOCTEXT("HoldOutWords", "Do not let them break through before the time is over."));
		FWorldBuilderStatement Clock = MakeLine(EKind::ShowCountdown);
		Clock.Text = LOCTEXT("HoldOutClock", "Hold out").ToString();
		Clock.Seconds = HoldMinutes * SecondsPerMinute;
		Trigger.Actions.Add(Clock);
		FWorldBuilderStatement Later = MakeLine(EKind::TimeIsAfter);
		Later.Minutes = HoldMinutes;
		Trigger.Complete.Conditions = {Later};
		Trigger.Complete.Actions = {
			MakeLine(EKind::CompleteThisObjective), MakeMessage(MakeLine, LOCTEXT("HoldOutThanks", "They are pulling back. Well done!"))
		};
	}

	void FillEscort(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		BeginObjective(Trigger, MakeLine, LOCTEXT("EscortTitle", "Escort the convoy"),
		               LOCTEXT("EscortWords", "Bring it to the marked place and keep it alive."));
		const FWorldBuilderStatement Arrived = MakeLine(EKind::UnitsInRegion);
		const FWorldBuilderStatement Alive = MakeLine(EKind::TargetIsAlive);
		FWorldBuilderStatement Mark = MakeLine(EKind::MarkPlace);
		Mark.PointKey = Arrived.PointKey;
		Mark.Icon = EWorldBuilderMarkIcon::Convoy;
		FWorldBuilderStatement Unmark = MakeLine(EKind::UnmarkPlace);
		Unmark.PointKey = Arrived.PointKey;
		Trigger.Actions.Add(Mark);
		Trigger.Complete.Conditions = {Arrived, Alive};
		Trigger.Complete.Actions = {MakeLine(EKind::CompleteThisObjective), Unmark};
		FWorldBuilderStatement Lost = MakeLine(EKind::TargetIsDestroyed);
		Lost.TargetKey = Alive.TargetKey;
		Trigger.Fail.Conditions = {Lost};
		Trigger.Fail.Actions = {MakeLine(EKind::FailThisObjective), Unmark};
	}

	void FillHiddenEnemies(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		constexpr int32 Enemies = 5;
		const FWorldBuilderStatement Enter = MakeLine(EKind::UnitsEnter);
		FWorldBuilderStatement Create = MakeLine(EKind::CreateUnits);
		Create.Side = EWorldBuilderTriggerSide::Enemy;
		Create.Number = Enemies;
		Create.PointKey = Enter.PointKey;
		FWorldBuilderStatement Attack = MakeLine(EKind::OrderAttack);
		Attack.TargetKey = WorldBuilderFields::JustCreated;
		Attack.PointKey = Enter.PointKey;
		Trigger.Events = {Enter};
		Trigger.Actions = {Create, Attack, MakeMessage(MakeLine, LOCTEXT("HiddenWords", "They were waiting for us! Open fire!"))};
	}

	/** The first trigger sends the wave, the second one marks it, and the third one gives the reward. */
	TArray<FWorldBuilderTrigger> MakeBossWave(const FMakeStatement MakeLine)
	{
		constexpr float StartMinutes = 10.f;
		constexpr int32 Reward = 500;
		const FWorldBuilderStatement Send = MakeLine(EKind::SendForce);
		const auto MakeAboutWave = [&MakeLine, &Send](const EKind Kind)
		{
			FWorldBuilderStatement Line = MakeLine(Kind);
			Line.TargetKey = Send.TargetKey;
			return Line;
		};
		TArray<FWorldBuilderTrigger> Triggers;
		FWorldBuilderTrigger& Start = Triggers.AddDefaulted_GetRef();
		Start.Name = LOCTEXT("BossStartName", "Boss wave").ToString();
		FWorldBuilderStatement Time = MakeLine(EKind::TimePassed);
		Time.Minutes = StartMinutes;
		FWorldBuilderStatement Music = MakeLine(EKind::PlayMusic);
		Music.Music = EWorldBuilderMusic::Combat;
		Start.Events = {Time};
		Start.Actions = {MakeMessage(MakeLine, LOCTEXT("BossWords", "Something big is coming this way. Get ready!")), Music, Send};
		FWorldBuilderTrigger& Arrival = Triggers.AddDefaulted_GetRef();
		Arrival.Name = LOCTEXT("BossMarkName", "Boss wave: mark").ToString();
		Arrival.Events = {MakeAboutWave(EKind::ForceArrived)};
		FWorldBuilderStatement Mark = MakeAboutWave(EKind::MarkTarget);
		Mark.Icon = EWorldBuilderMarkIcon::StrongEnemy;
		Arrival.Actions = {Mark};
		FWorldBuilderTrigger& Thanks = Triggers.AddDefaulted_GetRef();
		Thanks.Name = LOCTEXT("BossRewardName", "Boss wave: reward").ToString();
		Thanks.Events = {MakeAboutWave(EKind::TargetDestroyed)};
		FWorldBuilderStatement Gift = MakeLine(EKind::GiveResource);
		Gift.Amount = Reward;
		Thanks.Actions = {MakeLine(EKind::StopMusic), MakeMessage(MakeLine, LOCTEXT("BossThanks", "That was the worst of them. Good work!")), Gift};
		return Triggers;
	}

	void FillRepeatingWaves(FWorldBuilderTrigger& Trigger, const FMakeStatement MakeLine)
	{
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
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
	case EWorldBuilderTriggerTemplate::HoldOut: return LOCTEXT("HoldOut", "Objective: hold out for a time");
	case EWorldBuilderTriggerTemplate::Escort: return LOCTEXT("Escort", "Objective: escort to a region");
	case EWorldBuilderTriggerTemplate::HiddenEnemies: return LOCTEXT("HiddenEnemies", "Hidden enemies in a region");
	case EWorldBuilderTriggerTemplate::BossWave: return LOCTEXT("BossWave", "Boss wave with a reward");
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
	case EWorldBuilderTriggerTemplate::HoldOut:
		return LOCTEXT("HoldOutHint", "An objective that is completed ten minutes after the match begins, with a countdown on the screen. "
		               "Change both times together.");
	case EWorldBuilderTriggerTemplate::Escort:
		return LOCTEXT("EscortHint", "An objective that is completed when units of the players are in a region while a force of the players is "
		               "still alive, and fails when that is destroyed. Any unit of the players counts in the region. Needs a region and a "
		               "force of the players.");
	case EWorldBuilderTriggerTemplate::HiddenEnemies:
		return LOCTEXT("HiddenEnemiesHint", "The players enter a region, and five enemies appear there and attack at once. Needs a region.");
	case EWorldBuilderTriggerTemplate::BossWave:
		return LOCTEXT("BossWaveHint", "Three triggers: after ten minutes an attack wave is sent with a warning and battle music, it gets a mark "
		               "on the minimap when it arrives, and the players get resources when it is destroyed. Needs an attack wave or air drop.");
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
	if (Template == EWorldBuilderTriggerTemplate::BossWave)
	{
		return MakeBossWave(MakeLine);
	}
	FWorldBuilderTrigger Trigger;
	Trigger.Name = WorldBuilderTextCut::Left(GetName(Template).ToString(), WorldBuilderTriggerLimits::MaxNameLength);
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
	case EWorldBuilderTriggerTemplate::HoldOut:
		FillHoldOut(Trigger, MakeLine);
		break;
	case EWorldBuilderTriggerTemplate::Escort:
		FillEscort(Trigger, MakeLine);
		break;
	case EWorldBuilderTriggerTemplate::HiddenEnemies:
		FillHiddenEnemies(Trigger, MakeLine);
		break;
	default:
		FillRepeatingWaves(Trigger, MakeLine);
		break;
	}
	return {Trigger};
}

#undef LOCTEXT_NAMESPACE
