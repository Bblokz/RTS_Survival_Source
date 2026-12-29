// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertShellMarks.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertShellMarksPrivate
{
	constexpr double TraceCm = 10000.0;

	// Must be the numbers of the material: what the shader draws has to lie on the mesh. Widths in cm.
	constexpr double InnerShare = 0.75;
	constexpr double TickEndShare = 0.72;
	constexpr double TickStartShare = 0.60;
	constexpr int32 Ticks = 4;
	constexpr double FirstTickDegrees = 45.0;
	// Room for the dark edge of a line.
	constexpr double EdgeCm = 15.0;
	constexpr double OuterWidthCm = 50.0;
	constexpr double TintWidthCm = 300.0;
	constexpr double ThinHalfWidthCm = 25.0;

	constexpr double LiftCm = 8.0;
	constexpr double ColumnGapCm = 80.0;
	// Ground that rises more than this between two columns is a rock edge: columns are added until they stand close to it.
	constexpr double EdgeHeightCm = 60.0;
	constexpr int32 MostHalvings = 5;
	constexpr double LeastAlpha = 0.25;

	/** Points across a band, at one step along it. */
	struct FColumn
	{
		TArray<FVector, TInlineAllocator<4>> Points;
		bool bIsAtEdge = false;
	};

	/** @brief Lays bands on the ground: closed circles and short straight lines. */
	class FBandBuilder
	{
	public:
		// Gives the place across the band (index) at a share 0-1 of its length.
		using FPlace = TFunctionRef<FVector2D(double Share, int32 Across)>;

		FBandBuilder(const double RadiusCm, TFunctionRef<double(const FVector2D&)> GroundHeight, FVelbertRingMesh& Mesh)
			: M_RadiusCm(RadiusCm), M_GroundHeight(GroundHeight), M_Mesh(Mesh)
		{
		}

		void AddBand(const double LengthCm, const int32 PointsAcross, FPlace Place)
		{
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(LengthCm / ColumnGapCm));
			TArray<FColumn> Columns;
			Columns.Add(Measure(0.0, PointsAcross, Place));
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				FColumn Next = Measure(static_cast<double>(Step) / Steps, PointsAcross, Place);
				AddBetween(Columns, Next, static_cast<double>(Step - 1) / Steps, static_cast<double>(Step) / Steps, PointsAcross, Place,
				           MostHalvings);
				Columns.Add(MoveTemp(Next));
			}
			MarkEdges(Columns);
			Write(Columns, PointsAcross);
		}

	private:
		FColumn Measure(const double Share, const int32 PointsAcross, FPlace Place) const
		{
			FColumn Column;
			for (int32 Across = 0; Across < PointsAcross; ++Across)
			{
				const FVector2D Spot = Place(Share, Across);
				Column.Points.Add(FVector(Spot, M_GroundHeight(Spot) + LiftCm));
			}
			return Column;
		}

		static double GetStep(const FColumn& One, const FColumn& Other)
		{
			double Highest = 0.0;
			for (int32 Across = 0; Across < One.Points.Num(); ++Across)
			{
				Highest = FMath::Max(Highest, FMath::Abs(One.Points[Across].Z - Other.Points[Across].Z));
			}
			return Highest;
		}

		/** @brief Halves the gap to the next column while there is a rock edge in it. The last of Columns is the one before the gap. */
		void AddBetween(TArray<FColumn>& Columns, const FColumn& Next, const double From, const double To, const int32 PointsAcross,
		                FPlace Place, const int32 Halvings) const
		{
			if (Halvings == 0 || GetStep(Columns.Last(), Next) <= EdgeHeightCm)
			{
				return;
			}
			const double Middle = 0.5 * (From + To);
			FColumn Between = Measure(Middle, PointsAcross, Place);
			AddBetween(Columns, Between, From, Middle, PointsAcross, Place, Halvings - 1);
			Columns.Add(MoveTemp(Between));
			AddBetween(Columns, Next, Middle, To, PointsAcross, Place, Halvings - 1);
		}

		static void MarkEdges(TArray<FColumn>& Columns)
		{
			for (int32 Index = 1; Index < Columns.Num(); ++Index)
			{
				if (GetStep(Columns[Index - 1], Columns[Index]) > EdgeHeightCm)
				{
					Columns[Index - 1].bIsAtEdge = true;
					Columns[Index].bIsAtEdge = true;
				}
			}
		}

		/** @return The highest step from one point to the next across the band. */
		static double GetStepAcross(const FColumn& Column)
		{
			double Highest = 0.0;
			for (int32 Across = 1; Across < Column.Points.Num(); ++Across)
			{
				Highest = FMath::Max(Highest, FMath::Abs(Column.Points[Across].Z - Column.Points[Across - 1].Z));
			}
			return Highest;
		}

		void Write(const TArray<FColumn>& Columns, const int32 PointsAcross)
		{
			for (int32 Index = 0; Index < Columns.Num(); ++Index)
			{
				if (Index > 0)
				{
					AddTriangles(PointsAcross);
				}
				const double StepAcross = GetStepAcross(Columns[Index]);
				const bool bIsAtEdge = Columns[Index].bIsAtEdge || StepAcross > EdgeHeightCm;
				const double Alpha = FMath::Clamp(EdgeHeightCm / FMath::Max(StepAcross, 1.0), LeastAlpha, 1.0);
				const uint8 Edge = bIsAtEdge ? MAX_uint8 : 0;
				const FColor Colour(Edge, 0, 0, static_cast<uint8>(FMath::RoundToInt32(Alpha * MAX_uint8)));
				for (const FVector& Point : Columns[Index].Points)
				{
					M_Mesh.Vertices.Add(Point);
					M_Mesh.UVs.Add(FVector2D(Point) / M_RadiusCm);
					M_Mesh.Colours.Add(Colour);
				}
			}
		}

		/** @brief Joins the column written last to the one that is written next. */
		void AddTriangles(const int32 PointsAcross)
		{
			const int32 Next = M_Mesh.Vertices.Num();
			const int32 Last = Next - PointsAcross;
			for (int32 Across = 1; Across < PointsAcross; ++Across)
			{
				M_Mesh.Triangles.Append({Last + Across - 1, Last + Across, Next + Across, Last + Across - 1, Next + Across, Next + Across - 1});
			}
		}

		const double M_RadiusCm;
		TFunctionRef<double(const FVector2D&)> M_GroundHeight;
		FVelbertRingMesh& M_Mesh;
	};

	FVector2D GetWay(const double Degrees)
	{
		const double Angle = FMath::DegreesToRadians(Degrees);
		return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
	}

	void AddCircle(FBandBuilder& Builder, const TArray<double>& Radii)
	{
		constexpr double FullTurn = 360.0;
		Builder.AddBand(UE_DOUBLE_TWO_PI * Radii[0], Radii.Num(), [&Radii](const double Share, const int32 Across)
		{
			return GetWay(FullTurn * Share) * Radii[Across];
		});
	}

	void AddTick(FBandBuilder& Builder, const double RadiusCm, const double Degrees)
	{
		constexpr int32 Sides = 2;
		const FVector2D Way = GetWay(Degrees);
		const FVector2D Aside(-Way.Y, Way.X);
		const double From = RadiusCm * TickStartShare - EdgeCm;
		const double To = RadiusCm * TickEndShare + EdgeCm;
		Builder.AddBand(To - From, Sides, [&Way, &Aside, From, To](const double Share, const int32 Across)
		{
			return Way * FMath::Lerp(From, To, Share) + Aside * (Across == 0 ? -ThinHalfWidthCm : ThinHalfWidthCm);
		});
	}
}

