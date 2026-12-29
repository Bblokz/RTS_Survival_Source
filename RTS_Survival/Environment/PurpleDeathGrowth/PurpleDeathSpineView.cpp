// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSpineView.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PurpleDeathMeshes.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace PurpleDeathSpineView
{
	const FName GrowInName(TEXT("GrowIn"));
	const FName WitherName(TEXT("Wither"));
	const FName PulseOriginName(TEXT("PulseOrigin"));
	const FName PulseLengthName(TEXT("PulseLength"));
	const FName SwellName(TEXT("SwellAmount"));
	const FName GlowName(TEXT("GlowStrength"));
	constexpr float PulseCm = 600.f;
	// From one number to the next: no two that follow each other lie alike.
	constexpr float DegreesPerId = 137.f;
	constexpr float DegreesPerFlank = 101.f;
	constexpr int32 NumPoseFloats = 4;
	constexpr float GatherSeconds = 0.25f;

	/** @return The pose as MF_PD_SpinePose reads it from an instance. */
	FVector4f Pack(const float Frame, const float Wither) { return FVector4f(Frame, Wither, 0.f, 0.f); }
	constexpr float BallRadius = 50.f;
	// Beyond this a spine is a few pixels at the height the players look from.
	constexpr int32 HiddenBeyondCm = 40000;

	struct FLayerLook
	{
		const TCHAR* Mesh;
		FVector HalfSize;
		bool bCastsShadow;
	};

	// In the order of APurpleDeathSpineView::ELayer.
	const FLayerLook Looks[] = {
		{TEXT("SM_PD_Lancet_A"), FVector(60.f, 60.f, 90.f), false},
		{TEXT("SM_PD_Lancet_B"), FVector(80.f, 80.f, 100.f), false},
		{TEXT("SM_PD_Lancet_C"), FVector(100.f, 100.f, 110.f), false},
		{TEXT("SM_PD_Tusk"), FVector(70.f, 60.f, 200.f), true},
		{TEXT("SM_PD_Scythe"), FVector(100.f, 60.f, 350.f), true},
		{TEXT("SM_PD_Quill"), FVector(90.f, 90.f, 250.f), true},
		{TEXT("SM_PD_ScytheStump"), FVector(90.f, 90.f, 60.f), false},
		{TEXT("SM_PD_QuillStump"), FVector(90.f, 90.f, 60.f), false},
		{TEXT("SM_PD_Bulge_S"), FVector(160.f, 160.f, 25.f), false},
		{TEXT("SM_PD_Bulge_L"), FVector(260.f, 260.f, 45.f), false},
		{TEXT("SM_PD_Needle"), FVector(60.f, 6.f, 6.f), false},
		{TEXT("SM_PD_NeedleStuck"), FVector(60.f, 6.f, 6.f), false},
	};

	float Share(const float Value, const float From, const float Length)
	{
		return FMath::Clamp((Value - From) / Length, 0.f, 1.f);
	}
}

APurpleDeathSpineView::APurpleDeathSpineView()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

bool APurpleDeathSpineView::MakeNextLayer()
{
	using namespace PurpleDeathSpineView;
	static_assert(UE_ARRAY_COUNT(Looks) == int32(ELayer::Count), "Every layer needs its look.");
	if (M_Layers.Num() >= int32(ELayer::Count))
	{
		return false;
	}
	const FLayerLook& Look = Looks[M_Layers.Num()];
	FPurpleDeathSpineLayer& Layer = M_Layers.AddDefaulted_GetRef();
	UInstancedStaticMeshComponent* const Component = NewObject<UInstancedStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetupAttachment(GetRootComponent());
	Component->SetNumCustomDataFloats(NumPoseFloats);
	const bool bIsFinished = FPurpleDeathMeshes::Apply(*Component, Look.Mesh, Look.HalfSize);
	Layer.StandIn = bIsFinished ? FVector::ZeroVector : Look.HalfSize;
	Component->SetRelativeScale3D(FVector::OneVector);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetReceivesDecals(false);
	Component->SetCastShadow(Look.bCastsShadow);
	Component->SetCullDistances(0, HiddenBeyondCm);
	Component->RegisterComponent();
	Layer.Component = Component;
	return true;
}

