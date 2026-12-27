// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRow.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderRowPrivate
{
	constexpr double LeastLengthCm = 40.0;
	constexpr double LeastStepCm = 25.0;
	// A hair of overlap, so no light falls between two walls.
	constexpr double JoinShare = 0.99;
	// From here on the longer side counts as the way in which a thing runs.
	constexpr double LongShare = 1.4;
	constexpr double QuarterTurn = 90.0;
	constexpr double HalfTurn = 180.0;
	constexpr float MostLeanDegrees = 40.f;

	/** @return The direction from one place to another; north when they are the same. */
	FVector2D GetWay(const FVector2D& From, const FVector2D& To)
	{
		const FVector2D Way = (To - From).GetSafeNormal();
		return Way.IsZero() ? FVector2D(1.0, 0.0) : Way;
	}

	FVector2D GetSize(const FWorldBuilderRowKind& Kind)
	{
		return FVector2D::Max(Kind.Foot.GetSize(), FVector2D(LeastLengthCm));
	}

	double GetYaw(const FVector2D& Way)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));
	}

	double GetDifference(const double One, const double Other)
	{
		return FMath::Abs(FRotator::NormalizeAxis(One - Other));
	}

	bool GetIsLong(const FWorldBuilderRowKind& Kind)
	{
		const FVector2D Size = GetSize(Kind);
		return Size.GetMax() > Size.GetMin() * LongShare;
	}

	bool GetRunsAlongY(const FWorldBuilderRowKind& Kind, const double WayYaw)
	{
		const FVector2D Size = GetSize(Kind);
		if (GetIsLong(Kind))
		{
			return Size.Y > Size.X;
		}
		// A square one keeps the front that the player chose on the same side of the line.
		const double Off = GetDifference(Kind.Yaw, WayYaw);
		return Off > QuarterTurn * 0.5 && Off < QuarterTurn * 1.5;
	}

	double GetRunLength(const FWorldBuilderRowKind& Kind, const bool bIsAlongY)
	{
		return (bIsAlongY ? GetSize(Kind).Y : GetSize(Kind).X) * JoinShare;
	}

	/** Walks along the line of the mouse. */
	class FWalker
	{
	public:
		explicit FWalker(const TArray<FVector2D>& Path) : M_Path(Path) {}

		/** @return The next place on the line at a distance from a point, measured straight; unset past its end. */
		TOptional<FVector2D> FindAtDistance(const FVector2D& From, const double Distance)
		{
			for (; M_Next < M_Path.Num(); ++M_Next)
			{
				const FVector2D& End = M_Path[M_Next];
				if (FVector2D::Distance(From, End) < Distance)
				{
					continue;
				}
				// The last segment starts inside the circle around the point and ends outside.
				const FVector2D& Previous = M_Path[M_Next - 1];
				const FVector2D Begin = FVector2D::Distance(From, Previous) < Distance ? Previous : From;
				return FindCrossing(From, Distance, Begin, End);
			}
			return TOptional<FVector2D>();
		}

		/** @return The way of the line just after a point; it stays the same while the line gets longer. */
		FVector2D FindWay(const FVector2D& From, const double Distance)
		{
			return GetWay(From, FindAtDistance(From, Distance).Get(M_Path.Last()));
		}

	private:
		static FVector2D FindCrossing(const FVector2D& Center, const double Radius, const FVector2D& Inside, const FVector2D& Outside)
		{
			const FVector2D Way = Outside - Inside;
			const FVector2D Off = Inside - Center;
			const double A = Way.SizeSquared();
			const double B = FVector2D::DotProduct(Off, Way);
			const double C = Off.SizeSquared() - Radius * Radius;
			if (A < UE_SMALL_NUMBER)
			{
				return Outside;
			}
			const double Share = (-B + FMath::Sqrt(FMath::Max(B * B - A * C, 0.0))) / A;
			return Inside + Way * FMath::Clamp(Share, 0.0, 1.0);
		}

		const TArray<FVector2D>& M_Path;
		int32 M_Next = 1;
	};

	/** @return The piece that lies from one place to another. */
	FWorldBuilderRowPiece MakeJoined(const FWorldBuilderRowKind& Kind, const bool bIsAlongY, const FVector2D& From,
	                                 const FVector2D& To, const WorldBuilderRows::FGetGroundZ GetGroundZ)
	{
		const double WayYaw = GetYaw(To - From);
		const double RunYaw = bIsAlongY ? WayYaw - QuarterTurn : WayYaw;
		// The front stays on the side of the line that the player chose.
		const bool bIsTurned = GetDifference(RunYaw, Kind.Yaw) > QuarterTurn;
		FWorldBuilderRowPiece Piece;
		Piece.Yaw = static_cast<float>(FRotator::ClampAxis(RunYaw + (bIsTurned ? HalfTurn : 0.0)));
		FVector2D Middle = Kind.Foot.GetCenter();
		if (not Kind.bLeans)
		{
			Piece.Position = (From + To) * 0.5 - Middle.GetRotated(Piece.Yaw);
			return Piece;
		}
		const double FromZ = GetGroundZ(From);
		const double ToZ = GetGroundZ(To);
		const float Lean = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(ToZ - FromZ, FVector2D::Distance(From, To))));
		const float Signed = FMath::Clamp(bIsTurned ? -Lean : Lean, -MostLeanDegrees, MostLeanDegrees);
		// Pitch lifts the front; roll lifts the left side, so its right side needs the opposite.
		Piece.Pitch = bIsAlongY ? 0.f : Signed;
		Piece.Roll = bIsAlongY ? -Signed : 0.f;
		// The pivot can be at one end; it leans with the rest.
		double& AlongRun = bIsAlongY ? Middle.Y : Middle.X;
		const double MiddleRise = AlongRun * FMath::Sin(FMath::DegreesToRadians(Signed));
		AlongRun *= FMath::Cos(FMath::DegreesToRadians(Signed));
		Piece.Position = (From + To) * 0.5 - Middle.GetRotated(Piece.Yaw);
		// Over a narrow ridge the file would not keep more.
		constexpr double MostLift = WorldBuilderLimits::MaxObjectLiftCm;
		Piece.LiftCm = static_cast<float>(FMath::Clamp((FromZ + ToZ) * 0.5 - MiddleRise - GetGroundZ(Piece.Position), -MostLift, MostLift));
		return Piece;
	}

	/** @return How far a piece reaches over the ground when it leans along the way from one place to another. */
	double GetReach(const FWorldBuilderRowKind& Kind, const double Length, const FVector2D& From, const FVector2D& To,
	                const WorldBuilderRows::FGetGroundZ GetGroundZ)
	{
		if (not Kind.bLeans)
		{
			return Length;
		}
		const double Rise = GetGroundZ(To) - GetGroundZ(From);
		const double Flat = FMath::Max(FVector2D::Distance(From, To), 1.0);
		const double Lean = FMath::Min(FMath::Atan2(FMath::Abs(Rise), Flat), FMath::DegreesToRadians(MostLeanDegrees));
		return Length * FMath::Cos(Lean);
	}

	TArray<FWorldBuilderRowPiece> LayJoined(const TArray<FVector2D>& Path, const FWorldBuilderRowKind& Kind,
	                                        const TOptional<FVector2D>& Start, const int32 MaxPieces,
	                                        const WorldBuilderRows::FGetGroundZ GetGroundZ)
	{
		TArray<FWorldBuilderRowPiece> Pieces;
		FWalker Walker(Path);
		const FVector2D& Click = Path[0];
		const double Shortest = GetSize(Kind).GetMin() * JoinShare;
		FVector2D From = Start.Get(Click);
		if (not Start.IsSet())
		{
			const bool bIsAlongY = GetRunsAlongY(Kind, GetYaw(Walker.FindWay(Click, Shortest * 0.5)));
			const double Half = GetRunLength(Kind, bIsAlongY) * 0.5;
			const TOptional<FVector2D> Exit = Walker.FindAtDistance(Click, Half);
			if (not Exit.IsSet())
			{
				// The mouse is still on the first one.
				Pieces.Add({Click, Kind.Yaw});
				return Pieces;
			}
			const FVector2D Way = GetWay(Click, Exit.GetValue());
			// Leaning, it reaches less far over the ground.
			From = Click + Way * GetReach(Kind, Half, Click - Way * Half, Click + Way * Half, GetGroundZ);
			Pieces.Add(MakeJoined(Kind, bIsAlongY, Click * 2.0 - From, From, GetGroundZ));
		}
		else if (not Walker.FindAtDistance(From, GetSize(Kind).GetMax() * JoinShare * 0.5).IsSet())
		{
			// So near the end of the other one the way of the mouse means nothing yet.
			Pieces.Add({Click, Kind.Yaw});
			return Pieces;
		}
		while (Pieces.Num() < MaxPieces)
		{
			const bool bIsAlongY = GetRunsAlongY(Kind, GetYaw(Walker.FindWay(From, Shortest)));
			const double Length = GetRunLength(Kind, bIsAlongY);
			const TOptional<FVector2D> To = Walker.FindAtDistance(From, Length);
			const bool bIsLast = not To.IsSet();
			// The last one lies there as soon as the mouse is over its middle.
			if (bIsLast && FVector2D::Distance(From, Path.Last()) < Length * 0.5 && not (Start.IsSet() && Pieces.IsEmpty()))
			{
				break;
			}
			const FVector2D Way = GetWay(From, To.Get(Path.Last()));
			const FVector2D End = From + Way * GetReach(Kind, Length, From, From + Way * Length, GetGroundZ);
			Pieces.Add(MakeJoined(Kind, bIsAlongY, From, End, GetGroundZ));
			From = End;
			if (bIsLast)
			{
				break;
			}
		}
		return Pieces;
	}

	/** @return How much of the line one piece takes that keeps its own turn. */
	double GetStep(const FWorldBuilderRowKind& Kind, const FVector2D& Way)
	{
		const FVector2D Local = Way.GetRotated(-Kind.Yaw).GetAbs();
		return FMath::Max(FVector2D::DotProduct(Local, GetSize(Kind)) * Kind.SpacingShare, LeastLengthCm);
	}

	TArray<FWorldBuilderRowPiece> LaySpaced(const TArray<FVector2D>& Path, const FWorldBuilderRowKind& Kind, const int32 MaxPieces)
	{
		TArray<FWorldBuilderRowPiece> Pieces;
		FWalker Walker(Path);
		FVector2D Place = Path[0];
		Pieces.Add({Place, Kind.Yaw});
		while (Pieces.Num() < MaxPieces)
		{
			const double Shortest = FMath::Max(GetSize(Kind).GetMin() * Kind.SpacingShare, LeastLengthCm);
			const FVector2D Way = Walker.FindWay(Place, Shortest);
			const TOptional<FVector2D> Next = Walker.FindAtDistance(Place, GetStep(Kind, Way));
			if (not Next.IsSet())
			{
				break;
			}
			Place = Next.GetValue();
			Pieces.Add({Place, Kind.Yaw});
		}
		return Pieces;
	}

	bool GetIsJoined(const EWorldBuilderCategory Category)
	{
		switch (Category)
		{
		case EWorldBuilderCategory::Resources:
		case EWorldBuilderCategory::CapturePoints:
		case EWorldBuilderCategory::Trees:
		case EWorldBuilderCategory::Plants:
		case EWorldBuilderCategory::Rocks:
		case EWorldBuilderCategory::Wrecks:
		case EWorldBuilderCategory::EnemyBuildings:
		case EWorldBuilderCategory::Expansions:
		case EWorldBuilderCategory::WeaponPits:
		case EWorldBuilderCategory::Tanks:
		case EWorldBuilderCategory::Vehicles:
		case EWorldBuilderCategory::Infantry:
		case EWorldBuilderCategory::TeamWeapons:
		case EWorldBuilderCategory::Aircraft:
			return false;
		default:
			return true;
		}
	}

	float GetSpacingShare(const EWorldBuilderCategory Category)
	{
		// The crowns of trees and plants grow into each other; vehicles and buildings need a gap to pass.
		constexpr float Plants = 0.75f;
		constexpr float WithGap = 1.2f;
		switch (Category)
		{
		case EWorldBuilderCategory::Trees:
		case EWorldBuilderCategory::Plants:
		case EWorldBuilderCategory::Rocks:
			return Plants;
		default:
			return WithGap;
		}
	}
}

