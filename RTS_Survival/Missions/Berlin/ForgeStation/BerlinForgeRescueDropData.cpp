// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BerlinForgeRescueDropData.h"

TArray<ETankSubtype> FBerlinForgeRescueLevel::GetVehicleList() const
{
	TArray<ETankSubtype> List;
	for (const FBerlinForgeRescueVehicles& Entry : Vehicles)
	{
		for (int32 Index = 0; Index < Entry.Count && Entry.Vehicle != ETankSubtype::Tank_None; ++Index)
		{
			List.Add(Entry.Vehicle);
		}
	}
	return List;
}

UBerlinForgeRescueDropData::UBerlinForgeRescueDropData()
{
	NewToRTS.Vehicles = {{ETankSubtype::Tank_T34_76, 3}};
	Normal.Vehicles = {{ETankSubtype::Tank_T34_76, 4}};
	Hard.Vehicles = {{ETankSubtype::Tank_T34_76, 6}};
	Brutal.Vehicles = {{ETankSubtype::Tank_T34_76, 3}, {ETankSubtype::Tank_T34_100, 3}};
	// Open ground all around the crater on Ger_Berlin, each with a full tank path to the station (checked 2026-12-25).
	LandingOffsets = {
		FVector2D(1900., 0.), FVector2D(-2820., 1030.), FVector2D(600., -1700.),
		FVector2D(-1060., 2910.), FVector2D(-1300., -2250.), FVector2D(750., 2070.)
	};
}

const FBerlinForgeRescueLevel& UBerlinForgeRescueDropData::GetLevelForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
		return Brutal;
	default:
		return Normal;
	}
}
