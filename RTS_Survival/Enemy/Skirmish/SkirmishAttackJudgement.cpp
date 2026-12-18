#include "SkirmishAttackJudgement.h"

#include "SkirmishPersonality.h"
#include "SkirmishPersonalitySettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

namespace SkirmishAttackJudgementPrivate
{
	// Tank strength by class.
	constexpr float HeavyTankValue = 4.f;
	constexpr float MediumTankValue = 2.f;
	constexpr float LightTankValue = 1.f;
	// Anything else that fights (self-propelled guns, rocket trucks): between a light and a medium tank.
	constexpr float OtherTankValue = 1.5f;
	constexpr float InfantrySquadValue = 1.f;
	// Towed guns and mortars dig in where they stand and hardly follow a wave.
	constexpr float StaticSquadValue = 0.5f;
	constexpr float DefenseValuePerWeapon = 1.5f;
	constexpr int32 DefenseWeaponCap = 3;
	// A unit at almost no health still shoots: it counts for at least this share of its strength.
	constexpr float MinHealthWeight = 0.25f;

	bool GetIsStaticSquad(const ESquadSubtype Subtype)
	{
		switch (Subtype)
		{
		case ESquadSubtype::Squad_Ger_LefH18:
		case ESquadSubtype::Squad_Ger_210MM_Morser:
		case ESquadSubtype::Squad_Ger_SFH18_150mm:
		case ESquadSubtype::Squad_Ger_Nebelwerfer:
		case ESquadSubtype::Squad_Rus_M1938_122mm:
		case ESquadSubtype::Squad_Rus_B4_203mm:
		case ESquadSubtype::Squad_Rus_ML20_152mm:
			return true;
		default:
			return false;
		}
	}

	FSkirmishJudgementRule MakeRule(const float Ratio, const float KeepFraction, const float Outmatch,
		const double MaxHold, const float RaidChance)
	{
		FSkirmishJudgementRule Rule;
		Rule.bEnabled = true;
		Rule.RequiredStrengthRatio = Ratio;
		Rule.RetreatKeepFraction = KeepFraction;
		Rule.OutmatchRatio = Outmatch;
		Rule.MaxHoldSeconds = MaxHold;
		Rule.RaidChance = RaidChance;
		return Rule;
	}
}

FSkirmishJudgementRule SkirmishAttackJudgement::GetPersonalityRule(const ESkirmishPersonality Personality)
{
	using namespace SkirmishAttackJudgementPrivate;
	// Ratio, keep fraction, outmatch, longest hold (game s), raid chance per roll. Unreviewed first numbers; raid
	// chances raised 2026-12-16 at the owner's request (were 0.5 / 0.3 / 0.15).
	switch (Personality)
	{
	case ESkirmishPersonality::Aggressive:
		return MakeRule(0.8f, 0.3f, 3.f, 90.0, 0.75f);
	case ESkirmishPersonality::Defensive:
		return MakeRule(1.4f, 0.55f, 1.5f, 240.0, 0.3f);
	case ESkirmishPersonality::Steamroller:
		// One fist: it never splits off a raid.
		return MakeRule(1.2f, 0.35f, 2.5f, 180.0, 0.f);
	default:
		return MakeRule(1.1f, 0.45f, 2.f, 150.0, 0.5f);
	}
}

FSkirmishJudgementRule SkirmishAttackJudgement::ResolveRule(const ESkirmishPersonality Personality, const bool bIsTurtle,
	const FSkirmishAttackStyle* StyleOverride, const ERTSGameDifficulty Difficulty, const bool bIsLobbyMatch)
{
	if (not bIsLobbyMatch || Difficulty == ERTSGameDifficulty::NewToRTS)
	{
		return FSkirmishJudgementRule();
	}
	if (bIsTurtle)
	{
		FSkirmishJudgementRule TurtleRule = GetPersonalityRule(ESkirmishPersonality::Defensive);
		TurtleRule.RaidChance = 0.f;
		return TurtleRule;
	}
	FSkirmishJudgementRule Rule = GetPersonalityRule(Personality);
	if (StyleOverride && StyleOverride->bOverrideRaids)
	{
		Rule.RaidChance = FMath::Clamp(StyleOverride->RaidChance, 0.f, 1.f);
	}
	return Rule;
}

float SkirmishAttackJudgement::GetTankValue(const ETankSubtype Subtype)
{
	using namespace SkirmishAttackJudgementPrivate;
	if (Global_GetIsHeavyTank(Subtype))
	{
		return HeavyTankValue;
	}
	if (Global_GetIsMediumTank(Subtype) || Global_GetIsTankDestroyer(Subtype))
	{
		return MediumTankValue;
	}
	if (Global_GetIsLightTank(Subtype) || Global_GetIsArmoredCar(Subtype))
	{
		return LightTankValue;
	}
	return OtherTankValue;
}

float SkirmishAttackJudgement::GetSquadValue(const ESquadSubtype Subtype)
{
	using namespace SkirmishAttackJudgementPrivate;
	return GetIsStaticSquad(Subtype) ? StaticSquadValue : InfantrySquadValue;
}

float SkirmishAttackJudgement::ScaleByHealth(const float Value, const float HealthFraction)
{
	using namespace SkirmishAttackJudgementPrivate;
	const float Health = FMath::Clamp(HealthFraction, 0.f, 1.f);
	return Value * (MinHealthWeight + (1.f - MinHealthWeight) * Health);
}

float SkirmishAttackJudgement::GetDefenseValue(const int32 WeaponCount)
{
	using namespace SkirmishAttackJudgementPrivate;
	return DefenseValuePerWeapon * FMath::Clamp(WeaponCount, 0, DefenseWeaponCap);
}

