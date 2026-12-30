// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCarrierBody.h"

namespace PDCarrierBodyPrivate
{
	constexpr int32 NumArms = 6;
	constexpr int32 NumHooks = 3;
	constexpr int32 NumLobes = 5;
	constexpr double LongestStep = 1.0 / 60.0;
	// After a pause this long the swinging is not caught up.
	constexpr double LongestCatchUp = 0.5;
	constexpr double Gravity = 981.0;

	// Motion that the body feels.
	constexpr double VelocitySeconds = 0.18;
	constexpr double YawSeconds = 0.2;
	constexpr double MostAcceleration = 900.0;
	constexpr double FastFlight = 600.0;

	// Body and bag, in radians per cm/s2 or cm/s.
	constexpr double LeanPerAcceleration = 0.0003;
	constexpr double LeanPerSpeed = 0.00006;
	constexpr double MostLean = 0.14;
	constexpr double LeanRate = 3.0;
	constexpr double LeanDamping = 0.7;
	constexpr double BagRate = 2.3;
	constexpr double BagDamping = 0.35;
	constexpr double BagLagsPerAcceleration = 0.00025;
	constexpr double HoverLean = 0.022;
	constexpr double HoverLift = 4.0;

	// Arms.
	constexpr double MostSwing = 10.0 * UE_DOUBLE_PI / 180.0;
	constexpr double LoadedRate = 1.67;
	constexpr double EmptyRate = 2.3;
	constexpr double LoadedDamping = 0.18;
	constexpr double EmptyDamping = 0.28;
	constexpr double LoadedIdle = 0.022;
	constexpr double EmptyIdle = 0.075;
	// How much of the swing of the claw each part of an arm takes over.
	constexpr double PartShares[FPDCarrierArm::NumParts] = {0.15, 0.45, 1.0, 1.0};
	constexpr double ClawSeconds = 0.35;
	constexpr double OpenAngle = 32.0 * UE_DOUBLE_PI / 180.0;

	// Pump: beats per second, and how much bigger the parts get.
	constexpr double RestingBeats = 0.8;
	constexpr double FlyingBeats = 1.1;
	constexpr double LobeSwells = 0.09;
	constexpr double HeadSwells = 0.025;
	constexpr double NeckSwells = 0.08;

	// Death.
	constexpr double BagFromHub = 395.0;
	constexpr double SlackSeconds = 1.3;
	constexpr double SlackLobe = 0.80;
	constexpr double SlackHead = 0.90;
	constexpr double SlackNeck = 0.85;
	constexpr double TipsFrom = 0.7;
	constexpr double TipsSeconds = 1.4;
	constexpr double SinksFrom = 1.0;
	constexpr double SinksSeconds = 1.1;
	constexpr double FoldsFrom = 0.8;
	constexpr double FoldsSeconds = 1.0;
	constexpr double FoldsEachLater = 0.04;
	constexpr double LyingHub = 78.0;
	constexpr double LyingBag = 130.0;
	constexpr double ClawLength = 160.0;
	// Of the end of each part above the ground; the hooks stand out from the claw.
	constexpr double LyingHeights[FPDCarrierArm::NumParts] = {24.0, 34.0, 58.0, 40.0};
	// How far each part is curled round from where the arm pointed.
	constexpr double Curls[FPDCarrierArm::NumParts] = {0.1, 0.9, 2.0, 2.6};

	FQuat MakeTilt(const FVector2D& Towards)
	{
		// Turns what stands up towards this side.
		return FQuat::MakeFromRotationVector(FVector(-Towards.Y, Towards.X, 0.0));
	}

	FVector2D Soften(const FVector2D& Angle, const double Most)
	{
		const double Size = Angle.Size();
		return Size < UE_DOUBLE_KINDA_SMALL_NUMBER ? Angle : Angle * (Most * FMath::Tanh(Size / Most) / Size);
	}

