// Copyright (C) Bas Blokzijl - All rights reserved.

// Dust, sounds, camera shake and rubble of falling wall sections; the assets come from a URuinFallSettings.

#include "WallSectionFallSubsystem.h"

#include "Algo/Sort.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraComponentSettings.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSVehicleWreckShakeSubsystem.h"
#include "RTS_Survival/Weapons/ImpactVfxAuthoring/ImpactVfxSpriteScale.h"
#include "WallDamageShared.h"
#include "WallFallSettings.h"

namespace WallSectionFallEffectConstants
{
	// Dust: so many at most within the time one of them is thick.
	constexpr int32 MaxPuffs = 18;
	constexpr int32 MaxClouds = 18;
	constexpr double DustSeconds = 2.;
	constexpr double EffectDistance = 16000.;
	constexpr double CloudSpacing = 260.;
	// Square metres of wall.
	constexpr float VeilArea = 3.f;
	constexpr float MediumArea = 8.f;
	constexpr float LargeArea = 26.f;
	constexpr float HeapArea = 3.5f;
	constexpr float StoneArea = 0.7f;
	constexpr int32 MaxStones = 9;
	constexpr int32 MaxInstancesPerMesh = 1200;
	constexpr double GroundTraceUp = 300.;
	constexpr double GroundTraceDown = 2500.;
}

bool UWallSectionFallSubsystem::GetIsNearCamera(const FVector& Place) const
{
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	return IsValid(Player) && IsValid(Player->PlayerCameraManager)
		&& FVector::DistSquared(Player->PlayerCameraManager->GetCameraLocation(), Place)
		< FMath::Square(WallSectionFallEffectConstants::EffectDistance);
}

float UWallSectionFallSubsystem::FindGround(const FVector& Place, const float Fallback) const
{
	using namespace WallSectionFallEffectConstants;
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Place + FVector(0., 0., GroundTraceUp), Place - FVector(0., 0., GroundTraceDown),
	                                                       COLLISION_TRACE_LANDSCAPE, FCollisionQueryParams(SCENE_QUERY_STAT(WallSectionGround), false));
	return bHit ? static_cast<float>(Hit.ImpactPoint.Z) : Fallback;
}

void UWallSectionFallSubsystem::SpawnDust(const URuinFallSettings& Look, const FRuinDust& Dust, const FVector& Place, const float Scale,
                                          const bool bIsLarge)
{
	using namespace WallSectionFallEffectConstants;
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<double>& Times = bIsLarge ? M_CloudTimes : M_PuffTimes;
	Times.RemoveAll([Now](const double Time) { return Now - Time > DustSeconds; });
	if (not IsValid(Dust.System) || Times.Num() >= (bIsLarge ? MaxClouds : MaxPuffs) || not GetIsNearCamera(Place))
	{
		return;
	}
	Times.Add(Now);
	// Never turned: the wind in it blows in the map's direction.
	UNiagaraComponent* const Cloud = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(), Dust.System, Place, FRotator::ZeroRotator, FVector(Scale * Dust.Scale), true, true, ENCPoolMethod::AutoRelease);
	if (not IsValid(Cloud))
	{
		return;
	}
	// The dust material reads its colour there; the last number says that one was given.
	Cloud->SetCustomPrimitiveDataVector4(0, FVector4(Look.DustColour.R, Look.DustColour.G, Look.DustColour.B, 1.));
	for (const TPair<FName, FLinearColor>& Colour : Dust.Colours)
	{
		Cloud->SetVariableLinearColor(Colour.Key, Colour.Value);
	}
	for (const TPair<FName, float>& Number : Dust.Numbers)
	{
		Cloud->SetVariableFloat(Number.Key, Number.Value);
	}
	for (const TPair<FName, bool>& Switch : Dust.Switches)
	{
		Cloud->SetVariableBool(Switch.Key, Switch.Value);
	}
}

