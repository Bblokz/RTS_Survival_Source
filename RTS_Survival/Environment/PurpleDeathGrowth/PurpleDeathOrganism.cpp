// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathOrganism.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathMeshes.h"
#include "PurpleDeathTypes.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace PurpleDeathOrganism
{
	const FName GrowInName(TEXT("GrowIn"));
	const FName WitherName(TEXT("Wither"));
	const FName MorphName(TEXT("Morph"));
	const FName GlowName(TEXT("GlowStrength"));
	const FName BeatRateName(TEXT("SwellRate"));
	const FName PulseOriginName(TEXT("PulseOrigin"));
	const FName PulseLengthName(TEXT("PulseLength"));

	const FVector NestHalfSize(430.f, 430.f, 160.f);
	const FVector NestHuskHalfSize(410.f, 410.f, 70.f);
	const FVector BudHalfSize(310.f, 310.f, 85.f);
	const FVector FlapHalfSize(150.f, 130.f, 30.f);
	const FVector HeartHalfSize(800.f, 800.f, 450.f);
	const FVector HeartHuskHalfSize(750.f, 750.f, 190.f);
	const FVector CoreHalfSize(220.f, 220.f, 230.f);
	const FVector ShellHalfSize(210.f, 180.f, 45.f);
	const FVector WeakSpotHalfSize(170.f, 170.f, 110.f);
	const FVector StumpHalfSize(130.f, 85.f, 55.f);

	constexpr int32 NumFlaps = 6;
	constexpr float FlapHingeRadius = 280.f;
	constexpr float FlapHingeHeight = 165.f;
	constexpr int32 NumShellPlates = 5;
	constexpr float ShellHingeRadius = 395.f;
	constexpr float ShellHingeHeight = 705.f;
	constexpr float CoreHeight = 560.f;
	constexpr float BlockerShare = 0.85f;

	constexpr float BurstSeconds = 1.2f;
	constexpr float BudGoneSeconds = 0.25f;
	// Every flap and plate opens to its own angle, or the ring looks like a machine.
	constexpr float FlapOpenPitches[NumFlaps] = {-152.f, -120.f, -160.f, -141.f, -128.f, -155.f};
	constexpr float FlapScales[NumFlaps] = {1.f, 0.86f, 1.08f, 0.93f, 1.04f, 0.82f};
	constexpr float ShockSeconds = 2.4f;
	constexpr float NestSlumpSeconds = 3.f;

	constexpr float HeartRiseSeconds = 4.f;
	constexpr float HeartRiseCm = 950.f;
	constexpr float ShellSeconds = 1.8f;
	constexpr float ShellOpenPitches[NumShellPlates] = {-192.f, -184.f, -200.f, -188.f, -196.f};
	constexpr float ShellScales[NumShellPlates] = {1.f, 1.f, 1.f, 1.f, 1.f};
	constexpr float HeartSlumpSeconds = 7.f;
	constexpr float SurgeSeconds = 3.f;
	constexpr float CalmGlow = 1.f;
	constexpr float FlareGlow = 4.f;

	constexpr float ArterySegmentCm = 800.f;
	constexpr float ArteryRiseSeconds = 12.f;
	constexpr float SegmentRiseSeconds = 1.6f;
	constexpr float ArterySunkCm = 170.f;
	constexpr float ArteryDeadSunkCm = 45.f;
	constexpr float ArteryDeathCmPerSecond = 1500.f;
	constexpr float SegmentDeathSeconds = 3.f;
	constexpr float SacBurstSeconds = 0.7f;
	constexpr float ArteryPulseCm = 2600.f;
	constexpr int32 SecondShapeEvery = 3;

	constexpr float LightRadiusCm = 1900.f;
	constexpr float LightWarnCandela = 14.f;
	constexpr float LightBurstCandela = 90.f;
	constexpr float LightRestCandela = 5.f;
	constexpr float LightFadeSeconds = 3.5f;
	const FLinearColor LightColour(0.52f, 0.13f, 0.85f);

	float Share(const float Time, const float Start, const float Seconds)
	{
		return FMath::Clamp((Time - Start) / FMath::Max(Seconds, UE_KINDA_SMALL_NUMBER), 0.f, 1.f);
	}

	float EaseOut(const float Value)
	{
		return 1.f - FMath::Cube(1.f - Value);
	}

	/** Swells past its size and settles, like something under pressure. */
	float Burst(const float Value)
	{
		constexpr float Overshoot = 0.16f;
		return EaseOut(Value) + Overshoot * FMath::Sin(Value * UE_PI);
	}

	FVector PointAt(const TConstArrayView<FVector> Path, float Distance)
	{
		for (int32 Point = 1; Point < Path.Num(); ++Point)
		{
			const float Length = FVector::Distance(Path[Point - 1], Path[Point]);
			if (Distance <= Length || Point == Path.Num() - 1)
			{
				const float Along = FMath::Clamp(Distance / FMath::Max(Length, 1.f), 0.f, 1.f);
				return FMath::Lerp(Path[Point - 1], Path[Point], Along);
			}
			Distance -= Length;
		}
		return Path.IsEmpty() ? FVector::ZeroVector : Path.Last();
	}

	float GetLength(const TConstArrayView<FVector> Path)
	{
		float Length = 0.f;
		for (int32 Point = 1; Point < Path.Num(); ++Point)
		{
			Length += FVector::Distance(Path[Point - 1], Path[Point]);
		}
		return Length;
	}

	float GetDistanceNearest(const TConstArrayView<FVector> Path, const FVector& Location)
	{
		constexpr float SearchStepCm = 50.f;
		const float Length = GetLength(Path);
		float Nearest = MAX_flt;
		float Found = 0.f;
		for (float Distance = 0.f; Distance <= Length; Distance += SearchStepCm)
		{
			const float Away = FVector::DistSquared2D(PointAt(Path, Distance), Location);
			if (Away < Nearest)
			{
				Nearest = Away;
				Found = Distance;
			}
		}
		return Found;
	}

	// The wet look has copies of its own, so Warsaw's blooms keep the materials they had. No copy: the old one stays.
	void WearWetCopy(UPrimitiveComponent& Part, const int32 Slot)
	{
		const UMaterialInterface* const Own = Part.GetMaterial(Slot);
		if (Own == nullptr)
		{
			return;
		}
		if (UMaterialInterface* const Wet = FPurpleDeathMeshes::FindMaterial(*FString::Printf(TEXT("Organisms/%sWet"), *Own->GetName())))
		{
			Part.SetMaterial(Slot, Wet);
		}
	}
}

