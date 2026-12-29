// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedRig.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "NavAreas/NavArea_Null.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "ShieldRailMedBaySettings.h"

namespace ShieldRailMedRigPrivate
{
	using namespace ShieldRailMedHood;

	// The numbers of build_medbay.py.
	constexpr double SignalY = 390.0;
	constexpr double SignalZ = 95.0;
	const FVector WinchPost(275.0, 345.0, 95.0);
	const FVector FlueTop(-248.0, 145.0, 470.0);
	const FVector LightPlace(-60.0, 0.0, 270.0);

	struct FMedicPlace
	{
		FVector Location;
		double Yaw = 0.0;
	};

	const FMedicPlace MedicPlaces[] = {{FVector(-118.0, -178.0, 3.0), 12.0}, {FVector(-118.0, 178.0, 3.0), -12.0}};

	void Own(AActor& Owner, UPrimitiveComponent& Part)
	{
		Part.SetMobility(EComponentMobility::Movable);
		Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part.SetCanEverAffectNavigation(false);
		Part.SetGenerateOverlapEvents(false);
		Part.SetReceivesDecals(false);
		Owner.AddInstanceComponent(&Part);
	}

	void Wear(const TWeakObjectPtr<UStaticMeshComponent>& Part, const TSoftObjectPtr<UMaterialInterface>& From,
	          const TSoftObjectPtr<UMaterialInterface>& Other, const TSoftObjectPtr<UMaterialInterface>& Now)
	{
		const UStaticMesh* Mesh = Part.IsValid() ? Part->GetStaticMesh() : nullptr;
		if (not IsValid(Mesh))
		{
			return;
		}
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			const UMaterialInterface* Material = Mesh->GetMaterial(Slot);
			if (Material == From.Get() || Material == Other.Get())
			{
				Part->SetMaterial(Slot, Now.LoadSynchronous());
			}
		}
	}
}

UStaticMeshComponent* FShieldRailMedRig::AddPart(AActor& Owner, UStaticMeshComponent& Root, UStaticMesh* Mesh)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner);
	ShieldRailMedRigPrivate::Own(Owner, *Part);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(&Root);
	Part->RegisterComponent();
	M_All.Add(Part);
	return Part;
}

void FShieldRailMedRig::Create(AActor& Owner, UStaticMeshComponent& Root)
{
	using namespace ShieldRailMedRigPrivate;
	const UShieldRailMedBaySettings& Settings = *GetDefault<UShieldRailMedBaySettings>();
	for (FPart& Rib : M_Ribs)
	{
		Rib = AddPart(Owner, Root, Settings.Rib.LoadSynchronous());
	}
	M_Bow = AddPart(Owner, Root, Settings.Bow.LoadSynchronous());
	M_Glow = AddPart(Owner, Root, Settings.Glow.LoadSynchronous());
	M_Lamp = AddPart(Owner, Root, Settings.Lamp.LoadSynchronous());
	for (int32 Side = 0; Side < 2; ++Side)
	{
		M_Ropes[Side] = AddPart(Owner, Root, Settings.Rope.LoadSynchronous());
		M_Signals[Side] = AddPart(Owner, Root, Settings.Signal.LoadSynchronous());
		M_Signals[Side]->SetRelativeLocation(FVector(Hinge.X, (Side == 0 ? -1.0 : 1.0) * SignalY, SignalZ));
	}
	for (int32 Medic = 0; Medic < Settings.Medics.Num() && Medic < UE_ARRAY_COUNT(MedicPlaces); ++Medic)
	{
		M_Medics.Add(AddPart(Owner, Root, Settings.Medics[Medic].LoadSynchronous()));
	}
	UProceduralMeshComponent* Canvas = NewObject<UProceduralMeshComponent>(&Owner);
	Own(Owner, *Canvas);
	Canvas->SetupAttachment(&Root);
	Canvas->RegisterComponent();
	M_Canvas = Canvas;
	M_All.Add(Canvas);
	AddLight(Owner, Root);
	AddWalls(Owner, Root);
	AddClickFloor(Owner, Root);
	ShowHood(OpenAngle);
	ShowWork(false);
	MoveMedics(0.0);
}

