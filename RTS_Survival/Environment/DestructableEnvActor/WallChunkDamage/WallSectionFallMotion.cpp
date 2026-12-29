// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WallSectionFallMotion.h"

namespace WallSectionFallMotionConstants
{
	constexpr float StepSeconds = 1.f / 60.f;
	constexpr float Gravity = 980.f;
	constexpr float MaxSpeed = 1500.f;
	// While it cracks a loose section sags this far, in jerks.
	constexpr float SagCm = 7.f;
	constexpr int32 SagJerks = 3;
	constexpr float ShudderCm = 0.8f;
	// The upper pieces go this much later than the lowest.
	constexpr float LooseCascadeSeconds = 0.32f;
	constexpr float OverheadCascadeSeconds = 0.16f;
	constexpr float PushedCascadeSeconds = 0.08f;
	// Lean at which the pieces of a toppling wall part, radians.
	constexpr float PartLeanMin = 0.2f;
	constexpr float PartLeanMax = 0.5f;
	constexpr float StartLean = 0.03f;
	constexpr float StartLeanSpeed = 0.26f;
	// Quicker than a real wall of that height: the camera is far away and the stump sinks meanwhile.
	constexpr float TopplePull = 2.6f;
	// Speed left after a piece hits the ground.
	constexpr float SlideShare = 0.35f;
	constexpr float SlideDrag = 0.9f;
	// How a piece on its edge falls flat.
	constexpr float FlattenPull = 7.5f;
	constexpr float FlattenStart = 0.4f;
	constexpr float FlattenMaxSpeed = 4.5f;
	constexpr float FlatAngle = 0.09f;
	constexpr float SlamAngle = 0.6f;
	// Rubble under a lying piece: it presses in a little.
	constexpr float PressShare = 0.12f;
	constexpr float LieMin = 0.8f;
	constexpr float LieMax = 1.7f;
	constexpr float SinkSeconds = 1.3f;
	constexpr float SinkSpare = 25.f;
	constexpr float LongestFall = 6.f;
	// A piece keeps this much faster than the hull behind it.
	constexpr float PushLead = 1.12f;
	constexpr float HullReachShare = 0.55f;
	// A piece on a tank: it hardly bounces, rubs, and is worked off the roof to the nearer side.
	constexpr float SlideOffSpeed = 320.f;
	constexpr float SlideOffPull = 1100.f;
	constexpr float HullBounce = 0.12f;
	constexpr float HullRub = 0.3f;
	constexpr float HullSpinShare = 0.98f;
	// A slab that stands on its edge on a tank topples this much sooner than by its weight alone, radians per second squared.
	constexpr float HullTopplePull = 12.f;
	constexpr float HullMaxSpin = 5.f;
	constexpr float HullPressOut = 0.3f;
	constexpr float HullMaxPressOut = 7.f;
	// Brick does not stand on steel: the foot of a slab on its edge breaks away at this speed, up to this share of its length.
	constexpr float CrumbleSpeed = 300.f;
	constexpr float CrumbleMaxShare = 0.6f;
}

FBox FWallSectionFallMotion::FPiece::GetBox() const
{
	return FBox(-HalfSize, HalfSize).TransformBy(FTransform(Rotation, Centre));
}