APurpleDeathOrganism::APurpleDeathOrganism()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);
}

void APurpleDeathOrganism::Setup(const FPurpleDeathBody& Body, const TConstArrayView<FVector> GroundOnSpine)
{
	switch (Body.Kind)
	{
	case EPurpleDeathBodyKind::Nest:
		SetupNest();
		break;
	case EPurpleDeathBodyKind::Heart:
		SetupHeart();
		break;
	case EPurpleDeathBodyKind::Artery:
		SetupArtery(Body, GroundOnSpine);
		break;
	}
}

void APurpleDeathOrganism::SetupNest()
{
	using namespace PurpleDeathOrganism;
	M_Bud = AddPart(TEXT("SM_PD_NestBud"), BudHalfSize, 0.f);
	M_BudScale = M_Bud->GetRelativeScale3D();
	M_Body = AddPart(TEXT("SM_PD_NestBody"), NestHalfSize, 0.f);
	M_BodyScale = M_Body->GetRelativeScale3D();
	M_Husk = AddPart(TEXT("SM_PD_NestHusk"), NestHuskHalfSize, 0.f);
	AddPlates(TEXT("SM_PD_NestFlap"), FlapScales, FlapHingeRadius, FlapHingeHeight, FlapHalfSize);
	constexpr float LightHeightCm = 480.f;
	SetupLightAndBlocker(LightHeightCm, NestHalfSize.X * BlockerShare, NestHalfSize.Z);
}

