// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchClosing.h"

namespace FieldTrenchClosingPrivate
{
	// Arc radius of the bends.
	constexpr float TurnRadiusCm = 250.0f;
	constexpr float TurnStepDegrees = 15.0f;
	// The first turn is tried up to half a circle to either side.
	constexpr int32 MaximumTurnSteps = 12;
	constexpr float HalfCircleDegrees = 180.0f;
	constexpr float RightAngleDegrees = 90.0f;
	// The most two seams may be out of line; the trench takes ports as joined up to 5 degrees.
	constexpr float MaximumKinkDegrees = 3.5f;
	// The shortest straight there is, pressed together as far as looks good.
	constexpr float MinimumStraightCm = 44.0f;
	// What a host allows on top: a guest planned with ports rounded to whole centimetres.
	constexpr float SlackKinkDegrees = 0.75f;
	constexpr float SlackStraightCm = 2.0f;
	// Two straights this close to parallel cannot make up a gap to the side.
	constexpr float MinimumStraightsCross = 0.05f;
	// The centreline is compared with the drag at points this far apart.
	constexpr float SampleSpacingCm = 50.0f;
	// The trench keeps in front of a port it is joined to, within this distance of it.
	constexpr float KeepInFrontCm = 400.0f;
	constexpr float InFrontToleranceCm = 5.0f;
	// Parts of the trench that are not next to each other keep this far apart, or their walls run into each other.
	constexpr float MinimumOwnDistanceCm = 300.0f;
	constexpr float NeighbourAlongCm = 800.0f;
	// The closing part leaves the drag no further than this; the player would not recognise it.
	constexpr float MaximumDeviationCm = 400.0f;
	// It turns no more than this on top of what it must, or it would be a loop.
	constexpr float MaximumExtraTurnDegrees = 180.0f;
	// Once a closing is found, the drag is not followed for less than this much shorter.
	constexpr float MaximumLayBackCm = 2000.0f;
	// What makes one closing better than another, in centimetres of trench.
	constexpr float CostPerTurnDegree = 2.0f;
	// The round bends are taken wherever they fit without going far out of the way.
	constexpr float CostPerTightTurn = 150.0f;
	constexpr float CostPerDeviationCm = 3.0f;
	constexpr float CostPerKinkDegree = 30.0f;

	// A turn or a straight; the other one is zero.
	struct FStep
	{
		float TurnDegrees = 0.0f;
		float StraightCm = 0.0f;
		bool bIsTight = false;
	};

	// Which turns of a closing are made with the tight bend.
	struct FTightTurns
	{
		bool bIsFirst = false;
		bool bIsSecond = false;
	};

	struct FClosing
	{
		TArray<FStep, TInlineAllocator<4>> Steps;
		// How far each seam is out of line: before every step, and at the end port.
		TArray<float, TInlineAllocator<5>> KinkDegrees;
	};

	// Where the closing part may start: after some pieces of the trench along the drag.
	struct FOpenEnd
	{
		FFieldTrenchOpenPort Port;
		int32 PieceCount = 0;
		float LengthCm = 0.0f;
	};

	struct FLimits
	{
		float KinkDegrees = MaximumKinkDegrees;
		float StraightCm = MinimumStraightCm;
	};

	enum class EStepKind : uint8
	{
		FirstTurn,
		SecondTurn,
		Straight
	};

	using FPattern = TArray<EStepKind, TInlineAllocator<4>>;
	using FClosingVisitor = TFunctionRef<void(const FClosing&)>;

	FVector2D GetDirection(const float YawDegrees)
	{
		const double YawRadians = FMath::DegreesToRadians(static_cast<double>(YawDegrees));
		return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	}

	// How far a turn that starts along this yaw moves the trench.
	FVector2D GetTurnOffset(const float StartYaw, const float TurnDegrees)
	{
		const FVector2D Forward = GetDirection(StartYaw);
		const FVector2D ToLargerYaw(-Forward.Y, Forward.X);
		const double Radians = FMath::DegreesToRadians(FMath::Abs(static_cast<double>(TurnDegrees)));
		return Forward * TurnRadiusCm * FMath::Sin(Radians) +
			ToLargerYaw * (TurnDegrees > 0.0f ? 1.0 : -1.0) * TurnRadiusCm * (1.0 - FMath::Cos(Radians));
	}

