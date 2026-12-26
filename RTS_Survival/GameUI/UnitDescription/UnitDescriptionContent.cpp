// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UnitDescriptionContent.h"

#include "Components/SlateWrapperTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantStatComparison.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/InfoTakeover/VehicleInfoTakeoverContent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUnitDescription, Log, All);

#define LOCTEXT_NAMESPACE "UnitDescription"

namespace UnitDescriptionContentPrivate
{
	constexpr int32 MaxLevel = UnitVariantStatComparison::MaxStatLevel;
	constexpr float SecondsPerMinute = 60.f;
	constexpr float CmsToKmh = 0.036f;

	// Logarithmic like damage and penetration: a mortar fires 6 rounds a minute, an MG 42 hundreds.
	constexpr float MinRoundsPerMinute = 1.5f;
	constexpr float MaxRoundsPerMinute = 600.f;
	// One scale for soldiers, vehicles and expansions, so a bunker can be compared with a tank.
	constexpr float MinHealth = 100.f;
	constexpr float MaxHealth = 4500.f;
	constexpr float MinArmorMm = 10.f;
	constexpr float MaxArmorMm = 250.f;
	constexpr float MinSpeedKmh = 5.f;
	constexpr float MaxSpeedKmh = 70.f;

	int32 GetLogLevel(const float Value, const float Min, const float Max)
	{
		if (Value <= Min)
		{
			return 1;
		}
		const float Fraction = FMath::Loge(Value / Min) / FMath::Loge(Max / Min);
		return FMath::Clamp(1 + FMath::RoundToInt(Fraction * (MaxLevel - 1)), 1, MaxLevel);
	}

	/** Without the bursts a Blueprint may set; those are in the measured value. */
	float GetTableRoundsPerMinute(const FWeaponData& Weapon)
	{
		const int32 Rounds = FMath::Max(Weapon.MagCapacity, 1);
		const float SecondsPerMagazine = Weapon.ReloadSpeed + FMath::Max(Rounds - 1, 1) * Weapon.BaseCooldown;
		return SecondsPerMagazine > 0.f ? Rounds * SecondsPerMinute / SecondsPerMagazine : 0.f;
	}

	void PutMainWeaponFirst(TArray<FUnitDescriptionWeapon>& InOutWeapons)
	{
		// The gun that hits hardest is the one a player thinks of as the unit's weapon.
		InOutWeapons.StableSort([](const FUnitDescriptionWeapon& Left, const FUnitDescriptionWeapon& Right)
		{
			return Left.Damage > Right.Damage;
		});
	}

	const FWeaponData* FindTableWeapon(const UObject* WorldContextObject, const int32 OwningPlayer,
	                                   const EWeaponName WeaponName)
	{
		ACPPGameState* const GameState = FRTS_Statics::GetGameState(WorldContextObject);
		return IsValid(GameState) ? GameState->GetWeaponDataOfPlayer(OwningPlayer, WeaponName) : nullptr;
	}

	float ScaleByTable(const float Measured, const float TableThen, const float TableNow)
	{
		return TableThen > 0.f ? Measured * TableNow / TableThen : Measured;
	}

	/** Follows balance changes and research since the stats were measured. */
	void ScaleWeaponsToTable(const UObject* WorldContextObject, const int32 OwningPlayer,
	                         TArray<FUnitDescriptionWeapon>& InOutWeapons)
	{
		for (FUnitDescriptionWeapon& Weapon : InOutWeapons)
		{
			const FWeaponData* const TableNow = FindTableWeapon(WorldContextObject, OwningPlayer,
			                                                    Global_GetWeaponNameFromFName(Weapon.WeaponRow));
			if (TableNow == nullptr)
			{
				continue;
			}
			Weapon.Damage = ScaleByTable(Weapon.Damage, Weapon.TableDamage, TableNow->BaseDamage);
			Weapon.ArmorPen = ScaleByTable(Weapon.ArmorPen, Weapon.TableArmorPen, TableNow->ArmorPen);
			Weapon.RoundsPerMinute = ScaleByTable(Weapon.RoundsPerMinute, Weapon.TableRoundsPerMinute,
			                                      GetTableRoundsPerMinute(*TableNow));
		}
	}