void FWallSectionFallMotion::Start(const TConstArrayView<FBox> Pieces, const TConstArrayView<float> GroundZ, const FSetup& Setup)
{
	using namespace WallSectionFallMotionConstants;
	M_Kind = Setup.Kind;
	M_Random.Initialize(Setup.Seed);
	M_Scale = Setup.Wall.GetScale3D();
	M_Direction = Setup.Direction.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	M_Axis = FVector::CrossProduct(FVector::UpVector, M_Direction).GetSafeNormal();
	M_PushVelocity = Setup.PushVelocity;
	M_CrackSeconds = Setup.CrackSeconds;
	M_Seconds = 0.f;
	M_Pending = 0.f;
	M_Lean = 0.f;
	M_LeanSpeed = 0.f;
	M_Pieces.Reset();
	FBox All(ForceInit);
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		FPiece& Piece = M_Pieces.AddDefaulted_GetRef();
		Piece.HalfSize = Pieces[Index].GetExtent() * M_Scale.GetAbs();
		Piece.LocalCentre = Pieces[Index].GetCenter();
		Piece.Centre = Setup.Wall.TransformPosition(Piece.LocalCentre);
		Piece.Rotation = Setup.Wall.GetRotation();
		Piece.GroundZ = GroundZ.IsValidIndex(Index) ? GroundZ[Index] : static_cast<float>(Piece.GetBox().Min.Z);
		Piece.LieSeconds = M_Random.FRandRange(LieMin, LieMax);
		All += Piece.GetBox();
	}
	if (M_Pieces.IsEmpty())
	{
		return;
	}
	M_Height = FMath::Max(150.f, static_cast<float>(All.GetSize().Z));
	const FVector Middle = All.GetCenter();
	// The foot on the side it falls to; the box of a long wall that stands askew is deeper than the wall.
	const double Foot = FMath::Min(30., FMath::Min(All.GetExtent().X, All.GetExtent().Y));
	M_Pivot = FVector(Middle.X, Middle.Y, All.Min.Z) + M_Direction * Foot;
	const float Cascade = M_Kind == EWallFallKind::Loose ? LooseCascadeSeconds
	                      : M_Kind == EWallFallKind::Overhead ? OverheadCascadeSeconds : PushedCascadeSeconds;
	for (FPiece& Piece : M_Pieces)
	{
		if (M_Kind == EWallFallKind::Toppled)
		{
			Piece.ReleaseAt = M_Random.FRandRange(PartLeanMin, PartLeanMax);
			continue;
		}
		const float Up = static_cast<float>((Piece.Centre.Z - All.Min.Z) / M_Height);
		Piece.ReleaseAt = M_CrackSeconds + Cascade * (Up + M_Random.FRandRange(0.f, 0.3f));
	}
}

void FWallSectionFallMotion::Release(FPiece& Piece)
{
	const FVector Aside = M_Axis;
	Piece.bIsLoose = true;
	switch (M_Kind)
	{
	case EWallFallKind::Loose:
		Piece.Velocity = M_Direction * M_Random.FRandRange(35.f, 130.f) + Aside * M_Random.FRandRange(-35.f, 35.f);
		Piece.Spin = M_Axis * M_Random.FRandRange(0.3f, 1.1f) + M_Random.GetUnitVector() * 0.35f;
		return;
	case EWallFallKind::Overhead:
		Piece.Velocity = M_Direction * M_Random.FRandRange(20.f, 90.f) + Aside * M_Random.FRandRange(-60.f, 60.f);
		Piece.Spin = M_Axis * M_Random.FRandRange(-0.5f, 0.9f) + M_Random.GetUnitVector() * 0.5f;
		return;
	case EWallFallKind::Pushed:
		Piece.Velocity = M_PushVelocity * M_Random.FRandRange(1.05f, 1.3f) + M_Direction * M_Random.FRandRange(40.f, 110.f)
			+ Aside * M_Random.FRandRange(-70.f, 70.f);
		Piece.Velocity.Z += M_Random.FRandRange(10.f, 90.f);
		Piece.Spin = M_Axis * M_Random.FRandRange(0.9f, 2.f) + M_Random.GetUnitVector() * 0.5f;
		return;
	default:
		// It keeps the speed the whole wall had there.
		Piece.Velocity = FVector::CrossProduct(M_Axis * M_LeanSpeed, Piece.Centre - M_Pivot)
			+ Aside * M_Random.FRandRange(-45.f, 45.f);
		Piece.Spin = M_Axis * (M_LeanSpeed * M_Random.FRandRange(0.8f, 1.5f)) + M_Random.GetUnitVector() * 0.3f;
	}
}

void FWallSectionFallMotion::StepTopple()
{
	using namespace WallSectionFallMotionConstants;
	const float Before = M_Lean;
	if (M_Seconds < M_CrackSeconds)
	{
		// Leans slowly for all to see, then goes.
		M_LeanSpeed = StartLeanSpeed * FMath::Square(M_Seconds / M_CrackSeconds);
	}
	else
	{
		M_LeanSpeed = FMath::Max(M_LeanSpeed, StartLeanSpeed)
			+ TopplePull * Gravity / M_Height * FMath::Sin(M_Lean + StartLean) * StepSeconds;
	}
	M_Lean += M_LeanSpeed * StepSeconds;
	const FQuat Turn(M_Axis, M_Lean - Before);
	for (FPiece& Piece : M_Pieces)
	{
		if (Piece.bIsLoose || GetHasLanded(UE_PTRDIFF_TO_INT32(&Piece - M_Pieces.GetData())))
		{
			continue;
		}
		Piece.Centre = M_Pivot + Turn.RotateVector(Piece.Centre - M_Pivot);
		Piece.Rotation = Turn * Piece.Rotation;
		if (M_Lean >= Piece.ReleaseAt)
		{
			Release(Piece);
		}
	}
}

