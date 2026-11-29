#pragma once

#include "CoreMinimal.h"

#include "UnitCost.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/UnitData/ArmorAndResistanceData.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"

#include "BuildingExpansionData.generated.h"


USTRUCT(Blueprintable)
struct FBxpData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	float ConstructionTime = 5.f;

	UPROPERTY(BlueprintReadOnly)
	float Health = 100.f;
	
	UPROPERTY(BlueprintReadOnly)
	float VisionRadius = 0.f;

	UPROPERTY(BlueprintReadOnly)
	FUnitCost Cost;

	UPROPERTY(BlueprintReadOnly)
	int32 EnergySupply = 0;

        // Readwrite for array references in blueprint.
        UPROPERTY(BlueprintReadWrite)
        TArray<FUnitAbilityEntry> Abilities;

	UPROPERTY(BlueprintReadOnly)
	 FResistanceAndDamageReductionData ResistancesAndDamageMlt;

	// Storage the expansion adds to its owning building's resource drop off while it is built (removed again when it
	// packs up or dies). Empty for expansions that add no storage.
	UPROPERTY(BlueprintReadOnly)
	TMap<ERTSResourceType, int32> ExtraResourceStorage;

	// While the expansion is built, its owner's field defenses (Global_GetIsFieldDefenseBxpType) cost this fraction of
	// their price. 1 = no effect. With several such expansions the lowest multiplier counts: they do not stack.
	UPROPERTY(BlueprintReadOnly)
	float FieldDefenseCostMlt = 1.f;

	// While the expansion is built, its owner's commander (global) abilities recharge in this fraction of their cooldown.
	// 1 = no effect. With several such expansions the lowest multiplier counts: they do not stack.
	UPROPERTY(BlueprintReadOnly)
	float GlobalAbilityCooldownMlt = 1.f;

	// While the expansion is built, its owner's Panzerwerfers (Tank_Panzerwerfer and the Pz 38(t) R rocket tank, see
	// UPanzerwerferReloadBonusSubsystem::GetIsPanzerwerfer) reload their rockets in this fraction of the reload time. 1 = no effect. Gates UPanzerwerferReloadBonusSubsystem; the bonus itself is
	// UBehaviourWeaponWurfrahmenShop, which uses the same DeveloperSettings value. Several shops do not stack.
	UPROPERTY(BlueprintReadOnly)
	float PanzerwerferReloadMlt = 1.f;

	// While the expansion is built, tanks its owning building (the factory it stands on) trains come out with add-on
	// skirt armour: USchuerzenRackBonusSubsystem swaps their hull for its add-on panel hull and adds the panels
	// component before their modules finalize. Tanks without a panel hull for their hull mesh get nothing.
	UPROPERTY(BlueprintReadOnly)
	bool bTrainedTanksGetSchuerzen = false;
};