void FShieldRailMedRig::AddLight(AActor& Owner, UStaticMeshComponent& Root)
{
	using namespace ShieldRailMedRigPrivate;
	constexpr float LightReach = 520.f;
	constexpr float LightStrength = 2600.f;
	UPointLightComponent* Light = NewObject<UPointLightComponent>(&Owner);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(&Root);
	Light->SetRelativeLocation(LightPlace);
	Light->SetIntensity(LightStrength);
	Light->SetAttenuationRadius(LightReach);
	Light->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	Owner.AddInstanceComponent(Light);
	M_Light = Light;
	M_All.Add(Light);
}

void FShieldRailMedRig::Smoke(const double Now)
{
	using namespace ShieldRailMedRigPrivate;
	constexpr double PuffSeconds = 1.8;
	// Small, so that the red cross can always be read.
	constexpr double PuffScale = 0.09;
	UNiagaraSystem* Puff = GetDefault<UShieldRailMedBaySettings>()->Smoke.LoadSynchronous();
	USceneComponent* Root = M_Canvas.IsValid() ? M_Canvas->GetAttachParent() : nullptr;
	if (Now < M_NextPuff || not IsValid(Puff) || not IsValid(Root))
	{
		return;
	}
	M_NextPuff = Now + PuffSeconds;
	// The effect is a single puff that ends by itself.
	UNiagaraFunctionLibrary::SpawnSystemAttached(
		Puff, Root, NAME_None, FlueTop, FRotator::ZeroRotator, FVector(PuffScale), EAttachLocation::KeepRelativeOffset, true,
		ENCPoolMethod::None);
}

void FShieldRailMedRig::AddWalls(AActor& Owner, UStaticMeshComponent& Root)
{
	using namespace ShieldRailMedRigPrivate;
	// From in front of the folded hood on one side to the same place on the other; the front stays open.
	constexpr double First = 70.0;
	constexpr double Step = 22.0;
	constexpr int32 Count = 10;
	const FVector2D Radii(348.0, 388.0);
	// Thick enough that nobody brushes the folded canvas beside a hinge.
	const FVector Extent(75.0, 34.0, 130.0);
	for (int32 Wall = 0; Wall < Count; ++Wall)
	{
		const double Turn = FMath::DegreesToRadians(First + (Wall + 0.5) * Step);
		const FVector Place(Hinge.X + Radii.X * FMath::Cos(Turn), Radii.Y * FMath::Sin(Turn), Extent.Z);
		const FVector Along(-Radii.X * FMath::Sin(Turn), Radii.Y * FMath::Cos(Turn), 0.0);
		UBoxComponent* Box = NewObject<UBoxComponent>(&Owner);
		Box->SetMobility(EComponentMobility::Movable);
		Box->SetupAttachment(&Root);
		Box->SetRelativeLocationAndRotation(Place, Along.Rotation());
		Box->SetBoxExtent(Extent);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(true);
		Box->bDynamicObstacle = true;
		Box->SetAreaClassOverride(UNavArea_Null::StaticClass());
		Box->SetHiddenInGame(true);
		Box->RegisterComponent();
		Owner.AddInstanceComponent(Box);
		M_All.Add(Box);
	}
}

void FShieldRailMedRig::AddClickFloor(AActor& Owner, UStaticMeshComponent& Root)
{
	const FVector Middle(0.0, 0.0, 5.0);
	const FVector Extent(360.0, 395.0, 5.0);
	UBoxComponent* Floor = NewObject<UBoxComponent>(&Owner);
	ShieldRailMedRigPrivate::Own(Owner, *Floor);
	Floor->SetupAttachment(&Root);
	Floor->SetRelativeLocation(Middle);
	Floor->SetBoxExtent(Extent);
	Floor->SetCollisionObjectType(ECC_WorldDynamic);
	Floor->SetCollisionResponseToAllChannels(ECR_Ignore);
	Floor->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Floor->SetHiddenInGame(true);
	Floor->RegisterComponent();
	M_All.Add(Floor);
}

void FShieldRailMedRig::Destroy()
{
	for (const TWeakObjectPtr<UActorComponent>& Part : M_All)
	{
		if (Part.IsValid())
		{
			Part->DestroyComponent();
		}
	}
	*this = FShieldRailMedRig();
}

