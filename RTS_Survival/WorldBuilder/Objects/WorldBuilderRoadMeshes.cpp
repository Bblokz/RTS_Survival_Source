// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRoadMeshes.h"

#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderRoadMeshesPrivate
{
	// As far apart as the vertices of the ground, so a ribbon bends where the ground does.
	constexpr double VertexStepCm = 100.0;
	constexpr int32 MaxRows = 6000;
	// Above the ground, or the ground between two vertices would come through.
	constexpr float LiftCm = 16.f;
	// Between two roads where they cross; less when many lie on each other, so none floats visibly.
	constexpr float LevelLiftCm = 3.f;
	constexpr float MaxLevelsLiftCm = 21.f;
	// The unpaved roads have see-through edges; they are drawn before all other see-through things, such as local fog.
	constexpr int32 LowestSortPriority = -1000;

	/** @return The level of each road: streets lie on dirt paths and later roads on earlier ones, where they can meet. */
	TArray<int32> GetLevels(const TArray<FWorldBuilderRoad>& Roads)
	{
		TArray<int32> Order;
		TArray<FBox2D> Areas;
		for (const FWorldBuilderRoad& Road : Roads)
		{
			Order.Add(Order.Num());
			// The smooth line leaves the box of its points a little, so the whole width is added.
			Areas.Add(FBox2D(Road.Points).ExpandBy(Road.WidthCm));
		}
		Order.StableSort([&Roads](const int32 One, const int32 Other) { return Roads[One].Kind > Roads[Other].Kind; });
		TArray<int32> Levels;
		Levels.Init(0, Roads.Num());
		for (int32 Place = 1; Place < Order.Num(); ++Place)
		{
			int32& Level = Levels[Order[Place]];
			for (int32 Below = 0; Below < Place; ++Below)
			{
				const bool bCanMeet = Areas[Order[Place]].Intersect(Areas[Order[Below]]);
				Level = bCanMeet ? FMath::Max(Level, Levels[Order[Below]] + 1) : Level;
			}
		}
		return Levels;
	}

	struct FRibbon
	{
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FProcMeshTangent> Tangents;
	};

	/** The shape of a ribbon in rows and columns of vertices. */
	struct FRibbonLayout
	{
		FRibbonLayout(const FWorldBuilderRoad& Road, const double RoadLength)
			: Length(RoadLength)
			, RepeatLength(Road.WidthCm * WorldBuilderRoads::GetRepeatInWidths(Road.Kind))
			, Columns(FMath::CeilToInt32(Road.WidthCm / VertexStepCm) + 1)
		{
			const double Wanted = FMath::Max(VertexStepCm, RoadLength / MaxRows);
			RowsPerRepeat = FMath::Max(1, FMath::CeilToInt32(RepeatLength / Wanted));
		}

		double Length;
		double RepeatLength;
		int32 Columns;
		int32 RowsPerRepeat = 1;
	};

	FVector GetGroundNormal(const UWorldBuilderTerrain& Terrain, const FVector2D& Place)
	{
		constexpr double Reach = VertexStepCm;
		const auto GetZ = [&](const double X, const double Y)
		{
			return static_cast<double>(Terrain.GetGroundZ(FVector(Place.X + X, Place.Y + Y, 0.0)));
		};
		return FVector(GetZ(-Reach, 0.0) - GetZ(Reach, 0.0), GetZ(0.0, -Reach) - GetZ(0.0, Reach), Reach * 2.0).GetSafeNormal();
	}

	void AddRow(FRibbon& Ribbon, const FRibbonLayout& Layout, const FWorldBuilderRoad& Road, const FWorldBuilderRoadCurve& Curve,
	            const UWorldBuilderTerrain& Terrain, const double Distance, const double Repeated, const double Lift)
	{
		const FVector2D Middle = Curve.GetPosition(Distance);
		const FVector2D Forward = Curve.GetDirection(Distance);
		const FVector2D Right(-Forward.Y, Forward.X);
		for (int32 Column = 0; Column < Layout.Columns; ++Column)
		{
			const double Across = static_cast<double>(Column) / (Layout.Columns - 1);
			const FVector2D Place = Middle + Right * ((Across - 0.5) * Road.WidthCm);
			const FVector Normal = GetGroundNormal(Terrain, Place);
			Ribbon.Vertices.Add(FVector(Place, Terrain.GetGroundZ(FVector(Place, 0.0)) + Lift));
			Ribbon.Normals.Add(Normal);
			Ribbon.UVs.Add(FVector2D(Across, Repeated));
			// The picture runs forward along the road, so its second axis is the flipped one.
			constexpr bool bFlipsTangentY = true;
			Ribbon.Tangents.Add(FProcMeshTangent(FVector::VectorPlaneProject(FVector(Right, 0.0), Normal).GetSafeNormal(),
			                                     bFlipsTangentY));
		}
	}

	void AddTriangles(FRibbon& Ribbon, const int32 Columns)
	{
		const int32 NewRow = Ribbon.Vertices.Num() - Columns;
		const int32 OldRow = NewRow - Columns;
		for (int32 Column = 0; Column < Columns - 1; ++Column)
		{
			const int32 A = OldRow + Column;
			const int32 B = NewRow + Column;
			Ribbon.Triangles.Append({A, A + 1, B, A + 1, B + 1, B});
		}
	}

	FRibbon MakeRibbon(const FWorldBuilderRoad& Road, const UWorldBuilderTerrain& Terrain, const double Lift)
	{
		const FWorldBuilderRoadCurve Curve(Road.Points);
		const FRibbonLayout Layout(Road, Curve.GetLength());
		FRibbon Ribbon;
		// Every repeat of the picture has rows of its own and counts from 0: the engine keeps these numbers in half
		// precision, which is not enough for a long road.
		for (double Start = 0.0; Start < Layout.Length; Start += Layout.RepeatLength)
		{
			AddRow(Ribbon, Layout, Road, Curve, Terrain, Start, 0.0, Lift);
			for (int32 Row = 1; Row <= Layout.RowsPerRepeat; ++Row)
			{
				const double Wanted = static_cast<double>(Row) / Layout.RowsPerRepeat;
				const double Repeated = FMath::Min(Wanted, (Layout.Length - Start) / Layout.RepeatLength);
				AddRow(Ribbon, Layout, Road, Curve, Terrain, Start + Repeated * Layout.RepeatLength, Repeated, Lift);
				AddTriangles(Ribbon, Layout.Columns);
				if (Repeated < Wanted)
				{
					break;
				}
			}
		}
		return Ribbon;
	}
}