void APurpleDeathSpineView::Update(const TConstArrayView<FPurpleDeathSpine> Spines, const float Time,
                                   const TFunctionRef<TArray<FVector>(const FPurpleDeathSpine&)> GetCordPath,
                                   const TFunctionRef<float(const FPurpleDeathSpine&)> GetShieldedHit,
                                   const TFunctionRef<float(const FVector&)> GetCoverHeight,
                                   const TFunctionRef<TOptional<float>(const FVector&)> GetOpenGround)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(APurpleDeathSpineView::Update);
	while (MakeNextLayer())
	{
	}
	DropOldCords(Spines);
	DropOldMotions(Spines);
	GatherUnits(Time);
	for (const FPurpleDeathSpine& Spine : Spines)
	{
		FPurpleDeathSpineMotion& Motion = M_Motions.FindOrAdd(Spine.Id);
		Motion.Tick(Spine, Time, FindNear(Spine));
		const FPurpleDeathSpinePose Pose = Motion.GetPose(Spine, Time);
		if (Pose.bHasBulge)
		{
			AddBulge(Spine, Pose, GetCoverHeight(Spine.Location));
			AddFlanks(Spine, Pose, Time, GetCoverHeight, GetOpenGround);
		}
		AddSpine(Spine, Pose, Time);
		if (not Spine.bIsRoot)
		{
			continue;
		}
		if (not M_Cords.Contains(Spine.Id))
		{
			AddCord(Spine, GetCordPath(Spine));
		}
		PoseCord(M_Cords[Spine.Id], Spine, Time);
		BeatCord(M_Cords[Spine.Id], Spine, GetShieldedHit(Spine), Time);
	}
	for (FPurpleDeathSpineLayer& Layer : M_Layers)
	{
		ShowLayer(Layer);
	}
}

void APurpleDeathSpineView::GatherUnits(const float Time)
{
	if (Time < M_NextGather)
	{
		return;
	}
	M_NextGather = Time + PurpleDeathSpineView::GatherSeconds;
	M_Units.Reset();
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units))
	{
		return;
	}
	const auto Gather = [this](const auto& Found)
	{
		for (auto* const Unit : Found)
		{
			// One in a vehicle or a bunker is attached to it; the creatures of the growth are no enemies.
			const bool bIsOutside = IsValid(Unit) && Unit->IsUnitAlive() && Unit->GetAttachParentActor() == nullptr;
			if (bIsOutside && not PDUnits::GetIsOfGrowth(Unit))
			{
				M_Units.Add(Unit->GetActorLocation());
			}
		}
	};
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (FRTSPlayers::IsPlayerInMask(Player, FRTSPlayers::GetActivePlayersMask()))
		{
			Gather(Units->GetSquadUnitsOfPlayerView(uint8(Player)));
			Gather(Units->GetTanksOfPlayerView(uint8(Player)));
		}
	}
}

TOptional<FVector> APurpleDeathSpineView::FindNear(const FPurpleDeathSpine& Spine) const
{
	double Nearest = FMath::Square(double(FPurpleDeathSpineMotion::GetNoticeCm(Spine)));
	TOptional<FVector> Near;
	for (const FVector& Unit : M_Units)
	{
		const double Distance = FVector::DistSquared2D(Unit, Spine.Location);
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Near = Unit;
		}
	}
	return Near;
}

void APurpleDeathSpineView::NoteHurt(const TConstArrayView<FPurpleDeathSpine> Spines, const FVector& Foot, const float Time)
{
	// Spines stand further apart than this.
	constexpr float SamePlaceCm = 200.f;
	const FPurpleDeathSpine* const Spine = Spines.FindByPredicate([&Foot](const FPurpleDeathSpine& Other)
	{
		return Other.GetStands() && not Other.GetIsDying() && FVector::Dist2D(Other.Location, Foot) < SamePlaceCm;
	});
	if (FPurpleDeathSpineMotion* const Motion = Spine != nullptr ? M_Motions.Find(Spine->Id) : nullptr)
	{
		Motion->NoteHurt(Time);
	}
}

APurpleDeathSpineView::ELayer APurpleDeathSpineView::GetLayer(const FPurpleDeathSpine& Spine)
{
	constexpr int32 NumLancetShapes = 3;
	switch (Spine.Kind)
	{
	case EPurpleDeathSpineKind::Tusk: return ELayer::Tusk;
	case EPurpleDeathSpineKind::Scythe: return ELayer::Scythe;
	case EPurpleDeathSpineKind::Quill: return ELayer::Quill;
	default: return ELayer(int32(ELayer::LancetA) + Spine.Variant % NumLancetShapes);
	}
}