void APurpleDeathOrganism::SetupHeart()
{
	using namespace PurpleDeathOrganism;
	M_Body = AddPart(TEXT("SM_PD_HeartBody"), HeartHalfSize, 0.f);
	M_Husk = AddPart(TEXT("SM_PD_HeartHusk"), HeartHuskHalfSize, 0.f);
	M_Core = AddPart(TEXT("SM_PD_HeartCore"), CoreHalfSize, CoreHeight);
	// The core beats twice for every swell of the body, and the sound with both.
	constexpr float CoreBeatsPerSwell = 2.f;
	if (const float BodyRate = GetBeatsPerSecond(); BodyRate > 0.f)
	{
		SetPartScalar(M_Core, BeatRateName, CoreBeatsPerSwell * BodyRate);
	}
	AddPlates(TEXT("SM_PD_HeartShell"), ShellScales, ShellHingeRadius, ShellHingeHeight, ShellHalfSize);
	constexpr float LightHeightCm = 1080.f;
	SetupLightAndBlocker(LightHeightCm, HeartHalfSize.X * BlockerShare, HeartHalfSize.Z);
}

void APurpleDeathOrganism::SetupLightAndBlocker(const float LightHeight, const float BlockerRadius,
                                                const float BlockerHeight)
{
	M_Light = NewObject<UPointLightComponent>(this);
	M_Light->SetupAttachment(M_Root);
	M_Light->SetRelativeLocation(FVector(0.f, 0.f, LightHeight));
	M_Light->SetIntensityUnits(ELightUnits::Candelas);
	M_Light->SetIntensity(0.f);
	M_Light->SetAttenuationRadius(PurpleDeathOrganism::LightRadiusCm);
	M_Light->SetLightColor(PurpleDeathOrganism::LightColour);
	M_Light->SetCastShadows(false);
	M_Light->RegisterComponent();

	M_Blocker = NewObject<UBoxComponent>(this);
	M_Blocker->SetupAttachment(M_Root);
	M_Blocker->SetBoxExtent(FVector(BlockerRadius, BlockerRadius, BlockerHeight));
	M_Blocker->SetRelativeLocation(FVector(0.f, 0.f, BlockerHeight));
	M_Blocker->SetCollisionObjectType(ECC_WorldStatic);
	M_Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	M_Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	M_Blocker->SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Overlap);
	M_Blocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	M_Blocker->SetCanEverAffectNavigation(true);
	M_Blocker->RegisterComponent();
}

void APurpleDeathOrganism::SetStopsShots(const bool bStopsShots)
{
	if (IsValid(M_Blocker))
	{
		FRTSPlayerCollision::SetWeaponHitResponsesForAllPlayers(M_Blocker, bStopsShots ? ECR_Block : ECR_Ignore);
	}
}

void APurpleDeathOrganism::SetupArtery(const FPurpleDeathBody& Body, const TConstArrayView<FVector> GroundOnSpine)
{
	using namespace PurpleDeathOrganism;
	if (GroundOnSpine.Num() < 2)
	{
		return;
	}
	AddSegments(GroundOnSpine);
	M_WeakSpotDistance = GetDistanceNearest(GroundOnSpine, Body.Location);
	constexpr float AheadCm = 50.f;
	const FVector Spot = PointAt(GroundOnSpine, M_WeakSpotDistance);
	const FRotator Along = (PointAt(GroundOnSpine, M_WeakSpotDistance + AheadCm) -
		PointAt(GroundOnSpine, M_WeakSpotDistance - AheadCm)).Rotation();
	M_Core = AddPart(TEXT("SM_PD_ArteryWeakSpot"), WeakSpotHalfSize, 0.f);
	M_Husk = AddPart(TEXT("SM_PD_ArteryStump"), StumpHalfSize, 0.f);
	M_Core->SetWorldLocationAndRotation(Spot, Along);
	M_Husk->SetWorldLocationAndRotation(Spot, Along);
}

