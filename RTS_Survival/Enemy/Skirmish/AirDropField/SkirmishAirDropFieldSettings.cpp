// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishAirDropFieldSettings.h"

namespace SkirmishAirDropFieldDefaults
{
	FSkirmishAirDropPackage MakeParatroopers(const TArray<ESquadSubtype>& Squads, const int32 Count, const float Weight)
	{
		FSkirmishAirDropPackage Package;
		Package.Kind = ESkirmishAirDropPackageKind::Paratroopers;
		Package.SquadOptions = Squads;
		Package.SquadCount = Count;
		Package.Weight = Weight;
		return Package;
	}

	FSkirmishAirDropPackage MakeVehicle(const TArray<ETankSubtype>& Vehicles, const float Weight)
	{
		FSkirmishAirDropPackage Package;
		Package.Kind = ESkirmishAirDropPackageKind::RopeSlungVehicle;
		Package.VehicleOptions = Vehicles;
		Package.Weight = Weight;
		return Package;
	}

	FSkirmishAirDropDifficultySettings MakeDifficulty(const float FirstDelay, const float Interval,
	                                                  TArray<FSkirmishAirDropPackage> Packages)
	{
		FSkirmishAirDropDifficultySettings Settings;
		Settings.FirstDropDelaySeconds = FirstDelay;
		Settings.DropIntervalSeconds = Interval;
		Settings.Packages = MoveTemp(Packages);
		return Settings;
	}
}

bool FSkirmishAirDropPackage::GetIsUsable() const
{
	if (Weight <= 0.f)
	{
		return false;
	}
	if (Kind == ESkirmishAirDropPackageKind::Paratroopers)
	{
		return SquadOptions.ContainsByPredicate([](const ESquadSubtype Squad)
		{
			return Squad != ESquadSubtype::Squad_None;
		});
	}
	return VehicleOptions.ContainsByPredicate([](const ETankSubtype Vehicle)
	{
		return Vehicle != ETankSubtype::Tank_None;
	});
}

USkirmishAirDropFieldSettings::USkirmishAirDropFieldSettings()
{
	// Starting values for the data asset; tune them in DA_SkirmishAirDropField.
	using namespace SkirmishAirDropFieldDefaults;
	using ESquad = ESquadSubtype;
	using ETank = ETankSubtype;
	NewToRTS = MakeDifficulty(240.f, 300.f, {
		MakeParatroopers({ESquad::Squad_Rus_Mosin}, 2, 3.f),
		MakeVehicle({ETank::Tank_Ba12, ETank::Tank_T70}, 1.f)});
	Normal = MakeDifficulty(180.f, 240.f, {
		MakeParatroopers({ESquad::Squad_Rus_Mosin, ESquad::Squad_Rus_Okhotnik, ESquad::Squad_Rus_Dyakonov}, 2, 3.f),
		MakeVehicle({ETank::Tank_T34_76, ETank::Tank_T70, ETank::Tank_Ba14}, 2.f)});
	Hard = MakeDifficulty(150.f, 200.f, {
		MakeParatroopers({ESquad::Squad_Rus_Mosin, ESquad::Squad_Rus_Okhotnik, ESquad::Squad_Rus_Dyakonov,
		                  ESquad::Squad_Rus_KorovinAssault}, 3, 3.f),
		MakeVehicle({ETank::Tank_T34_85, ETank::Tank_T34_76, ETank::Tank_SU_85}, 2.f)});
	Brutal = MakeDifficulty(120.f, 170.f, {
		MakeParatroopers({ESquad::Squad_Rus_Okhotnik, ESquad::Squad_Rus_KorovinAssault, ESquad::Squad_Rus_ArmoredMosin,
		                  ESquad::Squad_Rus_Dyakonov}, 4, 3.f),
		MakeVehicle({ETank::Tank_T34_85, ETank::Tank_KV_1, ETank::Tank_SU_100}, 2.f)});
	Ironman = MakeDifficulty(100.f, 150.f, {
		MakeParatroopers({ESquad::Squad_Rus_ArmoredMosin, ESquad::Squad_Rus_KorovinAssault, ESquad::Squad_Rus_RedHammer,
		                  ESquad::Squad_Rus_Okhotnik}, 4, 3.f),
		MakeVehicle({ETank::Tank_T34_85, ETank::Tank_KV_1, ETank::Tank_SU_100}, 2.f)});
}

const FSkirmishAirDropDifficultySettings& USkirmishAirDropFieldSettings::GetForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
		return Brutal;
	case ERTSGameDifficulty::Ironman:
		return Ironman;
	default:
		return Normal;
	}
}

const FSkirmishAirDropPackage* USkirmishAirDropFieldSettings::PickPackage(const ERTSGameDifficulty Difficulty) const
{
	const FSkirmishAirDropDifficultySettings& Settings = GetForDifficulty(Difficulty);
	float TotalWeight = 0.f;
	for (const FSkirmishAirDropPackage& Package : Settings.Packages)
	{
		if (Package.GetIsUsable())
		{
			TotalWeight += Package.Weight;
		}
	}
	if (TotalWeight <= 0.f)
	{
		return nullptr;
	}
	float Roll = FMath::FRandRange(0.f, TotalWeight);
	const FSkirmishAirDropPackage* LastUsable = nullptr;
	for (const FSkirmishAirDropPackage& Package : Settings.Packages)
	{
		if (not Package.GetIsUsable())
		{
			continue;
		}
		LastUsable = &Package;
		Roll -= Package.Weight;
		if (Roll <= 0.f)
		{
			return &Package;
		}
	}
	return LastUsable;
}
