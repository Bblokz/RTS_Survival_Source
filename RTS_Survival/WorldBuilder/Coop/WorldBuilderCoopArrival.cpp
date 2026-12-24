// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopArrival.h"

#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderCoopArrivalPrivate
{
	const TCHAR* const UnitsPath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/Arrival/DA_CoopBerlin_Arrival.DA_CoopBerlin_Arrival");
	constexpr int32 Lanes = 3;
	// The deployed headquarters stands on the start itself; the columns appear beside it and drive on a little.
	constexpr double EntryAheadCm = 2200.0;
	constexpr double LineAheadCm = 4200.0;
	constexpr double LaneWidthCm = 2200.0;
	constexpr double AlternateBehindCm = 700.0;

	struct FCrystalShares
	{
		TArray<int32> Crystals;
		double Farthest = TNumericLimits<double>::Max();
		double Total = TNumericLimits<double>::Max();

		bool GetIsBetterThan(const FCrystalShares& Other) const
		{
			return Farthest < Other.Farthest || (Farthest == Other.Farthest && Total < Other.Total);
		}
	};

	/** @return Indices of the crystals, the nearest to a place first. */
	TArray<int32> SortByDistance(const TArray<FVector2D>& Crystals, const FVector2D& Place)
	{
		TArray<int32> Sorted;
		for (int32 Index = 0; Index < Crystals.Num(); ++Index)
		{
			Sorted.Add(Index);
		}
		Sorted.StableSort([&](const int32 A, const int32 B)
		{
			return FVector2D::DistSquared(Crystals[A], Place) < FVector2D::DistSquared(Crystals[B], Place);
		});
		return Sorted;
	}

	/** The host takes these two crystals and the guest the nearest two of the others. */
	FCrystalShares MakeShares(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Starts,
	                          const int32 First, const int32 Second, const TArray<int32>& GuestSorted)
	{
		FCrystalShares Shares;
		Shares.Crystals = {First, Second};
		for (int32 Index = 0; Shares.Crystals.Num() < WorldBuilderCoopArrival::Players * WorldBuilderCoopArrival::CrystalsPerPlayer; ++Index)
		{
			if (GuestSorted[Index] != First && GuestSorted[Index] != Second)
			{
				Shares.Crystals.Add(GuestSorted[Index]);
			}
		}
		Shares.Farthest = 0.0;
		Shares.Total = 0.0;
		for (int32 Index = 0; Index < Shares.Crystals.Num(); ++Index)
		{
			const FVector2D& Start = Starts[Index / WorldBuilderCoopArrival::CrystalsPerPlayer].Position;
			const double Distance = FVector2D::Distance(Crystals[Shares.Crystals[Index]], Start);
			Shares.Farthest = FMath::Max(Shares.Farthest, Distance);
			Shares.Total += Distance;
		}
		return Shares;
	}

	/** Too few for everybody: again and again the shortest drive that is left. */
	TArray<int32> ShareFewCrystals(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Starts)
	{
		using namespace WorldBuilderCoopArrival;
		TArray<int32> Shares;
		Shares.Init(INDEX_NONE, Players * CrystalsPerPlayer);
		for (int32 Round = 0; Round < Crystals.Num(); ++Round)
		{
			int32 BestCrystal = INDEX_NONE;
			int32 BestPlace = INDEX_NONE;
			double Nearest = TNumericLimits<double>::Max();
			for (int32 Pair = 0; Pair < Crystals.Num() * Shares.Num(); ++Pair)
			{
				const int32 Crystal = Pair / Shares.Num();
				const int32 Place = Pair % Shares.Num();
				const double Distance = FVector2D::Distance(Crystals[Crystal], Starts[Place / CrystalsPerPlayer].Position);
				if (Shares[Place] == INDEX_NONE && not Shares.Contains(Crystal) && Distance < Nearest)
				{
					Nearest = Distance;
					BestCrystal = Crystal;
					BestPlace = Place;
				}
			}
			if (Shares.IsValidIndex(BestPlace))
			{
				Shares[BestPlace] = BestCrystal;
			}
		}
		return Shares;
	}

	/** @return The same shares without the crystals that are too far away. */
	TArray<int32> KeepNearOnes(TArray<int32> Shares, const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Starts)
	{
		for (int32 Place = 0; Place < Shares.Num(); ++Place)
		{
			const FVector2D& Start = Starts[Place / WorldBuilderCoopArrival::CrystalsPerPlayer].Position;
			const bool bIsNear = Crystals.IsValidIndex(Shares[Place])
				&& FVector2D::Distance(Crystals[Shares[Place]], Start) < WorldBuilderCoopArrival::CrystalRangeCm;
			Shares[Place] = bIsNear ? Shares[Place] : INDEX_NONE;
		}
		return Shares;
	}

	FCoopStartArea MakeArea(const UWorldBuilderTerrain& Terrain, const FWorldBuilderStart& Start, const FRotator& Direction)
	{
		const FVector2D Ahead(Direction.RotateVector(FVector::ForwardVector));
		const FVector2D Aside(Direction.RotateVector(FVector::RightVector));
		const auto MakePlace = [&](const double AheadCm, const double AsideCm)
		{
			const FVector2D Position = Start.Position + Ahead * AheadCm + Aside * AsideCm;
			return FTransform(Direction, FVector(Position, Terrain.GetGroundZ(FVector(Position, 0.0))));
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

	/** Tries the direction of the start first and then turns around it, for a start with a cliff or trees in front. */
	void FindArea(const UWorldBuilderTerrain& Terrain, const FWorldBuilderStart& Start, const UCoopBerlinArrival& Units,
	              const ERTSFaction Faction, FCoopStartArea& OutArea)
	{
		constexpr int32 Directions = 8;
		constexpr int64 Now = 0;
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const FRotator Direction(0.0, Start.Yaw + Index * 360.0 / Directions, 0.0);
			OutArea = MakeArea(Terrain, Start, Direction);
			TArray<FCoopOpeningSlot> Slots;
			if (FCoopArrivalDirector::MakeSlots(*Terrain.GetWorld(), Units, OutArea, Faction, Now, Slots))
			{
				return;
			}
		}
		// Everybody arrives all the same, on ground that is steep or full.
		OutArea = MakeArea(Terrain, Start, FRotator(0.0, Start.Yaw, 0.0));
		OutArea.bAcceptsAnyGround = true;
	}

	TArray<ACPPResourceMaster*> ListCrystals(const TArray<TWeakObjectPtr<AActor>>& Objects)
	{
		TArray<ACPPResourceMaster*> Crystals;
		for (const TWeakObjectPtr<AActor>& Object : Objects)
		{
			ACPPResourceMaster* const Resource = Cast<ACPPResourceMaster>(Object.Get());
			const UResourceComponent* const Component = IsValid(Resource) ? Resource->GetResourceComponent() : nullptr;
			if (IsValid(Component) && Component->GetResourceType() == ERTSResourceType::Resource_Radixite)
			{
				Crystals.Add(Resource);
			}
		}
		return Crystals;
	}

	/** A player for whom there is no crystal gets harvesters that wait. */
	void FillResources(const FWorldBuilderMapHeader& Header, const TArray<ACPPResourceMaster*>& Crystals,
	                   TArray<FCoopStartArea>& Areas)
	{
		TArray<FVector2D> Positions;
		for (const ACPPResourceMaster* const Crystal : Crystals)
		{
			Positions.Add(FVector2D(Crystal->GetActorLocation()));
		}
		const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Positions, Header.Starts);
		for (int32 Index = 0; Index < Shares.Num(); ++Index)
		{
			FCoopStartArea& Area = Areas[Index / WorldBuilderCoopArrival::CrystalsPerPlayer];
			Area.bMayLackResources = true;
			Area.Resources[Index % WorldBuilderCoopArrival::CrystalsPerPlayer] =
				Crystals.IsValidIndex(Shares[Index]) ? Crystals[Shares[Index]] : nullptr;
		}
	}
}

