// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMirror.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectCounts.h"
#include "Algo/Count.h"
#include "Algo/ForEach.h"
#include "Algo/MinElement.h"
#include "Algo/StableSort.h"
#include "Algo/Transform.h"
#include "WorldBuilderFogMirror.h"
#include "WorldBuilderLampMirror.h"
#include "WorldBuilderHistory.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMirror"

namespace WorldBuilderMirrorPrivate
{
	constexpr float FullCircle = 360.f;
	using WorldBuilderMirror::SamePlaceCm;
	constexpr int32 MaxMaps = 4;

	/** @return The direction from the middle to the source part, in steps to the north and the east. */
	FIntPoint GetDirection(const EWorldBuilderMirrorSide Side)
	{
		static const FIntPoint Directions[] = {
			FIntPoint(1, 0), FIntPoint(1, 1), FIntPoint(0, 1), FIntPoint(-1, 1),
			FIntPoint(-1, 0), FIntPoint(-1, -1), FIntPoint(0, -1), FIntPoint(1, -1)
		};
		return Directions[static_cast<int32>(Side)];
	}

	bool GetIsCorner(const FIntPoint& Direction)
	{
		return Direction.X != 0 && Direction.Y != 0;
	}

	bool GetIsFour(const EWorldBuilderMirrorWay Way)
	{
		return Way == EWorldBuilderMirrorWay::TurnFour || Way == EWorldBuilderMirrorWay::FlipFour;
	}

	/** @return Directions into the source part, square to its edges through the middle of the map. */
	TArray<FVector2D, TInlineAllocator<2>> GetEdges(const FWorldBuilderMirrorOptions& Options)
	{
		const FIntPoint Direction = GetDirection(Options.Side);
		if (not GetIsFour(Options.Way))
		{
			return {FVector2D(Direction).GetSafeNormal()};
		}
		if (GetIsCorner(Direction))
		{
			return {FVector2D(Direction.X, 0.0), FVector2D(0.0, Direction.Y)};
		}
		const FIntPoint Across(-Direction.Y, Direction.X);
		return {FVector2D(Direction + Across).GetSafeNormal(), FVector2D(Direction - Across).GetSafeNormal()};
	}

	/** @return The flip that swaps the source part with the part across from it. */
	FWorldBuilderMirrorMap MakeFlip(const FIntPoint& Direction)
	{
		const int32 LengthSquared = Direction.X * Direction.X + Direction.Y * Direction.Y;
		const int32 Mixed = -2 * Direction.X * Direction.Y / LengthSquared;
		return {FIntPoint(1 - 2 * Direction.X * Direction.X / LengthSquared, Mixed),
			FIntPoint(Mixed, 1 - 2 * Direction.Y * Direction.Y / LengthSquared)};
	}

	/** The vertices that must become equal, and how much each of them counts. */
	struct FOrbit
	{
		int32 Indices[MaxMaps];
		float Shares[MaxMaps];
		int32 Count = 0;
	};

	/** Finds the vertices that belong together; the depth inside the source part decides their shares. */
	class FOrbitFinder
	{
	public:
		FOrbitFinder(const FWorldBuilderMirrorOptions& Options, const FIntPoint& VertexCount, const float QuadSizeCm)
			: M_Maps(WorldBuilderMirror::GetMaps(Options))
			, M_Edges(GetEdges(Options))
			, M_Width(VertexCount.X)
			, M_SeamQuads(Options.SeamM * CmPerMetre / FMath::Max(QuadSizeCm, 1.f))
		{
		}

		/** @return False when another vertex of the same orbit comes first, so each orbit is handled once. */
		bool Find(const int32 X, const int32 Y, FOrbit& OutOrbit) const
		{
			// Twice the distance to the middle, so that it stays a whole number.
			const int32 Last = M_Width - 1;
			const FIntPoint Point(2 * X - Last, 2 * Y - Last);
			const int32 OwnIndex = Y * M_Width + X;
			float Total = 0.f;
			OutOrbit.Count = 0;
			for (const FWorldBuilderMirrorMap& Map : M_Maps)
			{
				const FIntPoint Copy = Map.Apply(Point);
				const int32 Index = (Copy.Y + Last) / 2 * M_Width + (Copy.X + Last) / 2;
				if (Index < OwnIndex)
				{
					return false;
				}
				const float Share = GetShare(Copy);
				OutOrbit.Indices[OutOrbit.Count] = Index;
				OutOrbit.Shares[OutOrbit.Count] = Share;
				++OutOrbit.Count;
				Total += Share;
			}
			for (int32 Index = 0; Index < OutOrbit.Count; ++Index)
			{
				OutOrbit.Shares[Index] /= Total;
			}
			return true;
		}

	private:
		float GetShare(const FIntPoint& Point) const
		{
			double Depth = TNumericLimits<double>::Max();
			for (const FVector2D& Edge : M_Edges)
			{
				Depth = FMath::Min(Depth, FVector2D::DotProduct(FVector2D(Point), Edge) * 0.5);
			}
			constexpr float Half = 0.5f;
			if (FMath::Abs(Depth) < UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				return Half;
			}
			if (M_SeamQuads <= 0.f)
			{
				return Depth > 0.0 ? 1.f : 0.f;
			}
			return FMath::SmoothStep(0.f, 1.f, Half + static_cast<float>(Depth) / M_SeamQuads);
		}

		static constexpr float CmPerMetre = 100.f;
		TArray<FWorldBuilderMirrorMap> M_Maps;
		TArray<FVector2D, TInlineAllocator<2>> M_Edges;
		int32 M_Width = 0;
		float M_SeamQuads = 0.f;
	};

	void MirrorHeights(const FOrbit& Orbit, TArray<float>& Heights)
	{
		const float First = Heights[Orbit.Indices[0]];
		bool bIsEven = true;
		float Height = 0.f;
		for (int32 Index = 0; Index < Orbit.Count; ++Index)
		{
			bIsEven &= Heights[Orbit.Indices[Index]] == First;
			Height += Heights[Orbit.Indices[Index]] * Orbit.Shares[Index];
		}
		// The shares add up to one only nearly, and mirroring again must change nothing.
		for (int32 Index = 0; not bIsEven && Index < Orbit.Count; ++Index)
		{
			Heights[Orbit.Indices[Index]] = Height;
		}
	}

	/** Blends the layers; the strongest one takes what rounding leaves over, so they keep summing to the full weight. */
	void MirrorWeights(const FOrbit& Orbit, FWorldBuilderTerrainData& Terrain, TArray<int32>& Blended)
	{
		int32 Total = 0;
		int32 Strongest = 0;
		for (int32 Layer = 0; Layer < Terrain.GetLayerCount(); ++Layer)
		{
			const TArray<uint8>& Weights = Terrain.GetWeights(Layer);
			float Weight = 0.f;
			for (int32 Index = 0; Index < Orbit.Count; ++Index)
			{
				Weight += Weights[Orbit.Indices[Index]] * Orbit.Shares[Index];
			}
			Blended[Layer] = FMath::FloorToInt32(Weight + UE_KINDA_SMALL_NUMBER);
			Total += Blended[Layer];
			Strongest = Blended[Layer] > Blended[Strongest] ? Layer : Strongest;
		}
		Blended[Strongest] += FWorldBuilderTerrainData::FullWeight - Total;
		for (int32 Layer = 0; Layer < Terrain.GetLayerCount(); ++Layer)
		{
			for (int32 Index = 0; Index < Orbit.Count; ++Index)
			{
				Terrain.GetMutableWeights(Layer)[Orbit.Indices[Index]] = static_cast<uint8>(Blended[Layer]);
			}
		}
	}

