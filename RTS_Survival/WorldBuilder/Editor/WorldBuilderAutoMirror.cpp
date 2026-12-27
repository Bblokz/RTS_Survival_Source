// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderAutoMirror.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectCounts.h"
#include "Algo/ForEach.h"
#include "Algo/StableSort.h"
#include "WorldBuilderFogMirror.h"
#include "WorldBuilderHistory.h"
#include "WorldBuilderLampMirror.h"
#include "WorldBuilderStartOwners.h"

#define LOCTEXT_NAMESPACE "WorldBuilderAutoMirror"

namespace WorldBuilderAutoMirrorPrivate
{
	using WorldBuilderMirror::SamePlaceCm;

	// ------------------------------------------------------------------------------------------------------ Ground

	/** How much an edit changed each vertex of its rectangle. */
	class FTerrainChange
	{
	public:
		FTerrainChange(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderEdit& Edit)
			: M_Rect(Edit.TerrainRect)
		{
			M_Heights.SetNumZeroed(M_Rect.Area());
			M_Weights.SetNumZeroed(M_Rect.Area());
			if (Options.bHeights && Edit.HeightsAfter.Num() == M_Rect.Area())
			{
				for (int32 Index = 0; Index < M_Heights.Num(); ++Index)
				{
					M_Heights[Index] = FMath::Abs(Edit.HeightsAfter[Index] - Edit.HeightsBefore[Index]);
				}
			}
			for (const FWorldBuilderLayerChange& Layer : Edit.Layers)
			{
				AddLayer(Options, Layer);
			}
		}

		float GetHeight(const FIntPoint& Vertex) const { return Get(M_Heights, Vertex); }
		float GetWeight(const FIntPoint& Vertex) const { return Get(M_Weights, Vertex); }

	private:
		void AddLayer(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderLayerChange& Layer)
		{
			if (not Options.bPaint || Layer.After.Num() != M_Rect.Area())
			{
				return;
			}
			for (int32 Index = 0; Index < M_Weights.Num(); ++Index)
			{
				M_Weights[Index] += FMath::Abs(static_cast<float>(Layer.After[Index]) - static_cast<float>(Layer.Before[Index]));
			}
		}

		float Get(const TArray<float>& Amounts, const FIntPoint& Vertex) const
		{
			return M_Rect.Contains(Vertex)
				       ? Amounts[(Vertex.Y - M_Rect.Min.Y) * M_Rect.Width() + Vertex.X - M_Rect.Min.X]
				       : 0.f;
		}

		FIntRect M_Rect;
		TArray<float> M_Heights;
		TArray<float> M_Weights;
	};

	/** Copies single vertices onto the ones that belong to them on the other parts. */
	class FVertexCopier
	{
	public:
		FVertexCopier(const FWorldBuilderMirrorOptions& Options, const FTerrainChange& Change, FWorldBuilderTerrainData& Terrain)
			: M_Maps(WorldBuilderMirror::GetMaps(Options))
			, M_Change(Change)
			, M_Terrain(Terrain)
			, M_Last(Terrain.GetVertexCount().X - 1)
		{
		}

		void Copy(const FIntPoint& Vertex)
		{
			if (GetIsLargest(Vertex, &FTerrainChange::GetHeight))
			{
				TArray<float>& Heights = M_Terrain.GetMutableHeights();
				const float Height = Heights[GetIndex(Vertex)];
				ForEachTwin(Vertex, [&](const FIntPoint& Twin) { Heights[GetIndex(Twin)] = Height; });
			}
			if (GetIsLargest(Vertex, &FTerrainChange::GetWeight))
			{
				CopyWeights(Vertex);
			}
		}

	private:
		using FGetAmount = float (FTerrainChange::*)(const FIntPoint&) const;

		int32 GetIndex(const FIntPoint& Vertex) const { return Vertex.Y * (M_Last + 1) + Vertex.X; }

		template <typename VisitorType>
		void ForEachTwin(const FIntPoint& Vertex, VisitorType&& Visitor) const
		{
			// Twice the distance to the middle, so that it stays a whole number.
			const FIntPoint Last(M_Last, M_Last);
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				const FIntPoint Twin = (M_Maps[Index].Apply(Vertex * 2 - Last) + Last) / 2;
				if (Twin != Vertex)
				{
					Visitor(Twin);
				}
			}
		}

		/** @return Whether this vertex changed, and more than its twins; of equal ones the first counts. */
		bool GetIsLargest(const FIntPoint& Vertex, const FGetAmount GetAmount) const
		{
			const float Own = (M_Change.*GetAmount)(Vertex);
			bool bIsLargest = Own > 0.f;
			ForEachTwin(Vertex, [&](const FIntPoint& Twin)
			{
				const float Other = (M_Change.*GetAmount)(Twin);
				bIsLargest &= Own > Other || (Own == Other && GetIndex(Vertex) < GetIndex(Twin));
			});
			return bIsLargest;
		}