void APurpleDeathOrganism::AddSegments(const TConstArrayView<FVector> Path)
{
	using namespace PurpleDeathOrganism;
	const float Length = GetLength(Path);
	const int32 NumSegments = FMath::Max(FMath::RoundToInt(Length / ArterySegmentCm), 1);
	M_SegmentLength = Length / NumSegments;
	constexpr float HalfStep = 0.5f;
	const auto TangentAt = [&](const int32 Point)
	{
		const FVector Before = PointAt(Path, (Point - HalfStep) * M_SegmentLength);
		return (PointAt(Path, (Point + HalfStep) * M_SegmentLength) - Before).GetSafeNormal() * M_SegmentLength;
	};
	const FVector Origin = GetActorLocation();
	for (int32 Index = 0; Index < NumSegments; ++Index)
	{
		USplineMeshComponent* const Segment = NewObject<USplineMeshComponent>(this);
		Segment->SetMobility(EComponentMobility::Movable);
		Segment->SetupAttachment(M_Root);
		SetupSegmentMesh(*Segment, Index);
		Segment->SetStartAndEnd(PointAt(Path, Index * M_SegmentLength) - Origin, TangentAt(Index),
		                        PointAt(Path, (Index + 1) * M_SegmentLength) - Origin, TangentAt(Index + 1), true);
		Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Segment->SetCanEverAffectNavigation(false);
		Segment->SetCastShadow(false);
		Segment->SetReceivesDecals(false);
		Segment->SetVisibility(false);
		Segment->RegisterComponent();
		CollectMaterials(*Segment);
		SetPartScalar(Segment, PulseLengthName, ArteryPulseCm);
		for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Material : M_Materials[Segment])
		{
			// The beat runs away from the heart, where the spine ends.
			Material->SetVectorParameterValue(PulseOriginName, FLinearColor(Path.Last()));
		}
		M_Segments.Add(Segment);
	}
}

void APurpleDeathOrganism::SetupSegmentMesh(USplineMeshComponent& Segment, const int32 Index) const
{
	UStaticMesh* const First = FPurpleDeathMeshes::Find(TEXT("SM_PD_ArterySegment"));
	if (First == nullptr)
	{
		constexpr float PlaceholderScale = 1.4f;
		(void)Segment.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Segment.SetForwardAxis(ESplineMeshAxis::Z, false);
		Segment.SetStartScale(FVector2D(PlaceholderScale), false);
		Segment.SetEndScale(FVector2D(PlaceholderScale), false);
		Segment.SetMaterial(0, FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_Placeholder")));
		return;
	}
	const bool bIsSecond = Index % PurpleDeathOrganism::SecondShapeEvery == PurpleDeathOrganism::SecondShapeEvery - 1;
	UStaticMesh* const Second = bIsSecond ? FPurpleDeathMeshes::Find(TEXT("SM_PD_ArterySegment_B")) : nullptr;
	(void)Segment.SetStaticMesh(Second != nullptr ? Second : First);
	Segment.SetForwardAxis(ESplineMeshAxis::X, false);
}

UStaticMeshComponent* APurpleDeathOrganism::AddPart(const TCHAR* MeshName, const FVector& HalfSize, const float Height)
{
	UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetupAttachment(M_Root);
	Part->SetRelativeLocation(FVector(0.f, 0.f, Height));
	(void)FPurpleDeathMeshes::Apply(*Part, MeshName, HalfSize);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetReceivesDecals(false);
	Part->SetVisibility(false);
	Part->RegisterComponent();
	CollectMaterials(*Part);
	return Part;
}

void APurpleDeathOrganism::AddPlates(const TCHAR* MeshName, const TConstArrayView<float> Scales, const float HingeRadius,
                                     const float HingeHeight, const FVector& HalfSize)
{
	constexpr float FullTurn = 360.f;
	for (int32 Index = 0; Index < Scales.Num(); ++Index)
	{
		const FRotator Facing(0.f, FullTurn * Index / Scales.Num(), 0.f);
		UStaticMeshComponent* const Plate = AddPart(MeshName, HalfSize, HingeHeight);
		Plate->SetRelativeLocationAndRotation(Facing.Vector() * HingeRadius + FVector(0.f, 0.f, HingeHeight), Facing);
		Plate->SetRelativeScale3D(Plate->GetRelativeScale3D() * Scales[Index]);
		M_Plates.Add(Plate);
	}
}

void APurpleDeathOrganism::CollectMaterials(UPrimitiveComponent& Part)
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const bool bIsWet = Growth != nullptr && Growth->GetIsDangerous() && UPurpleDeathGrowthSettings::Get().bWearsWetBodies;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>& Materials = M_Materials.Add(&Part);
	for (int32 Slot = 0; Slot < Part.GetNumMaterials(); ++Slot)
	{
		if (bIsWet)
		{
			PurpleDeathOrganism::WearWetCopy(Part, Slot);
		}
		if (Part.GetMaterial(Slot) != nullptr)
		{
			Materials.Add(Part.CreateDynamicMaterialInstance(Slot));
		}
	}
}