AWorldBuilderRoadMeshes::AWorldBuilderRoadMeshes()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AWorldBuilderRoadMeshes::Init(const UWorldBuilderTerrain& Terrain)
{
	M_Terrain = &Terrain;
}

bool AWorldBuilderRoadMeshes::GetIsValidTerrain() const
{
	if (IsValid(M_Terrain))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Terrain"), TEXT("GetIsValidTerrain"), this);
	return false;
}

UMaterialInterface* AWorldBuilderRoadMeshes::LoadLook(const EWorldBuilderRoadKind Kind) const
{
	static const TCHAR* const Names[] = {
		TEXT("Road/MI_GroundPath_Road"), TEXT("Road/MI_GroundPath_Road_WarTorn"), TEXT("BerlinLane/MI_GroundPath_BerlinSett"),
		TEXT("MI_GroundPath_Gravel"), TEXT("MI_GroundPath_TwoTrack"), TEXT("MI_GroundPath_Footpath")
	};
	static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EWorldBuilderRoadKind::Count));
	const FString Path = FString(TEXT("/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/")) + Names[static_cast<int32>(Kind)];
	UMaterialInterface* const Look =
		LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + FPaths::GetBaseFilename(Path)));
	if (not IsValid(Look))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: a road look is missing: ") + Path);
	}
	return Look;
}

