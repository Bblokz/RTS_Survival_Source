// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchBankCut.h"

#include "Components/StaticMeshComponent.h"

namespace FieldTrenchBankCutPrivate
{
	// The foot of the widest bank (the German one) lies this far from the centreline.
	constexpr float BankReachCm = 425.0f;
	// Nearer to its own centreline than this a piece has its channel and bag wall, not its bank.
	constexpr float OwnTrenchHalfWidthCm = 100.0f;
	// Where a channel is looked at: along its centreline and just inside both its walls.
	constexpr float SampleSpacingCm = 25.0f;
	constexpr float ChannelSampleOffsetCm = 80.0f;
	// Two stretches of channel that touch and go the same way are one.
	constexpr float SamePointCm = 5.0f;
	constexpr float SameDirectionDot = 0.9995f;
	// No piece is longer, also a stretched one.
	constexpr float LongestPieceCm = 750.0f;
	// First of the four values of the first channel; team colours and flags use the ones before.
	constexpr int32 FirstPrimitiveDataIndex = 8;
	// A channel that is not used lies this far away.
	constexpr float NowhereCm = 100000.0f;
	const FName BankSlotName(TEXT("FieldTrench_Bank"));

	struct FArm
	{
		FFieldTrenchSegment Line;
		// The bank ends square at a port; at the middle of a piece it runs round to the other arms.
		bool bStartsAtPort = false;
	};

	struct FChannelInBank
	{
		FFieldTrenchSegment Line;
		int32 SamplesInBank = 0;
	};

	TArray<FArm> GetArms(const FFieldTrenchPiecePlacement& Piece)
	{
		TArray<FFieldTrenchSegment> Segments;
		FieldTrenchLayout::AppendCentreline(Piece, Segments);
		const TOptional<FFieldTrenchOpenPort> FirstPort = FieldTrenchLayout::GetPlacedPort(Piece, 0);
		TArray<FArm> Arms;
		for (const FFieldTrenchSegment& Segment : Segments)
		{
			// Straights and caps start at their first port, the arms of all others in the middle.
			Arms.Add({Segment, FirstPort.IsSet() && Segment.Start.Equals(FirstPort->Location, SamePointCm)});
		}
		return Arms;
	}

	bool GetIsInBank(const TArray<FArm>& Arms, const FVector2D& Point)
	{
		const FArm* NearestArm = nullptr;
		float NearestDistance = BankReachCm;
		for (const FArm& Arm : Arms)
		{
			const float Distance = Arm.Line.GetDistanceTo(Point);
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				NearestArm = &Arm;
			}
		}
		if (NearestArm == nullptr || NearestDistance < OwnTrenchHalfWidthCm)
		{
			return false;
		}
		const FVector2D Along = NearestArm->Line.End - NearestArm->Line.Start;
		const double PastStart = FVector2D::DotProduct(Point - NearestArm->Line.Start, Along);
		const bool bIsBeforeStart = NearestArm->bStartsAtPort && PastStart < 0.0;
		return not bIsBeforeStart && PastStart <= Along.SizeSquared();
	}

	int32 CountSamplesInBank(const TArray<FArm>& Arms, const FFieldTrenchSegment& Channel)
	{
		const FVector2D Along = Channel.End - Channel.Start;
		const float LengthCm = Along.Size();
		const FVector2D ChannelMiddle = (Channel.Start + Channel.End) * 0.5f;
		const float ReachCm = LengthCm * 0.5f + BankReachCm + ChannelSampleOffsetCm;
		if (not Arms.ContainsByPredicate([&ChannelMiddle, ReachCm](const FArm& Arm)
		{
			return Arm.Line.GetDistanceTo(ChannelMiddle) < ReachCm;
		}))
		{
			return 0;
		}
		const FVector2D Direction = Along.GetSafeNormal();
		const FVector2D Aside(-Direction.Y, Direction.X);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(LengthCm / SampleSpacingCm));
		int32 SamplesInBank = 0;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector2D Middle = Channel.Start + Along * (static_cast<float>(Step) / Steps);
			for (const float OffsetCm : {-ChannelSampleOffsetCm, 0.0f, ChannelSampleOffsetCm})
			{
				SamplesInBank += GetIsInBank(Arms, Middle + Aside * OffsetCm) ? 1 : 0;
			}
		}
		return SamplesInBank;
	}

	// Adds the stretch to the one it continues; the cut material has room for only a few.
	bool TryContinueChannel(const FFieldTrenchSegment& Next, FFieldTrenchSegment& InOutChannel)
	{
		const FVector2D Direction = (InOutChannel.End - InOutChannel.Start).GetSafeNormal();
		const FVector2D NextDirection = (Next.End - Next.Start).GetSafeNormal();
		const double Dot = FVector2D::DotProduct(Direction, NextDirection);
		if (FMath::Abs(Dot) < SameDirectionDot)
		{
			return false;
		}
		const FFieldTrenchSegment SameWay = Dot > 0.0 ? Next : FFieldTrenchSegment{Next.End, Next.Start};
		if (SameWay.Start.Equals(InOutChannel.End, SamePointCm))
		{
			InOutChannel.End = SameWay.End;
			return true;
		}
		if (SameWay.End.Equals(InOutChannel.Start, SamePointCm))
		{
			InOutChannel.Start = SameWay.Start;
			return true;
		}
		return false;
	}

	void AddChannel(const FChannelInBank& Channel, TArray<FChannelInBank>& InOutChannels)
	{
		for (FChannelInBank& Known : InOutChannels)
		{
			if (TryContinueChannel(Channel.Line, Known.Line))
			{
				Known.SamplesInBank += Channel.SamplesInBank;
				return;
			}
		}
		InOutChannels.Add(Channel);
	}
}