	/** Bombs hang in their own component. Their fire rate is what the bay drops per minute, rearming included. */
	void AddBombs(const AAircraftMaster& Aircraft, const int32 OwningPlayer, TArray<FUnitDescriptionWeapon>& InOutWeapons)
	{
		const UBombComponent* const Bombs = Aircraft.GetBombComponent();
		const int32 BombCount = IsValid(Bombs) ? Bombs->GetBombBayData().GetMaxBombs() : 0;
		if (BombCount <= 0)
		{
			return;
		}
		const FWeaponData Bomb = Bombs->GetBombBayWeaponData();
		FUnitDescriptionWeapon& Weapon = InOutWeapons.AddDefaulted_GetRef();
		Weapon.WeaponRow = FName(Global_GetWeaponEnumAsString(Bomb.WeaponName));
		Weapon.Count = BombCount;
		Weapon.Damage = Bomb.BaseDamage;
		Weapon.ArmorPen = Bomb.ArmorPen;
		Weapon.RoundsPerMinute = Bomb.ReloadSpeed > 0.f ? BombCount * SecondsPerMinute / Bomb.ReloadSpeed : 0.f;
		if (const FWeaponData* const Table = FindTableWeapon(&Aircraft, OwningPlayer, Bomb.WeaponName))
		{
			Weapon.TableDamage = Table->BaseDamage;
			Weapon.TableArmorPen = Table->ArmorPen;
			Weapon.TableRoundsPerMinute = GetTableRoundsPerMinute(*Table);
		}
		PutMainWeaponFirst(InOutWeapons);
	}

	FTrainingOption GetTrainingOptionOf(const AActor& Unit)
	{
		const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent) ? RTSComponent->GetUnitTrainingOption() : FTrainingOption();
	}

	float ReadSpeedKmh(AActor& Unit, const int32 OwningPlayer)
	{
		const ACPPGameState* const GameState = FRTS_Statics::GetGameState(&Unit);
		if (not IsValid(GameState))
		{
			return 0.f;
		}
		const FTrainingOption Option = GetTrainingOptionOf(Unit);
		float SpeedKmh = 0.f;
		switch (Option.UnitType)
		{
		case EAllUnitType::UNType_Tank:
		case EAllUnitType::UNType_Harvester:
			SpeedKmh = GameState->GetTankDataOfPlayer(
				OwningPlayer, static_cast<ETankSubtype>(Option.SubtypeValue)).VehicleMaxSpeedKmh;
			break;
		case EAllUnitType::UNType_Nomadic:
			SpeedKmh = GameState->GetNomadicDataOfPlayer(
				OwningPlayer, static_cast<ENomadicSubtype>(Option.SubtypeValue)).VehicleMaxSpeedKmh;
			break;
		case EAllUnitType::UNType_Squad:
			return GameState->GetSquadDataOfPlayer(
				OwningPlayer, static_cast<ESquadSubtype>(Option.SubtypeValue)).MaxWalkSpeedCms * CmsToKmh;
		default:
			return 0.f;
		}
		const ATankMaster* const Vehicle = Cast<ATankMaster>(&Unit);
		return IsValid(Vehicle) ? SpeedKmh * Vehicle->VariantMobilityMultipliers.MaxSpeedMultiplier : SpeedKmh;
	}

	float ReadHealth(AActor& Unit)
	{
		if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
		{
			float HealthPerSoldier = 0.f;
			for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
			{
				const UHealthComponent* const Health = Soldier->FindComponentByClass<UHealthComponent>();
				HealthPerSoldier = IsValid(Health) ? FMath::Max(HealthPerSoldier, Health->GetMaxHealth()) : HealthPerSoldier;
			}
			return HealthPerSoldier;
		}
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetMaxHealth() : 0.f;
	}

	FUnitDescriptionWeaponView MakeWeaponView(const UUnitDescriptionCatalog& Catalog,
	                                          const FUnitDescriptionWeapon& Weapon)
	{
		FUnitDescriptionWeaponView View;
		View.WeaponRow = Weapon.WeaponRow;
		View.Name = Catalog.GetWeaponName(Weapon.WeaponRow);
		View.DamageLevel = UnitVariantStatComparison::GetDamageLevel(Weapon.Damage);
		View.PenetrationLevel = UnitVariantStatComparison::GetPenetrationLevel(Weapon.ArmorPen);
		View.FireRateLevel = UnitDescriptionLevels::GetFireRateLevel(Weapon.RoundsPerMinute);
		return View;
	}

	void AddLine(UTexture2D* Icon, const FText& Text, FUnitDescriptionContent& OutContent)
	{
		FUnitDescriptionEffect& Line = OutContent.Effects.AddDefaulted_GetRef();
		Line.Icon = Icon;
		Line.Text = Text;
	}

	void AddEnergyLine(const UUnitDescriptionCatalog& Catalog, const int32 EnergySupply,
	                   FUnitDescriptionContent& OutContent)
	{
		if (EnergySupply == 0)
		{
			return;
		}
		const FText Format = EnergySupply > 0
			                     ? LOCTEXT("SuppliesEnergy", "Supplies {0} energy")
			                     : LOCTEXT("UsesEnergy", "Uses {0} energy");
		AddLine(Catalog.EnergyIcon, FText::Format(Format, FMath::Abs(EnergySupply)), OutContent);
	}

	/** Energy and room for expansions: read from the unit tables, so they cannot disagree with the game. */
	void AddTableLines(const UObject* WorldContextObject, const int32 OwningPlayer, const UUnitDescriptionCatalog& Catalog,
	                   const FTrainingOption& Option, FUnitDescriptionContent& OutContent)
	{
		const ACPPGameState* const GameState = FRTS_Statics::GetGameState(WorldContextObject);
		if (not IsValid(GameState))
		{
			return;
		}
		if (Option.UnitType == EAllUnitType::UNType_BuildingExpansion)
		{
			const FBxpData Data = GameState->GetBxpDataOfPlayer(
				OwningPlayer, static_cast<EBuildingExpansionType>(Option.SubtypeValue), nullptr);
			AddEnergyLine(Catalog, Data.EnergySupply, OutContent);
			return;
		}
		if (Option.UnitType != EAllUnitType::UNType_Nomadic)
		{
			return;
		}
		// A truck is bought for its building: its hull and its driving are not what the player compares.
		OutContent.HealthLevel = FUnitDescriptionContent::NoRow;
		OutContent.ArmorLevel = FUnitDescriptionContent::NoRow;
		OutContent.SpeedLevel = FUnitDescriptionContent::NoRow;
		const FNomadicData Data = GameState->GetNomadicDataOfPlayer(
			OwningPlayer, static_cast<ENomadicSubtype>(Option.SubtypeValue));
		AddEnergyLine(Catalog, Data.EnergySupply, OutContent);
		if (Data.MaxAmountBuildingExpansions > 0)
		{
			AddLine(Catalog.ExpansionSlotsIcon, FText::Format(
				        LOCTEXT("ExpansionSlots", "Room for {0} {0}|plural(one=expansion,other=expansions)"),
				        Data.MaxAmountBuildingExpansions), OutContent);
		}
	}
}

