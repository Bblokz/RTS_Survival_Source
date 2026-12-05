#pragma once

#include "CoreMinimal.h"


enum class EAbilityID : uint8;
struct FUnitAbilityEntry;
class UResourceConverterComponent;
class RTS_SURVIVAL_API ANomadicVehicle;

/**
 * @brief Mirrors the resource converters of a deployed nomadic vehicle (its own and its built expansions') onto the
 * vehicle's command card: one Enable/Disable button per conversion type, so the player can toggle conversion from the
 * main building. Converters of the same type share one button; clicking it toggles all of them.
 */
struct FResourceConversionHelper
{
	static void OnBxpCreatedOrDestroyed(ANomadicVehicle* NomadicVehicle);
	static void OnNomadicExpanded(ANomadicVehicle* NomadicVehicle, const bool bIsExpanded);

	/** Re-reads all converters and updates the vehicle's conversion buttons; never changes converter state. */
	static void RefreshConversionAbilities(ANomadicVehicle* NomadicVehicle);

	/** Sets every converter of the vehicle (and the saved state of its packed expansions) to bEnabled. */
	static void ManuallySetConvertersEnabled(const bool bEnabled, ANomadicVehicle* NomadicVehicle);

	/**
	 * @brief The command card's typed path: only converters whose conversion type matches the clicked button change,
	 * so a vehicle with two different converters keeps them independent.
	 * @param bEnabled Whether to start or stop conversion.
	 * @param ConversionType The clicked entry's CustomType (EResourceConversionAbilityType).
	 * @param NomadicVehicle Vehicle whose own and expansion converters are toggled.
	 */
	static void ManuallySetConvertersOfTypeEnabled(const bool bEnabled, const int32 ConversionType,
	                                               ANomadicVehicle* NomadicVehicle);

private:
	struct FConversionTypeCardState
	{
		int32 ConversionType = 0;
		// Mixed state (some on, some off) shows Enable, so one click brings all converters of this type in line.
		bool bAllConvertersRequested = true;
	};

	/** @return Initialized converters that would show a conversion button: the vehicle's own and built expansions'. */
	static TArray<UResourceConverterComponent*> GetCardConverters(const ANomadicVehicle* NomadicVehicle);
	static TArray<FConversionTypeCardState> GetConversionTypeCardStates(const ANomadicVehicle* NomadicVehicle);
	static void UpdateConversionAbilities(ANomadicVehicle* NomadicVehicle, const bool bIsExpanded);
	static void RemoveConversionEntriesWithoutConverter(ANomadicVehicle* NomadicVehicle,
	                                                    const TArray<FUnitAbilityEntry>& CardEntries,
	                                                    const TArray<FConversionTypeCardState>& TypeStates);
	static void EnsureConversionEntryForType(ANomadicVehicle* NomadicVehicle,
	                                         const TArray<FUnitAbilityEntry>& CardEntries,
	                                         const FConversionTypeCardState& TypeState);

	/**
	 * @brief Keeps player intent intact while a nomadic lifecycle temporarily prevents all conversion.
	 * @param NomadicVehicle Vehicle whose own and expansion converters must be suspended or resumed.
	 * @param bTemporarilySuspended Whether lifecycle gating should currently prevent conversion.
	 */
	static void UpdateAllConvertersTemporarilySuspended(ANomadicVehicle* NomadicVehicle,
	                                                    const bool bTemporarilySuspended);
	static bool GetIsExpandedForConversion(const ANomadicVehicle* NomadicVehicle);
	static bool GetIsConversionAbility(const FUnitAbilityEntry& Entry);
	static bool GetHasCardEntry(const TArray<FUnitAbilityEntry>& CardEntries, const EAbilityID AbilityId,
	                            const int32 ConversionType);
	static FUnitAbilityEntry MakeConversionEntry(const EAbilityID AbilityId, const int32 ConversionType);
	static UResourceConverterComponent* GetConverter(const AActor* Owner);
	static void RemoveAllConversionAbilities(ANomadicVehicle* NomadicVehicle);
};
