// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldEnemyPersonality.h"

#include "Math/RandomStream.h"

namespace WorldEnemyPersonalityRulesPrivate
{
	// Keeps the personality pick apart from every other stream made from the campaign seed.
	constexpr int32 PersonalitySeedSalt = 0x50E250A1;
	constexpr int32 PieceTypeSeedSalt = 0x0D171510;

	/** 1 at the place itself, a half at HalfPullDistance, toward 0 far away. */
	float GetCloseness(const FVector2D& Location, const FVector2D& PullLocation, const float HalfPullDistance)
	{
		const float SafeHalfDistance = FMath::Max(1.f, HalfPullDistance);
		return SafeHalfDistance / (SafeHalfDistance + FVector2D::Distance(Location, PullLocation));
	}

	float GetClosenessToNearest(const FVector2D& Location, const TArray<FVector2D>& PullLocations,
	                            const float HalfPullDistance)
	{
		float BestCloseness = 0.f;
		for (const FVector2D& PullLocation : PullLocations)
		{
			BestCloseness = FMath::Max(BestCloseness, GetCloseness(Location, PullLocation, HalfPullDistance));
		}
		return BestCloseness;
	}

	float ScoreTarget(const FVector2D& Location, const FWorldEnemyTargetContext& Context,
	                  const FWorldEnemyPersonality& Personality)
	{
		const float HalfDistance = Context.HalfPullDistance;
		float Score = Personality.TargetWeightNearStrike
			* GetClosenessToNearest(Location, Context.StruckLocations, HalfDistance);
		if (Context.bHasPlayerHQ)
		{
			Score += Personality.TargetWeightNearPlayerHQ * GetCloseness(Location, Context.PlayerHQLocation, HalfDistance);
		}
		if (Context.bHasChainHead)
		{
			Score += Personality.TargetWeightNearChainHead * GetCloseness(Location, Context.ChainHeadLocation, HalfDistance);
		}
		if (Context.bHasEnemyHQ)
		{
			Score += Personality.TargetWeightNearEnemyHQ * GetCloseness(Location, Context.EnemyHQLocation, HalfDistance);
		}
		return Score;
	}

	/** Division types the commander may pick with their weights; the settings' types evenly when it names none. */
	void BuildTypeWeights(const TArray<EWorldFieldDivisions>& AvailableDivisionTypes,
	                      const FWorldEnemyPersonality& Personality, TArray<EWorldFieldDivisions>& OutTypes,
	                      TArray<float>& OutWeights)
	{
		for (const EWorldFieldDivisions DivisionType : AvailableDivisionTypes)
		{
			const float* const Weight = Personality.DivisionTypeWeights.Find(DivisionType);
			const bool bIsNamed = Weight != nullptr && *Weight > 0.f;
			if (bIsNamed || Personality.DivisionTypeWeights.Num() == 0)
			{
				OutTypes.Add(DivisionType);
				OutWeights.Add(bIsNamed ? *Weight : 1.f);
			}
		}

		// A commander whose every named type is unavailable still fights with what exists.
		if (OutTypes.Num() == 0)
		{
			OutTypes = AvailableDivisionTypes;
			OutWeights.Init(1.f, AvailableDivisionTypes.Num());
		}
	}

	int32 PickWeightedIndex(const TArray<float>& Weights, const FRandomStream& RandomStream)
	{
		float TotalWeight = 0.f;
		for (const float Weight : Weights)
		{
			TotalWeight += Weight;
		}

		float Roll = RandomStream.FRandRange(0.f, TotalWeight);
		for (int32 WeightIndex = 0; WeightIndex < Weights.Num(); ++WeightIndex)
		{
			Roll -= Weights[WeightIndex];
			if (Roll <= 0.f)
			{
				return WeightIndex;
			}
		}
		return Weights.Num() - 1;
	}
}

FWorldEnemyBudgetSplit WorldEnemyPersonalityRules::SplitBudget(const FWorldCampaignRuleNumbers& Numbers,
                                                               const float Alert,
                                                               const FWorldEnemyPersonality& Personality)
{
	const float MinShare = FMath::Clamp(Personality.MinReactionShare, 0.f, 1.f);
	const float MaxShare = FMath::Clamp(Personality.MaxReactionShare, MinShare, 1.f);
	const float ReactionShare = FMath::Clamp(FMath::Clamp(Alert, 0.f, 1.f) + Personality.ReactionShareBias,
	                                         MinShare, MaxShare);
	// The share takes the place of the alert, so the rounding is the campaign rule's own.
	return WorldCampaignRules::SplitEnemyBudget(Numbers, ReactionShare);
}