void FWallSectionFallMotion::PushAhead(FPiece& Piece, const FWallFallHull& Hull)
{
	using namespace WallSectionFallMotionConstants;
	const FBox Box = Piece.GetBox();
	const FVector Reach = Box.GetExtent() * HullReachShare;
	const FVector Offset = Piece.Centre - Hull.Centre;
	const double Flat = FMath::Max(Reach.X, Reach.Y);
	const bool bIsClear = FMath::Abs(Offset | Hull.Forward) > Hull.HalfSize.X + Flat
		|| FMath::Abs(Offset | FVector::CrossProduct(FVector::UpVector, Hull.Forward)) > Hull.HalfSize.Y + Flat
		|| Box.Min.Z > Hull.Centre.Z + Hull.HalfSize.Z || Box.Max.Z < Hull.Centre.Z - Hull.HalfSize.Z;
	if (bIsClear)
	{
		return;
	}
	const double Wanted = Hull.Velocity.Size2D() * PushLead;
	const FVector Way = Hull.Velocity.GetSafeNormal2D(UE_SMALL_NUMBER, Hull.Forward);
	Piece.Velocity += Way * FMath::Max(0., Wanted - (Piece.Velocity | Way));
}

bool FWallSectionFallMotion::GetHullContact(const FPiece& Piece, const FWallFallHull& Hull, FHullContact& OutContact)
{
	const FVector Aside = FVector::CrossProduct(FVector::UpVector, Hull.Forward);
	const auto ToHull = [&Hull, &Aside](const FVector& Point)
	{
		const FVector Offset = Point - Hull.Centre;
		return FVector(Offset | Hull.Forward, Offset | Aside, Offset.Z);
	};
	// Corners, middles of the edges and sides, and the middle: enough for pieces of about the size of the tank.
	FVector Sum = FVector::ZeroVector;
	FVector Deepest = FVector::ZeroVector;
	int32 Touching = 0;
	for (int32 Point = 0; Point < 27; ++Point)
	{
		const FVector Corner(Point % 3 - 1, Point / 3 % 3 - 1, Point / 9 - 1);
		const FVector World = Piece.Centre + Piece.Rotation.RotateVector(Corner * Piece.HalfSize);
		const FVector Depth = Hull.HalfSize - ToHull(World).GetAbs();
		if (Depth.GetMin() <= 0.)
		{
			continue;
		}
		Sum += World;
		// Height counts from the roof: a point under the middle of the tank is deeper, not shallower.
		Deepest = Deepest.ComponentMax(FVector(Depth.X, Depth.Y, Hull.HalfSize.Z - ToHull(World).Z));
		++Touching;
	}
	if (Touching == 0)
	{
		return false;
	}
	OutContact.Point = Sum / Touching;
	const FVector Middle = ToHull(Piece.Centre);
	if (Middle.Z >= Hull.HalfSize.Z)
	{
		OutContact.Normal = FVector::UpVector;
		OutContact.Depth = Deepest.Z;
	}
	else if (Deepest.Y <= Deepest.X)
	{
		OutContact.Normal = Aside * (Middle.Y >= 0. ? 1. : -1.);
		OutContact.Depth = Deepest.Y;
	}
	else
	{
		OutContact.Normal = Hull.Forward * (Middle.X >= 0. ? 1. : -1.);
		OutContact.Depth = Deepest.X;
	}
	OutContact.Side = Aside * (Middle.Y >= 0. ? 1. : -1.);
	return true;
}

