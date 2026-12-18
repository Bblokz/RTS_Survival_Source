// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishDecisionTree.h"

#include "RTS_Survival/Enemy/StrategicAI/StochasticDecisionTree/StochasticDecisionTree.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicActions/StrategicActions.h"

namespace
{
	using EFocus = EAITrainingFocus;
	using ESpecialty = EAITrainingFocusSpecialty;
	using EAction = EStrategicAITopLevelAction;

	/** One sub-action: its class, score (pressure weight), unit family, role and unit count. */
	struct FSubActionSpec
	{
		TSubclassOf<UStrategicAISubAction> Class;
		float Score = 1.f;
		EFocus Focus = EFocus::NoFocus;
		ESpecialty Specialty = ESpecialty::NoTrainingPressure;
		// 0 keeps the mission's min/max units.
		int32 MinUnits = 0;
		int32 MaxUnits = 0;
	};

	/** The part of a personality that options cannot change. */
	struct FCoreSpec
	{
		float AttackScore = 1.f;
		float DefendScore = 1.f;
		TArray<FSubActionSpec> Attack;
		TArray<FSubActionSpec> Defend;
	};

	/** Inclusive bounds for an option's attack style. */
	struct FAttackStyleRange
	{
		int32 MinUnitsLow;
		int32 MinUnitsHigh;
		int32 MaxUnitsLow;
		int32 MaxUnitsHigh;
		float CooldownLow;
		float CooldownHigh;
	};

	/** One default option: extras on top of the core and, when overridden, its own attack style. */
	struct FOptionSpec
	{
		FName Name;
		TArray<FSubActionSpec> ExtraAttack;
		TArray<FSubActionSpec> ExtraDefend;
		bool bOverrideAttackStyle = false;
		FSkirmishAttackStyle AttackStyle;
	};

	// Unit counts the survival tree gives its heavy push and light tank raid.
	constexpr int32 HeavyPushMinUnits = 2;
	constexpr int32 HeavyPushMaxUnits = 10;
	constexpr int32 LightRaidUnits = 5;

	UClass* AttackHQ() { return USubAction_AttackMoveToPlayerHQ::StaticClass(); }
	UClass* AttackUnits() { return USubAction_AttackMoveToPlayerUnits::StaticClass(); }
	UClass* RaidResources() { return USubAction_AttackMoveToPlayerResourceBuildings::StaticClass(); }
	UClass* FlankHeavies() { return USubAction_FlankPlayerHeavies::StaticClass(); }
	UClass* DefendBase() { return USubAction_DefendBase::StaticClass(); }

	FSubActionSpec HeavyPushSpec(const float Score, const EFocus Focus = EFocus::HeavyTanks,
	                             const ESpecialty Specialty = ESpecialty::AntiInfantry)
	{
		return {USubAction_HeavyTankPushPlayerBaseOrUnits::StaticClass(), Score, Focus, Specialty,
		        HeavyPushMinUnits, HeavyPushMaxUnits};
	}

	FSubActionSpec LightRaidSpec(const float Score)
	{
		return {USubAction_LightTanksAttackPlayerUnits::StaticClass(), Score, EFocus::LightTanks,
		        ESpecialty::GeneralPurpose, LightRaidUnits, LightRaidUnits};
	}

	FOptionSpec WithAttackStyle(FOptionSpec Spec, const int32 MinUnits, const int32 MaxUnits, const float Cooldown)
	{
		Spec.bOverrideAttackStyle = true;
		Spec.AttackStyle.MinUnitsPerAttack = MinUnits;
		Spec.AttackStyle.MaxUnitsPerAttack = MaxUnits;
		Spec.AttackStyle.CooldownSeconds = Cooldown;
		return Spec;
	}

	// An option that raids harvesters more (or less) often than its personality.
	FOptionSpec WithRaids(FOptionSpec Spec, const float RaidChance)
	{
		Spec.AttackStyle.bOverrideRaids = true;
		Spec.AttackStyle.RaidChance = RaidChance;
		return Spec;
	}

