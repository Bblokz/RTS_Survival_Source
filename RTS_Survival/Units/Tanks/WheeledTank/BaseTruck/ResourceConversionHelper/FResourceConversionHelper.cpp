#include "FResourceConversionHelper.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/RTSComponents/ResourceConverter/ResourceConverterComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

void FResourceConversionHelper::OnBxpCreatedOrDestroyed(ANomadicVehicle* NomadicVehicle)
{
	RefreshConversionAbilities(NomadicVehicle);
}

void FResourceConversionHelper::OnNomadicExpanded(ANomadicVehicle* NomadicVehicle, const bool bIsExpanded)
{
	if (not IsValid(NomadicVehicle))
	{
		return;
	}
	UpdateAllConvertersTemporarilySuspended(NomadicVehicle, not bIsExpanded);
	// The vehicle reports expanded before its status reaches Building, so pass the lifecycle state explicitly.
	UpdateConversionAbilities(NomadicVehicle, bIsExpanded);
}

void FResourceConversionHelper::RefreshConversionAbilities(ANomadicVehicle* NomadicVehicle)
{
	if (not IsValid(NomadicVehicle))
	{
		return;
	}
	UpdateConversionAbilities(NomadicVehicle, GetIsExpandedForConversion(NomadicVehicle));
}

void FResourceConversionHelper::ManuallySetConvertersEnabled(const bool bEnabled, ANomadicVehicle* NomadicVehicle)
{
	if (not IsValid(NomadicVehicle))
	{
		return;
	}
	const EBuildingExpansionResourceConversionState SavedState = bEnabled
		                                                             ? EBuildingExpansionResourceConversionState::Enabled
		                                                             : EBuildingExpansionResourceConversionState::Disabled;
	// Packed expansions have no converter to ask; keep their saved intent in line with the all-converters toggle.
	for (FBuildingExpansionItem& EachBxpItem : NomadicVehicle->GetBuildingExpansions())
	{
		if (EachBxpItem.ResourceConversionState != EBuildingExpansionResourceConversionState::Uninitialized)
		{
			EachBxpItem.ResourceConversionState = SavedState;
		}
	}
	for (UResourceConverterComponent* EachConverter : GetCardConverters(NomadicVehicle))
	{
		// Note: is idempotent.
		EachConverter->SetResourceConversionEnabled(bEnabled);
	}
	RefreshConversionAbilities(NomadicVehicle);
}

void FResourceConversionHelper::ManuallySetConvertersOfTypeEnabled(const bool bEnabled, const int32 ConversionType,
                                                                    ANomadicVehicle* NomadicVehicle)
{
	if (not IsValid(NomadicVehicle))
	{
		return;
	}
	for (UResourceConverterComponent* EachConverter : GetCardConverters(NomadicVehicle))
	{
		if (EachConverter->GetConversionAbilityCustomType() != ConversionType)
		{
			continue;
		}
		// Note: is idempotent; also saves the intent on the converter's expansion.
		EachConverter->SetResourceConversionEnabled(bEnabled);
	}
	RefreshConversionAbilities(NomadicVehicle);
}

TArray<UResourceConverterComponent*> FResourceConversionHelper::GetCardConverters(
	const ANomadicVehicle* NomadicVehicle)
{
	TArray<UResourceConverterComponent*> Converters;
	UResourceConverterComponent* OwnConverter = GetConverter(NomadicVehicle);
	if (OwnConverter && OwnConverter->GetHasBeenInitialized())
	{
		Converters.Add(OwnConverter);
	}
	for (const FBuildingExpansionItem& EachBxpItem : NomadicVehicle->GetBuildingExpansions())
	{
		const ABuildingExpansion* Expansion = EachBxpItem.Expansion;
		if (not IsValid(Expansion) || Expansion->GetStatus() != EBuildingExpansionStatus::BXS_Built)
		{
			continue;
		}
		UResourceConverterComponent* ExpansionConverter = GetConverter(Expansion);
		if (ExpansionConverter && ExpansionConverter->GetHasBeenInitialized())
		{
			Converters.Add(ExpansionConverter);
		}
	}
	return Converters;
}

TArray<FResourceConversionHelper::FConversionTypeCardState> FResourceConversionHelper::GetConversionTypeCardStates(
	const ANomadicVehicle* NomadicVehicle)
{
	TArray<FConversionTypeCardState> TypeStates;
	for (const UResourceConverterComponent* EachConverter : GetCardConverters(NomadicVehicle))
	{
		const int32 ConversionType = EachConverter->GetConversionAbilityCustomType();
		FConversionTypeCardState* TypeState = TypeStates.FindByPredicate(
			[ConversionType](const FConversionTypeCardState& State)
			{
				return State.ConversionType == ConversionType;
			});
		if (not TypeState)
		{
			FConversionTypeCardState NewTypeState;
			NewTypeState.ConversionType = ConversionType;
			TypeState = &TypeStates.Add_GetRef(NewTypeState);
		}
		TypeState->bAllConvertersRequested &= EachConverter->GetIsConversionRequested();
	}
	return TypeStates;
}

void FResourceConversionHelper::UpdateConversionAbilities(ANomadicVehicle* NomadicVehicle, const bool bIsExpanded)
{
	if (not bIsExpanded)
	{
		// A packed vehicle runs no conversion; its buttons return once it deploys again.
		RemoveAllConversionAbilities(NomadicVehicle);
		return;
	}
	const TArray<FConversionTypeCardState> TypeStates = GetConversionTypeCardStates(NomadicVehicle);
	const TArray<FUnitAbilityEntry> CardEntries = NomadicVehicle->GetUnitAbilityEntries();
	// Free slots first so a converter type that replaces another still finds room on the card.
	RemoveConversionEntriesWithoutConverter(NomadicVehicle, CardEntries, TypeStates);
	for (const FConversionTypeCardState& EachTypeState : TypeStates)
	{
		EnsureConversionEntryForType(NomadicVehicle, CardEntries, EachTypeState);
	}
}