bool SkirmishAttackJudgement::GetIsRaidVehicle(const ETankSubtype Subtype)
{
	return Global_GetIsLightTank(Subtype) || Global_GetIsArmoredCar(Subtype);
}

float SkirmishAttackJudgement::GetDecayedRepelledValue(const float Value, const double SecondsSince)
{
	if (Value <= 0.f)
	{
		return 0.f;
	}
	const double HalfLives = FMath::Max(0.0, SecondsSince) / RepelledHalfLifeSeconds;
	return Value * static_cast<float>(FMath::Pow(0.5, HalfLives));
}

float SkirmishAttackJudgement::GetRequiredValue(const float KnownEnemyValue, const float RepelledValue,
	const FSkirmishJudgementRule& Rule)
{
	const float FromKnownEnemy = FMath::Max(0.f, KnownEnemyValue) * Rule.RequiredStrengthRatio;
	const float FromRepelled = FMath::Max(0.f, RepelledValue) * RepelledMargin;
	return FMath::Max(FromKnownEnemy, FromRepelled);
}

FSkirmishWaveJudgement SkirmishAttackJudgement::JudgeWave(const float FreeValue, const int32 FreeUnits,
	const float RequiredValue, const double SecondsHeld, const FSkirmishJudgementRule& Rule)
{
	FSkirmishWaveJudgement Judgement;
	Judgement.RequiredValue = FMath::Max(0.f, RequiredValue);
	if (not Rule.bEnabled || Judgement.RequiredValue <= 0.f || FreeUnits <= 0)
	{
		return Judgement;
	}
	if (FreeValue >= Judgement.RequiredValue)
	{
		// Free units are taken at random: the average unit sets how many bring the strength.
		const float AverageUnitValue = FreeValue / FreeUnits;
		const int32 Needed = FMath::CeilToInt(Judgement.RequiredValue / FMath::Max(AverageUnitValue, KINDA_SMALL_NUMBER));
		Judgement.UnitsNeeded = FMath::Clamp(Needed, 1, FreeUnits);
		return Judgement;
	}
	if (SecondsHeld >= Rule.MaxHoldSeconds)
	{
		Judgement.Verdict = ESkirmishWaveVerdict::GoAfterHold;
		Judgement.UnitsNeeded = FreeUnits;
		return Judgement;
	}
	Judgement.Verdict = ESkirmishWaveVerdict::Hold;
	return Judgement;
}

ESkirmishRetreatReason SkirmishAttackJudgement::GetRetreatReason(const float StartValue, const float CurrentValue,
	const float EnemyValue, const float KeepFraction, const float OutmatchRatio)
{
	if (EnemyValue <= 0.f || CurrentValue <= 0.f)
	{
		return ESkirmishRetreatReason::None;
	}
	if (EnemyValue >= CurrentValue * OutmatchRatio)
	{
		return ESkirmishRetreatReason::Outmatched;
	}
	if (CurrentValue <= StartValue * KeepFraction && EnemyValue > CurrentValue)
	{
		return ESkirmishRetreatReason::Losses;
	}
	return ESkirmishRetreatReason::None;
}

bool SkirmishAttackJudgement::GetCanSpareRaid(const int32 FreeUnits, const float FreeValue, const int32 RaidUnits,
	const float RaidValue, const int32 MainMinimumUnits, const float MainRequiredValue)
{
	if (RaidUnits < RaidMinUnits)
	{
		return false;
	}
	const bool bMainKeepsItsGroup = FreeUnits - RaidUnits >= MainMinimumUnits;
	const bool bMainKeepsItsStrength = FreeValue - RaidValue >= MainRequiredValue;
	return bMainKeepsItsGroup && bMainKeepsItsStrength;
}

int32 SkirmishAttackJudgement::GetRaidReserveShortfall(const bool bSideRaids, const int32 VehiclesInReserve)
{
	return bSideRaids ? FMath::Max(0, RaidReserveVehicles - VehiclesInReserve) : 0;
}

bool SkirmishAttackJudgement::GetShouldStopForRepair(const float HealthRatio)
{
	return HealthRatio < RepairBelowHealthRatio;
}

float SkirmishAttackJudgement::GetRaidTrainingShare(const float RaidChance, const int32 OwnRaidVehicles)
{
	if (RaidChance <= 0.f || OwnRaidVehicles >= RaidDetachmentVehicles)
	{
		return 0.f;
	}
	return MaxRaidTrainingShare * FMath::Min(RaidChance, 1.f);
}

float SkirmishAttackJudgement::GetTopUpForShare(const float Bucket, const float Total, const float Share)
{
	if (Share <= 0.f || Share >= 1.f)
	{
		return 0.f;
	}
	// Adding A to the bucket (and so to the total): (Bucket + A) / (Total + A) = Share.
	return FMath::Max(0.f, (Share * Total - Bucket) / (1.f - Share));
}

const TCHAR* SkirmishAttackJudgement::ToString(const ESkirmishWaveVerdict Verdict)
{
	switch (Verdict)
	{
	case ESkirmishWaveVerdict::Hold:
		return TEXT("hold");
	case ESkirmishWaveVerdict::GoAfterHold:
		return TEXT("go_after_hold");
	default:
		return TEXT("go");
	}
}

const TCHAR* SkirmishAttackJudgement::ToString(const ESkirmishRetreatReason Reason)
{
	switch (Reason)
	{
	case ESkirmishRetreatReason::Losses:
		return TEXT("losses");
	case ESkirmishRetreatReason::Outmatched:
		return TEXT("outmatched");
	default:
		return TEXT("none");
	}
}
