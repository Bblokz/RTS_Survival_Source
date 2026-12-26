// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BxpWeaponRangeHelpers.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace BxpWeaponRangePrivate
{
	// BP_Beh_Weapon_HQDoubleRange and BP_Beh_Weapon_HQTrippleRange, which the expansion's Blueprint adds.
	constexpr float HQDoubleRangeMlt = 2.0f;
	constexpr float HQTripleRangeMlt = 3.0f;
	// UBehaviourWeaponMGTowerRange, one of the tower's BehavioursWhenBuilt.
	constexpr float MGTowerRangeMlt = 3.0f;
	constexpr float NormalRangeMlt = 1.0f;
	constexpr float RusSectorPitYawLimit = 45.0f;
	// The same limit as InitEmbeddedTurret in Ger_EmbTurret_GammaRadixiteCannon.
	constexpr float GammaCannonYawLimit = 60.0f;

	struct FArmedExpansion
	{
		TArray<EWeaponName> Weapons;
		// What the expansion's own range behaviour makes of the weapon's range.
		float RangeMlt = NormalRangeMlt;
		// The turret's maximum yaw; 0 turns all the way round.
		float TurretYawLimit = 0.0f;
	};

	using FArmedExpansionMap = TMap<EBuildingExpansionType, FArmedExpansion>;

	void AddArmedExpansion(
		FArmedExpansionMap& InOutExpansions,
		const EBuildingExpansionType BxpType,
		const TArray<EWeaponName>& Weapons,
		const float RangeMlt = NormalRangeMlt,
		const float TurretYawLimit = 0.0f)
	{
		FArmedExpansion& Expansion = InOutExpansions.Add(BxpType);
		Expansion.Weapons = Weapons;
		Expansion.RangeMlt = RangeMlt;
		Expansion.TurretYawLimit = TurretYawLimit;
	}

	// Pits, bunkers and the MG tower, planned on the ground.
	void AddFieldDefenses(FArmedExpansionMap& InOutExpansions)
	{
		using EBxp = EBuildingExpansionType;
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerPak40Pit, {EWeaponName::Pak40_3_L46_75MM_TW});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerFlak37Pit, {EWeaponName::Flak36_37MM_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerMortarPit, {EWeaponName::Mortar_80MM_TW});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerPuppchenPit, {EWeaponName::Raketenwerfer43_88MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerPanzerschreckPit, {EWeaponName::PanzerSchreck_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerTwinMG42Pit, {EWeaponName::Ger_PitMG42_7_92MM}, MGTowerRangeMlt);
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerLeFH18Pit, {EWeaponName::LeFH_18_105MM_TW});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerSFH18Pit, {EWeaponName::sFH18_150MM_TW});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerFlak88Pit, {EWeaponName::Flak37_88MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerFlak88Bunker, {EWeaponName::Flak37_88MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerRailPakBunker, {EWeaponName::RailGun50MM});
		// The scavenger behind the MG 34 reaches further than the four 20 mm barrels.
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerFlakvierlingBunker,
		                  {EWeaponName::Flakvierling38_20MM_Emplaced, EWeaponName::MG_34});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerPZ38TBunker, {EWeaponName::KwK38_T_37MM, EWeaponName::T26_Mg});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerCapturedB4Pit, {EWeaponName::B4_203MM_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RusB4HowitzerPit, {EWeaponName::B4_203MM_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RusRailB4Mound, {EWeaponName::B4_203MM_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RusRailTurret180, {EWeaponName::Rail_180MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RusRailKatyusha, {EWeaponName::Rail_Katyusha_M13});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RusRailBarrelThrower, {EWeaponName::Rail_FireBarrel});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RusML20Pit, {EWeaponName::ML20_152MM_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_Rus120MortarPit, {EWeaponName::Mortar_120MM_TW});
		// Not in the player's build menus yet; the one pit whose gun has a yaw limit.
		AddArmedExpansion(InOutExpansions, EBxp::BTX_Rus53KSectorPit, {EWeaponName::M53K_45MM_TW}, NormalRangeMlt,
		                  RusSectorPitYawLimit);
	}

	// Built onto or beside a nomadic building.
	void AddBuildingExpansions(FArmedExpansionMap& InOutExpansions)
	{
		using EBxp = EBuildingExpansionType;
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerHQPlatform, {EWeaponName::Flak36_37MM}, HQDoubleRangeMlt);
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerHQTower, {EWeaponName::KwK40_L48_75MM}, HQTripleRangeMlt);
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerHQLaser,
		                  {EWeaponName::Strahlkanone39, EWeaponName::Ger_TankMG_7_6MM}, HQDoubleRangeMlt);
		AddArmedExpansion(InOutExpansions, EBxp::BTX_RefFlakStand, {EWeaponName::Flak36_37MM_Pit}, HQDoubleRangeMlt);
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerCommMG42Nests, {EWeaponName::Ger_PitMG42_7_92MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerForgeSchreckFrame, {EWeaponName::PanzerSchreck_Pit});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerBarracksSniperLoft, {EWeaponName::Kar_Sniper});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerExperimentalPantherturm,
		                  {EWeaponName::KWK42_75MM_PantherD, EWeaponName::Ger_TankMG_7_6MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_GerGammaRadixiteCannon, {EWeaponName::Radixite_150MM_GammaCannon},
		                  NormalRangeMlt, GammaCannonYawLimit);
		AddArmedExpansion(InOutExpansions, EBxp::BTX_37mmFlak, {EWeaponName::Flak36_37MM});
		AddArmedExpansion(InOutExpansions, EBxp::BXT_88mmFlak, {EWeaponName::Flak37_88MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_Pak38, {EWeaponName::Pak38_50MM});
		AddArmedExpansion(InOutExpansions, EBxp::BTX_LeFH_150mm, {EWeaponName::LeFH_18_105MM});
	}

	FArmedExpansionMap MakeArmedExpansions()
	{
		FArmedExpansionMap Expansions;
		AddFieldDefenses(Expansions);
		AddBuildingExpansions(Expansions);
		return Expansions;
	}

	const FArmedExpansionMap& GetArmedExpansions()
	{
		static const FArmedExpansionMap ArmedExpansions = MakeArmedExpansions();
		return ArmedExpansions;
	}

	// The same choice as hovering a unit makes: the longest range, and on a tie the gun with a yaw limit.
	void KeepLongest(const float Range, const float TurretYawLimit, FLongestWeaponRange& InOutLongestRange)
	{
		if (Range <= 0.0f)
		{
			return;
		}
		const bool bIsLonger = Range > InOutLongestRange.Range;
		const bool bIsTieWithYawLimit = FMath::IsNearlyEqual(Range, InOutLongestRange.Range)
			&& TurretYawLimit > InOutLongestRange.TurretYawLimit;
		if (not bIsLonger && not bIsTieWithYawLimit)
		{
			return;
		}
		InOutLongestRange.Range = Range;
		InOutLongestRange.TurretYawLimit = TurretYawLimit;
	}
}