void APurpleDeathOrganism::SetPartScalar(const UPrimitiveComponent* Part, const FName Parameter,
                                         const float Value) const
{
	const TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>* const Materials = M_Materials.Find(Part);
	if (Materials == nullptr)
	{
		return;
	}
	for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Material : *Materials)
	{
		if (Material.IsValid())
		{
			Material->SetScalarParameterValue(Parameter, Value);
		}
	}
}

float APurpleDeathOrganism::GetBeatsPerSecond() const
{
	const TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>* const Materials = M_Materials.Find(M_Body.Get());
	float Rate = 0.f;
	if (Materials != nullptr && not Materials->IsEmpty() && (*Materials)[0].IsValid())
	{
		(void)(*Materials)[0]->GetScalarParameterValue(PurpleDeathOrganism::BeatRateName, Rate);
	}
	return Rate;
}

float APurpleDeathOrganism::GetSettleSeconds(const FPurpleDeathBody& Body)
{
	using namespace PurpleDeathOrganism;
	constexpr float Margin = 1.f;
	if (Body.Kind == EPurpleDeathBodyKind::Artery)
	{
		return ArteryRiseSeconds + SegmentRiseSeconds + SegmentDeathSeconds + Margin;
	}
	return FMath::Max(HeartSlumpSeconds, LightFadeSeconds + HeartRiseSeconds) + Margin;
}

void APurpleDeathOrganism::UpdatePose(const FPurpleDeathBody& Body, const float Time)
{
	const bool bIsWarning = Body.OpenTime >= PurpleDeath::Never && Body.WarnTime < PurpleDeath::Never;
	uint32 PoseKey = HashCombine(GetTypeHash(Body.OpenTime), GetTypeHash(Body.ShellTime));
	PoseKey = HashCombine(PoseKey, GetTypeHash(Body.DeathTime));
	PoseKey = HashCombine(PoseKey, GetTypeHash(Body.NumSurges));
	if (PoseKey != M_LastPoseKey)
	{
		M_LastPoseKey = PoseKey;
		M_SettledAfter = Time + GetSettleSeconds(Body);
	}
	if (not bIsWarning && Time > M_SettledAfter)
	{
		return;
	}
	switch (Body.Kind)
	{
	case EPurpleDeathBodyKind::Nest:
		PoseNest(Body, Time);
		break;
	case EPurpleDeathBodyKind::Heart:
		PoseHeart(Body, Time);
		break;
	case EPurpleDeathBodyKind::Artery:
		PoseArtery(Body, Time);
		break;
	}
	PoseLight(Body, Time);
}