void APurpleDeathSpineView::AddBulge(const FPurpleDeathSpine& Spine, const FPurpleDeathSpinePose& Pose, const float CoverHeight)
{
	const bool bIsSmall = Spine.Kind == EPurpleDeathSpineKind::Lancet;
	// Turned by the variant: the bulge does not follow a spine that looks round. It lies on the cover, or its broken
	// slabs would drown in it.
	constexpr float DegreesPerVariant = 360.f / 256.f;
	// The variant of a tusk is the hull above it, the same for equal tanks: its number turns it instead.
	const float Yaw = Spine.Kind == EPurpleDeathSpineKind::Tusk ? Spine.Id * PurpleDeathSpineView::DegreesPerId
		: Spine.Variant * DegreesPerVariant;
	Add(bIsSmall ? ELayer::BulgeSmall : ELayer::BulgeLarge,
	    FTransform(FRotator(0.f, Yaw, 0.f), Spine.Location + FVector(0.f, 0.f, CoverHeight),
	                FVector(Spine.GetSize())),
	    PurpleDeathSpineView::Pack(Pose.BulgeFrame, Pose.Wither), Pose.BulgeOut);
}

void APurpleDeathSpineView::AddFlanks(const FPurpleDeathSpine& Tusk, const FPurpleDeathSpinePose& Pose, const float Time,
                                      const TFunctionRef<float(const FVector&)> GetCoverHeight,
                                      const TFunctionRef<TOptional<float>(const FVector&)> GetOpenGround)
{
	// More than this above or below the foot is a quay or a trench: a slab would hang in the air there.
	constexpr float MostStepCm = 80.f;
	const float Frame = FPurpleDeathTuskHull::GetFlankFrame(Pose.BulgeFrame, Time - Tusk.StartTime);
	float Yaw = Tusk.Id * PurpleDeathSpineView::DegreesPerId;
	for (FVector Place : FPurpleDeathTuskHull::GetFlanks(Tusk))
	{
		Yaw += PurpleDeathSpineView::DegreesPerFlank;
		const TOptional<float> Ground = GetOpenGround(Place);
		if (not Ground.IsSet() || FMath::Abs(Ground.GetValue() - Tusk.Location.Z) > MostStepCm)
		{
			continue;
		}
		Place.Z = Ground.GetValue() + GetCoverHeight(Place);
		Add(ELayer::BulgeLarge, FTransform(FRotator(0.f, Yaw, 0.f), Place), PurpleDeathSpineView::Pack(Frame, Pose.Wither), Pose.BulgeOut);
	}
}

void APurpleDeathSpineView::AddSpine(const FPurpleDeathSpine& Spine, const FPurpleDeathSpinePose& Pose, const float Time)
{
	if (Spine.Kind == EPurpleDeathSpineKind::Quill)
	{
		AddNeedles(Spine, Time);
	}
	if (not Pose.bIsSeen)
	{
		return;
	}
	const FTransform Place(FRotator(0.f, M_Motions[Spine.Id].GetYaw(), 0.f), Spine.Location, FVector(Spine.GetSize()));
	if (not Pose.bIsStump)
	{
		Add(GetLayer(Spine), Place, FVector4f(Pose.Frame, Pose.Wither, Pose.OtherFrame, Pose.Blend), Pose.Out);
		return;
	}
	Add(Spine.Kind == EPurpleDeathSpineKind::Scythe ? ELayer::ScytheStump : ELayer::QuillStump, Place,
	    PurpleDeathSpineView::Pack(Pose.Frame, 1.f), Pose.Out);
}

void APurpleDeathSpineView::AddNeedles(const FPurpleDeathSpine& Spine, const float Time)
{
	const float Since = Time - Spine.AttackTime - PurpleDeathSpineTimes::Throw;
	if (Since < 0.f)
	{
		return;
	}
	for (int32 Needle = 0; Needle < Spine.Needles.Num(); ++Needle)
	{
		const FVector Start = Spine.GetNeedleMuzzle(Needle);
		const FVector End = Spine.GetNeedleEnd(Needle);
		const float Length = FMath::Max(FVector::Dist(Start, End), 1.f);
		const float Flown = Since * PurpleDeathSpineTimes::NeedleCmPerSecond;
		const FRotator Way = (End - Start).Rotation();
		if (Flown < Length)
		{
			Add(ELayer::Needle, FTransform(Way, FMath::Lerp(Start, End, Flown / Length)), FVector4f(ForceInitToZero), 1.f);
			continue;
		}
		constexpr float ShrinkSeconds = 1.f;
		const float Left = PurpleDeathSpineTimes::NeedleStuck - (Since - Length / PurpleDeathSpineTimes::NeedleCmPerSecond);
		if (Left > 0.f)
		{
			const FVector Size(FMath::Min(Left / ShrinkSeconds, 1.f));
			Add(ELayer::NeedleStuck, FTransform(Way, End, Size), FVector4f(ForceInitToZero), 1.f);
		}
	}
}

