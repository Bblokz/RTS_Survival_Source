// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TowedCarriageSolver.h"

namespace TowedCarriageSolverPrivate
{
	constexpr float LongestStep = 1.f / 120.f;
	constexpr int32 MostSteps = 16;
	constexpr int32 NumIterations = 8;
	// Part of an error in place that is taken out per small step.
	constexpr float PlaceCorrection = 0.2f;
	constexpr float FastestCorrection = 300.f;
	constexpr float FastestTurnCorrection = 2.f;
	constexpr float StopEasePerSecond = 5.f;
	constexpr float StopStiffnessScale = 40.f;
	// Largest load on a wheel as a multiple of its load at rest; a kerb cannot throw the gun into the sky.
	constexpr float MaxLoadScale = 12.f;
	// Part of the sideways push that would tip the gun; there the tyres slide.
	constexpr float GripBeforeTipping = 0.6f;
	constexpr float AngularDamping = 0.35f;
	constexpr float FastestSpin = 6.f;
	constexpr float FastestSpeed = 4000.f;
	constexpr float CentimetresPerMetre = 100.f;
	// Slower than this (cm/s) a truck only shuffles; that is not driving backwards.
	constexpr float SlowestReverse = 15.f;
	// The crew pushes the trail over with at most this part of the weight of the gun.
	constexpr float ReversePushShare = 0.8f;
	constexpr float SteerFollowDistance = 60.f;
	constexpr float SmallestLength = 1.f;
	constexpr float SmallestAngle = 0.0001f;
}

void FTowedCarriageSolver::Init(const FTowedCarriageLayout& Layout, const FTowedCarriageTuning& Tuning)
{
	using namespace TowedCarriageSolverPrivate;
	*this = FTowedCarriageSolver();
	M_Tuning = Tuning;
	M_Eye = Layout.TowEye - Layout.CentreOfMass;
	M_Origin = -Layout.CentreOfMass;
	M_DrawbarPlay = Layout.DrawbarPlay;
	// A box with its weight spread evenly.
	const FVector Squared = Layout.HullSize * Layout.HullSize;
	M_InverseInertia = FVector(12.0 / (Squared.Y + Squared.Z), 12.0 / (Squared.X + Squared.Z), 12.0 / (Squared.X + Squared.Y));

	TArray<int32, TInlineAllocator<MaxWheels>> CarryingAxles;
	for (int32 AxleIndex = 0; AxleIndex < Layout.Axles.Num(); ++AxleIndex)
	{
		if (Layout.Axles[AxleIndex].bCarriesWeight && CarryingAxles.Num() * 2 < MaxWheels)
		{
			CarryingAxles.Add(AxleIndex);
		}
	}
	double AxleX = 0.0;
	for (const int32 AxleIndex : CarryingAxles)
	{
		const FTowedCarriageAxle& Axle = Layout.Axles[AxleIndex];
		AxleX += (Axle.LeftCentre.X + Axle.RightCentre.X) * 0.5 / CarryingAxles.Num();
		for (const FVector& Centre : {Axle.LeftCentre, Axle.RightCentre})
		{
			FWheel& Wheel = M_Wheels[M_NumWheels++];
			Wheel.Centre = Centre - Layout.CentreOfMass;
			Wheel.Reach = Axle.Radius + Axle.TrackThickness;
			Wheel.bRound = Axle.Role != ETowedAxleRole::Roller;
			Wheel.bSteered = Axle.Role == ETowedAxleRole::Steered;
		}
	}
	M_DrawbarLength = FMath::Max(static_cast<float>(FMath::Abs(AxleX - Layout.TowEye.X)), SmallestLength);
	LimitGripForStability(Layout);
	M_AwayFromTruck = AxleX >= Layout.TowEye.X ? 1.f : -1.f;
	InitWheelLoads(Layout, CarryingAxles);
}

