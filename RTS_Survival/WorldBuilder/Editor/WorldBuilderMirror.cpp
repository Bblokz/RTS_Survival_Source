// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMirror.h"

#include "Algo/Transform.h"
#include "WorldBuilderHistory.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMirror"

namespace WorldBuilderMirrorPrivate
{
	constexpr float FullCircle = 360.f;
	// Closer than this to the seam counts as on it; two equal objects this close are the same one.
	constexpr double SamePlaceCm = 10.0;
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
		/** @return The number given with the object of this kind that stands here, or null without one. */
		const int32* Find(const FName Kind, const FVector2D& Position) const
		{
			const FIntPoint Cell = GetCell(Position);
			for (int32 Neighbour = 0; Neighbour < NeighbourCells; ++Neighbour)
			{
				const FIntPoint Offset(Neighbour % CellsPerRow - 1, Neighbour / CellsPerRow - 1);
				if (const int32* const Found = FindInCell(Cell + Offset, Kind, Position))
				{
					return Found;
				}
			}
			return nullptr;
		}

		void Add(const FName Kind, const FVector2D& Position, const int32 Number)
		{
			M_Places.Add(GetCell(Position), {Kind, Position, Number});
		}

	private:
		struct FPlace
		{
			FName Kind;
			FVector2D Position;
			int32 Number = INDEX_NONE;
		};

		const int32* FindInCell(const FIntPoint& Cell, const FName Kind, const FVector2D& Position) const
		{
			for (auto It = M_Places.CreateConstKeyIterator(Cell); It; ++It)
			{
				if (It.Value().Kind == Kind && FVector2D::Distance(It.Value().Position, Position) < SamePlaceCm)
				{
					return &It.Value().Number;
				}
			}
			return nullptr;
		}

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

