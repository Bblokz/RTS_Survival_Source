// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BxpVeterancy.h"

#include "Sound/SoundBase.h"

#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/RTSExperienceLevels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BxpVeterancyPrivate
{
	// Defenses sit in kill zones, so they need about 1.5x what the matching tank class needs for its first three
	// levels (light tank 175/300/450, medium 400/700/850, heavy 800/1450/1700). Placeholders until balanced.
	constexpr int32 LevelIncrementsLight[] = {265, 450, 675};
	constexpr int32 LevelIncrementsMedium[] = {600, 1050, 1275};
	constexpr int32 LevelIncrementsHeavy[] = {1200, 2175, 2550};
	constexpr int32 ExperienceRoundingStep = 5;

	TArray<FExperienceLevel> BuildLevels(const int32 (&Increments)[3])
	{
		using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
		TArray<FExperienceLevel> Levels;
		int32 CumulativeExperience = 0;
		for (const int32 Increment : Increments)
		{
			CumulativeExperience += RTSFunctionLibrary::RoundToNearestMultipleOf(
				FMath::RoundToInt(Increment * GlobalExpNeededMlt), ExperienceRoundingStep);
			Levels.Add(FExperienceLevel(CumulativeExperience));
		}
		return Levels;
	}
}

EBxpVeterancyClass FBxpVeterancy::GetVeterancyClass(const EBuildingExpansionType BxpType)
{
	switch (BxpType)
	{
	// German infantry killers and rocket teams.
	case EBuildingExpansionType::BTX_GerMortarPit:
	case EBuildingExpansionType::BTX_GerPuppchenPit:
	case EBuildingExpansionType::BTX_GerPanzerschreckPit:
	case EBuildingExpansionType::BTX_GerTwinMG42Pit:
	case EBuildingExpansionType::BTX_GerCommMG42Nests:
	case EBuildingExpansionType::BTX_GerForgeSchreckFrame:
	case EBuildingExpansionType::BTX_GerBarracksSniperLoft:
	// Soviet infantry killers.
	case EBuildingExpansionType::BTX_RusDShKPit:
	case EBuildingExpansionType::BTX_RusAmpulometPit:
	case EBuildingExpansionType::BTX_Rus120MortarPit:
	case EBuildingExpansionType::BTX_RusBunkerMG:
	case EBuildingExpansionType::BTX_RusGuardTower:
		return EBxpVeterancyClass::Light;

	// German anti-tank and light flak.
	case EBuildingExpansionType::BTX_GerPak40Pit:
	case EBuildingExpansionType::BTX_GerFlak37Pit:
	case EBuildingExpansionType::BTX_GerRailPakBunker:
	case EBuildingExpansionType::BTX_GerFlakvierlingBunker:
	case EBuildingExpansionType::BTX_GerPZ38TBunker:
	case EBuildingExpansionType::BTX_RefFlakStand:
	case EBuildingExpansionType::BXT_GerFLakBunker:
	case EBuildingExpansionType::BTX_20mmFlak:
	case EBuildingExpansionType::BXT_QuadFlak:
	case EBuildingExpansionType::BTX_37mmFlak:
	case EBuildingExpansionType::BTX_Pak38:
	case EBuildingExpansionType::BTX_Ger37MMCaptureBunker:
	case EBuildingExpansionType::BTX_GerTurretCaptureBunker:
	// Soviet anti-tank, light flak and gun bunkers.
	case EBuildingExpansionType::BTX_Rus53KPit:
	case EBuildingExpansionType::BTX_Rus53KSectorPit:
	case EBuildingExpansionType::BTX_RusBS3Pit:
	case EBuildingExpansionType::BTX_RusBoforsPosition:
	case EBuildingExpansionType::BTX_RusTurretPillbox:
	case EBuildingExpansionType::BTX_RusLongCamoBunker:
	case EBuildingExpansionType::BTX_RusDomeBunker:
	case EBuildingExpansionType::BTX_Bunker05_WithTurrets:
	case EBuildingExpansionType::BTX_Bunker05:
	case EBuildingExpansionType::BTX_Bunker02_ZIS:
	case EBuildingExpansionType::BTX_RusWallPlatform:
		return EBxpVeterancyClass::Medium;

	// German heavy flak, howitzers and heavy turrets.
	case EBuildingExpansionType::BTX_GerLeFH18Pit:
	case EBuildingExpansionType::BTX_GerSFH18Pit:
	case EBuildingExpansionType::BTX_GerFlak88Pit:
	case EBuildingExpansionType::BTX_GerFlak88Bunker:
	case EBuildingExpansionType::BTX_GerCapturedB4Pit:
	case EBuildingExpansionType::BTX_GerExperimentalPantherturm:
	case EBuildingExpansionType::BTX_GerGammaRadixiteCannon:
	case EBuildingExpansionType::BTX_GerHQLaser:
	case EBuildingExpansionType::BXT_88mmFlak:
	case EBuildingExpansionType::BTX_LeFH_150mm:
	// Soviet heavy guns and the big bunkers.
	case EBuildingExpansionType::BTX_RusB4HowitzerPit:
	case EBuildingExpansionType::BTX_RusRailTurret180:
	case EBuildingExpansionType::BTX_RusRailB4Mound:
	case EBuildingExpansionType::BTX_RusRailKatyusha:
	case EBuildingExpansionType::BTX_RusRailBarrelThrower:
	case EBuildingExpansionType::BTX_RusML20Pit:
	case EBuildingExpansionType::BTX_Bunker02_204MM:
	case EBuildingExpansionType::BTX_RusMegaBunker:
	case EBuildingExpansionType::BTX_RusTripleCrownBunker:
		return EBxpVeterancyClass::Heavy;

	default:
		return EBxpVeterancyClass::None;
	}
}

TArray<FExperienceLevel> FBxpVeterancy::GetExperienceLevels(const EBxpVeterancyClass VeterancyClass)
{
	switch (VeterancyClass)
	{
	case EBxpVeterancyClass::Light:
		return BxpVeterancyPrivate::BuildLevels(BxpVeterancyPrivate::LevelIncrementsLight);
	case EBxpVeterancyClass::Medium:
		return BxpVeterancyPrivate::BuildLevels(BxpVeterancyPrivate::LevelIncrementsMedium);
	case EBxpVeterancyClass::Heavy:
		return BxpVeterancyPrivate::BuildLevels(BxpVeterancyPrivate::LevelIncrementsHeavy);
	case EBxpVeterancyClass::None:
	default:
		return {};
	}
}

int32 FBxpVeterancy::GetExperienceWorth(const EBxpVeterancyClass VeterancyClass)
{
	using namespace DeveloperSettings::GameBalance::Experience;
	switch (VeterancyClass)
	{
	case EBxpVeterancyClass::Light:
		return BaseArmoredCarExp;
	case EBxpVeterancyClass::Medium:
		return BaseLightMediumTankExp;
	case EBxpVeterancyClass::Heavy:
		return BaseMediumTankExp;
	case EBxpVeterancyClass::None:
	default:
		return 0;
	}
}