void FTowedCarriageSolver::LimitGripForStability(const FTowedCarriageLayout& Layout)
{
	// A gun that is tall for its track turns over when its tyres hold on; on earth they slide away before that.
	float NarrowestRatio = MAX_flt;
	for (int32 WheelIndex = 0; WheelIndex < M_NumWheels; ++WheelIndex)
	{
		const FWheel& Wheel = M_Wheels[WheelIndex];
		NarrowestRatio = FMath::Min(NarrowestRatio,
			static_cast<float>(FMath::Abs(Wheel.Centre.Y) / FMath::Max(Wheel.Reach - Wheel.Centre.Z, 1.0)));
	}
	M_Tuning.SidewaysGrip = FMath::Min(M_Tuning.SidewaysGrip,
		NarrowestRatio * TowedCarriageSolverPrivate::GripBeforeTipping);
}

void FTowedCarriageSolver::InitWheelLoads(const FTowedCarriageLayout& Layout, const TConstArrayView<int32> CarryingAxles)
{
	using namespace TowedCarriageSolverPrivate;
	TArray<double, TInlineAllocator<MaxWheels>> AxleX;
	for (const int32 AxleIndex : CarryingAxles)
	{
		AxleX.Add((Layout.Axles[AxleIndex].LeftCentre.X + Layout.Axles[AxleIndex].RightCentre.X) * 0.5);
	}
	double MiddleX = 0.0;
	double SpreadSquared = 0.0;
	for (const double X : AxleX)
	{
		MiddleX += X / AxleX.Num();
	}
	for (const double X : AxleX)
	{
		SpreadSquared += FMath::Square(X - MiddleX);
	}
	const bool bHangsOnHook = Layout.DrawbarPlay <= 0.f;
	// On one axle the hook takes the rest of the weight: a lever about the tow eye.
	const double AxleWeight = bHangsOnHook
		? (Layout.CentreOfMass.X - Layout.TowEye.X) / (MiddleX - Layout.TowEye.X) : 1.0;
	const float Frequency = 2.f * UE_PI * M_Tuning.SpringFrequencyHz;
	for (int32 AxleIndex = 0; AxleIndex < AxleX.Num(); ++AxleIndex)
	{
		double Share = FMath::Max(AxleWeight, 0.1) / AxleX.Num();
		if (not bHangsOnHook && SpreadSquared > SmallestLength)
		{
			// Without the hook the axles balance the gun between them.
			Share += (Layout.CentreOfMass.X - MiddleX) * (AxleX[AxleIndex] - MiddleX) / SpreadSquared;
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FWheel& Wheel = M_Wheels[AxleIndex * 2 + Side];
			const float CarriedMass = FMath::Max(static_cast<float>(Share), 0.05f) * 0.5f;
			Wheel.RestLoad = CarriedMass * GravityAcceleration;
			Wheel.Stiffness = CarriedMass * FMath::Square(Frequency);
			Wheel.Damping = 2.f * M_Tuning.SpringDamping * CarriedMass * Frequency;
		}
	}
}

void FTowedCarriageSolver::Place(const FVector& Hook, const FQuat& Rotation)
{
	M_Rotation = Rotation.GetNormalized();
	M_Location = Hook - M_Rotation.RotateVector(M_Eye);
	M_Velocity = FVector::ZeroVector;
	M_AngularVelocity = FVector::ZeroVector;
	M_SteerAngle = 0.f;
	for (FWheel& Wheel : M_Wheels)
	{
		Wheel.GroundNormal = FVector::ZeroVector;
	}
}

void FTowedCarriageSolver::SetVelocity(const FVector& Velocity)
{
	M_Velocity = Velocity;
	M_AngularVelocity = FVector::ZeroVector;
}

FTransform FTowedCarriageSolver::GetBodyTransform() const
{
	return FTransform(M_Rotation, M_Location + M_Rotation.RotateVector(M_Origin));
}

FVector FTowedCarriageSolver::GetWheelContact(const int32 WheelIndex) const
{
	return M_Location + GetContactArm(M_Wheels[WheelIndex]);
}