double FWallSectionFallMotion::CrumbleFoot(FPiece& Piece, const double Wanted) const
{
	using namespace WallSectionFallMotionConstants;
	// The side of the box that stands the most upright.
	const FVector Up = Piece.Rotation.UnrotateVector(FVector::UpVector);
	const FVector Heights = Up.GetAbs() * Piece.HalfSize;
	const int32 Axis = Heights.X >= Heights.Y && Heights.X >= Heights.Z ? 0 : Heights.Y >= Heights.Z ? 1 : 2;
	const double Whole = 2. * Piece.HalfSize[Axis] + Piece.Crumbled;
	const double Gone = FMath::Clamp(Wanted, 0., FMath::Max(0., Whole * CrumbleMaxShare - Piece.Crumbled));
	FVector Shift = FVector::ZeroVector;
	Shift[Axis] = (Up[Axis] >= 0. ? 0.5 : -0.5) * Gone;
	Piece.HalfSize[Axis] -= 0.5 * Gone;
	Piece.LocalCentre += Shift / M_Scale;
	Piece.Centre += Piece.Rotation.RotateVector(Shift);
	Piece.Crumbled += Gone;
	return Gone;
}

void FWallSectionFallMotion::KeepOffHull(const int32 Index, const FWallFallHull& Hull, TArray<FWallFallHit>& OutHits)
{
	using namespace WallSectionFallMotionConstants;
	FPiece& Piece = M_Pieces[Index];
	if (M_Kind == EWallFallKind::Pushed)
	{
		PushAhead(Piece, Hull);
		return;
	}
	FHullContact Contact;
	if (not GetHullContact(Piece, Hull, Contact))
	{
		return;
	}
	const FVector Arm = Contact.Point - Piece.Centre;
	const FVector Size = Piece.HalfSize * Piece.HalfSize;
	// Of a solid block, for a mass of one.
	const FVector InverseInertia(3. / (Size.Y + Size.Z), 3. / (Size.X + Size.Z), 3. / (Size.X + Size.Y));
	const auto GetTurn = [&Piece, &Arm, &InverseInertia](const FVector& Push)
	{
		return Piece.Rotation.RotateVector(Piece.Rotation.UnrotateVector(FVector::CrossProduct(Arm, Push)) * InverseInertia);
	};
	const auto Strike = [&Piece, &GetTurn](const FVector& Push)
	{
		Piece.Velocity += Push;
		Piece.Spin += GetTurn(Push);
	};
	const auto GetGive = [&Arm, &GetTurn](const FVector& Way)
	{
		return 1. + (FVector::CrossProduct(GetTurn(Way), Arm) | Way);
	};
	const FVector Meeting = Piece.Velocity + FVector::CrossProduct(Piece.Spin, Arm) - Hull.Velocity;
	const bool bIsOnRoof = Contact.Normal.Z > 0.;
	const double Stands = bIsOnRoof ? FMath::Clamp(4. * -Arm.Z / Piece.HalfSize.GetMax() - 1.4, 0., 1.) : 0.;
	const double Crumbles = CrumbleFoot(Piece, CrumbleSpeed * Stands * StepSeconds);
	// It comes down as fast as its foot breaks away.
	const double Into = -(Meeting | Contact.Normal) - Crumbles / StepSeconds;
	if (not Piece.bHasHitHull)
	{
		Piece.bHasHitHull = true;
		constexpr bool bOnHull = true;
		constexpr bool bIsSlam = false;
		OutHits.Add({Index, bOnHull, bIsSlam, static_cast<float>(FMath::Max(0., Into))});
	}
	if (Into > 0.)
	{
		const double Hit = (1. + HullBounce) * Into / GetGive(Contact.Normal);
		const FVector Rub = Meeting + Contact.Normal * Into;
		const FVector RubWay = Rub.GetSafeNormal();
		Strike(Contact.Normal * Hit);
		Strike(-RubWay * FMath::Min(HullRub * Hit, Rub.Size() / GetGive(RubWay)));
	}
	if (bIsOnRoof)
	{
		const double SideSpeed = Piece.Velocity | Contact.Side;
		Piece.Velocity += Contact.Side * FMath::Clamp(SlideOffSpeed - SideSpeed, 0., static_cast<double>(SlideOffPull * StepSeconds));
		// The way its top already goes; from the point of contact it would be righted, as that moves to the side it leans to.
		const FVector Leans = FVector::CrossProduct(Piece.Spin, FVector::UpVector).GetSafeNormal2D(0.01, Contact.Side);
		Piece.Spin += FVector::CrossProduct(FVector::UpVector, Leans) * (HullTopplePull * Stands * StepSeconds);
	}
	Piece.Spin = (Piece.Spin * HullSpinShare).GetClampedToMaxSize(HullMaxSpin);
	Piece.Centre += Contact.Normal * FMath::Min(FMath::Max(0., Contact.Depth - Crumbles) * HullPressOut, static_cast<double>(HullMaxPressOut));
}