void FShieldRailMedRig::ShowHood(const double BowAngle)
{
	using namespace ShieldRailMedRigPrivate;
	if (not GetIsMade() || not M_Canvas.IsValid())
	{
		return;
	}
	for (int32 Rib = 0; Rib < PleatCount; ++Rib)
	{
		M_Ribs[Rib]->SetRelativeLocationAndRotation(Hinge, GetRibRotation(GetRibAngle(Rib, BowAngle)));
	}
	M_Bow->SetRelativeLocationAndRotation(Hinge, GetRibRotation(BowAngle));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const int32 Side = Index == 0 ? -1 : 1;
		const FVector Post(WinchPost.X, Side * WinchPost.Y, WinchPost.Z);
		const FVector Rope = GetRopeEnd(BowAngle, Side) - Post;
		// The rope is modelled one centimetre long, upright.
		M_Ropes[Index]->SetRelativeTransform(FTransform(
			FQuat::FindBetweenVectors(FVector::UpVector, Rope), Post, FVector(1.0, 1.0, FMath::Max(1.0, Rope.Size()))));
	}
	MakeCanvas(BowAngle, M_Cloth);
	if (M_Canvas->GetNumSections() == 0)
	{
		M_Canvas->CreateMeshSection(0, M_Cloth.Vertices, M_Cloth.Triangles, M_Cloth.Normals, M_Cloth.UVs,
		                            TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		return;
	}
	M_Canvas->UpdateMeshSection(0, M_Cloth.Vertices, M_Cloth.Normals, M_Cloth.UVs, TArray<FColor>(),
	                            TArray<FProcMeshTangent>());
}

void FShieldRailMedRig::ShowWork(const bool bIsAtWork)
{
	using namespace ShieldRailMedRigPrivate;
	const UShieldRailMedBaySettings& Settings = *GetDefault<UShieldRailMedBaySettings>();
	Wear(M_Glow, Settings.GlowOn, Settings.GlowOff, bIsAtWork ? Settings.GlowOn : Settings.GlowOff);
	Wear(M_Lamp, Settings.LampOn, Settings.LampOff, bIsAtWork ? Settings.LampOn : Settings.LampOff);
	for (const FPart& Signal : M_Signals)
	{
		Wear(Signal, Settings.SignalWork, Settings.SignalFree, bIsAtWork ? Settings.SignalWork : Settings.SignalFree);
	}
	if (M_Canvas.IsValid())
	{
		M_Canvas->SetMaterial(0, (bIsAtWork ? Settings.CanvasLit : Settings.Canvas).LoadSynchronous());
	}
	if (M_Light.IsValid())
	{
		M_Light->SetVisibility(bIsAtWork);
	}
}

void FShieldRailMedRig::MoveMedics(const double Seconds) const
{
	using namespace ShieldRailMedRigPrivate;
	constexpr double SwingDegrees = 22.0;
	constexpr double SwingSeconds = 7.0;
	for (int32 Medic = 0; Medic < M_Medics.Num(); ++Medic)
	{
		if (M_Medics[Medic].IsValid())
		{
			const double Swing = FMath::Sin(2.0 * UE_DOUBLE_PI * (Seconds / SwingSeconds + Medic * 0.37)) * SwingDegrees;
			M_Medics[Medic]->SetRelativeLocationAndRotation(
				MedicPlaces[Medic].Location, FRotator(0.0, MedicPlaces[Medic].Yaw + Swing, 0.0));
		}
	}
}

FBox FShieldRailMedRig::GetMovingBounds() const
{
	FBox Bounds(M_Cloth.Vertices);
	TArray<FPart> Parts(M_Ribs, ShieldRailMedHood::PleatCount);
	Parts.Append({M_Bow, M_Ropes[0], M_Ropes[1]});
	for (const FPart& Part : Parts)
	{
		if (Part.IsValid() && IsValid(Part->GetStaticMesh()))
		{
			Bounds += Part->GetStaticMesh()->GetBoundingBox().TransformBy(Part->GetRelativeTransform());
		}
	}
	return Bounds;
}