void UWallSectionFallSubsystem::SpawnGroundSmoke(URuinFallSettings& Look, const FBox& Box, const float GroundZ,
                                                const float PieceArea, const float SectionArea, const float Speed,
                                                const EWallGroundSmokeImpact Impact, double& CloudsOwed)
{
	UWallFallSettings* const WallLook = Cast<UWallFallSettings>(&Look);
	if (not IsValid(WallLook) || not Box.IsValid || GetWorld()->bIsTearingDown)
	{
		return;
	}
	const FWallGroundSmoke& Settings = WallLook->GroundSmoke;
	const double Now = GetWorld()->GetTimeSeconds();
	M_GroundSmokeExpiries.RemoveAll([Now](const double Expiry) { return Expiry <= Now; });
	const int32 CloudsAlive = M_GroundSmokeExpiries.Num() + M_GroundSmokeQueue.Num();
	const FWallGroundSmokePlan Plan = FWallGroundSmoke::GetPlan(Settings, PieceArea, SectionArea, Speed,
	                                                          Impact, CloudsAlive, CloudsOwed);
	if (Plan.Count == 0)
	{
		return;
	}

	const bool bCollapse = Impact == EWallGroundSmokeImpact::Collapse;
	constexpr float MaxFinite = TNumericLimits<float>::Max();
	const double Spread = FMath::Min(FMath::Max(Settings.Spread, 0.f), MaxFinite);
	const double DelaySetting = bCollapse ? Settings.CollapseSeconds : Settings.MaxDelay;
	const double MaxDelay = FMath::Min(FMath::Max(DelaySetting, 0.), static_cast<double>(MaxFinite));
	const FVector Middle = Box.GetCenter();
	const FVector Half = Box.GetExtent() * Spread;
	const bool bAlongX = Half.X >= Half.Y;
	const double SweepDirection = FMath::RandBool() ? 1. : -1.;
	constexpr double AcrossJitter = 0.5;
	constexpr double SlotJitter = 0.35;
	constexpr double MinDelayFraction = 0.5;
	int32 Queued = 0;
	for (int32 Index = 0; Index < Plan.Count; ++Index)
	{
		const double Slot = Index + 0.5 + FMath::FRandRange(-SlotJitter, SlotJitter);
		const double Along = SweepDirection * (2. * Slot / Plan.Count - 1.);
		double Across = FMath::FRandRange(-AcrossJitter, AcrossJitter);
		if (bCollapse)
		{
			// Alternate between both sides of the footprint as the smoke moves along it.
			const double Side = Index % 2 == 0 ? SweepDirection : -SweepDirection;
			Across = Plan.Count == 1 ? 0. : Across + Side * AcrossJitter;
		}
		FVector Place(Middle.X + Half.X * (bAlongX ? Along : Across),
		              Middle.Y + Half.Y * (bAlongX ? Across : Along), GroundZ);
		Place.Z = FindGround(Place, GroundZ);
		if (not GetIsNearCamera(Place))
		{
			continue;
		}
		const double Sequence = Index == 0 || bCollapse ? Index : Index - 1 + FMath::FRandRange(MinDelayFraction, 1.);
		const double Delay = Index == 0 ? 0. : MaxDelay * Sequence / (Plan.Count - 1);
		FWallQueuedGroundSmoke& Smoke = M_GroundSmokeQueue.AddDefaulted_GetRef();
		Smoke.Settings = WallLook;
		Smoke.Place = Place;
		Smoke.SpawnAt = Now + Delay;
		Smoke.Scale = Plan.Scale;
		Smoke.AliveSeconds = Settings.AliveSeconds;
		++Queued;
	}
	if (Queued > 0)
	{
		Algo::SortBy(M_GroundSmokeQueue, &FWallQueuedGroundSmoke::SpawnAt, TGreater<double>());
	}
}

