// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RadixRepairCellComponent.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_RadixRepairCellKit.generated.h"

class ATankMaster;

/**
 * @brief Field modification kit "Radixite Repair Cell": researched in a building expansion during a mission, never on
 * the campaign tech tree. Gives every eligible vehicle a URadixRepairCellComponent that shows the cell mesh on its hull
 * and repairs the hull up to a ceiling once the vehicle is out of combat.
 * @note CellSettings: set the cell mesh and one placement per hull mesh on the TEBP (setup_field_kit_repair_cell.py).
 */
UCLASS()
class RTS_SURVIVAL_API UTE_RadixRepairCellKit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_RadixRepairCellKit();

	const FRadixRepairCellSettings& GetCellSettings() const { return CellSettings; }

protected:
	virtual void ApplyOnTank_Internal(ATankMaster* Tank) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Technology|Radix Repair Cell")
	FRadixRepairCellSettings CellSettings;

	// Vehicles that share an eligible subtype but must not get the cell (checked with IsA).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Technology|Radix Repair Cell")
	TArray<TSoftClassPtr<ATankMaster>> ExcludedVehicleClasses;

private:
	bool GetIsExcludedVehicle(const ATankMaster* Tank) const;
};