float APurpleDeathOrganism::GetClench(const int32 Wounds, const float Seconds)
{
	constexpr float Stays[] = {0.f, 0.35f, 0.6f};
	constexpr float JerkSeconds = 0.12f;
	constexpr float EaseSeconds = 0.6f;
	const int32 Passed = FMath::Clamp(Wounds, 0, int32(UE_ARRAY_COUNT(Stays)) - 1);
	if (Passed == 0)
	{
		return 0.f;
	}
	if (Seconds < JerkSeconds)
	{
		return FMath::Lerp(Stays[Passed - 1], 1.f, FMath::Clamp(Seconds / JerkSeconds, 0.f, 1.f));
	}
	return FMath::Lerp(1.f, Stays[Passed], FMath::SmoothStep(0.f, EaseSeconds, Seconds - JerkSeconds));
}

void APurpleDeathOrganism::ShowWound(const float Strength, const float Clench) const
{
	using namespace PurpleDeathOrganism;
	constexpr float HitShare = 0.6f;
	// The morph ends at 1; the rest of the way the whole body goes.
	constexpr float NarrowerShare = 0.15f;
	SetPartScalar(M_Body, MorphName, FMath::Max(HitShare * Strength, Clench));
	const float Width = 1.f - NarrowerShare * Clench;
	M_Body->SetRelativeScale3D(M_BodyScale * FVector(Width, Width, 1.f));
	SetPartScalar(M_Body, GlowName, FMath::Lerp(CalmGlow, FlareGlow, Strength));
}

void APurpleDeathOrganism::SetPlates(const TConstArrayView<float> OpenPitches, const float Open, const float Wither) const
{
	for (int32 Index = 0; Index < M_Plates.Num(); ++Index)
	{
		UStaticMeshComponent* const Plate = M_Plates[Index];
		const FVector Hinge = Plate->GetRelativeLocation();
		const FRotator Outward(0.f, FMath::RadiansToDegrees(FMath::Atan2(Hinge.Y, Hinge.X)), 0.f);
		const FRotator Fold(OpenPitches[Index % OpenPitches.Num()] * Open, 0.f, 0.f);
		Plate->SetRelativeRotation(FQuat(Outward) * FQuat(Fold));
		SetPartScalar(Plate, PurpleDeathOrganism::WitherName, Wither);
	}
}

void APurpleDeathOrganism::PoseNest(const FPurpleDeathBody& Body, const float Time) const
{
	using namespace PurpleDeathOrganism;
	const bool bIsOpen = Body.OpenTime < PurpleDeath::Never;
	const float SecondsOpen = Time - Body.OpenTime;
	const float SecondsDead = Time - Body.DeathTime;
	const float Opened = bIsOpen ? Share(SecondsOpen, 0.f, BurstSeconds) : 0.f;
	const float Withered = Share(SecondsDead, 0.f, NestSlumpSeconds);

	const float Warned = Share(Time, Body.WarnTime, Body.WarnSeconds);
	const float Shock = FMath::Max(FMath::Sin((Time - Body.WarnTime) * UE_TWO_PI / ShockSeconds), 0.f);
	const float BudSize = FMath::Lerp(0.35f, 1.f, Warned) + 0.06f * Warned * FMath::Cube(Shock);
	M_Bud->SetVisibility(bIsOpen ? SecondsOpen < BudGoneSeconds : Warned > 0.f);
	M_Bud->SetRelativeScale3D(M_BudScale * FVector(BudSize, BudSize, BudSize * FMath::Lerp(0.15f, 1.f, Warned)));

	constexpr float RisesFaster = 1.6f;
	const float Risen = FMath::Min(EaseOut(Opened) * RisesFaster, 1.f);
	M_Body->SetVisibility(bIsOpen && SecondsDead < 0.f);
	M_Body->SetRelativeLocation(FVector(0.f, 0.f, -NestHalfSize.Z * 2.f * (1.f - Risen)));
	SetPartScalar(M_Body, GrowInName, FMath::Min(Burst(Opened), 1.f));
	SetPartScalar(M_Body, MorphName, 1.f - Opened);
	SetPartScalar(M_Body, GlowName, FMath::Lerp(FlareGlow, CalmGlow, Share(SecondsOpen, 0.f, LightFadeSeconds)));

	for (UStaticMeshComponent* const Flap : M_Plates)
	{
		Flap->SetVisibility(bIsOpen);
	}
	SetPlates(FlapOpenPitches, Burst(Opened), Withered);
	PoseHusk(SecondsDead, NestSlumpSeconds);
}