	// ------------------------------------------------------------------
	// Fixed cores and tempo ranges
	// ------------------------------------------------------------------

	/**
	 * What makes each personality itself, whatever option it picks: Balanced attacks the HQ with medium tanks and
	 * holds infantry at home; Aggressive raids with light tanks and leaves little home; Defensive keeps infantry and
	 * anti-tank armour at home and only flanks; Steamroller pushes heavy tanks at the HQ.
	 */
	FCoreSpec CoreFor(const ESkirmishPersonality Personality)
	{
		switch (Personality)
		{
		case ESkirmishPersonality::Aggressive:
			return {3.f, 0.5f,
			        {LightRaidSpec(2.f), {AttackUnits(), 2.f, EFocus::Infantry, ESpecialty::AntiInfantry}},
			        {{DefendBase(), 1.f, EFocus::Infantry, ESpecialty::AntiInfantry}}};
		case ESkirmishPersonality::Defensive:
			return {1.f, 3.f,
			        {{FlankHeavies(), 1.5f, EFocus::MediumTanks, ESpecialty::AntiTank}},
			        {{DefendBase(), 3.f, EFocus::Infantry, ESpecialty::AntiInfantry},
			         {DefendBase(), 2.f, EFocus::MediumTanks, ESpecialty::AntiTank}}};
		case ESkirmishPersonality::Steamroller:
			return {2.5f, 0.75f,
			        {HeavyPushSpec(3.f), {AttackHQ(), 2.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier}},
			        {{DefendBase(), 1.f, EFocus::Infantry, ESpecialty::AntiInfantry}}};
		default:
			return {2.f, 1.f,
			        {{AttackHQ(), 2.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier},
			         {AttackUnits(), 1.5f, EFocus::Infantry, ESpecialty::AntiInfantry}},
			        {{DefendBase(), 2.f, EFocus::Infantry, ESpecialty::AntiInfantry}}};
		}
	}

	/** Each range holds the personality's own default tempo (SkirmishScoutingComponent). */
	FAttackStyleRange AttackStyleRangeFor(const ESkirmishPersonality Personality)
	{
		switch (Personality)
		{
		case ESkirmishPersonality::Aggressive:
			return {1, 3, 3, 6, 10.f, 25.f};
		case ESkirmishPersonality::Defensive:
			return {4, 6, 7, 12, 45.f, 80.f};
		case ESkirmishPersonality::Steamroller:
			return {5, 8, 10, 16, 35.f, 60.f};
		default:
			return {2, 4, 5, 9, 25.f, 40.f};
		}
	}

	// ------------------------------------------------------------------
	// Default options (extras on top of the core)
	// ------------------------------------------------------------------

	TArray<FOptionSpec> BalancedOptions()
	{
		return {
			// Core + these = the survival tree (DA_SurvivalWaveSettings) every skirmish AI used before 2026-12-10.
			{TEXT("Combined arms"),
			 {{AttackHQ(), 1.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier},
			  {AttackUnits(), 0.5f, EFocus::Infantry, ESpecialty::AntiInfantry},
			  {RaidResources(), 1.5f, EFocus::LightTanks, ESpecialty::GeneralPurpose},
			  HeavyPushSpec(2.5f), LightRaidSpec(1.5f),
			  {FlankHeavies(), 1.5f, EFocus::LightTanks, ESpecialty::AntiTank}},
			 {{DefendBase(), 1.f, EFocus::Infantry, ESpecialty::AntiInfantry}}},
			WithAttackStyle({TEXT("Armoured core"),
			                 {{FlankHeavies(), 2.f, EFocus::MediumTanks, ESpecialty::AntiTank}, HeavyPushSpec(2.f),
			                  {AttackUnits(), 1.5f, EFocus::MediumTanks, ESpecialty::GeneralPurpose}},
			                 {{DefendBase(), 0.5f, EFocus::Infantry, ESpecialty::AntiTank}}}, 3, 7, 35.f),
			WithAttackStyle({TEXT("Infantry screen"),
			                 {{AttackUnits(), 1.5f, EFocus::Infantry, ESpecialty::AntiInfantry},
			                  {AttackHQ(), 2.f, EFocus::Infantry, ESpecialty::AntiTank}, LightRaidSpec(1.5f),
			                  {RaidResources(), 1.5f, EFocus::LightTanks, ESpecialty::GeneralPurpose}},
			                 {{DefendBase(), 1.f, EFocus::Infantry, ESpecialty::AntiInfantry}}}, 3, 8, 30.f),
		};
	}