	// The tight bend is two short legs with a corner between them.
	FVector2D GetTightTurnOffset(const float StartYaw, const float TurnDegrees)
	{
		return (GetDirection(StartYaw) + GetDirection(StartYaw + TurnDegrees)) * FieldTrenchLayout::TightBendLegCm;
	}

	FVector2D GetTurnOffset(const float StartYaw, const float TurnDegrees, const bool bIsTight)
	{
		return bIsTight ? GetTightTurnOffset(StartYaw, TurnDegrees) : GetTurnOffset(StartYaw, TurnDegrees);
	}

	float GetTurnLengthCm(const float TurnDegrees, const bool bIsTight)
	{
		return bIsTight
			? 2.0f * FieldTrenchLayout::TightBendLegCm
			: TurnRadiusCm * FMath::DegreesToRadians(FMath::Abs(TurnDegrees));
	}

	float GetLengthCm(const FClosing& Closing)
	{
		float LengthCm = 0.0f;
		for (const FStep& Step : Closing.Steps)
		{
			LengthCm += Step.StraightCm + GetTurnLengthCm(Step.TurnDegrees, Step.bIsTight);
		}
		return LengthCm;
	}

	int32 CountTightTurns(const FClosing& Closing)
	{
		int32 Count = 0;
		for (const FStep& Step : Closing.Steps)
		{
			Count += Step.bIsTight ? 1 : 0;
		}
		return Count;
	}

	float GetTotalTurnDegrees(const FClosing& Closing)
	{
		float TurnDegrees = 0.0f;
		for (const FStep& Step : Closing.Steps)
		{
			TurnDegrees += FMath::Abs(Step.TurnDegrees);
		}
		return TurnDegrees;
	}

	float GetLargestKinkDegrees(const FClosing& Closing)
	{
		float LargestKink = 0.0f;
		for (const float Kink : Closing.KinkDegrees)
		{
			LargestKink = FMath::Max(LargestKink, FMath::Abs(Kink));
		}
		return LargestKink;
	}

	// Adds the centreline of a step to the samples and moves the open port to its end.
	void WalkStep(const FStep& Step, FFieldTrenchOpenPort& InOutPort, TArray<FVector2D>& InOutSamples)
	{
		if (Step.bIsTight)
		{
			InOutSamples.Add(InOutPort.Location + GetDirection(InOutPort.Yaw) * FieldTrenchLayout::TightBendLegCm);
			InOutPort.Location += GetTightTurnOffset(InOutPort.Yaw, Step.TurnDegrees);
			InOutPort.Yaw = FRotator::NormalizeAxis(InOutPort.Yaw + Step.TurnDegrees);
			InOutSamples.Add(InOutPort.Location);
			return;
		}
		const float LengthCm = Step.StraightCm + GetTurnLengthCm(Step.TurnDegrees, Step.bIsTight);
		const int32 SampleCount = FMath::Max(1, FMath::CeilToInt32(LengthCm / SampleSpacingCm));
		const FFieldTrenchOpenPort Start = InOutPort;
		for (int32 SampleIndex = 1; SampleIndex <= SampleCount; ++SampleIndex)
		{
			const float Part = static_cast<float>(SampleIndex) / SampleCount;
			InOutPort.Location = Start.Location + GetDirection(Start.Yaw) * Step.StraightCm * Part +
				GetTurnOffset(Start.Yaw, Step.TurnDegrees * Part);
			InOutSamples.Add(InOutPort.Location);
		}
		InOutPort.Yaw = FRotator::NormalizeAxis(Start.Yaw + Step.TurnDegrees);
	}

	TArray<FVector2D> SampleClosing(const FFieldTrenchOpenPort& From, const FClosing& Closing)
	{
		TArray<FVector2D> Samples = {From.Location};
		FFieldTrenchOpenPort Port = From;
		for (int32 StepIndex = 0; StepIndex < Closing.Steps.Num(); ++StepIndex)
		{
			Port.Yaw += Closing.KinkDegrees[StepIndex];
			WalkStep(Closing.Steps[StepIndex], Port, Samples);
		}
		return Samples;
	}

