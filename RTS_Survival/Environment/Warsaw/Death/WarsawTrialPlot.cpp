// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawTrialPlot.h"

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Volume.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/FRTSCrushGate.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace WarsawTrialPlot
{
	// The stakes stand this far outside the field.
	constexpr float StakeGapCm = 70.f;
	constexpr float StakeStepCm = 400.f;
	constexpr float CordLengthCm = 400.f;
	constexpr float MostLeanDegrees = 6.f;
	constexpr float CordMissingChance = 0.12f;
	constexpr float SignGapCm = 190.f;
	// Where along its side the sign stands.
	constexpr float SignShare = 0.28f;
	constexpr float SoilHalfDepthCm = 90.f;
	constexpr float SoilMarginCm = 120.f;
	constexpr float GroundTraceHalfHeight = 3000.f;
	constexpr float FallenHeightCm = 6.f;
	constexpr float FallenCordFlatness = 0.04f;
	constexpr float FootprintPaddingCm = 40.f;
	constexpr float VehicleQueryHalfHeight = 500.f;

	const FName PlotCentre(TEXT("PlotCentre"));
	const FName PlotAxis(TEXT("PlotAxis"));
	const FName PlotSize(TEXT("PlotSize"));

	/** The hull of one vehicle on the ground plane. */
	struct FFootprint
	{
		FVector2D Centre;
		FVector2D AxisX;
		FVector2D HalfSize;

		bool GetHolds(const FVector& Point) const
		{
			const FVector2D Offset = FVector2D(Point) - Centre;
			const FVector2D AxisY(-AxisX.Y, AxisX.X);
			return FMath::Abs(Offset | AxisX) < HalfSize.X && FMath::Abs(Offset | AxisY) < HalfSize.Y;
		}
	};

	FFootprint MakeFootprint(const AActor& Vehicle)
	{
		const UPrimitiveComponent* const Hull = Cast<UPrimitiveComponent>(Vehicle.GetRootComponent());
		if (not IsValid(Hull))
		{
			return {FVector2D(Vehicle.GetActorLocation()), FVector2D(1.f, 0.f), FVector2D(150.f)};
		}
		const FTransform& Place = Hull->GetComponentTransform();
		const FBox Box = Hull->CalcBounds(FTransform::Identity).GetBox();
		const FVector Half = Box.GetExtent() * Place.GetScale3D().GetAbs();
		return {FVector2D(Place.TransformPosition(Box.GetCenter())), FVector2D(Place.GetUnitAxis(EAxis::X)).GetSafeNormal(),
		        FVector2D(Half) + FVector2D(FootprintPaddingCm)};
	}
}

void UWarsawTrialPlot::Build(AActor& Field, const FWarsawPlotLook& Look, const FWarsawPlotShape& Shape)
{
	Clear();
	M_Field = &Field;
	M_Shape = Shape;
	if (Shape.SizeCm.GetMin() <= 0.f || not IsValid(Field.GetRootComponent()))
	{
		return;
	}
	const FRandomStream Random(Shape.Seed);
	M_StakeMeshes = CreateMesh<UInstancedStaticMeshComponent>(Look.StakeMesh);
	M_CordMeshes = CreateMesh<UInstancedStaticMeshComponent>(Look.CordMesh);
	if (IsValid(M_StakeMeshes))
	{
		PlaceStakes(Random);
		PlaceCords(Random);
	}
	PlaceSign(Look);
	if (IsValid(Look.SoilMaterial))
	{
		PlaceSoil(*Look.SoilMaterial);
	}
}

void UWarsawTrialPlot::Clear()
{
	const TArray<USceneComponent*> Parts = {M_StakeMeshes, M_CordMeshes, M_Sign, M_Soil};
	for (USceneComponent* const Part : Parts)
	{
		if (IsValid(Part))
		{
			Part->DestroyComponent();
		}
	}
	M_StakeMeshes = nullptr;
	M_CordMeshes = nullptr;
	M_Sign = nullptr;
	M_Soil = nullptr;
	M_Stakes.Reset();
}

int32 UWarsawTrialPlot::GetNumFallenStakes() const
{
	int32 NumFallen = 0;
	for (const FStake& Stake : M_Stakes)
	{
		NumFallen += Stake.bHasFallen ? 1 : 0;
	}
	return NumFallen;
}

// ---- Build ----

