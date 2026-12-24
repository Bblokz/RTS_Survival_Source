// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFogSheets.h"

#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderFogSheetsPrivate
{
	// Made by Tools/WorldBuilder/wb_fog_material.py after the haze sheets of the Berlin map.
	const TCHAR* const MaterialPath = TEXT("/Game/RTS_Survival/WorldBuilder/Materials/M_WB_LocalFog.M_WB_LocalFog");

	constexpr double CellCm = 400.0;
	constexpr int32 MinCells = 3;
	constexpr int32 MaxCells = 32;

	constexpr int32 FullLayers = 2;
	// The lower sheet of Berlin's haze is at 3 of its 6.5 m.
	constexpr float LowerSheetShare = 0.46f;
	// Where this many squares lie over each other, the later ones get one sheet: every sheet costs its whole area again.
	constexpr int32 CrowdedSquares = 3;

	// As in Berlin: under every other effect. The roads are lower still, see WorldBuilderRoadMeshes.cpp.
	constexpr int32 SortPriority = -20;

	// The densest fog lets this much of a sheet cover what is below; Berlin's haze reaches 0.42.
	constexpr float FullOpacity = 0.6f;
	// Where fog begins between the clouds of the noise, which runs from about 0.2 to 0.8.
	constexpr float ClosedThreshold = -0.1f;
	constexpr float OpenThreshold = 0.6f;
	constexpr float GlowBoost = 1.25f;
	// What stands up into the fog is covered less; low fog needs a shorter way for that, or it would hardly show.
	constexpr float FadeShare = 0.8f;
	constexpr float MinFadeCm = 60.f;
	constexpr float MaxFadeCm = 520.f;

	/** Heights of the ground under a square on a grid, without its small bumps, so the sheet does not cut through hills. */
	class FGroundGrid
	{
	public:
		FGroundGrid(const FWorldBuilderFog& Square, const UWorldBuilderTerrain& Terrain)
			: M_Cells(CountCells(Square.SizeCm.X), CountCells(Square.SizeCm.Y))
		{
			for (int32 Vertex = 0; Vertex < (M_Cells.X + 1) * (M_Cells.Y + 1); ++Vertex)
			{
				const FVector2D Local = (GetShare(Vertex) - FVector2D(0.5, 0.5)) * Square.SizeCm;
				const FVector2D Place = Square.Position + Local.GetRotated(Square.Yaw);
				M_Places.Add(Place);
				M_Heights.Add(Terrain.GetGroundZ(FVector(Place, 0.0)));
			}
			Smooth();
		}

		int32 GetVertexCount() const { return M_Places.Num(); }
		int32 GetRowLength() const { return M_Cells.X + 1; }
		const FIntPoint& GetCells() const { return M_Cells; }
		/** @return How far a vertex is along both sides of the square, from 0 to 1. */
		FVector2D GetShare(const int32 Vertex) const
		{
			return FVector2D(static_cast<double>(Vertex % GetRowLength()) / M_Cells.X,
			                 static_cast<double>(Vertex / GetRowLength()) / M_Cells.Y);
		}
		FVector GetPosition(const int32 Vertex, const double LiftCm) const
		{
			return FVector(M_Places[Vertex], M_Heights[Vertex] + LiftCm);
		}

	private:
		static int32 CountCells(const double SideCm)
		{
			return FMath::Clamp(FMath::CeilToInt32(SideCm / CellCm), MinCells, MaxCells);
		}

		/** First the highest ground nearby, then the average, so the sheet runs over a cliff in a slope. */
		void Smooth()
		{
			CombineNeighbours([](const float One, const float Other) { return FMath::Max(One, Other); }, false);
			CombineNeighbours([](const float One, const float Other) { return One + Other; }, true);
		}

		void CombineNeighbours(const TFunctionRef<float(float, float)> Combine, const bool bDividesByCount)
		{
			const TArray<float> Before = M_Heights;
			for (int32 Vertex = 0; Vertex < Before.Num(); ++Vertex)
			{
				const FIntPoint Middle(Vertex % GetRowLength(), Vertex / GetRowLength());
				FIntRect Near(Middle - FIntPoint(1, 1), Middle + FIntPoint(2, 2));
				Near.Clip(FIntRect(FIntPoint(0, 0), M_Cells + FIntPoint(1, 1)));
				float Result = Before[Near.Min.Y * GetRowLength() + Near.Min.X];
				for (int32 Index = 1; Index < Near.Area(); ++Index)
				{
					const FIntPoint Other = Near.Min + FIntPoint(Index % Near.Width(), Index / Near.Width());
					Result = Combine(Result, Before[Other.Y * GetRowLength() + Other.X]);
				}
				M_Heights[Vertex] = bDividesByCount ? Result / Near.Area() : Result;
			}
		}

		FIntPoint M_Cells;
		TArray<FVector2D> M_Places;
		TArray<float> M_Heights;
	};

	TArray<int32> MakeTriangles(const FGroundGrid& Grid)
	{
		TArray<int32> Triangles;
		const int32 Row = Grid.GetRowLength();
		for (int32 Y = 0; Y < Grid.GetCells().Y; ++Y)
		{
			for (int32 X = 0; X < Grid.GetCells().X; ++X)
			{
				const int32 Corner = Y * Row + X;
				Triangles.Append({Corner, Corner + Row, Corner + 1, Corner + 1, Corner + Row, Corner + Row + 1});
			}
		}
		return Triangles;
	}

	/** @return How many sheets the square at this place in the list gets. */
	int32 CountLayers(const TArray<FWorldBuilderFog>& Squares, const int32 Index)
	{
		const FBox2D Area(WorldBuilderFogs::GetCorners(Squares[Index]));
		int32 Below = 0;
		for (int32 Earlier = 0; Earlier < Index; ++Earlier)
		{
			Below += Area.Intersect(FBox2D(WorldBuilderFogs::GetCorners(Squares[Earlier]))) ? 1 : 0;
		}
		return Below >= CrowdedSquares ? 1 : FullLayers;
	}

	bool GetHasSameShape(const FWorldBuilderFog& One, const FWorldBuilderFog& Other)
	{
		return One.Position == Other.Position && One.SizeCm == Other.SizeCm && One.Yaw == Other.Yaw
			&& One.Look.HeightCm == Other.Look.HeightCm;
	}
}