	TArray<FOptionSpec> AggressiveOptions()
	{
		return {
			{TEXT("Light tank raids"),
			 {LightRaidSpec(1.f), {AttackUnits(), 0.5f, EFocus::Infantry, ESpecialty::AntiInfantry},
			  {RaidResources(), 2.5f, EFocus::LightTanks, ESpecialty::GeneralPurpose},
			  {AttackHQ(), 2.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier},
			  {FlankHeavies(), 2.f, EFocus::LightTanks, ESpecialty::AntiTank}, HeavyPushSpec(1.f)},
			 {{DefendBase(), 0.5f, EFocus::Infantry, ESpecialty::AntiInfantry}}},
			WithAttackStyle({TEXT("Infantry rush"),
			                 {{AttackUnits(), 1.f, EFocus::Infantry, ESpecialty::AntiInfantry},
			                  {AttackHQ(), 2.5f, EFocus::Infantry, ESpecialty::GeneralPurpose},
			                  {RaidResources(), 2.f, EFocus::LightTanks, ESpecialty::GeneralPurpose},
			                  {FlankHeavies(), 1.f, EFocus::Infantry, ESpecialty::AntiTank}},
			                 {}}, 2, 5, 15.f),
			WithRaids(WithAttackStyle({TEXT("Harvester hunters"),
			                           {{RaidResources(), 3.5f, EFocus::LightTanks, ESpecialty::GeneralPurpose},
			                            LightRaidSpec(0.5f), {FlankHeavies(), 1.5f, EFocus::LightTanks, ESpecialty::AntiTank}},
			                           {}}, 2, 4, 20.f), 0.95f),
		};
	}

	TArray<FOptionSpec> DefensiveOptions()
	{
		return {
			{TEXT("Hold the line"),
			 {{AttackUnits(), 2.f, EFocus::MediumTanks, ESpecialty::AntiTank},
			  {FlankHeavies(), 0.5f, EFocus::MediumTanks, ESpecialty::AntiTank},
			  {AttackHQ(), 1.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier}, HeavyPushSpec(1.f)},
			 {{DefendBase(), 0.5f, EFocus::MediumTanks, ESpecialty::AntiTank}}},
			WithAttackStyle({TEXT("Tank destroyer reserve"),
			                 {{FlankHeavies(), 1.f, EFocus::MediumTanks, ESpecialty::AntiTank},
			                  {AttackUnits(), 1.f, EFocus::MediumTanks, ESpecialty::AntiTank}},
			                 {{DefendBase(), 1.f, EFocus::MediumTanks, ESpecialty::AntiTank},
			                  {DefendBase(), 1.5f, EFocus::Infantry, ESpecialty::AntiTank}}}, 4, 8, 55.f),
			WithAttackStyle({TEXT("Counterpunch"),
			                 {HeavyPushSpec(2.5f), {AttackHQ(), 2.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier}},
			                 {}}, 6, 12, 75.f),
		};
	}

