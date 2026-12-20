#include "RTSVariantCatalogue.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Slate/SlateBrushAsset.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"
#include "RTS_Survival/Units/Variants/UnitVariantPresentationLibrary.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"

#define LOCTEXT_NAMESPACE "RTSLobbyProfile"

void FRTSVariantCatalogue::Load()
{
	M_Data = UUnitVariantSettings::Get()->LoadVariantDataAsset();
	M_Table = UUnitVariantPresentationLibrary::LoadTrainingOptionsTable();
}

int32 FRTSVariantCatalogue::Count(const FTrainingOption& Unit) const
{
	return IsValid(M_Data) ? M_Data->GetImplementedVariantCount(Unit) : 0;
}

FText FRTSVariantCatalogue::UnitName(const FTrainingOption& Unit) const
{
	const FText Title = UUnitVariantPresentationLibrary::FindTrainingTableTitle(M_Table, Unit);
	return Title.IsEmpty() ? UUnitVariantPresentationLibrary::GetUnitDisplayNameFallback(Unit) : Title;
}

FText FRTSVariantCatalogue::VariantName(const FTrainingOption& Unit, const EUnitVariant Variant) const
{
	if (Variant == EUnitVariant::Base)
	{
		return LOCTEXT("Standard", "Standard");
	}
	const auto* const Definition = IsValid(M_Data) ? M_Data->FindVariantDefinition(Unit, Variant) : nullptr;
	return Definition && not Definition->DisplayName.IsEmpty() ? Definition->DisplayName
		: StaticEnum<EUnitVariant>()->GetDisplayNameTextByValue(int64(Variant));
}

bool FRTSVariantCatalogue::Has(const FTrainingOption& Unit, const EUnitVariant Variant) const
{
	return IsValid(M_Data) && M_Data->GetIsVariantImplemented(Unit, Variant);
}

FSlateBrush FRTSVariantCatalogue::Picture(const FTrainingOption& Unit, const EUnitVariant Variant)
{
	FSlateBrush Brush;
	const auto* const Definition = IsValid(M_Data) ? M_Data->FindVariantDefinition(Unit, Variant) : nullptr;
	if (Definition && not Definition->Icon.IsNull())
	{
		if (auto* const Texture = Definition->Icon.LoadSynchronous())
		{
			M_Pictures.AddUnique(Texture);
			Brush.SetResourceObject(Texture);
			return Brush;
		}
	}
	if (Definition && Definition->bOverrideTrainingImageBrush && IsValid(Definition->TrainingImageBrush)
		&& Definition->TrainingImageBrush->Brush.GetResourceObject())
	{
		return Definition->TrainingImageBrush->Brush;
	}
	const auto* const Trained = UUnitVariantPresentationLibrary::FindTrainingTableImageBrush(M_Table, Unit);
	if (IsValid(Trained) && Trained->Brush.GetResourceObject())
	{
		return Trained->Brush;
	}
	if (not M_Missing.Contains(Unit))
	{
		M_Missing.Add(Unit);
		UE_LOG(LogTemp, Warning, TEXT("RTS_LOBBY_PROFILE no picture for %s version %d: no Icon in DA_UnitVariants and no "
			"training table brush"), *UnitName(Unit).ToString(), int32(Variant));
	}
	Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
	return Brush;
}

#undef LOCTEXT_NAMESPACE