		void CopyWeights(const FIntPoint& Vertex)
		{
			for (int32 Layer = 0; Layer < M_Terrain.GetLayerCount(); ++Layer)
			{
				TArray<uint8>& Weights = M_Terrain.GetMutableWeights(Layer);
				const uint8 Weight = Weights[GetIndex(Vertex)];
				ForEachTwin(Vertex, [&](const FIntPoint& Twin) { Weights[GetIndex(Twin)] = Weight; });
			}
		}

		TArray<FWorldBuilderMirrorMap> M_Maps;
		const FTerrainChange& M_Change;
		FWorldBuilderTerrainData& M_Terrain;
		int32 M_Last = 0;
	};

	// ------------------------------------------------------------------------------------------------------ Things

	template <typename ElementType>
	struct TChange
	{
		TOptional<ElementType> Before;
		TOptional<ElementType> After;
		// Of a copy that went because it met another one on a seam: the key of the one that stays.
		int32 MergedInto = INDEX_NONE;

		const ElementType& GetLatest() const { return After.IsSet() ? After.GetValue() : Before.GetValue(); }
	};

	/** How one kind of thing is copied and recognised. */
	template <typename ElementType>
	struct TRules
	{
		// Without a key; that is the caller's.
		TFunction<ElementType(const ElementType&, const FWorldBuilderMirrorMap&)> MakeCopy;
		TFunction<FVector2D(const ElementType&)> GetPlace;
		// Whether two things that lie at one place are the same kind of thing.
		TFunction<bool(const ElementType&, const ElementType&)> GetFits;
		// How much two of them that fit differ, in cm; of a stack the one at the same height is the twin. Without it they never do.
		TFunction<double(const ElementType&, const ElementType&)> GetDifference;
	};

	/** Finds things by place. */
	template <typename ElementType>
	class TPlaces
	{
	public:
		explicit TPlaces(const TRules<ElementType>& Rules)
			: M_Rules(Rules)
		{
		}

		void Add(const ElementType& Element) { M_Cells.Add(GetCell(M_Rules.GetPlace(Element), FIntPoint::ZeroValue), Element); }

		/** @return Whether the same thing is already there. */
		bool GetHas(const ElementType& Wanted) const
		{
			const ElementType* const Found = Find(Wanted, {});
			return Found && GetDifference(*Found, Wanted) < SamePlaceCm;
		}

		/** @param Without Keys that do not count. @return The one at this place that differs the least. */
		const ElementType* Find(const ElementType& Wanted, const TSet<int32>& Without) const
		{
			const ElementType* Best = nullptr;
			const FVector2D Place = M_Rules.GetPlace(Wanted);
			for (int32 Neighbour = 0; Neighbour < CellsPerRow * CellsPerRow; ++Neighbour)
			{
				const FIntPoint Offset(Neighbour % CellsPerRow - 1, Neighbour / CellsPerRow - 1);
				for (auto It = M_Cells.CreateConstKeyIterator(GetCell(Place, Offset)); It; ++It)
				{
					const bool bIsHere = FVector2D::Distance(M_Rules.GetPlace(It.Value()), Place) < SamePlaceCm;
					const bool bCounts = bIsHere && not Without.Contains(It.Value().Key) && M_Rules.GetFits(It.Value(), Wanted);
					if (bCounts && (not Best || GetDifference(It.Value(), Wanted) < GetDifference(*Best, Wanted)))
					{
						Best = &It.Value();
					}
				}
			}
			return Best;
		}

	private:
		double GetDifference(const ElementType& One, const ElementType& Other) const
		{
			return M_Rules.GetDifference ? M_Rules.GetDifference(One, Other) : 0.0;
		}

		static FIntPoint GetCell(const FVector2D& Place, const FIntPoint& Offset)
		{
			constexpr double CellCm = 100.0;
			return FIntPoint(FMath::FloorToInt32(Place.X / CellCm), FMath::FloorToInt32(Place.Y / CellCm)) + Offset;
		}

		static constexpr int32 CellsPerRow = 3;
		const TRules<ElementType>& M_Rules;
		TMultiMap<FIntPoint, ElementType> M_Cells;
	};

	/** Works out what has to happen on the other parts for the changes of one edit. */
	template <typename ElementType>
	class TChangeCopier
	{
	public:
		using FChange = TChange<ElementType>;

		TChangeCopier(const FWorldBuilderMirrorOptions& Options, const TRules<ElementType>& Rules, const TFunctionRef<int32()> TakeKey)
			: M_Options(Options)
			, M_Maps(WorldBuilderMirror::GetMaps(Options))
			, M_Rules(Rules)
			, M_TakeKey(TakeKey)
			, M_Settled(Rules)
		{
		}

		/** @param Now All things of this kind after the edit. */
		TArray<FChange> Copy(const TArray<ElementType>& Now, const TArray<FChange>& Changes)
		{
			const TArray<FFamily> Families = FindFamilies(Now, Changes);
			TSet<int32> TwinKeys;
			for (const FFamily& Family : Families)
			{
				TwinKeys.Append(Family.TwinKeys);
			}
			for (const ElementType& Element : Now)
			{
				if (TwinKeys.Contains(Element.Key))
				{
					M_Twins.Add(Element.Key, Element);
					continue;
				}
				M_Settled.Add(Element);
			}
			for (const FFamily& Family : Families)
			{
				M_OwnPlaces.Reset();
				if (Family.Change->After.IsSet())
				{
					M_OwnPlaces.Add({M_Rules.GetPlace(Family.Change->After.GetValue()), Family.Change->After->Key});
				}
				for (int32 Index = 0; Index < Family.TwinKeys.Num(); ++Index)
				{
					CopyOne(Family.Change->After, M_Maps[Index + 1], M_Twins.Find(Family.TwinKeys[Index]));
				}
			}
			return MoveTemp(M_Results);
		}

	private:
		/** A changed thing and its twins, one for each other part of the map; INDEX_NONE where there is none. */
		struct FFamily
		{
			const FChange* Change = nullptr;
			TArray<int32> TwinKeys;
		};

		TArray<FFamily> FindFamilies(const TArray<ElementType>& Now, const TArray<FChange>& Changes) const
		{
			TSet<int32> Changed;
			// Where everything was before the edit, because that is where the twins are.
			TPlaces<ElementType> Old(M_Rules);
			for (const FChange& Change : Changes)
			{
				Changed.Add(Change.GetLatest().Key);
				if (Change.Before.IsSet())
				{
					Old.Add(Change.Before.GetValue());
				}
			}
			for (const ElementType& Element : Now)
			{
				if (not Changed.Contains(Element.Key))
				{
					Old.Add(Element);
				}
			}
			TArray<FFamily> Families;
			TSet<int32> Taken;
			for (const FChange* const Change : SortByLead(Changes))
			{
				bool bIsTwin = false;
				Taken.Add(Change->GetLatest().Key, &bIsTwin);
				if (not bIsTwin)
				{
					Families.Add(MakeFamily(*Change, Old, Taken));
				}
			}
			return Families;
		}

		FFamily MakeFamily(const FChange& Change, const TPlaces<ElementType>& Old, TSet<int32>& Taken) const
		{
			FFamily Family;
			Family.Change = &Change;
			for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
			{
				const ElementType* const Twin = Change.Before.IsSet()
					                                ? Old.Find(M_Rules.MakeCopy(Change.Before.GetValue(), M_Maps[Index]), Taken)
					                                : nullptr;
				Family.TwinKeys.Add(Twin ? Twin->Key : INDEX_NONE);
				if (Twin)
				{
					Taken.Add(Twin->Key);
				}
			}
			return Family;
		}

		/** When a thing and its twin both changed, the one on the side where most of the edit happened counts. */
		TArray<const FChange*> SortByLead(const TArray<FChange>& Changes) const
		{
			FVector2D Middle = FVector2D::ZeroVector;
			TArray<const FChange*> Sorted;
			for (const FChange& Change : Changes)
			{
				Middle += M_Rules.GetPlace(Change.GetLatest()) / Changes.Num();
				Sorted.Add(&Change);
			}
			const EWorldBuilderMirrorSide Lead = WorldBuilderMirror::FindSide(M_Options, Middle);
			const auto GetIsOther = [&](const FChange& Change)
			{
				return WorldBuilderMirror::FindSide(M_Options, M_Rules.GetPlace(Change.GetLatest())) != Lead;
			};
			Algo::StableSortBy(Sorted, [&GetIsOther](const FChange* const Change) { return GetIsOther(*Change) ? 1 : 0; });
			return Sorted;
		}

		void CopyOne(const TOptional<ElementType>& Source, const FWorldBuilderMirrorMap& Map, const ElementType* const Twin)
		{
			const TOptional<ElementType> Before = Twin ? TOptional<ElementType>(*Twin) : TOptional<ElementType>();
			TOptional<ElementType> After;
			int32 MergedInto = INDEX_NONE;
			if (Source.IsSet())
			{
				After = M_Rules.MakeCopy(Source.GetValue(), Map);
				// On a seam a thing is its own twin, also when a quarter turn gives it another size, and nothing is ever put twice in one place.
				const FVector2D Place = M_Rules.GetPlace(After.GetValue());
				const FOwnPlace* const Own = M_OwnPlaces.FindByPredicate([&Place](const FOwnPlace& Each)
				{
					return FVector2D::Distance(Each.Place, Place) < SamePlaceCm;
				});
				MergedInto = Own ? Own->Key : INDEX_NONE;
				// What was there before stays, also when the player moves its source onto another thing.
				if (Own || (not Twin && M_Settled.GetHas(After.GetValue())))
				{
					M_OwnPlaces.Add({Place, MergedInto});
					After.Reset();
				}
			}
			if (After.IsSet())
			{
				After->Key = Twin ? Twin->Key : M_TakeKey();
				M_OwnPlaces.Add({M_Rules.GetPlace(After.GetValue()), After->Key});
				M_Settled.Add(After.GetValue());
			}
			const bool bIsSame = Before.IsSet() == After.IsSet() && (not Before.IsSet() || Before.GetValue() == After.GetValue());
			if (not bIsSame)
			{
				M_Results.Add({Before, After, MergedInto});
			}
		}

		const FWorldBuilderMirrorOptions& M_Options;
		TArray<FWorldBuilderMirrorMap> M_Maps;
		const TRules<ElementType>& M_Rules;
		TFunctionRef<int32()> M_TakeKey;
		TPlaces<ElementType> M_Settled;
		struct FOwnPlace
		{
			FVector2D Place = FVector2D::ZeroVector;
			int32 Key = INDEX_NONE;
		};
		// Where the thing that is copied stands, and the copies of it so far.
		TArray<FOwnPlace> M_OwnPlaces;
		TMap<int32, ElementType> M_Twins;
		TArray<FChange> M_Results;
	};

	template <typename ElementType>
	const ElementType* FindByKey(const TArray<ElementType>& Elements, const int32 Key)
	{
		return Elements.FindByPredicate([Key](const ElementType& Element) { return Element.Key == Key; });
	}

	template <typename ElementType>
	TArray<TChange<ElementType>> FindChanges(const TArray<ElementType>& Before, const TArray<ElementType>& After)
	{
		TArray<TChange<ElementType>> Changes;
		for (const ElementType& Old : Before)
		{
			const ElementType* const New = FindByKey(After, Old.Key);
			if (not New || not (*New == Old))
			{
				Changes.Add({Old, New ? TOptional<ElementType>(*New) : TOptional<ElementType>()});
			}
		}
		for (const ElementType& New : After)
		{
			if (not FindByKey(Before, New.Key))
			{
				Changes.Add({TOptional<ElementType>(), New});
			}
		}
		return Changes;
	}

	template <typename ElementType>
	void ApplyChanges(const TArray<TChange<ElementType>>& Changes, TArray<ElementType>& Elements)
	{
		for (const TChange<ElementType>& Change : Changes)
		{
			const int32 Key = Change.GetLatest().Key;
			const int32 Index = Elements.IndexOfByPredicate([Key](const ElementType& Element) { return Element.Key == Key; });
			if (not Change.After.IsSet())
			{
				Elements.RemoveAt(Index);
				continue;
			}
			(Index == INDEX_NONE ? Elements.AddDefaulted_GetRef() : Elements[Index]) = Change.After.GetValue();
		}
	}

	FText DescribeLimit(const FText& Things, const int32 Most)
	{
		return FText::Format(LOCTEXT("TooMany", "Not mirrored: a map can have {0} {1}."), Most, Things);
	}

	/** Copies the content of one edit; every function leaves its kind alone when the limit would be passed. */
	class FContentCopier
	{
	public:
		FContentCopier(const FWorldBuilderMirrorOptions& Options, const WorldBuilderMirror::FGetMiddle GetMiddle,
		               const FWorldBuilderEdit& Edit, FWorldBuilderDocument& Document, FWorldBuilderEdit& OutCopy)
			: M_Options(Options)
			, M_GetMiddle(GetMiddle)
			, M_Edit(Edit)
			, M_Document(Document)
			, M_Copy(OutCopy)
		{
		}

		FText CopyObjects()
		{
			TRules<FWorldBuilderObject> Rules;
			Rules.MakeCopy = [this](const FWorldBuilderObject& Source, const FWorldBuilderMirrorMap& Map)
			{
				return WorldBuilderMirror::CopyObject(M_Document.Header, Source, Map, M_GetMiddle);
			};
			Rules.GetPlace = [this](const FWorldBuilderObject& Object) { return WorldBuilderMirror::GetFootMiddle(Object, M_GetMiddle); };
			Rules.GetFits = [](const FWorldBuilderObject& One, const FWorldBuilderObject& Other) { return One.CatalogId == Other.CatalogId; };
			Rules.GetDifference = [](const FWorldBuilderObject& One, const FWorldBuilderObject& Other)
			{
				return static_cast<double>(FMath::Abs(One.LiftCm - Other.LiftCm));
			};
			TArray<TChange<FWorldBuilderObject>> Changes;
			for (const FWorldBuilderObjectChange& Change : M_Edit.Objects)
			{
				Changes.Add({Change.Before, Change.After});
			}
			const auto TakeKey = [this] { return M_Document.TakeKey(); };
			const TArray<TChange<FWorldBuilderObject>> Results =
				TChangeCopier<FWorldBuilderObject>(M_Options, Rules, TakeKey).Copy(M_Document.Objects, Changes);
			FWorldBuilderObjectCounts Counts = WorldBuilderObjectCounts::Count(M_Document.Objects);
			for (const TChange<FWorldBuilderObject>& Result : Results)
			{
				if (Result.After.IsSet())
				{
					Counts.Add(Result.After->CatalogId);
				}
				if (Result.Before.IsSet())
				{
					Counts.Add(Result.Before->CatalogId, -1);
				}
			}
			if (not Counts.GetFits())
			{
				return Counts.Objects > WorldBuilderLimits::MaxObjects
					       ? DescribeLimit(LOCTEXT("Objects", "objects"), WorldBuilderLimits::MaxObjects)
					       : DescribeLimit(LOCTEXT("Doodads", "doodads"), WorldBuilderLimits::MaxDoodads);
			}
			TSet<int32> Gone;
			for (const TChange<FWorldBuilderObject>& Result : Results)
			{
				ApplyObject(Result, Gone);
			}
			M_Document.RemoveObjects(Gone);
			M_Document.Mission.DropTargets(Gone);
			return FText();
		}

		FText CopyRoads()
		{
			TArray<FWorldBuilderRoad> Roads = M_Document.Roads;
			const TArray<TChange<FWorldBuilderRoad>> Changes = FindChanges(M_Edit.RoadsBefore.GetValue(), M_Edit.RoadsAfter.GetValue());
			for (const TChange<FWorldBuilderRoad>& Change : Changes)
			{
				RemoveRoadTwins(Change, Roads);
			}
			for (const TChange<FWorldBuilderRoad>& Change : Changes)
			{
				const bool bIsThere = Change.After.IsSet() && FindByKey(Roads, Change.After->Key);
				if (bIsThere)
				{
					AddRoadCopies(Change.After.GetValue(), Roads);
				}
			}
			if (Roads.Num() > WorldBuilderRoadLimits::MaxRoads)
			{
				return DescribeLimit(LOCTEXT("Roads", "roads"), WorldBuilderRoadLimits::MaxRoads);
			}
			M_Document.Roads = MoveTemp(Roads);
			return FText();
		}

		FText CopyFog()
		{
			TRules<FWorldBuilderFog> Rules;
			Rules.MakeCopy = [this](const FWorldBuilderFog& Source, const FWorldBuilderMirrorMap& Map)
			{
				return WorldBuilderFogMirror::CopySquare(Source, Map, M_Document.Header.GetHalfExtentCm());
			};
			Rules.GetPlace = [](const FWorldBuilderFog& Square) { return Square.Position; };
			Rules.GetFits = [](const FWorldBuilderFog& One, const FWorldBuilderFog& Other)
			{
				return WorldBuilderFogs::GetIsSame(One, Other, SamePlaceCm);
			};
			TArray<FWorldBuilderFog> Fog = M_Document.Fog;
			ApplyChanges(CopyKeyed(Rules, M_Edit.FogBefore.GetValue(), M_Edit.FogAfter.GetValue(), Fog), Fog);
			if (Fog.Num() > WorldBuilderFogLimits::MaxSquares)
			{
				return DescribeLimit(LOCTEXT("Fog", "squares of fog"), WorldBuilderFogLimits::MaxSquares);
			}
			M_Document.Fog = MoveTemp(Fog);
			return FText();
		}

		FText CopyLamps()
		{
			TRules<FWorldBuilderLamp> Rules;
			Rules.MakeCopy = [this](const FWorldBuilderLamp& Source, const FWorldBuilderMirrorMap& Map)
			{
				return WorldBuilderLampMirror::CopyLamp(Source, Map, M_Document.Header.GetHalfExtentCm());
			};
			Rules.GetPlace = [](const FWorldBuilderLamp& Lamp) { return Lamp.Position; };
			Rules.GetFits = [](const FWorldBuilderLamp& One, const FWorldBuilderLamp& Other)
			{
				return WorldBuilderLamps::GetIsSame(One, Other, SamePlaceCm);
			};
			TArray<FWorldBuilderLamp> Lamps = M_Document.Lamps;
			ApplyChanges(CopyKeyed(Rules, M_Edit.LampsBefore.GetValue(), M_Edit.LampsAfter.GetValue(), Lamps), Lamps);
			if (Lamps.Num() > WorldBuilderLampLimits::MaxLamps)
			{
				return DescribeLimit(LOCTEXT("Lamps", "lights"), WorldBuilderLampLimits::MaxLamps);
			}
			M_Document.Lamps = MoveTemp(Lamps);
			return FText();
		}

		/** The points first, because the copies of the forces follow the copies of their points. */
		FText CopyForces()
		{
			FWorldBuilderMission Mission = M_Document.Mission;
			CopyPoints(Mission);
			Mission.FollowPoints();
			CopyGroups(Mission);
			Mission.FollowPoints();
			if (Mission.Points.Num() > WorldBuilderMissionLimits::MaxPoints)
			{
				return DescribeLimit(LOCTEXT("Points", "points"), WorldBuilderMissionLimits::MaxPoints);
			}
			if (Mission.Groups.Num() > WorldBuilderMissionLimits::MaxGroups)
			{
				return DescribeLimit(LOCTEXT("Forces", "forces"), WorldBuilderMissionLimits::MaxGroups);
			}
			M_Document.Mission = MoveTemp(Mission);
			return FText();
		}

		FText CopyStarts()
		{
			const TArray<FWorldBuilderStart>& Before = M_Edit.StartsBefore.GetValue();
			const TArray<FWorldBuilderStart>& After = M_Edit.StartsAfter.GetValue();
			if (After.Num() < Before.Num())
			{
				RemoveStartTwins(Before, After);
				return FText();
			}
			TArray<FWorldBuilderStart> Starts = M_Document.Header.Starts;
			for (int32 Index = 0; Index < After.Num(); ++Index)
			{
				const bool bIsNew = not Before.IsValidIndex(Index);
				if (bIsNew || not (Before[Index] == After[Index]))
				{
					CopyStart(bIsNew ? nullptr : &Before[Index], Index, Starts);
				}
			}
			if (Starts.Num() > WorldBuilderLimits::MaxStartPositions)
			{
				return DescribeLimit(LOCTEXT("Starts", "start positions"), WorldBuilderLimits::MaxStartPositions);
			}
			M_Document.Header.Starts = MoveTemp(Starts);
			return FText();
		}

	private:
		template <typename ElementType>
		TArray<TChange<ElementType>> CopyKeyed(const TRules<ElementType>& Rules, const TArray<ElementType>& Before,
		                                       const TArray<ElementType>& After, const TArray<ElementType>& Now)
		{
			const auto TakeKey = [this] { return M_Document.TakeKey(); };
			return TChangeCopier<ElementType>(M_Options, Rules, TakeKey).Copy(Now, FindChanges(Before, After));
		}

		/** @param Gone Receives the key of one that has to go; taking them away together is much quicker. */
		void ApplyObject(const TChange<FWorldBuilderObject>& Change, TSet<int32>& Gone)
		{
			M_Copy.Objects.Add({Change.Before, Change.After});
			const int32 Key = Change.GetLatest().Key;
			if (not Change.After.IsSet())
			{
				Gone.Add(Key);
				return;
			}
			if (FWorldBuilderObject* const Existing = M_Document.FindObject(Key))
			{
				*Existing = Change.After.GetValue();
				return;
			}
			M_Document.AddObject(Change.After.GetValue());
		}

		void RemoveRoadTwins(const TChange<FWorldBuilderRoad>& Change, TArray<FWorldBuilderRoad>& Roads) const
		{
			if (not Change.Before.IsSet())
			{
				return;
			}
			for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(M_Options))
			{
				FWorldBuilderRoad Twin = Change.Before.GetValue();
				Algo::ForEach(Twin.Points, [&Map](FVector2D& Point) { Point = Map.Apply(Point); });
				Roads.RemoveAll([&](const FWorldBuilderRoad& Road)
				{
					return Road.Key != Twin.Key && WorldBuilderMirror::GetIsSameRoad(Road, Twin);
				});
			}
		}

		/** A road that crosses a seam is cut there; the part around its middle point and the copies of that part stay. */
		void AddRoadCopies(const FWorldBuilderRoad& Road, TArray<FWorldBuilderRoad>& Roads)
		{
			FWorldBuilderMirrorOptions Options = M_Options;
			Options.Side = WorldBuilderMirror::FindSide(M_Options, Road.Points[Road.Points.Num() / 2]);
			const TArray<FWorldBuilderRoad> Parts = WorldBuilderMirror::MirrorRoad(Options, M_Document.Header, Road,
			                                                                       [this] { return M_Document.TakeKey(); });
			if (Parts.IsEmpty())
			{
				return;
			}
			Roads.RemoveAll([&Road](const FWorldBuilderRoad& Each) { return Each.Key == Road.Key; });
			for (const FWorldBuilderRoad& Part : Parts)
			{
				const bool bIsThere = Roads.ContainsByPredicate([&Part](const FWorldBuilderRoad& Each)
				{
					return WorldBuilderMirror::GetIsSameRoad(Each, Part);
				});
				if (not bIsThere)
				{
					Roads.Add(Part);
				}
			}
		}

		void CopyPoints(FWorldBuilderMission& Mission)
		{
			TRules<FWorldBuilderPoint> Rules;
			Rules.MakeCopy = [this](const FWorldBuilderPoint& Source, const FWorldBuilderMirrorMap& Map)
			{
				return WorldBuilderMirror::CopyPoint(M_Document.Header, Source, Map);
			};
			Rules.GetPlace = [](const FWorldBuilderPoint& Point) { return Point.Position; };
			Rules.GetFits = [](const FWorldBuilderPoint& One, const FWorldBuilderPoint& Other) { return One.GetIsRegion() == Other.GetIsRegion(); };
			Rules.GetDifference = &WorldBuilderMirror::GetPointDifference;
			TArray<TChange<FWorldBuilderPoint>> Results =
				CopyKeyed(Rules, M_Edit.MissionBefore->Points, M_Edit.MissionAfter->Points, Mission.Points);
			for (TChange<FWorldBuilderPoint>& Result : Results)
			{
				if (Result.After.IsSet())
				{
					// No two points have one name, and a twin keeps the one it has.
					Result.After->Name = Result.Before.IsSet() ? Result.Before->Name : Mission.MakePointName(Result.After->Name);
				}
				ApplyChanges(TArray<TChange<FWorldBuilderPoint>>{Result}, Mission.Points);
				if (Result.Before.IsSet() && Result.MergedInto != INDEX_NONE)
				{
					Mission.ReplacePoint(Result.Before->Key, Result.MergedInto);
				}
			}
		}

		void CopyGroups(FWorldBuilderMission& Mission)
		{
			TRules<FWorldBuilderGroup> Rules;
			Rules.MakeCopy = [this, &Mission](const FWorldBuilderGroup& Source, const FWorldBuilderMirrorMap& Map)
			{
				return WorldBuilderMirror::CopyGroup(M_Document.Header, Source, Map, [this, &Mission, &Map](const int32 Key)
				{
					return FindPointTwin(M_Document.Header, Mission.Points, Key, Map);
				});
			};
			Rules.GetPlace = [](const FWorldBuilderGroup& Group) { return Group.Position; };
			Rules.GetFits = [](const FWorldBuilderGroup& One, const FWorldBuilderGroup& Other)
			{
				return WorldBuilderMirror::GetIsSameForce(One, Other);
			};
			const TArray<TChange<FWorldBuilderGroup>> Results =
				CopyKeyed(Rules, M_Edit.MissionBefore->Groups, M_Edit.MissionAfter->Groups, Mission.Groups);
			ApplyChanges(Results, Mission.Groups);
			for (const TChange<FWorldBuilderGroup>& Result : Results)
			{
				if (Result.After.IsSet())
				{
					continue;
				}
				if (Mission.FindGroup(Result.MergedInto))
				{
					Mission.ReplaceTarget(Result.Before->Key, Result.MergedInto);
					continue;
				}
				Mission.DropTarget(Result.Before->Key);
			}
		}

		static int32 FindPointTwin(const FWorldBuilderMapHeader& Header, const TArray<FWorldBuilderPoint>& Points, const int32 Key,
		                           const FWorldBuilderMirrorMap& Map)
		{
			const FWorldBuilderPoint* const Source = FindByKey(Points, Key);
			if (not Source)
			{
				return INDEX_NONE;
			}
			const FWorldBuilderPoint Copy = WorldBuilderMirror::CopyPoint(Header, *Source, Map);
			const FWorldBuilderPoint* Twin = nullptr;
			for (const FWorldBuilderPoint& Point : Points)
			{
				const bool bIsThere = FVector2D::Distance(Point.Position, Copy.Position) < SamePlaceCm;
				const auto GetDifference = [&Copy](const FWorldBuilderPoint& Each) { return WorldBuilderMirror::GetPointDifference(Each, Copy); };
				Twin = bIsThere && (not Twin || GetDifference(Point) < GetDifference(*Twin)) ? &Point : Twin;
			}
			return Twin ? Twin->Key : INDEX_NONE;
		}

		/** @return A start without a copy of itself, which is what one that was dragged onto the line leaves behind; or INDEX_NONE. */
		static int32 FindLonely(const TArray<FWorldBuilderStart>& Starts, const TArray<FWorldBuilderMirrorMap>& Maps, const int32 Besides)
		{
			for (int32 Index = 0; Index < Starts.Num(); ++Index)
			{
				bool bHasCopy = Index == Besides;
				for (int32 Part = 1; Part < Maps.Num(); ++Part)
				{
					bHasCopy |= WorldBuilderMirror::FindStart(Starts, Maps[Part].Apply(Starts[Index].Position), SamePlaceCm) != INDEX_NONE;
				}
				if (not bHasCopy)
				{
					return Index;
				}
			}
			return INDEX_NONE;
		}

		/** @param Old Where the start was before, or null for a new one. */
		void CopyStart(const FWorldBuilderStart* const Old, const int32 Index, TArray<FWorldBuilderStart>& Starts) const
		{
			const TArray<FWorldBuilderMirrorMap> Maps = WorldBuilderMirror::GetMaps(M_Options);
			const FWorldBuilderStart New = Starts[Index];
			for (int32 Part = 1; Part < Maps.Num(); ++Part)
			{
				int32 Twin = Old ? WorldBuilderMirror::FindStart(M_Edit.StartsBefore.GetValue(), Maps[Part].Apply(Old->Position),
				                                                 SamePlaceCm) : INDEX_NONE;
				// On the line it was its own copy.
				Twin = Twin == Index ? FindLonely(Starts, Maps, Index) : Twin;
				const FWorldBuilderStart Copy{Maps[Part].Apply(New.Position), Maps[Part].ApplyToYaw(New.Yaw)};
				const int32 There = WorldBuilderMirror::FindStart(Starts, Copy.Position, SamePlaceCm);
				if (There != INDEX_NONE && There != Twin)
				{
					continue;
				}
				const bool bHasTwin = Twin != INDEX_NONE && Twin != Index;
				(bHasTwin ? Starts[Twin] : Starts.AddDefaulted_GetRef()) = Copy;
			}
		}

		void RemoveStartTwins(const TArray<FWorldBuilderStart>& Before, const TArray<FWorldBuilderStart>& After)
		{
			const FWorldBuilderStart* const Removed = Before.FindByPredicate([&After](const FWorldBuilderStart& Start)
			{
				return not After.Contains(Start);
			});
			for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(M_Options))
			{
				const int32 Twin = Removed
					                   ? WorldBuilderMirror::FindStart(M_Document.Header.Starts, Map.Apply(Removed->Position), SamePlaceCm)
					                   : INDEX_NONE;
				if (Twin != INDEX_NONE)
				{
					WorldBuilderStartOwners::RemoveStart(M_Document, Twin, M_Copy);
				}
			}
		}

		const FWorldBuilderMirrorOptions& M_Options;
		WorldBuilderMirror::FGetMiddle M_GetMiddle;
		const FWorldBuilderEdit& M_Edit;
		FWorldBuilderDocument& M_Document;
		FWorldBuilderEdit& M_Copy;
	};

	/** Keeps the two states of a part of the map for undo when they differ. */
	template <typename ElementType>
	void Record(const ElementType& Before, const ElementType& Now, TOptional<ElementType>& OutBefore, TOptional<ElementType>& OutAfter)
	{
		if (not (Before == Now))
		{
			OutBefore = Before;
			OutAfter = Now;
		}
	}

	FText CopyEachKind(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderEdit& Edit, FContentCopier& Copier)
	{
		FText Problem;
		const auto Run = [&Problem, &Copier](const bool bIsWanted, FText (FContentCopier::*Copy)())
		{
			const FText Found = bIsWanted ? (Copier.*Copy)() : FText();
			Problem = Problem.IsEmpty() ? Found : Problem;
		};
		Run(Options.bStarts && Edit.StartsAfter.IsSet(), &FContentCopier::CopyStarts);
		// An edit of the starts only gives units another owner, and it does so on all sides at once.
		Run(Options.bObjects && not Edit.Objects.IsEmpty() && not Edit.StartsAfter.IsSet(), &FContentCopier::CopyObjects);
		Run(Options.bObjects && Edit.RoadsAfter.IsSet(), &FContentCopier::CopyRoads);
		Run(Options.bFog && Edit.FogAfter.IsSet(), &FContentCopier::CopyFog);
		Run(Options.bLamps && Edit.LampsAfter.IsSet(), &FContentCopier::CopyLamps);
		Run(Options.bForces && Edit.MissionAfter.IsSet(), &FContentCopier::CopyForces);
		return Problem;
	}
}

