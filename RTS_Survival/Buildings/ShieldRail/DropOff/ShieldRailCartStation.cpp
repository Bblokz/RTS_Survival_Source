// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCartStation.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageSettings.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailDropOffLayout.h"
#include "ShieldRailDropOffSettings.h"
#include "ShieldRailStock.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailCart, Log, All);

namespace ShieldRailCartStationPrivate
{
	// Per second, of a whole bin.
	constexpr double FillSpeed = 1.5;
	constexpr double SmallestPile = 0.2;

	const UShieldRailDropOffSettings& GetSettings()
	{
		return *GetDefault<UShieldRailDropOffSettings>();
	}

	FUnloadBaySettings MakeBay(const double Across, const double Yaw)
	{
		FUnloadBaySettings Bay;
		Bay.PickPoint = FVector(ShieldRailCartLayout::PickAlong, Across, 0.0);
		Bay.DockYaw = Yaw;
		// It comes from behind.
		Bay.ApproachDistance = -ShieldRailCartLayout::ApproachDistance;
		return Bay;
	}

	FUnloadBinSettings MakeBin(const ERTSResourceType Resource)
	{
		FUnloadBinSettings Bin;
		Bin.Resource = Resource;
		// Both bins take both resources; the station only has to know that they can go in.
		Bin.FallbackLocation = FVector(ShieldRailCartLayout::BinCentres[1], 0.0, ShieldRailCartLayout::BinFloor);
		return Bin;
	}
}

AShieldRailCartStation::AShieldRailCartStation()
{
	using namespace ShieldRailCartStationPrivate;
	RailControlPoints = {FVector(-450.0, 0.0, 0.0), FVector(0.0, 0.0, 0.0), FVector(450.0, 0.0, 0.0)};
	bRailIsClosedLoop = false;
	RailHeight = ShieldRailCartLayout::BeamHeight;
	BaySettings = {
		MakeBay(ShieldRailCartLayout::PickAcross, 180.0), MakeBay(-ShieldRailCartLayout::PickAcross, 0.0)
	};
	BinSettings = {MakeBin(ERTSResourceType::Resource_Radixite), MakeBin(ERTSResourceType::Resource_Metal)};
	bUseOverflowDropOffPoint = true;
	OverflowDropOffPoint = FVector(ShieldRailCartLayout::WaitingPlace, ShieldRailCartLayout::PickAcross, 0.0);
	TripsPerUnload = 1;
	ExpectedUnloadSeconds = 3.f;
}