	/** @return Whether two forces do the same at the same places; the direction they look in does not count. */
	bool GetIsSameForce(const FWorldBuilderGroup& One, const FWorldBuilderGroup& Other)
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
		return bIsSamePlace && Moved == Other;
	}

	/** What a mirrored map holds; made before anything changes, so the limits can be checked first. */
	struct FPlan
	{
		TArray<int32> RemovedObjects;
		TArray<FWorldBuilderObject> AddedObjects;
		TArray<FWorldBuilderStart> Starts;
		FWorldBuilderMission Mission;
	};

	/** Works out the mirrored content of a map without changing the map. */
	class FPlanner
	{
	public:
		FPlanner(const FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options,
		         WorldBuilderMirror::FGetMiddle GetMiddle, TFunctionRef<int32()> TakeKey)
			: M_Document(Document)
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
			if (M_Options.bObjects)
			{
				MirrorObjects();
			}
			if (M_Options.bStarts)
			{
				MirrorStarts();
			}
			if (M_Options.bForces && M_Document.Header.Type != EWorldBuilderMapType::Skirmish)
			{
				MirrorForces();
			}
			for (const int32 Key : M_Plan.RemovedObjects)
			{
				M_Plan.Mission.DropTarget(Key);
			}
			return MoveTemp(M_Plan);
		}

	private:
		double GetDepth(const FVector2D& Position) const { return WorldBuilderMirror::GetDepth(M_Options, Position); }
		bool GetIsSource(const FVector2D& Position) const { return GetDepth(Position) >= -SamePlaceCm; }

		FVector2D ClampToMap(const FVector2D& Position, const double Margin = 0.0) const
		{
			const double Edge = M_Document.Header.GetHalfExtentCm() - Margin;
			return FVector2D(FMath::Clamp(Position.X, -Edge, Edge), FMath::Clamp(Position.Y, -Edge, Edge));
		}

		FVector2D GetMiddleOffset(const FWorldBuilderObject& Object) const
		{
			return (M_GetMiddle(Object.CatalogId) * Object.Scale).GetRotated(Object.Yaw);
		}

		void MirrorObjects()
		{
			TArray<const FWorldBuilderObject*> Sources;
			TArray<const FWorldBuilderObject*> Others;
			FObjectPlaces Places;
			for (const FWorldBuilderObject& Object : M_Document.Objects)
			{
				// The middle counts: the pivot of some objects lies at their side.
				const FVector2D Middle = Object.Position + GetMiddleOffset(Object);
				if (not GetIsSource(Middle))
				{
					Others.Add(&Object);
					continue;
				}
				Sources.Add(&Object);
				Places.Add(Object.CatalogId, Middle, INDEX_NONE);
			}
			TArray<FWorldBuilderObject> Copies;
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				for (const FWorldBuilderObject* const Source : Sources)
				{
					AddCopy(*Source, M_Maps[Index], Places, Copies);
				}
			}
			KeepOrReplace(Others, Places, Copies);
		}

		void AddCopy(const FWorldBuilderObject& Source, const FWorldBuilderMirrorMap& Map, FObjectPlaces& Places,
		             TArray<FWorldBuilderObject>& Copies) const
		{
			FWorldBuilderObject Copy = Source;
			Copy.Key = INDEX_NONE;
			Copy.Yaw = Map.ApplyToYaw(Source.Yaw);
			Copy.Position = ClampToMap(Map.Apply(Source.Position + GetMiddleOffset(Source)) - GetMiddleOffset(Copy));
			const FVector2D Middle = Copy.Position + GetMiddleOffset(Copy);
			if (not Places.Find(Copy.CatalogId, Middle))
			{
				Places.Add(Copy.CatalogId, Middle, Copies.Add(Copy));
			}
		}

		/** An object that already stands where a copy goes stays, with its key, so an objective keeps its target. */
		void KeepOrReplace(const TArray<const FWorldBuilderObject*>& Others, const FObjectPlaces& Places,
		                   const TArray<FWorldBuilderObject>& Copies)
		{
			TBitArray<> Present(false, Copies.Num());
			for (const FWorldBuilderObject* const Other : Others)
			{
				const int32* const Found = Places.Find(Other->CatalogId, Other->Position + GetMiddleOffset(*Other));
				const int32 Number = Found ? *Found : INDEX_NONE;
				const bool bFits = Number != INDEX_NONE && not Present[Number]
					&& (not M_Options.bClearRest || GetLooksSame(*Other, Copies[Number]));
				if (bFits)
				{
					Present[Number] = true;
				}
				else if (M_Options.bClearRest)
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

		void MirrorStarts()
		{
			TArray<FWorldBuilderStart>& Starts = M_Plan.Starts;
			if (M_Options.bClearRest)
			{
				Starts.RemoveAll([this](const FWorldBuilderStart& Start) { return not GetIsSource(Start.Position); });
			}
			const TArray<FWorldBuilderStart> Sources = Starts.FilterByPredicate([this](const FWorldBuilderStart& Start)
			{
				return GetIsSource(Start.Position);
			});
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				for (const FWorldBuilderStart& Source : Sources)
				{
					const FVector2D Position = M_Maps[Index].Apply(Source.Position);
					const bool bIsTaken = Starts.ContainsByPredicate([&Position](const FWorldBuilderStart& Start)
					{
						return FVector2D::Distance(Start.Position, Position) < SamePlaceCm;
					});
					if (not bIsTaken)
					{
						Starts.Add({Position, M_Maps[Index].ApplyToYaw(Source.Yaw)});
					}
				}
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
				Kept.Append(CopyGroups(Groups, M_Maps[Index], PointCopies));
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
			for (const FWorldBuilderGroup& Group : M_Document.Mission.Groups)
			{
				if (not Kept.Contains(Group.Key))
				{
					Mission.DropTarget(Group.Key);
				}
			}
		}

		/** @return Which point stands for each source point on this copy of the part; no two share one. */
		TMap<int32, int32> CopyPoints(const TArray<FWorldBuilderPoint>& Sources, const FWorldBuilderMirrorMap& Map)
		{
			FWorldBuilderMission& Mission = M_Plan.Mission;
			TMap<int32, int32> Copies;
			TSet<int32> Used;
			for (const FWorldBuilderPoint& Source : Sources)
			{
				const FVector2D Position = ClampToMap(Map.Apply(Source.Position), WorldBuilderMissionLimits::EdgeMarginCm);
				FWorldBuilderPoint* const Existing = Mission.Points.FindByPredicate([&](const FWorldBuilderPoint& Point)
				{
					return not Used.Contains(Point.Key) && FVector2D::Distance(Point.Position, Position) < SamePlaceCm;
				});
				FWorldBuilderPoint Copy = Source;
				Copy.Key = Existing ? Existing->Key : M_TakeKey();
				Copy.Name = Existing ? Existing->Name : Mission.MakePointName(Source.Name);
				Copy.Position = Existing ? Existing->Position : Position;
				// After a quarter turn the sides of a box have changed places.
				Copy.HalfSize = Map.Apply(Source.HalfSize).GetAbs();
				(Existing ? *Existing : Mission.Points.AddDefaulted_GetRef()) = Copy;
				Used.Add(Copy.Key);
				Copies.Add(Source.Key, Copy.Key);
			}
			return Copies;
		}

		/** @return The keys of the forces that stand for the source forces on this copy of the part. */
		TSet<int32> CopyGroups(const TArray<FWorldBuilderGroup>& Sources, const FWorldBuilderMirrorMap& Map,
		                       const TMap<int32, int32>& PointCopies)
		{
			TArray<FWorldBuilderGroup>& Groups = M_Plan.Mission.Groups;
			TSet<int32> Used;
			for (const FWorldBuilderGroup& Source : Sources)
			{
				FWorldBuilderGroup Copy = MakeGroupCopy(Source, Map, PointCopies);
				const FWorldBuilderGroup* const Existing = Groups.FindByPredicate([&](const FWorldBuilderGroup& Group)
				{
					return not Used.Contains(Group.Key) && GetIsSameForce(Group, Copy);
				});
				if (Existing)
				{
					Used.Add(Existing->Key);
					continue;
				}
				Copy.Key = M_TakeKey();
				Used.Add(Copy.Key);
				Groups.Add(MoveTemp(Copy));
			}
			return Used;
		}

		FWorldBuilderGroup MakeGroupCopy(const FWorldBuilderGroup& Source, const FWorldBuilderMirrorMap& Map,
		                                 const TMap<int32, int32>& PointCopies) const
		{
			FWorldBuilderGroup Copy = Source;
			Copy.Yaw = Map.ApplyToYaw(Source.Yaw);
			Copy.ForEachPlace([&](FVector2D& Position, int32& PointKey)
			{
				const int32* const PointCopy = PointCopies.Find(PointKey);
				PointKey = PointCopy ? *PointCopy : INDEX_NONE;
				Position = ClampToMap(Map.Apply(Position), WorldBuilderMissionLimits::EdgeMarginCm);
			});
			return Copy;
		}

		const FWorldBuilderDocument& M_Document;
		const FWorldBuilderMirrorOptions& M_Options;
		WorldBuilderMirror::FGetMiddle M_GetMiddle;
		TFunctionRef<int32()> M_TakeKey;
		TArray<FWorldBuilderMirrorMap> M_Maps;
		FPlan M_Plan;
	};

	FText DescribeLimit(const FText& Things, const int32 Count, const int32 Most)
	{
		return FText::Format(LOCTEXT("TooMany", "The mirrored map would have {0} {1}. The most is {2}."), Count, Things, Most);
	}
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
	if (not Options.bHeights && not Options.bPaint && not Options.bObjects && not Options.bStarts && not Options.bForces)
	{
		return LOCTEXT("NothingChosen", "Choose at least one thing to copy.");
	}
	// These keys never reach the map; they only have to differ from the ones it has.
	int32 LastKey = INDEX_NONE;
	const FPlan Plan = FPlanner(Document, Options, GetMiddle, [&LastKey] { return --LastKey; }).Make();
	const int32 ObjectCount = Document.Objects.Num() - Plan.RemovedObjects.Num() + Plan.AddedObjects.Num();
	if (ObjectCount > WorldBuilderLimits::MaxObjects)
	{
		return DescribeLimit(LOCTEXT("Objects", "objects"), ObjectCount, WorldBuilderLimits::MaxObjects);
	}
	if (Plan.Starts.Num() > WorldBuilderLimits::MaxStartPositions)
	{
		return DescribeLimit(LOCTEXT("Starts", "start positions"), Plan.Starts.Num(), WorldBuilderLimits::MaxStartPositions);
	}
	if (Plan.Mission.Groups.Num() > WorldBuilderMissionLimits::MaxGroups)
	{
		return DescribeLimit(LOCTEXT("Forces", "enemy forces"), Plan.Mission.Groups.Num(), WorldBuilderMissionLimits::MaxGroups);
	}
	if (Plan.Mission.Points.Num() > WorldBuilderMissionLimits::MaxPoints)
	{
		return DescribeLimit(LOCTEXT("Points", "points"), Plan.Mission.Points.Num(), WorldBuilderMissionLimits::MaxPoints);
	}
	return FText();
}

TArray<FWorldBuilderStart> WorldBuilderMirror::FindStarts(const FWorldBuilderDocument& Document,
                                                          const FWorldBuilderMirrorOptions& Options)
{
	FWorldBuilderMirrorOptions OnlyStarts = Options;
	OnlyStarts.bObjects = false;
	OnlyStarts.bForces = false;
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
	for (const int32 Key : Plan.RemovedObjects)
	{
		if (const FWorldBuilderObject* const Object = Document.FindObject(Key))
		{
			OutEdit.Objects.Add({*Object, TOptional<FWorldBuilderObject>()});
			Document.RemoveObject(Key);
		}
	}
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
}

#undef LOCTEXT_NAMESPACE