void WorldBuilderAutoMirror::CopyTerrain(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderEdit& Edit,
                                         FWorldBuilderTerrainData& Terrain)
{
	using namespace WorldBuilderAutoMirrorPrivate;
	const FIntRect& Rect = Edit.TerrainRect;
	// A quarter turn needs a square map, and every custom map is one.
	if (Terrain.GetVertexCount().X != Terrain.GetVertexCount().Y || Rect.Area() <= 0)
	{
		return;
	}
	const FTerrainChange Change(Options, Edit);
	FVertexCopier Copier(Options, Change, Terrain);
	for (int32 Index = 0; Index < Rect.Area(); ++Index)
	{
		Copier.Copy(Rect.Min + FIntPoint(Index % Rect.Width(), Index / Rect.Width()));
	}
}

FText WorldBuilderAutoMirror::CopyContent(const FWorldBuilderMirrorOptions& Options, const WorldBuilderMirror::FGetMiddle GetMiddle,
                                          const FWorldBuilderEdit& Edit, FWorldBuilderDocument& Document, FWorldBuilderEdit& OutCopy)
{
	using namespace WorldBuilderAutoMirrorPrivate;
	const TArray<FWorldBuilderStart> Starts = Document.Header.Starts;
	const FWorldBuilderMission Mission = Document.Mission;
	const TArray<FWorldBuilderRoad> Roads = Document.Roads;
	const TArray<FWorldBuilderFog> Fog = Document.Fog;
	const TArray<FWorldBuilderLamp> Lamps = Document.Lamps;
	FContentCopier Copier(Options, GetMiddle, Edit, Document, OutCopy);
	const FText Problem = CopyEachKind(Options, Edit, Copier);
	Record(Starts, Document.Header.Starts, OutCopy.StartsBefore, OutCopy.StartsAfter);
	Record(Mission, Document.Mission, OutCopy.MissionBefore, OutCopy.MissionAfter);
	Record(Roads, Document.Roads, OutCopy.RoadsBefore, OutCopy.RoadsAfter);
	Record(Fog, Document.Fog, OutCopy.FogBefore, OutCopy.FogAfter);
	Record(Lamps, Document.Lamps, OutCopy.LampsBefore, OutCopy.LampsAfter);
	return Problem;
}

#undef LOCTEXT_NAMESPACE