void UWallSectionFallSubsystem::TickGroundSmoke()
{
	if (M_GroundSmokeQueue.IsEmpty() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	while (not M_GroundSmokeQueue.IsEmpty() && M_GroundSmokeQueue.Last().SpawnAt <= Now)
	{
		const FWallQueuedGroundSmoke Smoke = M_GroundSmokeQueue.Pop(EAllowShrinking::No);
		SpawnGroundSmokeCloud(Smoke, Now);
	}
}

void UWallSectionFallSubsystem::SpawnGroundSmokeCloud(const FWallQueuedGroundSmoke& Smoke, const double Now)
{
	const UWallFallSettings* const Settings = Smoke.Settings.Get();
	if (not IsValid(Settings) || GetWorld()->bIsTearingDown || not GetIsNearCamera(Smoke.Place))
	{
		return;
	}
	UNiagaraSystem* const System = Settings->GroundSmoke.System.Get();
	if (not IsValid(System) || not FNiagaraComponentSettings::IsSystemAllowedToRun(System))
	{
		return;
	}
	constexpr bool bAutoDestroy = true;
	constexpr bool bAutoActivate = false;
	// Keep the slot reserved while the queue entry turns into a component.
	const double Expiry = Now + Smoke.AliveSeconds;
	M_GroundSmokeExpiries.Add(Expiry);
	UNiagaraComponent* const Cloud = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(), System, Smoke.Place, FRotator::ZeroRotator, FVector(Smoke.Scale), bAutoDestroy, bAutoActivate,
		ENCPoolMethod::AutoRelease);
	if (not IsValid(Cloud))
	{
		M_GroundSmokeExpiries.RemoveSingleSwap(Expiry, EAllowShrinking::No);
		return;
	}
	// Sprites read this override from the first activation. Niagara owns the component from here.
	ImpactVfxSpriteScale::ApplyImpactScale(*Cloud, FVector(Smoke.Scale));
	constexpr bool bReset = true;
	Cloud->Activate(bReset);
}

void UWallSectionFallSubsystem::TickDust(FWallActiveFall& Fall, const float DeltaTime)
{
	using namespace WallSectionFallEffectConstants;
	Fall.DustWait -= DeltaTime;
	if (Fall.DustWait > 0.f)
	{
		return;
	}
	constexpr bool bIsLarge = false;
	const URuinFallSettings& Look = *Fall.Look;
	if (Fall.Motion.GetIsCracking())
	{
		// Out of the joints at its edge.
		Fall.DustWait = FMath::FRandRange(0.1f, 0.2f);
		const FVector Share(FMath::FRand(), FMath::FRand(), FMath::FRand() * 0.8f);
		SpawnDust(Look, Look.CrackPuff, Fall.StoodIn.Min + Fall.StoodIn.GetSize() * Share, FMath::FRandRange(0.6f, 1.1f), bIsLarge);
		return;
	}
	Fall.DustWait = 0.16f;
	int32 Moving = INDEX_NONE;
	for (int32 Piece = 0; Piece < Fall.Motion.Num(); ++Piece)
	{
		// A different one every time.
		const int32 Candidate = (Piece + FMath::RandHelper(Fall.Motion.Num())) % Fall.Motion.Num();
		Moving = Moving == INDEX_NONE && Fall.Motion.GetIsMoving(Candidate) ? Candidate : Moving;
	}
	if (Moving == INDEX_NONE || Fall.Area < VeilArea)
	{
		return;
	}
	// Torn along behind it: the piece itself stays in view.
	const FBox Box = Fall.Motion.GetWorldBox(Moving);
	const FVector Behind = Box.GetCenter() - Fall.Direction * Box.GetExtent().Size2D() * 0.7;
	SpawnDust(Look, Look.FallVeil, Behind, FMath::FRandRange(0.7f, 1.1f), bIsLarge);
}

void UWallSectionFallSubsystem::SpawnBank(const URuinFallSettings& Look, const FBox& Box, const float GroundZ, const int32 MaxClouds, const float Scale)
{
	using namespace WallSectionFallEffectConstants;
	const bool bAlongX = Box.GetSize().X > Box.GetSize().Y;
	const double Length = FMath::Max(Box.GetSize().X, Box.GetSize().Y);
	const int32 Clouds = FMath::Clamp(FMath::RoundToInt32(Length / CloudSpacing), 1, FMath::Max(1, MaxClouds));
	constexpr bool bIsLarge = true;
	for (int32 Index = 0; Index < Clouds; ++Index)
	{
		const double Along = (Index + 0.5) / Clouds;
		const double Across = FMath::FRandRange(0.3f, 0.7f);
		const FVector Place(FMath::Lerp(Box.Min.X, Box.Max.X, bAlongX ? Along : Across),
		                    FMath::Lerp(Box.Min.Y, Box.Max.Y, bAlongX ? Across : Along), GroundZ + 20.);
		SpawnDust(Look, Look.ImpactCloud, Place, Scale, bIsLarge);
	}
}

