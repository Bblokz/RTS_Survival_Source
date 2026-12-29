// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WallRowProbe.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Game/Net/Resume/RTSFacetReadback.h"

DEFINE_LOG_CATEGORY_STATIC(LogWallRowProbe, Log, All);

namespace WallRowProbePrivate
{
	constexpr float TankShell = 221.4f;
	constexpr float Fatal = 1000000.f;
	constexpr int32 PerKind = 12;
	constexpr double FirstSeconds = 20.;
	constexpr double StepSeconds = 6.;
	// Two rounds of shells, then the first of every kind is destroyed.
	constexpr int32 FatalRound = 2;
	constexpr int32 Rounds = 3;

	const TPair<ERTSNetFacet, const TCHAR*> Rows[] =
	{
		{ERTSNetFacet::Dead, TEXT("dead")}, {ERTSNetFacet::Holes, TEXT("holes")}, {ERTSNetFacet::MoreHoles, TEXT("more")},
		{ERTSNetFacet::Breaches, TEXT("breaches")}, {ERTSNetFacet::ChunkMask, TEXT("chunks")}
	};
}

bool UWallRowProbe::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("RTSWallRows"));
}

TStatId UWallRowProbe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWallRowProbe, STATGROUP_Tickables);
}

void UWallRowProbe::Choose()
{
	TArray<ADestructableEnvActor*> Kinds[3];
	int32 WithSections = 0;
	for (TActorIterator<ADestructableEnvActor> It(GetWorld()); It; ++It)
	{
		for (const UActorComponent* const Component : It->GetComponents())
		{
			WithSections += Component != nullptr && Component->GetClass()->GetName() == TEXT("RuinSectionComponent") ? 1 : 0;
		}
		if (not It->IsUnitAlive() || It->IsHidden() || not It->GetActorEnableCollision() || It->GetCurrentHealth() <= 0.f)
		{
			continue;
		}
		const bool bHoles = It->FindComponentByClass<UWallHoleDamageComponent>() != nullptr;
		const bool bChunks = It->FindComponentByClass<UWallChunkDamageComponent>() != nullptr;
		// -RTSWallRowsClass=BP_ParisHaus_P2: walls with holes are then only taken from classes that start like this.
		FString Wanted;
		if (bHoles && FParse::Value(FCommandLine::Get(), TEXT("RTSWallRowsClass="), Wanted) && not It->GetClass()->GetName().StartsWith(Wanted))
		{
			continue;
		}
		Kinds[bHoles ? 0 : bChunks ? 1 : 2].Add(*It);
	}
	UE_LOG(LogWallRowProbe, Display, TEXT("RTS_WALLROWS FOUND holes=%d chunks=%d plain=%d with_sections=%d"), Kinds[0].Num(),
	       Kinds[1].Num(), Kinds[2].Num(), WithSections);
	for (TArray<ADestructableEnvActor*>& Kind : Kinds)
	{
		Kind.Sort([](const ADestructableEnvActor& A, const ADestructableEnvActor& B) { return A.GetName() < B.GetName(); });
		for (int32 Index = 0; Index < WallRowProbePrivate::PerKind; ++Index)
		{
			// Spread over the list, so that it is not three times the same thing; the empty place keeps the numbers.
			const int32 Pick = Index * Kind.Num() / WallRowProbePrivate::PerKind;
			M_Subjects.Add(Kind.IsValidIndex(Pick) ? Kind[Pick] : nullptr);
		}
	}
}