AShieldRailCartStation* AShieldRailCartStation::SpawnStation(
	AShieldRailCar& Car, UShieldRailStock& Stock, const int32 Player)
{
	const FTransform Place(Car.GetActorRotation(), Car.GetActorLocation());
	FActorSpawnParameters Parameters;
	Parameters.Owner = &Car;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailCartStation* Station = Car.GetWorld()->SpawnActor<AShieldRailCartStation>(StaticClass(), Place, Parameters);
	if (not IsValid(Station))
	{
		RTSFunctionLibrary::ReportError(TEXT("Drop-off cart: could not make its grab."));
		return nullptr;
	}
	const UShieldRailDropOffSettings& Settings = ShieldRailCartStationPrivate::GetSettings();
	Station->M_Cargo.RadixiteLoad = Settings.RadixiteLoad;
	Station->M_Cargo.MetalLoad = Settings.MetalLoad;
	Station->M_Stock = &Stock;
	Station->AttachToComponent(Car.GetChassis(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Station->InitUnloadStation(&Stock, Car.GetChassis());
	Stock.SetUnloadStation(Station);
	// Neither the car nor the station has an owner that the paint could be looked up from.
	FRTS_TeamColor::RefreshTeamColorForOwningPlayer(Station, Player);
	FRTS_TeamColor::RefreshTeamColorForOwningPlayer(&Car, Player);
	return Station;
}

void AShieldRailCartStation::OnUnloadStationReady()
{
	const UShieldRailDropOffSettings& Settings = ShieldRailCartStationPrivate::GetSettings();
	const UShieldRailStorageSettings& Storage = *GetDefault<UShieldRailStorageSettings>();
	M_Portal = ShieldRailParts::Add(*this, Settings.CartPortal.LoadSynchronous());
	M_Beam = ShieldRailParts::Add(*this, Settings.CartBeam.LoadSynchronous());
	M_Weight = ShieldRailParts::Add(*this, Settings.CartWeight.LoadSynchronous());
	for (const double Centre : ShieldRailCartLayout::BinCentres)
	{
		const FVector Floor(Centre, 0.0, ShieldRailCartLayout::BinFloor);
		M_RadixitePiles.Add(ShieldRailParts::Add(*this, Settings.CartRadixitePile.LoadSynchronous(), Floor));
		M_MetalPiles.Add(ShieldRailParts::Add(*this, Settings.CartMetalPile.LoadSynchronous(), Floor));
	}
	M_RadixiteLamps = ShieldRailParts::AddCopies(*this, Settings.LampRadixite.LoadSynchronous());
	M_MetalLamps = ShieldRailParts::AddCopies(*this, Settings.LampMetal.LoadSynchronous());
	FShieldRailGrabDesign Design;
	Design.Head = Storage.GrabHead.LoadSynchronous();
	Design.Jaw = Storage.Jaw.LoadSynchronous();
	Design.Rope = Storage.Rope.LoadSynchronous();
	Design.RadixiteLoad = Settings.GrabLoad.LoadSynchronous();
	Design.MetalLoad = Storage.Ingot.LoadSynchronous();
	Design.Scale = ShieldRailCartLayout::GrabScale;
	M_Rig.Create(*this, Design);
	FShieldRailGrabPose Rest;
	Rest.Along = GetRestAlong();
	Rest.Height = ShieldRailCartLayout::TravelHeight;
	M_Grab.SetPose(Rest);
	UpdateRoom();
	ShowPiles(0.0);
	ShowLamps();
	ShowParts();
}

bool AShieldRailCartStation::GetHasHarvester() const
{
	for (int32 Bay = 0; Bay < GetBayCount(); ++Bay)
	{
		if (GetBayHarvester(Bay) != nullptr)
		{
			return true;
		}
	}
	return false;
}

double AShieldRailCartStation::GetRestAlong() const
{
	using namespace ShieldRailCartLayout;
	return M_ClearBin == INDEX_NONE ? PickAlong : BinCentres[1 - M_ClearBin];
}

void AShieldRailCartStation::KeepClearOfBin(const int32 BinIndex)
{
	const int32 Wanted = BinIndex >= 0 && BinIndex < FShieldRailCartCargo::BinCount ? BinIndex : INDEX_NONE;
	if (M_ClearBin == Wanted)
	{
		return;
	}
	M_ClearBin = Wanted;
	if (M_Grab.GetIsIdle())
	{
		M_Grab.GoTo(GetRestAlong(), 0.0, ShieldRailCartLayout::TravelHeight);
	}
}

FVector AShieldRailCartStation::GetBinLocation(const int32 BinIndex) const
{
	return GetActorTransform().TransformPositionNoScale(
		FVector(ShieldRailCartLayout::BinCentres[FMath::Clamp(BinIndex, 0, 1)], 0.0, ShieldRailCartLayout::BinFloor));
}

int32 AShieldRailCartStation::TakeOut(const int32 BinIndex, const int32 LargestAmount)
{
	if (BinIndex < 0 || BinIndex >= FShieldRailCartCargo::BinCount)
	{
		return 0;
	}
	const ERTSResourceType Resource = M_Cargo.Bins[BinIndex].Resource;
	const int32 Taken = M_Cargo.Take(BinIndex, LargestAmount);
	if (Taken > 0)
	{
		M_Stock->RemoveResources(Resource, Taken);
		UpdateRoom();
	}
	return Taken;
}

int32 AShieldRailCartStation::PutBack(const ERTSResourceType Resource, const int32 Amount)
{
	const int32 Left = M_Cargo.Add(Resource, Amount);
	if (Left < Amount)
	{
		M_Stock->AddResourcesNotHarvested(Resource, Amount - Left);
		UpdateRoom();
	}
	return Left;
}

void AShieldRailCartStation::UpdateRoom()
{
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		M_Stock->SetRoom(Resource, M_Cargo.GetRoom(Resource));
	}
	ShowLamps();
}

void AShieldRailCartStation::TickUnloadStation(const float DeltaSeconds)
{
	M_SecondsSinceLastLoad += DeltaSeconds;
	if (M_Grab.GetIsIdle())
	{
		StartNextJob();
	}
	switch (M_Grab.Tick(DeltaSeconds))
	{
	case EShieldRailGrabEvent::Bite:
		Bite();
		break;
	case EShieldRailGrabEvent::Release:
		M_Carried = ERTSResourceType::Resource_None;
		break;
	case EShieldRailGrabEvent::None:
		break;
	}
	ShowPiles(DeltaSeconds);
	ShowParts();
}

void AShieldRailCartStation::StartNextJob()
{
	using namespace ShieldRailCartLayout;
	for (int32 Bay = 0; Bay < GetBayCount(); ++Bay)
	{
		const FUnloadBayState* State = GetBayState(Bay);
		const UHarvester* Harvester = GetBayHarvester(Bay);
		if (State == nullptr || not State->bIsDocked || Harvester == nullptr)
		{
			continue;
		}
		const int32 Bin = M_Cargo.FindBinFor(State->Resource);
		if (Bin == INDEX_NONE)
		{
			// The other side filled the cart: this one goes to another drop-off with what it has.
			DeliverBayChunk(Bay, GetActorLocation(), true);
			continue;
		}
		const FVector Hold = GetActorTransform().InverseTransformPositionNoScale(Harvester->GetCargoWorldLocation());
		FShieldRailGrabJob Job;
		Job.PickAlong = FMath::Clamp(Hold.X, BinCentres[0], BinCentres[1]);
		Job.PickAcross = Hold.Y;
		Job.PickHeight = FMath::Min(Hold.Z + HeadAboveHold, TravelHeight);
		Job.DropAlong = BinCentres[Bin];
		Job.DropHeight = DropHeight;
		Job.TravelHeight = TravelHeight;
		M_JobBay = Bay;
		M_Grab.StartJob(Job);
		return;
	}
	const FShieldRailGrabPose& Pose = M_Grab.GetPose();
	const bool bIsHome = FMath::IsNearlyEqual(Pose.Along, GetRestAlong(), 1.0) && FMath::IsNearlyZero(Pose.Across, 1.0);
	if (not bIsHome)
	{
		M_Grab.GoTo(GetRestAlong(), 0.0, TravelHeight);
	}
}

void AShieldRailCartStation::Bite()
{
	const FUnloadBayState* State = GetBayState(M_JobBay);
	if (State == nullptr || not State->bIsDocked)
	{
		return;
	}
	const ERTSResourceType Resource = State->Resource;
	const int32 Before = M_Stock->GetDropOffAmountStored(Resource);
	DeliverBayChunk(M_JobBay, GetActorTransform().TransformPositionNoScale(FVector(0.0, 0.0, ShieldRailCartLayout::BeamHeight)),
	                true);
	const int32 Taken = M_Stock->GetDropOffAmountStored(Resource) - Before;
	if (Taken <= 0)
	{
		return;
	}
	const int32 Lost = M_Cargo.Add(Resource, Taken);
	if (Lost > 0)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Drop-off cart took %d more than its bins hold."), Lost));
		M_Stock->RemoveResources(Resource, Lost);
	}
	M_Carried = Resource;
	M_Grab.SetIsCarrying(true);
	M_SecondsSinceLastLoad = 0.0;
	++M_LoadCount;
	UpdateRoom();
	UE_LOG(LogShieldRailCart, Log, TEXT("SHIELD_RAIL_CART_LOAD cart=%s resource=%s amount=%d radixite=%d metal=%d"),
	       *GetNameSafe(GetOwner()), *Global_GetResourceTypeAsString(Resource), Taken,
	       M_Cargo.GetAmount(ERTSResourceType::Resource_Radixite), M_Cargo.GetAmount(ERTSResourceType::Resource_Metal));
}