void APurpleDeathOrganism::PoseHeart(const FPurpleDeathBody& Body, const float Time) const
{
	using namespace PurpleDeathOrganism;
	const bool bIsOpen = Body.OpenTime < PurpleDeath::Never;
	const float SecondsDead = Time - Body.DeathTime;
	const float Risen = bIsOpen ? EaseOut(Share(Time, Body.OpenTime, HeartRiseSeconds)) : 0.f;
	const float Sunk = -HeartRiseCm * (1.f - Risen);
	const float Withered = Share(SecondsDead, 0.f, HeartSlumpSeconds);
	const float Turned = Body.ShellTime < PurpleDeath::Never ? Share(Time, Body.ShellTime, ShellSeconds) : 1.f;
	const float ShellOpen = Body.bIsVulnerable ? Turned : 1.f - Turned;

	M_Body->SetVisibility(bIsOpen && SecondsDead < 0.f);
	M_Body->SetRelativeLocation(FVector(0.f, 0.f, Sunk));
	SetPartScalar(M_Body, GrowInName, Risen);
	// Its rim clenches and lights up when it drives the cover on.
	const float Surge = FMath::Sin(Share(Time, Body.LastSurgeTime, SurgeSeconds) * UE_PI);
	SetPartScalar(M_Body, MorphName, Surge);
	SetPartScalar(M_Body, GlowName, FMath::Lerp(CalmGlow, FlareGlow, Surge));

	// The dying core empties first and then sinks with the husk.
	constexpr float CoreSinkShare = 0.8f;
	constexpr float EmptiesFaster = 3.f;
	M_Core->SetVisibility(bIsOpen && Withered < 1.f);
	M_Core->SetRelativeLocation(FVector(0.f, 0.f, CoreHeight * (1.f - CoreSinkShare * Withered) + Sunk));
	SetPartScalar(M_Core, MorphName, FMath::Min(Withered * EmptiesFaster, 1.f));
	SetPartScalar(M_Core, WitherName, Withered);

	constexpr float ShellSinkShare = 0.9f;
	for (UStaticMeshComponent* const Plate : M_Plates)
	{
		Plate->SetVisibility(bIsOpen && Withered < 1.f);
		FVector Hinge = Plate->GetRelativeLocation();
		Hinge.Z = ShellHingeHeight * (1.f - ShellSinkShare * Withered) + Sunk;
		Plate->SetRelativeLocation(Hinge);
	}
	SetPlates(ShellOpenPitches, EaseOut(ShellOpen), Withered);
	PoseHusk(SecondsDead, HeartSlumpSeconds);
}

void APurpleDeathOrganism::PoseHusk(const float SecondsDead, const float SlumpSeconds) const
{
	const float Withered = PurpleDeathOrganism::Share(SecondsDead, 0.f, SlumpSeconds);
	M_Husk->SetVisibility(SecondsDead > 0.f);
	SetPartScalar(M_Husk, PurpleDeathOrganism::MorphName, 1.f - FMath::SmoothStep(0.f, 1.f, Withered));
	SetPartScalar(M_Husk, PurpleDeathOrganism::WitherName, Withered);
}

