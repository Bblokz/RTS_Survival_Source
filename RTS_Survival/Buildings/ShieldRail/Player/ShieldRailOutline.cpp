// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailOutline.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPieceSet.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "UObject/ConstructorHelpers.h"

namespace ShieldRailOutlinePrivate
{
	constexpr double BarWidth = 45.0;
	constexpr double BarHeight = 12.0;
	constexpr double HeightOverGround = 30.0;
	// Short bars follow the ground.
	constexpr double BarLength = 400.0;
	constexpr double CubeSize = 100.0;
}

AShieldRailOutline::AShieldRailOutline()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Bars = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bars"));
	SetRootComponent(M_Bars);
	M_Bars->SetMobility(EComponentMobility::Movable);
	M_Bars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Bars->SetCanEverAffectNavigation(false);
	M_Bars->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	M_Bars->SetStaticMesh(Cube.Object);
}

void AShieldRailOutline::ShowPlate(const AShieldRailBase& Base, const FShieldRailRegion& Region)
{
	TArray<FVector2D> Points = Region.GetOutline().Corners;
	if (Points.IsEmpty())
	{
		return;
	}
	const FVector2D First = Points[0];
	Points.Add(First);
	ShowLine(Base, Points);
}

void AShieldRailOutline::ShowTrack(
	const AShieldRailBase& Base, const FShieldRailTrackPlan& Plan, const TArray<FVector2D>& Points)
{
	const double Length = Plan.Curve.GetLength();
	if (Length <= 0.0)
	{
		ShowLine(Base, Points);
		return;
	}
	const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / ShieldRailOutlinePrivate::BarLength));
	TArray<FVector2D> Line;
	for (int32 Step = 0; Step <= StepCount; ++Step)
	{
		Line.Add(Plan.Curve.GetPoint(Length * Step / StepCount));
	}
	ShowLine(Base, Line);
}

void AShieldRailOutline::Clear() const
{
	M_Bars->ClearInstances();
}

void AShieldRailOutline::ShowLine(const AShieldRailBase& Base, const TArray<FVector2D>& Points) const
{
	using namespace ShieldRailOutlinePrivate;
	Clear();
	if (const UShieldRailPieceSet* Pieces = GetDefault<UShieldRailSettings>()->PieceSet.LoadSynchronous())
	{
		M_Bars->SetMaterial(0, Pieces->GetPreviewMaterial(EShieldRailPieceType::RailPair_400, EShieldRailLook::Refused));
	}
	const auto GetLocation = [&Base](const FVector2D& Point)
	{
		return FVector(Point, Base.GetGroundHeight(Point) + HeightOverGround);
	};
	for (int32 PointIndex = 1; PointIndex < Points.Num(); ++PointIndex)
	{
		const FVector2D From = Points[PointIndex - 1];
		const FVector2D To = Points[PointIndex];
		const int32 BarCount = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / BarLength));
		for (int32 Bar = 0; Bar < BarCount; ++Bar)
		{
			AddBar(GetLocation(FMath::Lerp(From, To, static_cast<double>(Bar) / BarCount)),
			       GetLocation(FMath::Lerp(From, To, static_cast<double>(Bar + 1) / BarCount)));
		}
	}
}

void AShieldRailOutline::AddBar(const FVector& From, const FVector& To) const
{
	using namespace ShieldRailOutlinePrivate;
	const FVector Way = To - From;
	// A little longer than the gap, so that bends stay closed.
	const FVector Scale((Way.Size() + BarWidth) / CubeSize, BarWidth / CubeSize, BarHeight / CubeSize);
	constexpr bool bIsWorldSpace = true;
	M_Bars->AddInstance(FTransform(Way.Rotation(), (From + To) * 0.5, Scale), bIsWorldSpace);
}
