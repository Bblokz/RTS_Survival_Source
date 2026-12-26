// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawGrainBloom.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTerrainProbe.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "TimerManager.h"
#include "WarsawBloomFooting.h"

namespace WarsawGrainBloom
{
	// Per-instance custom data, read by M_WAR_DEA_Growth. Times are world seconds, the clock of the material.
	constexpr int32 BirthIndex = 0;
	constexpr int32 GrowSecondsIndex = 1;
	constexpr int32 DeathIndex = 2;
	constexpr int32 WitherSecondsIndex = 3;
	constexpr int32 NumCustomData = 4;
	constexpr float NeverDies = 1.e7f;

	constexpr float PollSeconds = 0.25f;
	constexpr float EarGrowSeconds = 2.2f;
	constexpr float EarWitherSeconds = 5.f;
	constexpr float MoundWitherSeconds = 7.f;
	// A mound that opens without a warning (a fixed site) has been there all along.
	constexpr float LongAgoSeconds = 100.f;
	// The growth code dries its ground at this speed after a short start.
	constexpr float WitherStartSeconds = 2.f;
	constexpr float WitherCmPerSecond = 250.f;

	constexpr float ReferenceReachCm = 1200.f;
	// The most a truck's bloom reaches; the ground is prepared while the grain still ripens.
	constexpr float UsualReachCm = 1800.f;
	constexpr float SpotJitterCm = 90.f;
	constexpr float ScaleAtMound = 1.2f;
	constexpr float ScaleAtRim = 0.6f;
	constexpr float ScaleSpread = 0.15f;
	constexpr float GrainScalePerLoad = 0.2f;
	constexpr float MaxGrainScale = 1.6f;
	constexpr float MaxTiltDegrees = 7.f;
	// Turns between two neighbours of a sunflower: even cover without rows.
	constexpr float GoldenAngle = 2.399963f;
}

AWarsawGrainBloom::AWarsawGrainBloom()
{
	PrimaryActorTick.bCanEverTick = false;
	// The plates are no cover either, and must not start a new search for cover.
	Tags.Add(RTSCoverFinderConstants::NoCoverActorTag);
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);
	const auto Make = [this](const TCHAR* Name)
	{
		UInstancedStaticMeshComponent* const Component = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Component->SetupAttachment(M_Root);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->SetNumCustomDataFloats(WarsawGrainBloom::NumCustomData);
		return Component;
	};
	M_Grain = Make(TEXT("Grain"));
	M_Mound = Make(TEXT("Mound"));
	M_Footing = CreateDefaultSubobject<UWarsawBloomFooting>(TEXT("Footing"));
	M_Footing->SetupAttachment(M_Root);
}

void AWarsawGrainBloom::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_PollTimer);
	Super::EndPlay(EndPlayReason);
}

void AWarsawGrainBloom::SetSeed(const int32 Seed)
{
	M_Random.Initialize(Seed);
}

void AWarsawGrainBloom::AddGrain(const FVector& Ground, const int32 NumLoads)
{
	using namespace WarsawGrainBloom;
	const float Scale = FMath::Min(1.f + (NumLoads - 1) * GrainScalePerLoad, MaxGrainScale);
	const FRotator Turn(0.f, M_Random.FRandRange(0.f, 360.f), 0.f);
	const int32 Instance = M_Grain->AddInstance(FTransform(Turn, Ground, FVector(Scale)), true);
	SetLife(*M_Grain, Instance, GetNow() - LongAgoSeconds, 1.f);
}

void AWarsawGrainBloom::StartRipening(const float Seconds)
{
	for (int32 Instance = 0; Instance < M_Grain->GetInstanceCount(); ++Instance)
	{
		// The grain's material shows its dead side as black and wet.
		SetDeath(*M_Grain, Instance, GetNow(), Seconds);
	}
	AddMound(Seconds);
	M_Footing->Begin(WarsawGrainBloom::UsualReachCm, Seconds);
}

void AWarsawGrainBloom::PrepareGround(const float ReachCm)
{
	M_Footing->Finish(ReachCm);
}

void AWarsawGrainBloom::StopRipening()
{
	M_Footing->Clear();
}

void AWarsawGrainBloom::AddMound(const float GrowSeconds)
{
	if (bM_HasMound)
	{
		return;
	}
	bM_HasMound = true;
	const FRotator Turn(0.f, M_Random.FRandRange(0.f, 360.f), 0.f);
	const int32 Instance = M_Mound->AddInstance(FTransform(Turn, GetActorLocation()), true);
	SetLife(*M_Mound, Instance, GetNow(), GrowSeconds);
}

void AWarsawGrainBloom::Open(const float ReachCm)
{
	using namespace WarsawGrainBloom;
	if (not bM_HasMound)
	{
		AddMound(1.f);
		SetLife(*M_Mound, 0, GetNow() - LongAgoSeconds, 1.f);
	}
	M_ReachCm = ReachCm;
	PickSpots(ReachCm);
	CreateEarComponents();
	M_Footing->RemoveRing();
	GetWorldTimerManager().SetTimer(M_PollTimer, this, &AWarsawGrainBloom::Poll, PollSeconds, true);
}