void APurpleDeathOrganism::PoseArtery(const FPurpleDeathBody& Body, const float Time) const
{
	using namespace PurpleDeathOrganism;
	if (M_Segments.IsEmpty())
	{
		return;
	}
	const bool bIsOpen = Body.OpenTime < PurpleDeath::Never;
	const float SecondsDead = Time - Body.DeathTime;
	constexpr float SegmentMiddle = 0.5f;
	for (int32 Index = 0; Index < M_Segments.Num(); ++Index)
	{
		const float Start = Body.OpenTime + ArteryRiseSeconds * Index / M_Segments.Num();
		const float Risen = bIsOpen ? Share(Time, Start, SegmentRiseSeconds) : 0.f;
		const float Away = FMath::Abs((Index + SegmentMiddle) * M_SegmentLength - M_WeakSpotDistance);
		const float Withered = Share(SecondsDead, Away / ArteryDeathCmPerSecond, SegmentDeathSeconds);
		const float Sunk = ArterySunkCm * (1.f - Burst(Risen)) + ArteryDeadSunkCm * Withered;
		USplineMeshComponent* const Segment = M_Segments[Index];
		Segment->SetVisibility(Risen > 0.f);
		Segment->SetRelativeLocation(FVector(0.f, 0.f, -Sunk));
		SetPartScalar(Segment, GrowInName, Risen);
		SetPartScalar(Segment, WitherName, Withered);
		// A last light runs away from the stump just ahead of the drying.
		SetPartScalar(Segment, GlowName, FMath::Lerp(CalmGlow, FlareGlow, FMath::Sin(Withered * UE_PI)));
	}
	PoseWeakSpot(Body, Time);
}

void APurpleDeathOrganism::PoseWeakSpot(const FPurpleDeathBody& Body, const float Time) const
{
	using namespace PurpleDeathOrganism;
	const float SpineShare = M_WeakSpotDistance / FMath::Max(M_SegmentLength * M_Segments.Num(), 1.f);
	const bool bIsOpen = Body.OpenTime < PurpleDeath::Never;
	const float Risen = bIsOpen ? Share(Time, Body.OpenTime + ArteryRiseSeconds * SpineShare, SegmentRiseSeconds) : 0.f;
	const float SecondsDead = Time - Body.DeathTime;
	const float Torn = Share(SecondsDead, 0.f, SacBurstSeconds);
	M_Core->SetVisibility(Risen > 0.f && Torn < 1.f);
	SetPartScalar(M_Core, GrowInName, Risen);
	SetPartScalar(M_Core, MorphName, Torn);
	M_Husk->SetVisibility(Torn >= 1.f);
	SetPartScalar(M_Husk, WitherName, Share(SecondsDead, 0.f, SegmentDeathSeconds));
}

void APurpleDeathOrganism::PoseLight(const FPurpleDeathBody& Body, const float Time) const
{
	using namespace PurpleDeathOrganism;
	if (M_Light == nullptr)
	{
		return;
	}
	if (Body.OpenTime >= PurpleDeath::Never)
	{
		constexpr float Floor = 0.4f;
		const float Warned = Share(Time, Body.WarnTime, Body.WarnSeconds);
		const float Shock = FMath::Square(FMath::Sin((Time - Body.WarnTime) * UE_PI / ShockSeconds));
		M_Light->SetIntensity(LightWarnCandela * Warned * FMath::Lerp(Floor, 1.f, Shock));
		return;
	}
	const float Flash = 1.f - EaseOut(Share(Time, Body.OpenTime, LightFadeSeconds));
	const float Alive = 1.f - Share(Time, Body.DeathTime, 1.f);
	M_Light->SetIntensity(FMath::Lerp(LightRestCandela, LightBurstCandela, Flash) * Alive);
}