void UWallSectionFallSubsystem::PlayLayer(const URuinFallSettings& Look, const float Area, TObjectPtr<USoundBase> FRuinFallSounds::* Layer,
                                          USoundConcurrency* const Limit, const FVector& Place, const float Volume) const
{
	const FRuinFallSounds* const Sounds = Look.FindSounds(Area);
	USoundBase* const Sound = Sounds != nullptr ? (Sounds->*Layer).Get() : nullptr;
	if (not IsValid(Sound))
	{
		return;
	}
	const float Pitch = FMath::FRandRange(0.92f, 1.06f);
	if (Layer != &FRuinFallSounds::Trickle)
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, Place, FRotator::ZeroRotator, Sounds->Volume * Volume, Pitch, 0.f,
		                                      Look.Attenuation, Limit);
		return;
	}
	// A long recording of running rubble: any part of it, dying away from the start.
	constexpr float LatestStart = 14.f;
	constexpr float DieAwaySeconds = 5.f;
	UAudioComponent* const Running = UGameplayStatics::SpawnSoundAtLocation(GetWorld(), Sound, Place, FRotator::ZeroRotator,
	                                                                        Sounds->Volume * Volume, Pitch, FMath::FRandRange(0.f, LatestStart),
	                                                                        Look.Attenuation, Limit);
	if (IsValid(Running))
	{
		Running->FadeOut(DieAwaySeconds, 0.f);
	}
}

void UWallSectionFallSubsystem::Shake(const FBox& Box, const float Area) const
{
	using namespace WallSectionFallEffectConstants;
	const EVehicleWreckShakeWeight Weight = Area >= LargeArea ? EVehicleWreckShakeWeight::Medium : EVehicleWreckShakeWeight::Light;
	URTSVehicleWreckShakeSubsystem::RequestWreckShake(this, Box, Weight, Area >= MediumArea ? 0.8f : 0.4f);
}

void UWallSectionFallSubsystem::ThrowStones(const URuinFallSettings& Look, const FBox& Box, const float GroundZ, const float Area,
                                            const FVector& Direction) const
{
	if (Look.RubbleMeshes.IsEmpty() || not IsValid(M_Stage) || not GetIsNearCamera(Box.GetCenter()))
	{
		return;
	}
	constexpr int32 MostStones = 9;
	// From the lower part only: a piece that lands on its edge reaches high into the air.
	FBox Low = Box;
	Low.Max.Z = FMath::Min(Low.Max.Z, GroundZ + 140.);
	Low.Min.Z = FMath::Min(Low.Min.Z, Low.Max.Z - 20.);
	TArray<FWallDebrisPiece> Stones;
	const int32 Count = FMath::Clamp(FMath::RoundToInt32(Area * 2.f), 2, MostStones);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Stones.Add(FWallDebrisPiece{FMath::RandPointInBox(Low), FMath::FRandRange(0.35f, 0.85f), FMath::RandHelper(Look.RubbleMeshes.Num())});
	}
	WallDamageShared::ThrowDebrisPieces(*M_Stage, Look.DebrisSystem, Look.RubbleMeshes, Stones, FQuat::Identity, Box.GetCenter(), Direction, 0.7f);
}

void UWallSectionFallSubsystem::AddRubble(UStaticMesh* const Mesh, const FTransform& Place, const float DrawDistance)
{
	if (not IsValid(Mesh) || GetStage() == nullptr)
	{
		return;
	}
	TObjectPtr<UInstancedStaticMeshComponent>& Instances = M_Rubble.FindOrAdd(Mesh);
	if (not IsValid(Instances))
	{
		Instances = NewObject<UInstancedStaticMeshComponent>(M_Stage, NAME_None, RF_Transient);
		Instances->SetStaticMesh(Mesh);
		Instances->SetMobility(EComponentMobility::Movable);
		Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Instances->SetCanEverAffectNavigation(false);
		Instances->SetGenerateOverlapEvents(false);
		Instances->SetReceivesDecals(false);
		Instances->SetCullDistances(FMath::RoundToInt32(DrawDistance * 0.8f), FMath::RoundToInt32(DrawDistance));
		Instances->SetupAttachment(M_Stage->GetRootComponent());
		Instances->RegisterComponent();
	}
	constexpr bool bWorldSpace = true;
	if (Instances->GetInstanceCount() < WallSectionFallEffectConstants::MaxInstancesPerMesh)
	{
		Instances->AddInstance(Place, bWorldSpace);
		return;
	}
	// The oldest stones move to the newest ruin.
	int32& Next = M_RubbleReuse.FindOrAdd(Mesh);
	Instances->UpdateInstanceTransform(Next, Place, bWorldSpace, true, true);
	Next = (Next + 1) % WallSectionFallEffectConstants::MaxInstancesPerMesh;
}

