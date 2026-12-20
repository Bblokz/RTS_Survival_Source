#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "RTS_Survival/Units/Variants/UnitVariantTypes.h"
#include "RTSVariantCatalogue.generated.h"

class UDataTable;
class UTexture2D;
class UUnitVariantDataAsset;
enum class ERTSFaction : uint8;

/** @brief Names and pictures of the unit versions a lobby screen shows; one per screen, so the pictures stay loaded. */
USTRUCT()
struct FRTSVariantCatalogue
{
	GENERATED_BODY()

	void Load();
	int32 Count(const FTrainingOption& Unit) const;
	bool Has(const FTrainingOption& Unit, EUnitVariant Variant) const;
	FText UnitName(const FTrainingOption& Unit) const;
	FText VariantName(const FTrainingOption& Unit, EUnitVariant Variant) const;

	/**
	 * @brief The picture of one version, loaded on first use.
	 * @param Unit Keyed as the spawner keys it.
	 * @param Variant Falls back to the unit's training picture when it has none of its own.
	 * @return A brush drawn over the whole widget, empty when there is no picture at all.
	 */
	FSlateBrush Picture(const FTrainingOption& Unit, EUnitVariant Variant);

private:
	UPROPERTY()
	TObjectPtr<const UUnitVariantDataAsset> M_Data;

	UPROPERTY()
	TObjectPtr<const UDataTable> M_Table;

	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> M_Pictures;

	// Reported once per screen.
	TSet<FTrainingOption> M_Missing;
};