void FResourceConversionHelper::RemoveConversionEntriesWithoutConverter(
	ANomadicVehicle* NomadicVehicle,
	const TArray<FUnitAbilityEntry>& CardEntries,
	const TArray<FConversionTypeCardState>& TypeStates)
{
	for (const FUnitAbilityEntry& EachEntry : CardEntries)
	{
		if (not GetIsConversionAbility(EachEntry))
		{
			continue;
		}
		const bool bHasConverterOfType = TypeStates.ContainsByPredicate(
			[&EachEntry](const FConversionTypeCardState& State)
			{
				return State.ConversionType == EachEntry.CustomType;
			});
		if (not bHasConverterOfType)
		{
			(void)NomadicVehicle->RemoveAbility(EachEntry.AbilityId, EachEntry.CustomType);
		}
	}
}

void FResourceConversionHelper::EnsureConversionEntryForType(ANomadicVehicle* NomadicVehicle,
                                                             const TArray<FUnitAbilityEntry>& CardEntries,
                                                             const FConversionTypeCardState& TypeState)
{
	// All converters of this type running: offer to stop them; otherwise offer to start them all.
	const EAbilityID DesiredAbility = TypeState.bAllConvertersRequested
		                                  ? EAbilityID::IdDisableResourceConversion
		                                  : EAbilityID::IdEnableResourceConversion;
	const EAbilityID OppositeAbility = TypeState.bAllConvertersRequested
		                                   ? EAbilityID::IdEnableResourceConversion
		                                   : EAbilityID::IdDisableResourceConversion;
	const int32 ConversionType = TypeState.ConversionType;
	const bool bHasOpposite = GetHasCardEntry(CardEntries, OppositeAbility, ConversionType);
	if (GetHasCardEntry(CardEntries, DesiredAbility, ConversionType))
	{
		if (bHasOpposite)
		{
			(void)NomadicVehicle->RemoveAbility(OppositeAbility, ConversionType);
		}
		return;
	}
	const FUnitAbilityEntry DesiredEntry = MakeConversionEntry(DesiredAbility, ConversionType);
	// Swap in place so the button keeps its card slot while it flips between Enable and Disable.
	if (bHasOpposite && NomadicVehicle->SwapAbility(OppositeAbility, ConversionType, DesiredEntry))
	{
		return;
	}
	if (not NomadicVehicle->AddAbility(DesiredEntry))
	{
		RTSFunctionLibrary::ReportError("Failed to add resource conversion ability " +
			Global_GetAbilityIDAsString(DesiredAbility) + " (conversion type " + FString::FromInt(ConversionType) +
			") to nomadic vehicle: " + NomadicVehicle->GetName() + "; is its command card full?");
	}
}

void FResourceConversionHelper::UpdateAllConvertersTemporarilySuspended(
	ANomadicVehicle* NomadicVehicle,
	const bool bTemporarilySuspended)
{
	if (UResourceConverterComponent* Converter = GetConverter(NomadicVehicle))
	{
		Converter->SetResourceConversionTemporarilySuspended(bTemporarilySuspended);
	}

	for (const FBuildingExpansionItem& EachBxpItem : NomadicVehicle->GetBuildingExpansions())
	{
		if (not IsValid(EachBxpItem.Expansion))
		{
			continue;
		}
		if (UResourceConverterComponent* Converter = GetConverter(EachBxpItem.Expansion))
		{
			Converter->SetResourceConversionTemporarilySuspended(bTemporarilySuspended);
		}
	}
}

bool FResourceConversionHelper::GetIsExpandedForConversion(const ANomadicVehicle* NomadicVehicle)
{
	return NomadicVehicle->GetNomadicStatus() == ENomadStatus::Building;
}

bool FResourceConversionHelper::GetIsConversionAbility(const FUnitAbilityEntry& Entry)
{
	return Entry.AbilityId == EAbilityID::IdEnableResourceConversion ||
		Entry.AbilityId == EAbilityID::IdDisableResourceConversion;
}

bool FResourceConversionHelper::GetHasCardEntry(const TArray<FUnitAbilityEntry>& CardEntries,
                                                const EAbilityID AbilityId, const int32 ConversionType)
{
	return CardEntries.ContainsByPredicate([AbilityId, ConversionType](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == AbilityId && Entry.CustomType == ConversionType;
	});
}

FUnitAbilityEntry FResourceConversionHelper::MakeConversionEntry(const EAbilityID AbilityId,
                                                                 const int32 ConversionType)
{
	FUnitAbilityEntry Entry = FAbilityHelpers::CreateAbilityEntryFromId(AbilityId);
	Entry.CustomType = ConversionType;
	return Entry;
}

UResourceConverterComponent* FResourceConversionHelper::GetConverter(const AActor* Owner)
{
	if (not Owner)
	{
		return nullptr;
	}
	UResourceConverterComponent* FoundConverter = Owner->FindComponentByClass<UResourceConverterComponent>();
	if (IsValid(FoundConverter))
	{
		return FoundConverter;
	}
	return nullptr;
}

void FResourceConversionHelper::RemoveAllConversionAbilities(ANomadicVehicle* NomadicVehicle)
{
	const TArray<FUnitAbilityEntry> CardEntries = NomadicVehicle->GetUnitAbilityEntries();
	for (const FUnitAbilityEntry& EachEntry : CardEntries)
	{
		if (GetIsConversionAbility(EachEntry))
		{
			(void)NomadicVehicle->RemoveAbility(EachEntry.AbilityId, EachEntry.CustomType);
		}
	}
}