	void Spring(FVector2D& Value, FVector2D& Speed, const FVector2D& Goal, const double Rate, const double Damping, const double Seconds)
	{
		Speed += ((Goal - Value) * (Rate * Rate) - Speed * (2.0 * Damping * Rate)) * Seconds;
		Value += Speed * Seconds;
	}

	double Ease(const double Time, const double From, const double Seconds)
	{
		return FMath::SmoothStep(0.0, 1.0, (Time - From) / Seconds);
	}

	/** @return Direction from one to the other, turned over the shortest way by a share. */
	FVector TurnTowards(const FVector& From, const FVector& To, const double Share)
	{
		return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(From, To), Share).RotateVector(From);
	}
}

// ------------------------------------------------------------------------------------------------ skeleton

int32 FPDCarrierBody::FindBone(const TCHAR* const Name, FString& OutProblem) const
{
	const int32 Bone = M_Bones.IndexOfByPredicate([Name](const FPDRigBone& Each) { return Each.Name == Name; });
	if (Bone == INDEX_NONE && OutProblem.IsEmpty())
	{
		OutProblem = FString(TEXT("no bone ")) + Name;
	}
	return Bone;
}

void FPDCarrierBody::Init(TArray<FPDRigBone> Bones, const uint32 Seed, FString& OutProblem)
{
	using namespace PDCarrierBodyPrivate;
	*this = FPDCarrierBody();
	M_Bones = MoveTemp(Bones);
	M_Body = FindBone(TEXT("body"), OutProblem);
	M_Head = FindBone(TEXT("head"), OutProblem);
	M_Necks = {FindBone(TEXT("neck_01"), OutProblem), FindBone(TEXT("neck_02"), OutProblem)};
	for (int32 Lobe = 1; Lobe <= NumLobes; ++Lobe)
	{
		M_Lobes.Add(FindBone(*FString::Printf(TEXT("lobe_%02d"), Lobe), OutProblem));
	}
	for (int32 Index = 1; Index <= NumArms; ++Index)
	{
		FPDCarrierArm& Arm = M_Arms.AddDefaulted_GetRef();
		Arm.Parts[0] = FindBone(*FString::Printf(TEXT("arm_%02d_a"), Index), OutProblem);
		Arm.Parts[1] = FindBone(*FString::Printf(TEXT("arm_%02d_b"), Index), OutProblem);
		Arm.Parts[2] = FindBone(*FString::Printf(TEXT("arm_%02d_c"), Index), OutProblem);
		Arm.Parts[3] = FindBone(*FString::Printf(TEXT("claw_%02d"), Index), OutProblem);
		for (int32 Hook = 1; Hook <= NumHooks; ++Hook)
		{
			Arm.Hooks.Add(FindBone(*FString::Printf(TEXT("claw_%02d_%d"), Index, Hook), OutProblem));
		}
	}
	if (not OutProblem.IsEmpty())
	{
		M_Bones.Reset();
		return;
	}
	// So that a group of them does not beat and sway alike.
	const FRandomStream Random(static_cast<int32>(Seed));
	M_Time = Random.FRandRange(0.f, 100.f);
	M_Beat = Random.FRand();
	M_Turns.Init(FQuat::Identity, M_Bones.Num());
	M_Sizes.Init(1.0, M_Bones.Num());
	PoseAlive();
}

FVector FPDCarrierBody::GetToBag() const
{
	return (GetRest(M_Head) - GetRest(M_Body)).GetSafeNormal() * PDCarrierBodyPrivate::BagFromHub;
}

FVector FPDCarrierBody::GetBagPlace() const
{
	const FVector OnHead = GetRest(M_Body) + GetToBag() - GetRest(M_Head);
	return M_Pose[M_Head].GetLocation() + M_Turns[M_Head].RotateVector(OnHead * M_Sizes[M_Head]);
}

// ------------------------------------------------------------------------------------------------ alive