bool FUnitDescriptionContent::GetIsEmpty() const
{
	return Weapons.IsEmpty() && Abilities.IsEmpty() && Effects.IsEmpty() && Pictures.IsEmpty() && HealthLevel == NoRow;
}

int32 UnitDescriptionLevels::GetFireRateLevel(const float RoundsPerMinute)
{
	using namespace UnitDescriptionContentPrivate;
	return GetLogLevel(RoundsPerMinute, MinRoundsPerMinute, MaxRoundsPerMinute);
}

int32 UnitDescriptionLevels::GetHealthLevel(const float Health)
{
	using namespace UnitDescriptionContentPrivate;
	return GetLogLevel(Health, MinHealth, MaxHealth);
}

int32 UnitDescriptionLevels::GetArmorLevel(const float FrontArmorMm)
{
	using namespace UnitDescriptionContentPrivate;
	return FrontArmorMm > 0.f ? GetLogLevel(FrontArmorMm, MinArmorMm, MaxArmorMm) : 0;
}

int32 UnitDescriptionLevels::GetSpeedLevel(const float SpeedKmh)
{
	using namespace UnitDescriptionContentPrivate;
	const float Fraction = (SpeedKmh - MinSpeedKmh) / (MaxSpeedKmh - MinSpeedKmh);
	return FMath::Clamp(1 + FMath::RoundToInt(Fraction * (MaxLevel - 1)), 1, MaxLevel);
}

TArray<UWeaponState*> UnitDescriptionReader::GetWeapons(AActor& Unit)
{
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		return Squad->GetWeaponsOfSquad();
	}
	if (const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Unit))
	{
		UBombComponent* Bombs = nullptr;
		return FRTSWeaponHelpers::GetWeaponsMountedOnAircraft(Aircraft, Bombs);
	}
	if (const ATankMaster* const Tank = Cast<ATankMaster>(&Unit))
	{
		return FRTSWeaponHelpers::GetWeaponsMountedOnTank(Tank);
	}
	if (const ABuildingExpansion* const BuildingExpansion = Cast<ABuildingExpansion>(&Unit))
	{
		return FRTSWeaponHelpers::GetWeaponsMountedOnBxp(BuildingExpansion);
	}
	if (AStandaloneTurret* const StandaloneTurret = Cast<AStandaloneTurret>(&Unit))
	{
		return StandaloneTurret->GetWeapons();
	}
	return {};
}