void AWarsawGrainBloom::PickSpots(const float ReachCm)
{
	using namespace WarsawGrainBloom;
	M_Spots.Reset();
	if (EarMeshes.IsEmpty())
	{
		return;
	}
	const float AreaShare = FMath::Square(ReachCm / ReferenceReachCm);
	const int32 NumSpots = FMath::Clamp(FMath::RoundToInt(NumEarsAtTwelveMetres * AreaShare), 0, MaxEars);
	const float FirstAngle = M_Random.FRandRange(0.f, UE_TWO_PI);
	for (int32 Index = 0; Index < NumSpots; ++Index)
	{
		const float Share = FMath::Sqrt((Index + 0.5f) / NumSpots);
		const float Radius = FMath::Lerp(MoundRadiusCm, ReachCm, Share);
		const float Angle = FirstAngle + Index * GoldenAngle;
		FSpot& Spot = M_Spots.AddDefaulted_GetRef();
		Spot.Location = GetActorLocation() + FVector(
			FMath::Cos(Angle) * Radius + M_Random.FRandRange(-SpotJitterCm, SpotJitterCm),
			FMath::Sin(Angle) * Radius + M_Random.FRandRange(-SpotJitterCm, SpotJitterCm), 0.f);
		Spot.Yaw = M_Random.FRandRange(0.f, 360.f);
		Spot.Scale = FMath::Lerp(ScaleAtMound, ScaleAtRim, Share) * M_Random.FRandRange(1.f - ScaleSpread, 1.f + ScaleSpread);
		Spot.Variant = M_Random.RandHelper(EarMeshes.Num());
	}
}

void AWarsawGrainBloom::CreateEarComponents()
{
	if (not M_Ears.IsEmpty())
	{
		return;
	}
	for (UStaticMesh* const Mesh : EarMeshes)
	{
		UInstancedStaticMeshComponent* const Component = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		Component->SetupAttachment(M_Root);
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->SetNumCustomDataFloats(WarsawGrainBloom::NumCustomData);
		Component->RegisterComponent();
		M_Ears.Add(Component);
	}
}

void AWarsawGrainBloom::Poll()
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetGrowth();
	if (Growth == nullptr)
	{
		return;
	}
	for (FSpot& Spot : M_Spots)
	{
		const bool bIsCovered = Growth->IsCovered(Spot.Location);
		if (bIsCovered && Spot.Instance == INDEX_NONE)
		{
			RaiseEar(Spot);
		}
		if (not bIsCovered && Spot.Instance != INDEX_NONE && not Spot.bIsDead)
		{
			// A shell tore the ground open under it.
			KillEar(Spot, 0.f);
		}
	}
}

void AWarsawGrainBloom::RaiseEar(FSpot& Spot)
{
	using namespace WarsawGrainBloom;
	if (not M_Ears.IsValidIndex(Spot.Variant) || not IsValid(M_Ears[Spot.Variant]))
	{
		return;
	}
	FPurpleDeathTerrainProbe Probe;
	Probe.SetWorld(GetWorld());
	Probe.Ignore(*this);
	Spot.Location.Z = Probe.GetGroundAt(Spot.Location) + UWarsawBloomFooting::LiftCm;
	const FRotator Turn(M_Random.FRandRange(-MaxTiltDegrees, MaxTiltDegrees), Spot.Yaw,
	                    M_Random.FRandRange(-MaxTiltDegrees, MaxTiltDegrees));
	UInstancedStaticMeshComponent& Component = *M_Ears[Spot.Variant];
	Spot.Instance = Component.AddInstance(FTransform(Turn, Spot.Location, FVector(Spot.Scale)), true);
	SetLife(Component, Spot.Instance, GetNow(), EarGrowSeconds * M_Random.FRandRange(0.8f, 1.4f));
	++M_NumEars;
}

void AWarsawGrainBloom::KillEar(FSpot& Spot, const float AfterSeconds) const
{
	Spot.bIsDead = true;
	SetDeath(*M_Ears[Spot.Variant], Spot.Instance, GetNow() + AfterSeconds, WarsawGrainBloom::EarWitherSeconds);
}

void AWarsawGrainBloom::Wither()
{
	using namespace WarsawGrainBloom;
	GetWorldTimerManager().ClearTimer(M_PollTimer);
	if (bM_HasMound)
	{
		SetDeath(*M_Mound, 0, GetNow(), MoundWitherSeconds);
	}
	M_Footing->Clear();
	for (FSpot& Spot : M_Spots)
	{
		if (Spot.Instance == INDEX_NONE || Spot.bIsDead)
		{
			continue;
		}
		const float Distance = FVector::Dist2D(Spot.Location, GetActorLocation());
		KillEar(Spot, WitherStartSeconds + Distance / WitherCmPerSecond);
	}
}

float AWarsawGrainBloom::GetNow() const
{
	return GetWorld()->GetTimeSeconds();
}

const UPurpleDeathGrowthSubsystem* AWarsawGrainBloom::GetGrowth() const
{
	return GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
}

void AWarsawGrainBloom::SetLife(UInstancedStaticMeshComponent& Component, const int32 Instance, const float Birth,
                                const float GrowSeconds)
{
	using namespace WarsawGrainBloom;
	(void)Component.SetCustomDataValue(Instance, BirthIndex, Birth, false);
	(void)Component.SetCustomDataValue(Instance, GrowSecondsIndex, GrowSeconds, false);
	SetDeath(Component, Instance, NeverDies, 1.f);
}

void AWarsawGrainBloom::SetDeath(UInstancedStaticMeshComponent& Component, const int32 Instance, const float Death,
                                 const float WitherSeconds)
{
	using namespace WarsawGrainBloom;
	(void)Component.SetCustomDataValue(Instance, DeathIndex, Death, false);
	(void)Component.SetCustomDataValue(Instance, WitherSecondsIndex, WitherSeconds, true);
}