	// A turn from the open end, one straight and a turn onto the end port; the seams of the straight take what is left.
	void VisitChord(const FFieldTrenchOpenPort& From, const FFieldTrenchOpenPort& Arrival, const float FirstTurn,
	                const float SecondTurn, const FTightTurns& Tight, const FLimits& Limits, const FClosingVisitor Visit)
	{
		const FVector2D ChordStart = From.Location + GetTurnOffset(From.Yaw, FirstTurn, Tight.bIsFirst);
		const FVector2D ChordEnd = Arrival.Location -
			GetTurnOffset(Arrival.Yaw - SecondTurn, SecondTurn, Tight.bIsSecond);
		const FVector2D Chord = ChordEnd - ChordStart;
		const float ChordYaw = FMath::RadiansToDegrees(FMath::Atan2(Chord.Y, Chord.X));
		const float KinkBefore = FRotator::NormalizeAxis(ChordYaw - From.Yaw - FirstTurn);
		const float KinkAfter = FRotator::NormalizeAxis(Arrival.Yaw - SecondTurn - ChordYaw);
		if (Chord.Size() < Limits.StraightCm || FMath::Abs(KinkBefore) > Limits.KinkDegrees ||
			FMath::Abs(KinkAfter) > Limits.KinkDegrees)
		{
			return;
		}
		FClosing Closing;
		if (FirstTurn != 0.0f)
		{
			Closing.Steps.Add({FirstTurn, 0.0f, Tight.bIsFirst});
			Closing.KinkDegrees.Add(0.0f);
		}
		Closing.Steps.Add({0.0f, static_cast<float>(Chord.Size())});
		Closing.KinkDegrees.Add(KinkBefore);
		Closing.KinkDegrees.Add(KinkAfter);
		if (SecondTurn != 0.0f)
		{
			Closing.Steps.Add({SecondTurn, 0.0f, Tight.bIsSecond});
			Closing.KinkDegrees.Add(0.0f);
		}
		Visit(Closing);
	}

	// Two straights between the turns, with exactly the lengths that end on the port; every seam takes the same kink.
	void VisitTwoStraights(const FFieldTrenchOpenPort& From, const FFieldTrenchOpenPort& Arrival, const FPattern& Pattern,
	                       const float FirstTurn, const float SecondTurn, const FTightTurns& Tight,
	                       const FLimits& Limits, const FClosingVisitor Visit)
	{
		const float LeftOver = FRotator::NormalizeAxis(Arrival.Yaw - From.Yaw - FirstTurn - SecondTurn);
		const float Kink = LeftOver / (Pattern.Num() + 1);
		FClosing Closing;
		Closing.KinkDegrees.Init(Kink, Pattern.Num() + 1);
		FVector2D ToMakeUp = Arrival.Location - From.Location;
		TArray<FVector2D, TInlineAllocator<2>> Directions;
		TArray<int32, TInlineAllocator<2>> StraightSteps;
		float Yaw = From.Yaw;
		for (const EStepKind Kind : Pattern)
		{
			Yaw += Kink;
			FStep& Step = Closing.Steps.AddDefaulted_GetRef();
			if (Kind == EStepKind::Straight)
			{
				Directions.Add(GetDirection(Yaw));
				StraightSteps.Add(Closing.Steps.Num() - 1);
				continue;
			}
			Step.TurnDegrees = Kind == EStepKind::FirstTurn ? FirstTurn : SecondTurn;
			Step.bIsTight = Kind == EStepKind::FirstTurn ? Tight.bIsFirst : Tight.bIsSecond;
			ToMakeUp -= GetTurnOffset(Yaw, Step.TurnDegrees, Step.bIsTight);
			Yaw += Step.TurnDegrees;
		}
		const double Cross = FVector2D::CrossProduct(Directions[0], Directions[1]);
		if (FMath::Abs(Cross) < MinimumStraightsCross)
		{
			return;
		}
		const float FirstLength = FVector2D::CrossProduct(ToMakeUp, Directions[1]) / Cross;
		const float SecondLength = FVector2D::CrossProduct(Directions[0], ToMakeUp) / Cross;
		if (FirstLength < Limits.StraightCm || SecondLength < Limits.StraightCm)
		{
			return;
		}
		Closing.Steps[StraightSteps[0]].StraightCm = FirstLength;
		Closing.Steps[StraightSteps[1]].StraightCm = SecondLength;
		Visit(Closing);
	}