void UWallRowProbe::HitAll(const int32 Round) const
{
	using namespace WallRowProbePrivate;
	for (int32 Index = 0; Index < M_Subjects.Num(); ++Index)
	{
		ADestructableEnvActor* const Subject = M_Subjects[Index].Get();
		const bool bIsFatal = Round == FatalRound;
		if (not IsValid(Subject) || (bIsFatal && Index % 3 != 0))
		{
			continue;
		}
		const FBox Bounds = Subject->GetComponentsBoundingBox();
		FHitResult Hit;
		Hit.ImpactPoint = FVector(Bounds.Max.X, FMath::Lerp(Bounds.Min.Y, Bounds.Max.Y, 0.35 + 0.3 * Round),
		                          FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, 0.5));
		Hit.Location = Hit.ImpactPoint;
		Hit.ImpactNormal = FVector::ForwardVector;
		const float Damage = bIsFatal ? Fatal : TankShell;
		const FPointDamageEvent Event(Damage, Hit, -FVector::ForwardVector, nullptr);
		static_cast<AActor*>(Subject)->TakeDamage(Damage, Event, nullptr, nullptr);
	}
}

void UWallRowProbe::LogAll(const TCHAR* const When) const
{
	using namespace WallRowProbePrivate;
	for (int32 Index = 0; Index < M_Subjects.Num(); ++Index)
	{
		ADestructableEnvActor* const Subject = M_Subjects[Index].Get();
		FString Line;
		for (const TPair<ERTSNetFacet, const TCHAR*>& Row : Rows)
		{
			TArray<uint8> Bytes;
			const bool bHas = IsValid(Subject) && FRTSFacetReadback::Read(*Subject, Row.Key, Bytes);
			Line += FString::Printf(TEXT(" %s=%s"), Row.Value, bHas ? *BytesToHex(Bytes.GetData(), Bytes.Num()) : TEXT("-"));
		}
		if (IsValid(Subject))
		{
			// What stands there, and whether a unit may walk where it stood.
			FNavLocation Found;
			const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			const bool bIsFree = Navigation != nullptr
				&& Navigation->ProjectPointToNavigation(Subject->GetActorLocation(), Found, FVector(60., 60., 300.));
			const TInlineComponentArray<UStaticMeshComponent*> Meshes(Subject);
			Line += FString::Printf(TEXT(" meshes=%d top=%.0f nav=%d"), Meshes.Num(), Subject->GetComponentsBoundingBox().Max.Z, bIsFree);
		}
		UE_LOG(LogWallRowProbe, Display, TEXT("RTS_WALLROWS %s i=%d %s class=%s health=%.1f alive=%d hidden=%d%s"), When, Index,
		       *GetNameSafe(Subject), IsValid(Subject) ? *Subject->GetClass()->GetName() : TEXT("-"),
		       IsValid(Subject) ? Subject->GetCurrentHealth() : 0.f, IsValid(Subject) && Subject->IsUnitAlive(),
		       IsValid(Subject) && Subject->IsHidden(), *Line);
	}
}

void UWallRowProbe::Tick(const float DeltaTime)
{
	using namespace WallRowProbePrivate;
	Super::Tick(DeltaTime);
	const UWorld* const World = GetWorld();
	if (World == nullptr || not World->HasBegunPlay() || M_Step > Rounds + 1)
	{
		return;
	}
	const bool bIsGuest = World->GetNetMode() == NM_Client;
	if (M_Step == 0)
	{
		Choose();
		LogAll(TEXT("start"));
		++M_Step;
	}
	// The host waits for its guest: rows sent before are no proof.
	if (not bIsGuest && World->GetNumPlayerControllers() < 2)
	{
		return;
	}
	M_Seconds += DeltaTime;
	if (M_Seconds < FirstSeconds + (M_Step - 1) * StepSeconds)
	{
		return;
	}
	if (M_Step > 1)
	{
		LogAll(*FString::Printf(TEXT("round%d"), M_Step - 2));
	}
	if (not bIsGuest && M_Step <= Rounds)
	{
		HitAll(M_Step - 1);
	}
	++M_Step;
}

#else

bool UWallRowProbe::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UWallRowProbe::Tick(float DeltaTime) { Super::Tick(DeltaTime); }
TStatId UWallRowProbe::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UWallRowProbe, STATGROUP_Tickables); }

#endif