FWorldBuilderRowKind WorldBuilderRows::Describe(const FWorldBuilderCatalogEntry& Entry, const FBox& Bounds, const float Scale,
                                                const float Yaw)
{
	FWorldBuilderRowKind Kind;
	if (Bounds.IsValid)
	{
		Kind.Foot = FBox2D(FVector2D(Bounds.Min) * Scale, FVector2D(Bounds.Max) * Scale);
	}
	Kind.Yaw = Yaw;
	// Next to walls and fences only long things join; barrels and crates keep their distance.
	const bool bIsWall = Entry.Category == EWorldBuilderCategory::Walls;
	Kind.bIsJoined = WorldBuilderRowPrivate::GetIsJoined(Entry.Category) && (bIsWall || WorldBuilderRowPrivate::GetIsLong(Kind));
	Kind.bLeans = Entry.Category == EWorldBuilderCategory::Walls && Entry.GetCanShape() && not Entry.bAlignToSlope;
	Kind.SpacingShare = WorldBuilderRowPrivate::GetSpacingShare(Entry.Category);
	return Kind;
}

double WorldBuilderRows::GetLengthCm(const FWorldBuilderRowKind& Kind)
{
	return WorldBuilderRowPrivate::GetSize(Kind).GetMax();
}

void WorldBuilderRows::Extend(TArray<FVector2D>& Path, const FVector2D& Point, const FWorldBuilderRowKind& Kind)
{
	using namespace WorldBuilderRowPrivate;
	if (FVector2D::Distance(Path.Last(), Point) < LeastStepCm)
	{
		return;
	}
	const double Near = FMath::Max(GetLengthCm(Kind) * 0.5, LeastStepCm * 2.0);
	const FVector2D Moved = (Point - Path.Last()).GetSafeNormal();
	for (int32 Index = 1; Index < Path.Num(); ++Index)
	{
		const FVector2D Way = (Path[Index] - Path[Index - 1]).GetSafeNormal();
		const FVector2D Nearest = FMath::ClosestPointOnSegment2D(Point, Path[Index - 1], Path[Index]);
		constexpr double GoesBack = -0.5;
		// A line that comes back to its start in a circle does not go back.
		if (FVector2D::DotProduct(Moved, Way) < GoesBack && FVector2D::Distance(Nearest, Point) < Near)
		{
			Path.SetNum(Index);
			break;
		}
	}
	Path.Add(Point);
}