void AShieldRailCartStation::ShowParts() const
{
	using namespace ShieldRailCartLayout;
	const FShieldRailGrabPose& Pose = M_Grab.GetPose();
	M_Portal->SetRelativeLocation(FVector(Pose.Along, 0.0, 0.0));
	M_Beam->SetRelativeLocation(FVector(Pose.Along, Pose.Across * BeamShare, BeamHeight));
	M_Weight->SetRelativeLocation(FVector(Pose.Along, -Pose.Across * WeightShare, BeamHeight));
	M_Rig.Place(FVector(Pose.Along, Pose.Across, TrolleyHeight), Pose.Height, Pose.Jaw,
	            M_Grab.GetIsCarrying() ? M_Carried : ERTSResourceType::Resource_None);
}

void AShieldRailCartStation::ShowPiles(const double Seconds)
{
	using namespace ShieldRailCartStationPrivate;
	if (M_Grab.GetIsCarrying())
	{
		// The load is still in the air.
		return;
	}
	for (int32 Index = 0; Index < FShieldRailCartCargo::BinCount; ++Index)
	{
		const FShieldRailCartLoad& Bin = M_Cargo.Bins[Index];
		const double Fill = Bin.GetIsEmpty()
			                    ? 0.0
			                    : FMath::Min(1.0, static_cast<double>(Bin.Amount) / M_Cargo.GetLoadSize(Bin.Resource));
		M_ShownFill[Index] = FMath::FInterpConstantTo(M_ShownFill[Index], Fill, Seconds, FillSpeed);
		const bool bIsShown = M_ShownFill[Index] > 0.001;
		const FVector Scale(1.0, 1.0, FMath::Lerp(SmallestPile, 1.0, M_ShownFill[Index]));
		// An emptied bin keeps what it had while the last of it goes.
		const bool bIsMetal = Bin.GetIsEmpty() ? M_MetalPiles[Index]->IsVisible()
			                      : Bin.Resource == ERTSResourceType::Resource_Metal;
		M_RadixitePiles[Index]->SetRelativeScale3D(Scale);
		M_MetalPiles[Index]->SetRelativeScale3D(Scale);
		M_RadixitePiles[Index]->SetVisibility(bIsShown && not bIsMetal);
		M_MetalPiles[Index]->SetVisibility(bIsShown && bIsMetal);
	}
}