	TArray<FOptionSpec> SteamrollerOptions()
	{
		return {
			{TEXT("Heavy spearhead"),
			 {HeavyPushSpec(1.f), {AttackHQ(), 1.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier},
			  {AttackUnits(), 1.5f, EFocus::Infantry, ESpecialty::AntiInfantry},
			  {FlankHeavies(), 1.5f, EFocus::MediumTanks, ESpecialty::AntiTank}},
			 {{DefendBase(), 0.5f, EFocus::Infantry, ESpecialty::AntiInfantry}}},
			WithAttackStyle({TEXT("Medium tide"),
			                 {{AttackHQ(), 2.f, EFocus::MediumTanks, ESpecialty::GeneralPurpose},
			                  {AttackUnits(), 2.5f, EFocus::MediumTanks, ESpecialty::AntiTank}},
			                 {}}, 8, 16, 60.f),
			WithAttackStyle({TEXT("Siege column"),
			                 {HeavyPushSpec(0.5f), {AttackHQ(), 1.f, EFocus::MediumTanks, ESpecialty::SpecialWeaponCarrier},
			                  {AttackUnits(), 1.f, EFocus::Infantry, ESpecialty::AntiTank}},
			                 {{DefendBase(), 0.5f, EFocus::Infantry, ESpecialty::AntiInfantry}}}, 5, 12, 40.f),
		};
	}

	TArray<FOptionSpec> OptionSpecsFor(const ESkirmishPersonality Personality)
	{
		switch (Personality)
		{
		case ESkirmishPersonality::Aggressive:
			return AggressiveOptions();
		case ESkirmishPersonality::Defensive:
			return DefensiveOptions();
		case ESkirmishPersonality::Steamroller:
			return SteamrollerOptions();
		default:
			return BalancedOptions();
		}
	}

	UStrategicAISubAction* MakeSubAction(UObject& Outer, const FSubActionSpec& Spec)
	{
		UStrategicAISubAction* SubAction = NewObject<UStrategicAISubAction>(&Outer, Spec.Class, NAME_None,
		                                                                    RF_Transactional);
		SubAction->ConfigureTrainingPressure(Spec.Score, Spec.Focus, Spec.Specialty);
		if (Spec.MaxUnits > 0)
		{
			SubAction->OverrideMinMaxUnitsNeeded(Spec.MinUnits, Spec.MaxUnits);
		}
		return SubAction;
	}

	void AddCoreSubActions(UStochasticDecisionTree& Tree, FStrategicAIAction& Action,
	                       const TArray<FSubActionSpec>& Specs)
	{
		for (const FSubActionSpec& Spec : Specs)
		{
			Action.GetSubActions().Add(MakeSubAction(Tree, Spec));
		}
	}

	/** Copies the option's extras into the tree: the asset's sub-actions are shared by every AI of the match. */
	void AddExtraSubActions(UStochasticDecisionTree& Tree, FStrategicAIAction& Action,
	                        const TArray<TObjectPtr<UStrategicAISubAction>>& Extras)
	{
		for (const TObjectPtr<UStrategicAISubAction>& Extra : Extras)
		{
			if (not IsValid(Extra))
			{
				continue;
			}
			Action.GetSubActions().Add(DuplicateObject<UStrategicAISubAction>(Extra.Get(), &Tree));
		}
	}

	FString GetFocusName(const EFocus Focus)
	{
		return StaticEnum<EFocus>()->GetNameStringByValue(static_cast<int64>(Focus));
	}
}

UStochasticDecisionTree* SkirmishDecisionTree::BuildTree(UObject& Outer, const ESkirmishPersonality Personality,
                                                         const FSkirmishPersonalityOption* Option)
{
	const FCoreSpec Core = CoreFor(Personality);
	UStochasticDecisionTree* Tree = NewObject<UStochasticDecisionTree>(&Outer);
	// Two separate adds: a reference into M_ActionDefinitions would not survive the second add.
	{
		FStrategicAIAction& Attack = Tree->AddActionDefinition(EAction::Attack, Core.AttackScore);
		AddCoreSubActions(*Tree, Attack, Core.Attack);
		if (Option)
		{
			AddExtraSubActions(*Tree, Attack, Option->ExtraAttackActions);
		}
	}
	{
		FStrategicAIAction& Defend = Tree->AddActionDefinition(EAction::Defend, Core.DefendScore);
		AddCoreSubActions(*Tree, Defend, Core.Defend);
		if (Option)
		{
			AddExtraSubActions(*Tree, Defend, Option->ExtraDefendActions);
		}
	}
	return Tree;
}