void UWallSectionFallSubsystem::LeaveRubble(const URuinFallSettings& Look, const FBox& Box, const float Area, const float Share,
                                            FRandomStream& Random)
{
	using namespace WallSectionFallEffectConstants;
	if (Share <= 0.f)
	{
		return;
	}
	const float Fallback = static_cast<float>(Box.Min.Z);
	const auto OnGround = [this, Fallback](const double X, const double Y)
	{
		return FVector(X, Y, FindGround(FVector(X, Y, Fallback), Fallback));
	};
	if (Area * Share >= HeapArea && not Look.HeapMeshes.IsEmpty())
	{
		UStaticMesh* const Heap = Look.HeapMeshes[Random.RandHelper(Look.HeapMeshes.Num())];
		const FVector Size = IsValid(Heap) ? Heap->GetBounds().BoxExtent * 2. : FVector::OneVector * 400.;
		const double Wide = FMath::Clamp(FMath::Sqrt(Box.GetSize().X * Box.GetSize().Y) / FMath::Max(100., (Size.X + Size.Y) / 2.), 0.25, 0.8);
		// Low: vehicles drive over it.
		const FVector Place = OnGround(Box.GetCenter().X, Box.GetCenter().Y) - FVector(0., 0., 8.);
		AddRubble(Heap, FTransform(FRotator(0., Random.FRandRange(0.f, 360.f), 0.), Place, FVector(Wide, Wide, Wide * 0.55)), Look.RubbleDrawDistance);
	}
	if (Look.RubbleMeshes.IsEmpty())
	{
		return;
	}
	const FVector Half = Box.GetExtent() * 1.25;
	const int32 Stones = FMath::Clamp(FMath::RoundToInt32(Area * Share / StoneArea), 1, MaxStones);
	for (int32 Index = 0; Index < Stones; ++Index)
	{
		// Thicker in the middle: the mean of two throws.
		const double X = Box.GetCenter().X + Half.X * (Random.FRandRange(-1.f, 1.f) + Random.FRandRange(-1.f, 1.f)) * 0.5;
		const double Y = Box.GetCenter().Y + Half.Y * (Random.FRandRange(-1.f, 1.f) + Random.FRandRange(-1.f, 1.f)) * 0.5;
		const FRotator Turn(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-25.f, 25.f));
		UStaticMesh* const Stone = Look.RubbleMeshes[Random.RandHelper(Look.RubbleMeshes.Num())];
		AddRubble(Stone, FTransform(Turn, OnGround(X, Y), FVector(Random.FRandRange(0.5f, 1.1f))), Look.RubbleDrawDistance);
	}
}

void UWallSectionFallSubsystem::PlayCollapse(const AActor& Ruin, URuinFallSettings& Look, const FBox& Box, const float Area)
{
	FRandomStream Random(GetTypeHash(FIntVector(Ruin.GetActorLocation())));
	const float GroundZ = FindGround(Box.GetCenter(), static_cast<float>(Box.Min.Z));
	FBox Foot = Box;
	Foot.Min.Z = GroundZ;
	LeaveRubble(Look, Foot, Area, 1.f, Random);
	if (Ruin.IsHidden() || GetStage() == nullptr)
	{
		return;
	}
	constexpr int32 MostClouds = 3;
	const FVector Middle = Box.GetCenter();
	PlayLayer(Look, Area, &FRuinFallSounds::Crack, Look.CrackConcurrency, Middle, 1.f);
	PlayLayer(Look, Area, &FRuinFallSounds::Impact, Look.ImpactConcurrency, Middle, 1.f);
	PlayLayer(Look, Area, &FRuinFallSounds::Trickle, Look.TrickleConcurrency, Middle, 1.f);
	SpawnBank(Look, Box, GroundZ, MostClouds, 1.f);
	constexpr float Speed = 0.f;
	double GroundSmokeOwed = 0.;
	SpawnGroundSmoke(Look, Foot, GroundZ, Area, Area, Speed, EWallGroundSmokeImpact::Collapse, GroundSmokeOwed);
	ThrowStones(Look, Box, GroundZ, Area, FVector::ZeroVector);
	Shake(Box, Area);
}