FWorldEnemyReactionPurchase WorldEnemyPersonalityRules::PlanPurchase(const int32 AvailablePoints,
                                                                    const int32 ConvoyCost, const int32 DivisionCost,
                                                                    const FWorldEnemyPersonality& Personality)
{
	const int32 SafePoints = FMath::Max(0, AvailablePoints);
	const int32 MaxPieces = FMath::Max(0, Personality.MaxPiecesPerTurn);
	if (SafePoints < Personality.SaveUpUntilPoints)
	{
		FWorldEnemyReactionPurchase NoPurchase;
		NoPurchase.PointsLeft = SafePoints;
		return NoPurchase;
	}

	const int32 MaxDivisions = FMath::Clamp(
		FMath::RoundToInt(MaxPieces * FMath::Clamp(Personality.DivisionShare, 0.f, 1.f)), 0, MaxPieces);
	// Divisions first within their share, as the plain enemy turn does; convoys take what is left.
	FWorldEnemyReactionPurchase Purchase = WorldEnemyTurnPlanning::PlanReactionPurchase(
		SafePoints, ConvoyCost, DivisionCost, MaxDivisions);
	const int32 ConvoysBoughtInDivisionPass = Purchase.ConvoyCount;
	const int32 SafeConvoyCost = FMath::Max(1, ConvoyCost);
	// PlanReactionPurchase may already have filled division slots with convoys; top up to the piece limit.
	const int32 FreePieceSlots = MaxPieces - Purchase.GetPieceCount();
	const int32 ExtraConvoys = FMath::Clamp(Purchase.PointsLeft / SafeConvoyCost, 0, FMath::Max(0, FreePieceSlots));
	Purchase.ConvoyCount = ConvoysBoughtInDivisionPass + ExtraConvoys;
	Purchase.PointsSpent += ExtraConvoys * SafeConvoyCost;
	Purchase.PointsLeft -= ExtraConvoys * SafeConvoyCost;
	return Purchase;
}

TArray<int32> WorldEnemyPersonalityRules::SelectTargetIndices(const FWorldEnemyTargetContext& Context,
                                                              const TArray<FWorldEnemyTurnPlace>& Candidates,
                                                              const FWorldEnemyPersonality& Personality)
{
	TArray<int32> SortedIndices;
	TArray<float> Scores;
	SortedIndices.Reserve(Candidates.Num());
	Scores.Reserve(Candidates.Num());
	for (int32 CandidateIndex = 0; CandidateIndex < Candidates.Num(); ++CandidateIndex)
	{
		SortedIndices.Add(CandidateIndex);
		Scores.Add(WorldEnemyPersonalityRulesPrivate::ScoreTarget(Candidates[CandidateIndex].Location, Context,
		                                                         Personality));
	}

	SortedIndices.Sort([&Scores, &Candidates](const int32 LeftIndex, const int32 RightIndex)
	{
		if (Scores[LeftIndex] != Scores[RightIndex])
		{
			return Scores[LeftIndex] > Scores[RightIndex];
		}
		return Candidates[LeftIndex].Key < Candidates[RightIndex].Key;
	});

	SortedIndices.SetNum(FMath::Min(SortedIndices.Num(), FMath::Max(1, Personality.MaxTargetsPerTurn)));
	return SortedIndices;
}

TArray<EWorldFieldDivisions> WorldEnemyPersonalityRules::PlanPieceTypes(
	const FWorldEnemyReactionPurchase& Purchase, const TArray<EWorldFieldDivisions>& AvailableDivisionTypes,
	const FWorldEnemyPersonality& Personality, const int32 TurnSeed)
{
	TArray<EWorldFieldDivisions> PickableTypes;
	TArray<float> Weights;
	WorldEnemyPersonalityRulesPrivate::BuildTypeWeights(AvailableDivisionTypes, Personality, PickableTypes, Weights);

	TArray<EWorldFieldDivisions> PieceTypes;
	const FRandomStream RandomStream(TurnSeed ^ WorldEnemyPersonalityRulesPrivate::PieceTypeSeedSalt);
	for (int32 DivisionIndex = 0; PickableTypes.Num() > 0 && DivisionIndex < Purchase.DivisionCount; ++DivisionIndex)
	{
		PieceTypes.Add(PickableTypes[WorldEnemyPersonalityRulesPrivate::PickWeightedIndex(Weights, RandomStream)]);
	}

	for (int32 ConvoyIndex = 0; ConvoyIndex < Purchase.ConvoyCount; ++ConvoyIndex)
	{
		PieceTypes.Add(EWorldFieldDivisions::SovietSupplyConvoy);
	}
	return PieceTypes;
}

int32 WorldEnemyPersonalityRules::GetSiegeDivisionCount(const int32 DivisionCount, const int32 PlayerBuildingCount,
                                                        const FWorldEnemyPersonality& Personality)
{
	if (DivisionCount <= 0 || PlayerBuildingCount <= 0)
	{
		return 0;
	}

	return FMath::Clamp(FMath::RoundToInt(DivisionCount * FMath::Clamp(Personality.SiegeShare, 0.f, 1.f)), 0,
	                    DivisionCount);
}

int32 WorldEnemyPersonalityRules::SelectPersonalityIndexForSeed(const int32 CampaignSeed,
                                                                const int32 PersonalityCount)
{
	if (PersonalityCount <= 0)
	{
		return INDEX_NONE;
	}

	const FRandomStream RandomStream(CampaignSeed ^ WorldEnemyPersonalityRulesPrivate::PersonalitySeedSalt);
	return RandomStream.RandRange(0, PersonalityCount - 1);
}