	/** Finds objects by kind and place, so that mirroring twice does not put two of them in one place. */
	class FObjectPlaces
	{
	public:
		using FGetIsFree = TFunctionRef<bool(int32 Number)>;

		/**
		 * @param HeightCm How high the object is lifted; unset finds one at any height, because things can be stacked.
		 * @param GetIsFree Whether an object with this number counts.
		 * @return The number given with the object of this kind that stands here, or null without one.
		 */
		const int32* Find(const FName Kind, const FVector2D& Position, const TOptional<float>& HeightCm, const FGetIsFree GetIsFree) const
		{
			const FIntPoint Cell = GetCell(Position);
			for (int32 Neighbour = 0; Neighbour < NeighbourCells; ++Neighbour)
			{
				const FIntPoint Offset(Neighbour % CellsPerRow - 1, Neighbour / CellsPerRow - 1);
				for (auto It = M_Places.CreateConstKeyIterator(Cell + Offset); It; ++It)
				{
					const FPlace& Place = It.Value();
					const bool bIsHere = Place.Kind == Kind && FVector2D::Distance(Place.Position, Position) < SamePlaceCm;
					const bool bIsAsHigh = not HeightCm || FMath::Abs(Place.HeightCm - HeightCm.GetValue()) < SamePlaceCm;
					if (bIsHere && bIsAsHigh && GetIsFree(Place.Number))
					{
						return &Place.Number;
					}
				}
			}
			return nullptr;
		}

		void Add(const FWorldBuilderObject& Object, const FVector2D& Middle, const int32 Number)
		{
			M_Places.Add(GetCell(Middle), {Object.CatalogId, Middle, Object.LiftCm, Number});
		}

	private:
		struct FPlace
		{
			FName Kind;
			FVector2D Position;
			float HeightCm = 0.f;
			int32 Number = INDEX_NONE;
		};

		static FIntPoint GetCell(const FVector2D& Position)
		{
			return FIntPoint(FMath::FloorToInt32(Position.X / CellCm), FMath::FloorToInt32(Position.Y / CellCm));
		}

		static constexpr double CellCm = 100.0;
		static constexpr int32 CellsPerRow = 3;
		static constexpr int32 NeighbourCells = CellsPerRow * CellsPerRow;
		TMultiMap<FIntPoint, FPlace> M_Places;
	};

	/** @return Whether two objects of one kind at one place also look the same. */
	bool GetLooksSame(const FWorldBuilderObject& One, const FWorldBuilderObject& Other)
	{
		constexpr float SameYaw = 0.1f;
		FWorldBuilderObject Moved = One;
		Moved.Key = Other.Key;
		Moved.Position = Other.Position;
		Moved.Yaw = Other.Yaw;
		return Moved == Other && FMath::Abs(FMath::FindDeltaAngleDegrees(One.Yaw, Other.Yaw)) < SameYaw;
	}

	FVector2D ClampToMap(const FWorldBuilderMapHeader& Header, const FVector2D& Position, const double Margin = 0.0)
	{
		const double Edge = Header.GetHalfExtentCm() - Margin;
		return FVector2D(FMath::Clamp(Position.X, -Edge, Edge), FMath::Clamp(Position.Y, -Edge, Edge));
	}

	EWorldBuilderOwner GetOwnerOfCopy(const FWorldBuilderMapHeader& Header, const EWorldBuilderOwner Owner,
	                                  const FWorldBuilderMirrorMap& Map)
	{
		// Starts that the player placed by hand are not mirrored to the centimetre.
		constexpr double WithinCm = 1000.0;
		const int32 Start = WorldBuilderOwners::GetStart(WorldBuilderOwners::Fit(Owner, Header.Type));
		if (not Header.Starts.IsValidIndex(Start))
		{
			return Owner;
		}
		const int32 Twin = WorldBuilderMirror::FindStart(Header.Starts, Map.Apply(Header.Starts[Start].Position), WithinCm);
		const EWorldBuilderOwner Found = WorldBuilderOwners::GetStartOwner(Twin, Header.Type);
		return Found == EWorldBuilderOwner::None ? Owner : Found;
	}

	/** @return Whether units of a player that land here on a co-op map belong to the second one. */
	bool GetIsNearSecondPlayer(const FWorldBuilderMapHeader& Header, const FWorldBuilderGroup& Group)
	{
		constexpr int32 SecondPlayer = 1;
		if (not Group.GetIsOwn() || Header.Type != EWorldBuilderMapType::Coop || not Header.Starts.IsValidIndex(SecondPlayer))
		{
			return false;
		}
		return FVector2D::DistSquared(Group.Position, Header.Starts[SecondPlayer].Position)
			< FVector2D::DistSquared(Group.Position, Header.Starts[0].Position);
	}

	/** What a mirrored map holds; made before anything changes, so the limits can be checked first. */
	struct FPlan
	{
		// Units on the source side whose player got another number.
		TArray<FWorldBuilderObjectChange> ChangedObjects;
		TArray<int32> RemovedObjects;
		TArray<FWorldBuilderObject> AddedObjects;
		TArray<FWorldBuilderStart> Starts;
		FWorldBuilderMission Mission;
		TArray<FWorldBuilderRoad> Roads;
		TArray<FWorldBuilderFog> Fog;
		TArray<FWorldBuilderLamp> Lamps;
	};

	/** Works out the mirrored content of a map without changing the map. */
	class FPlanner
	{
	public:
		FPlanner(const FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options,
		         WorldBuilderMirror::FGetMiddle GetMiddle, TFunctionRef<int32()> TakeKey)
			: M_Document(Document)
			, M_Header(Document.Header)
			, M_Options(Options)
			, M_GetMiddle(GetMiddle)
			, M_TakeKey(TakeKey)
			, M_Maps(WorldBuilderMirror::GetMaps(Options))
		{
		}

