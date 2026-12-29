// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsBody.h"

#include "PDLegRig.h"
#include "PDLegsTuning.h"

namespace PDLegsBodyPrivate
{
	// What a load high on the back does to the walk.
	constexpr double LoadSways = 0.9;
	constexpr double LoadSlows = 0.3;
	constexpr double LoadDegrees = 7.0;
	constexpr double LoadFollows = 0.8;
	constexpr double LoadHalfSpeed = 0.12;
	constexpr double LoadHalfAcceleration = 260.0;
	constexpr double LoadHeldByBrace = 0.75;
	constexpr double LoadFrequency = 0.8;
	constexpr double LoadDamping = 0.35;
	// How far a throw presses the body down, as a share of the legs.
	constexpr double PressDepth = 0.042;

	constexpr double CentimetresPerMetre = 100.0;
	// Of a creature with legs of one metre; big ones move slower.
	constexpr double SpringFrequency = 4.6;
	constexpr double PlaceDamping = 0.75;
	constexpr double TurnDamping = 0.7;
	constexpr double KickFrequencyFactor = 1.15;
	constexpr double KickDamping = 0.42;
	// A kick reaches about this share of (start speed / swing rate) before it turns back.
	constexpr double KickPeakShare = 0.6;
	constexpr double RecoilTurnShare = 0.55;
	constexpr double RecoilDipShare = 0.35;

	// The slope fit is held back by a claw standing this share of the leg from the middle, so few claws cannot tip it.
	constexpr double SlopeCaution = 0.12;
	constexpr double LargestSlope = 0.8;
	constexpr double FollowClaws = 0.18;
	constexpr double LargestSway = 0.09;
	constexpr double AccelerationOfHalfLean = 700.0;
	constexpr double RunLeanDegrees = 2.5;
	// Legs that carry on one side: the body leans over to it, turns its shoulder and is held up there.
	constexpr double SideStep = 0.16;
	constexpr double SideRoll = 0.5;
	constexpr double SideYaw = 0.3;
	constexpr double SideShareAtRun = 0.55;

	constexpr double BreathsPerSecond = 0.38;
	constexpr double BreathTurnLag = 0.8;
	// How much the depth of the breaths changes, and how slowly compared to the breaths.
	constexpr double BreathDepthChange = 0.4;
	constexpr double BreathDepthRate = 0.23;
	constexpr double BreathRise = 0.007;
	constexpr double BreathTurn = 0.008;
	constexpr double WeightShift = 0.045;
	constexpr double ShiftTurn = 1.1;
	constexpr double ShiftEase = 2.2;
	constexpr double ShortestShift = 1.6;
	constexpr double LongestShift = 4.2;

	constexpr double FullReach = 0.985;
	constexpr double FoldedReach = 1.03;
	constexpr double SlackInAir = 0.3;
	constexpr double PullEase = 7.0;
	constexpr int32 PullRounds = 3;
	// Further than this the legs do not drag the body; a leg that is still too short has to step.
	constexpr double LargestPull = 0.16;

	constexpr double CrawlWaveLength = 1.3;
	constexpr double FastestCrawl = 1.9;
	constexpr double CrawlRise = 0.012;
	constexpr double CrawlPitch = 0.018;
	constexpr double CrawlRoll = 0.014;

	constexpr double RearUpEnd = 0.36;
	constexpr double HoldEnd = 0.62;
	constexpr double HitShare = 0.5;
	constexpr double LungeBackShare = 0.45;
	constexpr double LungeRise = 0.1;
	constexpr double LeglessRearUp = 0.12;
	constexpr double LungeDive = 0.45;

	// The death of a creature without legs: moments in seconds, turns in degrees.
	constexpr double LastRearEnd = 0.38;
	constexpr double SlamSeconds = 0.2;
	constexpr double LastRearDegrees = 13.0;
	constexpr double LastRearLift = 0.07;
	constexpr double DeathBounce = 0.02;
	constexpr double DeathBounceRate = 13.0;
	constexpr double DeathBounceFade = 5.0;
	constexpr double HeelSeconds = 1.1;
	constexpr double LeastHeel = 20.0;
	constexpr double MostHeel = 28.0;
	constexpr double DeadNoseDown = 3.0;

	double Ease(const double Low, const double High, const double Value)
	{
		return FMath::SmoothStep(Low, High, Value);
	}

	FQuat ToRotation(const FVector& Turn)
	{
		const double Angle = Turn.Size();
		return Angle > UE_DOUBLE_SMALL_NUMBER ? FQuat(Turn / Angle, Angle) : FQuat::Identity;
	}
}