FVector FTowedCarriageSolver::GetContactArm(const FWheel& Wheel) const
{
	const FVector Down = Wheel.bRound ? GetDirectionToGround(M_Rotation, Wheel.GroundNormal) : -M_Rotation.GetUpVector();
	return M_Rotation.RotateVector(Wheel.Centre) + Down * Wheel.Reach;
}

FVector FTowedCarriageSolver::GetDirectionToGround(const FQuat& Gun, const FVector& GroundNormal)
{
	const FVector Axle = Gun.GetRightVector();
	return -(GroundNormal - Axle * FVector::DotProduct(GroundNormal, Axle)).GetSafeNormal(UE_SMALL_NUMBER, Gun.GetUpVector());
}

float FTowedCarriageSolver::GetLoadShare(const int32 WheelIndex) const
{
	return M_Wheels[WheelIndex].LoadShare;
}

float FTowedCarriageSolver::GetYawAngle(const FVector& Backwards) const
{
	const FVector Along = M_Rotation.GetForwardVector() * M_AwayFromTruck;
	return static_cast<float>(FMath::Atan2(Backwards.X * Along.Y - Backwards.Y * Along.X,
		Backwards.X * Along.X + Backwards.Y * Along.Y));
}

void FTowedCarriageSolver::Step(
	const FTowHookMotion& Hook, const TConstArrayView<FTrackGroundSample> Samples, const float DeltaSeconds)
{
	using namespace TowedCarriageSolverPrivate;
	if (DeltaSeconds <= UE_KINDA_SMALL_NUMBER || Samples.Num() < M_NumWheels)
	{
		return;
	}
	const int32 NumSteps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / LongestStep), 1, MostSteps);
	const float Seconds = DeltaSeconds / NumSteps;
	const FVector HookVelocity = (Hook.End - Hook.Start) / DeltaSeconds;
	for (int32 StepIndex = 1; StepIndex <= NumSteps; ++StepIndex)
	{
		const FVector HookLocation = FMath::Lerp(Hook.Start, Hook.End, static_cast<double>(StepIndex) / NumSteps);
		StepSmall(HookLocation, HookVelocity, Hook, Samples, Seconds);
	}
}

void FTowedCarriageSolver::StepSmall(
	const FVector& HookLocation,
	const FVector& HookVelocity,
	const FTowHookMotion& Hook,
	const TConstArrayView<FTrackGroundSample> Samples,
	const float Seconds)
{
	using namespace TowedCarriageSolverPrivate;
	M_Velocity.Z -= GravityAcceleration * Seconds;
	M_AngularVelocity *= FMath::Exp(-AngularDamping * Seconds);
	UpdateSteering(HookVelocity, Seconds);

	FContacts Contacts;
	PrepareContacts(Samples, Seconds, Contacts);
	const FHitch Hitch = PrepareHitch(HookLocation, HookVelocity, Seconds);
	FTurnLimits TurnLimits;
	PrepareTurnLimits(Hook, HookVelocity, Samples, Seconds, TurnLimits);
	for (int32 Iteration = 0; Iteration < NumIterations; ++Iteration)
	{
		for (FTurnLimit& Limit : TurnLimits)
		{
			SolveTurnLimit(Limit);
		}
		for (FContact& Contact : Contacts)
		{
			SolveContact(Contact);
		}
		// Last, because the eye never leaves the hook.
		SolveHitch(Hitch);
	}
	for (const FContact& Contact : Contacts)
	{
		FWheel& Wheel = M_Wheels[Contact.WheelIndex];
		Wheel.LoadShare = Contact.NormalImpulse / (Wheel.RestLoad * Seconds);
	}

	M_Velocity = M_Velocity.GetClampedToMaxSize(FastestSpeed);
	M_AngularVelocity = M_AngularVelocity.GetClampedToMaxSize(FastestSpin);
	M_Location += M_Velocity * Seconds;
	const double Angle = M_AngularVelocity.Size() * Seconds;
	if (Angle > UE_DOUBLE_SMALL_NUMBER)
	{
		M_Rotation = (FQuat(M_AngularVelocity.GetSafeNormal(), Angle) * M_Rotation).GetNormalized();
	}
	// What is left of the error in place is far below a centimetre; the eye is simply put on the hook.
	FVector Error = HookLocation - (M_Location + M_Rotation.RotateVector(M_Eye));
	if (M_DrawbarPlay > 0.f)
	{
		Error.Z -= FMath::Clamp(Error.Z, -static_cast<double>(M_DrawbarPlay), static_cast<double>(M_DrawbarPlay));
	}
	M_Location += Error;
}

