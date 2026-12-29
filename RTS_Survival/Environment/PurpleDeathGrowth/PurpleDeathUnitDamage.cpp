// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathUnitDamage.h"

#include "PurpleDeathDevour.h"
#include "PurpleDeathExposureBehaviour.h"
#include "PurpleDeathField.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace PurpleDeathUnitDamage
{
	// Every player is looked at once in this time.
	constexpr float RoundSeconds = 0.5f;
	// Higher or lower than this above the cover a unit does not touch it: a bridge, or the bottom of a shaft.
	constexpr float TouchHeightCm = 400.f;
	constexpr int32 ForgetAboveCount = 256;
	constexpr float LeastLingerThickness = 0.5f;
	// The first steps into the cover cost little, so a player who sees it can still turn a unit around.
	constexpr float SoftStartShare = 0.25f;
	constexpr float SoftStartSeconds = 2.f;
}

void FPurpleDeathUnitDamage::Reset()
{
	M_Exposures.Empty();
	FMemory::Memzero(M_InfantryLost);
	FMemory::Memzero(M_VehicleSeconds);
	M_NextStepTime = 0.f;
	M_NextPlayer = 1;
}

int32 FPurpleDeathUnitDamage::GetInfantryLost(const int32 Player) const
{
	return FRTSPlayers::IsValidPlayer(Player) ? M_InfantryLost[Player] : 0;
}

void FPurpleDeathUnitDamage::NoteInfantryLost(const int32 Player)
{
	if (FRTSPlayers::IsValidPlayer(Player))
	{
		++M_InfantryLost[Player];
	}
}

float FPurpleDeathUnitDamage::GetVehicleDamageSeconds(const int32 Player) const
{
	return FRTSPlayers::IsValidPlayer(Player) ? M_VehicleSeconds[Player] : 0.f;
}

void FPurpleDeathUnitDamage::Update(const UWorld& World, const FPurpleDeathField& Field, const float Time,
                                    const FPurpleDeathAppetite& Appetite)
{
	using namespace PurpleDeathUnitDamage;
	if (Time < M_NextStepTime)
	{
		return;
	}
	M_NextStepTime = Time + RoundSeconds / RTSPlayers::MaxPlayers;
	const int32 Player = M_NextPlayer;
	M_NextPlayer = M_NextPlayer % RTSPlayers::MaxPlayers + 1;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&World);
	if (not IsValid(Units) || not FRTSPlayers::IsPlayerInMask(Player, FRTSPlayers::GetActivePlayersMask()))
	{
		return;
	}
	const float SecondsToKill = FMath::Max(Appetite.SecondsToKillInfantry, 0.5f);
	const float FullDamage = DeveloperSettings::GameBalance::UnitHealth::BasicInfantryHealth / SecondsToKill *
		RoundSeconds * Appetite.DamageMlt;
	M_ExposureSeconds = Appetite.ExposureSeconds;
	DamageInfantry(*Units, Field, Player, Time, FullDamage);
	DamageVehicles(*Units, Field, Player, Time, FullDamage * Appetite.VehicleMlt, Appetite.bTakesVehicles);
	ForgetOldExposures(Time);
}

void FPurpleDeathUnitDamage::DamageInfantry(const UGameUnitManager& Units, const FPurpleDeathField& Field,
                                            const int32 Player, const float Time, const float FullDamage)
{
	// First only collect: a death changes the list of the manager.
	TArray<FHit, TInlineAllocator<64>> Hits;
	TSet<AActor*> Squads;
	for (ASquadUnit* const Soldier : Units.GetSquadUnitsOfPlayerView(uint8(Player)))
	{
		// A soldier in a vehicle or a bunker is attached to it and does not touch the ground.
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive() || Soldier->GetAttachParentActor() != nullptr)
		{
			continue;
		}
		const float Thickness = UpdateExposure(*Soldier, Field, Time);
		if (Thickness <= 0.f)
		{
			continue;
		}
		const float Damage = FullDamage * Thickness * GetArmourMlt(*Soldier, Soldier->FindComponentByClass<UHealthComponent>());
		if (Damage <= 0.f)
		{
			continue;
		}
		Hits.Add({Soldier, Damage});
		if (Soldier->GetHasSquadController())
		{
			Squads.Add(Soldier->GetSquadControllerChecked());
		}
	}
	for (AActor* const Squad : Squads)
	{
		UPurpleDeathExposureBehaviour::Show(Squad);
	}
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Radiation);
	for (const FHit& Hit : Hits)
	{
		AActor* const Soldier = Hit.Unit.Get();
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		(void)Soldier->TakeDamage(Hit.Damage, DamageEvent, nullptr, nullptr);
		const bool bDied = not Hit.Unit.IsValid() || not Soldier->IsUnitAlive();
		M_InfantryLost[Player] += bDied ? 1 : 0;
	}
}

