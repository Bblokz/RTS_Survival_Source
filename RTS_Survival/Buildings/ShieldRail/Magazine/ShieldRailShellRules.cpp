// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailShellRules.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"

#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "ShieldRailMagazineSettings.h"

namespace ShieldRailShellRulesPrivate
{
	// Larger than any map: a heavy gun that can take shells always comes before the other guns.
	constexpr double HeavyBonus = 10000000.0;
}

TOptional<EWeaponShellType> ShieldRailShellRules::FindShellType(
	const EShieldRailShellKind Kind, const EWeaponShellType Usual)
{
	const bool bIsSpecial = Usual == EWeaponShellType::Shell_Fire || Usual == EWeaponShellType::Shell_Railgun;
	if (Usual == EWeaponShellType::Shell_None)
	{
		return {};
	}
	switch (Kind)
	{
	case EShieldRailShellKind::ArmourPiercing:
		// A gun that is made for high-explosive shells has too short a barrel for these.
		return bIsSpecial || Usual == EWeaponShellType::Shell_HE
			? TOptional<EWeaponShellType>()
			: TOptional<EWeaponShellType>(EWeaponShellType::Shell_APCR);
	case EShieldRailShellKind::HighExplosive:
		return bIsSpecial ? TOptional<EWeaponShellType>() : TOptional<EWeaponShellType>(EWeaponShellType::Shell_HE);
	default:
		// Fire and rail guns keep their own way of shooting and get the bonus and the burning ground.
		return bIsSpecial ? Usual : EWeaponShellType::Shell_Radixite;
	}
}

int32 ShieldRailShellRules::GetSalvoShots(const int32 MagazineSize)
{
	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	return FMath::Clamp(MagazineSize, Settings.FewestShots, FMath::Max(Settings.FewestShots, Settings.MostShots));
}

int32 ShieldRailShellRules::FindBest(const TArray<FShieldRailShellChoice>& Choices)
{
	int32 Best = INDEX_NONE;
	double BestScore = UE_DOUBLE_BIG_NUMBER;
	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		const FShieldRailShellChoice& Choice = Choices[Index];
		const double Score = Choice.DistanceToEnemy.Get(Choice.DistanceToCart) -
			(Choice.bIsHeavy ? ShieldRailShellRulesPrivate::HeavyBonus : 0.0);
		if (Choice.bWantsShells && not Choice.bIsTaken && Choice.bHasWay && Score < BestScore)
		{
			Best = Index;
			BestScore = Score;
		}
	}
	return Best;
}

bool ShieldRailShellRules::GetShouldWait(
	const TArray<FShieldRailShellChoice>& Choices, const int32 Best, const double WaitedSeconds)
{
	const bool bIsHeavyReady = Choices.IsValidIndex(Best) && Choices[Best].bIsHeavy;
	if (bIsHeavyReady || WaitedSeconds >= GetDefault<UShieldRailMagazineSettings>()->CannonPatienceSeconds)
	{
		return false;
	}
	return Choices.ContainsByPredicate([](const FShieldRailShellChoice& Choice)
	{
		return Choice.bWantsSoon && not Choice.bIsTaken;
	});
}

bool FShieldRailSalvo::Count(const int32 Rounds)
{
	ShotsLeft -= FMath::Max(0, LastRounds - Rounds);
	LastRounds = Rounds;
	return ShotsLeft <= 0;
}