FVelbertRingMesh VelbertShellRing::BuildMesh(const double RadiusCm, TFunctionRef<double(const FVector2D&)> GroundHeight)
{
	using namespace VelbertShellMarksPrivate;
	constexpr double FullTurn = 360.0;
	FVelbertRingMesh Mesh;
	FBandBuilder Builder(RadiusCm, GroundHeight, Mesh);
	AddCircle(Builder, {RadiusCm + EdgeCm, RadiusCm - OuterWidthCm - EdgeCm, RadiusCm - TintWidthCm});
	AddCircle(Builder, {RadiusCm * InnerShare + ThinHalfWidthCm, RadiusCm * InnerShare - ThinHalfWidthCm});
	for (int32 Tick = 0; Tick < Ticks; ++Tick)
	{
		AddTick(Builder, RadiusCm, FirstTickDegrees + FullTurn / Ticks * Tick);
	}
	return Mesh;
}

float VelbertShellRing::GetLitShare(const float SecondsLeft, const float SecondsInAll)
{
	return SecondsInAll > 0.f ? FMath::Clamp(1.f - SecondsLeft / SecondsInAll, 0.f, 1.f) : 1.f;
}

AVelbertShellMark::AVelbertShellMark()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Ring = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Ring"));
	SetRootComponent(M_Ring);
	M_Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Ring->SetCanEverAffectNavigation(false);
	M_Ring->SetCastShadow(false);
}