TArray<FUnitDescriptionWeapon> UnitDescriptionReader::ReadWeapons(const UObject* WorldContextObject,
                                                                  const int32 OwningPlayer,
                                                                  const TArray<UWeaponState*>& Weapons)
{
	using namespace UnitDescriptionContentPrivate;
	TArray<FUnitDescriptionWeapon> WeaponTypes;
	for (const UWeaponState* const WeaponState : Weapons)
	{
		if (not IsValid(WeaponState))
		{
			continue;
		}
		// The values the loaded shell fires with: stored APCR and HE values are not what the player gets.
		const FWeaponData Fired = WeaponState->GetWeaponDataAdjustedForShellType();
		if (Fired.WeaponName == EWeaponName::DEFAULT_WEAPON)
		{
			continue;
		}
		const FName WeaponRow(Global_GetWeaponEnumAsString(Fired.WeaponName));
		if (FUnitDescriptionWeapon* const Same = WeaponTypes.FindByPredicate(
			[WeaponRow](const FUnitDescriptionWeapon& Existing) { return Existing.WeaponRow == WeaponRow; }))
		{
			++Same->Count;
			continue;
		}
		FUnitDescriptionWeapon& Weapon = WeaponTypes.AddDefaulted_GetRef();
		Weapon.WeaponRow = WeaponRow;
		Weapon.Damage = Fired.BaseDamage;
		Weapon.ArmorPen = Fired.ArmorPen;
		Weapon.RoundsPerMinute = WeaponState->GetAverageRoundsPerMinute();
		if (const FWeaponData* const Table = FindTableWeapon(WorldContextObject, OwningPlayer, Fired.WeaponName))
		{
			Weapon.TableDamage = Table->BaseDamage;
			Weapon.TableArmorPen = Table->ArmorPen;
			Weapon.TableRoundsPerMinute = GetTableRoundsPerMinute(*Table);
		}
	}
	UnitDescriptionContentPrivate::PutMainWeaponFirst(WeaponTypes);
	return WeaponTypes;
}

FUnitDescriptionStats UnitDescriptionReader::ReadUnit(AActor& Unit, const int32 OwningPlayer)
{
	using namespace UnitDescriptionContentPrivate;
	FUnitDescriptionStats Stats;
	Stats.Weapons = ReadWeapons(&Unit, OwningPlayer, GetWeapons(Unit));
	if (const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Unit))
	{
		AddBombs(*Aircraft, OwningPlayer, Stats.Weapons);
	}
	if (ICommands* const Commands = Cast<ICommands>(&Unit))
	{
		Stats.Abilities = Commands->GetUnitAbilityEntries().FilterByPredicate([](const FUnitAbilityEntry& Ability)
		{
			return Ability.AbilityId != EAbilityID::IdNoAbility;
		});
	}
	Stats.Health = ReadHealth(Unit);
	Stats.FrontArmorMm = VehicleInfoTakeoverContent::ReadArmorSummary(Unit).FrontMaxMm;
	Stats.SpeedKmh = ReadSpeedKmh(Unit, OwningPlayer);
	return Stats;
}

FUnitDescriptionContent UnitDescriptionContentBuilder::BuildFromStats(const UUnitDescriptionCatalog& Catalog,
                                                                      const FUnitDescriptionStats& Stats,
                                                                      const FUnitDescriptionNotes* Notes)
{
	using namespace UnitDescriptionContentPrivate;
	FUnitDescriptionContent Content;
	if (Notes != nullptr)
	{
		Content.Effects = Notes->Effects;
		Content.PicturesCaption = Notes->PicturesCaption;
		Content.Pictures = Notes->Pictures;
	}
	for (const FUnitDescriptionWeapon& Weapon : Stats.Weapons)
	{
		Content.Weapons.Add(MakeWeaponView(Catalog, Weapon));
	}
	for (const FUnitAbilityEntry& Ability : Stats.Abilities)
	{
		if (not Catalog.GetIsCommonAbility(Ability))
		{
			Content.Abilities.Add(Ability);
		}
	}
	const bool bShowsHealth = Notes == nullptr || Notes->bShowsHealth;
	const bool bShowsArmorAndSpeed = bShowsHealth && (Notes == nullptr || Notes->bShowsArmorAndSpeed);
	if (bShowsHealth && Stats.Health > 0.f)
	{
		Content.HealthLevel = UnitDescriptionLevels::GetHealthLevel(Stats.Health);
	}
	if (bShowsArmorAndSpeed && Stats.SpeedKmh > 0.f)
	{
		Content.ArmorLevel = UnitDescriptionLevels::GetArmorLevel(Stats.FrontArmorMm);
		Content.SpeedLevel = UnitDescriptionLevels::GetSpeedLevel(Stats.SpeedKmh);
	}
	return Content;
}

