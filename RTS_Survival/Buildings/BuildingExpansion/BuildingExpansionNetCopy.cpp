// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ABuildingExpansion a networked match adds: what the host reads of an expansion for the clients,
// and how a client's host-driven copy shows it. Nothing here runs in a standalone game: the host part is called
// by the host's state pass only, the client part by the client's runtime actor table only.

#include "BuildingExpansion.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/RTSExperienceLevels.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/FRTS_VeterancyCamo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"

namespace BuildingExpansionNetCopyPrivate
{
	// Command line of a client: a copy does not run the Blueprint events of construction start, finish and
	// pack-up. For telling apart, in a test, what the events show from what they may do beside showing.
	const TCHAR* const NoBlueprintEventsSwitch = TEXT("RTSNetCopyNoBlueprintEvents");
	// The host tells the progress in steps; the deploy animation of a copy may run this far past the last word
	// and is put back when it is further off than the second value.
	constexpr float DeployLeadProgress = 0.1f;
	constexpr float DeployMaxErrorProgress = 0.2f;

	bool GetRunsBlueprintEvents()
	{
		static const bool bRuns = not FParse::Param(FCommandLine::Get(), NoBlueprintEventsSwitch);
		return bRuns;
	}

	bool GetIsUnfinishedStatus(const EBuildingExpansionStatus Status)
	{
		return Status == EBuildingExpansionStatus::BXS_BeingBuild || Status == EBuildingExpansionStatus::BXS_BeingUnpacked
			|| Status == EBuildingExpansionStatus::BXS_BeingPackedUp;
	}
}

void ABuildingExpansion::NetCopy_ReadLook(FBxpNetCopyLook& OutLook) const
{
	OutLook.Status = M_StatusBuildingExpansion;
	OutLook.bIsFieldDefense = bM_IsFieldDefense;
	OutLook.VeterancyLevel = IsValid(M_ExperienceComponent) ? M_ExperienceComponent->GetCurrentLevel() : INDEX_NONE;
	const bool bCopy = FRTSNetHostDrivenCopy::GetIsCopy(*this);
	if (bCopy)
	{
		OutLook.VeterancyLevel = M_NetCopyShownLevel;
	}
	OutLook.Progress = 1.f;
	if (not BuildingExpansionNetCopyPrivate::GetIsUnfinishedStatus(M_StatusBuildingExpansion))
	{
		return;
	}
	const bool bIsPackUp = M_StatusBuildingExpansion == EBuildingExpansionStatus::BXS_BeingPackedUp;
	if (IsValid(M_DeployAnimationComponent) && M_DeployAnimationComponent->GetHasDeployAnimation())
	{
		OutLook.Progress = FMath::Clamp(M_DeployAnimationComponent->GetProgress(), 0.f, 1.f);
		return;
	}
	const int32 NumCachedMaterials = M_CachedOriginalMaterials.Num();
	if (NumCachedMaterials <= 0)
	{
		// Nothing to reveal slot by slot: the copy shows the unfinished mesh until the status changes.
		OutLook.Progress = bIsPackUp ? 1.f : 0.f;
		return;
	}
	if (bCopy && GetIsValidBuildingMeshComponent())
	{
		// Copy materials are applied directly, without advancing the host construction cursor.
		int32 Revealed = 0;
		while (Revealed < NumCachedMaterials && Revealed < BuildingMeshComponent->GetNumMaterials()
			&& BuildingMeshComponent->GetMaterial(Revealed) == M_CachedOriginalMaterials[Revealed])
		{
			++Revealed;
		}
		OutLook.Progress = static_cast<float>(Revealed) / NumCachedMaterials;
		return;
	}
	// Construction reveals the slots below the index; a pack-up has covered the slots above it.
	const int32 NumSlotsShown = bIsPackUp ? M_MaterialIndex + 1 : M_MaterialIndex;
	OutLook.Progress = FMath::Clamp(static_cast<float>(NumSlotsShown) / static_cast<float>(NumCachedMaterials), 0.f, 1.f);
}

bool ABuildingExpansion::NetCopy_GetIsBuildingAttachment(const AActor& Actor) const
{
	return M_SpawnedAttachments.Contains(&Actor);
}