void FPDCarrierBody::Update(const FTransform& Unit, const FVector& Velocity, const double Seconds)
{
	using namespace PDCarrierBodyPrivate;
	M_Unit = Unit;
	if (Seconds <= 0.0 || not GetIsReady())
	{
		return;
	}
	if (bM_IsDead)
	{
		M_DeadSeconds += Seconds;
		PoseDead();
		return;
	}
	const double CaughtUp = FMath::Min(Seconds, LongestCatchUp);
	FeelMotion(Unit, Velocity, Seconds);
	const int32 NumSteps = FMath::CeilToInt32(CaughtUp / LongestStep);
	for (int32 Index = 0; Index < NumSteps; ++Index)
	{
		Step(CaughtUp / NumSteps);
	}
	PoseAlive();
}

void FPDCarrierBody::FeelMotion(const FTransform& Unit, const FVector& Velocity, const double Seconds)
{
	using namespace PDCarrierBodyPrivate;
	const double Yaw = FMath::DegreesToRadians(Unit.Rotator().Yaw);
	const FVector2D Flat(Velocity);
	if (not bM_HasPlace || Seconds > LongestCatchUp)
	{
		bM_HasPlace = true;
		M_Velocity = Flat;
		M_LastYaw = Yaw;
		M_YawSpeed = 0.0;
	}
	const double Follows = 1.0 - FMath::Exp(-Seconds / VelocitySeconds);
	const FVector2D Change = (Flat - M_Velocity) * Follows;
	M_Velocity += Change;
	const FVector2D InWorld = Soften(Change / Seconds, MostAcceleration);
	M_Acceleration = FVector2D(Unit.InverseTransformVectorNoScale(FVector(InWorld, 0.0)));
	const double YawSpeed = FMath::FindDeltaAngleRadians(M_LastYaw, Yaw) / Seconds;
	const double YawChange = (YawSpeed - M_YawSpeed) * (1.0 - FMath::Exp(-Seconds / YawSeconds));
	M_YawSpeed += YawChange;
	M_YawGain = YawChange / Seconds;
	M_LastYaw = Yaw;
}

void FPDCarrierBody::Step(const double Seconds)
{
	using namespace PDCarrierBodyPrivate;
	M_Time += Seconds;
	const double WantsToFly = FMath::Clamp(M_Velocity.Size() / FastFlight, 0.0, 1.0);
	M_Flies += (WantsToFly - M_Flies) * (1.0 - FMath::Exp(-Seconds));
	M_Beat = FMath::Fmod(M_Beat + Seconds * FMath::Lerp(RestingBeats, FlyingBeats, M_Flies), 1.0);

	const FVector2D Speed(M_Unit.InverseTransformVectorNoScale(FVector(M_Velocity, 0.0)));
	const FVector2D Hover(FMath::Sin(0.61 * M_Time), FMath::Sin(0.47 * M_Time + 1.3));
	const FVector2D Goal = Soften(M_Acceleration * LeanPerAcceleration + Speed * LeanPerSpeed, MostLean) + Hover * HoverLean;
	Spring(M_Lean, M_LeanSpeed, Goal, LeanRate, LeanDamping, Seconds);
	// The bag is heavy and hangs on a soft neck: it stays behind first and comes after.
	const FVector2D BagGoal = Soften(M_Lean - M_Acceleration * BagLagsPerAcceleration, 1.5 * MostLean);
	Spring(M_BagLean, M_BagLeanSpeed, BagGoal, BagRate, BagDamping, Seconds);
	for (int32 Index = 0; Index < M_Arms.Num(); ++Index)
	{
		SwingArm(Index, Seconds);
	}
}

