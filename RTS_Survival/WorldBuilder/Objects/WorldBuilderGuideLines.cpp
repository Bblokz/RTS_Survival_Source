// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderGuideLines.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderGuideLinesPrivate
{
	const TCHAR* const LineMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const LineMaterialPath = TEXT("/Game/RTS_Survival/WorldBuilder/Materials/M_WB_Guide.M_WB_Guide");
	constexpr double LineMeshSize = 100.0;
	constexpr double LineLiftCm = 25.0;
	constexpr int32 ColorFloats = 3;
	constexpr int32 MinRingSegments = 32;
	constexpr int32 MaxRingSegments = 160;
	constexpr double SegmentCm = 200.0;
	// Lines have the width they are given up to this distance from the camera.
	constexpr double FullWidthDistanceCm = 5000.0;

	FVector GetGroundPoint(const UWorldBuilderTerrain& Terrain, const FVector2D& Position)
	{
		FVector Point(Position, 0.0);
		Point.Z = Terrain.GetGroundZ(Point) + LineLiftCm;
		return Point;
	}
}

UWorldBuilderGuideLines::UWorldBuilderGuideLines()
{
	SetMobility(EComponentMobility::Movable);
	UPrimitiveComponent::SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	CastShadow = false;
	NumCustomDataFloats = WorldBuilderGuideLinesPrivate::ColorFloats;
}

void UWorldBuilderGuideLines::LoadLook()
{
	using namespace WorldBuilderGuideLinesPrivate;
	SetStaticMesh(LoadObject<UStaticMesh>(nullptr, LineMeshPath));
	SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, LineMaterialPath));
}

void UWorldBuilderGuideLines::ClearLines()
{
	M_LineTransforms.Reset();
	M_LineColors.Reset();
}

void UWorldBuilderGuideLines::AddLine(const FVector& Start, const FVector& End, const FLinearColor& Color, const float WidthCm)
{
	const FVector Along = End - Start;
	const double Length = Along.Size();
	if (Length < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector Scale = FVector(Length, WidthCm, WidthCm) / WorldBuilderGuideLinesPrivate::LineMeshSize;
	M_LineTransforms.Emplace(Along.ToOrientationQuat(), (Start + End) * 0.5, Scale);
	M_LineColors.Add(Color);
}

void UWorldBuilderGuideLines::AddGroundPath(const UWorldBuilderTerrain& Terrain, const TArray<FVector2D>& Points,
                                            const FLinearColor& Color, const float WidthCm)
{
	using namespace WorldBuilderGuideLinesPrivate;
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		const FVector2D& From = Points[Index - 1];
		const FVector2D& To = Points[Index];
		const int32 Pieces = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / SegmentCm));
		FVector Previous = GetGroundPoint(Terrain, From);
		for (int32 Piece = 1; Piece <= Pieces; ++Piece)
		{
			const FVector Next = GetGroundPoint(Terrain, FMath::Lerp(From, To, static_cast<double>(Piece) / Pieces));
			AddLine(Previous, Next, Color, WidthCm);
			Previous = Next;
		}
	}
}

void UWorldBuilderGuideLines::AddGroundRing(const UWorldBuilderTerrain& Terrain, const FVector2D& Center, const double RadiusCm,
                                            const FLinearColor& Color, const float WidthCm)
{
	using namespace WorldBuilderGuideLinesPrivate;
	const int32 Segments = FMath::Clamp(FMath::CeilToInt32(UE_DOUBLE_TWO_PI * RadiusCm / SegmentCm), MinRingSegments,
	                                    MaxRingSegments);
	FVector Previous = GetGroundPoint(Terrain, Center + FVector2D(RadiusCm, 0.0));
	for (int32 Segment = 1; Segment <= Segments; ++Segment)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Segment / Segments;
		const FVector Next = GetGroundPoint(Terrain, Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * RadiusCm);
		AddLine(Previous, Next, Color, WidthCm);
		Previous = Next;
	}
}

void UWorldBuilderGuideLines::AddRegion(const UWorldBuilderTerrain& Terrain, const FWorldBuilderPoint& Region,
                                        const FLinearColor& Color, const float WidthCm)
{
	const FVector2D& Center = Region.Position;
	const FVector2D& Half = Region.HalfSize;
	switch (Region.Shape)
	{
	case EWorldBuilderRegionShape::Circle:
		AddGroundRing(Terrain, Center, Half.X, Color, WidthCm);
		break;
	case EWorldBuilderRegionShape::Box:
		AddGroundPath(Terrain, {Center + Half, Center + FVector2D(Half.X, -Half.Y), Center - Half,
			              Center + FVector2D(-Half.X, Half.Y), Center + Half}, Color, WidthCm);
		break;
	default:
		break;
	}
}

void UWorldBuilderGuideLines::WidenFarLines()
{
	const APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return;
	}
	const FVector Eye = Controller->PlayerCameraManager->GetCameraLocation();
	for (FTransform& Line : M_LineTransforms)
	{
		const double Distance = FVector::Dist(Eye, Line.GetLocation());
		const double Widening = FMath::Max(1.0, Distance / WorldBuilderGuideLinesPrivate::FullWidthDistanceCm);
		Line.SetScale3D(Line.GetScale3D() * FVector(1.0, Widening, Widening));
	}
}

void UWorldBuilderGuideLines::FlushLines(const bool bWidensFarLines)
{
	using namespace WorldBuilderGuideLinesPrivate;
	ClearInstances();
	if (M_LineTransforms.IsEmpty())
	{
		return;
	}
	if (bWidensFarLines)
	{
		WidenFarLines();
	}
	constexpr bool bReturnIndices = false;
	constexpr bool bWorldSpace = true;
	AddInstances(M_LineTransforms, bReturnIndices, bWorldSpace);
	for (int32 Index = 0; Index < M_LineColors.Num(); ++Index)
	{
		const FLinearColor& Color = M_LineColors[Index];
		const float Data[ColorFloats] = {Color.R, Color.G, Color.B};
		SetCustomData(Index, MakeArrayView(Data, ColorFloats));
	}
	MarkRenderStateDirty();
}
