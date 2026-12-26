// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPieceSet.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ShieldRailPlateMesh.h"

namespace ShieldRailPieceSetPrivate
{
	/** @return A box that is centred across the track. */
	FBox MakeBox(const double FromX, const double ToX, const double Width, const double Bottom, const double Top)
	{
		return FBox(FVector(FromX, -Width * 0.5, Bottom), FVector(ToX, Width * 0.5, Top));
	}

	FBox MakeCentredBox(const double Length, const double Width, const double Bottom, const double Top)
	{
		return MakeBox(-Length * 0.5, Length * 0.5, Width, Bottom, Top);
	}

	bool GetIsBed(const EShieldRailPieceType PieceType)
	{
		switch (PieceType)
		{
		case EShieldRailPieceType::Bed_400:
		case EShieldRailPieceType::BedEnd:
		case EShieldRailPieceType::BedPaved_400:
		case EShieldRailPieceType::BedPavedEnd:
		case EShieldRailPieceType::BedSlab_400:
		case EShieldRailPieceType::PlatformEntry:
		case EShieldRailPieceType::Embankment_400:
		case EShieldRailPieceType::EmbankmentWall_400:
			return true;
		default:
			return false;
		}
	}
}

UShieldRailPieceSet::UShieldRailPieceSet()
{
	// Every slot is there from the start, so that the asset shows what can be filled in.
	for (uint8 PieceIndex = 0; PieceIndex <= static_cast<uint8>(EShieldRailPieceType::Signal); ++PieceIndex)
	{
		M_Meshes.Add(static_cast<EShieldRailPieceType>(PieceIndex), nullptr);
	}
}

UStaticMesh* UShieldRailPieceSet::GetMesh(const EShieldRailPieceType PieceType) const
{
	const TObjectPtr<UStaticMesh>* Mesh = M_Meshes.Find(PieceType);
	return Mesh == nullptr ? nullptr : Mesh->Get();
}

UMaterialInterface* UShieldRailPieceSet::GetPreviewMaterial(
	const EShieldRailPieceType PieceType, const EShieldRailLook Look) const
{
	const bool bIsBed = ShieldRailPieceSetPrivate::GetIsBed(PieceType);
	switch (Look)
	{
	case EShieldRailLook::Planned:
		return bIsBed ? M_PlannedBedMaterial : M_PlannedTrackMaterial;
	case EShieldRailLook::Cut:
	case EShieldRailLook::Refused:
		return bIsBed ? M_RefusedBedMaterial : M_RefusedTrackMaterial;
	default:
		return nullptr;
	}
}

UMaterialInterface* UShieldRailPieceSet::GetPlateMaterial(const EShieldRailPlateSurface Surface) const
{
	switch (Surface)
	{
	case EShieldRailPlateSurface::Top:
		return M_PlateTopMaterial;
	case EShieldRailPlateSurface::Kerb:
		return M_PlateKerbMaterial;
	case EShieldRailPlateSurface::Side:
		return M_PlateSideMaterial;
	default:
		return nullptr;
	}
}

FBox UShieldRailPieceSet::GetPieceBounds(const EShieldRailPieceType PieceType)
{
	using namespace ShieldRailPieceSetPrivate;
	switch (PieceType)
	{
	case EShieldRailPieceType::Bed_400:
		return MakeBox(0.0, 400.0, 680.0, 0.0, 10.0);
	case EShieldRailPieceType::BedEnd:
		return MakeBox(0.0, 260.0, 680.0, 0.0, 10.0);
	case EShieldRailPieceType::BedPavedEnd:
		return MakeBox(0.0, 200.0, 680.0, 0.0, 20.0);
	case EShieldRailPieceType::BedPaved_400:
		return MakeBox(0.0, 400.0, 680.0, 0.0, 36.0);
	case EShieldRailPieceType::BedSlab_400:
		return MakeBox(0.0, 400.0, 636.0, 0.0, 10.0);
	case EShieldRailPieceType::PlatformEntry:
		return MakeBox(-200.0, 72.0, 724.0, -10.0, 22.0);
	case EShieldRailPieceType::Embankment_400:
		return MakeBox(0.0, 400.0, 980.0, 0.0, 100.0);
	case EShieldRailPieceType::EmbankmentWall_400:
		return MakeBox(0.0, 400.0, 748.0, 0.0, 100.0);
	case EShieldRailPieceType::RailPair_400:
	case EShieldRailPieceType::RailSingle_400:
		return MakeBox(0.0, 400.0, 26.0, 18.0, 40.0);
	case EShieldRailPieceType::Sleeper_460_A:
	case EShieldRailPieceType::Sleeper_460_B:
	case EShieldRailPieceType::Sleeper_460_C:
		return MakeCentredBox(66.0, 460.0, 0.0, 18.0);
	case EShieldRailPieceType::Sleeper_560:
		return MakeCentredBox(66.0, 560.0, 0.0, 18.0);
	case EShieldRailPieceType::Sleeper_660:
		return MakeCentredBox(66.0, 660.0, 0.0, 18.0);
	case EShieldRailPieceType::Sleeper_760:
		return MakeCentredBox(66.0, 760.0, 0.0, 18.0);
	case EShieldRailPieceType::Sleeper_860:
		return MakeCentredBox(66.0, 860.0, 0.0, 18.0);
	case EShieldRailPieceType::TiePlate:
		return MakeCentredBox(36.0, 60.0, 18.0, 24.0);
	case EShieldRailPieceType::JointBar:
		return MakeCentredBox(96.0, 39.0, 22.0, 34.0);
	case EShieldRailPieceType::Frog:
		return MakeCentredBox(80.0, 92.0, 6.0, 42.0);
	case EShieldRailPieceType::Frog_45:
		return MakeCentredBox(114.0, 84.0, 6.0, 42.0);
	case EShieldRailPieceType::Frog_30:
		return MakeCentredBox(164.0, 74.0, 6.0, 42.0);
	case EShieldRailPieceType::Frog_20:
		return MakeCentredBox(226.0, 68.0, 6.0, 42.0);
	case EShieldRailPieceType::GuardRail_300:
		return FBox(FVector(-150.0, 22.0, 17.0), FVector(150.0, 40.0, 42.0));
	case EShieldRailPieceType::SwitchStand:
		return FBox(FVector(-30.0, 440.0, 0.0), FVector(30.0, 500.0, 200.0));
	case EShieldRailPieceType::BufferStop:
		return MakeBox(0.0, 200.0, 470.0, 0.0, 127.0);
	case EShieldRailPieceType::CutEnd_A:
	case EShieldRailPieceType::CutEnd_B:
		return MakeBox(0.0, 230.0, 680.0, 0.0, 12.0);
	case EShieldRailPieceType::CutDebris_A:
	case EShieldRailPieceType::CutDebris_B:
		return MakeCentredBox(500.0, 570.0, 0.0, 14.0);
	case EShieldRailPieceType::Signal:
		return MakeCentredBox(60.0, 60.0, 0.0, 324.0);
	}
	return MakeCentredBox(100.0, 100.0, 0.0, 100.0);
}
