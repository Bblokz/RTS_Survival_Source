// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "SchuerzenRackBonusSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelLayout.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogSchuerzenRackBonus, Log, All);

namespace SchuerzenRackBonusPrivate
{
	const FName RackPanelsName(TEXT("SchuerzenRackPanels"));

	// Hull mesh -> its add-on panel hull (RTS.AddOnArmor.BuildPanelHull). Only pairs with the same body: same bounds,
	// sockets and slot-0 material, the panel hull only adds the skirt plates (checked 2026-11-29 in the editor). The
	// Strike Division medium tank factory trains StuG, Jaguar, Hetzer, Wespe, Pz III M and Pz III Flamm: the Jaguar
	// already carries panels, the StuG, Wespe and Pz III Flamm have no panel hull yet (no entry, no skirts).
	struct FHullPair
	{
		const TCHAR* Hull;
		const TCHAR* PanelHull;
	};

	const FHullPair HullPairs[] = {
		// Pz III M: the spaced-armour hull is the M hull plus the side plates.
		{
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/Meshes/SM_PanzerIII_M_Hull.SM_PanzerIII_M_Hull"),
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/SpacedArmor/SM_PanzerIIIM_SpacedArmor_Hull_AddOnPanels.SM_PanzerIIIM_SpacedArmor_Hull_AddOnPanels")
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/SpacedArmor/SM_PanzerIIIM_SpacedArmor_Hull.SM_PanzerIIIM_SpacedArmor_Hull"),
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/SpacedArmor/SM_PanzerIIIM_SpacedArmor_Hull_AddOnPanels.SM_PanzerIIIM_SpacedArmor_Hull_AddOnPanels")
		},
		// Hetzer family: its skirts are modelled on the hull but carry no armour until the panel hull takes over.
		{
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Mesh/SM_Hetzer_Camo_Hull.SM_Hetzer_Camo_Hull"),
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Mesh/SM_Hetzer_Camo_Hull_AddOnPanels.SM_Hetzer_Camo_Hull_AddOnPanels")
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Flame/Meshes/SM_HetzerFlame_Camo_Hull.SM_HetzerFlame_Camo_Hull"),
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Flame/Meshes/SM_HetzerFlame_Camo_Hull_AddOnPanels.SM_HetzerFlame_Camo_Hull_AddOnPanels")
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Mortar/Meshes/SM_HetzerMortar_Camo_Hull.SM_HetzerMortar_Camo_Hull"),
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Mortar/Meshes/SM_HetzerMortar_Camo_Hull_AddOnPanels.SM_HetzerMortar_Camo_Hull_AddOnPanels")
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Mortar/Meshes/SM_HetzerBulwark_Hull.SM_HetzerBulwark_Hull"),
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Mortar/Meshes/SM_HetzerBulwark_Hull_AddOnPanels.SM_HetzerBulwark_Hull_AddOnPanels")
		},
	};
}

void USchuerzenRackBonusSubsystem::RegisterBonusSource(const AActor* Source, const AActor* Factory)
{
	if (not IsValid(Source) || not IsValid(Factory))
	{
		RTSFunctionLibrary::ReportError("Tried to register a Schuerzen rack without a source or factory."
			"\n At function USchuerzenRackBonusSubsystem::RegisterBonusSource");
		return;
	}
	RemoveStaleSources();
	if (M_Sources.ContainsByPredicate([Source](const FSchuerzenRackBonusSource& Each)
	{
		return Each.Source.Get() == Source;
	}))
	{
		return;
	}
	FSchuerzenRackBonusSource NewSource;
	NewSource.Source = Source;
	NewSource.Factory = Factory;
	M_Sources.Add(NewSource);
	UE_LOG(LogSchuerzenRackBonus, Log, TEXT("RTS_SCHUERZEN_BONUS register source=%s factory=%s"), *Source->GetName(),
	       *Factory->GetName());
}

void USchuerzenRackBonusSubsystem::UnregisterBonusSource(const AActor* Source)
{
	const int32 Removed = M_Sources.RemoveAll([Source](const FSchuerzenRackBonusSource& Each)
	{
		return Each.Source.Get() == Source;
	});
	RemoveStaleSources();
	UE_LOG(LogSchuerzenRackBonus, Log, TEXT("RTS_SCHUERZEN_BONUS unregister source=%s removed=%d"),
	       *GetNameSafe(Source), Removed);
}

bool USchuerzenRackBonusSubsystem::OnUnitSpawnedAtTrainer(const AActor* TrainerOwner, AActor* SpawnedUnit)
{
	if (not GetIsBonusActiveForFactory(TrainerOwner))
	{
		return false;
	}
	ATankMaster* Tank = Cast<ATankMaster>(SpawnedUnit);
	if (not IsValid(Tank))
	{
		return false;
	}
	if (not InstallSkirts(*Tank))
	{
		return false;
	}
	++M_SkirtedTankCount;
	return true;
}