void FPDLegsBody::Init(
	const FPDLegRig& Rig, const FPDLegsTuning& Tuning, FPDLegsRandom& Random, const double WorldScale)
{
	using namespace PDLegsBodyPrivate;
	*this = FPDLegsBody();
	M_Random = FPDLegsRandom(Random.State);
	M_Size = Rig.Size;
	M_Frequency = SpringFrequency / FMath::Sqrt(M_Size * WorldScale / CentimetresPerMetre);
	M_LandingSpeed = Tuning.LandingDip * M_Size * UE_DOUBLE_TWO_PI * M_Frequency * KickFrequencyFactor / KickPeakShare;
	M_Pose.Pivot = Rig.HipCentre;
	M_Clock = M_Random.GetBetween(0.0, 10.0);
	M_DeathTurn = FVector(FMath::DegreesToRadians(M_Random.GetBetween(LeastHeel, MostHeel)) *
		(M_Random.Get01() < 0.5 ? -1.0 : 1.0), FMath::DegreesToRadians(DeadNoseDown), 0.0);
}

void FPDLegsBody::Land(const double Share)
{
	M_Kick.Speed.Z -= M_LandingSpeed * Share;
}

void FPDLegsBody::Recoil(const FVector& Direction, const double Travel)
{
	using namespace PDLegsBodyPrivate;
	const double StartSpeed = Travel * UE_DOUBLE_TWO_PI * M_Frequency * KickFrequencyFactor / KickPeakShare;
	M_Kick.Speed += (Direction - FVector(0.0, 0.0, RecoilDipShare)) * StartSpeed;
}

FPDLegsBody::FGround FPDLegsBody::FitGround(const TConstArrayView<FPDBodySupport> Supports) const
{
	using namespace PDLegsBodyPrivate;
	FGround Ground;
	if (Supports.IsEmpty())
	{
		return Ground;
	}
	FVector Middle = FVector::ZeroVector;
	for (const FPDBodySupport& Support : Supports)
	{
		Middle += Support.Foothold / Supports.Num();
	}
	const double Caution = FMath::Square(SlopeCaution * M_Size) * Supports.Num();
	double SumXX = Caution;
	double SumYY = Caution;
	double SumXY = 0.0;
	double SumXZ = 0.0;
	double SumYZ = 0.0;
	for (const FPDBodySupport& Support : Supports)
	{
		const FVector Arm = Support.Foothold - Middle;
		SumXX += Arm.X * Arm.X;
		SumYY += Arm.Y * Arm.Y;
		SumXY += Arm.X * Arm.Y;
		SumXZ += Arm.X * Arm.Z;
		SumYZ += Arm.Y * Arm.Z;
	}
	const double Determinant = SumXX * SumYY - SumXY * SumXY;
	Ground.SlopeX = FMath::Clamp((SumXZ * SumYY - SumYZ * SumXY) / Determinant, -LargestSlope, LargestSlope);
	Ground.SlopeY = FMath::Clamp((SumYZ * SumXX - SumXZ * SumXY) / Determinant, -LargestSlope, LargestSlope);
	Ground.Height = Middle.Z - Ground.SlopeX * (Middle.X - M_Pose.Pivot.X) - Ground.SlopeY * (Middle.Y - M_Pose.Pivot.Y);
	return Ground;
}

double FPDLegsBody::GetCarryingSide(const FPDLegsTuning& Tuning, const TConstArrayView<FPDBodySupport> Supports,
	const FPDBodyWish& Wish)
{
	double Side = 0.0;
	for (const FPDBodySupport& Support : Supports)
	{
		const double Arm = Support.bCarries ? Support.Home.Y : 0.0;
		Side += Arm > UE_DOUBLE_KINDA_SMALL_NUMBER ? 1.0 : (Arm < -UE_DOUBLE_KINDA_SMALL_NUMBER ? -1.0 : 0.0);
	}
	return Supports.IsEmpty() ? 0.0 : Side / Supports.Num() * Tuning.Sway *
		FMath::Lerp(1.0, PDLegsBodyPrivate::SideShareAtRun, Wish.Run);
}