void ABuildingExpansion::NetCopy_ApplyLook(const FBxpNetCopyLook& Look)
{
	using namespace BuildingExpansionNetCopyPrivate;
	// Only a copy the host drives: an expansion of the game's own rules is never handed a look.
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this) || not GetIsValidBuildingMeshComponent())
	{
		return;
	}
	const bool bIsFirstLook = not bM_NetCopyHasShownStatus;
	const EBuildingExpansionStatus ShownBefore = M_NetCopyShownStatus;
	bM_NetCopyHasShownStatus = true;
	M_NetCopyShownStatus = Look.Status;
	// Straight into the members: the functions that set them also tell an owner and switch weapons.
	M_StatusBuildingExpansion = Look.Status;
	bM_IsFieldDefense = Look.bIsFieldDefense;
	const bool bStatusChanged = bIsFirstLook || ShownBefore != Look.Status;
	switch (Look.Status)
	{
	case EBuildingExpansionStatus::BXS_BeingBuild:
	case EBuildingExpansionStatus::BXS_BeingUnpacked:
		NetCopy_ShowUnfinished(Look, false);
		if (bStatusChanged && GetRunsBlueprintEvents())
		{
			BP_OnStartBxpConstruction();
		}
		break;
	case EBuildingExpansionStatus::BXS_BeingPackedUp:
		NetCopy_ShowUnfinished(Look, true);
		if (bStatusChanged && GetRunsBlueprintEvents())
		{
			BP_OnStartPackUpBxp();
		}
		break;
	case EBuildingExpansionStatus::BXS_Built:
		if (bStatusChanged)
		{
			NetCopy_ShowBuilt();
		}
		break;
	default:
		// Waiting for a place or packed: the copy is hidden by its state. Never built through an owner: the
		// copy stands as its class makes it, like an expansion placed in the map.
		break;
	}
	NetCopy_ShowLevel(Look.VeterancyLevel);
}

void ABuildingExpansion::NetCopy_SetMeshWithItsMaterials(UStaticMesh* Mesh)
{
	if (not IsValid(Mesh))
	{
		return;
	}
	// As SetMeshToBuildingMesh and SetMeshToConstructionMesh, without the navigation footprint: paths are the host's.
	BuildingMeshComponent->SetStaticMesh(Mesh);
	const int32 NumMaterials = Mesh->GetStaticMaterials().Num();
	for (int32 Slot = 0; Slot < NumMaterials; ++Slot)
	{
		if (UMaterialInterface* const Material = Mesh->GetMaterial(Slot))
		{
			BuildingMeshComponent->SetMaterial(Slot, Material);
		}
	}
}

void ABuildingExpansion::NetCopy_ShowUnfinished(const FBxpNetCopyLook& Look, const bool bIsPackUp)
{
	using namespace BuildingExpansionNetCopyPrivate;
	const bool bUsesDeploy = IsValid(M_DeployAnimationComponent) && M_DeployAnimationComponent->GetHasDeployAnimation();
	const bool bStartsNow = not bM_NetCopyShowsUnfinished || bM_NetCopyShowsPackUp != bIsPackUp;
	if (bStartsNow && bIsPackUp)
	{
		// What stood on the built expansion goes, as at the start of the host's pack-up.
		M_VatLoopMeshes.Hide();
		CraneRig_HideAtRest();
		DestroyBuildingAttachments();
	}
	if (bUsesDeploy)
	{
		if (bStartsNow)
		{
			// The mesh under the animation gives the collision only: a field defense deploys onto its building
			// mesh, everything else onto the construction mesh.
			const bool bDeploysOntoBuildingMesh = Look.bIsFieldDefense && not bIsPackUp;
			NetCopy_SetMeshWithItsMaterials(bDeploysOntoBuildingMesh ? M_BuildingMesh : M_ConstructionMesh);
			BuildingMeshComponent->SetVisibility(false);
		}
		const float ShownProgress = M_DeployAnimationComponent->GetProgress();
		const bool bIsFarOff = FMath::Abs(ShownProgress - Look.Progress) > DeployMaxErrorProgress;
		if (bStartsNow || bIsFarOff || not M_DeployAnimationComponent->GetIsPlaying())
		{
			// The animation runs by itself between two words of the host; nothing is called when it ends.
			M_DeployAnimationComponent->PlayFromProgress(Look.Progress, not bIsPackUp, M_BuildingTime,
			                                             FOnNomadicDeployAnimationFinished());
		}
		if (not bIsPackUp)
		{
			// A construction that waits for its payment on the host stops here too.
			M_DeployAnimationComponent->SetProgressCap(FMath::Min(Look.Progress + DeployLeadProgress, 1.f));
		}
		bM_NetCopyShowsUnfinished = true;
		bM_NetCopyShowsPackUp = bIsPackUp;
		return;
	}
	if (bStartsNow)
	{
		if (not bM_NetCopyShowsUnfinished)
		{
			NetCopy_SetMeshWithItsMaterials(M_ConstructionMesh);
			// The slots as they are when all of it stands; shown again slot by slot.
			CacheOriginalMaterials();
		}
		if (not bIsPackUp && GetIsValidProgressBarWidget())
		{
			M_ProgressBarWidget->SyncProgressBar(M_BuildingTime, Look.Progress * M_BuildingTime, false);
		}
	}
	bM_NetCopyShowsUnfinished = true;
	bM_NetCopyShowsPackUp = bIsPackUp;
	const int32 NumCachedMaterials = M_CachedOriginalMaterials.Num();
	const int32 NumSlotsShown = FMath::Clamp(FMath::RoundToInt32(Look.Progress * NumCachedMaterials), 0, NumCachedMaterials);
	const bool bHasConstructionMaterial = IsValid(M_ConstructionAnimationMaterial);
	for (int32 Slot = 0; Slot < NumCachedMaterials; ++Slot)
	{
		UMaterialInterface* const SlotMaterial = Slot < NumSlotsShown || not bHasConstructionMaterial
			                                         ? M_CachedOriginalMaterials[Slot]
			                                         : M_ConstructionAnimationMaterial;
		if (BuildingMeshComponent->GetMaterial(Slot) != SlotMaterial)
		{
			BuildingMeshComponent->SetMaterial(Slot, SlotMaterial);
		}
	}
	if (not bIsPackUp && GetIsValidProgressBarWidget())
	{
		M_ProgressBarWidget->SyncProgressBar(M_BuildingTime, Look.Progress * M_BuildingTime, false);
	}
}