		FPlan Make()
		{
			M_Plan.Starts = M_Document.Header.Starts;
			M_Plan.Mission = M_Document.Mission;
			M_Plan.Roads = M_Document.Roads;
			M_Plan.Fog = M_Document.Fog;
			M_Plan.Lamps = M_Document.Lamps;
			if (M_Options.bStarts)
			{
				// First, because the starts say who owns the copy of a unit.
				MirrorStarts();
				M_Header.Starts = M_Plan.Starts;
			}
			if (M_Options.bObjects)
			{
				MirrorObjects();
				MirrorRoads();
			}
			else
			{
				RenumberObjects();
			}
			if (M_Options.bFog)
			{
				M_Plan.Fog = WorldBuilderFogMirror::Copy(M_Options, M_Document.Fog, M_Document.Header.GetHalfExtentCm(), M_TakeKey);
			}
			if (M_Options.bLamps)
			{
				M_Plan.Lamps = WorldBuilderLampMirror::Copy(M_Options, M_Document.Lamps, M_Document.Header.GetHalfExtentCm(), M_TakeKey);
			}
			if (M_Options.bForces && M_Document.Header.Type != EWorldBuilderMapType::Skirmish)
			{
				MirrorForces();
			}
			M_Plan.Mission.DropTargets(TSet<int32>(M_Plan.RemovedObjects));
			return MoveTemp(M_Plan);
		}

	private:
		double GetDepth(const FVector2D& Position) const { return WorldBuilderMirror::GetDepth(M_Options, Position); }
		bool GetIsSource(const FVector2D& Position) const { return GetDepth(Position) >= -SamePlaceCm; }
		FVector2D FindMiddle(const FWorldBuilderObject& Object) const { return WorldBuilderMirror::GetFootMiddle(Object, M_GetMiddle); }

		/** On a skirmish map a unit belongs to the number of a start, so it follows when starts before it went. */
		FWorldBuilderObject GetWithNewNumber(const FWorldBuilderObject& Object) const
		{
			const int32 Start = WorldBuilderOwners::GetStart(WorldBuilderOwners::Fit(Object.Owner, M_Header.Type));
			FWorldBuilderObject Changed = Object;
			if (M_Header.Type == EWorldBuilderMapType::Skirmish && M_StartNumbers.IsValidIndex(Start) && M_StartNumbers[Start] != Start)
			{
				Changed.Owner = WorldBuilderOwners::GetStartOwner(M_StartNumbers[Start], M_Header.Type);
			}
			return Changed;
		}

		/** Objects that stay as they are still belong to the players of the starts, which can have new numbers. */
		void RenumberObjects()
		{
			for (const FWorldBuilderObject& Object : M_Document.Objects)
			{
				const FWorldBuilderObject Renumbered = GetWithNewNumber(Object);
				if (Renumbered != Object)
				{
					M_Plan.ChangedObjects.Add({Object, Renumbered});
				}
			}
		}

		void MirrorObjects()
		{
			TArray<FWorldBuilderObject> Sources;
			TArray<const FWorldBuilderObject*> Others;
			FObjectPlaces Places;
			for (const FWorldBuilderObject& Object : M_Document.Objects)
			{
				// The middle counts: the pivot of some objects lies at their side.
				const FVector2D Middle = FindMiddle(Object);
				if (not GetIsSource(Middle))
				{
					Others.Add(&Object);
					continue;
				}
				const FWorldBuilderObject& Source = Sources.Add_GetRef(GetWithNewNumber(Object));
				if (Source != Object)
				{
					M_Plan.ChangedObjects.Add({Object, Source});
				}
				Places.Add(Object, Middle, INDEX_NONE);
			}
			TArray<FWorldBuilderObject> Copies;
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				for (const FWorldBuilderObject& Source : Sources)
				{
					AddCopy(Source, M_Maps[Index], Places, Copies);
				}
			}
			KeepOrReplace(Others, Places, Copies);
		}

		void AddCopy(const FWorldBuilderObject& Source, const FWorldBuilderMirrorMap& Map, FObjectPlaces& Places,
		             TArray<FWorldBuilderObject>& Copies) const
		{
			const FWorldBuilderObject Copy = WorldBuilderMirror::CopyObject(M_Header, Source, Map, M_GetMiddle);
			const FVector2D Middle = FindMiddle(Copy);
			if (not Places.Find(Copy.CatalogId, Middle, Copy.LiftCm, [](int32) { return true; }))
			{
				Places.Add(Copy, Middle, Copies.Add(Copy));
			}
		}

		/** An object that already stands where a copy goes keeps its key, so an objective keeps its target. */
		void KeepOrReplace(const TArray<const FWorldBuilderObject*>& Others, const FObjectPlaces& Places,
		                   const TArray<FWorldBuilderObject>& Copies)
		{
			TBitArray<> Present(false, Copies.Num());
			TArray<const FWorldBuilderObject*> Left;
			for (const FWorldBuilderObject* const Other : Others)
			{
				if (not KeepOne(*Other, Places, Other->LiftCm, Copies, Present))
				{
					Left.Add(Other);
				}
			}
			for (const FWorldBuilderObject* const Other : Left)
			{
				// The player may have lifted the source since the last time.
				const bool bIsKept = KeepOne(*Other, Places, TOptional<float>(), Copies, Present);
				if (not bIsKept && M_Options.bClearRest)
				{
					M_Plan.RemovedObjects.Add(Other->Key);
				}
			}
			for (int32 Index = 0; Index < Copies.Num(); ++Index)
			{
				if (not Present[Index])
				{
					M_Plan.AddedObjects.Add(Copies[Index]);
				}
			}
		}

		/** @return Whether the object stands where a copy goes that no other one stands for yet; it becomes that copy when the rest is cleared. */
		bool KeepOne(const FWorldBuilderObject& Other, const FObjectPlaces& Places, const TOptional<float>& HeightCm,
		             const TArray<FWorldBuilderObject>& Copies, TBitArray<>& Present)
		{
			const int32* const Found = Places.Find(Other.CatalogId, FindMiddle(Other), HeightCm, [&Present](const int32 Number)
			{
				return Number != INDEX_NONE && not Present[Number];
			});
			if (not Found)
			{
				return false;
			}
			Present[*Found] = true;
			if (M_Options.bClearRest && not GetLooksSame(Other, Copies[*Found]))
			{
				FWorldBuilderObject Changed = Copies[*Found];
				Changed.Key = Other.Key;
				M_Plan.ChangedObjects.Add({Other, Changed});
			}
			return true;
		}

