// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawBlightField.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

namespace WarsawBlightField
{
	const FName BlightFrom(TEXT("BlightFrom"));
	const FName BlightTo(TEXT("BlightTo"));
	const FName BlightStart(TEXT("BlightStart"));
	const FName BlightSeconds(TEXT("BlightSeconds"));

	// Short steps: the edge ends in single tufts.
	constexpr float EdgeStepCm = 120.f;
	constexpr float EdgeSpotStepCm = 100.f;
	constexpr float EdgeSpotRadiusCm = 35.f;
	constexpr float LaneStepCm = 45.f;
	constexpr float WheelRadiusCm = 55.f;
	constexpr float HalfWheelGaugeCm = 110.f;
	// From one broken plant to a flattened place.
	constexpr float MinSpotRadiusCm = 30.f;
	constexpr float MaxSpotRadiusCm = 170.f;
	constexpr float PlotWatchSeconds = 0.4f;

	/** One side of the outline: straight, with random steps inwards between its two corners. */
	void AddSide(const FVector& From, const FVector& To, const float NotchCm, const FRandomStream& Random, TArray<FVector>& OutPoints)
	{
		OutPoints.Add(From);
		const FVector Way = To - From;
		const FVector Inwards = FVector(-Way.Y, Way.X, 0.f).GetSafeNormal();
		const int32 NumSteps = NotchCm > 0.f ? FMath::FloorToInt(Way.Size() / EdgeStepCm) : 0;
		for (int32 Step = 1; Step < NumSteps; ++Step)
		{
			OutPoints.Add(From + Way * Step / NumSteps + Inwards * NotchCm * FMath::Pow(Random.FRand(), 1.5f));
		}
	}
}

void AWarsawBlightField::OnConstruction(const FTransform& Transform)
{
	SetRectangle();
	Super::OnConstruction(Transform);
	// In a match BeginPlay does this, after the plants are there.
	if (GetWorld() && not GetWorld()->IsGameWorld())
	{
		DressPlot();
	}
}

void AWarsawBlightField::BeginPlay()
{
	SetRectangle();
	CreateMaterial();
	// Builds the plants with the material made above.
	Super::BeginPlay();
	DressPlot();
	M_NumStandingBefore = GetNumStandingPlants();
	if (M_Plot->GetNumStakes() > 0)
	{
		GetWorldTimerManager().SetTimer(M_PlotTimer, this, &AWarsawBlightField::WatchPlot, WarsawBlightField::PlotWatchSeconds,
		                                true);
	}
}

void AWarsawBlightField::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_PlotTimer);
	Super::EndPlay(EndPlayReason);
}

void AWarsawBlightField::SetRectangle() const
{
	if (not IsValid(FieldOutline) || RectangleCm.X <= 0.f || RectangleCm.Y <= 0.f)
	{
		return;
	}
	const FVector2D Half = RectangleCm / 2.f;
	const TArray<FVector> Corners = {
		FVector(-Half.X, -Half.Y, 0.f), FVector(Half.X, -Half.Y, 0.f), FVector(Half.X, Half.Y, 0.f), FVector(-Half.X, Half.Y, 0.f)};
	const FRandomStream Random(GetSeed());
	TArray<FVector> Points;
	for (int32 Side = 0; Side < Corners.Num(); ++Side)
	{
		WarsawBlightField::AddSide(Corners[Side], Corners[(Side + 1) % Corners.Num()], EdgeNotchCm, Random, Points);
	}
	FieldOutline->SetSplinePoints(Points, ESplineCoordinateSpace::Local, false);
	for (int32 Point = 0; Point < Points.Num(); ++Point)
	{
		FieldOutline->SetSplinePointType(Point, ESplinePointType::Linear, false);
	}
	FieldOutline->SetClosedLoop(true, true);
}

int32 AWarsawBlightField::GetSeed() const
{
	const FVector Place = GetActorLocation();
	return Layout.RandomSeed + FMath::RoundToInt32(Place.X) * 31 + FMath::RoundToInt32(Place.Y) * 17;
}

AWarsawBlightField* AWarsawBlightField::SpawnCopyOfClass(UClass* const FieldClass) const
{
	AWarsawBlightField* const Copy = GetWorld()->SpawnActorDeferred<AWarsawBlightField>(FieldClass, GetActorTransform());
	if (not IsValid(Copy))
	{
		return nullptr;
	}
	Copy->RectangleCm = RectangleCm;
	Copy->FinishSpawning(GetActorTransform());
	return Copy;
}

// ---- The plot ----

void AWarsawBlightField::DressPlot()
{
	TramplePlants();
	if (not IsValid(M_Plot))
	{
		M_Plot = NewObject<UWarsawTrialPlot>(this, NAME_None, RF_Transient);
	}
	FWarsawPlotShape Shape;
	Shape.SizeCm = RectangleCm;
	Shape.RowSpacing = Layout.RowSpacing;
	Shape.Seed = GetSeed();
	Shape.CrushType = CrushDestructionType;
	M_Plot->Build(*this, PlotLook, Shape);
	KeepSoilOffPlants();
}

void AWarsawBlightField::TramplePlants()
{
	if (GetNumStandingPlants() <= 0 || (NumLanes <= 0 && NumFlatSpots <= 0 && TrampledEdgeCm <= 0.f))
	{
		return;
	}
	// This happened long ago: no dust and no sound now.
	const FCollapseFX EffectsInPlay = CrushFX;
	CrushFX = FCollapseFX();
	const FRandomStream Random(GetSeed() + 1);
	for (int32 Lane = 0; Lane < NumLanes; ++Lane)
	{
		TrampleLane(Random);
	}
	TrampleSpots(Random);
	if (TrampledEdgeCm > 0.f)
	{
		TrampleEdge(Random);
	}
	CrushFX = EffectsInPlay;
}