void FWallSectionFallMotion::StepFlying(const int32 Index, const TConstArrayView<FWallFallHull> Hulls, TArray<FWallFallHit>& OutHits)
{
	using namespace WallSectionFallMotionConstants;
	FPiece& Piece = M_Pieces[Index];
	Piece.Velocity.Z -= Gravity * StepSeconds;
	Piece.Velocity = Piece.Velocity.GetClampedToMaxSize(MaxSpeed);
	for (const FWallFallHull& Hull : Hulls)
	{
		KeepOffHull(Index, Hull, OutHits);
	}
	Piece.Centre += Piece.Velocity * StepSeconds;
	const float Turn = static_cast<float>(Piece.Spin.Size()) * StepSeconds;
	if (Turn > UE_KINDA_SMALL_NUMBER)
	{
		Piece.Rotation = FQuat(Piece.Spin.GetSafeNormal(), Turn) * Piece.Rotation;
	}
	if (Piece.GetBox().Min.Z > Piece.GroundZ && M_Seconds < LongestFall)
	{
		return;
	}
	const float Speed = static_cast<float>(FMath::Max(0., -Piece.Velocity.Z));
	Piece.LandedAt = M_Seconds;
	Piece.Velocity = FVector(Piece.Velocity.X, Piece.Velocity.Y, 0.) * SlideShare;
	Piece.FlattenSpeed = FlattenStart;
	constexpr bool bOnHull = false;
	constexpr bool bIsSlam = false;
	OutHits.Add({Index, bOnHull, bIsSlam, Speed});
}

void FWallSectionFallMotion::StepLying(const int32 Index, TArray<FWallFallHit>& OutHits)
{
	using namespace WallSectionFallMotionConstants;
	FPiece& Piece = M_Pieces[Index];
	const float Lies = M_Seconds - Piece.LandedAt;
	Piece.Centre += Piece.Velocity * StepSeconds;
	Piece.Velocity *= SlideDrag;
	if (not Piece.bIsFlat)
	{
		// The thin side ends up on top.
		const FVector Thin = Piece.HalfSize.X <= Piece.HalfSize.Y && Piece.HalfSize.X <= Piece.HalfSize.Z ? FVector::ForwardVector
		                     : Piece.HalfSize.Y <= Piece.HalfSize.Z ? FVector::RightVector : FVector::UpVector;
		FVector Face = Piece.Rotation.RotateVector(Thin);
		Face = Face.Z < 0. ? -Face : Face;
		const float Angle = static_cast<float>(FMath::Acos(FMath::Clamp(Face.Z, 0., 1.)));
		if (Angle <= FlatAngle)
		{
			Piece.bIsFlat = true;
		}
		else
		{
			Piece.FlattenSpeed = FMath::Min(FlattenMaxSpeed, Piece.FlattenSpeed + FlattenPull * FMath::Cos(Angle * 0.8f) * StepSeconds);
			const float Turn = FMath::Min(Piece.FlattenSpeed * StepSeconds, Angle);
			// Balanced exactly on its edge it goes the way the wall fell.
			const FVector Axis = FVector::CrossProduct(Face, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, M_Axis);
			const bool bSlams = Angle - Turn <= FlatAngle && Piece.FlattenSpeed > SlamAngle * 2.f;
			if (bSlams)
			{
				const FVector Across = Piece.Rotation.UnrotateVector(FVector::CrossProduct(Axis, Face)).GetAbs();
				const double Reach = 2. * (Across | Piece.HalfSize);
				constexpr bool bOnHull = false;
				constexpr bool bIsSlam = true;
				OutHits.Add({Index, bOnHull, bIsSlam, static_cast<float>(Piece.FlattenSpeed * Reach)});
			}
			Piece.Rotation = FQuat(Axis, Turn) * Piece.Rotation;
		}
	}
	const double HalfHeight = Piece.GetBox().GetExtent().Z;
	const double Rest = Piece.GroundZ + HalfHeight * (1. - PressShare);
	// Up at once would be a jump.
	Piece.Centre.Z = Piece.Centre.Z < Rest ? FMath::Min(Rest, Piece.Centre.Z + 9.) : Rest;
	const float Sunk = FMath::Clamp((Lies - Piece.LieSeconds) / SinkSeconds, 0.f, 1.f);
	Piece.SinkDepth = FMath::Square(Sunk) * static_cast<float>(HalfHeight * 2. + SinkSpare);
}