		/** A road that crosses the seam is cut there, so its copies go on from the same place. */
		void MirrorRoads()
		{
			TArray<FWorldBuilderRoad> Sources;
			TArray<FWorldBuilderRoad> Roads;
			for (const FWorldBuilderRoad& Road : M_Document.Roads)
			{
				TArray<FWorldBuilderRoad> Parts;
				AddRoadParts(Road, Parts);
				if (Parts.IsEmpty() && not M_Options.bClearRest)
				{
					Roads.Add(Road);
				}
				Roads.Append(Parts);
				Sources.Append(Parts);
			}
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				for (const FWorldBuilderRoad& Source : Sources)
				{
					FWorldBuilderRoad Copy = Source;
					Algo::ForEach(Copy.Points, [&](FVector2D& Point) { Point = ClampToMap(M_Header, M_Maps[Index].Apply(Point)); });
					if (FindSameRoad(Roads, Copy))
					{
						continue;
					}
					// A road that already lies there keeps its key, so mirroring twice changes nothing.
					const FWorldBuilderRoad* const Same = FindSameRoad(M_Document.Roads, Copy);
					Copy.Key = Same ? Same->Key : INDEX_NONE;
					Roads.Add(Copy);
				}
			}
			TSet<int32> Keys;
			for (FWorldBuilderRoad& Road : Roads)
			{
				if (Road.Key == INDEX_NONE || Keys.Contains(Road.Key))
				{
					Road.Key = M_TakeKey();
				}
				Keys.Add(Road.Key);
			}
			M_Plan.Roads = MoveTemp(Roads);
		}

		static const FWorldBuilderRoad* FindSameRoad(const TArray<FWorldBuilderRoad>& Roads, const FWorldBuilderRoad& Wanted)
		{
			return Roads.FindByPredicate([&Wanted](const FWorldBuilderRoad& Road)
			{
				return WorldBuilderMirror::GetIsSameRoad(Road, Wanted);
			});
		}

		/** Adds the parts of a road that lie in the source part of the map. The first part keeps the key. */
		void AddRoadParts(const FWorldBuilderRoad& Road, TArray<FWorldBuilderRoad>& Parts) const
		{
			constexpr int32 LeastPoints = 2;
			const FWorldBuilderRoadCurve Curve(Road.Points);
			FWorldBuilderRoad Part = Road;
			Part.Points.Reset();
			const auto FinishPart = [&]
			{
				if (Part.Points.Num() >= LeastPoints)
				{
					Parts.Add(Part);
					Part.Key = INDEX_NONE;
				}
				Part.Points.Reset();
			};
			for (int32 Index = 0; Index < Road.Points.Num(); ++Index)
			{
				const FVector2D& Point = Road.Points[Index];
				const bool bIsSource = GetIsSource(Point);
				if (Index > 0 && bIsSource != GetIsSource(Road.Points[Index - 1]))
				{
					AddSeam(Curve, bIsSource ? Index : Index - 1, bIsSource ? Index - 1 : Index, Road.WidthCm, Part.Points);
				}
				if (bIsSource)
				{
					Part.Points.Add(Point);
					continue;
				}
				FinishPart();
			}
			FinishPart();
		}

		/**
		 * @brief Turned around the middle, a road that crosses the seam a little beside it would go on a little to the other
		 * side, with a step in it. Led through the middle, it meets its own copy.
		 */
		FVector2D LeadThroughMiddle(const FVector2D& OnSeam, const float WidthCm) const
		{
			constexpr double ReachInWidths = 1.5;
			const bool bIsTurned = M_Options.Way == EWorldBuilderMirrorWay::Turn || M_Options.Way == EWorldBuilderMirrorWay::TurnFour;
			return bIsTurned && OnSeam.Size() < WidthCm * ReachInWidths ? FVector2D::ZeroVector : OnSeam;
		}

		/** Adds the place where a road leaves the source part between two points; one that ends on the seam needs none. */
		void AddSeam(const FWorldBuilderRoadCurve& Road, const int32 InsidePoint, const int32 OutsidePoint,
		             const float WidthCm, TArray<FVector2D>& Points) const
		{
			double Inside = Road.GetDistanceOfPoint(InsidePoint);
			double Outside = Road.GetDistanceOfPoint(OutsidePoint);
			if (GetDepth(Road.GetPosition(Inside)) <= SamePlaceCm)
			{
				return;
			}
			constexpr int32 Halvings = 24;
			for (int32 Step = 0; Step < Halvings; ++Step)
			{
				const double Middle = (Inside + Outside) * 0.5;
				(GetDepth(Road.GetPosition(Middle)) >= 0.0 ? Inside : Outside) = Middle;
			}
			Points.Add(LeadThroughMiddle(Road.GetPosition(Inside), WidthCm));
		}

		/** @return The mirrored places of the starts on the source side; none twice and none where a source stands. */
		TArray<FWorldBuilderStart> MakeStartCopies() const
		{
			const TArray<FWorldBuilderStart> Sources = M_Plan.Starts.FilterByPredicate([this](const FWorldBuilderStart& Start)
			{
				return GetIsSource(Start.Position);
			});
			TArray<FWorldBuilderStart> Copies;
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				for (const FWorldBuilderStart& Source : Sources)
				{
					const FVector2D Position = M_Maps[Index].Apply(Source.Position);
					const bool bIsTaken = WorldBuilderMirror::FindStart(Sources, Position, SamePlaceCm) != INDEX_NONE
						|| WorldBuilderMirror::FindStart(Copies, Position, SamePlaceCm) != INDEX_NONE;
					if (not bIsTaken)
					{
						Copies.Add({Position, M_Maps[Index].ApplyToYaw(Source.Yaw)});
					}
				}
			}
			return Copies;
		}

		/** The number of a start says who begins there, so a start that moves keeps its number. */
		void MirrorStarts()
		{
			TArray<FWorldBuilderStart>& Starts = M_Plan.Starts;
			TArray<FWorldBuilderStart> Copies = MakeStartCopies();
			// A start that already stands where a copy goes stays that one, before the others look for the nearest.
			Algo::StableSortBy(Copies, [&Starts](const FWorldBuilderStart& Copy)
			{
				return WorldBuilderMirror::FindStart(Starts, Copy.Position, SamePlaceCm) == INDEX_NONE;
			});
			TArray<int32> Free;
			for (int32 Index = 0; Index < Starts.Num() && M_Options.bClearRest; ++Index)
			{
				if (not GetIsSource(Starts[Index].Position))
				{
					Free.Add(Index);
				}
			}
			for (const FWorldBuilderStart& Copy : Copies)
			{
				if (Free.IsEmpty())
				{
					if (WorldBuilderMirror::FindStart(Starts, Copy.Position, SamePlaceCm) == INDEX_NONE)
					{
						Starts.Add(Copy);
					}
					continue;
				}
				const int32* const Nearest = Algo::MinElementBy(Free, [&](const int32 Index)
				{
					return FVector2D::DistSquared(Starts[Index].Position, Copy.Position);
				});
				const int32 Slot = *Nearest;
				Starts[Slot] = Copy;
				Free.RemoveSingle(Slot);
			}
			M_StartNumbers.Reset();
			const int32 Kept = M_Document.Header.Starts.Num() - Free.Num();
			for (int32 Index = 0; Index < M_Document.Header.Starts.Num(); ++Index)
			{
				// Units without a start wait for one with a number behind those that are left, each player with one of its own.
				const int32 Lower = Algo::CountIf(Free, [Index](const int32 Gone) { return Gone < Index; });
				M_StartNumbers.Add(Free.Contains(Index) ? Kept + Lower : Index - Lower);
			}
			for (int32 Index = Free.Num() - 1; Index >= 0; --Index)
			{
				Starts.RemoveAt(Free[Index]);
			}
		}

		void MirrorForces()
		{
			FWorldBuilderMission& Mission = M_Plan.Mission;
			const TArray<FWorldBuilderGroup> Groups = Mission.Groups.FilterByPredicate([this](const FWorldBuilderGroup& Group)
			{
				return GetIsSource(Group.Position);
			});
			// A route may lead out of the part; its points come along.
			const TArray<FWorldBuilderPoint> Points = Mission.Points.FilterByPredicate([&](const FWorldBuilderPoint& Point)
			{
				return GetIsSource(Point.Position) || Groups.ContainsByPredicate([&Point](const FWorldBuilderGroup& Group)
				{
					return Group.GetUsesPoint(Point.Key);
				});
			});
			TSet<int32> Kept;
			Algo::Transform(Groups, Kept, &FWorldBuilderGroup::Key);
			Algo::Transform(Points, Kept, &FWorldBuilderPoint::Key);
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				const TMap<int32, int32> PointCopies = CopyPoints(Points, M_Maps[Index]);
				for (const TPair<int32, int32>& Copy : PointCopies)
				{
					Kept.Add(Copy.Value);
				}
				Kept.Append(CopyGroups(Groups, M_Maps[Index], PointCopies, Kept));
			}
			if (M_Options.bClearRest)
			{
				ClearForces(Kept);
			}
			Mission.FollowPoints();
		}

		void ClearForces(const TSet<int32>& Kept)
		{
			FWorldBuilderMission& Mission = M_Plan.Mission;
			Mission.Points.RemoveAll([&Kept](const FWorldBuilderPoint& Point) { return not Kept.Contains(Point.Key); });
			Mission.Groups.RemoveAll([&Kept](const FWorldBuilderGroup& Group) { return not Kept.Contains(Group.Key); });
			TSet<int32> Gone;
			Algo::TransformIf(M_Document.Mission.Groups, Gone, [&Kept](const FWorldBuilderGroup& Group) { return not Kept.Contains(Group.Key); },
			                  &FWorldBuilderGroup::Key);
			Mission.DropTargets(Gone);
		}

		/** @return Which point stands for each source point on this copy of the part; no two share one. */
		TMap<int32, int32> CopyPoints(const TArray<FWorldBuilderPoint>& Sources, const FWorldBuilderMirrorMap& Map)
		{
			TMap<int32, int32> Copies;
			TSet<int32> Used;
			// A region that lies around a point has its own twin, so first those of the same shape.
			for (const bool bNeedsShape : {true, false})
			{
				for (const FWorldBuilderPoint& Source : Sources)
				{
					const int32 Twin = Copies.Contains(Source.Key) ? INDEX_NONE : TakeTwin(Source, Map, bNeedsShape, Used);
					if (Twin != INDEX_NONE)
					{
						Copies.Add(Source.Key, Twin);
					}
				}
			}
			FWorldBuilderMission& Mission = M_Plan.Mission;
			for (const FWorldBuilderPoint& Source : Sources)
			{
				if (Copies.Contains(Source.Key))
				{
					continue;
				}
				FWorldBuilderPoint Copy = WorldBuilderMirror::CopyPoint(M_Header, Source, Map);
				Copy.Key = M_TakeKey();
				Copy.Name = Mission.MakePointName(Source.Name);
				Mission.Points.Add(Copy);
				Copies.Add(Source.Key, Copy.Key);
			}
			return Copies;
		}

		/** Makes a point that already lies where the copy goes equal to it. @return Its key, or INDEX_NONE without one. */
		int32 TakeTwin(const FWorldBuilderPoint& Source, const FWorldBuilderMirrorMap& Map, const bool bNeedsShape, TSet<int32>& Used)
		{
			const FWorldBuilderPoint Copy = WorldBuilderMirror::CopyPoint(M_Header, Source, Map);
			FWorldBuilderPoint* Best = nullptr;
			for (FWorldBuilderPoint& Point : M_Plan.Mission.Points)
			{
				// One that keeps its shape cannot stand for a region when it is none.
				const bool bCanBecome = M_Options.bClearRest || Point.GetIsRegion() == Copy.GetIsRegion();
				const bool bFits = Point.Shape == Copy.Shape || (not bNeedsShape && bCanBecome && not GetIsSource(Point.Position));
				if (not bFits || Used.Contains(Point.Key) || FVector2D::Distance(Point.Position, Copy.Position) >= SamePlaceCm)
				{
					continue;
				}
				const auto GetDifference = [&Copy](const FWorldBuilderPoint& Each) { return WorldBuilderMirror::GetPointDifference(Each, Copy); };
				Best = not Best || GetDifference(Point) < GetDifference(*Best) ? &Point : Best;
			}
			if (not Best)
			{
				return INDEX_NONE;
			}
			// On the seam it can be the source itself, which stays as the player made it.
			if (M_Options.bClearRest && not GetIsSource(Best->Position))
			{
				Best->Shape = Copy.Shape;
				Best->HalfSize = Copy.HalfSize;
			}
			Used.Add(Best->Key);
			return Best->Key;
		}

		/**
		 * @param Taken Forces of the part itself and of the copies before this one: near a seam two copies can stand on one place.
		 * @return The keys of the forces that stand for the source forces on this copy of the part.
		 */
		TSet<int32> CopyGroups(const TArray<FWorldBuilderGroup>& Sources, const FWorldBuilderMirrorMap& Map,
		                       const TMap<int32, int32>& PointCopies, const TSet<int32>& Taken)
		{
			TSet<int32> Used;
			TArray<FWorldBuilderGroup> Missing;
			for (const FWorldBuilderGroup& Source : Sources)
			{
				FWorldBuilderGroup Copy = WorldBuilderMirror::CopyGroup(M_Header, Source, Map, [&PointCopies](const int32 PointKey)
				{
					const int32* const PointCopy = PointCopies.Find(PointKey);
					return PointCopy ? *PointCopy : INDEX_NONE;
				});
				FWorldBuilderGroup* const Existing = M_Plan.Mission.Groups.FindByPredicate([&](const FWorldBuilderGroup& Group)
				{
					return not Used.Contains(Group.Key) && WorldBuilderMirror::GetIsSameForce(Group, Copy);
				});
				if (Existing)
				{
					Used.Add(Existing->Key);
					if (M_Options.bClearRest && not GetIsSource(Existing->Position) && not Taken.Contains(Existing->Key))
					{
						// It stands right, but may look another way or no longer follow the points that its source follows.
						Existing->Yaw = Copy.Yaw;
						Existing->PointKey = Copy.PointKey;
						Existing->Route = Copy.Route;
					}
					continue;
				}
				Missing.Add(MoveTemp(Copy));
			}
			for (FWorldBuilderGroup& Copy : Missing)
			{
				AddOrChangeGroup(MoveTemp(Copy), Taken, Used);
			}
			return Used;
		}

		/** The source of this copy may have changed since the last time; then the force there changes too, and stays a target. */
		void AddOrChangeGroup(FWorldBuilderGroup&& Copy, const TSet<int32>& Taken, TSet<int32>& Used)
		{
			TArray<FWorldBuilderGroup>& Groups = M_Plan.Mission.Groups;
			FWorldBuilderGroup* const Old = Groups.FindByPredicate([&](const FWorldBuilderGroup& Group)
			{
				return Group.Type == Copy.Type && not Used.Contains(Group.Key) && not Taken.Contains(Group.Key)
					&& FVector2D::Distance(Group.Position, Copy.Position) < SamePlaceCm;
			});
			Copy.Key = Old ? Old->Key : M_TakeKey();
			Used.Add(Copy.Key);
			if (not Old)
			{
				Groups.Add(MoveTemp(Copy));
				return;
			}
			// Without clearing, what the player put there stays as it is.
			*Old = M_Options.bClearRest ? Copy : *Old;
		}

		const FWorldBuilderDocument& M_Document;
		// With the mirrored starts, as soon as they are known.
		FWorldBuilderMapHeader M_Header;
		const FWorldBuilderMirrorOptions& M_Options;
		WorldBuilderMirror::FGetMiddle M_GetMiddle;
		TFunctionRef<int32()> M_TakeKey;
		TArray<FWorldBuilderMirrorMap> M_Maps;
		// The new number of each start that was there; empty when the starts are not mirrored.
		TArray<int32> M_StartNumbers;
		FPlan M_Plan;
	};

	FText DescribeLimit(const FText& Things, const int32 Count, const int32 Most)
	{
		return FText::Format(LOCTEXT("TooMany", "The mirrored map would have {0} {1}. The most is {2}."), Count, Things, Most);
	}
}