TArray<FWorldBuilderRowPiece> WorldBuilderRows::Lay(const TArray<FVector2D>& Path, const FWorldBuilderRowKind& Kind,
                                                    const TOptional<FVector2D>& Start, const int32 MaxPieces,
                                                    const FGetGroundZ GetGroundZ)
{
	using namespace WorldBuilderRowPrivate;
	if (Path.IsEmpty() || MaxPieces <= 0)
	{
		return {};
	}
	return Kind.bIsJoined ? LayJoined(Path, Kind, Start, MaxPieces, GetGroundZ) : LaySpaced(Path, Kind, MaxPieces);
}

TArray<FVector2D> WorldBuilderRows::GetEnds(const FWorldBuilderRowKind& Kind, const FVector2D& Position, const float Yaw,
                                            const float Pitch, const float Roll)
{
	using namespace WorldBuilderRowPrivate;
	if (not Kind.bIsJoined)
	{
		return {};
	}
	const FVector2D Size = GetSize(Kind);
	const bool bIsAlongY = Size.Y > Size.X;
	const FVector2D Half = (bIsAlongY ? FVector2D(0.0, Size.Y) : FVector2D(Size.X, 0.0)) * 0.5 * JoinShare;
	const FVector2D Middle = Kind.Foot.GetCenter();
	// One that leans over both ways also turns its ends aside, so it takes the whole rotation.
	const auto GetPlace = [&Position, Rotation = FRotator(Pitch, Yaw, Roll)](const FVector2D& Local)
	{
		return Position + FVector2D(Rotation.RotateVector(FVector(Local, 0.0)));
	};
	TArray<FVector2D> Ends = {GetPlace(Middle - Half), GetPlace(Middle + Half)};
	if (not GetIsLong(Kind))
	{
		// A square one goes on from all four sides.
		const FVector2D Side = (bIsAlongY ? FVector2D(Size.X, 0.0) : FVector2D(0.0, Size.Y)) * 0.5 * JoinShare;
		Ends.Append({GetPlace(Middle - Side), GetPlace(Middle + Side)});
	}
	return Ends;
}
