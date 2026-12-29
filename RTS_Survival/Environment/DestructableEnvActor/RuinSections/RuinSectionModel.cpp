// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinSectionModel.h"

#include "RuinSectionSet.h"

namespace RuinSectionModelConstants
{
	// Squares are numbered (x + 50) * 100 + (y + 50), paris_section_feet.py.
	constexpr int32 SquaresPerRow = 100;
	// Some house parts hang over a little by design: this share of what stood under them must stay.
	constexpr float OwnShare = 0.9f;
	constexpr float FootShare = 1.f / 3.f;
	// Wear: a chimney counts as this much higher, and each cm of distance costs this much height.
	constexpr float ThinHeightBonus = 400.f;
	constexpr float HeightPerDistance = 0.3f;
	constexpr float CarryingPenalty = 100000.f;
}

FRuinSectionRules FRuinSectionRules::From(const URuinFallSettings& Settings)
{
	FRuinSectionRules Rules;
	Rules.BaseHealth = Settings.BaseHealth;
	Rules.HealthPerSquareMetre = Settings.HealthPerSquareMetre;
	Rules.MinHealth = Settings.MinHealth;
	Rules.MaxHealth = Settings.MaxHealth;
	Rules.FootFactor = Settings.FootFactor;
	Rules.MinStandingShare = Settings.MinStandingShare;
	Rules.MaxOverhang = Settings.MaxOverhang;
	Rules.MaxStub = Settings.MaxStub;
	return Rules;
}

void FRuinSectionModel::Init(const TConstArrayView<FRuinSectionRow> Rows, const FRuinSectionRules& Rules)
{
	M_Rows = Rows;
	M_Rules = Rules;
	M_States.Reset();
	M_States.SetNum(Rows.Num());
	M_TotalHealth = 0.f;
	M_WearSection = INDEX_NONE;
	for (int32 Section = 0; Section < Rows.Num(); ++Section)
	{
		if (Rows[Section].GetIsHeap())
		{
			continue;
		}
		FState& State = M_States[Section];
		State.MaxHealth = FMath::Clamp(Rules.BaseHealth + Rules.HealthPerSquareMetre * Rows[Section].WallArea,
		                               Rules.MinHealth, Rules.MaxHealth);
		State.Health = State.MaxHealth;
		M_TotalHealth += State.MaxHealth;
	}
	InitTouching();
}

void FRuinSectionModel::InitTouching()
{
	for (int32 Section = 0; Section < M_Rows.Num(); ++Section)
	{
		for (const TArray<int32>* const List : {&M_Rows[Section].RestsOn, &M_Rows[Section].Beside})
		{
			for (const int32 Other : *List)
			{
				if (M_Rows.IsValidIndex(Other))
				{
					M_States[Section].Touching.AddUnique(Other);
					M_States[Other].Touching.AddUnique(Section);
				}
			}
		}
	}
}

bool FRuinSectionModel::GetIsStanding(const int32 Section) const
{
	return M_States.IsValidIndex(Section) && M_States[Section].bStanding;
}

bool FRuinSectionModel::GetIsWallStanding(const int32 Section) const
{
	return GetIsStanding(Section) && not M_Rows[Section].GetIsHeap();
}

bool FRuinSectionModel::GetHasStandingWall() const
{
	for (int32 Section = 0; Section < M_States.Num(); ++Section)
	{
		if (GetIsWallStanding(Section))
		{
			return true;
		}
	}
	return false;
}

bool FRuinSectionModel::GetHasAllStanding() const
{
	return not M_States.ContainsByPredicate([](const FState& State) { return not State.bStanding; });
}

float FRuinSectionModel::GetHealth(const int32 Section) const
{
	return GetIsStanding(Section) ? FMath::Max(0.f, M_States[Section].Health) : 0.f;
}

float FRuinSectionModel::GetHealthLeft() const
{
	float Sum = 0.f;
	for (int32 Section = 0; Section < M_States.Num(); ++Section)
	{
		Sum += GetHealth(Section);
	}
	return Sum;
}

float FRuinSectionModel::GetStandingShare() const
{
	float Standing = 0.f;
	float Total = 0.f;
	for (int32 Section = 0; Section < M_States.Num(); ++Section)
	{
		if (M_Rows[Section].GetIsHeap())
		{
			continue;
		}
		const float Area = FMath::Max(1.f, M_Rows[Section].WallArea);
		Total += Area;
		Standing += M_States[Section].bStanding ? Area : 0.f;
	}
	return Total > 0.f ? Standing / Total : 0.f;
}