void FTowedCarriageSolver::UpdateSteering(const FVector& HookVelocity, const float Seconds)
{
	using namespace TowedCarriageSolverPrivate;
	// The drawbar points where the hook goes. The wheels of its axle come along with it while they roll.
	const FVector Along = M_Rotation.GetForwardVector();
	const FVector Right = M_Rotation.GetRightVector();
	const double Distance = HookVelocity.Size2D() * Seconds;
	if (HookVelocity.Size2D() < SlowestReverse)
	{
		return;
	}
	double Forwards = FVector::DotProduct(HookVelocity, Along);
	double Sideways = FVector::DotProduct(HookVelocity, Right);
	if (Forwards < 0.0)
	{
		Forwards = -Forwards;
		Sideways = -Sideways;
	}
	const float MaxAngle = FMath::DegreesToRadians(M_Tuning.MaxSteerDegrees);
	const float Wanted = FMath::Clamp(static_cast<float>(FMath::Atan2(Sideways, Forwards)), -MaxAngle, MaxAngle);
	M_SteerAngle = FMath::Lerp(M_SteerAngle, Wanted, 1.f - FMath::Exp(static_cast<float>(-Distance / SteerFollowDistance)));
}

void FTowedCarriageSolver::PrepareContacts(
	const TConstArrayView<FTrackGroundSample> Samples, const float Seconds, FContacts& OutContacts)
{
	using namespace TowedCarriageSolverPrivate;
	const FVector Up = M_Rotation.GetUpVector();
	for (int32 WheelIndex = 0; WheelIndex < M_NumWheels; ++WheelIndex)
	{
		FWheel& Wheel = M_Wheels[WheelIndex];
		Wheel.LoadShare = 0.f;
		const FTrackGroundSample& Sample = Samples[WheelIndex];
		if (not Sample.bHasGround)
		{
			continue;
		}
		FContact Contact;
		Contact.WheelIndex = WheelIndex;
		Contact.Normal = Sample.Normal;
		Wheel.GroundNormal = Sample.Normal;
		Contact.Arm = GetContactArm(Wheel);
		const float Pressed = static_cast<float>(FVector::DotProduct(Sample.Point - (M_Location + Contact.Arm), Sample.Normal));
		// At rest the spring is already pressed in by the weight on it; the wheel lifts off when that is used up.
		const float Length = Pressed + Wheel.RestLoad / Wheel.Stiffness;
		if (Length <= 0.f)
		{
			continue;
		}
		float Stiffness = Wheel.Stiffness;
		if (Pressed > M_Tuning.MaxCompression)
		{
			Stiffness *= 1.f + (StopStiffnessScale - 1.f) * (Pressed - M_Tuning.MaxCompression) / Length;
		}
		const FVector Axle = M_Rotation.RotateVector(Wheel.bSteered
			? FQuat(FVector::UpVector, M_SteerAngle).GetRightVector() : FVector::RightVector);
		Contact.Sideways = (Axle - Sample.Normal * FVector::DotProduct(Axle, Sample.Normal)).GetSafeNormal();
		if (Contact.Sideways.IsZero())
		{
			continue;
		}
		Contact.Forwards = FVector::CrossProduct(Contact.Sideways, Sample.Normal);
		// A spring worked out for the end of the step, so that a stiff one cannot blow up.
		Contact.Softness = 1.f / (Seconds * (Wheel.Damping + Seconds * Stiffness));
		Contact.Bias = Length * Seconds * Stiffness * Contact.Softness;
		Contact.LargestImpulse = Wheel.RestLoad * MaxLoadScale * Seconds;
		const float HullMass = GetEffectiveMass(Contact.Arm, Sample.Normal);
		Contact.NormalMass = 1.f / (1.f / HullMass + Contact.Softness);
		Contact.SidewaysMass = GetEffectiveMass(Contact.Arm, Contact.Sideways);
		Contact.ForwardsMass = GetEffectiveMass(Contact.Arm, Contact.Forwards);
		OutContacts.Add(Contact);
	}
}