FVector2D WorldBuilderMirror::GetFootMiddle(const FWorldBuilderObject& Object, const FGetMiddle GetMiddle)
{
	const FVector Middle = FVector(GetMiddle(Object.CatalogId), 0.0) * Object.GetFullScale();
	return Object.Position + FVector2D(Object.GetRotation().RotateVector(Middle));
}

FWorldBuilderObject WorldBuilderMirror::CopyObject(const FWorldBuilderMapHeader& Header, const FWorldBuilderObject& Source,
                                                   const FWorldBuilderMirrorMap& Map, const FGetMiddle GetMiddle)
{
	using namespace WorldBuilderMirrorPrivate;
	FWorldBuilderObject Copy = Source;
	Copy.Key = INDEX_NONE;
	Copy.Yaw = Map.ApplyToYaw(Source.Yaw);
	// Seen in a mirror, a thing leans to the other side but still nods the same way.
	Copy.Roll = Map.GetIsFlip() ? static_cast<float>(FRotator::NormalizeAxis(-Source.Roll)) : Source.Roll;
	Copy.Owner = GetOwnerOfCopy(Header, Source.Owner, Map);
	const FVector2D Offset = GetFootMiddle(Copy, GetMiddle) - Copy.Position;
	Copy.Position = ClampToMap(Header, Map.Apply(GetFootMiddle(Source, GetMiddle)) - Offset);
	return Copy;
}