void FPDCarrierBody::SwingArm(const int32 Index, const double Seconds)
{
	using namespace PDCarrierBodyPrivate;
	FPDCarrierArm& Arm = M_Arms[Index];
	const bool bIsLoaded = Index < M_NumCarried;
	// The claw also feels that the whole body turns.
	const FVector FromMiddle = GetRest(Arm.Parts[2]);
	const FVector2D Pull = M_Acceleration + FVector2D(-FromMiddle.Y, FromMiddle.X) * M_YawGain;
	const FVector2D Goal = Soften(-Pull / Gravity, 2.0 * MostSwing);
	// No two arms are as long.
	const double Rate = (bIsLoaded ? LoadedRate : EmptyRate) * (1.0 + 0.08 * FMath::Sin(2.4 * Index));
	Spring(Arm.Swing, Arm.SwingSpeed, Goal, Rate, bIsLoaded ? LoadedDamping : EmptyDamping, Seconds);
	const double Change = Seconds / ClawSeconds;
	Arm.Open = FMath::Clamp(Arm.Open + (bIsLoaded ? -Change : Change), 0.0, 1.0);
}

double FPDCarrierBody::GetPump(const double Later) const
{
	// Two beats, a strong one and a weak one.
	const auto Pulse = [](const double Phase)
	{
		constexpr double Lasts = 0.34;
		return Phase < Lasts ? FMath::Square(FMath::Sin(UE_DOUBLE_PI * Phase / Lasts)) : 0.0;
	};
	const double Phase = FMath::Frac(M_Beat - Later);
	return Pulse(Phase) + 0.5 * Pulse(FMath::Frac(Phase - 0.27));
}

void FPDCarrierBody::PoseAlive()
{
	using namespace PDCarrierBodyPrivate;
	// Only ever up: the claws hold creatures that may stand on the ground.
	M_Lift = HoverLift * (1.0 + FMath::Sin(0.83 * M_Time));
	const FQuat Lean = MakeTilt(M_Lean);
	const FQuat Bag = MakeTilt(M_BagLean);
	M_Turns[M_Body] = Lean;
	for (int32 Neck = 0; Neck < M_Necks.Num(); ++Neck)
	{
		M_Turns[M_Necks[Neck]] = FQuat::Slerp(Lean, Bag, (Neck + 1.0) / (M_Necks.Num() + 1.0));
	}
	M_Turns[M_Head] = Bag;
	for (const int32 Lobe : M_Lobes)
	{
		M_Turns[Lobe] = Bag;
	}
	for (int32 Index = 0; Index < M_Arms.Num(); ++Index)
	{
		PoseArm(Index);
	}
	PosePump(0.0);
	Assemble();
}

void FPDCarrierBody::PoseArm(const int32 Index)
{
	using namespace PDCarrierBodyPrivate;
	const FPDCarrierArm& Arm = M_Arms[Index];
	const double Idle = FMath::Lerp(LoadedIdle, EmptyIdle, Arm.Open);
	const FVector2D Sways(FMath::Sin((0.71 + 0.05 * Index) * M_Time + 2.1 * Index), FMath::Sin((0.53 + 0.04 * Index) * M_Time + 1.7 * Index));
	const FVector2D Swing = Soften(Arm.Swing + Sways * Idle, MostSwing);
	// What hangs goes to a side when what stands would go to the other.
	const FQuat Hangs = MakeTilt(-Swing);
	for (int32 Part = 0; Part < FPDCarrierArm::NumParts; ++Part)
	{
		M_Turns[Arm.Parts[Part]] = FQuat::Slerp(M_Turns[M_Body], Hangs, PartShares[Part]);
	}
	PoseHooks(Arm);
}

void FPDCarrierBody::PoseHooks(const FPDCarrierArm& Arm)
{
	const int32 Claw = Arm.Parts[FPDCarrierArm::NumParts - 1];
	const double Open = PDCarrierBodyPrivate::OpenAngle * FMath::SmoothStep(0.0, 1.0, Arm.Open);
	for (const int32 Hook : Arm.Hooks)
	{
		const FVector Out = (GetRest(Hook) - GetRest(Claw)).GetSafeNormal2D();
		M_Turns[Hook] = M_Turns[Claw] * FQuat(FVector::CrossProduct(Out, FVector::UpVector), Open);
	}
}