bool BxpWeaponRange::TryGetLongestRangeOfType(
	const UObject* WorldContextObject,
	const int32 OwningPlayer,
	const EBuildingExpansionType BxpType,
	FLongestWeaponRange& OutLongestRange)
{
	OutLongestRange = FLongestWeaponRange();
	const BxpWeaponRangePrivate::FArmedExpansion* ArmedExpansion =
		BxpWeaponRangePrivate::GetArmedExpansions().Find(BxpType);
	if (ArmedExpansion == nullptr)
	{
		return false;
	}
	ACPPGameState* GameState = FRTS_Statics::GetGameState(WorldContextObject);
	if (not IsValid(GameState))
	{
		return false;
	}
	for (const EWeaponName WeaponName : ArmedExpansion->Weapons)
	{
		const FWeaponData* WeaponData = GameState->GetWeaponDataOfPlayer(OwningPlayer, WeaponName);
		if (WeaponData == nullptr)
		{
			RTSFunctionLibrary::ReportError("No weapon data for " + Global_GetWeaponEnumAsString(WeaponName) +
				" of expansion " + Global_GetBxpTypeEnumAsString(BxpType) +
				"\n See BxpWeaponRange::TryGetLongestRangeOfType");
			continue;
		}
		BxpWeaponRangePrivate::KeepLongest(
			WeaponData->Range * ArmedExpansion->RangeMlt, ArmedExpansion->TurretYawLimit, OutLongestRange);
	}
	return OutLongestRange.GetHasWeapon();
}

void BxpWeaponRange::AddWeaponsOfTurret(ACPPTurretsMaster& Turret, FLongestWeaponRange& InOutLongestRange)
{
	for (const UWeaponState* WeaponState : Turret.GetWeapons())
	{
		if (not IsValid(WeaponState))
		{
			continue;
		}
		BxpWeaponRangePrivate::KeepLongest(
			WeaponState->GetRange(), WeaponState->GetTurretYawLimit(), InOutLongestRange);
	}
}

FLongestWeaponRange BxpWeaponRange::GetLongestRangeOfExpansion(const ABuildingExpansion& BuildingExpansion)
{
	FLongestWeaponRange LongestRange;
	for (ACPPTurretsMaster* Turret : BuildingExpansion.GetTurrets())
	{
		if (not IsValid(Turret))
		{
			continue;
		}
		AddWeaponsOfTurret(*Turret, LongestRange);
	}
	return LongestRange;
}