void APurpleDeathSpineView::Add(const ELayer Layer, FTransform Place, const FVector4f& Pose, const float Out)
{
	FPurpleDeathSpineLayer& Shown = M_Layers[int32(Layer)];
	if (not Shown.StandIn.IsZero())
	{
		// The ball has no clips: it comes out of the ground as a whole.
		constexpr float LeastOut = 0.02f;
		const FVector Half = Shown.StandIn * FVector(1.f, 1.f, FMath::Max(Out, LeastOut));
		Place.AddToTranslation(FVector(0.f, 0.f, Half.Z * Place.GetScale3D().Z));
		Place.SetScale3D(Place.GetScale3D() * Half / PurpleDeathSpineView::BallRadius);
	}
	Shown.Places.Add(Place);
	Shown.Poses.Add(Pose);
}

void APurpleDeathSpineView::ShowLayer(FPurpleDeathSpineLayer& Layer)
{
	const int32 NumNow = Layer.Places.Num();
	const int32 NumTouched = FMath::Max(NumNow, Layer.NumShown);
	if (NumTouched == 0 || not IsValid(Layer.Component))
	{
		return;
	}
	const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	while (Layer.Places.Num() < NumTouched)
	{
		Layer.Places.Add(Hidden);
		Layer.Poses.Add(FVector4f(ForceInitToZero));
	}
	if (Layer.Component->GetInstanceCount() < NumTouched)
	{
		TArray<FTransform> More;
		More.Init(Hidden, NumTouched - Layer.Component->GetInstanceCount());
		(void)Layer.Component->AddInstances(More, false, true, false);
	}
	(void)Layer.Component->BatchUpdateInstancesTransforms(0, MakeArrayView(Layer.Places), true, false, false);
	for (int32 Index = 0; Index < NumNow; ++Index)
	{
		const FVector4f& Shown = Layer.Poses[Index];
		const float Pose[] = {Shown.X, Shown.Y, Shown.Z, Shown.W};
		(void)Layer.Component->SetCustomData(Index, MakeArrayView(Pose), false);
	}
	Layer.NumShown = NumNow;
	Layer.Places.Reset();
	Layer.Poses.Reset();
}

// ---- Cords ----