void FPDCarrierBody::PosePump(const double Slack)
{
	using namespace PDCarrierBodyPrivate;
	const double Beats = 1.0 - Slack;
	// The bellows push into the bag, so they get narrow while it swells.
	const double Neck = 1.0 + Beats * NeckSwells * (0.4 - GetPump(0.0));
	for (const int32 Bone : M_Necks)
	{
		M_Sizes[Bone] = Neck * FMath::Lerp(1.0, SlackNeck, Slack);
	}
	M_Sizes[M_Head] = (1.0 + Beats * HeadSwells * GetPump(0.05)) * FMath::Lerp(1.0, SlackHead, Slack);
	for (int32 Lobe = 0; Lobe < M_Lobes.Num(); ++Lobe)
	{
		constexpr double EachLater = 0.035;
		const double Swells = 1.0 + Beats * LobeSwells * GetPump(0.06 + EachLater * Lobe);
		M_Sizes[M_Lobes[Lobe]] = Swells * FMath::Lerp(1.0, SlackLobe, Slack);
	}
}

// ------------------------------------------------------------------------------------------------ dead

void FPDCarrierBody::StartDeath(const FVector& WorldPush)
{
	using namespace PDCarrierBodyPrivate;
	if (bM_IsDead || not GetIsReady())
	{
		return;
	}
	bM_IsDead = true;
	M_DeadSeconds = 0.0;
	M_LiftAtDeath = M_Lift;
	M_TurnsAtDeath = M_Turns;
	const FVector Side = M_Unit.InverseTransformVectorNoScale(WorldPush).GetSafeNormal2D();
	const FVector Falls = Side.IsZero() ? FVector::ForwardVector : Side;
	const TArray<double> Sizes = M_Sizes;
	// The neck bends, so how far the bag has to go down for it to lie on the ground is tried out.
	double Best = TNumericLimits<double>::Max();
	PosePump(1.0);
	for (double Pitch = -50.0; Pitch <= 20.0; Pitch += 1.0)
	{
		const FVector Lies = Falls * FMath::Cos(FMath::DegreesToRadians(Pitch)) + FVector::UpVector * FMath::Sin(FMath::DegreesToRadians(Pitch));
		const FQuat Turn = FQuat::FindBetweenNormals(GetToBag().GetSafeNormal(), Lies);
		TipOver(Turn, 1.0);
		M_Lift = LyingHub - GetRest(M_Body).Z;
		Assemble();
		const double Off = FMath::Abs(GetBagPlace().Z - LyingBag);
		if (Off < Best)
		{
			Best = Off;
			M_LyingTurn = Turn;
		}
	}
	M_Sizes = Sizes;
	PoseDead();
}

void FPDCarrierBody::TipOver(const FQuat& Lying, const double Share)
{
	const auto Tip = [this, &Lying, Share](const int32 Bone, const double Part)
	{
		const FQuat Goal = FQuat::Slerp(FQuat::Identity, Lying, Part);
		M_Turns[Bone] = FQuat::Slerp(M_TurnsAtDeath[Bone], Goal, Share);
	};
	Tip(M_Body, 0.5);
	Tip(M_Necks[0], 0.7);
	Tip(M_Necks[1], 0.85);
	Tip(M_Head, 1.0);
	for (const int32 Lobe : M_Lobes)
	{
		Tip(Lobe, 1.0);
	}
}

