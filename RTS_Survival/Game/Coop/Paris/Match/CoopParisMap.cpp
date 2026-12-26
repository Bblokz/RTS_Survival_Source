// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisMap.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Environment/Paris/ParisMetroStation.h"
#include "RTS_Survival/Environment/ParisCatacombs/ParisCatacombEntrance.h"
#include "RTS_Survival/Environment/ParisCatacombs/ParisContainmentStation.h"
#include "RTS_Survival/Game/Coop/Players/Arrival/CoopArrivalDirector.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisMapPrivate
{
	constexpr int32 Players = 2;
	constexpr int32 FieldsPerPlayer = 2;
	constexpr int32 Lanes = 3;
	// The headquarters unpacks on the start itself; the columns appear beside it and drive on a little.
	constexpr double EntryAheadCm = 2200.0;
	constexpr double LineAheadCm = 4200.0;
	constexpr double LaneWidthCm = 2200.0;
	constexpr double AlternateBehindCm = 700.0;
	constexpr double TraceHalfHeightCm = 5000.0;
	// A marker stands just above its ground. From higher up the trace would find the ruins over it.
	constexpr double MarkerHeightCm = 300.0;

	using FTaggedActors = TMap<FName, AActor*>;

	FTaggedActors ListTagged(UWorld& World)
	{
		const FString Prefix(TEXT("Coop."));
		FTaggedActors Tagged;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			for (const FName& Tag : It->Tags)
			{
				if (Tag.ToString().StartsWith(Prefix))
				{
					Tagged.Add(Tag, *It);
				}
			}
		}
		return Tagged;
	}

	FVector SnapToGround(const UWorld& World, const FVector& Place, const double FromAboveCm = MarkerHeightCm)
	{
		FHitResult Hit;
		const FVector Up = FVector::UpVector;
		const bool bHit = World.LineTraceSingleByObjectType(Hit, Place + Up * FromAboveCm, Place - Up * TraceHalfHeightCm,
		                                                    FCollisionObjectQueryParams(ECC_WorldStatic));
		return bHit ? FVector(Hit.ImpactPoint) : Place;
	}

	FCoopStartArea MakeArea(const UWorld& World, const FTransform& Start, const FRotator& Direction)
	{
		const FVector Ahead = Direction.RotateVector(FVector::ForwardVector);
		const FVector Aside = Direction.RotateVector(FVector::RightVector);
		const auto MakePlace = [&](const double AheadCm, const double AsideCm)
		{
			const FVector Place = Start.GetLocation() + Ahead * AheadCm + Aside * AsideCm;
			return FTransform(Direction, SnapToGround(World, Place, TraceHalfHeightCm));
		};
		FCoopStartArea Area;
		Area.Camera = MakePlace(0.0, 0.0);
		Area.Headquarters = Area.Camera;
		Area.Alternate = MakePlace(-AlternateBehindCm, 0.0);
		for (int32 Lane = 0; Lane < Lanes; ++Lane)
		{
			const double AsideCm = (Lane - Lanes / 2) * LaneWidthCm;
			Area.Entry[Lane] = MakePlace(EntryAheadCm, AsideCm);
			Area.Line[Lane] = MakePlace(LineAheadCm, AsideCm);
		}
		return Area;
	}

	/** Tries the direction of the start first and then turns around it, for a start with ruins in front. */
	FCoopStartArea FindArea(UWorld& World, const FTransform& Start, const UCoopBerlinArrival& Units, const uint8 Player)
	{
		constexpr int32 Directions = 8;
		constexpr double FullTurn = 360.0;
		constexpr int64 Now = 0;
		const ERTSFaction Faction = FRTSPlayerStates::FactionFor(&World, Player);
		const double Yaw = Start.Rotator().Yaw;
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const FCoopStartArea Area = MakeArea(World, Start, FRotator(0.0, Yaw + Index * FullTurn / Directions, 0.0));
			TArray<FCoopOpeningSlot> Slots;
			if (FCoopArrivalDirector::MakeSlots(World, Units, Area, Faction, Now, Slots))
			{
				return Area;
			}
		}
		// Everybody arrives all the same, on ground that is steep or full.
		FCoopStartArea Area = MakeArea(World, Start, FRotator(0.0, Yaw, 0.0));
		Area.bAcceptsAnyGround = true;
		return Area;
	}

	TArray<ACPPResourceMaster*> ListRadixite(UWorld& World)
	{
		TArray<ACPPResourceMaster*> Fields;
		for (TActorIterator<ACPPResourceMaster> It(&World); It; ++It)
		{
			const UResourceComponent* const Component = It->GetResourceComponent();
			if (IsValid(Component) && Component->GetResourceType() == ERTSResourceType::Resource_Radixite)
			{
				Fields.Add(*It);
			}
		}
		return Fields;
	}

	/** @return The nearest actor of a kind within reach of a place; null when there is none. */
	template <typename TActor>
	TActor* FindNear(UWorld& World, const FVector& Place)
	{
		constexpr double ReachCm = 3000.0;
		TActor* Nearest = nullptr;
		double NearestSquared = FMath::Square(ReachCm);
		for (TActorIterator<TActor> It(&World); It; ++It)
		{
			const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), Place);
			if (DistanceSquared < NearestSquared)
			{
				Nearest = *It;
				NearestSquared = DistanceSquared;
			}
		}
		return Nearest;
	}

	/** The first harvesters go to the nearest fields; no two of them share one. */
	void ShareFields(TArray<ACPPResourceMaster*> Fields, TArray<FCoopStartArea>& Areas)
	{
		for (int32 Turn = 0; Turn < Players * FieldsPerPlayer; ++Turn)
		{
			FCoopStartArea& Area = Areas[Turn % Players];
			Area.bMayLackResources = true;
			const FVector Home = Area.Headquarters.GetLocation();
			int32 Nearest = INDEX_NONE;
			for (int32 Index = 0; Index < Fields.Num(); ++Index)
			{
				const double Distance = FVector::DistSquared2D(Fields[Index]->GetActorLocation(), Home);
				if (Nearest == INDEX_NONE || Distance < FVector::DistSquared2D(Fields[Nearest]->GetActorLocation(), Home))
				{
					Nearest = Index;
				}
			}
			if (Fields.IsValidIndex(Nearest))
			{
				Area.Resources[Turn / Players] = Fields[Nearest];
				Fields.RemoveAt(Nearest);
			}
		}
	}
}