bool USchuerzenRackBonusSubsystem::GetIsBonusActiveForFactory(const AActor* Factory) const
{
	if (not IsValid(Factory))
	{
		return false;
	}
	return M_Sources.ContainsByPredicate([Factory](const FSchuerzenRackBonusSource& Each)
	{
		return Each.Source.IsValid() && Each.Factory.Get() == Factory;
	});
}

UStaticMesh* USchuerzenRackBonusSubsystem::GetPanelHullForHull(const UStaticMesh* Hull)
{
	if (not IsValid(Hull))
	{
		return nullptr;
	}
	const FString HullPath = Hull->GetPathName();
	for (const SchuerzenRackBonusPrivate::FHullPair& Pair : SchuerzenRackBonusPrivate::HullPairs)
	{
		if (HullPath.Equals(Pair.Hull))
		{
			return LoadObject<UStaticMesh>(nullptr, Pair.PanelHull);
		}
	}
	return nullptr;
}

bool USchuerzenRackBonusSubsystem::GetHasPanelHull(const UStaticMesh* Hull)
{
	if (not IsValid(Hull))
	{
		return false;
	}
	const FString HullPath = Hull->GetPathName();
	for (const SchuerzenRackBonusPrivate::FHullPair& Pair : SchuerzenRackBonusPrivate::HullPairs)
	{
		if (HullPath.Equals(Pair.Hull))
		{
			return true;
		}
	}
	return false;
}

bool USchuerzenRackBonusSubsystem::GetHasRackSkirts(const AActor& Tank)
{
	const auto* const Panels = Tank.FindComponentByClass<UAddOnArmorPanelsComponent>();
	return IsValid(Panels) && Panels->GetFName() == SchuerzenRackBonusPrivate::RackPanelsName;
}

void USchuerzenRackBonusSubsystem::RemoveStaleSources()
{
	M_Sources.RemoveAll([](const FSchuerzenRackBonusSource& Each)
	{
		return not Each.Source.IsValid() || not Each.Factory.IsValid();
	});
}

bool USchuerzenRackBonusSubsystem::InstallSkirts(ATankMaster& Tank)
{
	// A tank that already carries panels (the Jaguar) keeps its own.
	if (IsValid(Tank.FindComponentByClass<UAddOnArmorPanelsComponent>()))
	{
		UE_LOG(LogSchuerzenRackBonus, Log, TEXT("RTS_SCHUERZEN_BONUS skip tank=%s reason=has_panels"), *Tank.GetName());
		return false;
	}
	const UArmorCalculation* Armor = Tank.FindComponentByClass<UArmorCalculation>();
	if (IsValid(Armor) && Armor->GetAreModulesFinalized())
	{
		// The zones install once, right before module finalization; too late for this tank.
		RTSFunctionLibrary::ReportWarning("Schuerzen rack: the trained tank's modules were already finalized, so it"
			" cannot get skirts.\n Tank: " + Tank.GetName());
		return false;
	}
	UStaticMeshComponent* HullComponent = nullptr;
	UStaticMesh* PanelHull = nullptr;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Tank);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		UStaticMesh* const Candidate = IsValid(MeshComponent)
			                               ? GetPanelHullForHull(MeshComponent->GetStaticMesh())
			                               : nullptr;
		if (IsValid(Candidate) && IsValid(Candidate->GetAssetUserData<UAddOnArmorPanelLayout>()))
		{
			HullComponent = MeshComponent;
			PanelHull = Candidate;
			break;
		}
	}
	if (not IsValid(HullComponent))
	{
		UE_LOG(LogSchuerzenRackBonus, Log, TEXT("RTS_SCHUERZEN_BONUS skip tank=%s reason=no_panel_hull"),
		       *Tank.GetName());
		return false;
	}
	// The source hull's own slot-0 paint (a variant's camo) stays; the panel slots come from the panel hull.
	UMaterialInterface* const SourcePaint = HullComponent->GetMaterial(0);
	UStaticMesh* const SourceHull = HullComponent->GetStaticMesh();
	HullComponent->SetStaticMesh(PanelHull);
	if (IsValid(SourcePaint) && SourceHull->GetMaterial(0) != SourcePaint)
	{
		HullComponent->SetMaterial(0, SourcePaint);
	}
	UAddOnArmorPanelsComponent* const Panels = NewObject<UAddOnArmorPanelsComponent>(
		&Tank, SchuerzenRackBonusPrivate::RackPanelsName);
	Panels->RegisterComponent();
	Tank.AddInstanceComponent(Panels);
	UE_LOG(LogSchuerzenRackBonus, Log, TEXT("RTS_SCHUERZEN_BONUS skirts tank=%s hull=%s panel_hull=%s"),
	       *Tank.GetName(), *GetNameSafe(SourceHull), *GetNameSafe(PanelHull));
	return true;
}