float FRuinSectionModel::TakeHealth(const int32 Section, const float Damage)
{
	if (not GetIsWallStanding(Section) || Damage <= 0.f)
	{
		return 0.f;
	}
	const float Taken = FMath::Min(Damage, M_States[Section].Health);
	M_States[Section].Health -= Taken;
	return Taken;
}

float FRuinSectionModel::ApplyHit(const int32 Section, const float LocalZ, const float Damage, const float SpillShare)
{
	if (not GetIsWallStanding(Section))
	{
		return 0.f;
	}
	const FRuinSectionRow& Row = M_Rows[Section];
	const float FootTop = FMath::Lerp(Row.BoundsMin.Z, Row.BoundsMax.Z, RuinSectionModelConstants::FootShare);
	const float Factor = Row.bOnGround && LocalZ < FootTop ? M_Rules.FootFactor : 1.f;
	float Taken = TakeHealth(Section, Damage * Factor);
	float ContactSum = 0.f;
	const int32 Count = FMath::Min(Row.Beside.Num(), Row.BesideArea.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		ContactSum += Row.BesideArea[Index];
	}
	for (int32 Index = 0; Index < Count && ContactSum > 0.f; ++Index)
	{
		Taken += TakeHealth(Row.Beside[Index], Damage * SpillShare * Row.BesideArea[Index] / ContactSum);
	}
	return Taken;
}

TArray<int32> FRuinSectionModel::GetBroken() const
{
	TArray<int32> Broken;
	for (int32 Section = 0; Section < M_States.Num(); ++Section)
	{
		if (GetIsWallStanding(Section) && M_States[Section].Health <= 0.f)
		{
			Broken.Add(Section);
		}
	}
	return Broken;
}

bool FRuinSectionModel::GetIsSquareCarried(const TSet<int32>& Below, const int32 Square)
{
	using namespace RuinSectionModelConstants;
	// The walls of two storeys are not exactly flush: a neighbouring square does as well.
	for (const int32 Row : {0, -SquaresPerRow, SquaresPerRow})
	{
		if (Below.Contains(Square + Row) || Below.Contains(Square + Row - 1) || Below.Contains(Square + Row + 1))
		{
			return true;
		}
	}
	return false;
}

FRuinSectionModel::FFooting FRuinSectionModel::GetFooting(const bool bWholeHouse) const
{
	FFooting Footing;
	Footing.SetNum(M_Rows.Num());
	const auto AddSquares = [this, &Footing](const int32 Section)
	{
		bool bAdded = false;
		for (const FIntPoint& Foot : M_Rows[Section].Feet)
		{
			const bool bCarried = Foot.Y == INDEX_NONE || (Footing.IsValidIndex(Foot.Y) && GetIsSquareCarried(Footing[Foot.Y], Foot.X));
			if (bCarried && not Footing[Section].Contains(Foot.X))
			{
				Footing[Section].Add(Foot.X);
				bAdded = true;
			}
		}
		return bAdded;
	};
	bool bChanged = true;
	while (bChanged)
	{
		bChanged = false;
		for (int32 Section = 0; Section < M_Rows.Num(); ++Section)
		{
			// What has fallen never gets a square, so nothing stands on it.
			const bool bCounts = not M_Rows[Section].GetIsHeap() && (bWholeHouse || M_States[Section].bStanding);
			bChanged |= bCounts && AddSquares(Section);
		}
	}
	return Footing;
}

float FRuinSectionModel::GetStandingLength(const int32 Section, const FFooting& Footing) const
{
	return static_cast<float>(Footing[Section].Num()) / FMath::Max(1, M_Rows[Section].Cells);
}

bool FRuinSectionModel::GetStandsFirm(const int32 Section, const FFooting& Now, const FFooting& Whole, float& OutHanging) const
{
	const FVector Size = M_Rows[Section].GetBounds().GetSize();
	const float Share = GetStandingLength(Section, Now);
	const float WholeShare = GetStandingLength(Section, Whole);
	OutHanging = static_cast<float>(FMath::Max(Size.X, Size.Y)) * (WholeShare - Share);
	const float Needed = FMath::Min(M_Rules.MinStandingShare, RuinSectionModelConstants::OwnShare * WholeShare);
	return Share > 0.f && Share >= Needed && OutHanging <= M_Rules.MaxOverhang;
}

