// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltPieceSet.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace ForgeMeltPieceSetPrivate
{
	/** @return A box that is centred across the channel. */
	FBox MakeBox(const double FromX, const double ToX, const double Width, const double Bottom, const double Top)
	{
		return FBox(FVector(FromX, -Width * 0.5, Bottom), FVector(ToX, Width * 0.5, Top));
	}

	FBox MakeCentredBox(const double Length, const double Width, const double Bottom, const double Top)
	{
		return MakeBox(-Length * 0.5, Length * 0.5, Width, Bottom, Top);
	}
}

UForgeMeltPieceSet::UForgeMeltPieceSet()
{
	// Every slot is there from the start, so that the asset shows what can be filled in.
	for (int32 PieceIndex = 0; PieceIndex < ForgeMeltKit::PieceTypeCount; ++PieceIndex)
	{
		M_Meshes.Add(static_cast<EForgeMeltPieceType>(PieceIndex), nullptr);
	}
}

UStaticMesh* UForgeMeltPieceSet::GetMesh(const EForgeMeltPieceType PieceType) const
{
	const TObjectPtr<UStaticMesh>* Mesh = M_Meshes.Find(PieceType);
	return Mesh == nullptr ? nullptr : Mesh->Get();
}

UMaterialInterface* UForgeMeltPieceSet::GetPreviewMaterial(const EForgeMeltLook Look) const
{
	switch (Look)
	{
	case EForgeMeltLook::Planned:
		return M_PlannedMaterial;
	case EForgeMeltLook::Refused:
		return M_RefusedMaterial;
	default:
		return nullptr;
	}
}

FBox UForgeMeltPieceSet::GetPieceBounds(const EForgeMeltPieceType PieceType)
{
	using namespace ForgeMeltPieceSetPrivate;
	switch (PieceType)
	{
	case EForgeMeltPieceType::Trough_400:
		return MakeBox(0.0, 400.0, 540.0, -120.0, 30.0);
	case EForgeMeltPieceType::TroughRaised_400:
		return MakeBox(0.0, 400.0, 500.0, -70.0, 30.0);
	case EForgeMeltPieceType::Melt_400:
		return MakeBox(0.0, 400.0, 344.0, 32.0, 42.0);
	case EForgeMeltPieceType::TroughJoint:
		return MakeCentredBox(40.0, 532.0, 2.0, 36.0);
	case EForgeMeltPieceType::TroughEnd:
		return MakeBox(0.0, 80.0, 540.0, -120.0, 72.0);
	case EForgeMeltPieceType::TroughCutEnd_A:
	case EForgeMeltPieceType::TroughCutEnd_B:
		return MakeBox(0.0, 150.0, 540.0, -120.0, 30.0);
	case EForgeMeltPieceType::TroughDebris_A:
	case EForgeMeltPieceType::TroughDebris_B:
		return MakeCentredBox(500.0, 500.0, -60.0, 40.0);
	case EForgeMeltPieceType::PierHead:
		return MakeCentredBox(135.0, 488.0, -130.0, -70.0);
	case EForgeMeltPieceType::PierShaft_400:
		return MakeCentredBox(106.0, 206.0, -400.0, 0.0);
	case EForgeMeltPieceType::PierFoot:
		return MakeCentredBox(256.0, 356.0, -80.0, 40.0);
	case EForgeMeltPieceType::PoolBase:
		return MakeCentredBox(600.0, 600.0, -120.0, 8.0);
	case EForgeMeltPieceType::PoolRim_15:
		return MakeBox(300.0, 360.0, 92.0, -8.0, 70.0);
	case EForgeMeltPieceType::PoolMouth:
		return MakeBox(280.0, 360.0, 440.0, -120.0, 30.0);
	case EForgeMeltPieceType::PoolMelt:
		return MakeCentredBox(500.0, 500.0, 32.0, 42.0);
	case EForgeMeltPieceType::PoolPier:
		return MakeCentredBox(460.0, 460.0, -520.0, -120.0);
	case EForgeMeltPieceType::GateFrame:
		return MakeCentredBox(90.0, 600.0, 280.0, 326.0);
	case EForgeMeltPieceType::GateLeaf:
		return MakeCentredBox(24.0, 340.0, 9.0, 160.0);
	case EForgeMeltPieceType::FoundryTap:
		return MakeBox(-500.0, 0.0, 540.0, -120.0, 200.0);
	case EForgeMeltPieceType::MouldInlet:
		return MakeBox(0.0, 260.0, 540.0, -120.0, 40.0);
	case EForgeMeltPieceType::Lid_400:
		return MakeBox(0.0, 400.0, 1040.0, 60.0, 74.0);
	case EForgeMeltPieceType::LidEnd:
		return MakeBox(0.0, 50.0, 520.0, -40.0, 72.0);
	case EForgeMeltPieceType::StairBase_280:
		return MakeCentredBox(276.0, 620.0, -400.0, -78.0);
	case EForgeMeltPieceType::StairBasin:
		return MakeBox(-250.0, 0.0, 500.0, -80.0, -20.0);
	case EForgeMeltPieceType::StairBasinMelt:
		return MakeBox(-232.0, -36.0, 370.0, -24.0, -14.0);
	case EForgeMeltPieceType::StairRam:
		return MakeCentredBox(26.0, 492.0, 0.0, 100.0);
	case EForgeMeltPieceType::StairPour:
		return MakeBox(0.0, 60.0, 216.0, -100.0, 0.0);
	case EForgeMeltPieceType::StairPipe_280:
		return FBox(FVector(-140.0, 326.0, 24.0), FVector(140.0, 366.0, 44.0));
	case EForgeMeltPieceType::StairFoot:
		return MakeBox(0.0, 120.0, 620.0, -400.0, 40.0);
	case EForgeMeltPieceType::StairHead:
		return MakeBox(0.0, 160.0, 620.0, -400.0, 40.0);
	case EForgeMeltPieceType::StairPump:
		return MakeCentredBox(460.0, 292.0, -140.0, 344.0);
	case EForgeMeltPieceType::StairBaseBroken:
		return MakeCentredBox(276.0, 620.0, -400.0, -100.0);
	case EForgeMeltPieceType::StairBasinBroken:
		return MakeCentredBox(250.0, 490.0, -100.0, -30.0);
	case EForgeMeltPieceType::StairPumpBroken:
		return MakeCentredBox(460.0, 292.0, -140.0, 150.0);
	}
	return MakeCentredBox(100.0, 100.0, 0.0, 100.0);
}
