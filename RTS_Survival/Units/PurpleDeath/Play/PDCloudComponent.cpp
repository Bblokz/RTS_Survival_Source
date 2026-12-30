// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCloudComponent.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "RenderUtils.h"

namespace PDCloudStatics
{
	constexpr int32 NumCells = 32;
	// In one frame; a cloud that appears knows its ground after a few.
	constexpr int32 LooksPerFrame = 96;
	constexpr float SpeedGlideSeconds = 0.5f;
	constexpr float HealthGlideSeconds = 0.3f;
	constexpr float DiveSeconds = 1.f;
	// How fast the place it dives to follows a victim that walks.
	constexpr float DiveFollowRate = 4.f;
	constexpr float BurnUpSeconds = 0.2f;
	constexpr float BurnDownSeconds = 0.8f;
	// Losing this much at once is fire or a blast; bullets take less.
	constexpr float BurnFromLoss = 0.01f;
	constexpr float BurnHoldSeconds = 0.35f;
	// Moved further than this in one frame it was put there.
	constexpr double JumpCm = 500.0;
}

UPDCloudComponent::UPDCloudComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Movable);
	UPrimitiveComponent::SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

void UPDCloudComponent::StartCloud(const FPDCloudLook& Look, const int32 Number)
{
	const AActor* const Owner = GetOwner();
	if (bM_HasStarted || not IsValid(Owner))
	{
		return;
	}
	bM_HasStarted = true;
	M_Look = Look;
	M_LastPlace = GetComponentLocation();
	M_Cells.Setup(PDCloudStatics::NumCells, Look.CellCm);
	M_Ground.Setup(*Owner, Look.ClearanceCm, Look.LookRadiusCm);
	SetTranslucentSortPriority(Number);
	if (not FApp::CanEverRender())
	{
		return;
	}
	for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot)
	{
		M_Skins.Add(CreateAndSetMaterialInstanceDynamic(Slot));
	}
	SetNumber(TEXT("Seed"), Number);
	SetNumber(TEXT("DiveRadius"), Look.DiveRadiusCm);
	SetNumber(TEXT("DiveHeight"), Look.DiveHeightCm);
	MakeGroundMap();
}

void UPDCloudComponent::SetNumber(const FName Name, const float Value) const
{
	for (UMaterialInstanceDynamic* const Skin : M_Skins)
	{
		if (IsValid(Skin))
		{
			Skin->SetScalarParameterValue(Name, Value);
		}
	}
}

void UPDCloudComponent::SetHealthShare(const float Share)
{
	if (M_HealthWanted - Share >= PDCloudStatics::BurnFromLoss)
	{
		M_SecondsToBurn = PDCloudStatics::BurnHoldSeconds;
	}
	M_HealthWanted = Share;
}

void UPDCloudComponent::SetVeil(const float Veil)
{
	SetNumber(TEXT("Veil"), Veil);
}

void UPDCloudComponent::UpdateCloud(const float DeltaSeconds)
{
	if (not bM_HasStarted || DeltaSeconds <= 0.f)
	{
		return;
	}
	UpdateSpeed(DeltaSeconds);
	UpdateHealth(DeltaSeconds);
	UpdateDive(DeltaSeconds);
	UpdateGround();
}

void UPDCloudComponent::UpdateSpeed(const float DeltaSeconds)
{
	const FVector Place = GetComponentLocation();
	const FVector Moved = Place - M_LastPlace;
	M_LastPlace = Place;
	const FVector Wanted = Moved.SizeSquared() > FMath::Square(PDCloudStatics::JumpCm) ? M_Speed : Moved / DeltaSeconds;
	M_Speed = FMath::VInterpTo(M_Speed, Wanted, DeltaSeconds, 1.f / PDCloudStatics::SpeedGlideSeconds);
	for (UMaterialInstanceDynamic* const Skin : M_Skins)
	{
		if (IsValid(Skin))
		{
			Skin->SetVectorParameterValue(TEXT("Velocity"), M_Speed);
		}
	}
}

void UPDCloudComponent::UpdateHealth(const float DeltaSeconds)
{
	using namespace PDCloudStatics;
	M_Health = FMath::FInterpTo(M_Health, M_HealthWanted, DeltaSeconds, 1.f / HealthGlideSeconds);
	M_SecondsToBurn -= DeltaSeconds;
	const bool bBurns = M_SecondsToBurn > 0.f;
	M_Burn = FMath::FInterpConstantTo(M_Burn, bBurns ? 1.f : 0.f, DeltaSeconds, 1.f / (bBurns ? BurnUpSeconds : BurnDownSeconds));
	SetNumber(TEXT("Health"), M_Health * M_BodyShare);
	SetNumber(TEXT("Burn"), M_Burn);
}