void ABuildingExpansion::NetCopy_ShowBuilt()
{
	using namespace BuildingExpansionNetCopyPrivate;
	if (bM_NetCopyShowsUnfinished)
	{
		if (IsValid(M_DeployAnimationComponent) && M_DeployAnimationComponent->GetHasDeployAnimation())
		{
			M_DeployAnimationComponent->StopAndHide();
		}
		BuildingMeshComponent->SetVisibility(true);
		ResetCachedMaterials();
		bM_NetCopyShowsUnfinished = false;
		bM_NetCopyShowsPackUp = false;
	}
	if (GetIsValidProgressBarWidget())
	{
		M_ProgressBarWidget->StopProgressBar();
	}
	// The look of OnFinishedExpansionConstruction and none of its rules: no storage, discount, cooldown or
	// reload bonus, no behaviours, no trainer, no weapons switched on.
	NetCopy_SetMeshWithItsMaterials(M_BuildingMesh);
	for (int32 Slot = 0; Slot < M_AuthoredBuildingMaterials.Num() && Slot < BuildingMeshComponent->GetNumMaterials(); ++Slot)
	{
		if (UMaterialInterface* const AuthoredMaterial = M_AuthoredBuildingMaterials[Slot])
		{
			BuildingMeshComponent->SetMaterial(Slot, AuthoredMaterial);
		}
	}
	if (M_SpawnedAttachments.IsEmpty())
	{
		SpawnBuildingAttachments();
	}
	M_VatLoopMeshes.ShowAndRestart(GetWorld());
	CraneRig_ShowAtRest();
	if (GetRunsBlueprintEvents())
	{
		BP_OnFinishedExpansionConstruction();
	}
	// A veteran expansion that was unpacked again: the construction look put the plain materials back.
	if (M_NetCopyShownLevel != INDEX_NONE)
	{
		FRTS_VeterancyCamo::ApplyForLevel(this, M_NetCopyShownLevel);
	}
}

void ABuildingExpansion::NetCopy_ShowLevel(const int32 Level)
{
	if (Level == INDEX_NONE || Level == M_NetCopyShownLevel)
	{
		return;
	}
	M_NetCopyShownLevel = Level;
	// The rank icon and the camo only: a promotion's behaviours are the host's.
	if (IsValid(HealthComponent))
	{
		const EVeterancyIconSet IconSet = IsValid(M_ExperienceComponent)
			                                  ? M_ExperienceComponent->GetVeterancyIconSet()
			                                  : EVeterancyIconSet::EVI_GerVehicles;
		HealthComponent->UpdateRankIcon(Level, IconSet);
	}
	FRTS_VeterancyCamo::ApplyForLevel(this, Level);
}

void ABuildingExpansion::NetCopy_PrepareRemoval()
{
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return;
	}
	DestroyBuildingAttachments();
}