AWorldBuilderFogSheets::AWorldBuilderFogSheets()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AWorldBuilderFogSheets::Init(const UWorldBuilderTerrain& Terrain)
{
	M_Terrain = &Terrain;
	M_FogMaterial = LoadObject<UMaterialInterface>(nullptr, WorldBuilderFogSheetsPrivate::MaterialPath);
	// Reported here only: Sync also runs in every frame of a drag.
	(void)GetIsValidFogMaterial();
}

bool AWorldBuilderFogSheets::GetIsValidTerrain() const
{
	if (IsValid(M_Terrain))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Terrain"), TEXT("GetIsValidTerrain"), this);
	return false;
}

bool AWorldBuilderFogSheets::GetIsValidFogMaterial() const
{
	if (IsValid(M_FogMaterial))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_FogMaterial"), TEXT("GetIsValidFogMaterial"), this);
	return false;
}

void AWorldBuilderFogSheets::Sync(const TArray<FWorldBuilderFog>& Squares, const FWorldBuilderLighting& Lighting)
{
	using namespace WorldBuilderFogSheetsPrivate;
	RemoveMissing(Squares);
	if (Squares.IsEmpty() || not GetIsValidTerrain() || not IsValid(M_FogMaterial))
	{
		return;
	}
	const float LightScale = WorldBuilderFogs::GetLightScale(Lighting);
	for (int32 Index = 0; Index < Squares.Num(); ++Index)
	{
		const FWorldBuilderFog& Square = Squares[Index];
		const int32 LayerCount = CountLayers(Squares, Index);
		FWorldBuilderFogView& View = M_Views.FindOrAdd(Square.Key);
		const bool bIsNew = not IsValid(View.Mesh);
		const bool bHasShape = not bIsNew && View.Layers == LayerCount && GetHasSameShape(View.Square, Square);
		if (bHasShape && View.Square == Square && View.LightScale == LightScale)
		{
			continue;
		}
		View.Square = Square;
		View.LightScale = LightScale;
		View.Layers = LayerCount;
		if (bIsNew)
		{
			CreateMesh(View);
		}
		if (not bHasShape)
		{
			BuildSheets(View);
		}
		ApplyLook(View);
	}
}

void AWorldBuilderFogSheets::RemoveMissing(const TArray<FWorldBuilderFog>& Squares)
{
	TArray<int32> OldKeys;
	M_Views.GetKeys(OldKeys);
	for (const int32 Key : OldKeys)
	{
		if (WorldBuilderFogs::Find(Squares, Key))
		{
			continue;
		}
		if (UProceduralMeshComponent* const Mesh = M_Views[Key].Mesh)
		{
			Mesh->DestroyComponent();
		}
		M_Views.Remove(Key);
	}
}

void AWorldBuilderFogSheets::CreateMesh(FWorldBuilderFogView& View)
{
	View.Mesh = NewObject<UProceduralMeshComponent>(this);
	View.Mesh->SetupAttachment(GetRootComponent());
	// The profile too: with the enabled flag alone the sheets of Berlin blocked traces.
	View.Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	View.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	View.Mesh->SetGenerateOverlapEvents(false);
	View.Mesh->SetCanEverAffectNavigation(false);
	View.Mesh->SetCastShadow(false);
	View.Mesh->SetReceivesDecals(false);
	View.Mesh->SetTranslucentSortPriority(WorldBuilderFogSheetsPrivate::SortPriority);
	View.Mesh->RegisterComponent();
	View.Look = UMaterialInstanceDynamic::Create(M_FogMaterial, this);
}