FTowedCarriageSolver::FHitch FTowedCarriageSolver::PrepareHitch(
	const FVector& HookLocation, const FVector& HookVelocity, const float Seconds) const
{
	using namespace TowedCarriageSolverPrivate;
	FHitch Hitch;
	Hitch.Arm = M_Rotation.RotateVector(M_Eye);
	const FVector HookNow = HookLocation - HookVelocity * Seconds;
	FVector Error = HookNow - (M_Location + Hitch.Arm);
	if (M_DrawbarPlay > 0.f)
	{
		Hitch.bHoldsHeight = FMath::Abs(Error.Z) >= M_DrawbarPlay;
		Error.Z -= FMath::Clamp(Error.Z, -static_cast<double>(M_DrawbarPlay), static_cast<double>(M_DrawbarPlay));
	}
	Hitch.WantedVelocity = HookVelocity + (Error * (PlaceCorrection / Seconds)).GetClampedToMaxSize(FastestCorrection);

	// How the eye answers to a push in each direction.
	FMatrix Answer = FMatrix::Identity;
	const FVector Axes[] = {FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector};
	for (int32 Column = 0; Column < 3; ++Column)
	{
		const FVector Turned = FVector::CrossProduct(
			ApplyInverseInertia(FVector::CrossProduct(Hitch.Arm, Axes[Column])), Hitch.Arm) + Axes[Column];
		for (int32 Row = 0; Row < 3; ++Row)
		{
			Answer.M[Column][Row] = Turned[Row];
		}
	}
	if (not Hitch.bHoldsHeight)
	{
		Answer.M[0][2] = Answer.M[1][2] = Answer.M[2][0] = Answer.M[2][1] = 0.0;
		Answer.M[2][2] = 1.0;
	}
	Hitch.InverseMass = Answer.Inverse();
	return Hitch;
}

FTowedCarriageSolver::FTurnLimit FTowedCarriageSolver::MakeTurnLimit(
	const FVector& Axis, const float WantedRate, const float MaxImpulse) const
{
	FTurnLimit Limit;
	Limit.Axis = Axis;
	Limit.WantedRate = WantedRate;
	Limit.MaxImpulse = MaxImpulse;
	Limit.TurnAnswer = ApplyInverseInertia(Axis);
	Limit.Mass = 1.f / FMath::Max(static_cast<float>(FVector::DotProduct(Axis, Limit.TurnAnswer)), UE_SMALL_NUMBER);
	return Limit;
}

FTowedCarriageSolver::FTurnLimit FTowedCarriageSolver::MakeSwingLimit(
	const FVector& Axis, const float WantedRate, const float MaxImpulse) const
{
	FTurnLimit Limit = MakeTurnLimit(Axis, WantedRate, MaxImpulse);
	const FVector Swing = FVector::CrossProduct(Axis, -M_Rotation.RotateVector(M_Eye));
	Limit.Mass += static_cast<float>(Swing.SizeSquared());
	Limit.TurnAnswer = Axis / Limit.Mass;
	Limit.SpeedAnswer = Swing / Limit.Mass;
	return Limit;
}