USplineMeshComponent* APurpleDeathSpineView::AddCordPiece(const bool bIsSecondShape)
{
	using namespace PurpleDeathSpineView;
	USplineMeshComponent* const Piece = NewObject<USplineMeshComponent>(this);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetupAttachment(GetRootComponent());
	UStaticMesh* const First = FPurpleDeathMeshes::Find(TEXT("SM_PD_RootCord"));
	if (First == nullptr)
	{
		constexpr float StandInScale = 0.5f;
		(void)Piece->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Piece->SetForwardAxis(ESplineMeshAxis::Z, false);
		Piece->SetStartScale(FVector2D(StandInScale), false);
		Piece->SetEndScale(FVector2D(StandInScale), false);
		Piece->SetMaterial(0, FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_Placeholder")));
	}
	else
	{
		UStaticMesh* const Second = bIsSecondShape ? FPurpleDeathMeshes::Find(TEXT("SM_PD_RootCord_B")) : nullptr;
		(void)Piece->SetStaticMesh(Second != nullptr ? Second : First);
		Piece->SetForwardAxis(ESplineMeshAxis::X, false);
	}
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetCanEverAffectNavigation(false);
	Piece->SetCastShadow(false);
	Piece->SetReceivesDecals(false);
	Piece->SetCullDistance(HiddenBeyondCm);
	Piece->SetVisibility(false);
	return Piece;
}

void APurpleDeathSpineView::AddCord(const FPurpleDeathSpine& Spine, const TConstArrayView<FVector> Path)
{
	using namespace PurpleDeathSpineView;
	FPurpleDeathCord& Cord = M_Cords.Add(Spine.Id);
	const auto GetTangent = [&Path](const int32 Point)
	{
		const int32 From = FMath::Max(Point - 1, 0);
		const int32 To = FMath::Min(Point + 1, Path.Num() - 1);
		return (Path[To] - Path[From]) / FMath::Max(To - From, 1);
	};
	for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
	{
		USplineMeshComponent* const Piece = AddCordPiece((Index + Spine.Id) % 2 == 1);
		Piece->SetStartAndEnd(Path[Index], GetTangent(Index), Path[Index + 1], GetTangent(Index + 1), true);
		Piece->RegisterComponent();
		UMaterialInstanceDynamic* const Material = Piece->CreateDynamicMaterialInstance(0);
		if (IsValid(Material))
		{
			Material->SetScalarParameterValue(PulseLengthName, PulseCm);
			Material->SetVectorParameterValue(PulseOriginName, FLinearColor(Spine.Location));
			(void)Material->GetScalarParameterValue(SwellName, Cord.OwnSwell);
			(void)Material->GetScalarParameterValue(GlowName, Cord.OwnGlow);
		}
		Cord.Pieces.Add(Piece);
		Cord.Materials.Add(Material);
	}
	if (Path.Num() > 1)
	{
		AddKnot(Cord, Path[0], Path[0] - Path[1], Spine.Location);
		AddKnot(Cord, Path.Last(), Path.Last() - Path.Last(1), Spine.Location);
	}
}

void APurpleDeathSpineView::AddKnot(FPurpleDeathCord& Cord, const FVector& Place, const FVector& AwayFromCord,
                                    const FVector& Beat)
{
	using namespace PurpleDeathSpineView;
	UStaticMesh* const Mesh = FPurpleDeathMeshes::Find(TEXT("SM_PD_RootKnot"));
	if (Mesh == nullptr)
	{
		return;
	}
	UStaticMeshComponent* const Knot = NewObject<UStaticMeshComponent>(this);
	Knot->SetMobility(EComponentMobility::Movable);
	Knot->SetupAttachment(GetRootComponent());
	(void)Knot->SetStaticMesh(Mesh);
	Knot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Knot->SetCanEverAffectNavigation(false);
	Knot->SetCastShadow(false);
	Knot->SetReceivesDecals(false);
	Knot->SetCullDistance(HiddenBeyondCm);
	Knot->SetVisibility(false);
	Knot->RegisterComponent();
	// Lower than the cord: its mesh starts at the ground.
	constexpr float LowerCm = 15.f;
	Knot->SetWorldLocationAndRotation(Place - FVector(0.f, 0.f, LowerCm), FRotator(0.f, AwayFromCord.Rotation().Yaw, 0.f));
	UMaterialInstanceDynamic* const Material = Knot->CreateDynamicMaterialInstance(0);
	if (IsValid(Material))
	{
		Material->SetScalarParameterValue(PulseLengthName, PulseCm);
		Material->SetVectorParameterValue(PulseOriginName, FLinearColor(Beat));
	}
	Cord.Knots.Add(Knot);
	Cord.KnotMaterials.Add(Material);
}

void APurpleDeathSpineView::PoseCord(FPurpleDeathCord& Cord, const FPurpleDeathSpine& Spine, const float Time)
{
	using namespace PurpleDeathSpineView;
	using namespace PurpleDeathSpineTimes;
	constexpr float SinkSeconds = 2.f;
	const float Crawled = Share(FMath::Min(Time, Spine.DeathTime), Spine.StartTime + StandReady,
	                            Spine.GetJoinTime() - Spine.StartTime - StandReady);
	const float Sunk = Share(Time, Spine.DeathTime + StumpGone - SinkSeconds, SinkSeconds);
	const float Withered = Share(Time, Spine.DeathTime, CordWither);
	if (Crawled == Cord.LastGrown && Sunk == Cord.LastSunk && Withered == Cord.LastWithered)
	{
		return;
	}
	Cord.LastGrown = Crawled;
	Cord.LastSunk = Sunk;
	Cord.LastWithered = Withered;
	const int32 Num = Cord.Pieces.Num();
	const auto Pose = [](UStaticMeshComponent& Part, UMaterialInstanceDynamic* const Material, const float GrowIn, const float Dry)
	{
		Part.SetVisibility(GrowIn > 0.f);
		if (IsValid(Material))
		{
			Material->SetScalarParameterValue(GrowInName, GrowIn);
			Material->SetScalarParameterValue(WitherName, FMath::Clamp(Dry, 0.f, 1.f));
		}
	};
	for (int32 Index = 0; Index < Num; ++Index)
	{
		// Grows from the nest to the spine and dries from the spine to the nest.
		const float GrowIn = FMath::Clamp(Crawled * Num - Index, 0.f, 1.f) * (1.f - Sunk);
		Pose(*Cord.Pieces[Index], Cord.Materials[Index], GrowIn, Withered * Num - (Num - 1 - Index));
	}
	for (int32 Index = 0; Index < Cord.Knots.Num(); ++Index)
	{
		// The one at the nest comes with the first piece, the one at the spine with the last.
		const int32 Piece = Index == 0 ? 0 : Num - 1;
		Pose(*Cord.Knots[Index], Cord.KnotMaterials[Index], FMath::Clamp(Crawled * Num - Piece, 0.f, 1.f) * (1.f - Sunk),
		     Withered * Num - (Num - 1 - Piece));
	}
}

void APurpleDeathSpineView::BeatCord(FPurpleDeathCord& Cord, const FPurpleDeathSpine& Spine, const float HitTime, const float Time)
{
	using namespace PurpleDeathSpineView;
	constexpr float RunSeconds = 0.55f;
	constexpr float ShieldSwell = 1.5f;
	constexpr float ShieldGlow = 1.6f;
	constexpr float HitSwell = 2.f;
	constexpr float HitGlow = 2.5f;
	// Half length of the swelling that runs along, as a share of the cord; it starts before the cord and leaves it.
	constexpr float HalfWave = 0.3f;
	const bool bShields = not Spine.GetIsDying() && Time >= Spine.GetJoinTime();
	const float Run = Time - HitTime;
	const bool bIsHit = bShields && Run >= 0.f && Run < RunSeconds;
	const bool bIsCalm = not bIsHit;
	// Calm is set once, and again when the shield ends.
	const bool bWasCalm = Cord.bBeatsCalm && Cord.bShields == bShields;
	if (bIsCalm && bWasCalm)
	{
		return;
	}
	Cord.bBeatsCalm = bIsCalm;
	Cord.bShields = bShields;
	const float Front = FMath::Lerp(-HalfWave, 1.f + HalfWave, Run / RunSeconds);
	for (int32 Index = 0; Index < Cord.Materials.Num(); ++Index)
	{
		UMaterialInstanceDynamic* const Material = Cord.Materials[Index];
		if (not IsValid(Material))
		{
			continue;
		}
		constexpr float PieceMiddle = 0.5f;
		const float Away = FMath::Abs((Index + PieceMiddle) / Cord.Materials.Num() - Front);
		const float Wave = bIsHit ? FMath::Max(1.f - Away / HalfWave, 0.f) : 0.f;
		Material->SetScalarParameterValue(SwellName, Cord.OwnSwell * ((bShields ? ShieldSwell : 1.f) + HitSwell * Wave));
		Material->SetScalarParameterValue(GlowName, Cord.OwnGlow * ((bShields ? ShieldGlow : 1.f) + HitGlow * Wave));
	}
}

void APurpleDeathSpineView::DropOldMotions(const TConstArrayView<FPurpleDeathSpine> Spines)
{
	for (auto It = M_Motions.CreateIterator(); It; ++It)
	{
		const int32 Id = It.Key();
		if (not Spines.ContainsByPredicate([Id](const FPurpleDeathSpine& Spine) { return Spine.Id == Id; }))
		{
			It.RemoveCurrent();
		}
	}
}

void APurpleDeathSpineView::DropOldCords(const TConstArrayView<FPurpleDeathSpine> Spines)
{
	for (auto It = M_Cords.CreateIterator(); It; ++It)
	{
		const int32 Id = It.Key();
		if (Spines.ContainsByPredicate([Id](const FPurpleDeathSpine& Spine) { return Spine.Id == Id && Spine.bIsRoot; }))
		{
			continue;
		}
		for (USplineMeshComponent* const Piece : It.Value().Pieces)
		{
			if (IsValid(Piece))
			{
				Piece->DestroyComponent();
			}
		}
		for (UStaticMeshComponent* const Knot : It.Value().Knots)
		{
			if (IsValid(Knot))
			{
				Knot->DestroyComponent();
			}
		}
		It.RemoveCurrent();
	}
}