void FWallSectionFallMotion::Step(const TConstArrayView<FWallFallHull> Hulls, TArray<FWallFallHit>& OutHits)
{
	M_Seconds += WallSectionFallMotionConstants::StepSeconds;
	if (M_Kind == EWallFallKind::Toppled)
	{
		StepTopple();
	}
	for (int32 Index = 0; Index < M_Pieces.Num(); ++Index)
	{
		FPiece& Piece = M_Pieces[Index];
		if (GetHasLanded(Index))
		{
			StepLying(Index, OutHits);
			continue;
		}
		if (not Piece.bIsLoose && M_Kind != EWallFallKind::Toppled && M_Seconds >= Piece.ReleaseAt)
		{
			Release(Piece);
		}
		if (Piece.bIsLoose)
		{
			StepFlying(Index, Hulls, OutHits);
		}
	}
}

void FWallSectionFallMotion::Advance(const float DeltaSeconds, const TConstArrayView<FWallFallHull> Hulls, TArray<FWallFallHit>& OutHits)
{
	using namespace WallSectionFallMotionConstants;
	constexpr float LongestFrame = 0.25f;
	M_Pending += FMath::Min(DeltaSeconds, LongestFrame);
	while (M_Pending >= StepSeconds)
	{
		M_Pending -= StepSeconds;
		Step(Hulls, OutHits);
	}
}

FTransform FWallSectionFallMotion::GetMeshTransform(const int32 Piece) const
{
	using namespace WallSectionFallMotionConstants;
	const FPiece& Body = M_Pieces[Piece];
	FVector Middle = Body.Centre - FVector(0., 0., Body.SinkDepth);
	if (not Body.bIsLoose && M_CrackSeconds > 0.f)
	{
		const float Share = FMath::Min(1.f, M_Seconds / M_CrackSeconds);
		const float Shudder = ShudderCm * Share;
		Middle += M_Direction * (Shudder * FMath::Sin(M_Seconds * 71.f + Piece));
		if (M_Kind == EWallFallKind::Loose)
		{
			// Gives way in jerks.
			const float Jerk = Share * SagJerks;
			const float Done = FMath::FloorToFloat(Jerk) + FMath::Min(1.f, FMath::Frac(Jerk) * 4.f);
			Middle.Z -= SagCm * FMath::Min(Done / SagJerks, 1.f);
		}
	}
	return FTransform(Body.Rotation, Middle - Body.Rotation.RotateVector(Body.LocalCentre * M_Scale), M_Scale);
}

FBox FWallSectionFallMotion::GetWorldBox(const int32 Piece) const
{
	return M_Pieces[Piece].GetBox().ShiftBy(FVector(0., 0., -M_Pieces[Piece].SinkDepth));
}

bool FWallSectionFallMotion::GetIsSinking(const int32 Piece) const
{
	return GetHasLanded(Piece) && M_Seconds - M_Pieces[Piece].LandedAt >= M_Pieces[Piece].LieSeconds;
}

bool FWallSectionFallMotion::GetIsGone(const int32 Piece) const
{
	return GetHasLanded(Piece)
		&& M_Seconds - M_Pieces[Piece].LandedAt >= M_Pieces[Piece].LieSeconds + WallSectionFallMotionConstants::SinkSeconds;
}

bool FWallSectionFallMotion::GetIsDone() const
{
	for (int32 Piece = 0; Piece < M_Pieces.Num(); ++Piece)
	{
		if (not GetIsGone(Piece))
		{
			return false;
		}
	}
	return true;
}
