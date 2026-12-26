// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailStorageStation.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailIdleStock.h"
#include "ShieldRailStorageLayout.h"
#include "ShieldRailStorageSettings.h"

namespace ShieldRailStorageStationPrivate
{
	constexpr float ReadSeconds = 0.25f;
	constexpr float FillSpeed = 1.5f;
	constexpr double LeastFill = 0.001;
	// How far the radixite sinks between a full and an almost empty store.
	constexpr double RadixiteDepth = 150.0;
	constexpr double MetalLayerHeight = 34.0;
	constexpr int32 MetalLayerCount = 4;
	constexpr double PartsLayerHeight = 48.0;
	constexpr int32 PartsLayerCount = 3;
	constexpr double CrateBelowHead = 30.0;
	// The crate hangs from its origin; it stands on the pad, which is 14 cm high.
	constexpr double CrateOnPadHeight = 73.0;
	constexpr float HoistYaw = 90.f;

	double GetLayerDepth(const double Fill, const int32 LayerCount, const double LayerHeight)
	{
		const int32 ShownCount = FMath::Clamp(FMath::CeilToInt32(Fill * LayerCount - LeastFill), 0, LayerCount);
		return (LayerCount - ShownCount) * LayerHeight;
	}
}

AShieldRailStorageStation::AShieldRailStorageStation()
{
	RailControlPoints = ShieldRailStorageLayout::GetRail();
	bRailIsClosedLoop = false;
	RailHeight = ShieldRailStorageLayout::RailHeight;
	BaySettings = ShieldRailStorageLayout::GetBays();
	BinSettings = ShieldRailStorageLayout::GetBins();
	bUseOverflowDropOffPoint = true;
	OverflowDropOffPoint = ShieldRailStorageLayout::GetWaitingPoint();
	// The rail hangs higher than that of the German HQ; a faster winch keeps an unload about as long.
	HoistSpeed = 250.f;
	BinTextHeight = 320.f;
}

AShieldRailStorageStation* AShieldRailStorageStation::SpawnStation(ANomadicVehicle& Headquarters, UResourceDropOff* DropOff)
{
	UWorld* World = Headquarters.GetWorld();
	UStaticMeshComponent* Building = Headquarters.GetAttachToMeshComponent();
	if (not IsValid(World) || not IsValid(Building))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield rail storage: the HQ has no building to stand beside."));
		return nullptr;
	}
	const FTransform Place(Building->GetComponentRotation(), Building->GetComponentLocation());
	AShieldRailStorageStation* Station = World->SpawnActorDeferred<AShieldRailStorageStation>(
		StaticClass(), Place, &Headquarters, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Station))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield rail storage: could not make the cranes of the HQ."));
		return nullptr;
	}
	Station->SetUpMeshes();
	Station->bM_HasStorage = IsValid(DropOff);
	Station->FinishSpawning(Place);
	Station->AttachToComponent(Building, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	if (IsValid(DropOff))
	{
		Station->InitUnloadStation(DropOff, Building);
		DropOff->SetUnloadStation(Station);
		return Station;
	}
	UShieldRailIdleStock* IdleStock = NewObject<UShieldRailIdleStock>(Station, TEXT("ResourceDropOff_Idle"));
	IdleStock->RegisterComponent();
	Station->AddInstanceComponent(IdleStock);
	Station->InitUnloadStation(IdleStock, Building);
	return Station;
}