void AWorldBuilderFogSheets::BuildSheets(FWorldBuilderFogView& View) const
{
	using namespace WorldBuilderFogSheetsPrivate;
	const FGroundGrid Grid(View.Square, *M_Terrain);
	const TArray<int32> Triangles = MakeTriangles(Grid);
	TArray<FVector2D> Shares;
	for (int32 Vertex = 0; Vertex < Grid.GetVertexCount(); ++Vertex)
	{
		Shares.Add(Grid.GetShare(Vertex));
	}
	View.Mesh->ClearAllMeshSections();
	for (int32 Layer = 0; Layer < View.Layers; ++Layer)
	{
		// The lower sheet is drawn first; it is the one that a crowded square goes without.
		const bool bIsTop = Layer == View.Layers - 1;
		const double Lift = View.Square.Look.HeightCm * (bIsTop ? 1.f : LowerSheetShare);
		TArray<FVector> Vertices;
		for (int32 Vertex = 0; Vertex < Grid.GetVertexCount(); ++Vertex)
		{
			Vertices.Add(Grid.GetPosition(Vertex, Lift));
		}
		// The colour tells the material which sheet it is, so that both have their own clouds.
		TArray<FLinearColor> Colors;
		Colors.Init(bIsTop ? FLinearColor::White : FLinearColor::Black, Vertices.Num());
		constexpr bool bHasCollision = false;
		View.Mesh->CreateMeshSection_LinearColor(Layer, Vertices, Triangles, TArray<FVector>(), Shares, Colors,
		                                         TArray<FProcMeshTangent>(), bHasCollision);
		View.Mesh->SetMaterial(Layer, View.Look);
	}
	View.Bounds = FBox2D(WorldBuilderFogs::GetCorners(View.Square));
}

void AWorldBuilderFogSheets::ApplyLook(const FWorldBuilderFogView& View)
{
	using namespace WorldBuilderFogSheetsPrivate;
	if (not IsValid(View.Look))
	{
		return;
	}
	const FWorldBuilderFogLook& Look = View.Square.Look;
	const FVector2D Drift = FVector2D(Look.DriftCm, 0.0).GetRotated(Look.DriftYaw);
	const float Light = FMath::Lerp(View.LightScale, GlowBoost, Look.Glow) * Look.Brightness;
	View.Look->SetVectorParameterValue(TEXT("FogColor"), Look.Color * Light);
	View.Look->SetVectorParameterValue(TEXT("Drift"), FLinearColor(FVector(Drift, 0.0)));
	View.Look->SetVectorParameterValue(TEXT("SquareSize"), FLinearColor(FVector(View.Square.SizeCm, 0.0)));
	View.Look->SetScalarParameterValue(TEXT("SheetOpacity"), Look.Density * FullOpacity);
	View.Look->SetScalarParameterValue(TEXT("Threshold"), FMath::Lerp(ClosedThreshold, OpenThreshold, Look.Gaps));
	View.Look->SetScalarParameterValue(TEXT("CloudSize"), Look.CloudSizeCm);
	View.Look->SetScalarParameterValue(TEXT("SoftEdge"), Look.SoftEdge);
	View.Look->SetScalarParameterValue(TEXT("Glow"), Look.Glow);
	View.Look->SetScalarParameterValue(TEXT("FadeLength"), FMath::Clamp(Look.HeightCm * FadeShare, MinFadeCm, MaxFadeCm));
}

void AWorldBuilderFogSheets::SyncHeights(const FBox2D& WorldRect)
{
	if (M_Views.IsEmpty() || not GetIsValidTerrain())
	{
		return;
	}
	for (TPair<int32, FWorldBuilderFogView>& View : M_Views)
	{
		if (IsValid(View.Value.Mesh) && View.Value.Bounds.Intersect(WorldRect))
		{
			BuildSheets(View.Value);
		}
	}
}

int32 AWorldBuilderFogSheets::GetShownCount() const
{
	int32 Count = 0;
	for (const TPair<int32, FWorldBuilderFogView>& View : M_Views)
	{
		const bool bIsShown = IsValid(View.Value.Mesh) && View.Value.Mesh->IsVisible() && View.Value.Layers > 0
			&& View.Value.Mesh->GetNumSections() == View.Value.Layers && IsValid(View.Value.Look);
		Count += bIsShown ? 1 : 0;
	}
	return Count;
}