void FPDCarrierBody::PoseDead()
{
	using namespace PDCarrierBodyPrivate;
	const double Lands = SinksFrom + SinksSeconds;
	const double After = FMath::Max(M_DeadSeconds - Lands, 0.0);
	// It wobbles once or twice when it hits the ground.
	const double Wobble = 0.05 * FMath::Exp(-5.0 * After) * FMath::Sin(11.0 * After);
	const double Share = Ease(M_DeadSeconds, TipsFrom, TipsSeconds) - Wobble;
	const double Sinks = FMath::Square(FMath::Clamp((M_DeadSeconds - SinksFrom) / SinksSeconds, 0.0, 1.0));
	PosePump(Ease(M_DeadSeconds, 0.0, SlackSeconds));
	TipOver(M_LyingTurn, Share);
	M_Lift = FMath::Lerp(M_LiftAtDeath, LyingHub - GetRest(M_Body).Z, Sinks);
	Assemble();
	for (int32 Index = 0; Index < M_Arms.Num(); ++Index)
	{
		FoldArm(Index);
	}
	Assemble();
}

void FPDCarrierBody::FoldArm(const int32 Index)
{
	using namespace PDCarrierBodyPrivate;
	const FPDCarrierArm& Arm = M_Arms[Index];
	const double Share = Ease(M_DeadSeconds, FoldsFrom + FoldsEachLater * Index, FoldsSeconds);
	const FVector Out = (GetRest(Arm.Parts[3]) - GetRest(M_Body)).GetSafeNormal2D();
	const double Way = Index % 2 == 0 ? 1.0 : -1.0;
	FVector Start = GetPlaceOn(Arm.Parts[0]);
	for (int32 Part = 0; Part < FPDCarrierArm::NumParts; ++Part)
	{
		const int32 Bone = Arm.Parts[Part];
		const bool bIsClaw = Part == FPDCarrierArm::NumParts - 1;
		const FVector Rest = bIsClaw ? FVector::DownVector * ClawLength : GetRest(Arm.Parts[Part + 1]) - GetRest(Bone);
		const double Length = Rest.Size();
		const auto GoTo = [&Start, Length](const FVector& Flat, const double Height)
		{
			const double Up = FMath::Clamp((Height - Start.Z) / Length, -0.95, 0.95);
			return Flat * FMath::Sqrt(1.0 - Up * Up) + FVector::UpVector * Up;
		};
		const FVector Before = M_TurnsAtDeath[Bone].RotateVector(Rest) / Length;
		const FVector Flat = FQuat(FVector::UpVector, Way * Curls[Part]).RotateVector(Out);
		FVector Direction = TurnTowards(Before, GoTo(Flat, LyingHeights[Part]), Share);
		// The ground pushes it up while the hub still comes down.
		if (Start.Z + Direction.Z * Length < LyingHeights[Part])
		{
			const FVector Level = Direction.GetSafeNormal2D(UE_KINDA_SMALL_NUMBER, Flat);
			Direction = GoTo(Level, LyingHeights[Part]);
		}
		M_Turns[Bone] = FQuat::FindBetweenNormals(Before, Direction) * M_TurnsAtDeath[Bone];
		Start += Direction * Length;
	}
	PoseHooks(Arm);
}

// ------------------------------------------------------------------------------------------------ places

FVector FPDCarrierBody::GetPlaceOn(const int32 Bone) const
{
	const int32 Parent = M_Bones[Bone].Parent;
	const FVector Offset = GetRest(Bone) - GetRest(Parent);
	return M_Pose[Parent].GetLocation() + M_Turns[Parent].RotateVector(Offset * M_Sizes[Parent]);
}

void FPDCarrierBody::Assemble()
{
	M_Pose.SetNum(M_Bones.Num());
	for (int32 Bone = 0; Bone < M_Bones.Num(); ++Bone)
	{
		const bool bIsRoot = M_Bones[Bone].Parent == INDEX_NONE;
		FVector Place = bIsRoot ? GetRest(Bone) : GetPlaceOn(Bone);
		Place.Z += Bone == M_Body ? M_Lift : 0.0;
		M_Pose[Bone] = FTransform((M_Turns[Bone] * M_Bones[Bone].RestPose.GetRotation()).GetNormalized(), Place, FVector(M_Sizes[Bone]));
	}
}
