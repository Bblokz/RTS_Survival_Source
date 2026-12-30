// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_LayArtery.h"

#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "PDAbility_LayArteryTrail.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDRootRunner.h"

namespace PDAbilityLayArteryStatics
{
	// Beside the Reclaimer's 0.55 while it drags a wreck: 36 km/h becomes about 22.
	constexpr float SpeedShare = 0.6f;
	// About one artery mesh apart at the size it is drawn.
	constexpr float PointSpacingCm = 300.f;
	// Further than this between two patches, as after it was under ground, and the strand is broken.
	constexpr float JoinMaxCm = 700.f;
	// A strand about two cells of the growth wide.
	constexpr float PatchRadiusCm = 200.f;
	// PurpleDeathBase.md proposes about 20 s for loose patches; the owner has not confirmed it.
	constexpr float LifeSeconds = 20.f;
	constexpr float RiseSeconds = 1.2f;
	constexpr float SinkSeconds = 3.f;
	// More than one worm lays in its whole life time at full speed.
	constexpr int32 MaxPoints = 64;
	// Higher or lower than this a unit does not touch a patch, as for the growth: a bridge.
	constexpr float TouchHeightCm = 400.f;

	constexpr float LaySeconds = 0.15f;
	// From its hull back to the end of its tail (SK_PD_RootRunner), when the mesh has neither socket nor bone.
	constexpr float TailOffsetCm = 900.f;
	constexpr float TraceUpCm = 300.f;
	constexpr float TraceDownCm = 1000.f;
	// A socket that may be added later, else the last bone of the tail.
	const TCHAR* const TailSocket = TEXT("ArteryOut");
	const TCHAR* const TailBone = TEXT("spine_01");
}

namespace
{
	const FPDAbilityRegistrar GRegisterPDLayArtery(
		[](const AActor& Actor) { return Actor.IsA<APDRootRunner>(); },
		[]() -> UClass* { return UPDAbility_LayArtery::StaticClass(); });
}

float PDAbilityLayArteryRules::GetSpeedShare()
{
	return PDAbilityLayArteryStatics::SpeedShare;
}

float PDAbilityLayArteryRules::GetLaySeconds()
{
	return PDAbilityLayArteryStatics::LaySeconds;
}

bool PDAbilityLayArteryRules::GetShouldLayPoint(const TOptional<FVector>& LastLaid, const FVector& Place)
{
	return not LastLaid.IsSet()
		|| FVector::DistSquared2D(LastLaid.GetValue(), Place) >= FMath::Square(PDAbilityLayArteryStatics::PointSpacingCm);
}

bool PDAbilityLayArteryRules::GetShouldJoin(const FVector& From, const FVector& To)
{
	return FVector::DistSquared(From, To) <= FMath::Square(PDAbilityLayArteryStatics::JoinMaxCm);
}

float PDAbilityLayArteryRules::GetSunkShare(const float AgeSeconds)
{
	using namespace PDAbilityLayArteryStatics;
	if (AgeSeconds < RiseSeconds)
	{
		return FMath::Clamp(1.f - AgeSeconds / RiseSeconds, 0.f, 1.f);
	}
	return FMath::Clamp((AgeSeconds - (LifeSeconds - SinkSeconds)) / SinkSeconds, 0.f, 1.f);
}

bool PDAbilityLayArteryRules::GetIsWithered(const float AgeSeconds)
{
	return AgeSeconds >= PDAbilityLayArteryStatics::LifeSeconds;
}

bool PDAbilityLayArteryRules::GetIsInPatch(const FVector& Centre, const FVector& Place)
{
	using namespace PDAbilityLayArteryStatics;
	return FVector::DistSquared2D(Centre, Place) <= FMath::Square(PatchRadiusCm)
		&& FMath::Abs(Place.Z - Centre.Z) < TouchHeightCm;
}

int32 PDAbilityLayArteryRules::GetNumToDrop(const int32 NumPoints)
{
	return FMath::Max(NumPoints - PDAbilityLayArteryStatics::MaxPoints, 0);
}

float PDAbilityLayArteryRules::GetLifeSeconds()
{
	return PDAbilityLayArteryStatics::LifeSeconds;
}

float PDAbilityLayArteryRules::GetSinkSeconds()
{
	return PDAbilityLayArteryStatics::SinkSeconds;
}

float PDAbilityLayArteryRules::GetPatchRadiusCm()
{
	return PDAbilityLayArteryStatics::PatchRadiusCm;
}

FText UPDAbility_LayArtery::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "LayArteryName", "Lay Artery");
}

FText UPDAbility_LayArtery::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "LayArteryDescription",
	                 "Drives slower and leaves an artery of living growth behind. The artery withers after a short while. "
	                 "Press again to stop.");
}

bool UPDAbility_LayArtery::CanActivate(const FVector& Point, const AActor* Target) const
{
	APDRootRunner* const Runner = GetRootRunner();
	return IsValid(Runner) && Runner->IsUnitAlive() && Runner->GetIsOnGround();
}