FVector FPDLegsBody::GetWantedPlace(const FPDLegsTuning& Tuning, const TConstArrayView<FPDBodySupport> Supports,
	const FGround& Ground, const FPDBodyWish& Wish) const
{
	using namespace PDLegsBodyPrivate;
	FVector Carrying = FVector::ZeroVector;
	FVector AllHomes = FVector::ZeroVector;
	FVector Strayed = FVector::ZeroVector;
	int32 NumCarrying = 0;
	for (const FPDBodySupport& Support : Supports)
	{
		AllHomes += Support.Home / Supports.Num();
		Strayed += (Support.Claw - Support.Home) / Supports.Num();
		if (Support.bCarries)
		{
			Carrying += Support.Home;
			++NumCarrying;
		}
	}
	FVector Place = Strayed * FollowClaws;
	if (NumCarrying > 0)
	{
		Place += (Carrying / NumCarrying - AllHomes) * (Tuning.Sway * (1.0 + LoadSways * Wish.Load));
	}
	Place += M_EasedShift;
	Place.Y += GetCarryingSide(Tuning, Supports, Wish) * SideStep * M_Size;
	Place.Z = 0.0;
	Place = Place.GetClampedToMaxSize(LargestSway * M_Size);
	const double Breath = GetBreath(0.0) * BreathRise * (1.0 - Wish.Run);
	Place.Z = Ground.Height + M_Size * (Breath * Tuning.IdleLife - Tuning.RunCrouch * Wish.Run -
		Tuning.BraceSink * Wish.Brace - PressDepth * Wish.Press);
	return Place;
}

FVector FPDLegsBody::GetWantedTurn(const FPDLegsTuning& Tuning, const TConstArrayView<FPDBodySupport> Supports,
	const FGround& Ground, const FPDBodyWish& Wish) const
{
	using namespace PDLegsBodyPrivate;
	const double LargestLean = FMath::DegreesToRadians(Tuning.Lean);
	const auto GetLean = [LargestLean](const double Acceleration)
	{
		return LargestLean * Acceleration / (FMath::Abs(Acceleration) + AccelerationOfHalfLean);
	};
	// About X the right side goes up, about Y the nose goes down.
	FVector Turn(FMath::Atan(Ground.SlopeY) * Tuning.FollowSlope, -FMath::Atan(Ground.SlopeX) * Tuning.FollowSlope, 0.0);
	Turn.X -= GetLean(Wish.Acceleration.Y);
	Turn.Y += GetLean(Wish.Acceleration.X);
	const double Side = GetCarryingSide(Tuning, Supports, Wish);
	Turn += FVector(SideRoll * Side, 0.0, SideYaw * Side);
	const FVector Heading = Wish.Velocity.GetSafeNormal();
	Turn += FVector(-Heading.Y, Heading.X, 0.0) * (FMath::DegreesToRadians(RunLeanDegrees) * Wish.Run);
	const double Breath = GetBreath(BreathTurnLag) * BreathTurn * Tuning.IdleLife;
	Turn.Y += Breath * (1.0 - Wish.Run);
	Turn += FVector(-M_EasedShift.Y, M_EasedShift.X, 0.5 * M_EasedShift.Y) * (ShiftTurn / M_Size);
	return Turn;
}

double FPDLegsBody::GetBreath(const double PhaseLag) const
{
	using namespace PDLegsBodyPrivate;
	const double Phase = M_Clock * UE_DOUBLE_TWO_PI * BreathsPerSecond;
	const double Depth = 1.0 - BreathDepthChange * (0.5 + 0.5 * FMath::Sin(Phase * BreathDepthRate));
	return FMath::Sin(Phase - PhaseLag) * Depth;
}

void FPDLegsBody::UpdateIdleLife(const FPDLegsTuning& Tuning, const FPDBodyWish& Wish, const double Seconds)
{
	using namespace PDLegsBodyPrivate;
	M_Clock += Seconds;
	M_NextShiftSeconds -= Seconds;
	if (not Wish.bIsStill || not Wish.bHasLife)
	{
		M_WeightShift = FVector::ZeroVector;
		M_NextShiftSeconds = FMath::Min(M_NextShiftSeconds, ShortestShift);
	}
	else if (M_NextShiftSeconds <= 0.0)
	{
		const double Heading = M_Random.GetBetween(0.0, UE_DOUBLE_TWO_PI);
		const double Distance = M_Size * WeightShift * Tuning.IdleLife * (1.0 - 0.8 * Wish.Brace) * M_Random.GetBetween(0.3, 1.0);
		M_WeightShift = FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * Distance;
		M_NextShiftSeconds = M_Random.GetBetween(ShortestShift, LongestShift);
	}
	M_EasedShift += (M_WeightShift - M_EasedShift) * (1.0 - FMath::Exp(-ShiftEase * Seconds));
}