	const TArray<FPattern>& GetPatterns(const bool bHasSecondTurn)
	{
		using enum EStepKind;
		static const TArray<FPattern> OneTurn = {FPattern{Straight, FirstTurn, Straight}};
		static const TArray<FPattern> TwoTurns = {
			FPattern{FirstTurn, Straight, SecondTurn, Straight},
			FPattern{Straight, FirstTurn, Straight, SecondTurn},
			FPattern{Straight, FirstTurn, SecondTurn, Straight}
		};
		return bHasSecondTurn ? TwoTurns : OneTurn;
	}

	void VisitTurns(const FFieldTrenchOpenPort& From, const FFieldTrenchOpenPort& Arrival, const float FirstTurn,
	                const float SecondTurn, const FTightTurns& Tight, const FLimits& Limits, const FClosingVisitor Visit)
	{
		VisitChord(From, Arrival, FirstTurn, SecondTurn, Tight, Limits, Visit);
		if (FirstTurn == 0.0f)
		{
			// The straights would lie on one line, or the second turn is the first turn of another round.
			return;
		}
		for (const FPattern& Pattern : GetPatterns(SecondTurn != 0.0f))
		{
			VisitTwoStraights(From, Arrival, Pattern, FirstTurn, SecondTurn, Tight, Limits, Visit);
		}
	}

	// Which turns may be tight. Only a shift to the side, one turn and the same turn back, is ever that short of room;
	// everywhere else the round bends look better.
	TArray<FTightTurns, TInlineAllocator<4>> GetTightTurns(const float FirstTurn, const float SecondTurn)
	{
		constexpr float TightTurnDegrees = 45.0f;
		TArray<FTightTurns, TInlineAllocator<4>> Choices = {FTightTurns()};
		if (FirstTurn == -SecondTurn && FMath::Abs(FirstTurn) == TightTurnDegrees)
		{
			Choices.Append({FTightTurns{true, true}, FTightTurns{true, false}, FTightTurns{false, true}});
		}
		return Choices;
	}

	// Every way to get from the open end onto the end port with at most two turns.
	void VisitClosings(const FFieldTrenchOpenPort& From, const FFieldTrenchOpenPort& Arrival, const FLimits& Limits,
	                   const FClosingVisitor Visit)
	{
		for (int32 TurnSteps = -MaximumTurnSteps; TurnSteps <= MaximumTurnSteps; ++TurnSteps)
		{
			const float FirstTurn = TurnSteps * TurnStepDegrees;
			const float WantedSecondTurn = FRotator::NormalizeAxis(Arrival.Yaw - From.Yaw - FirstTurn);
			const float SecondTurn = FMath::RoundToInt32(WantedSecondTurn / TurnStepDegrees) * TurnStepDegrees;
			for (const FTightTurns& Tight : GetTightTurns(FirstTurn, SecondTurn))
			{
				VisitTurns(From, Arrival, FirstTurn, SecondTurn, Tight, Limits, Visit);
			}
		}
	}

	// Whether the trench runs back past a port it is joined to, into what the port belongs to.
	bool GetRunsBehind(const TArray<FVector2D>& Samples, const int32 FirstSample, const FFieldTrenchOpenPort& Port)
	{
		const FVector2D Out = GetDirection(Port.Yaw);
		for (int32 SampleIndex = FirstSample; SampleIndex < Samples.Num(); ++SampleIndex)
		{
			const FVector2D FromPort = Samples[SampleIndex] - Port.Location;
			if (FromPort.Size() < KeepInFrontCm && FVector2D::DotProduct(FromPort, Out) < -InFrontToleranceCm)
			{
				return true;
			}
		}
		return false;
	}

