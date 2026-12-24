// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FTeamChevronPlacements.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "TeamChevronData.h"
#include "TeamChevronSettings.h"

static_assert(FTeamChevronPlacements::FirstPrimitiveDataIndex + FTeamChevronPlacements::PrimitiveDataCount
	<= FCustomPrimitiveData::NumCustomPrimitiveDataFloats, "The chevron placement does not fit in the primitive data.");

namespace TeamChevronPrivate
{
	// Written as the half width when a mesh has no box, see FirstPrimitiveDataIndex.
	constexpr float WidthWithoutBox = 1.f;

	bool GetIsOnVehicleOrTurret(const UPrimitiveComponent& Primitive)
	{
		const AActor* const Owner = Primitive.GetOwner();
		return IsValid(Owner) && (Owner->IsA<ATankMaster>() || Owner->IsA<ACPPTurretsMaster>());
	}

	const UObject* GetMeshAsset(const UPrimitiveComponent& Primitive)
	{
		if (const UStaticMeshComponent* const StaticMesh = Cast<UStaticMeshComponent>(&Primitive))
		{
			return StaticMesh->GetStaticMesh();
		}
		const USkinnedMeshComponent* const SkinnedMesh = Cast<USkinnedMeshComponent>(&Primitive);
		return SkinnedMesh ? SkinnedMesh->GetSkinnedAsset() : nullptr;
	}

	TMap<FSoftObjectPath, FTeamChevronPlacement> LoadPlacements()
	{
		TMap<FSoftObjectPath, FTeamChevronPlacement> Placements;
		const TSoftObjectPtr<UTeamChevronData>& DataAsset = GetDefault<UTeamChevronSettings>()->M_TeamChevronData;
		if (DataAsset.IsNull())
		{
			// Not set up in this project: no chevrons, and nothing went wrong.
			return Placements;
		}
		const UTeamChevronData* const Data = DataAsset.LoadSynchronous();
		if (not IsValid(Data))
		{
			RTSFunctionLibrary::ReportError(TEXT("FTeamChevronPlacements: M_TeamChevronData in the Team Chevron settings "
				"does not load, Soviet vehicles show no team colour."));
			return Placements;
		}
		for (const TPair<TSoftObjectPtr<UObject>, FTeamChevronPlacement>& Entry : Data->GetPlacementPerMesh())
		{
			Placements.Add(Entry.Key.ToSoftObjectPath(), Entry.Value);
		}
		return Placements;
	}
}

const TMap<FSoftObjectPath, FTeamChevronPlacement>& FTeamChevronPlacements::GetPlacements()
{
	// A copy without object references, so nothing has to keep the asset loaded.
	static const TMap<FSoftObjectPath, FTeamChevronPlacement> Placements = TeamChevronPrivate::LoadPlacements();
	return Placements;
}

const FTeamChevronPlacement* FTeamChevronPlacements::FindForPrimitive(const UPrimitiveComponent& Primitive)
{
	if (not TeamChevronPrivate::GetIsOnVehicleOrTurret(Primitive))
	{
		return nullptr;
	}
	const UObject* const MeshAsset = TeamChevronPrivate::GetMeshAsset(Primitive);
	return IsValid(MeshAsset) ? GetPlacements().Find(FSoftObjectPath(MeshAsset)) : nullptr;
}

void FTeamChevronPlacements::WriteToPrimitive(UPrimitiveComponent& Primitive)
{
	const FTeamChevronPlacement* const Placement = FindForPrimitive(Primitive);
	if (Placement == nullptr)
	{
		return;
	}
	const float BoxHalfWidth = Placement->BoxHalfWidth > 0.f
		                           ? Placement->BoxHalfWidth
		                           : TeamChevronPrivate::WidthWithoutBox;
	// The order MF_TeamColor_GuardsChevron reads.
	Primitive.SetCustomPrimitiveDataVector4(FirstPrimitiveDataIndex,
		FVector4(Placement->HullFrontTipX, Placement->HullRearTipX, Placement->CentreY, Placement->HullArm));
	Primitive.SetCustomPrimitiveDataVector4(FirstPrimitiveDataIndex + 4,
		FVector4(Placement->HullMinZ, Placement->TurretTipX, Placement->TurretArm, Placement->TurretTopZ));
	Primitive.SetCustomPrimitiveDataVector4(FirstPrimitiveDataIndex + 8,
		FVector4(Placement->BoxMinX, Placement->BoxMaxX, Placement->BoxMinZ, BoxHalfWidth));
}