void FPDLegsBody::AddCrawl(
	const FPDBodyWish& Wish, const double Seconds, FVector& InOutOffset, FVector& InOutTurn)
{
	using namespace PDLegsBodyPrivate;
	if (Wish.bHasLegs)
	{
		return;
	}
	const double WavesPerSecond = FMath::Min(Wish.Velocity.Size2D() / (CrawlWaveLength * M_Size), FastestCrawl);
	M_CrawlPhase = FMath::Fmod(M_CrawlPhase + WavesPerSecond * UE_DOUBLE_TWO_PI * Seconds, 2.0 * UE_DOUBLE_TWO_PI);
	const double Work = FMath::Min(WavesPerSecond, 1.0) * (Wish.DeadSeconds < 0.0 ? 1.0 : 0.0);
	InOutOffset.Z += FMath::Sin(M_CrawlPhase) * CrawlRise * M_Size * Work;
	InOutTurn.Y += FMath::Cos(M_CrawlPhase) * CrawlPitch * Work;
	InOutTurn.X += FMath::Sin(0.5 * M_CrawlPhase) * CrawlRoll * Work;
}

void FPDLegsBody::UpdateLoad(const FPDBodyWish& Wish, const double Seconds)
{
	using namespace PDLegsBodyPrivate;
	const auto GetShare = [](const double Value, const double Half)
	{
		return Value / (FMath::Abs(Value) + Half);
	};
	// It hangs over to where the body goes and stays behind when that starts, stops or turns.
	const FVector& Moving = M_Place.Speed;
	const double HalfSpeed = LoadHalfSpeed * M_Size;
	const FVector Tilt(
		GetShare(Wish.Acceleration.Y, LoadHalfAcceleration) - LoadFollows * GetShare(Moving.Y, HalfSpeed),
		-GetShare(Wish.Acceleration.X, LoadHalfAcceleration) + LoadFollows * GetShare(Moving.X, HalfSpeed), 0.0);
	const double Weight = Wish.Load * (1.0 - LoadHeldByBrace * Wish.Brace);
	M_LoadSwing.Update(Tilt * (FMath::DegreesToRadians(LoadDegrees) * Weight), LoadFrequency, LoadDamping, Seconds);
}

void FPDLegsBody::AddLunge(
	const FPDLegsTuning& Tuning, const FPDBodyWish& Wish, FVector& InOutOffset, FVector& InOutTurn) const
{
	using namespace PDLegsBodyPrivate;
	if (Wish.LungeShare < 0.0)
	{
		return;
	}
	// Rear up, throw the body forward faster and faster into the hit, stay a moment, come back.
	const double Rear = Ease(0.0, RearUpEnd, Wish.LungeShare) - FMath::Square(
		FMath::Clamp((Wish.LungeShare - RearUpEnd) / (HitShare - RearUpEnd), 0.0, 1.0));
	const double Strike = FMath::Square(FMath::Clamp((Wish.LungeShare - RearUpEnd) / (HitShare - RearUpEnd), 0.0, 1.0)) -
		Ease(HoldEnd, 1.0, Wish.LungeShare);
	const double Thrust = Tuning.LungeThrust * M_Size;
	// Without legs there is nothing to rear up on; it only dips and thrusts.
	const double RearUp = Tuning.LungeRearUp * (Wish.bHasLegs ? 1.0 : LeglessRearUp);
	InOutOffset += Wish.LungeDirection * (Thrust * (Strike - LungeBackShare * Rear));
	InOutOffset.Z += Wish.bHasLegs ? LungeRise * M_Size * Rear : 0.0;
	const FVector NoseDown(-Wish.LungeDirection.Y, Wish.LungeDirection.X, 0.0);
	InOutTurn += NoseDown * (FMath::DegreesToRadians(RearUp) * (LungeDive * Strike - Rear));
}

void FPDLegsBody::AddDeath(
	const FPDLegsTuning& Tuning, const FPDBodyWish& Wish, FVector& InOutOffset, FVector& InOutTurn) const
{
	using namespace PDLegsBodyPrivate;
	if (Wish.DeadSeconds < 0.0)
	{
		return;
	}
	const double Dead = Wish.DeadSeconds;
	const double Slam = FMath::Square(FMath::Clamp((Dead - LastRearEnd) / SlamSeconds, 0.0, 1.0));
	const double Rear = Ease(0.0, LastRearEnd, Dead) * (1.0 - Slam);
	const double SinceImpact = FMath::Max(Dead - LastRearEnd - SlamSeconds, 0.0);
	const double Bounce = FMath::Abs(FMath::Sin(DeathBounceRate * SinceImpact)) * FMath::Exp(-DeathBounceFade * SinceImpact);
	InOutOffset.Z += M_Size * (LastRearLift * Rear + DeathBounce * Bounce) - Tuning.BellyDrop * M_Pose.Pivot.Z * Slam - Wish.Sink;
	InOutTurn.Y -= FMath::DegreesToRadians(LastRearDegrees) * Rear;
	// It heels over faster and faster until the edge of its armour holds it.
	const double Heel = FMath::Clamp(SinceImpact / HeelSeconds, 0.0, 1.0);
	InOutTurn += M_DeathTurn * (Heel * Heel * (2.0 - Heel));
}

