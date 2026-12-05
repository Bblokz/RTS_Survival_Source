// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldEnemyPersonalitySettings.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#define LOCTEXT_NAMESPACE "WorldEnemyPersonalitySettings"

namespace WorldEnemyPersonalityDefaults
{
	const FName Standard(TEXT("Standard"));
	const TCHAR* const CommandLineSwitch = TEXT("-WorldEnemyPersonality=");

	FWorldEnemyPersonality Make(const FName PersonalityId, const FText& DisplayName, const TCHAR* DesignNote)
	{
		FWorldEnemyPersonality Personality;
		Personality.PersonalityId = PersonalityId;
		Personality.DisplayName = DisplayName;
		Personality.DesignNote = DesignNote;
		return Personality;
	}

	/** Reacts hard to every strike with armour, in few big pushes; the freeze gets what is left. */
	FWorldEnemyPersonality MakeHammer()
	{
		FWorldEnemyPersonality Hammer = Make(TEXT("Hammer"), LOCTEXT("Hammer", "The Hammer"),
		                                     TEXT("Answers every strike with armour. Slow freeze, hard missions near your last win."));
		Hammer.ReactionShareBias = 0.25f;
		Hammer.MinReactionShare = 0.2f;
		// Never the whole budget: the freeze must keep moving, or a player who raids every turn stops the clock.
		Hammer.MaxReactionShare = 0.8f;
		Hammer.MaxPiecesPerTurn = 4;
		Hammer.SaveUpUntilPoints = 8;
		Hammer.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietMediumArmorDivision, 2.f);
		Hammer.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietHeavyArmorDivision, 1.f);
		return Hammer;
	}

	/** Fortifies with convoys instead of fielding divisions; many targets, each a little stronger. */
	FWorldEnemyPersonality MakeQuartermaster()
	{
		FWorldEnemyPersonality Quartermaster = Make(TEXT("Quartermaster"), LOCTEXT("Quartermaster", "The Quartermaster"),
		                                            TEXT("Sends convoys, not armies. Targets ahead of you get fortified; raid the convoys."));
		Quartermaster.MinReactionShare = 0.15f;
		Quartermaster.DivisionShare = 0.25f;
		Quartermaster.MaxPiecesPerTurn = 4;
		Quartermaster.MaxTargetsPerTurn = 3;
		Quartermaster.TargetWeightNearPlayerHQ = 0.6f;
		return Quartermaster;
	}

	/** Puts the freeze first and guards the head of the relay chain with what it does spend. */
	FWorldEnemyPersonality MakeEngineer()
	{
		FWorldEnemyPersonality Engineer = Make(TEXT("Engineer"), LOCTEXT("Engineer", "The Engineer"),
		                                       TEXT("Lives for the freeze. Fast clock, weak reaction; its pieces guard the newest relay."));
		Engineer.ReactionShareBias = -0.2f;
		Engineer.MaxReactionShare = 0.5f;
		Engineer.MaxPiecesPerTurn = 2;
		Engineer.TargetWeightNearStrike = 0.3f;
		Engineer.TargetWeightNearChainHead = 1.f;
		return Engineer;
	}

	/** Takes the initiative: light, fast forces that besiege the player's buildings. */
	FWorldEnemyPersonality MakeRaider()
	{
		FWorldEnemyPersonality Raider = Make(TEXT("Raider"), LOCTEXT("Raider", "The Raider"),
		                                     TEXT("Does not wait for you. Light divisions besiege your build spots; guard them or lose their effect."));
		Raider.MinReactionShare = 0.35f;
		Raider.SiegeShare = 0.6f;
		Raider.MaxTargetsPerTurn = 3;
		Raider.TargetWeightNearStrike = 0.5f;
		Raider.TargetWeightNearPlayerHQ = 1.f;
		Raider.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietLightArmorDivision, 3.f);
		Raider.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietMediumArmorDivision, 1.f);
		return Raider;
	}

	/** Digs in around its own HQ and the wall and lets the player come. */
	FWorldEnemyPersonality MakeWarden()
	{
		FWorldEnemyPersonality Warden = Make(TEXT("Warden"), LOCTEXT("Warden", "The Warden"),
		                                     TEXT("Gives ground early and stacks everything near its HQ. Easy start, brutal end."));
		Warden.MinReactionShare = 0.25f;
		Warden.DivisionShare = 0.5f;
		Warden.TargetWeightNearStrike = 0.2f;
		Warden.TargetWeightNearEnemyHQ = 1.f;
		Warden.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietHeavyArmorDivision, 2.f);
		Warden.DivisionTypeWeights.Add(EWorldFieldDivisions::SovietMediumArmorDivision, 1.f);
		return Warden;
	}
}

UWorldEnemyPersonalitySettings::UWorldEnemyPersonalitySettings()
{
	namespace Defaults = WorldEnemyPersonalityDefaults;
	DefaultPersonalityId = Defaults::Standard;
	// Off until the personalities have been played: every campaign is the plain enemy unless one is forced.
	bPickPersonalityBySeed = false;

	// Every number at its default: the enemy turn as it was before personalities.
	Personalities.Add(Defaults::Make(Defaults::Standard, LOCTEXT("Standard", "The Commissar"),
	                                 TEXT("The plain enemy: reacts where you struck, in proportion to its alert.")));
	Personalities.Add(Defaults::MakeHammer());
	Personalities.Add(Defaults::MakeQuartermaster());
	Personalities.Add(Defaults::MakeEngineer());
	Personalities.Add(Defaults::MakeRaider());
	Personalities.Add(Defaults::MakeWarden());
}

const FWorldEnemyPersonality* UWorldEnemyPersonalitySettings::FindPersonality(const FName PersonalityId) const
{
	return Personalities.FindByPredicate([PersonalityId](const FWorldEnemyPersonality& Personality)
	{
		return Personality.PersonalityId == PersonalityId;
	});
}

FName UWorldEnemyPersonalitySettings::ChoosePersonalityIdForCampaign(const int32 CampaignSeed) const
{
	FString ForcedPersonality;
	if (FParse::Value(FCommandLine::Get(), WorldEnemyPersonalityDefaults::CommandLineSwitch, ForcedPersonality)
		&& FindPersonality(FName(*ForcedPersonality)) != nullptr)
	{
		return FName(*ForcedPersonality);
	}

	const int32 SeedIndex = WorldEnemyPersonalityRules::SelectPersonalityIndexForSeed(CampaignSeed, Personalities.Num());
	if (bPickPersonalityBySeed && Personalities.IsValidIndex(SeedIndex))
	{
		return Personalities[SeedIndex].PersonalityId;
	}

	if (FindPersonality(DefaultPersonalityId) != nullptr)
	{
		return DefaultPersonalityId;
	}
	return Personalities.Num() > 0 ? Personalities[0].PersonalityId : NAME_None;
}

FWorldEnemyPersonality UWorldEnemyPersonalitySettings::GetPersonalityOrDefault(const FName PersonalityId) const
{
	if (const FWorldEnemyPersonality* const Personality = FindPersonality(PersonalityId))
	{
		return *Personality;
	}

	const FWorldEnemyPersonality* const DefaultPersonality = FindPersonality(DefaultPersonalityId);
	return DefaultPersonality != nullptr ? *DefaultPersonality : FWorldEnemyPersonality();
}

#undef LOCTEXT_NAMESPACE