FWorldBuilderPoint WorldBuilderMirror::CopyPoint(const FWorldBuilderMapHeader& Header, const FWorldBuilderPoint& Source,
                                                 const FWorldBuilderMirrorMap& Map)
{
	FWorldBuilderPoint Copy = Source;
	Copy.Key = INDEX_NONE;
	Copy.Position = WorldBuilderMirrorPrivate::ClampToMap(Header, Map.Apply(Source.Position), WorldBuilderMissionLimits::EdgeMarginCm);
	// After a quarter turn the sides of a box have changed places.
	Copy.HalfSize = Map.Apply(Source.HalfSize).GetAbs();
	return Copy;
}

double WorldBuilderMirror::GetPointDifference(const FWorldBuilderPoint& One, const FWorldBuilderPoint& Other)
{
	constexpr double OtherShapeCm = 1e9;
	if (One.Shape != Other.Shape)
	{
		return OtherShapeCm;
	}
	return One.GetIsRegion() ? FVector2D::Distance(One.HalfSize, Other.HalfSize) : 0.0;
}

FWorldBuilderGroup WorldBuilderMirror::CopyGroup(const FWorldBuilderMapHeader& Header, const FWorldBuilderGroup& Source,
                                                 const FWorldBuilderMirrorMap& Map,
                                                 const TFunctionRef<int32(int32 PointKey)> FindPointCopy)
{
	using namespace WorldBuilderMirrorPrivate;
	FWorldBuilderGroup Copy = Source;
	Copy.Key = INDEX_NONE;
	Copy.Yaw = Map.ApplyToYaw(Source.Yaw);
	Copy.ForEachPlace([&](FVector2D& Position, int32& PointKey)
	{
		PointKey = PointKey == INDEX_NONE ? INDEX_NONE : FindPointCopy(PointKey);
		Position = ClampToMap(Header, Map.Apply(Position), WorldBuilderMissionLimits::EdgeMarginCm);
	});
	Copy.bForSecondPlayer = GetIsNearSecondPlayer(Header, Copy);
	return Copy;
}

TArray<FWorldBuilderRoad> WorldBuilderMirror::MirrorRoad(const FWorldBuilderMirrorOptions& Options,
                                                         const FWorldBuilderMapHeader& Header, const FWorldBuilderRoad& Road,
                                                         const TFunctionRef<int32()> TakeKey)
{
	// A map with only this road on it.
	FWorldBuilderDocument Document;
	Document.Header = Header;
	Document.Roads = {Road};
	FWorldBuilderMirrorOptions OnlyRoads = Options;
	OnlyRoads.bObjects = true;
	OnlyRoads.bClearRest = true;
	OnlyRoads.bStarts = false;
	OnlyRoads.bForces = false;
	OnlyRoads.bFog = false;
	OnlyRoads.bLamps = false;
	const auto GetMiddle = [](FName) { return FVector2D::ZeroVector; };
	return WorldBuilderMirrorPrivate::FPlanner(Document, OnlyRoads, GetMiddle, TakeKey).Make().Roads;
}

bool WorldBuilderMirror::GetIsSameRoad(const FWorldBuilderRoad& One, const FWorldBuilderRoad& Other)
{
	const int32 Count = Other.Points.Num();
	bool bForward = One.Points.Num() == Count && One.Kind == Other.Kind && One.WidthCm == Other.WidthCm;
	bool bBackward = bForward;
	for (int32 Index = 0; Index < Count && (bForward || bBackward); ++Index)
	{
		bForward &= FVector2D::Distance(One.Points[Index], Other.Points[Index]) < SamePlaceCm;
		bBackward &= FVector2D::Distance(One.Points[Count - 1 - Index], Other.Points[Index]) < SamePlaceCm;
	}
	return bForward || bBackward;
}

bool WorldBuilderMirror::GetIsSameForce(const FWorldBuilderGroup& One, const FWorldBuilderGroup& Other)
{
	bool bIsSamePlace = One.Route.Num() == Other.Route.Num() && FVector2D::Distance(One.Position, Other.Position) < SamePlaceCm;
	for (int32 Index = 0; bIsSamePlace && Index < One.Route.Num(); ++Index)
	{
		bIsSamePlace = FVector2D::Distance(One.Route[Index].Position, Other.Route[Index].Position) < SamePlaceCm;
	}
	FWorldBuilderGroup Moved = One;
	Moved.Key = Other.Key;
	Moved.Position = Other.Position;
	Moved.PointKey = Other.PointKey;
	Moved.Yaw = Other.Yaw;
	Moved.Route = Other.Route;
	Moved.bForSecondPlayer = Other.bForSecondPlayer;
	return bIsSamePlace && Moved == Other;
}

