// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CrewEscapeTypes.h"

namespace CrewEscapeTypesPrivate
{
	/** @return True for the two-loader vehicles the user counts as special heavies (up to 4 survivors). */
	bool GetIsSpecialHeavy(const ETankSubtype TankSubtype)
	{
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_Maus:
		case ETankSubtype::Tank_E100:
		case ETankSubtype::Tank_E75:
		case ETankSubtype::Tank_JagdTiger:
		case ETankSubtype::Tank_SturmTiger:
		case ETankSubtype::Tank_KV_2:
		case ETankSubtype::Tank_KV_2_Kletka:
		case ETankSubtype::Tank_KV_2_Kuvalda:
		case ETankSubtype::Tank_KV3:
		case ETankSubtype::Tank_KV_5:
		case ETankSubtype::Tank_T35:
		case ETankSubtype::Tank_T28:
		case ETankSubtype::Tank_T28F:
		case ETankSubtype::Tank_T28_Cheshuya:
		case ETankSubtype::Tank_T28_Domna:
		case ETankSubtype::Tank_T28_Harvest_ThreeSisters:
		case ETankSubtype::Tank_T28_Harvest_ColdStore:
		case ETankSubtype::Tank_SMK:
		case ETankSubtype::Tank_SU_152:
		case ETankSubtype::Tank_ISU_152:
		case ETankSubtype::Tank_ISU_130:
			return true;
		default:
			return false;
		}
	}

	/** @return True for the small two-man and open vehicles the user listed as very small (0 or 1 survivor). */
	bool GetIsVerySmall(const ETankSubtype TankSubtype)
	{
		// Every armoured car, half-track, car and truck (BA cars, Sd.Kfz. 250/251, Kettenkrad, Zil, Opel, ...).
		if (Global_GetIsArmoredCar(TankSubtype))
		{
			return true;
		}
		return TankSubtype == ETankSubtype::Tank_MS1;
	}

	bool GetIsLightExtra(const ETankSubtype TankSubtype)
	{
		// Not in the light tank list, but a light tank hull.
		return TankSubtype == ETankSubtype::Tank_PzI_Harvester;
	}

	bool GetIsMediumExtra(const ETankSubtype TankSubtype)
	{
		// Harvesters on medium hulls.
		return TankSubtype == ETankSubtype::Tank_T34_Harvester || TankSubtype == ETankSubtype::Tank_PzIV_Harvester;
	}

	bool GetIsTrain(const ETankSubtype TankSubtype)
	{
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_FuelTrain:
		case ETankSubtype::Tank_LightTrain:
		case ETankSubtype::Tank_MediumTrain:
		case ETankSubtype::Tank_HeavyTrain:
			return true;
		default:
			return false;
		}
	}

	struct FHatchKindName
	{
		ECrewHatchKind Kind;
		const TCHAR* Name;
	};

	constexpr FHatchKindName HatchKindNames[] = {
		{ECrewHatchKind::TurretTop, TEXT("TurretTop")},
		{ECrewHatchKind::TurretRear, TEXT("TurretRear")},
		{ECrewHatchKind::HullTop, TEXT("HullTop")},
		{ECrewHatchKind::Belly, TEXT("Belly")},
		{ECrewHatchKind::Rear, TEXT("Rear")},
		{ECrewHatchKind::Side, TEXT("Side")},
		{ECrewHatchKind::Door, TEXT("Door")},
		{ECrewHatchKind::OpenTop, TEXT("OpenTop")},
		{ECrewHatchKind::TurretRing, TEXT("TurretRing")},
	};
}