TArray<int32> WorldBuilderCoopArrival::ShareCrystals(const TArray<FVector2D>& Crystals,
                                                     const TArray<FWorldBuilderStart>& Starts)
{
	using namespace WorldBuilderCoopArrivalPrivate;
	constexpr int32 Needed = Players * CrystalsPerPlayer;
	if (Crystals.Num() < Needed)
	{
		return KeepNearOnes(ShareFewCrystals(Crystals, Starts), Crystals, Starts);
	}
	FCrystalShares Best;
	const TArray<int32> HostSorted = SortByDistance(Crystals, Starts[0].Position);
	const TArray<int32> GuestSorted = SortByDistance(Crystals, Starts[1].Position);
	// The guest takes two at most, so the host never needs more than its nearest four to choose from.
	for (int32 First = 0; First < Needed; ++First)
	{
		for (int32 Second = First + 1; Second < Needed; ++Second)
		{
			const FCrystalShares Shares = MakeShares(Crystals, Starts, HostSorted[First], HostSorted[Second], GuestSorted);
			Best = Shares.GetIsBetterThan(Best) ? Shares : Best;
		}
	}
	return KeepNearOnes(Best.Crystals, Crystals, Starts);
}

UCoopBerlinArrival* WorldBuilderCoopArrival::LoadUnits()
{
	using namespace WorldBuilderCoopArrivalPrivate;
	UCoopBerlinArrival* const Units = LoadObject<UCoopBerlinArrival>(nullptr, UnitsPath);
	if (not IsValid(Units))
	{
		return nullptr;
	}
	for (const TPair<EBerlinArrivalUnit, TSoftClassPtr<AActor>>& Unit : Units->Classes)
	{
		Unit.Value.LoadSynchronous();
	}
	return Units->Ready() ? Units : nullptr;
}

bool WorldBuilderCoopArrival::MakeAreas(const UWorldBuilderTerrain& Terrain, const FWorldBuilderMapHeader& Header,
                                        const UCoopBerlinArrival& Units,
                                        const TArray<TWeakObjectPtr<AActor>>& Objects, TArray<FCoopStartArea>& OutAreas,
                                        FString& OutError)
{
	using namespace WorldBuilderCoopArrivalPrivate;
	if (Header.Starts.Num() < Players)
	{
		OutError = TEXT("the map has no start for both players");
		return false;
	}
	for (int32 Player = 0; Player < Players; ++Player)
	{
		const ERTSFaction Faction = FRTSPlayerStates::FactionFor(Terrain.GetWorld(), Player + 1);
		FindArea(Terrain, Header.Starts[Player], Units, Faction, OutAreas.AddDefaulted_GetRef());
	}
	FillResources(Header, ListCrystals(Objects), OutAreas);
	return true;
}