int32 WorldBuilderMirror::FindStart(const TArray<FWorldBuilderStart>& Starts, const FVector2D& Position, const double WithinCm)
{
	int32 Nearest = INDEX_NONE;
	double Best = WithinCm;
	for (int32 Index = 0; Index < Starts.Num(); ++Index)
	{
		const double Distance = FVector2D::Distance(Starts[Index].Position, Position);
		if (Distance <= Best)
		{
			Best = Distance;
			Nearest = Index;
		}
	}
	return Nearest;
}

float FWorldBuilderMirrorMap::ApplyToYaw(const float Yaw) const
{
	using namespace WorldBuilderMirrorPrivate;
	const float NorthYaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(static_cast<double>(North.Y),
	                                                                               static_cast<double>(North.X))));
	// A flip also turns the other way round.
	const float Turned = GetIsFlip() ? NorthYaw - Yaw : NorthYaw + Yaw;
	return FMath::Fmod(Turned + FullCircle * 2.f, FullCircle);
}

FWorldBuilderMirrorOptions FWorldBuilderMirrorOptions::MakeFor(const EWorldBuilderMapType Type)
{
	FWorldBuilderMirrorOptions Options;
	// On a mission or co-op map the enemy is not meant to be equal to the players.
	Options.bStarts = Type == EWorldBuilderMapType::Skirmish;
	return Options;
}

TArray<FWorldBuilderMirrorMap> WorldBuilderMirror::GetMaps(const FWorldBuilderMirrorOptions& Options)
{
	using namespace WorldBuilderMirrorPrivate;
	const FWorldBuilderMirrorMap Same;
	const FWorldBuilderMirrorMap HalfTurn{FIntPoint(-1, 0), FIntPoint(0, -1)};
	const FIntPoint Direction = GetDirection(Options.Side);
	// The part across from the source comes second, so starts 1 and 2 are opponents that face each other.
	switch (Options.Way)
	{
	case EWorldBuilderMirrorWay::Turn:
		return {Same, HalfTurn};
	case EWorldBuilderMirrorWay::Flip:
		return {Same, MakeFlip(Direction)};
	case EWorldBuilderMirrorWay::TurnFour:
		return {Same, HalfTurn, {FIntPoint(0, 1), FIntPoint(-1, 0)}, {FIntPoint(0, -1), FIntPoint(1, 0)}};
	default:
		break;
	}
	if (GetIsCorner(Direction))
	{
		return {Same, HalfTurn, MakeFlip(FIntPoint(1, 0)), MakeFlip(FIntPoint(0, 1))};
	}
	return {Same, HalfTurn, MakeFlip(FIntPoint(1, 1)), MakeFlip(FIntPoint(1, -1))};
}

EWorldBuilderMirrorSide WorldBuilderMirror::FindSide(const FWorldBuilderMirrorOptions& Options, const FVector2D& Place)
{
	using namespace WorldBuilderMirrorPrivate;
	constexpr int32 SideCount = 8;
	EWorldBuilderMirrorSide Found = Options.Side;
	double Deepest = FMath::Max(GetDepth(Options, Place), 0.0);
	for (const FWorldBuilderMirrorMap& Map : GetMaps(Options))
	{
		const FIntPoint Direction = Map.Apply(GetDirection(Options.Side));
		for (int32 Index = 0; Index < SideCount; ++Index)
		{
			FWorldBuilderMirrorOptions Other = Options;
			Other.Side = static_cast<EWorldBuilderMirrorSide>(Index);
			if (GetDirection(Other.Side) == Direction && GetDepth(Other, Place) > Deepest)
			{
				Deepest = GetDepth(Other, Place);
				Found = Other.Side;
			}
		}
	}
	return Found;
}

TArray<FVector2D> WorldBuilderMirror::GetSeams(const FWorldBuilderMirrorOptions& Options)
{
	TArray<FVector2D> Seams;
	for (const FVector2D& Edge : WorldBuilderMirrorPrivate::GetEdges(Options))
	{
		Seams.Add(FVector2D(-Edge.Y, Edge.X));
	}
	return Seams;
}

FIntRect WorldBuilderMirror::GetMirroredRect(const FWorldBuilderMirrorMap& Map, const FIntRect& Rect,
                                             const FIntPoint& VertexCount)
{
	// Twice the distance to the middle, as the orbits do it, so that it stays a whole number.
	const FIntPoint Last = VertexCount - FIntPoint(1, 1);
	const FIntPoint First = (Map.Apply(Rect.Min * 2 - Last) + Last) / 2;
	const FIntPoint Second = (Map.Apply((Rect.Max - FIntPoint(1, 1)) * 2 - Last) + Last) / 2;
	return FIntRect(First.ComponentMin(Second), First.ComponentMax(Second) + FIntPoint(1, 1));
}

double WorldBuilderMirror::GetDepth(const FWorldBuilderMirrorOptions& Options, const FVector2D& Position)
{
	double Depth = TNumericLimits<double>::Max();
	for (const FVector2D& Edge : WorldBuilderMirrorPrivate::GetEdges(Options))
	{
		Depth = FMath::Min(Depth, FVector2D::DotProduct(Position, Edge));
	}
	return Depth;
}

TArray<FVector2D> WorldBuilderMirror::GetSourceShape(const FWorldBuilderMirrorOptions& Options)
{
	TArray<FVector2D> Shape = {FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(-1.0, -1.0)};
	for (const FVector2D& Edge : WorldBuilderMirrorPrivate::GetEdges(Options))
	{
		// Cuts off what lies outside this edge.
		TArray<FVector2D> Cut;
		for (int32 Index = 0; Index < Shape.Num(); ++Index)
		{
			const FVector2D& From = Shape[Index];
			const FVector2D& To = Shape[(Index + 1) % Shape.Num()];
			const double FromDepth = FVector2D::DotProduct(From, Edge);
			const double ToDepth = FVector2D::DotProduct(To, Edge);
			if (FromDepth >= -UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				Cut.Add(From);
			}
			const bool bCrosses = (FromDepth > UE_DOUBLE_KINDA_SMALL_NUMBER && ToDepth < -UE_DOUBLE_KINDA_SMALL_NUMBER)
				|| (FromDepth < -UE_DOUBLE_KINDA_SMALL_NUMBER && ToDepth > UE_DOUBLE_KINDA_SMALL_NUMBER);
			if (bCrosses)
			{
				Cut.Add(FMath::Lerp(From, To, FromDepth / (FromDepth - ToDepth)));
			}
		}
		Shape = MoveTemp(Cut);
	}
	return Shape;
}