void UPDAbility_LayArtery::BeginPlay()
{
	Super::BeginPlay();
	if (not FApp::CanEverRender())
	{
		return;
	}
	// Loaded when the unit appears, so the first use does not stop a frame.
	M_ArteryMesh = FPurpleDeathMeshes::Find(TEXT("SM_PD_ArterySegment"));
	M_ArterySecondMesh = FPurpleDeathMeshes::Find(TEXT("SM_PD_ArterySegment_B"));
}

bool UPDAbility_LayArtery::DoAbility(const FVector& Point, AActor* Target)
{
	APDRootRunner* const Runner = GetRootRunner();
	UWorld* const World = GetWorld();
	if (not IsValid(Runner) || not IsValid(World) || not EnsureTrail())
	{
		return false;
	}
	M_LastLaid.Reset();
	Runner->SetMobilityRestriction(this, PDAbilityLayArteryRules::GetSpeedShare(), 1.f);
	SetAbilityActive(true);
	World->GetTimerManager().SetTimer(M_LayTimer, this, &UPDAbility_LayArtery::UpdateLaying,
	                                  PDAbilityLayArteryRules::GetLaySeconds(), true);
	UpdateLaying();
	return true;
}

void UPDAbility_LayArtery::OnDeactivated()
{
	UWorld* const World = GetWorld();
	if (IsValid(World))
	{
		World->GetTimerManager().ClearTimer(M_LayTimer);
	}
	if (APDAbility_LayArteryTrail* const Trail = M_Trail.Get())
	{
		Trail->Close();
	}
	M_Trail.Reset();
	APDRootRunner* const Runner = GetRootRunner();
	// A dead or removed worm does not drive again, and a world that is torn down has no unit data left to ask.
	if (IsValid(World) && not World->bIsTearingDown && IsValid(Runner) && not Runner->IsActorBeingDestroyed()
		&& Runner->IsUnitAlive())
	{
		Runner->ClearMobilityRestriction(this);
	}
}

void UPDAbility_LayArtery::UpdateLaying()
{
	APDRootRunner* const Runner = GetRootRunner();
	// It lies dead for a while before it is removed.
	if (not IsValid(Runner) || not Runner->IsUnitAlive())
	{
		StopAbility();
		return;
	}
	FVector Ground;
	if (not Runner->GetIsOnGround() || not GetGroundBehind(*Runner, Ground)
		|| not PDAbilityLayArteryRules::GetShouldLayPoint(M_LastLaid, Ground) || not EnsureTrail())
	{
		return;
	}
	M_LastLaid = Ground;
	M_Trail->AddPoint(Ground);
}

APDRootRunner* UPDAbility_LayArtery::GetRootRunner() const
{
	return Cast<APDRootRunner>(GetOwner());
}

bool UPDAbility_LayArtery::GetGroundBehind(const APDRootRunner& Runner, FVector& OutGround) const
{
	using namespace PDAbilityLayArteryStatics;
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FVector Tail = Runner.GetActorLocation() - Runner.GetActorForwardVector() * TailOffsetCm;
	// Not any mesh of the actor: the invisible one that weapons hit never leaves its reference pose.
	const UPDWormAnimInstance* const Body = Runner.GetWormBody();
	if (const USkeletalMeshComponent* const Mesh = IsValid(Body) ? Body->GetSkelMeshComponent() : nullptr)
	{
		const FName Out(Mesh->DoesSocketExist(TailSocket) ? TailSocket : TailBone);
		if (Mesh->DoesSocketExist(Out))
		{
			Tail = Mesh->GetSocketLocation(Out);
		}
	}
	// From the height of the tail, not of the hull: nine metres down a slope they differ.
	const FVector From = Tail + FVector(0.f, 0.f, TraceUpCm);
	const FVector To = Tail - FVector(0.f, 0.f, TraceDownCm);
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDLayArtery), false, &Runner);
	// The ground as the growth finds it, streets and rubble included.
	bool bHit = World->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	if (not bHit || Hit.bStartPenetrating)
	{
		bHit = World->LineTraceSingleByChannel(Hit, From, To, COLLISION_TRACE_LANDSCAPE, Params);
	}
	if (not bHit || Hit.bStartPenetrating)
	{
		return false;
	}
	OutGround = Hit.ImpactPoint;
	return true;
}

bool UPDAbility_LayArtery::EnsureTrail()
{
	if (M_Trail.IsValid())
	{
		return true;
	}
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDAbility_LayArteryTrail* const Trail = World->SpawnActor<APDAbility_LayArteryTrail>(
		FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
	if (not IsValid(Trail))
	{
		return false;
	}
	Trail->Setup(GetOwnerPlayer(), M_ArteryMesh, M_ArterySecondMesh);
	M_Trail = Trail;
	return true;
}