bool FieldTrenchBankCut::GetIsNear(const FFieldTrenchPiecePlacement& First, const FFieldTrenchPiecePlacement& Second)
{
	using namespace FieldTrenchBankCutPrivate;
	return FVector2D::Distance(FVector2D(First.Location), FVector2D(Second.Location)) <
		2.0f * LongestPieceCm + BankReachCm;
}

TArray<FFieldTrenchSegment> FieldTrenchBankCut::FindChannelsInBank(
	const FFieldTrenchPiecePlacement& Piece,
	const TArray<FFieldTrenchPiecePlacement>& OtherPieces)
{
	using namespace FieldTrenchBankCutPrivate;
	const TArray<FArm> Arms = GetArms(Piece);
	TArray<FChannelInBank> Channels;
	for (const FFieldTrenchPiecePlacement& OtherPiece : OtherPieces)
	{
		if (not GetIsNear(Piece, OtherPiece))
		{
			continue;
		}
		TArray<FFieldTrenchSegment> OtherSegments;
		FieldTrenchLayout::AppendCentreline(OtherPiece, OtherSegments);
		for (const FFieldTrenchSegment& OtherSegment : OtherSegments)
		{
			const int32 SamplesInBank = CountSamplesInBank(Arms, OtherSegment);
			if (SamplesInBank > 0)
			{
				AddChannel({OtherSegment, SamplesInBank}, Channels);
			}
		}
	}
	Channels.StableSort([](const FChannelInBank& First, const FChannelInBank& Second)
	{
		return First.SamplesInBank > Second.SamplesInBank;
	});
	TArray<FFieldTrenchSegment> Lines;
	for (int32 ChannelIndex = 0; ChannelIndex < FMath::Min(Channels.Num(), MaximumChannels); ++ChannelIndex)
	{
		Lines.Add(Channels[ChannelIndex].Line);
	}
	return Lines;
}

int32 FieldTrenchBankCut::GetBankSlot(const UStaticMeshComponent& PieceComponent)
{
	return PieceComponent.GetMaterialIndex(FieldTrenchBankCutPrivate::BankSlotName);
}

void FieldTrenchBankCut::SetChannels(
	UStaticMeshComponent& PieceComponent,
	const TArray<FFieldTrenchSegment>& Channels)
{
	using namespace FieldTrenchBankCutPrivate;
	// From the piece, so the values stay small and exact however far from the middle of the map it lies.
	const FVector2D Origin(PieceComponent.GetComponentLocation());
	const FVector2D Nowhere(NowhereCm, NowhereCm);
	for (int32 ChannelIndex = 0; ChannelIndex < MaximumChannels; ++ChannelIndex)
	{
		const bool bIsUsed = Channels.IsValidIndex(ChannelIndex);
		const FVector2D Start = bIsUsed ? Channels[ChannelIndex].Start - Origin : Nowhere;
		const FVector2D End = bIsUsed ? Channels[ChannelIndex].End - Origin : Nowhere;
		constexpr int32 ValuesPerChannel = 4;
		PieceComponent.SetCustomPrimitiveDataVector4(FirstPrimitiveDataIndex + ChannelIndex * ValuesPerChannel,
		                                             FVector4(Start.X, Start.Y, End.X, End.Y));
	}
}