void AShieldRailCartStation::ShowLamps() const
{
	using namespace ShieldRailCartLayout;
	if (not IsValid(M_RadixiteLamps) || not IsValid(M_MetalLamps))
	{
		return;
	}
	M_RadixiteLamps->ClearInstances();
	M_MetalLamps->ClearInstances();
	for (int32 Index = 0; Index < FShieldRailCartCargo::BinCount; ++Index)
	{
		const FShieldRailCartLoad& Bin = M_Cargo.Bins[Index];
		if (Bin.GetIsEmpty())
		{
			continue;
		}
		UInstancedStaticMeshComponent& Lamps =
			Bin.Resource == ERTSResourceType::Resource_Metal ? *M_MetalLamps : *M_RadixiteLamps;
		const int32 Lit = FMath::Clamp(
			FMath::CeilToInt32(static_cast<double>(Bin.Amount) * LampCount / M_Cargo.GetLoadSize(Bin.Resource)), 1, LampCount);
		for (int32 Lamp = 0; Lamp < Lit; ++Lamp)
		{
			const double Along = BinCentres[Index] + (Lamp - (LampCount - 1) * 0.5) * LampSpacing;
			Lamps.AddInstance(FTransform(FVector(Along, LampAcross, LampHeight)));
			Lamps.AddInstance(FTransform(FVector(Along, -LampAcross, LampHeight)));
		}
	}
}
