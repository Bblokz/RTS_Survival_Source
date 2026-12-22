#include "CoopHudText.h"

#define LOCTEXT_NAMESPACE "CoopHud"

namespace CoopHudWords
{
	FText Patrols(const FText& Rule, const FText& Format, const FCoopHudPlate& Plate)
	{
		if (Plate.Detail == CoopDetail::PatrolsUnseen || Format.IsEmpty())
		{
			return Rule;
		}
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("0"), Plate.Progress);
		Arguments.Add(TEXT("Count"), Plate.Progress);
		Arguments.Add(TEXT("Patrols"), Plate.Progress);
		const FText Report = Plate.Detail == CoopDetail::PatrolsGone
			? LOCTEXT("PatrolsGone", "The Soviet patrols are gone. Stay quiet.") : FText::Format(Format, Arguments);
		return Rule.IsEmpty() ? Report : FText::Format(INVTEXT("{0}\n{1}"), Rule, Report);
	}

	FText Relay(const FText& Task, const FCoopHudPlate& Plate)
	{
		constexpr uint32 MsPerSecond = 1000;
		switch (Plate.Detail)
		{
		case CoopDetail::RelayRunning:
			return FText::Format(LOCTEXT("RelayRunning", "Pulling the survey data: {0} / {1} s"),
				Plate.Progress / MsPerSecond, Plate.Target / MsPerSecond);
		case CoopDetail::RelayContested:
			return LOCTEXT("RelayContested", "Transfer paused: enemy infantry in the bunker.");
		case CoopDetail::RelayEmpty:
			return LOCTEXT("RelayEmpty", "Transfer paused: move infantry into the bunker.");
		default:
			return Task;
		}
	}

	FText Response(const FText& News, const uint32 Detail)
	{
		switch (Detail)
		{
		case CoopDetail::ResponseComing:
			return LOCTEXT("ResponseComing", "The Soviets know you are here. A response force is coming from the east, "
				"by rail and by road, straight at your base.");
		case CoopDetail::ResponseDelayed:
			return LOCTEXT("ResponseDelayed", "The Soviets know you are here. Your sabotage at the rail yard holds their "
				"trains back for now.");
		default:
			return News;
		}
	}

	FCoopHudText Rail(const FCoopHudPlate& Plate)
	{
		if (not Plate.Detail)
		{
			return {LOCTEXT("RailPrepTitle", "Brace for the rail assault"), LOCTEXT("RailPrep",
				"Soviet patrols are already attacking your base. When the timer runs out, the response force arrives by "
				"train at the rail yard and storms your HQ.")};
		}
		if (Plate.Detail < CoopDetail::RailSurvivors)
		{
			return {LOCTEXT("RailWavesTitle", "Hold out against the rail assault"), LOCTEXT("RailWaves",
				"Soviet trains keep unloading troops at the rail yard. Hold your HQ until the last train has come, then "
				"destroy what is left of the response force.")};
		}
		return {FText::Format(LOCTEXT("RailRestTitle", "Kill remaining Soviet forces <Text_SubTitle>{0}</>"),
			Plate.Detail - CoopDetail::RailSurvivors), LOCTEXT("RailRest", "The rail assault is broken. Destroy the "
			"Soviet units still on the map; they are marked on the minimap.")};
	}
}

FCoopHudText CoopHudText::MakePlate(const FCoopHudText& Authored, const FText& PatrolFormat, const FCoopHudPlate& Plate)
{
	using namespace CoopHudWords;
	const uint32 Left = Plate.Target - FMath::Min(Plate.Progress, Plate.Target);
	switch (EBerlinStage(Plate.Stage))
	{
	case EBerlinStage::StayUndetected:
		return {Authored.Title, Patrols(Authored.Description, PatrolFormat, Plate)};
	case EBerlinStage::StopRunners:
		return {Authored.Title, FText::Format(LOCTEXT("Runners", "{0} Runners left: {1}"),
			Authored.Description, Plate.Progress)};
	case EBerlinStage::HoldRelay:
		return {Authored.Title, Relay(Authored.Description, Plate)};
	case EBerlinStage::ResponseForce:
		return {Authored.Title, Response(Authored.Description, Plate.Detail)};
	case EBerlinStage::Counterattack:
		return Rail(Plate);
	case EBerlinStage::RailYard:
		return {Authored.Title, FText::Format(LOCTEXT("Sabotage", "Send Scavengers to sabotage the unloading ramp and "
			"the switch tower before the alarm. Targets left: {0}"), Left)};
	case EBerlinStage::RaidReichstag:
		return {FText::Format(LOCTEXT("ShieldBuildings", "Shield buildings destroyed:  <Text_SubTitle>{0}/{1}</>"),
			Plate.Progress, Plate.Target), Authored.Description};
	case EBerlinStage::ForgeStation:
		return {FText::Format(LOCTEXT("StationParts", "Station parts destroyed:  <Text_Accent>{0}/{1}</>"),
			Plate.Progress, Plate.Target), Authored.Description};
	default:
		return Authored;
	}
}

FText CoopHudText::MakeTimerLabel(const FText& Title, const FCoopHudPlate* Plate)
{
	if (not Plate || EBerlinStage(Plate->Stage) != EBerlinStage::Counterattack)
	{
		return Title;
	}
	if (not Plate->Detail)
	{
		return LOCTEXT("RailArrives", "Rail assault arrives in");
	}
	return FText::Format(LOCTEXT("NextTrain", "Next train ({0}/{1}) in"), Plate->Detail + 1, Plate->Target);
}

#undef LOCTEXT_NAMESPACE