void AShieldRailStorageStation::SetUpMeshes()
{
	const UShieldRailStorageSettings& Settings = *GetDefault<UShieldRailStorageSettings>();
	RailMesh = Settings.Gantry.LoadSynchronous();
	TrolleyBodyMesh = Settings.TrolleyBody.LoadSynchronous();
	RopeMesh = Settings.Rope.LoadSynchronous();
	GrabHeadMesh = Settings.GrabHead.LoadSynchronous();
	JawMesh = Settings.Jaw.LoadSynchronous();
	CrystalMesh = Settings.Crystal.LoadSynchronous();
	BarMesh = Settings.Ingot.LoadSynchronous();
	if (not IsValid(RailMesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield rail storage: the mesh of its cranes cannot be loaded."));
	}
}

void AShieldRailStorageStation::OnUnloadStationReady()
{
	Super::OnUnloadStationReady();
	MakePiles();
	MakeHoist();
	ReadStorage();
	for (FShieldRailPile& Pile : M_Piles)
	{
		Pile.Fill = Pile.TargetFill;
		PlacePile(Pile);
	}
	PlaceHoist();
}

void AShieldRailStorageStation::MakePiles()
{
	const UShieldRailStorageSettings& Settings = *GetDefault<UShieldRailStorageSettings>();
	const TMap<ERTSResourceType, TSoftObjectPtr<UStaticMesh>> Meshes = {
		{ERTSResourceType::Resource_Radixite, Settings.RadixitePile},
		{ERTSResourceType::Resource_Metal, Settings.MetalPile},
		{ERTSResourceType::Resource_VehicleParts, Settings.PartsPile}
	};
	M_Piles.Reset();
	for (const TPair<ERTSResourceType, TSoftObjectPtr<UStaticMesh>>& Mesh : Meshes)
	{
		FShieldRailPile& Pile = M_Piles.AddDefaulted_GetRef();
		Pile.Resource = Mesh.Key;
		const FName Name(FString::Printf(TEXT("Pile%d"), M_Piles.Num()));
		Pile.Mesh = CreatePart(Mesh.Value.LoadSynchronous(), StationRoot, Name);
	}
}

void AShieldRailStorageStation::MakeHoist()
{
	UStaticMesh* Crate = GetDefault<UShieldRailStorageSettings>()->PartsCrate.LoadSynchronous();
	UStaticMeshComponent* Body = CreatePart(TrolleyBodyMesh, StationRoot, TEXT("HoistBody"));
	Body->SetRelativeRotation(FRotator(0.f, ShieldRailStorageStationPrivate::HoistYaw, 0.f));
	UStaticMeshComponent* Rope = CreatePart(RopeMesh, Body, TEXT("HoistRope"));
	Rope->SetRelativeLocation(FVector(0.f, 0.f, -RopeTopBelowRail));
	UStaticMeshComponent* Head = CreatePart(GrabHeadMesh, Body, TEXT("HoistHead"));
	UStaticMeshComponent* Load = CreatePart(Crate, Head, TEXT("HoistLoad"));
	Load->SetRelativeLocation(FVector(0.0, 0.0, -ShieldRailStorageStationPrivate::CrateBelowHead));
	UStaticMeshComponent* OnPad = CreatePart(Crate, StationRoot, TEXT("CrateOnPad"));
	OnPad->SetRelativeLocationAndRotation(
		FVector((ShieldRailStorageLayout::StoresBack + ShieldRailStorageLayout::StoresFront) * 0.5,
		        ShieldRailStorageLayout::PadAlongSide, ShieldRailStorageStationPrivate::CrateOnPadHeight),
		FRotator(0.f, ShieldRailStorageStationPrivate::HoistYaw, 0.f));
	M_HoistBody = Body;
	M_HoistRope = Rope;
	M_HoistHead = Head;
	M_HoistLoad = Load;
	M_CrateOnPad = OnPad;
}

double AShieldRailStorageStation::GetPileDepth(const ERTSResourceType Resource, const double Fill)
{
	using namespace ShieldRailStorageStationPrivate;
	switch (Resource)
	{
	case ERTSResourceType::Resource_Metal:
		return GetLayerDepth(Fill, MetalLayerCount, MetalLayerHeight);
	case ERTSResourceType::Resource_VehicleParts:
		return GetLayerDepth(Fill, PartsLayerCount, PartsLayerHeight);
	default:
		return (1.0 - FMath::Clamp(Fill, 0.0, 1.0)) * RadixiteDepth;
	}
}

float AShieldRailStorageStation::GetShownFill(const ERTSResourceType Resource) const
{
	const FShieldRailPile* Pile = M_Piles.FindByPredicate([Resource](const FShieldRailPile& Candidate)
	{
		return Candidate.Resource == Resource;
	});
	return Pile != nullptr ? Pile->Fill : 0.f;
}

const FHarvesterCargoSlot* AShieldRailStorageStation::FindSlot(
	const TMap<ERTSResourceType, FHarvesterCargoSlot>& Storage, const ERTSResourceType Resource)
{
	const FHarvesterCargoSlot* Slot = Storage.Find(Resource);
	return Slot != nullptr && Slot->MaxCapacity > 0 ? Slot : nullptr;
}

void AShieldRailStorageStation::ReadStorage()
{
	const UResourceDropOff* DropOff = GetDropOff();
	if (not bM_HasStorage || not IsValid(DropOff))
	{
		for (FShieldRailPile& Pile : M_Piles)
		{
			Pile.TargetFill = GetDefault<UShieldRailStorageSettings>()->ShownFillWithoutStorage;
		}
		return;
	}
	const TMap<ERTSResourceType, FHarvesterCargoSlot> Storage = DropOff->GetResourceDropOffCapacity();
	for (FShieldRailPile& Pile : M_Piles)
	{
		const FHarvesterCargoSlot* Slot = FindSlot(Storage, Pile.Resource);
		Pile.TargetFill = Slot != nullptr ? FMath::Clamp(static_cast<float>(Slot->CurrentAmount) / Slot->MaxCapacity, 0.f, 1.f) : 0.f;
	}
	const FHarvesterCargoSlot* Parts = FindSlot(Storage, ERTSResourceType::Resource_VehicleParts);
	const int32 VehicleParts = Parts != nullptr ? Parts->CurrentAmount : 0;
	if (M_LastVehicleParts.IsSet() && VehicleParts > M_LastVehicleParts.GetValue())
	{
		M_Hoist.AddCrate();
	}
	M_LastVehicleParts = VehicleParts;
}

void AShieldRailStorageStation::PlacePile(const FShieldRailPile& Pile) const
{
	UStaticMeshComponent* Mesh = Pile.Mesh.Get();
	const ShieldRailStorageLayout::FStore* Store = ShieldRailStorageLayout::FindStore(Pile.Resource);
	if (not IsValid(Mesh) || Store == nullptr)
	{
		return;
	}
	const FVector Depth(0.0, 0.0, GetPileDepth(Pile.Resource, Pile.Fill));
	Mesh->SetRelativeLocation(Store->GetMiddle() - Depth);
	Mesh->SetVisibility(Pile.Fill > ShieldRailStorageStationPrivate::LeastFill);
}

void AShieldRailStorageStation::PlaceHoist() const
{
	UStaticMeshComponent* Body = M_HoistBody.Get();
	UStaticMeshComponent* Rope = M_HoistRope.Get();
	UStaticMeshComponent* Head = M_HoistHead.Get();
	UStaticMeshComponent* Load = M_HoistLoad.Get();
	UStaticMeshComponent* OnPad = M_CrateOnPad.Get();
	if (not IsValid(Body) || not IsValid(Rope) || not IsValid(Head) || not IsValid(Load) || not IsValid(OnPad))
	{
		return;
	}
	const FShieldRailPartsHoist::FPose Pose = M_Hoist.GetPose();
	constexpr double Forward = (ShieldRailStorageLayout::StoresBack + ShieldRailStorageLayout::StoresFront) * 0.5;
	Body->SetRelativeLocation(FVector(Forward, Pose.AlongSide, ShieldRailStorageLayout::HoistHeight));
	Rope->SetRelativeScale3D(FVector(1.0, 1.0, FMath::Max(1.0, Pose.Drop - RopeTopBelowRail) / RopeMeshLength));
	Head->SetRelativeLocation(FVector(0.0, 0.0, -Pose.Drop));
	Load->SetVisibility(Pose.bCarriesCrate);
	OnPad->SetVisibility(M_Hoist.GetIsCrateOnPad());
}

void AShieldRailStorageStation::TickUnloadStation(const float DeltaSeconds)
{
	Super::TickUnloadStation(DeltaSeconds);
	M_SecondsToNextRead -= DeltaSeconds;
	if (M_SecondsToNextRead <= 0.f)
	{
		M_SecondsToNextRead = ShieldRailStorageStationPrivate::ReadSeconds;
		ReadStorage();
	}
	for (FShieldRailPile& Pile : M_Piles)
	{
		if (Pile.Fill == Pile.TargetFill)
		{
			continue;
		}
		Pile.Fill = FMath::FInterpTo(Pile.Fill, Pile.TargetFill, DeltaSeconds, ShieldRailStorageStationPrivate::FillSpeed);
		PlacePile(Pile);
	}
	if (M_Hoist.GetIsBusy())
	{
		M_Hoist.Tick(DeltaSeconds);
		PlaceHoist();
	}
}

void AShieldRailStorageStation::HideWithBuilding()
{
	const AActor* Building = GetAttachParentActor();
	const bool bIsBuildingHidden = not IsValid(Building) || Building->IsHidden();
	if (IsHidden() != bIsBuildingHidden)
	{
		SetActorHiddenInGame(bIsBuildingHidden);
	}
}

void AShieldRailStorageStation::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	HideWithBuilding();
}