ECrewEscapeSizeClass CrewEscapeTypes::GetCrewEscapeSizeClass(const ETankSubtype TankSubtype)
{
	using namespace CrewEscapeTypesPrivate;
	if (TankSubtype == ETankSubtype::Tank_None || GetIsTrain(TankSubtype))
	{
		return ECrewEscapeSizeClass::None;
	}
	if (GetIsVerySmall(TankSubtype))
	{
		return ECrewEscapeSizeClass::VerySmall;
	}
	if (GetIsSpecialHeavy(TankSubtype))
	{
		return ECrewEscapeSizeClass::SpecialHeavy;
	}
	if (Global_GetIsHeavyTank(TankSubtype))
	{
		return ECrewEscapeSizeClass::Heavy;
	}
	if (Global_GetIsMediumTank(TankSubtype) || GetIsMediumExtra(TankSubtype))
	{
		return ECrewEscapeSizeClass::Medium;
	}
	if (Global_GetIsLightTank(TankSubtype) || GetIsLightExtra(TankSubtype))
	{
		return ECrewEscapeSizeClass::Light;
	}
	// A subtype added later without a class: treat it as a light vehicle rather than drop its crew.
	return ECrewEscapeSizeClass::Light;
}

int32 CrewEscapeTypes::GetMaxSurvivors(const ECrewEscapeSizeClass SizeClass)
{
	switch (SizeClass)
	{
	case ECrewEscapeSizeClass::VerySmall:
		return 1;
	case ECrewEscapeSizeClass::Light:
	case ECrewEscapeSizeClass::Medium:
		return 2;
	case ECrewEscapeSizeClass::Heavy:
		return 3;
	case ECrewEscapeSizeClass::SpecialHeavy:
		return 4;
	case ECrewEscapeSizeClass::None:
	default:
		return 0;
	}
}

bool CrewEscapeTypes::TryParseHatchSocketName(const FName SocketName, ECrewHatchKind& OutKind)
{
	const FString Name = SocketName.ToString();
	if (not Name.StartsWith(HatchSocketPrefix, ESearchCase::IgnoreCase))
	{
		return false;
	}
	FString KindPart = Name.RightChop(FCString::Strlen(HatchSocketPrefix));
	int32 SeparatorIndex = INDEX_NONE;
	if (KindPart.FindChar(TEXT('_'), SeparatorIndex))
	{
		KindPart.LeftInline(SeparatorIndex);
	}
	for (const CrewEscapeTypesPrivate::FHatchKindName& Entry : CrewEscapeTypesPrivate::HatchKindNames)
	{
		// The ring is never a socket.
		if (Entry.Kind != ECrewHatchKind::TurretRing && KindPart.Equals(Entry.Name, ESearchCase::IgnoreCase))
		{
			OutKind = Entry.Kind;
			return true;
		}
	}
	return false;
}

FString CrewEscapeTypes::GetHatchKindName(const ECrewHatchKind Kind)
{
	for (const CrewEscapeTypesPrivate::FHatchKindName& Entry : CrewEscapeTypesPrivate::HatchKindNames)
	{
		if (Entry.Kind == Kind)
		{
			return Entry.Name;
		}
	}
	return TEXT("Unknown");
}

FString CrewEscapeTypes::GetSizeClassName(const ECrewEscapeSizeClass SizeClass)
{
	switch (SizeClass)
	{
	case ECrewEscapeSizeClass::VerySmall:
		return TEXT("VerySmall");
	case ECrewEscapeSizeClass::Light:
		return TEXT("Light");
	case ECrewEscapeSizeClass::Medium:
		return TEXT("Medium");
	case ECrewEscapeSizeClass::Heavy:
		return TEXT("Heavy");
	case ECrewEscapeSizeClass::SpecialHeavy:
		return TEXT("SpecialHeavy");
	case ECrewEscapeSizeClass::None:
	default:
		return TEXT("None");
	}
}

FString CrewEscapeTypes::GetDeathKindName(const ECrewEscapeDeathKind DeathKind)
{
	switch (DeathKind)
	{
	case ECrewEscapeDeathKind::AmmoCookOff:
		return TEXT("AmmoCookOff");
	case ECrewEscapeDeathKind::FuelExplosion:
		return TEXT("FuelExplosion");
	case ECrewEscapeDeathKind::Regular:
	default:
		return TEXT("Regular");
	}
}