void UPDCloudComponent::UpdateDive(const float DeltaSeconds)
{
	using namespace PDCloudStatics;
	constexpr double SameVictimCm = 400.0;
	const bool bIsUp = M_Dive <= 0.f;
	if (bIsUp && M_Victim.IsSet())
	{
		M_DiveTarget = M_Victim.GetValue();
	}
	// To another victim it first comes up again.
	const bool bDives = M_Victim.IsSet() && FVector::DistSquared2D(M_Victim.GetValue(), M_DiveTarget) < FMath::Square(SameVictimCm);
	if (bDives)
	{
		M_DiveTarget = FMath::VInterpTo(M_DiveTarget, M_Victim.GetValue(), DeltaSeconds, DiveFollowRate);
	}
	M_Dive = FMath::FInterpConstantTo(M_Dive, bDives ? 1.f : 0.f, DeltaSeconds, 1.f / DiveSeconds);
	for (UMaterialInstanceDynamic* const Skin : M_Skins)
	{
		if (IsValid(Skin))
		{
			Skin->SetVectorParameterValue(TEXT("DiveTarget"), M_DiveTarget);
		}
	}
	SetNumber(TEXT("Dive"), M_Dive);
}

void UPDCloudComponent::UpdateGround()
{
	const AActor* const Owner = GetOwner();
	// What nobody sees needs no ground; the cells it then missed are looked at when it is seen again.
	if (not IsValid(Owner) || Owner->IsHidden() || not M_Cells.MoveTo(FVector2D(GetComponentLocation())))
	{
		return;
	}
	FIntPoint Cell;
	for (int32 Look = 0; Look < PDCloudStatics::LooksPerFrame && M_Cells.TakeUnknown(Cell); ++Look)
	{
		M_Cells.SetHeight(Cell, LookAtCell(Cell));
	}
	SendGroundMap();
	if (not bM_KnowsGround && not M_Cells.GetHasUnknown())
	{
		bM_KnowsGround = true;
		SetNumber(TEXT("GroundKnown"), 1.f);
	}
}

float UPDCloudComponent::LookAtCell(const FIntPoint& Cell) const
{
	// A fog follows the ground from cell to cell, so that a hill is ground and a wall is not. A swarm counts from its own.
	const float Own = GetComponentLocation().Z;
	const float Floor = M_Look.bLiesOverWalls ? Own : M_Cells.FindHeightTowardsMiddle(Cell).Get(Own);
	float Top = Floor;
	(void)M_Ground.Look(FVector(M_Cells.GetPlace(Cell), Floor), Floor, Top);
	return Top;
}

void UPDCloudComponent::MakeGroundMap()
{
	constexpr int32 NumCells = PDCloudStatics::NumCells;
	M_GroundMap = UTexture2D::CreateTransient(NumCells, NumCells, PF_R32_FLOAT);
	if (not IsValid(M_GroundMap))
	{
		return;
	}
	M_GroundMap->SRGB = false;
	M_GroundMap->Filter = TF_Bilinear;
	M_GroundMap->AddressX = TA_Wrap;
	M_GroundMap->AddressY = TA_Wrap;
	M_GroundMap->NeverStream = true;
	M_GroundMap->UpdateResource();
	for (UMaterialInstanceDynamic* const Skin : M_Skins)
	{
		if (IsValid(Skin))
		{
			Skin->SetTextureParameterValue(TEXT("GroundMap"), M_GroundMap);
		}
	}
	SetNumber(TEXT("GroundCells"), NumCells);
	SetNumber(TEXT("GroundCellCm"), M_Cells.GetCellCm());
	SetNumber(TEXT("GroundBase"), 0.f);
	SetNumber(TEXT("GroundRange"), 1.f);
}

void UPDCloudComponent::SendGroundMap() const
{
	if (not IsValid(M_GroundMap) || M_GroundMap->GetResource() == nullptr)
	{
		return;
	}
	// Both live until the render thread has read them.
	constexpr int32 NumCells = PDCloudStatics::NumCells;
	TArray<float>* const Heights = new TArray<float>(M_Cells.GetHeights());
	FUpdateTextureRegion2D* const Region = new FUpdateTextureRegion2D(0, 0, 0, 0, NumCells, NumCells);
	M_GroundMap->UpdateTextureRegions(0, 1, Region, NumCells * sizeof(float), sizeof(float),
	                                  reinterpret_cast<uint8*>(Heights->GetData()),
	                                  [Heights](uint8*, const FUpdateTextureRegion2D* const Regions)
	                                  {
		                                  delete Heights;
		                                  delete Regions;
	                                  });
}