bool FCoopParisMap::Read(UWorld& World, FString& OutError)
{
	using namespace CoopParisMapPrivate;
	const FTaggedActors Tagged = ListTagged(World);
	TArray<FString> Missing;
	const auto FindActor = [&Tagged, &Missing](const FName Tag) -> AActor*
	{
		AActor* const Actor = Tagged.FindRef(Tag);
		if (not IsValid(Actor))
		{
			Missing.Add(Tag.ToString());
		}
		return Actor;
	};
	const auto FindPlace = [&World, &FindActor](const FName Tag)
	{
		const AActor* const Actor = FindActor(Tag);
		return Actor ? SnapToGround(World, Actor->GetActorLocation()) : FVector::ZeroVector;
	};
	Heart = FindPlace(CoopParis::HeartTag);
	ReadMetro(World, Tagged.FindRef(CoopParis::MetroTag));
	SovietBase = FindPlace(CoopParis::SovietBaseTag);
	const AActor* const BaseActor = Tagged.FindRef(CoopParis::SovietBaseTag);
	SovietBaseRotation = BaseActor ? BaseActor->GetActorRotation() : FRotator::ZeroRotator;
	Retreat = FindPlace(CoopParis::RetreatTag);
	if (const AActor* const Light = Tagged.FindRef(CoopParis::LightBridgeTag))
	{
		Bridges.Light = Light->GetActorLocation();
	}
	for (int32 Number = 1; const AActor* const Bridge = Tagged.FindRef(CoopParis::HeavyBridgeTag(Number)); ++Number)
	{
		Bridges.Heavy.Add(Bridge->GetActorLocation());
	}
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		Crowns[Index] = Cast<ASupplyPoint>(FindActor(CoopParis::CrownTag(Crown)));
		CrownLocations[Index] = Crowns[Index].IsValid() ? Crowns[Index]->GetActorLocation() : FVector::ZeroVector;
		// The marker stands on the rim: the entrance itself is a shaft, and the growth measures the street on its own.
		const AActor* const Nest = FindActor(CoopParis::NestTag(Crown));
		Nests[Index] = Nest ? Nest->GetActorLocation() : FVector::ZeroVector;
		WeakSpots[Index] = FindPlace(CoopParis::WeakSpotTag(Crown));
		Arteries[Index] = {Nests[Index]};
		for (int32 Number = 1; const AActor* const Point = Tagged.FindRef(CoopParis::ArteryPointTag(Crown, Number)); ++Number)
		{
			Arteries[Index].Add(SnapToGround(World, Point->GetActorLocation()));
		}
		Arteries[Index].Add(Heart);
	}
	ReadCatacombs(World);
	for (int32 Index = 0; Index < Players; ++Index)
	{
		const AActor* const Start = FindActor(CoopParis::StartTag(static_cast<uint8>(Index + 1)));
		Starts[Index] = Start ? FTransform(Start->GetActorRotation(), SnapToGround(World, Start->GetActorLocation()))
			                : FTransform::Identity;
	}
	OutError = Missing.IsEmpty() ? FString() : TEXT("the map lacks ") + FString::Join(Missing, TEXT(", "));
	for (int32 Index = 0; Index < CoopParis::CrownCount && OutError.IsEmpty(); ++Index)
	{
		OutError = Crowns[Index].IsValid() ? FString() : TEXT("a crown is not a supply point");
	}
	return OutError.IsEmpty();
}