void UWarsawTrialPlot::PlaceStakes(const FRandomStream& Random)
{
	using namespace WarsawTrialPlot;
	const FVector2D Half = M_Shape.SizeCm / 2.f + FVector2D(StakeGapCm);
	const TArray<FVector2D> Corners = {{-Half.X, -Half.Y}, {Half.X, -Half.Y}, {Half.X, Half.Y}, {-Half.X, Half.Y}};
	for (int32 Side = 0; Side < Corners.Num(); ++Side)
	{
		const FVector2D From = Corners[Side];
		const FVector2D To = Corners[(Side + 1) % Corners.Num()];
		const int32 NumSteps = FMath::Max(1, FMath::CeilToInt(FVector2D::Distance(From, To) / StakeStepCm));
		for (int32 Step = 0; Step < NumSteps; ++Step)
		{
			FStake& Stake = M_Stakes.AddDefaulted_GetRef();
			Stake.Foot = FindGround(FMath::Lerp(From, To, static_cast<float>(Step) / NumSteps));
			Stake.Turn = FRotator(Random.FRandRange(-MostLeanDegrees, MostLeanDegrees), Random.FRandRange(0.f, 360.f),
			                      Random.FRandRange(-MostLeanDegrees, MostLeanDegrees));
			M_StakeMeshes->AddInstance(FTransform(Stake.Turn, Stake.Foot), true);
		}
	}
}

void UWarsawTrialPlot::PlaceCords(const FRandomStream& Random)
{
	if (not IsValid(M_CordMeshes))
	{
		return;
	}
	for (int32 Index = 0; Index < M_Stakes.Num(); ++Index)
	{
		if (Random.FRand() < WarsawTrialPlot::CordMissingChance)
		{
			continue;
		}
		FStake& Stake = M_Stakes[Index];
		const FVector Way = M_Stakes[(Index + 1) % M_Stakes.Num()].Foot - Stake.Foot;
		const FVector Scale(Way.Size() / WarsawTrialPlot::CordLengthCm, 1.f, 1.f);
		Stake.CordIndex = M_CordMeshes->AddInstance(FTransform(Way.Rotation(), Stake.Foot, Scale), true);
	}
}

void UWarsawTrialPlot::PlaceSign(const FWarsawPlotLook& Look)
{
	M_Sign = CreateMesh<UStaticMeshComponent>(Look.SignMesh);
	if (not IsValid(M_Sign))
	{
		return;
	}
	// On the side of the field that lies nearest to whoever reads it.
	const FVector ToReader = FRotator(0.f, Look.SignWorldYaw, 0.f).RotateVector(FVector::YAxisVector);
	const FVector LocalReader = M_Field->GetActorTransform().InverseTransformVectorNoScale(ToReader);
	const FVector2D Half = M_Shape.SizeCm / 2.f;
	const bool bIsAlongX = FMath::Abs(LocalReader.Y) > FMath::Abs(LocalReader.X);
	const float Along = FMath::Lerp(-1.f, 1.f, WarsawTrialPlot::SignShare);
	const FVector2D Spot = bIsAlongX
		? FVector2D(Along * Half.X, FMath::Sign(LocalReader.Y) * (Half.Y + WarsawTrialPlot::SignGapCm))
		: FVector2D(FMath::Sign(LocalReader.X) * (Half.X + WarsawTrialPlot::SignGapCm), Along * Half.Y);
	M_Sign->SetWorldLocationAndRotation(FindGround(Spot), FRotator(0.f, Look.SignWorldYaw, 0.f));
}

void UWarsawTrialPlot::PlaceSoil(UMaterialInterface& Material)
{
	using namespace WarsawTrialPlot;
	const FVector2D Half = M_Shape.SizeCm / 2.f;
	const FVector Centre = FindGround(FVector2D::ZeroVector);
	const FVector AxisX = M_Field->GetActorForwardVector();
	UMaterialInstanceDynamic* const Soil = UMaterialInstanceDynamic::Create(&Material, this);
	Soil->SetVectorParameterValue(PlotCentre, FLinearColor(Centre.X, Centre.Y, Centre.Z, 0.f));
	Soil->SetVectorParameterValue(PlotAxis, FLinearColor(AxisX.X, AxisX.Y, 0.f, 0.f));
	// The first row of plants stands half a row inside the edge.
	Soil->SetVectorParameterValue(PlotSize, FLinearColor(Half.X, Half.Y, M_Shape.RowSpacing, M_Shape.RowSpacing / 2.f - Half.Y));

	M_Soil = NewObject<UDecalComponent>(M_Field.Get(), NAME_None, RF_Transient);
	M_Soil->SetMobility(EComponentMobility::Movable);
	M_Soil->SetupAttachment(M_Field->GetRootComponent());
	M_Soil->DecalSize = FVector(SoilHalfDepthCm, Half.Y + SoilMarginCm, Half.X + SoilMarginCm);
	M_Soil->SetDecalMaterial(Soil);
	M_Soil->RegisterComponent();
	M_Soil->SetWorldLocationAndRotation(Centre, M_Field->GetActorQuat() * FRotator(-90.f, 0.f, 0.f).Quaternion());
}