void FPDLegsBody::KeepLegsInReach(
	const FPDLegRig& Rig, const TConstArrayView<FPDBodySupport> Supports, const double Seconds)
{
	using namespace PDLegsBodyPrivate;
	M_Pull *= FMath::Exp(-PullEase * Seconds);
	const FVector FreeOffset = M_Pose.Offset;
	M_Pose.Offset += M_Pull;
	bool bPulls = true;
	for (int32 Round = 0; Round < PullRounds && bPulls; ++Round)
	{
		bPulls = false;
		for (int32 Leg = 0; Leg < Supports.Num(); ++Leg)
		{
			const FPDLeg& RigLeg = Rig.Legs[Leg];
			const FVector ToFoot = M_Pose.ToRest(Supports[Leg].HeldAt) - RigLeg.GetHip();
			const double Distance = ToFoot.Size();
			// The body moves over a coming foothold bit by bit while the claw is still on its way.
			const double Slack = (1.0 - Supports[Leg].Hold) * SlackInAir * RigLeg.Length;
			const double TooFar = FMath::Max(Distance - FullReach * RigLeg.Length - Slack, 0.0) +
				FMath::Min(Distance - FoldedReach * RigLeg.MinReach + Slack, 0.0);
			if (TooFar == 0.0 || Supports[Leg].Hold <= 0.0 || Distance < UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			bPulls = true;
			M_Pose.Offset += M_Pose.Rotation.RotateVector(ToFoot / Distance) * TooFar;
		}
	}
	M_Pull = (M_Pose.Offset - FreeOffset).GetClampedToMaxSize(LargestPull * M_Size);
	M_Pose.Offset = FreeOffset + M_Pull;
}

void FPDLegsBody::Update(const FPDLegRig& Rig, const FPDLegsTuning& Tuning,
	const TConstArrayView<FPDBodySupport> Supports, const FPDBodyWish& Wish, const double Seconds)
{
	using namespace PDLegsBodyPrivate;
	const FGround Ground = FitGround(Supports);
	M_Ground = Ground;
	UpdateIdleLife(Tuning, Wish, Seconds);
	UpdateLoad(Wish, Seconds);
	const double Frequency = M_Frequency * (1.0 - LoadSlows * Wish.Load);
	if (Wish.DeadSeconds < 0.0)
	{
		const FVector WantedPlace = GetWantedPlace(Tuning, Supports, Ground, Wish);
		const FVector WantedTurn = GetWantedTurn(Tuning, Supports, Ground, Wish);
		if (Seconds > 0.0)
		{
			M_Place.Value.Z -= Wish.VerticalStep;
			M_Place.Update(WantedPlace, Frequency, PlaceDamping, Seconds);
			M_Turn.Update(WantedTurn, Frequency, TurnDamping, Seconds);
		}
		else
		{
			M_Place.Snap(WantedPlace);
			M_Turn.Snap(WantedTurn);
			M_Kick.Snap(FVector::ZeroVector);
			M_Pull = FVector::ZeroVector;
		}
	}
	M_Kick.Update(FVector::ZeroVector, M_Frequency * KickFrequencyFactor, KickDamping, Seconds);

	FVector Offset = M_Place.Value + M_Kick.Value;
	FVector Turn = M_Turn.Value + M_LoadSwing.Value;
	// A push at the body tips it over the claws that hold on to the ground.
	Turn += FVector(M_Kick.Value.Y, -M_Kick.Value.X, 0.0) * (-RecoilTurnShare / FMath::Max(M_Pose.Pivot.Z, 1.0));
	AddCrawl(Wish, Seconds, Offset, Turn);
	AddLunge(Tuning, Wish, Offset, Turn);
	AddDeath(Tuning, Wish, Offset, Turn);
	M_Pose.Offset = Offset;
	M_Pose.Rotation = ToRotation(Turn);
	if (Wish.DeadSeconds < 0.0)
	{
		KeepLegsInReach(Rig, Supports, Seconds);
		return;
	}
	M_Pull *= FMath::Exp(-PullEase * Seconds);
	M_Pose.Offset += M_Pull;
}