void FPurpleDeathUnitDamage::DamageVehicles(const UGameUnitManager& Units, const FPurpleDeathField& Field,
                                            const int32 Player, const float Time, const float FullDamage,
                                            const bool bTakesVehicles)
{
	TArray<FHit, TInlineAllocator<32>> Hits;
	for (ATankMaster* const Vehicle : Units.GetTanksOfPlayerView(uint8(Player)))
	{
		if (not IsValid(Vehicle) || not Vehicle->IsUnitAlive())
		{
			continue;
		}
		const float Thickness = UpdateExposure(*Vehicle, Field, Time);
		if (Thickness > 0.f)
		{
			Hits.Add({Vehicle, FullDamage * Thickness * GetArmourMlt(*Vehicle, Vehicle->FindComponentByClass<UHealthComponent>())});
		}
	}
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Radiation);
	bool bDamagedAny = false;
	for (const FHit& Hit : Hits)
	{
		AActor* const Vehicle = Hit.Unit.Get();
		if (Hit.Damage <= 0.f || not IsValid(Vehicle) || not Vehicle->IsUnitAlive())
		{
			continue;
		}
		UPurpleDeathExposureBehaviour::Show(Vehicle);
		const float Damage = bTakesVehicles ? FPurpleDeathDevour::LimitDamage(*Vehicle, Hit.Damage) : Hit.Damage;
		if (Damage > 0.f)
		{
			(void)Vehicle->TakeDamage(Damage, DamageEvent, nullptr, nullptr);
		}
		bDamagedAny = true;
	}
	M_VehicleSeconds[Player] += bDamagedAny ? PurpleDeathUnitDamage::RoundSeconds : 0.f;
}

float FPurpleDeathUnitDamage::UpdateExposure(AActor& Unit, const FPurpleDeathField& Field, const float Time)
{
	if (PDUnits::GetIsOfGrowth(&Unit))
	{
		return 0.f;
	}
	using namespace PurpleDeathUnitDamage;
	const FVector Location = Unit.GetActorLocation();
	const int32 Cell = Field.FindCell(FVector2D(Location));
	const bool bTouches = Cell != INDEX_NONE && FMath::Abs(Location.Z - Field.GetCell(Cell).Height) < TouchHeightCm;
	const float Thickness = bTouches ? Field.GetThickness(FVector2D(Location), Time) : 0.f;
	if (Thickness > 0.f)
	{
		FExposure& Exposure = M_Exposures.FindOrAdd(&Unit);
		Exposure.StartTime = Exposure.EndTime <= Time ? Time : Exposure.StartTime;
		Exposure.LastThickness = Thickness;
		Exposure.EndTime = Time + M_ExposureSeconds;
		return Thickness * GetSoftStart(Exposure, Time);
	}
	const FExposure* const Exposure = M_Exposures.Find(&Unit);
	if (Exposure == nullptr || Exposure->EndTime <= Time)
	{
		return 0.f;
	}
	return FMath::Max(Exposure->LastThickness, LeastLingerThickness) * GetSoftStart(*Exposure, Time);
}

float FPurpleDeathUnitDamage::GetSoftStart(const FExposure& Exposure, const float Time)
{
	using namespace PurpleDeathUnitDamage;
	return FMath::Lerp(SoftStartShare, 1.f, FMath::Clamp((Time - Exposure.StartTime) / SoftStartSeconds, 0.f, 1.f));
}

void FPurpleDeathUnitDamage::ForgetOldExposures(const float Time)
{
	if (M_Exposures.Num() < PurpleDeathUnitDamage::ForgetAboveCount)
	{
		return;
	}
	for (auto It = M_Exposures.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid() || It.Value().EndTime <= Time)
		{
			It.RemoveCurrent();
		}
	}
}

float FPurpleDeathUnitDamage::GetRadiationMlt(const ETargetTypeIcon Armour)
{
	namespace Armours = DeveloperSettings::GameBalance::UnitResistances;
	switch (Armour)
	{
	case ETargetTypeIcon::None:
	case ETargetTypeIcon::BasicInfantryArmor: return Armours::BasicInfantry::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::HeavyInfantryArmor: return Armours::HeavyInfantryArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::CommandoInfantryArmor: return Armours::CommandoInfantryArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::HazmatInfantryArmor: return Armours::HazmatInfantry::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::ArmoredCarArmor: return Armours::ArmoredCar::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::LightArmor: return Armours::LightArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::MediumArmor: return Armours::MediumArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::HeavilyArmored: return Armours::HeavyArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::SuperHeavyArmor: return Armours::SuperHeavyArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	case ETargetTypeIcon::BasicBuildingArmor: return Armours::BasicBuildingArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	default: return Armours::ReinforcedArmor::LaserRadiationMlt.RadiationMltPerPart.SidesMlt;
	}
}

float FPurpleDeathUnitDamage::GetArmourMlt(const AActor& Unit, const UHealthComponent* Health)
{
	const TOptional<ETargetTypeIcon> Armour = IsValid(Health) ? Health->GetMatchTargetIcon() : TOptional<ETargetTypeIcon>();
	if (Armour.IsSet())
	{
		return GetRadiationMlt(Armour.GetValue());
	}
	// Outside a match the health component does not tell its armour; the unit data does.
	const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
	const ACPPGameState* const GameState = FRTS_Statics::GetGameState(&Unit);
	if (not IsValid(RTSComponent) || not IsValid(GameState))
	{
		return 0.f;
	}
	const int32 Player = RTSComponent->GetOwningPlayer();
	if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Unit))
	{
		const URTSComponent* const Squad = Soldier->GetHasSquadController()
			? Soldier->GetSquadControllerChecked()->FindComponentByClass<URTSComponent>() : nullptr;
		return IsValid(Squad) ? GetRadiationMlt(GameState->GetSquadDataOfPlayer(Player, Squad->GetSubtypeAsSquadSubtype())
			.ResistancesAndDamageMlt.TargetTypeIcon) : 1.f;
	}
	if (RTSComponent->GetUnitType() == EAllUnitType::UNType_Tank)
	{
		return GetRadiationMlt(GameState->GetTankDataOfPlayer(Player, RTSComponent->GetSubtypeAsTankSubtype())
			.ResistancesAndDamageMlt.TargetTypeIcon);
	}
	return GetRadiationMlt(ETargetTypeIcon::BasicBuildingArmor);
}