template <typename TMeshComponent>
TMeshComponent* UWarsawTrialPlot::CreateMesh(UStaticMesh* Mesh) const
{
	if (not IsValid(Mesh))
	{
		return nullptr;
	}
	TMeshComponent* const Part = NewObject<TMeshComponent>(M_Field.Get(), NAME_None, RF_Transient);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetupAttachment(M_Field->GetRootComponent());
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetGenerateOverlapEvents(false);
	Part->bReceivesDecals = false;
	Part->RegisterComponent();
	return Part;
}

FVector UWarsawTrialPlot::FindGround(const FVector2D& LocalPoint) const
{
	const FTransform& Place = M_Field->GetActorTransform();
	const FVector Up(0.f, 0.f, WarsawTrialPlot::GroundTraceHalfHeight);
	const FVector Middle = Place.TransformPosition(FVector(LocalPoint, 0.f));
	const UWorld* const World = M_Field->GetWorld();
	if (not IsValid(World))
	{
		return Middle;
	}
	TArray<FHitResult> Hits;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(WarsawPlotGround), false, M_Field.Get());
	World->LineTraceMultiByObjectType(Hits, Middle + Up, Middle - Up, FCollisionObjectQueryParams(ECC_WorldStatic), Query);
	const FHitResult* const Ground = Hits.FindByPredicate([](const FHitResult& Hit)
	{
		return not IsValid(Hit.GetActor()) || not Hit.GetActor()->IsA<AVolume>();
	});
	return Ground ? FVector(Ground->ImpactPoint) : Middle;
}

// ---- Pushed over ----

void UWarsawTrialPlot::PushOverUnderVehicles()
{
	using namespace WarsawTrialPlot;
	if (not M_Field.IsValid() || not IsValid(M_Field->GetWorld()) || M_Stakes.IsEmpty())
	{
		return;
	}
	FCollisionObjectQueryParams Vehicles;
	Vehicles.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	Vehicles.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	const FVector Half(M_Shape.SizeCm / 2.f + FVector2D(SignGapCm), VehicleQueryHalfHeight);
	TArray<FOverlapResult> Overlaps;
	M_Field->GetWorld()->OverlapMultiByObjectType(Overlaps, M_Field->GetActorLocation(), M_Field->GetActorQuat(), Vehicles,
	                                              FCollisionShape::MakeBox(Half));
	TSet<const AActor*> Known;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const AActor* const Vehicle = Overlap.GetActor();
		if (not IsValid(Vehicle) || Known.Contains(Vehicle) || not FRTSCrushGate::GetPassesCrushGate(Vehicle, M_Shape.CrushType))
		{
			continue;
		}
		Known.Add(Vehicle);
		const FFootprint Footprint = MakeFootprint(*Vehicle);
		for (int32 Index = 0; Index < M_Stakes.Num(); ++Index)
		{
			if (Footprint.GetHolds(M_Stakes[Index].Foot))
			{
				PushOver(Index, FVector(Footprint.AxisX, 0.f));
			}
		}
	}
}

void UWarsawTrialPlot::PushOver(const int32 StakeIndex, const FVector& Heading)
{
	if (not M_Stakes.IsValidIndex(StakeIndex) || M_Stakes[StakeIndex].bHasFallen)
	{
		return;
	}
	FStake& Stake = M_Stakes[StakeIndex];
	Stake.bHasFallen = true;
	// Its top points where the vehicle went.
	const FQuat Lying = FRotationMatrix::MakeFromZ(Heading).ToQuat();
	const FVector Place = Stake.Foot + FVector(0.f, 0.f, WarsawTrialPlot::FallenHeightCm);
	M_StakeMeshes->UpdateInstanceTransform(StakeIndex, FTransform(Lying, Place), true, true, true);
	DropCord(StakeIndex);
	DropCord((StakeIndex + M_Stakes.Num() - 1) % M_Stakes.Num());
}

void UWarsawTrialPlot::DropCord(const int32 StakeIndex)
{
	FStake& Stake = M_Stakes[StakeIndex];
	if (Stake.CordIndex == INDEX_NONE)
	{
		return;
	}
	FTransform Cord;
	M_CordMeshes->GetInstanceTransform(Stake.CordIndex, Cord, true);
	// Flat on the ground.
	Cord.SetScale3D(FVector(Cord.GetScale3D().X, 1.f, WarsawTrialPlot::FallenCordFlatness));
	Cord.AddToTranslation(FVector(0.f, 0.f, 1.f));
	M_CordMeshes->UpdateInstanceTransform(Stake.CordIndex, Cord, true, true, true);
	Stake.CordIndex = INDEX_NONE;
}