	float GetDistanceToPath(const FVector2D& Point, const TArray<FVector2D>& Path)
	{
		double NearestSquared = FVector2D::DistSquared(Point, Path[0]);
		for (int32 PathIndex = 1; PathIndex < Path.Num(); ++PathIndex)
		{
			const FVector2D OnPath = FMath::ClosestPointOnSegment2D(Point, Path[PathIndex - 1], Path[PathIndex]);
			NearestSquared = FMath::Min(NearestSquared, FVector2D::DistSquared(Point, OnPath));
		}
		return FMath::Sqrt(NearestSquared);
	}

	float GetDeviationCm(const TArray<FVector2D>& Samples, const TArray<FVector2D>& Path)
	{
		float DeviationCm = 0.0f;
		for (const FVector2D& Sample : Samples)
		{
			DeviationCm = FMath::Max(DeviationCm, GetDistanceToPath(Sample, Path));
		}
		return DeviationCm;
	}

	bool GetIsNearEarlierPart(const TArray<FVector2D>& Line, const TArray<float>& AlongCm, const int32 PointIndex)
	{
		for (int32 EarlierIndex = 0; EarlierIndex < PointIndex; ++EarlierIndex)
		{
			if (AlongCm[PointIndex] - AlongCm[EarlierIndex] <= NeighbourAlongCm)
			{
				return false;
			}
			if (FVector2D::Distance(Line[PointIndex], Line[EarlierIndex]) < MinimumOwnDistanceCm)
			{
				return true;
			}
		}
		return false;
	}

	// Whether the closing part runs into the trench before it, or into itself.
	bool GetCrossesItself(const TArray<FVector2D>& Before, const TArray<FVector2D>& Closing)
	{
		TArray<FVector2D> Line = Before;
		Line.Append(Closing);
		TArray<float> AlongCm = {0.0f};
		for (int32 PointIndex = 1; PointIndex < Line.Num(); ++PointIndex)
		{
			AlongCm.Add(AlongCm.Last() + FVector2D::Distance(Line[PointIndex - 1], Line[PointIndex]));
		}
		for (int32 PointIndex = Before.Num(); PointIndex < Line.Num(); ++PointIndex)
		{
			if (GetIsNearEarlierPart(Line, AlongCm, PointIndex))
			{
				return true;
			}
		}
		return false;
	}

	/** Looks for the closing that costs least, over every place the trench along the drag could be left. */
	class FClosingSearch
	{
	public:
		FClosingSearch(const TArray<FVector2D>& InDragPath, const float InMaximumLengthCm,
		               const FFieldTrenchPlanOptions& Options)
			: M_DragPath(InDragPath)
			, M_MaximumLengthCm(InMaximumLengthCm)
			, M_StartPort(Options.StartPort.GetValue())
			, M_EndPort(Options.EndPort.GetValue())
			, M_Arrival(FieldTrenchLayout::GetReversedPort(Options.EndPort.GetValue()))
		{
			if (Options.bAllowsRoundedPorts)
			{
				M_Limits.KinkDegrees += SlackKinkDegrees;
				M_Limits.StraightCm -= SlackStraightCm;
			}
		}

		// Finds the best closing after the pieces laid along the drag.
		bool TrySearch(const TArray<FFieldTrenchPiecePlacement>& Pieces)
		{
			WalkPieces(Pieces);
			for (int32 EndIndex = M_OpenEnds.Num() - 1; EndIndex >= 0; --EndIndex)
			{
				const bool bIsFarBack = M_OpenEnds.Last().LengthCm - M_OpenEnds[EndIndex].LengthCm > MaximumLayBackCm;
				if (bIsFarBack && M_BestEndIndex != INDEX_NONE)
				{
					break;
				}
				VisitClosings(M_OpenEnds[EndIndex].Port, M_Arrival, M_Limits, [this, EndIndex](const FClosing& Closing)
				{
					Consider(EndIndex, Closing);
				});
			}
			return M_BestEndIndex != INDEX_NONE;
		}

		const FOpenEnd& GetBestOpenEnd() const { return M_OpenEnds[M_BestEndIndex]; }
		const FClosing& GetBestClosing() const { return M_BestClosing; }

	private:
		const TArray<FVector2D>& M_DragPath;
		const float M_MaximumLengthCm;
		const FFieldTrenchOpenPort M_StartPort;
		const FFieldTrenchOpenPort M_EndPort;
		// How the last piece leaves the trench: on the end port, facing into it.
		const FFieldTrenchOpenPort M_Arrival;
		FLimits M_Limits;