FUnitDescriptionContent UnitDescriptionContentBuilder::BuildForOption(const UObject* WorldContextObject,
                                                                      const UUnitDescriptionCatalog& Catalog,
                                                                      const FTrainingOption& TrainingOption)
{
	using namespace UnitDescriptionContentPrivate;
	const FName NotesKey = UUnitDescriptionCatalog::GetNotesKey(TrainingOption);
	const int32 LocalPlayer = FRTSPlayerStates::GetLocalPlayer(WorldContextObject);
	const FUnitDescriptionStats* MeasuredStats = nullptr;
	FString ClassName;
	if (const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(WorldContextObject))
	{
		// The class the player gets: his chosen variant is already in the spawner.
		const FTrainingOption SpawnerKey = UPlayerUnitVariantManager::GetSpawnerKey(TrainingOption);
		TSoftClassPtr<AActor> UnitClass = Spawner->GetTrainingOptionClassForPlayer(SpawnerKey, LocalPlayer);
		if (UnitClass.IsNull())
		{
			// Expansions are only in the shared list.
			UnitClass = Spawner->GetTrainingOptionClass(SpawnerKey);
		}
		ClassName = UnitClass.ToString();
		MeasuredStats = Catalog.FindStats(UUnitDescriptionCatalog::GetStatsKey(UnitClass.ToSoftObjectPath()));
	}
	if (MeasuredStats == nullptr)
	{
		// Trench positions have no class of their own; their stats are filed under the type's name.
		MeasuredStats = Catalog.FindStats(NotesKey);
	}
	if (MeasuredStats == nullptr)
	{
		// Rerun the bake after adding a unit (Docs/UI/UnitDescriptions.md).
		UE_LOG(LogRTSUnitDescription, Verbose, TEXT("no measured stats for %s, class %s"), *NotesKey.ToString(),
		       *ClassName);
	}
	FUnitDescriptionStats Stats = MeasuredStats != nullptr ? *MeasuredStats : FUnitDescriptionStats();
	ScaleWeaponsToTable(WorldContextObject, LocalPlayer, Stats.Weapons);
	FUnitDescriptionContent Content = BuildFromStats(Catalog, Stats, Catalog.FindNotes(NotesKey));
	AddTableLines(WorldContextObject, LocalPlayer, Catalog, TrainingOption, Content);
	return Content;
}

FUnitDescriptionContent UnitDescriptionContentBuilder::BuildForUnit(const UUnitDescriptionCatalog& Catalog,
                                                                    AActor& Unit,
                                                                    const FTrainingOption& TrainingOption)
{
	const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
	const int32 OwningPlayer = IsValid(RTSComponent)
		                           ? RTSComponent->GetOwningPlayer()
		                           : FRTSPlayerStates::GetLocalPlayer(&Unit);
	FUnitDescriptionStats Stats = UnitDescriptionReader::ReadUnit(Unit, OwningPlayer);
	// The command card of a unit on the map changes with what it does (a dug-in tank offers to leave its pit); the
	// description keeps naming what the unit can do.
	const FUnitDescriptionStats* const MeasuredStats = Catalog.FindStats(
		UUnitDescriptionCatalog::GetStatsKey(FSoftObjectPath(Unit.GetClass())));
	if (MeasuredStats != nullptr)
	{
		Stats.Abilities = MeasuredStats->Abilities;
		// The unit tables have no speed for aircraft.
		Stats.SpeedKmh = Stats.SpeedKmh > 0.f ? Stats.SpeedKmh : MeasuredStats->SpeedKmh;
	}
	FUnitDescriptionContent Content = BuildFromStats(
		Catalog, Stats, Catalog.FindNotes(UUnitDescriptionCatalog::GetNotesKey(TrainingOption)));
	UnitDescriptionContentPrivate::AddTableLines(&Unit, OwningPlayer, Catalog, TrainingOption, Content);
	return Content;
}

#undef LOCTEXT_NAMESPACE