FText WorldBuilderMirror::FindProblem(const FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options,
                                      const FGetMiddle GetMiddle)
{
	using namespace WorldBuilderMirrorPrivate;
	if (not Options.bHeights && not Options.bPaint && not Options.bObjects && not Options.bStarts && not Options.bForces
		&& not Options.bFog && not Options.bLamps)
	{
		return LOCTEXT("NothingChosen", "Choose at least one thing to copy.");
	}
	// These keys never reach the map; they only have to differ from the ones it has.
	int32 LastKey = INDEX_NONE;
	const FPlan Plan = FPlanner(Document, Options, GetMiddle, [&LastKey] { return --LastKey; }).Make();
	FWorldBuilderObjectCounts Counts = WorldBuilderObjectCounts::Count(Document.Objects);
	for (const int32 Key : Plan.RemovedObjects)
	{
		Counts.Add(Document.FindObject(Key)->CatalogId, -1);
	}
	for (const FWorldBuilderObject& Added : Plan.AddedObjects)
	{
		Counts.Add(Added.CatalogId);
	}
	if (not Counts.GetFits())
	{
		return Counts.Objects > WorldBuilderLimits::MaxObjects
			       ? DescribeLimit(LOCTEXT("Objects", "objects"), Counts.Objects, WorldBuilderLimits::MaxObjects)
			       : DescribeLimit(LOCTEXT("Doodads", "doodads"), Counts.Doodads, WorldBuilderLimits::MaxDoodads);
	}
	if (Plan.Starts.Num() > WorldBuilderLimits::MaxStartPositions)
	{
		return DescribeLimit(LOCTEXT("Starts", "start positions"), Plan.Starts.Num(), WorldBuilderLimits::MaxStartPositions);
	}
	if (Plan.Mission.Groups.Num() > WorldBuilderMissionLimits::MaxGroups)
	{
		return DescribeLimit(LOCTEXT("Forces", "forces"), Plan.Mission.Groups.Num(), WorldBuilderMissionLimits::MaxGroups);
	}
	if (Plan.Mission.Points.Num() > WorldBuilderMissionLimits::MaxPoints)
	{
		return DescribeLimit(LOCTEXT("Points", "points"), Plan.Mission.Points.Num(), WorldBuilderMissionLimits::MaxPoints);
	}
	if (Plan.Roads.Num() > WorldBuilderRoadLimits::MaxRoads)
	{
		return DescribeLimit(LOCTEXT("Roads", "roads"), Plan.Roads.Num(), WorldBuilderRoadLimits::MaxRoads);
	}
	if (Plan.Fog.Num() > WorldBuilderFogLimits::MaxSquares)
	{
		return DescribeLimit(LOCTEXT("Fog", "squares of fog"), Plan.Fog.Num(), WorldBuilderFogLimits::MaxSquares);
	}
	if (Plan.Lamps.Num() > WorldBuilderLampLimits::MaxLamps)
	{
		return DescribeLimit(LOCTEXT("Lamps", "lights"), Plan.Lamps.Num(), WorldBuilderLampLimits::MaxLamps);
	}
	return FText();
}

TArray<FWorldBuilderStart> WorldBuilderMirror::FindStarts(const FWorldBuilderDocument& Document,
                                                          const FWorldBuilderMirrorOptions& Options)
{
	FWorldBuilderMirrorOptions OnlyStarts = Options;
	OnlyStarts.bObjects = false;
	OnlyStarts.bForces = false;
	OnlyStarts.bFog = false;
	OnlyStarts.bLamps = false;
	const auto GetMiddle = [](FName) { return FVector2D::ZeroVector; };
	const auto TakeKey = [] { return static_cast<int32>(INDEX_NONE); };
	return WorldBuilderMirrorPrivate::FPlanner(Document, OnlyStarts, GetMiddle, TakeKey).Make().Starts;
}

void WorldBuilderMirror::MirrorTerrain(const FWorldBuilderMirrorOptions& Options, const float QuadSizeCm,
                                       FWorldBuilderTerrainData& Terrain)
{
	using namespace WorldBuilderMirrorPrivate;
	const FIntPoint Count = Terrain.GetVertexCount();
	// A quarter turn needs a square map, and every custom map is one.
	if (Count.X != Count.Y || (not Options.bHeights && not Options.bPaint))
	{
		return;
	}
	const FOrbitFinder Finder(Options, Count, QuadSizeCm);
	TArray<int32> Blended;
	Blended.SetNumZeroed(Terrain.GetLayerCount());
	FOrbit Orbit;
	for (int32 Index = 0; Index < Count.X * Count.Y; ++Index)
	{
		if (not Finder.Find(Index % Count.X, Index / Count.X, Orbit))
		{
			continue;
		}
		if (Options.bHeights)
		{
			MirrorHeights(Orbit, Terrain.GetMutableHeights());
		}
		if (Options.bPaint && not Blended.IsEmpty())
		{
			MirrorWeights(Orbit, Terrain, Blended);
		}
	}
}

void WorldBuilderMirror::MirrorContent(const FWorldBuilderMirrorOptions& Options, const FGetMiddle GetMiddle,
                                       FWorldBuilderDocument& Document, FWorldBuilderEdit& OutEdit)
{
	using namespace WorldBuilderMirrorPrivate;
	FPlan Plan = FPlanner(Document, Options, GetMiddle, [&Document] { return Document.TakeKey(); }).Make();
	for (const FWorldBuilderObjectChange& Change : Plan.ChangedObjects)
	{
		*Document.FindObject(Change.After->Key) = Change.After.GetValue();
		OutEdit.Objects.Add(Change);
	}
	for (const int32 Key : Plan.RemovedObjects)
	{
		if (const FWorldBuilderObject* const Object = Document.FindObject(Key))
		{
			OutEdit.Objects.Add({*Object, TOptional<FWorldBuilderObject>()});
		}
	}
	Document.RemoveObjects(TSet<int32>(Plan.RemovedObjects));
	for (FWorldBuilderObject& Added : Plan.AddedObjects)
	{
		Added.Key = Document.AddObject(Added);
		OutEdit.Objects.Add({TOptional<FWorldBuilderObject>(), Added});
	}
	if (Plan.Starts != Document.Header.Starts)
	{
		OutEdit.StartsBefore = Document.Header.Starts;
		OutEdit.StartsAfter = Plan.Starts;
		Document.Header.Starts = MoveTemp(Plan.Starts);
	}
	if (not (Plan.Mission == Document.Mission))
	{
		OutEdit.MissionBefore = Document.Mission;
		OutEdit.MissionAfter = Plan.Mission;
		Document.Mission = MoveTemp(Plan.Mission);
	}
	if (Plan.Roads != Document.Roads)
	{
		OutEdit.RoadsBefore = Document.Roads;
		OutEdit.RoadsAfter = Plan.Roads;
		Document.Roads = MoveTemp(Plan.Roads);
	}
	if (Plan.Fog != Document.Fog)
	{
		OutEdit.FogBefore = Document.Fog;
		OutEdit.FogAfter = Plan.Fog;
		Document.Fog = MoveTemp(Plan.Fog);
	}
	if (Plan.Lamps != Document.Lamps)
	{
		OutEdit.LampsBefore = Document.Lamps;
		OutEdit.LampsAfter = Plan.Lamps;
		Document.Lamps = MoveTemp(Plan.Lamps);
	}
}

#undef LOCTEXT_NAMESPACE