void FTowedCarriageSolver::PrepareTurnLimits(
	const FTowHookMotion& Hook,
	const FVector& HookVelocity,
	const TConstArrayView<FTrackGroundSample> Samples,
	const float Seconds,
	FTurnLimits& OutLimits) const
{
	using namespace TowedCarriageSolverPrivate;
	const float Angle = GetYawAngle(Hook.Backwards);
	const float Side = Angle >= 0.f ? 1.f : -1.f;
	// About the upright of the gun itself. The trail hangs high on the hook, and a push about the vertical would roll it over.
	const FVector Upright = M_Rotation.GetUpVector();
	const float MaxYaw = FMath::DegreesToRadians(M_Tuning.MaxYawDegrees);
	const float ReverseSpeed = static_cast<float>(FVector::DotProduct(HookVelocity, Hook.Backwards));
	// The closer the trail comes to the truck, the slower it may close in; at the stop it is taken along.
	const float ClosingRate = FMath::Max((MaxYaw - FMath::Abs(Angle)) * StopEasePerSecond, -FastestTurnCorrection);
	OutLimits.Add(MakeSwingLimit(Upright * -Side, -Side * Hook.YawRate - ClosingRate, MAX_flt));
	if (ReverseSpeed > SlowestReverse && FMath::Abs(Angle) > SmallestAngle)
	{
		const float Rate = FMath::Abs(Angle) * M_Tuning.ReverseStraightening * ReverseSpeed / CentimetresPerMetre;
		const float LargestPush = ReversePushShare * GravityAcceleration * M_DrawbarLength * Seconds;
		OutLimits.Add(MakeSwingLimit(Upright * -Side, -Side * Hook.YawRate + Rate, LargestPush));
	}

	// The same up and down. Hanging straight down there is no left or right any more, so the gun is stopped long before that.
	const FVector Trail = M_Rotation.GetForwardVector() * M_AwayFromTruck;
	const FVector RaiseAxis = FVector::CrossProduct(Trail, FVector::UpVector).GetSafeNormal();
	const float Slope = static_cast<float>(FMath::Asin(FMath::Clamp(Trail.Z, -1.0, 1.0)));
	const float MaxPitch = FMath::DegreesToRadians(M_Tuning.MaxPitchDegrees);
	if (not RaiseAxis.IsZero() && FMath::Abs(Slope) > MaxPitch * 0.5f)
	{
		const float PitchRate = FMath::Max((MaxPitch - FMath::Abs(Slope)) * StopEasePerSecond, -FastestTurnCorrection);
		OutLimits.Add(MakeSwingLimit(RaiseAxis * (Slope < 0.f ? 1.f : -1.f), -PitchRate, MAX_flt));
	}

	FVector GroundUp = FVector::ZeroVector;
	for (const FTrackGroundSample& Sample : Samples.Left(M_NumWheels))
	{
		GroundUp += Sample.bHasGround ? Sample.Normal : FVector::UpVector;
	}
	GroundUp = GroundUp.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	// Only leaning over its wheels counts; the pitch comes from the height of the hook.
	const FVector Along = M_Rotation.GetForwardVector();
	const FVector LevelUp = (GroundUp - Along * FVector::DotProduct(GroundUp, Along)).GetSafeNormal();
	const FVector Up = M_Rotation.GetUpVector();
	const float MaxLean = FMath::DegreesToRadians(M_Tuning.MaxLeanDegrees);
	const float Lean = static_cast<float>(FMath::Acos(FMath::Clamp(FVector::DotProduct(Up, LevelUp), -1.0, 1.0)));
	if (Lean > MaxLean && not LevelUp.IsZero())
	{
		const FVector Axis = FVector::CrossProduct(Up, LevelUp).GetSafeNormal(UE_SMALL_NUMBER, Along);
		OutLimits.Add(MakeTurnLimit(Axis,
			FMath::Min((Lean - MaxLean) * PlaceCorrection / Seconds, FastestTurnCorrection), MAX_flt));
	}
}