void FCoopParisMap::ReadCatacombs(UWorld& World)
{
	int32 Found = 0;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		Entrances[Index] = CoopParisMapPrivate::FindNear<AParisCatacombEntrance>(World, Nests[Index]);
		Stations[Index] = CoopParisMapPrivate::FindNear<AParisContainmentStation>(World, CrownLocations[Index]);
		Found += (Entrances[Index].IsValid() ? 1 : 0) + (Stations[Index].IsValid() ? 1 : 0);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS entrances and stations found: %d of %d"), Found, CoopParis::CrownCount * 2);
}

void FCoopParisMap::ShowBursts(const uint8 BurstNests) const
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const bool bIsBurst = (BurstNests & (1 << Index)) != 0;
		AParisCatacombEntrance* const Entrance = Entrances[Index].Get();
		AParisContainmentStation* const Station = Stations[Index].Get();
		const bool bIsNews = IsValid(Entrance) && Entrance->GetIsBurst() != bIsBurst;
		if (IsValid(Entrance))
		{
			Entrance->SetBurst(bIsBurst);
		}
		if (IsValid(Station))
		{
			Station->SetRunning(not bIsBurst);
		}
		if (bIsNews)
		{
			// Read back from the actors: both players' logs must show it.
			UE_LOG(LogTemp, Display, TEXT("RTS_PARIS entrance %s burst=%d station_running=%d"),
			       CoopParis::Name(CoopParis::CrownAt(Index)), Entrance->GetIsBurst() ? 1 : 0,
			       IsValid(Station) && Station->GetIsRunning() ? 1 : 0);
		}
	}
}

void FCoopParisMap::ReadMetro(UWorld& World, AActor* const Marker)
{
	// The rescue is a bonus: without a station the match still runs, and the stage simply fails later.
	TActorIterator<AParisMetroStation> Station(&World);
	if (Station)
	{
		MetroActor = *Station;
		Metro = CoopParisMapPrivate::SnapToGround(World, Station->GetRescueExitLocation());
		return;
	}
	MetroActor = Marker;
	Metro = IsValid(Marker) ? CoopParisMapPrivate::SnapToGround(World, Marker->GetActorLocation()) : FVector::ZeroVector;
	if (not IsValid(Marker))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the map has no metro station."));
	}
}

bool FCoopParisMap::MakeStartAreas(UWorld& World, const UCoopBerlinArrival& Units, TArray<FCoopStartArea>& OutAreas,
                                   FString& OutError) const
{
	using namespace CoopParisMapPrivate;
	if (not Units.Ready())
	{
		OutError = TEXT("the arriving units are missing");
		return false;
	}
	for (int32 Index = 0; Index < Players; ++Index)
	{
		OutAreas.Add(FindArea(World, Starts[Index], Units, static_cast<uint8>(Index + 1)));
	}
	ShareFields(ListRadixite(World), OutAreas);
	return true;
}

TOptional<FVector> FCoopParisMap::FindAnchor(const FName Anchor) const
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		if (Anchor == CoopParis::CrownTag(Crown))
		{
			return CrownLocations[Index];
		}
		if (Anchor == CoopParis::NestTag(Crown))
		{
			return Nests[Index];
		}
		if (Anchor == CoopParis::WeakSpotTag(Crown))
		{
			return WeakSpots[Index];
		}
	}
	const TMap<FName, FVector> Places =
	{
		{CoopParis::HeartTag, Heart}, {CoopParis::MetroTag, Metro}, {CoopParis::SovietBaseTag, SovietBase},
		{CoopParis::StartTag(1), Starts[0].GetLocation()}, {CoopParis::StartTag(2), Starts[1].GetLocation()}
	};
	const FVector* const Place = Places.Find(Anchor);
	return Place ? TOptional<FVector>(*Place) : TOptional<FVector>();
}