void AWarsawBlightField::TrampleSpots(const FRandomStream& Random)
{
	const FVector2D Half = RectangleCm / 2.f;
	for (int32 Spot = 0; Spot < NumFlatSpots; ++Spot)
	{
		// The square root puts most of them near the edge.
		const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
		const FVector2D Share(FMath::Sqrt(Random.FRand()) * Side, Random.FRandRange(-1.f, 1.f));
		const FVector2D Place = Spot % 2 == 0 ? Share : FVector2D(Share.Y, Share.X);
		CrushPlantsInRadius(GetActorTransform().TransformPosition(FVector(Place * Half, 0.f)),
		                    Random.FRandRange(WarsawBlightField::MinSpotRadiusCm, WarsawBlightField::MaxSpotRadiusCm));
	}
}

void AWarsawBlightField::TrampleEdge(const FRandomStream& Random)
{
	const FVector2D Half = RectangleCm / 2.f;
	const int32 NumSpots = FMath::FloorToInt(2.f * (RectangleCm.X + RectangleCm.Y) / WarsawBlightField::EdgeSpotStepCm);
	for (int32 Spot = 0; Spot < NumSpots; ++Spot)
	{
		// The square keeps most of them close to the edge.
		const float Inwards = TrampledEdgeCm * FMath::Square(Random.FRand());
		const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
		const float Along = Random.FRandRange(-1.f, 1.f);
		const bool bOnLongSide = Random.FRand() * (Half.X + Half.Y) < Half.X;
		const FVector2D Place = bOnLongSide ? FVector2D(Along * Half.X, Side * (Half.Y - Inwards))
			                        : FVector2D(Side * (Half.X - Inwards), Along * Half.Y);
		CrushPlantsInRadius(GetActorTransform().TransformPosition(FVector(Place, 0.f)), WarsawBlightField::EdgeSpotRadiusCm);
	}
}

void AWarsawBlightField::TrampleLane(const FRandomStream& Random)
{
	// Two wheel tracks across the rows, with a slow bend.
	const FVector Wheel(WarsawBlightField::HalfWheelGaugeCm, 0.f, 0.f);
	const FVector2D Half = RectangleCm / 2.f;
	const float StartX = Random.FRandRange(-0.8f, 0.8f) * Half.X;
	const float EndX = Random.FRandRange(-0.8f, 0.8f) * Half.X;
	const float Bend = Random.FRandRange(-0.2f, 0.2f) * Half.X;
	const int32 NumSteps = FMath::Max(1, FMath::CeilToInt(RectangleCm.Y / WarsawBlightField::LaneStepCm));
	for (int32 Step = 0; Step <= NumSteps; ++Step)
	{
		const float Share = static_cast<float>(Step) / NumSteps;
		const FVector Place(FMath::Lerp(StartX, EndX, Share) + Bend * FMath::Sin(Share * PI), (Share * 2.f - 1.f) * Half.Y, 0.f);
		CrushPlantsInRadius(GetActorTransform().TransformPosition(Place - Wheel), WarsawBlightField::WheelRadiusCm);
		CrushPlantsInRadius(GetActorTransform().TransformPosition(Place + Wheel), WarsawBlightField::WheelRadiusCm);
	}
}

void AWarsawBlightField::KeepSoilOffPlants() const
{
	TInlineComponentArray<UInstancedStaticMeshComponent*> Plants(this);
	for (UInstancedStaticMeshComponent* const Plant : Plants)
	{
		if (Plant->bReceivesDecals)
		{
			Plant->bReceivesDecals = false;
			Plant->MarkRenderStateDirty();
		}
	}
}

void AWarsawBlightField::WatchPlot()
{
	// A vehicle on the stakes already stands in the first plants.
	const int32 NumStanding = GetNumStandingPlants();
	if (NumStanding == M_NumStandingBefore)
	{
		return;
	}
	M_NumStandingBefore = NumStanding;
	M_Plot->PushOverUnderVehicles();
}

// ---- Blight ----

void AWarsawBlightField::CreateMaterial()
{
	// A checkpoint may have set the stage before the field began to play.
	M_Blight = GetBlightOf(M_State);
	if (not IsValid(MaterialOverride))
	{
		return;
	}
	M_Material = UMaterialInstanceDynamic::Create(MaterialOverride, this);
	MaterialOverride = M_Material;
	SetBlight(M_Blight, M_Blight, 0.f);
}

void AWarsawBlightField::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	if (State == M_State)
	{
		return;
	}
	M_State = State;
	const float Before = M_Blight;
	M_Blight = GetBlightOf(State);
	SetBlight(bInstant ? M_Blight : Before, M_Blight, GetWorld()->GetTimeSeconds());
}

float AWarsawBlightField::GetBlightOf(const int32 State) const
{
	return BlightPerState.IsEmpty() ? 0.f : BlightPerState[FMath::Clamp(State, 0, BlightPerState.Num() - 1)];
}

void AWarsawBlightField::SetBlight(const float From, const float To, const float Start) const
{
	using namespace WarsawBlightField;
	if (not IsValid(M_Material))
	{
		return;
	}
	M_Material->SetScalarParameterValue(BlightFrom, From);
	M_Material->SetScalarParameterValue(BlightTo, To);
	M_Material->SetScalarParameterValue(BlightStart, Start);
	M_Material->SetScalarParameterValue(BlightSeconds, BlendSeconds);
}