		TArray<FOpenEnd> M_OpenEnds;
		// The centreline up to each open end.
		TArray<TArray<FVector2D>> M_SamplesBefore;

		int32 M_BestEndIndex = INDEX_NONE;
		FClosing M_BestClosing;
		float M_BestCost = TNumericLimits<float>::Max();

		// Lists the open ends along the pieces, up to where they run into what the end port belongs to.
		void WalkPieces(const TArray<FFieldTrenchPiecePlacement>& Pieces)
		{
			FOpenEnd OpenEnd;
			OpenEnd.Port = M_StartPort;
			TArray<FVector2D> Samples = {M_StartPort.Location};
			M_OpenEnds.Add(OpenEnd);
			M_SamplesBefore.Add(Samples);
			for (const FFieldTrenchPiecePlacement& Piece : Pieces)
			{
				const int32 FirstNewSample = Samples.Num();
				WalkPiece(Piece, OpenEnd.Port, Samples);
				if (GetRunsBehind(Samples, FirstNewSample, M_EndPort))
				{
					return;
				}
				++OpenEnd.PieceCount;
				OpenEnd.LengthCm += Piece.LengthCm;
				M_OpenEnds.Add(OpenEnd);
				M_SamplesBefore.Add(Samples);
			}
		}

		static void WalkPiece(const FFieldTrenchPiecePlacement& Piece, FFieldTrenchOpenPort& InOutPort,
		                      TArray<FVector2D>& InOutSamples)
		{
			const TOptional<FFieldTrenchOpenPort> FirstPort = FieldTrenchLayout::GetPlacedPort(Piece, 0);
			const TOptional<FFieldTrenchOpenPort> SecondPort = FieldTrenchLayout::GetPlacedPort(Piece, 1);
			if (not FirstPort.IsSet() || not SecondPort.IsSet())
			{
				return;
			}
			const bool bEntersFirst = FVector2D::DistSquared(FirstPort->Location, InOutPort.Location) <=
				FVector2D::DistSquared(SecondPort->Location, InOutPort.Location);
			const FFieldTrenchOpenPort Exit = bEntersFirst ? SecondPort.GetValue() : FirstPort.GetValue();
			FStep Step;
			Step.TurnDegrees = FRotator::NormalizeAxis(Exit.Yaw - InOutPort.Yaw);
			Step.StraightCm = FMath::IsNearlyZero(Step.TurnDegrees, 0.1f) ? Piece.LengthCm : 0.0f;
			// The zigzag corner is a little sharper than this arc, which is near enough to compare with the drag.
			WalkStep(Step, InOutPort, InOutSamples);
			InOutPort = Exit;
			InOutSamples.Last() = Exit.Location;
		}

		void Consider(const int32 EndIndex, const FClosing& Closing)
		{
			const FOpenEnd& OpenEnd = M_OpenEnds[EndIndex];
			const float LengthCm = OpenEnd.LengthCm + GetLengthCm(Closing);
			const float TurnDegrees = GetTotalTurnDegrees(Closing);
			const float NeededTurnDegrees = FMath::Abs(FRotator::NormalizeAxis(M_Arrival.Yaw - OpenEnd.Port.Yaw));
			float Cost = LengthCm + TurnDegrees * CostPerTurnDegree +
				GetLargestKinkDegrees(Closing) * CostPerKinkDegree + CountTightTurns(Closing) * CostPerTightTurn;
			if (LengthCm > M_MaximumLengthCm || TurnDegrees - NeededTurnDegrees > MaximumExtraTurnDegrees ||
				Cost >= M_BestCost)
			{
				return;
			}
			const TArray<FVector2D> Samples = SampleClosing(OpenEnd.Port, Closing);
			if (GetRunsBehind(Samples, 0, M_StartPort) || GetRunsBehind(Samples, 0, M_EndPort))
			{
				return;
			}
			const float DeviationCm = GetDeviationCm(Samples, M_DragPath);
			Cost += DeviationCm * CostPerDeviationCm;
			if (DeviationCm > MaximumDeviationCm || Cost >= M_BestCost ||
				GetCrossesItself(M_SamplesBefore[EndIndex], Samples))
			{
				return;
			}
			M_BestCost = Cost;
			M_BestEndIndex = EndIndex;
			M_BestClosing = Closing;
		}
	};

