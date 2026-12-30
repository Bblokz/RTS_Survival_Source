// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_LayArteryTrail.h"

#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "PDAbility_LayArtery.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace PDAbilityLayArteryTrailStatics
{
	constexpr float UpdateSeconds = 0.05f;
	// The growth's artery is made as thick as the way between two nests needs; a worm leaves a thin one.
	constexpr float CrossScale = 0.35f;
	constexpr float SunkCm = 90.f;
	constexpr int32 SecondShapeEvery = 3;
	// The stand-in when the artery mesh is not there, about as thick as the artery.
	constexpr float PlainCrossScale = 0.6f;
	const TCHAR* const PlainMeshPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	// Optional: a ground skin under the artery. Nothing is drawn while the asset does not exist.
	const TCHAR* const DecalPackage = TEXT("/Game/RTS_Survival/Units/PurpleDeath/RootRunner/MI_PD_ArteryTrailDecal");
	const TCHAR* const DecalPath =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/RootRunner/MI_PD_ArteryTrailDecal.MI_PD_ArteryTrailDecal");
	constexpr float DecalDepthCm = 120.f;
}

APDAbility_LayArteryTrail::APDAbility_LayArteryTrail()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* const Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void APDAbility_LayArteryTrail::Setup(const int32 OwnerPlayer, UStaticMesh* const Mesh, UStaticMesh* const SecondMesh)
{
	using namespace PDAbilityLayArteryTrailStatics;
	M_OwnerPlayer = OwnerPlayer;
	M_Mesh = Mesh;
	M_SecondMesh = SecondMesh;
	if (FApp::CanEverRender() && FPackageName::DoesPackageExist(DecalPackage))
	{
		M_DecalMaterial = LoadObject<UMaterialInterface>(nullptr, DecalPath);
	}
	GetWorldTimerManager().SetTimer(M_UpdateTimer, this, &APDAbility_LayArteryTrail::Update, UpdateSeconds, true);
}

void APDAbility_LayArteryTrail::AddPoint(const FVector& Ground)
{
	const UWorld* const World = GetWorld();
	if (bM_IsClosed || not IsValid(World))
	{
		return;
	}
	FArteryPoint Point;
	Point.Place = Ground;
	Point.LaidAt = World->GetTimeSeconds();
	const bool bJoins = not M_Points.IsEmpty() && PDAbilityLayArteryRules::GetShouldJoin(M_Points.Last().Place, Ground);
	if (bJoins && FApp::CanEverRender())
	{
		USplineMeshComponent* const Segment = MakeSegment(M_Points.Last().Place, Ground);
		if (M_Points.Num() > 1 && IsValid(Segment))
		{
			SmoothJoint(M_Points[M_Points.Num() - 2], M_Points.Last(), *Segment, Ground);
		}
		Point.Segment = Segment;
	}
	M_Points.Add(Point);
	LayDecal(Ground);
	LayLivingGrowth(Ground);
	for (int32 Drop = PDAbilityLayArteryRules::GetNumToDrop(M_Points.Num()); Drop > 0; --Drop)
	{
		RemoveOldest();
	}
}

void APDAbility_LayArteryTrail::Close()
{
	bM_IsClosed = true;
}

bool APDAbility_LayArteryTrail::GetIsOnTrail(const UWorld* const World, const FVector& Place, const int32 Player)
{
	if (not IsValid(World))
	{
		return false;
	}
	for (TActorIterator<APDAbility_LayArteryTrail> Trail(World); Trail; ++Trail)
	{
		const int32 TrailPlayer = Trail->M_OwnerPlayer;
		const bool bIsOfSide = TrailPlayer == Player || FRTSPlayers::AreAllied(TrailPlayer, Player);
		if (bIsOfSide && Trail->GetCovers(Place))
		{
			return true;
		}
	}
	return false;
}

bool APDAbility_LayArteryTrail::GetCovers(const FVector& Place) const
{
	return M_Points.ContainsByPredicate([&Place](const FArteryPoint& Point)
	{
		return PDAbilityLayArteryRules::GetIsInPatch(Point.Place, Place);
	});
}

void APDAbility_LayArteryTrail::LayLivingGrowth(const FVector& Ground) const
{
	// The growth system has no call for a patch without a nest (NEEDS.md, "The growth system"), and its files belong to
	// another session. When it has one, this is the whole wiring:
	//   UPurpleDeathGrowthSubsystem* Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	//   Growth->LayLoosePatch(M_OwnerPlayer, Ground, PDAbilityLayArteryRules::GetPatchRadiusCm(),
	//                         PDAbilityLayArteryRules::GetLifeSeconds());
}