TArray<FSkirmishPersonalityOption> SkirmishDecisionTree::BuildDefaultOptions(UObject& Outer,
                                                                             const ESkirmishPersonality Personality)
{
	TArray<FSkirmishPersonalityOption> Options;
	for (const FOptionSpec& Spec : OptionSpecsFor(Personality))
	{
		FSkirmishPersonalityOption& Option = Options.AddDefaulted_GetRef();
		Option.Name = Spec.Name;
		for (const FSubActionSpec& SubSpec : Spec.ExtraAttack)
		{
			Option.ExtraAttackActions.Add(MakeSubAction(Outer, SubSpec));
		}
		for (const FSubActionSpec& SubSpec : Spec.ExtraDefend)
		{
			Option.ExtraDefendActions.Add(MakeSubAction(Outer, SubSpec));
		}
		Option.bOverrideAttackStyle = Spec.bOverrideAttackStyle;
		Option.AttackStyle = Spec.AttackStyle;
	}
	return Options;
}

FSkirmishAttackStyle SkirmishDecisionTree::ClampAttackStyle(const ESkirmishPersonality Personality,
                                                            const FSkirmishAttackStyle& Style)
{
	const FAttackStyleRange Range = AttackStyleRangeFor(Personality);
	FSkirmishAttackStyle Clamped;
	Clamped.MinUnitsPerAttack = FMath::Clamp(Style.MinUnitsPerAttack, Range.MinUnitsLow, Range.MinUnitsHigh);
	Clamped.MaxUnitsPerAttack = FMath::Clamp(Style.MaxUnitsPerAttack, Range.MaxUnitsLow, Range.MaxUnitsHigh);
	Clamped.MaxUnitsPerAttack = FMath::Max(Clamped.MinUnitsPerAttack, Clamped.MaxUnitsPerAttack);
	Clamped.CooldownSeconds = FMath::Clamp(Style.CooldownSeconds, Range.CooldownLow, Range.CooldownHigh);
	// The split rule has no range per personality: an option may turn splitting up, down or off.
	Clamped.bOverrideSplitAttacks = Style.bOverrideSplitAttacks;
	Clamped.MaxAttackProngs = Style.MaxAttackProngs;
	Clamped.SplitAttackChance = Style.SplitAttackChance;
	// Raids have no range per personality either; Turtle and New To RTS never raid whatever the option says.
	Clamped.bOverrideRaids = Style.bOverrideRaids;
	Clamped.RaidChance = Style.RaidChance;
	return Clamped;
}

FString SkirmishDecisionTree::Describe(const UStochasticDecisionTree& Tree)
{
	// Training pressure per unit family: the sum of the sub-action scores that ask for it.
	TMap<EFocus, float> PressureByFocus;
	int32 SubActionCount = 0;
	for (const FStrategicAIAction& Action : Tree.GetActionDefinitions())
	{
		for (const TObjectPtr<UStrategicAISubAction>& SubAction : Action.GetSubActions())
		{
			if (not IsValid(SubAction))
			{
				continue;
			}
			++SubActionCount;
			PressureByFocus.FindOrAdd(SubAction->GetFocusPressure()) += SubAction->GetScore();
		}
	}
	FString Text = FString::Printf(TEXT("actions=%d sub_actions=%d pressure:"), Tree.GetActionDefinitions().Num(),
	                               SubActionCount);
	for (const TPair<EFocus, float>& Pair : PressureByFocus)
	{
		Text += FString::Printf(TEXT(" %s=%.1f"), *GetFocusName(Pair.Key), Pair.Value);
	}
	return Text;
}
