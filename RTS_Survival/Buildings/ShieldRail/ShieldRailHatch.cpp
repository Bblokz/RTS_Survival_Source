// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHatch.h"

#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "ShieldRailSettings.h"

namespace ShieldRailHatchPrivate
{
	const FName SocketName(TEXT("Hatch"));

	// Back to back round the middle of the hatch; +X is where the ring of sandbags is closed.
	const TArray<FVector>& GetPlaces()
	{
		static const TArray<FVector> Places = {
			FVector(105.0, -65.0, 0.0), FVector(105.0, 65.0, 0.0), FVector(-20.0, 125.0, 0.0), FVector(-20.0, -125.0, 0.0)
		};
		return Places;
	}

	bool GetIsManned(const ANomadicVehicle& Headquarters)
	{
		return IsValid(Headquarters.FindComponentByClass<UShieldRailHatchPost>());
	}
}

void UShieldRailHatchPost::SetUp(const TSubclassOf<ACPPTurretsMaster>& Soldier, const FVector& Place)
{
	EmbeddedTurretClasses = {Soldier};
	bIsTankInfantryTurret = false;
	MountSocketName = ShieldRailHatchPrivate::SocketName;
	MountLocalOffset = Place;
}

void ShieldRailHatch::Man(ANomadicVehicle& Headquarters)
{
	using namespace ShieldRailHatchPrivate;
	if (GetIsManned(Headquarters))
	{
		return;
	}
	const TArray<TSoftClassPtr<ACPPTurretsMaster>>& Soldiers = GetDefault<UShieldRailSettings>()->HQHatchSoldiers;
	for (int32 Index = 0; Index < FMath::Min(Soldiers.Num(), GetPlaces().Num()); ++Index)
	{
		UClass* Soldier = Soldiers[Index].LoadSynchronous();
		if (not IsValid(Soldier))
		{
			RTSFunctionLibrary::ReportError(TEXT("Shield rail HQ: no class for a soldier in the hatch: ") + Soldiers[Index].ToString());
			continue;
		}
		// Host and guest know a gunner by the name of his post.
		UShieldRailHatchPost* Post = NewObject<UShieldRailHatchPost>(
			&Headquarters, *FString::Printf(TEXT("HatchPost%d"), Index));
		Post->SetUp(Soldier, GetPlaces()[Index]);
		Headquarters.AddInstanceComponent(Post);
		Post->RegisterComponent();
	}
}