TArray<int32> FRuinSectionModel::GetUnsupported() const
{
	TArray<int32> Loose;
	if (GetHasAllStanding())
	{
		return Loose;
	}
	const FFooting Now = GetFooting(false);
	const FFooting Whole = GetFooting(true);
	TArray<bool> Firm;
	Firm.SetNumZeroed(M_Rows.Num());
	TArray<float> Hanging;
	Hanging.SetNumZeroed(M_Rows.Num());
	for (int32 Section = 0; Section < M_Rows.Num(); ++Section)
	{
		Firm[Section] = GetIsWallStanding(Section) && GetStandsFirm(Section, Now, Whole, Hanging[Section]);
	}
	for (int32 Section = 0; Section < M_Rows.Num(); ++Section)
	{
		if (not GetIsWallStanding(Section) || Firm[Section])
		{
			continue;
		}
		const bool bHeldBeside = M_States[Section].Touching.ContainsByPredicate([&Firm](const int32 Other) { return Firm[Other]; });
		// A part that never had anything below it hangs on its neighbours by design.
		const bool bMayHang = Hanging[Section] <= M_Rules.MaxStub || Whole[Section].IsEmpty();
		if (not (bHeldBeside && bMayHang))
		{
			Loose.Add(Section);
		}
	}
	return Loose;
}

FVector FRuinSectionModel::GetOpenSide(const int32 Section) const
{
	using namespace RuinSectionModelConstants;
	if (not M_Rows.IsValidIndex(Section))
	{
		return FVector::ZeroVector;
	}
	const FFooting Now = GetFooting(false);
	FVector Standing = FVector::ZeroVector;
	FVector Open = FVector::ZeroVector;
	int32 OpenCount = 0;
	TSet<int32> Seen;
	for (const FIntPoint& Foot : M_Rows[Section].Feet)
	{
		bool bWasSeen = false;
		Seen.Add(Foot.X, &bWasSeen);
		if (bWasSeen)
		{
			continue;
		}
		const bool bStands = Now[Section].Contains(Foot.X);
		(bStands ? Standing : Open) += FVector(Foot.X / SquaresPerRow, Foot.X % SquaresPerRow, 0.);
		OpenCount += bStands ? 0 : 1;
	}
	const int32 StandingCount = Seen.Num() - OpenCount;
	return StandingCount > 0 && OpenCount > 0 ? (Open / OpenCount - Standing / StandingCount).GetSafeNormal() : FVector::ZeroVector;
}

void FRuinSectionModel::SetFallen(const int32 Section)
{
	if (not M_States.IsValidIndex(Section))
	{
		return;
	}
	M_States[Section].bStanding = false;
	M_States[Section].Health = 0.f;
	M_WearSection = M_WearSection == Section ? INDEX_NONE : M_WearSection;
}

bool FRuinSectionModel::GetIsCarryingWall(const int32 Section) const
{
	for (int32 Other = 0; Other < M_States.Num(); ++Other)
	{
		const bool bRestsOnIt = GetIsWallStanding(Other) && M_Rows[Other].Feet.ContainsByPredicate(
			[Section](const FIntPoint& Foot) { return Foot.Y == Section; });
		if (bRestsOnIt)
		{
			return true;
		}
	}
	return false;
}

int32 FRuinSectionModel::PeekForWear(const FVector& LocalPoint, const float Radius) const
{
	using namespace RuinSectionModelConstants;
	if (GetIsWallStanding(M_WearSection))
	{
		return M_WearSection;
	}
	int32 Best = INDEX_NONE;
	double BestScore = 0.;
	bool bBestInReach = false;
	for (int32 Section = 0; Section < M_States.Num(); ++Section)
	{
		if (not GetIsWallStanding(Section))
		{
			continue;
		}
		const FRuinSectionRow& Row = M_Rows[Section];
		const double Distance = FMath::Sqrt(Row.GetBounds().ComputeSquaredDistanceToPoint(LocalPoint));
		const bool bInReach = Radius <= 0.f || Distance <= Radius;
		const double Bonus = Row.Kind == ERuinSectionKind::Chimney ? ThinHeightBonus : 0.;
		// What still carries a wall goes last.
		const double Load = GetIsCarryingWall(Section) ? CarryingPenalty : 0.;
		const double Score = Row.BoundsMax.Z + Bonus - Load - Distance * HeightPerDistance;
		const bool bBetter = Best == INDEX_NONE || (bInReach && not bBestInReach) || (bInReach == bBestInReach && Score > BestScore);
		if (bBetter)
		{
			Best = Section;
			BestScore = Score;
			bBestInReach = bInReach;
		}
	}
	return Best;
}

int32 FRuinSectionModel::PickForWear(const FVector& LocalPoint, const float Radius)
{
	M_WearSection = PeekForWear(LocalPoint, Radius);
	return M_WearSection;
}