void APDAbility_LayArteryTrail::Update()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	while (not M_Points.IsEmpty() && PDAbilityLayArteryRules::GetIsWithered(float(Now - M_Points[0].LaidAt)))
	{
		RemoveOldest();
	}
	if (bM_IsClosed && M_Points.IsEmpty())
	{
		Destroy();
		return;
	}
	for (const FArteryPoint& Point : M_Points)
	{
		USplineMeshComponent* const Segment = Point.Segment.Get();
		if (not IsValid(Segment))
		{
			continue;
		}
		const float Share = PDAbilityLayArteryRules::GetSunkShare(float(Now - Point.LaidAt));
		const FVector Offset(0.f, 0.f, -PDAbilityLayArteryTrailStatics::SunkCm * Share);
		if (not Segment->GetRelativeLocation().Equals(Offset))
		{
			Segment->SetRelativeLocation(Offset);
		}
	}
}

USplineMeshComponent* APDAbility_LayArteryTrail::MakeSegment(const FVector& From, const FVector& To)
{
	using namespace PDAbilityLayArteryTrailStatics;
	USplineMeshComponent* const Segment = NewObject<USplineMeshComponent>(this);
	Segment->SetMobility(EComponentMobility::Movable);
	Segment->SetupAttachment(GetRootComponent());
	const bool bIsSecond = M_NumSegmentsMade % SecondShapeEvery == SecondShapeEvery - 1;
	UStaticMesh* const Mesh = bIsSecond && IsValid(M_SecondMesh) ? M_SecondMesh.Get() : M_Mesh.Get();
	++M_NumSegmentsMade;
	if (IsValid(Mesh))
	{
		(void)Segment->SetStaticMesh(Mesh);
		Segment->SetForwardAxis(ESplineMeshAxis::X, false);
		Segment->SetStartScale(FVector2D(CrossScale), false);
		Segment->SetEndScale(FVector2D(CrossScale), false);
	}
	else
	{
		(void)Segment->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, PlainMeshPath));
		Segment->SetForwardAxis(ESplineMeshAxis::Z, false);
		Segment->SetStartScale(FVector2D(PlainCrossScale), false);
		Segment->SetEndScale(FVector2D(PlainCrossScale), false);
		Segment->SetMaterial(0, FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_Placeholder")));
	}
	const FVector Along = To - From;
	Segment->SetStartAndEnd(From, Along, To, Along, true);
	Segment->SetRelativeLocation(FVector(0.f, 0.f, -SunkCm));
	Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Segment->SetCanEverAffectNavigation(false);
	Segment->SetCastShadow(false);
	Segment->SetReceivesDecals(false);
	Segment->RegisterComponent();
	return Segment;
}

void APDAbility_LayArteryTrail::SmoothJoint(const FArteryPoint& Before, const FArteryPoint& Last,
                                            USplineMeshComponent& Next, const FVector& To)
{
	USplineMeshComponent* const Previous = Last.Segment.Get();
	if (not IsValid(Previous))
	{
		return;
	}
	const FVector Incoming = Last.Place - Before.Place;
	const FVector Outgoing = To - Last.Place;
	const FVector Joint = (Incoming.GetSafeNormal() + Outgoing.GetSafeNormal()).GetSafeNormal();
	if (Joint.IsNearlyZero())
	{
		return;
	}
	Previous->SetEndTangent(Joint * Incoming.Size());
	Next.SetStartTangent(Joint * Outgoing.Size());
}

void APDAbility_LayArteryTrail::LayDecal(const FVector& Ground)
{
	using namespace PDAbilityLayArteryTrailStatics;
	if (not IsValid(M_DecalMaterial))
	{
		return;
	}
	UDecalComponent* const Decal = NewObject<UDecalComponent>(this);
	Decal->SetupAttachment(GetRootComponent());
	const float Radius = PDAbilityLayArteryRules::GetPatchRadiusCm();
	Decal->DecalSize = FVector(DecalDepthCm, Radius, Radius);
	Decal->SetRelativeLocationAndRotation(Ground, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f));
	Decal->SetDecalMaterial(M_DecalMaterial);
	Decal->RegisterComponent();
	// The decal removes itself at the end of its fade.
	const float SinkSeconds = PDAbilityLayArteryRules::GetSinkSeconds();
	Decal->SetFadeOut(PDAbilityLayArteryRules::GetLifeSeconds() - SinkSeconds, SinkSeconds, false);
}

void APDAbility_LayArteryTrail::RemoveOldest()
{
	if (M_Points.IsEmpty())
	{
		return;
	}
	if (USplineMeshComponent* const Segment = M_Points[0].Segment.Get())
	{
		Segment->DestroyComponent();
	}
	M_Points.RemoveAt(0);
}
