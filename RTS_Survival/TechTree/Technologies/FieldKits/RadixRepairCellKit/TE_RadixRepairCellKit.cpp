// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_RadixRepairCellKit.h"

#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UTE_RadixRepairCellKit::UTE_RadixRepairCellKit()
{
	Technology = ETechnology::Tech_FieldKit_RadixRepairCell;
	// The owner's pick (2026-12-03). Variants share their base's subtype.
	TanksToApplyTo = {
		ETankSubtype::Tank_PzII_F,
		ETankSubtype::Tank_Puma,
		ETankSubtype::Tank_FlamePuma,
		ETankSubtype::Tank_PzJagerLaser,
		ETankSubtype::Tank_PzIII_J,
		ETankSubtype::Tank_PzIII_J_Commander,
		ETankSubtype::Tank_PzIII_AA,
		ETankSubtype::Tank_Pz38t_R,
	};
}

void UTE_RadixRepairCellKit::ApplyOnTank_Internal(ATankMaster* Tank)
{
	if (not IsValid(Tank) || GetIsExcludedVehicle(Tank))
	{
		return;
	}
	URadixRepairCellComponent* Cell = Tank->FindComponentByClass<URadixRepairCellComponent>();
	if (not IsValid(Cell))
	{
		Cell = NewObject<URadixRepairCellComponent>(Tank, TEXT("RadixRepairCell"));
		if (not IsValid(Cell))
		{
			RTSFunctionLibrary::ReportError("Radixite Repair Cell: could not create the cell component on "
				+ Tank->GetName());
			return;
		}
		Cell->RegisterComponent();
		Tank->AddInstanceComponent(Cell);
	}
	Cell->StartCell(CellSettings);
}

bool UTE_RadixRepairCellKit::GetIsExcludedVehicle(const ATankMaster* Tank) const
{
	for (const TSoftClassPtr<ATankMaster>& ExcludedClass : ExcludedVehicleClasses)
	{
		const UClass* LoadedClass = ExcludedClass.Get();
		if (IsValid(LoadedClass) && Tank->IsA(LoadedClass))
		{
			return true;
		}
	}
	return false;
}