AVelbertShellMark* AVelbertShellMark::Lay(UWorld& World, UMaterialInterface& Material, const FVector& Centre, const double RadiusCm)
{
	AVelbertShellMark* const Mark = World.SpawnActor<AVelbertShellMark>(FindGround(World, Centre), FRotator::ZeroRotator);
	if (IsValid(Mark))
	{
		Mark->Show(World, Material, RadiusCm);
	}
	return Mark;
}

UMaterialInterface* AVelbertShellMark::LoadMaterial(const TSoftObjectPtr<UMaterialInterface>& Ring)
{
	UMaterialInterface* const Material = Ring.LoadSynchronous();
	if (not IsValid(Material))
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: the ring for the shells of the howitzers is missing."));
	}
	return Material;
}

FVector AVelbertShellMark::FindGround(const UWorld& World, const FVector& Place)
{
	const FVector Up(0.0, 0.0, VelbertShellMarksPrivate::TraceCm);
	FHitResult Hit;
	return World.LineTraceSingleByChannel(Hit, Place + Up, Place - Up, COLLISION_TRACE_LANDSCAPE) ? Hit.ImpactPoint : Place;
}

void AVelbertShellMark::SetClock(const float LitShare)
{
	if (IsValid(M_Look))
	{
		M_Look->SetScalarParameterValue(TEXT("Clock"), LitShare);
	}
}

void AVelbertShellMark::Show(const UWorld& World, UMaterialInterface& Material, const double RadiusCm)
{
	constexpr double MsPerSecond = 1000.0;
	const double StartedAt = FPlatformTime::Seconds();
	const FVector Middle = GetActorLocation();
	const FVelbertRingMesh Mesh = VelbertShellRing::BuildMesh(RadiusCm, [&World, &Middle](const FVector2D& Spot)
	{
		return FindGround(World, Middle + FVector(Spot, 0.0)).Z - Middle.Z;
	});
	constexpr bool bHasCollision = false;
	M_Ring->CreateMeshSection(0, Mesh.Vertices, Mesh.Triangles, TArray<FVector>(), Mesh.UVs, Mesh.Colours, TArray<FProcMeshTangent>(), bHasCollision);
	M_Look = UMaterialInstanceDynamic::Create(&Material, this);
	M_Look->SetScalarParameterValue(TEXT("RadiusCm"), RadiusCm);
	M_Ring->SetMaterial(0, M_Look);
	SetClock(0.f);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT ring at=%s radius=%.0f points=%d ms=%.1f"), *Middle.ToCompactString(), RadiusCm,
	       Mesh.Vertices.Num(), (FPlatformTime::Seconds() - StartedAt) * MsPerSecond);
}
