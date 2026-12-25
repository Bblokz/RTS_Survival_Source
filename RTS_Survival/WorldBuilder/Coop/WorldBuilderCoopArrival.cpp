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

	struct FCrystalDrive
	{
		int32 Crystal = INDEX_NONE;
		double DistanceCm = 0.0;
	};

	/** Crystals for the harvesters of both players, one harvester after the other. */
	struct FCrystalShares
	{
		TArray<int32> Crystals;
		int32 Working = INDEX_NONE;
		double Farthest = 0.0;
		double Total = 0.0;

		/** As many harvesters as possible work; then the longest drive counts, and then all of them together. */
		bool GetIsBetterThan(const FCrystalShares& Other) const
		{
			return MakeTuple(-Working, Farthest, Total) < MakeTuple(-Other.Working, Other.Farthest, Other.Total);
		}

		/** @return The same with a crystal, or none, for the next harvester. */
		FCrystalShares With(const FCrystalDrive& Drive) const
		{
			FCrystalShares Longer = *this;
			Longer.Crystals.Add(Drive.Crystal);
			Longer.Working += Drive.Crystal == INDEX_NONE ? 0 : 1;
			Longer.Farthest = FMath::Max(Farthest, Drive.DistanceCm);
			Longer.Total += Drive.DistanceCm;
			return Longer;
		}
	};

	/** @return The crystals that harvesters from this start can go to, the nearest first. */
	TArray<FCrystalDrive> ListDrives(const TArray<FVector2D>& Crystals, const FVector2D& Start)
	{
		using namespace WorldBuilderCoopArrival;
		TArray<FCrystalDrive> Drives;
		for (int32 Index = 0; Index < Crystals.Num(); ++Index)
		{
			const double DistanceCm = FVector2D::Distance(Crystals[Index], Start);
			if (DistanceCm < CrystalRangeCm)
			{
				Drives.Add({Index, DistanceCm});
			}
		}
		Drives.StableSort([](const FCrystalDrive& A, const FCrystalDrive& B) { return A.DistanceCm < B.DistanceCm; });
		// The other harvesters can take one less than this, so nobody ever needs a farther one.
		constexpr int32 Most = Players * CrystalsPerPlayer;
		Drives.SetNum(FMath::Min(Drives.Num(), Most));
		return Drives;
	}

	/** Goes through everything that the harvesters without a share can still get. @param Drives Of each player. */
	void TryShares(const TArray<TArray<FCrystalDrive>>& Drives, const FCrystalShares& Shares, FCrystalShares& Best)
	{
		using namespace WorldBuilderCoopArrival;
		const int32 Harvester = Shares.Crystals.Num();
		if (Harvester >= Players * CrystalsPerPlayer)
		{
			Best = Shares.GetIsBetterThan(Best) ? Shares : Best;
			return;
		}
		for (const FCrystalDrive& Drive : Drives[Harvester / CrystalsPerPlayer])
		{
			if (not Shares.Crystals.Contains(Drive.Crystal))
			{
				TryShares(Drives, Shares.With(Drive), Best);
			}
		}
		TryShares(Drives, Shares.With(FCrystalDrive()), Best);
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
	TArray<TArray<FCrystalDrive>> Drives;
	for (int32 Player = 0; Player < Players; ++Player)
	{
		Drives.Add(ListDrives(Crystals, Starts[Player].Position));
	}
	FCrystalShares Nobody;
	Nobody.Working = 0;
	FCrystalShares Best;
	TryShares(Drives, Nobody, Best);
	return Best.Crystals;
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