	EFieldTrenchPiece GetLargestBendWithin(const float DegreesLeft)
	{
		constexpr float LargestBendDegrees = 45.0f;
		constexpr float MiddleBendDegrees = 30.0f;
		if (DegreesLeft >= LargestBendDegrees)
		{
			return EFieldTrenchPiece::Bend_45;
		}
		return DegreesLeft >= MiddleBendDegrees ? EFieldTrenchPiece::Bend_30 : EFieldTrenchPiece::Bend_15;
	}

	void AppendTurn(const float TurnDegrees, FFieldTrenchOpenPort& InOutPort, TArray<FFieldTrenchPiecePlacement>& OutPieces)
	{
		// Entered from its first port a bend turns to a smaller yaw; from its second port to a larger one.
		const int32 EntryPortIndex = TurnDegrees < 0.0f ? 0 : 1;
		int32 TurnStepsLeft = FMath::RoundToInt32(FMath::Abs(TurnDegrees) / TurnStepDegrees);
		while (TurnStepsLeft > 0)
		{
			const EFieldTrenchPiece Bend = GetLargestBendWithin(TurnStepsLeft * TurnStepDegrees);
			const float BendDegrees = FMath::Abs(FieldTrenchLayout::GetPieceDefinition(Bend).Ports[1].Yaw);
			FieldTrenchLayout::PlacePieceOnPort(Bend, EntryPortIndex, InOutPort, OutPieces.AddDefaulted_GetRef(), InOutPort);
			TurnStepsLeft -= FMath::RoundToInt32(BendDegrees / TurnStepDegrees);
		}
	}

	void AppendClosing(const FFieldTrenchOpenPort& From, const FClosing& Closing, const float LongestStraightCm,
	                   TArray<FFieldTrenchPiecePlacement>& OutPieces)
	{
		FFieldTrenchOpenPort Port = From;
		for (int32 StepIndex = 0; StepIndex < Closing.Steps.Num(); ++StepIndex)
		{
			const FStep& Step = Closing.Steps[StepIndex];
			Port.Yaw = FRotator::NormalizeAxis(Port.Yaw + Closing.KinkDegrees[StepIndex]);
			if (Step.StraightCm > 0.0f)
			{
				FieldTrenchLayout::AppendStraights(Port, Step.StraightCm, LongestStraightCm, OutPieces.Num(), OutPieces);
				Port.Location += GetDirection(Port.Yaw) * Step.StraightCm;
				continue;
			}
			if (Step.bIsTight)
			{
				const int32 EntryPortIndex = Step.TurnDegrees < 0.0f ? 0 : 1;
				FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::Bend_45_Tight, EntryPortIndex, Port,
				                                    OutPieces.AddDefaulted_GetRef(), Port);
				continue;
			}
			AppendTurn(Step.TurnDegrees, Port, OutPieces);
		}
	}
}

TArray<FFieldTrenchPiecePlacement> FieldTrenchClosing::PlanBetweenPorts(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const FFieldTrenchPlanOptions& Options)
{
	using namespace FieldTrenchClosingPrivate;
	if (DragPath.IsEmpty() || not Options.StartPort.IsSet() || not Options.EndPort.IsSet())
	{
		return {};
	}
	FFieldTrenchPlanOptions AlongDragOptions = Options;
	AlongDragOptions.EndPort.Reset();
	AlongDragOptions.bAddEndCap = false;
	TArray<FFieldTrenchPiecePlacement> Pieces = FieldTrenchLayout::PlanAlongPath(
		DragPath, MaximumLengthCm, AlongDragOptions);
	FClosingSearch Search(DragPath, MaximumLengthCm, Options);
	if (not Search.TrySearch(Pieces))
	{
		return {};
	}
	const FOpenEnd& OpenEnd = Search.GetBestOpenEnd();
	Pieces.SetNum(OpenEnd.PieceCount);
	AppendClosing(OpenEnd.Port, Search.GetBestClosing(), Options.MaximumStraightLengthCm, Pieces);
	return Pieces;
}