void AWorldBuilderRoadMeshes::Sync(const TArray<FWorldBuilderRoad>& Roads)
{
	if (not GetIsValidTerrain())
	{
		return;
	}
	TArray<int32> OldKeys;
	M_Views.GetKeys(OldKeys);
	for (const int32 Key : OldKeys)
	{
		if (WorldBuilderRoads::Find(Roads, Key))
		{
			continue;
		}
		if (UProceduralMeshComponent* const Mesh = M_Views[Key].Mesh)
		{
			Mesh->DestroyComponent();
		}
		M_Views.Remove(Key);
	}
	const TArray<int32> Levels = WorldBuilderRoadMeshesPrivate::GetLevels(Roads);
	const int32 Highest = FMath::Max(1, Levels.IsEmpty() ? 0 : FMath::Max(Levels));
	const float LevelLift = FMath::Min(WorldBuilderRoadMeshesPrivate::LevelLiftCm,
	                                   WorldBuilderRoadMeshesPrivate::MaxLevelsLiftCm / Highest);
	for (int32 Index = 0; Index < Roads.Num(); ++Index)
	{
		const FWorldBuilderRoad& Road = Roads[Index];
		const float Lift = WorldBuilderRoadMeshesPrivate::LiftCm + Levels[Index] * LevelLift;
		FWorldBuilderRoadView& View = M_Views.FindOrAdd(Road.Key);
		if (IsValid(View.Mesh) && View.Road == Road && View.Level == Levels[Index] && View.LiftCm == Lift)
		{
			continue;
		}
		View.Road = Road;
		View.Level = Levels[Index];
		View.LiftCm = Lift;
		Build(View);
	}
}

void AWorldBuilderRoadMeshes::Build(FWorldBuilderRoadView& View)
{
	using namespace WorldBuilderRoadMeshesPrivate;
	if (not IsValid(View.Mesh))
	{
		View.Mesh = NewObject<UProceduralMeshComponent>(this);
		View.Mesh->SetupAttachment(GetRootComponent());
		View.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		View.Mesh->SetCanEverAffectNavigation(false);
		View.Mesh->SetCastShadow(false);
		View.Mesh->RegisterComponent();
	}
	const FRibbon Ribbon = MakeRibbon(View.Road, *M_Terrain, View.LiftCm);
	constexpr int32 OnlySection = 0;
	constexpr bool bHasCollision = false;
	View.Mesh->CreateMeshSection_LinearColor(OnlySection, Ribbon.Vertices, Ribbon.Triangles, Ribbon.Normals, Ribbon.UVs,
	                                         TArray<FLinearColor>(), Ribbon.Tangents, bHasCollision);
	View.Mesh->SetMaterial(OnlySection, LoadLook(View.Road.Kind));
	View.Mesh->SetTranslucentSortPriority(LowestSortPriority + View.Level);
	View.Bounds = FBox2D(ForceInit);
	for (const FVector& Vertex : Ribbon.Vertices)
	{
		View.Bounds += FVector2D(Vertex);
	}
}

void AWorldBuilderRoadMeshes::SyncHeights(const FBox2D& WorldRect)
{
	if (not GetIsValidTerrain())
	{
		return;
	}
	// The light on the edge of a road also follows from the ground beside it.
	const FBox2D Reached = WorldRect.ExpandBy(WorldBuilderRoadMeshesPrivate::VertexStepCm + M_Terrain->GetQuadSizeCm());
	for (TPair<int32, FWorldBuilderRoadView>& View : M_Views)
	{
		if (View.Value.Bounds.bIsValid && View.Value.Bounds.Intersect(Reached))
		{
			Build(View.Value);
		}
	}
}

int32 AWorldBuilderRoadMeshes::GetShownCount() const
{
	int32 Count = 0;
	for (const TPair<int32, FWorldBuilderRoadView>& View : M_Views)
	{
		const bool bIsShown = IsValid(View.Value.Mesh) && View.Value.Mesh->GetNumSections() > 0
			&& View.Value.Bounds.bIsValid && IsValid(View.Value.Mesh->GetMaterial(0));
		Count += bIsShown ? 1 : 0;
	}
	return Count;
}
