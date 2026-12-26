// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainTexts.h"

#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "ShieldRailRoundhouseYard.h"
#include "ShieldRailTrainPilot.h"

#define LOCTEXT_NAMESPACE "ShieldRailTrain"

FText ShieldRailTrainTexts::GetFaultText(const EShieldRailTrainFault Fault)
{
	switch (Fault)
	{
	case EShieldRailTrainFault::NoRoundhouse:
		return LOCTEXT("NoRoundhouse", "The train has no roundhouse");
	case EShieldRailTrainFault::NotBuilt:
		return LOCTEXT("NotBuilt", "Build a motor wagon first");
	case EShieldRailTrainFault::LoopNotBuilt:
		return LOCTEXT("LoopNotBuilt", "No patrol round the base: the loop is not closed");
	case EShieldRailTrainFault::LoopIsCut:
		return LOCTEXT("LoopIsCut", "No patrol round the base: the loop is cut");
	case EShieldRailTrainFault::LoopTooShort:
		return LOCTEXT("LoopTooShort", "No patrol round the base: the train is too long for the loop");
	case EShieldRailTrainFault::NoWay:
		return LOCTEXT("NoWay", "No track to there for the train");
	case EShieldRailTrainFault::NoExit:
		return LOCTEXT("NoExit", "No open track at the roundhouse");
	case EShieldRailTrainFault::BaseLost:
		return LOCTEXT("BaseLost", "The train stands still without an HQ");
	case EShieldRailTrainFault::StuckOnCut:
		return LOCTEXT("StuckOnCut", "The track under the train is cut");
	default:
		return FText::GetEmpty();
	}
}

FText ShieldRailTrainTexts::GetRefusalText(const EShieldRailWagonRefusal Refusal)
{
	switch (Refusal)
	{
	case EShieldRailWagonRefusal::MotorFirst:
		return LOCTEXT("MotorFirst", "The motor wagon comes first");
	case EShieldRailWagonRefusal::OneMotor:
		return LOCTEXT("OneMotor", "The train has a motor wagon");
	case EShieldRailWagonRefusal::Full:
		return LOCTEXT("Full", "All four stalls are taken");
	case EShieldRailWagonRefusal::TrainIsOut:
		return LOCTEXT("TrainIsOut", "The train is out: call it home first");
	default:
		return FText::GetEmpty();
	}
}

FText ShieldRailTrainTexts::GetWagonName(const EShieldRailWagonKind Kind)
{
	switch (Kind)
	{
	case EShieldRailWagonKind::Rocket:
		return LOCTEXT("Rocket", "Rocket wagon");
	case EShieldRailWagonKind::Flak:
		return LOCTEXT("Flak", "Flak wagon");
	case EShieldRailWagonKind::Troop:
		return LOCTEXT("Troop", "Troop wagon");
	default:
		return LOCTEXT("Motor", "Motor wagon");
	}
}

FText ShieldRailTrainTexts::GetSecondRoundhouseText()
{
	return LOCTEXT("SecondRoundhouse", "The base has a roundhouse");
}

FText ShieldRailTrainTexts::GetNotStandingText()
{
	return LOCTEXT("NotStanding", "The roundhouse is not finished");
}

FText ShieldRailTrainTexts::GetCutOffText()
{
	return LOCTEXT("CutOff", "No route to HQ");
}

void ShieldRailTrainTexts::Show(const AActor& Unit, const FText& Text)
{
	if (Text.IsEmpty() || FRTSPlayers::GetOwningPlayerOfActor(&Unit) != FRTSPlayerStates::GetLocalPlayer(&Unit))
	{
		return;
	}
	ACPPController* Controller = FRTS_Statics::GetRTSController(&Unit);
	if (IsValid(Controller))
	{
		Controller->DisplayErrorText(Text);
	}
}

void ShieldRailTrainTexts::ShowFault(const AActor& Unit, const EShieldRailTrainFault Fault)
{
	Show(Unit, GetFaultText(Fault));
}

void ShieldRailTrainTexts::ShowGoesHome(const AActor& Unit)
{
	Show(Unit, LOCTEXT("GoesHome", "The armoured train goes home for repairs"));
}

void ShieldRailTrainTexts::ShowTrackTaken(const AActor& Unit)
{
	Show(Unit, LOCTEXT("TrackTaken", "Something stands on the track of the train"));
}

void ShieldRailTrainTexts::ShowMakesRoom(const AActor& Unit)
{
	Show(Unit, LOCTEXT("MakesRoom", "The armoured train goes home: a rail car has to pass"));
}

#undef LOCTEXT_NAMESPACE