void FTowedCarriageSolver::SolveContact(FContact& Contact)
{
	const FVector Velocity = GetPointVelocity(Contact.Arm);
	const float Leaving = static_cast<float>(FVector::DotProduct(Velocity, Contact.Normal));
	const float NormalChange = -Contact.NormalMass * (Leaving - Contact.Bias + Contact.Softness * Contact.NormalImpulse);
	const float LastNormal = Contact.NormalImpulse;
	Contact.NormalImpulse = FMath::Clamp(Contact.NormalImpulse + NormalChange, 0.f, Contact.LargestImpulse);
	ApplyImpulse(Contact.Arm, Contact.Normal * (Contact.NormalImpulse - LastNormal));

	const float LargestSideways = Contact.NormalImpulse * M_Tuning.SidewaysGrip;
	const float Sliding = static_cast<float>(FVector::DotProduct(GetPointVelocity(Contact.Arm), Contact.Sideways));
	const float LastSideways = Contact.SidewaysImpulse;
	Contact.SidewaysImpulse = FMath::Clamp(LastSideways - Sliding * Contact.SidewaysMass, -LargestSideways, LargestSideways);
	ApplyImpulse(Contact.Arm, Contact.Sideways * (Contact.SidewaysImpulse - LastSideways));

	const float LargestForwards = Contact.NormalImpulse * M_Tuning.RollingResistance;
	const float Rolling = static_cast<float>(FVector::DotProduct(GetPointVelocity(Contact.Arm), Contact.Forwards));
	const float LastForwards = Contact.ForwardsImpulse;
	Contact.ForwardsImpulse = FMath::Clamp(LastForwards - Rolling * Contact.ForwardsMass, -LargestForwards, LargestForwards);
	ApplyImpulse(Contact.Arm, Contact.Forwards * (Contact.ForwardsImpulse - LastForwards));
}

void FTowedCarriageSolver::SolveHitch(const FHitch& Hitch)
{
	FVector Missing = Hitch.WantedVelocity - GetPointVelocity(Hitch.Arm);
	if (not Hitch.bHoldsHeight)
	{
		Missing.Z = 0.0;
	}
	ApplyImpulse(Hitch.Arm, Hitch.InverseMass.TransformVector(Missing));
}

void FTowedCarriageSolver::SolveTurnLimit(FTurnLimit& Limit)
{
	const float Rate = static_cast<float>(FVector::DotProduct(M_AngularVelocity, Limit.Axis));
	const float LastImpulse = Limit.Impulse;
	Limit.Impulse = FMath::Clamp(LastImpulse + (Limit.WantedRate - Rate) * Limit.Mass, Limit.MinImpulse, Limit.MaxImpulse);
	M_AngularVelocity += Limit.TurnAnswer * (Limit.Impulse - LastImpulse);
	M_Velocity += Limit.SpeedAnswer * (Limit.Impulse - LastImpulse);
}

FVector FTowedCarriageSolver::ApplyInverseInertia(const FVector& WorldVector) const
{
	return M_Rotation.RotateVector(M_Rotation.UnrotateVector(WorldVector) * M_InverseInertia);
}

float FTowedCarriageSolver::GetEffectiveMass(const FVector& Arm, const FVector& Direction) const
{
	const FVector Turn = FVector::CrossProduct(Arm, Direction);
	return static_cast<float>(1.0 / (1.0 + FVector::DotProduct(Turn, ApplyInverseInertia(Turn))));
}

FVector FTowedCarriageSolver::GetPointVelocity(const FVector& Arm) const
{
	return M_Velocity + FVector::CrossProduct(M_AngularVelocity, Arm);
}

void FTowedCarriageSolver::ApplyImpulse(const FVector& Arm, const FVector& Impulse)
{
	M_Velocity += Impulse;
	M_AngularVelocity += ApplyInverseInertia(FVector::CrossProduct(Arm, Impulse));
}
