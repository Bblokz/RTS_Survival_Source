// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSpine.h"

namespace PurpleDeathSpine
{
	constexpr float FramesPerSecond = 30.f;
	constexpr float IdleLoopFrames = 240.f;

	// Frames of the clips, as in Source/Tools/PurpleDeathGrowth/spines/moves.py.
	constexpr float LancetPrick = 58.f;
	constexpr float LancetPrickEnd = 82.f;
	constexpr float LancetGrip = 83.f;
	constexpr float LancetGripEnd = 170.f;
	constexpr float LancetHold = 9.f;
	constexpr float LancetRetract = 39.f;
	constexpr float LancetEnd = 57.f;
	constexpr float TuskKnock = 82.f;
	constexpr float TuskKnockEnd = 157.f;
	constexpr float TuskGrind = 158.f;
	constexpr float TuskGrindEnd = 308.f;
	constexpr float TuskHold = 15.f;
	constexpr float TuskSink = 45.f;
	constexpr float TuskEnd = 81.f;
	constexpr float StandEmerged = 48.f;
	constexpr float StandIdle = 322.f;
	constexpr float StandDraw = 168.f;
	constexpr float StandAttackEnd = 246.f;
	constexpr float StandEnd = 321.f;

	constexpr float SmallBulgeOpen = 30.f;
	constexpr float SmallBulgeEnd = 60.f;
	constexpr float LargeBulgeOpen = 55.f;
	constexpr float LargeBulgeEnd = 85.f;
	constexpr float BulgeSwellEndSmall = 24.f;
	constexpr float BulgeSwellEndLarge = 45.f;

	constexpr float ScytheTurnPerSecond = 14.f;
	constexpr float QuillTurnPerSecond = 6.f;
	constexpr float StumpSinkSeconds = 3.f;
	constexpr float StumpEnd = 90.f;

	constexpr float ReachStepCm = 20.f;
	constexpr float RiseStepCm = 10.f;
	constexpr uint8 RootBit = 0x80;
	constexpr uint8 QuickBit = 0x40;

	void SerializeYaw(FArchive& Ar, float& Yaw)
	{
		uint16 Packed = FRotator::CompressAxisToShort(Yaw);
		Ar << Packed;
		Yaw = FRotator::DecompressAxisFromShort(Packed);
	}

	void SerializeNeedles(FArchive& Ar, TArray<FPurpleDeathNeedle, TInlineAllocator<FPurpleDeathSpine::NumNeedles>>& Needles)
	{
		uint8 Num = uint8(FMath::Min(Needles.Num(), FPurpleDeathSpine::NumNeedles));
		Ar << Num;
		if (Num > FPurpleDeathSpine::NumNeedles)
		{
			Ar.SetError();
			return;
		}
		Needles.SetNum(Num);
		for (FPurpleDeathNeedle& Needle : Needles)
		{
			uint8 Reach = uint8(FMath::Clamp(FMath::RoundToInt(Needle.ReachCm / ReachStepCm), 0, MAX_uint8));
			int8 Rise = int8(FMath::Clamp(FMath::RoundToInt(Needle.RiseCm / RiseStepCm), MIN_int8, MAX_int8));
			Ar << Reach << Rise;
			Needle.ReachCm = Reach * ReachStepCm;
			Needle.RiseCm = Rise * RiseStepCm;
		}
	}

	bool SerializeKind(FArchive& Ar, EPurpleDeathSpineKind& Kind, bool& bIsRoot, bool& bIsQuick)
	{
		uint8 Packed = uint8(Kind) | (bIsRoot ? RootBit : 0) | (bIsQuick ? QuickBit : 0);
		Ar << Packed;
		bIsRoot = (Packed & RootBit) != 0;
		bIsQuick = (Packed & QuickBit) != 0;
		Packed &= ~(RootBit | QuickBit);
		if (Packed >= uint8(EPurpleDeathSpineKind::Count))
		{
			Ar.SetError();
			return false;
		}
		Kind = EPurpleDeathSpineKind(Packed);
		return true;
	}

	float Share(const float Value, const float From, const float To)
	{
		return FMath::Clamp((Value - From) / FMath::Max(To - From, UE_KINDA_SMALL_NUMBER), 0.f, 1.f);
	}

	/** @return Share of the swelling of the ground before the spine breaks out. */
	float GetSwellShare(const float Age, const float Lead, const float Bulge)
	{
		const float Swell = (Age - Lead) / (Bulge - Lead);
		// At half speed from the first moment, until the swelling that begins after the lead has caught up.
		const float SlowSwell = 0.5f * Age / (Bulge - Lead);
		return Lead > 0.f ? FMath::Max(Swell, SlowSwell) : Swell;
	}

	/** @return Frame of a short one: it feels from below, breaks out, holds on and goes. */
	float GetShortFrame(const FPurpleDeathSpine& Spine, const float Age)
	{
		using namespace PurpleDeathSpineTimes;
		const bool bIsLancet = Spine.Kind == EPurpleDeathSpineKind::Lancet;
		const float Bulge = bIsLancet ? LancetBulge : TuskBulge;
		const float Leave = bIsLancet ? PurpleDeathSpineTimes::LancetRetract : PurpleDeathSpineTimes::TuskSink;
		if (Age < Bulge)
		{
			const float SinceLead = FMath::Max(Age - Spine.GetLeadSeconds(), 0.f) * FramesPerSecond;
			return bIsLancet ? FMath::Min(LancetPrick + SinceLead, LancetPrickEnd) : FMath::Min(TuskKnock + SinceLead, TuskKnockEnd);
		}
		if (Age >= Leave)
		{
			const float SinceLeave = (Age - Leave) * FramesPerSecond;
			return bIsLancet ? FMath::Min(PurpleDeathSpine::LancetRetract + SinceLeave, LancetEnd)
				: FMath::Min(PurpleDeathSpine::TuskSink + SinceLeave, TuskEnd);
		}
		const float Out = (Age - Bulge) * FramesPerSecond;
		const float Hold = bIsLancet ? LancetHold : TuskHold;
		if (Out < Hold)
		{
			return Out;
		}
		return bIsLancet ? FMath::Min(LancetGrip + Out - Hold, LancetGripEnd) : FMath::Min(TuskGrind + Out - Hold, TuskGrindEnd);
	}

	void PoseShort(const FPurpleDeathSpine& Spine, const float Age, FPurpleDeathSpinePose& Pose)
	{
		using namespace PurpleDeathSpineTimes;
		const bool bIsLancet = Spine.Kind == EPurpleDeathSpineKind::Lancet;
		const float Bulge = bIsLancet ? LancetBulge : TuskBulge;
		const float Leave = bIsLancet ? PurpleDeathSpineTimes::LancetRetract : PurpleDeathSpineTimes::TuskSink;
		const float Gone = bIsLancet ? LancetGone : TuskGone;
		const float OutFrames = (Age - Bulge) * FramesPerSecond;
		// Out stays 0 until it breaks out: before that only tips come through the ground.
		Pose.bIsSeen = Age >= Spine.GetLeadSeconds() && Age < Gone;
		Pose.Frame = GetShortFrame(Spine, Age);
		constexpr float OutQuickly = 4.f;
		Pose.Out = FMath::Min(FMath::Clamp(OutFrames / OutQuickly, 0.f, 1.f), 1.f - Share(Age, Leave, Gone));

		const float SwellEnd = bIsLancet ? BulgeSwellEndSmall : BulgeSwellEndLarge;
		const float Open = bIsLancet ? SmallBulgeOpen : LargeBulgeOpen;
		const float BulgeEnd = bIsLancet ? SmallBulgeEnd : LargeBulgeEnd;
		// The clip swells as long as this kind warns and tears open at its own speed.
		const float SwellFrame = Age < Bulge ? GetSwellShare(Age, Spine.GetLeadSeconds(), Bulge) * SwellEnd : SwellEnd + (Age - Bulge) * FramesPerSecond;
		const float SinkFrames = (Age - Leave) * FramesPerSecond;
		Pose.bHasBulge = Age >= 0.f && Age < Leave + (BulgeEnd - Open) / FramesPerSecond;
		Pose.BulgeFrame = SinkFrames > 0.f ? FMath::Min(Open + SinkFrames, BulgeEnd) : FMath::Min(SwellFrame, Open);
		Pose.BulgeOut = FMath::Min(Share(Pose.BulgeFrame, 0.f, SwellEnd), 1.f - Share(Pose.BulgeFrame, Open, BulgeEnd));
	}

	float GetIdleFrame(const float RestedSeconds)
	{
		return StandIdle + FMath::Fmod(FMath::Max(RestedSeconds, 0.f) * FramesPerSecond, IdleLoopFrames);
	}

	float GetStandingFrame(const FPurpleDeathSpine& Spine, const float Time)
	{
		using namespace PurpleDeathSpineTimes;
		const float SinceAttack = Time - Spine.AttackTime;
		if (SinceAttack >= 0.f && SinceAttack < AttackEnd)
		{
			return FMath::Min(StandDraw + SinceAttack * FramesPerSecond, StandAttackEnd);
		}
		const float SinceOut = Time - Spine.StartTime - StandBulge;
		if (SinceOut * FramesPerSecond < StandEmerged)
		{
			return FMath::Max(SinceOut * FramesPerSecond, 0.f);
		}
		return GetIdleFrame(Spine.GetRestedSeconds(Time));
	}

	/** @brief What it did before goes on for a moment under the attack or the death. */
	void BlendStanding(const FPurpleDeathSpine& Spine, const float Time, FPurpleDeathSpinePose& Pose)
	{
		using namespace PurpleDeathSpineTimes;
		const float Dead = Time - Spine.DeathTime;
		if (Dead > 0.f)
		{
			Pose.OtherFrame = GetStandingFrame(Spine, Spine.DeathTime);
			Pose.Blend = 1.f - FMath::SmoothStep(0.f, DieBlend, Dead);
			return;
		}
		const float SinceAttack = Time - Spine.AttackTime;
		if (SinceAttack >= 0.f && SinceAttack < AttackBlend)
		{
			Pose.OtherFrame = GetIdleFrame(Spine.RestedBefore + SinceAttack);
			Pose.Blend = 1.f - FMath::SmoothStep(0.f, AttackBlend, SinceAttack);
		}
	}

	void PoseStanding(const FPurpleDeathSpine& Spine, const float Time, FPurpleDeathSpinePose& Pose)
	{
		using namespace PurpleDeathSpineTimes;
		const float Age = Time - Spine.StartTime;
		const float Dead = Time - Spine.DeathTime;
		// One that never came out just lets the ground sink again.
		const bool bNeverOut = Spine.DeathTime < Spine.StartTime + StandBulge;
		Pose.Out = Share(Age, StandBulge, StandReady);
		Pose.bIsSeen = Age >= StandBulge && not bNeverOut;
		if (Dead > 0.f)
		{
			Pose.Wither = Share(Dead, 0.f, Die);
			Pose.Frame = FMath::Min(StandAttackEnd + Dead * FramesPerSecond, StandEnd);
			BlendStanding(Spine, Time, Pose);
			Pose.bIsStump = Dead >= Die;
			if (Pose.bIsStump)
			{
				// A strip of its own: it lies as the body fell and crumbles into the street in the end.
				Pose.Frame = FMath::Clamp((Dead - StumpGone + StumpSinkSeconds) * FramesPerSecond, 0.f, StumpEnd);
			}
			constexpr float StumpOut = 0.15f;
			// The stump is a mesh of its own: all of it stands there until it sinks.
			Pose.Out = Pose.bIsStump ? 1.f - Share(Dead, StumpGone - StumpSinkSeconds, StumpGone)
				: Pose.Out * FMath::Lerp(1.f, StumpOut, Pose.Wither);
			constexpr float MoistStump = 0.25f;
			Pose.Wither *= Spine.bComesBack ? MoistStump : 1.f;
		}
		else
		{
			Pose.Frame = GetStandingFrame(Spine, Time);
			BlendStanding(Spine, Time, Pose);
		}
		const float BulgeSink = (Dead - (bNeverOut ? 0.f : StumpGone - StumpSinkSeconds)) * FramesPerSecond;
		Pose.bHasBulge = Age >= 0.f && LargeBulgeOpen + BulgeSink < LargeBulgeEnd;
		Pose.BulgeFrame = BulgeSink > 0.f ? LargeBulgeOpen + BulgeSink : FMath::Min(Age * FramesPerSecond, LargeBulgeOpen);
		Pose.BulgeOut = FMath::Min(Share(Pose.BulgeFrame, 0.f, BulgeSwellEndLarge),
		                           1.f - Share(Pose.BulgeFrame, LargeBulgeOpen, LargeBulgeEnd));
	}
}

// ---- One spine ----

float FPurpleDeathSpine::GetBulgeSeconds() const
{
	return Kind == EPurpleDeathSpineKind::Lancet ? PurpleDeathSpineTimes::LancetBulge
		: Kind == EPurpleDeathSpineKind::Tusk ? PurpleDeathSpineTimes::TuskBulge : PurpleDeathSpineTimes::StandBulge;
}

float FPurpleDeathSpine::GetHitSeconds() const
{
	return Kind == EPurpleDeathSpineKind::Lancet ? PurpleDeathSpineTimes::LancetHit
		: Kind == EPurpleDeathSpineKind::Tusk ? PurpleDeathSpineTimes::TuskHit
		: Kind == EPurpleDeathSpineKind::Scythe ? PurpleDeathSpineTimes::ScytheHit : PurpleDeathSpineTimes::Throw;
}

float FPurpleDeathSpine::GetGoneTime() const
{
	using namespace PurpleDeathSpineTimes;
	if (GetStands())
	{
		return GetIsDying() ? DeathTime + StumpGone + 1.f : PurpleDeath::Never;
	}
	return StartTime + (Kind == EPurpleDeathSpineKind::Lancet ? LancetGone : TuskGone) + 1.f;
}

float FPurpleDeathSpine::GetJoinTime() const
{
	return StartTime + (bIsQuick ? PurpleDeathSpineTimes::QuickCordJoined : PurpleDeathSpineTimes::CordJoined);
}

bool FPurpleDeathSpine::GetIsAtRest(const float Time) const
{
	return GetStands() && not GetIsDying() && Time >= RestTime;
}

float FPurpleDeathSpine::GetRestedSeconds(const float Time) const
{
	const bool bIsAnnounced = AttackTime < PurpleDeath::Never && Time < AttackTime;
	return bIsAnnounced ? RestedBefore + Time - AttackTime : Time - RestTime;
}

bool FPurpleDeathSpine::GetMayAttack(const float Time, const float Cooldown) const
{
	return Time >= BurnUntil && (AttackTime >= PurpleDeath::Never || Time >= AttackTime + Cooldown);
}

float FPurpleDeathSpine::GetIdleTurnPerSecond() const
{
	return (Kind == EPurpleDeathSpineKind::Scythe ? PurpleDeathSpine::ScytheTurnPerSecond
		: Kind == EPurpleDeathSpineKind::Quill ? PurpleDeathSpine::QuillTurnPerSecond : 0.f) * (Variant % 2 == 0 ? 1.f : -1.f);
}

float FPurpleDeathSpine::GetScytheHitSeconds(const float DegreesBeside)
{
	// Measured on the clip, and held against it by RTS.PurpleDeath.Spines.StrikeShows: the blade comes from the left and is slowest at the end of its arc.
	struct FPassing
	{
		float Degrees;
		float Seconds;
	};
	static constexpr FPassing Blade[] = {
		{-67.7f, 1.3f}, {-50.2f, 1.333f}, {-36.3f, 1.35f}, {-22.9f, 1.367f}, {0.6f, 1.4f}, {21.7f, 1.433f}, {39.3f, 1.467f},
		{48.6f, 1.5f}, {53.3f, 1.533f}, {58.3f, 1.6f}};
	for (int32 Index = 1; Index < UE_ARRAY_COUNT(Blade); ++Index)
	{
		if (DegreesBeside < Blade[Index].Degrees)
		{
			const float Share = (DegreesBeside - Blade[Index - 1].Degrees) / (Blade[Index].Degrees - Blade[Index - 1].Degrees);
			return FMath::Lerp(Blade[Index - 1].Seconds, Blade[Index].Seconds, FMath::Max(Share, 0.f));
		}
	}
	return Blade[UE_ARRAY_COUNT(Blade) - 1].Seconds;
}

FVector FPurpleDeathSpine::GetScythePush(const FVector& FromFoot)
{
	// The blade comes from the left, see above: along its circle, towards more degrees.
	return FVector(-FromFoot.Y, FromFoot.X, 0.f).GetSafeNormal2D();
}

float FPurpleDeathSpine::GetYaw(const float Time) const
{
	using namespace PurpleDeathSpineTimes;
	const float Speed = GetIdleTurnPerSecond();
	const float SinceAttack = Time - AttackTime;
	if (SinceAttack >= 0.f && SinceAttack < AttackEnd)
	{
		const float Turned = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(SinceAttack / Turn, 0.f, 1.f));
		return RestYaw + FMath::FindDeltaAngleDegrees(RestYaw, AttackYaw) * Turned;
	}
	// A dying one looks where it looked last.
	const float Until = FMath::Min(Time, DeathTime);
	const float From = SinceAttack >= AttackEnd ? AttackYaw : RestYaw;
	return From + Speed * FMath::Max(Until - RestTime, 0.f);
}

float FPurpleDeathSpine::GetNeedleYaw(const int32 Needle) const
{
	constexpr float Middle = (NumNeedles - 1) * 0.5f;
	return AttackYaw + (Needle - Middle) * (NeedleFanDegrees / (NumNeedles - 1));
}

FVector FPurpleDeathSpine::GetNeedleMuzzle(const int32 Needle) const
{
	constexpr float ForwardCm = 200.f;
	constexpr float LowestCm = 340.f;
	constexpr float RowCm = 60.f;
	constexpr int32 NumRows = 3;
	// A victim close to the foot is hit from above, not from behind.
	constexpr float MostOfReach = 0.5f;
	const float Reach = Needles.IsValidIndex(Needle) ? Needles[Needle].ReachCm : 0.f;
	return Location + FRotator(0.f, GetNeedleYaw(Needle), 0.f).Vector() * FMath::Min(ForwardCm, Reach * MostOfReach) +
		FVector(0.f, 0.f, LowestCm + Needle % NumRows * RowCm);
}

float FPurpleDeathSpine::GetNeedleHitSeconds(const int32 Needle) const
{
	return PurpleDeathSpineTimes::Throw +
		FVector::Dist(GetNeedleMuzzle(Needle), GetNeedleEnd(Needle)) / PurpleDeathSpineTimes::NeedleCmPerSecond;
}

FVector FPurpleDeathSpine::GetNeedleEnd(const int32 Needle) const
{
	if (not Needles.IsValidIndex(Needle))
	{
		return Location;
	}
	return Location + FRotator(0.f, GetNeedleYaw(Needle), 0.f).Vector() * Needles[Needle].ReachCm +
		FVector(0.f, 0.f, Needles[Needle].RiseCm);
}

void FPurpleDeathSpine::Serialize(FArchive& Ar)
{
	Ar << Id;
	if (not PurpleDeathSpine::SerializeKind(Ar, Kind, bIsRoot, bIsQuick))
	{
		return;
	}
	Ar << Source << Variant << Location << StartTime << RestYaw << RestTime << AttackTime << AttackYaw << DeathTime << bWasShot << bComesBack;
	PurpleDeathSpine::SerializeNeedles(Ar, Needles);
}

// ---- Rows ----

void FPurpleDeathSpineRow::SerializeGrow(FArchive& Ar)
{
	Ar << Id;
	if (PurpleDeathSpine::SerializeKind(Ar, Kind, bIsRoot, bIsQuick))
	{
		Ar << Source << Variant;
		PurpleDeathSpine::SerializeYaw(Ar, Yaw);
	}
}

void FPurpleDeathSpineRow::SerializeAttack(FArchive& Ar)
{
	Ar << Id << AttackTime;
	PurpleDeathSpine::SerializeYaw(Ar, Yaw);
	PurpleDeathSpine::SerializeNeedles(Ar, Needles);
	if (not FMath::IsFinite(AttackTime))
	{
		Ar.SetError();
	}
}

void FPurpleDeathSpineRow::SerializeDie(FArchive& Ar)
{
	Ar << Id << bWasShot << bComesBack;
}

// ---- The set ----

FPurpleDeathSpine* FPurpleDeathSpineSet::Find(const uint16 Id)
{
	return M_Spines.FindByPredicate([Id](const FPurpleDeathSpine& Spine) { return Spine.Id == Id; });
}

const FPurpleDeathSpine* FPurpleDeathSpineSet::Find(const uint16 Id) const
{
	return M_Spines.FindByPredicate([Id](const FPurpleDeathSpine& Spine) { return Spine.Id == Id; });
}

void FPurpleDeathSpineSet::Grow(const FPurpleDeathSpineRow& Row, const FVector& Location, const float Time)
{
	if (M_Spines.Num() >= MaxSpines || Find(Row.Id) != nullptr)
	{
		return;
	}
	FPurpleDeathSpine& Spine = M_Spines.AddDefaulted_GetRef();
	Spine.Id = Row.Id;
	Spine.Kind = Row.Kind;
	Spine.bIsRoot = Row.bIsRoot;
	Spine.bIsQuick = Row.bIsQuick;
	Spine.Source = Row.Source;
	Spine.Variant = Row.Variant;
	Spine.Location = Location;
	Spine.StartTime = Time;
	Spine.RestYaw = Row.Yaw;
	Spine.RestTime = Time + PurpleDeathSpineTimes::StandReady;
}

void FPurpleDeathSpineSet::Attack(const FPurpleDeathSpineRow& Row)
{
	FPurpleDeathSpine* const Spine = Find(Row.Id);
	if (Spine == nullptr || not Spine->GetStands() || Spine->GetIsDying())
	{
		return;
	}
	// Where it looks when it draws back; the turn starts from there.
	const float From = Spine->GetYaw(Row.AttackTime);
	Spine->RestedBefore = Row.AttackTime - Spine->RestTime;
	Spine->AttackTime = Row.AttackTime;
	Spine->AttackYaw = Row.Yaw;
	Spine->RestYaw = From;
	Spine->RestTime = Row.AttackTime + PurpleDeathSpineTimes::AttackEnd;
	Spine->Needles = Row.Needles;
}

void FPurpleDeathSpineSet::Die(const uint16 Id, const float Time, const bool bWasShot, const bool bComesBack)
{
	FPurpleDeathSpine* const Spine = Find(Id);
	if (Spine != nullptr && Spine->GetStands() && not Spine->GetIsDying())
	{
		Spine->DeathTime = Time;
		Spine->bWasShot = bWasShot;
		Spine->bComesBack = bComesBack;
	}
}

void FPurpleDeathSpineSet::DieWithSource(const uint8 Source, const FVector& Nest, const float Time)
{
	constexpr float WaveCmPerSecond = 1000.f;
	constexpr float LongestWait = 8.f;
	for (FPurpleDeathSpine& Spine : M_Spines)
	{
		if (Spine.Source == Source && Spine.GetStands() && not Spine.GetIsDying())
		{
			Spine.DeathTime = Time + FMath::Min(FVector::Dist2D(Spine.Location, Nest) / WaveCmPerSecond, LongestWait);
		}
	}
}

bool FPurpleDeathSpineSet::Prune(const float Time)
{
	return M_Spines.RemoveAll([Time](const FPurpleDeathSpine& Spine) { return Time > Spine.GetGoneTime(); }) > 0;
}

int32 FPurpleDeathSpineSet::CountStanding(const uint8 Source) const
{
	int32 Count = 0;
	for (const FPurpleDeathSpine& Spine : M_Spines)
	{
		const bool bCounts = Spine.GetStands() && not Spine.GetIsDying();
		Count += bCounts && (Source == PurpleDeath::NoSource || Spine.Source == Source) ? 1 : 0;
	}
	return Count;
}

int32 FPurpleDeathSpineSet::CountRoots(const uint8 Source) const
{
	int32 Count = 0;
	for (const FPurpleDeathSpine& Spine : M_Spines)
	{
		Count += Spine.bIsRoot && not Spine.GetIsDying() && Spine.Source == Source ? 1 : 0;
	}
	return Count;
}

int32 FPurpleDeathSpineSet::CountKind(const EPurpleDeathSpineKind Kind) const
{
	int32 Count = 0;
	for (const FPurpleDeathSpine& Spine : M_Spines)
	{
		Count += Spine.Kind == Kind && not Spine.GetIsDying() ? 1 : 0;
	}
	return Count;
}

TArray<FVector2D> FPurpleDeathSpineSet::GetAnchors() const
{
	TArray<FVector2D> Anchors;
	for (const FPurpleDeathSpine& Spine : M_Spines)
	{
		if (Spine.GetStands() && not Spine.GetIsDying())
		{
			Anchors.Add(FVector2D(Spine.Location));
		}
	}
	return Anchors;
}

void FPurpleDeathSpineSet::Serialize(FArchive& Ar)
{
	int32 Num = M_Spines.Num();
	Ar << Num;
	if (Ar.IsLoading())
	{
		M_Spines.Reset();
		if (Num < 0 || Num > MaxSpines)
		{
			Ar.SetError();
			return;
		}
		M_Spines.SetNum(Num);
	}
	for (FPurpleDeathSpine& Spine : M_Spines)
	{
		Spine.Serialize(Ar);
		if (Ar.IsError())
		{
			return;
		}
	}
}

namespace PurpleDeathTuskHull
{
	// One bit for the side, four for the length, three for the width; a width of 0 says that there is no hull.
	constexpr int32 LengthShift = 1;
	constexpr int32 WidthShift = 5;
	constexpr int32 MostLength = 15;
	constexpr int32 MostWidth = 7;
	constexpr float LeastLengthCm = 200.f;
	constexpr float LengthStepCm = 30.f;
	constexpr float LeastWidthCm = 100.f;
	constexpr float WidthStepCm = 30.f;
	// Where the host sets the foot, in half lengths behind the middle (on average) and half widths beside it.
	constexpr float FootBack = 0.75f;
	constexpr float FootBeside = 0.85f;
	// The middle of a swelling lies this far outside the hull.
	constexpr float OutsideCm = 60.f;
	constexpr float RiseSeconds = 1.f;
}

uint8 FPurpleDeathTuskHull::Pack(const bool bIsOnRight, const FVector2D& HalfSize)
{
	using namespace PurpleDeathTuskHull;
	const int32 Length = FMath::Clamp(FMath::RoundToInt32((HalfSize.X - LeastLengthCm) / LengthStepCm), 0, MostLength);
	const int32 Width = FMath::Clamp(FMath::RoundToInt32((HalfSize.Y - LeastWidthCm) / WidthStepCm) + 1, 1, MostWidth);
	return uint8((bIsOnRight ? 1 : 0) | Length << LengthShift | Width << WidthShift);
}

TArray<FVector, TInlineAllocator<FPurpleDeathTuskHull::NumFlanks>> FPurpleDeathTuskHull::GetFlanks(const FPurpleDeathSpine& Tusk)
{
	using namespace PurpleDeathTuskHull;
	TArray<FVector, TInlineAllocator<NumFlanks>> Flanks;
	const int32 Width = Tusk.Variant >> WidthShift;
	if (Tusk.Kind != EPurpleDeathSpineKind::Tusk || Width == 0)
	{
		return Flanks;
	}
	const float HalfLength = LeastLengthCm + (Tusk.Variant >> LengthShift & MostLength) * LengthStepCm;
	const float HalfWidth = LeastWidthCm + (Width - 1) * WidthStepCm;
	// The foot leans into the hull, so its yaw points across it.
	const FVector Inwards = FRotator(0.f, Tusk.RestYaw, 0.f).Vector();
	const FVector Right = (Tusk.Variant & 1) != 0 ? -Inwards : Inwards;
	const FVector Forward(Right.Y, -Right.X, 0.f);
	const FVector Middle = Tusk.Location + Inwards * (HalfWidth * FootBeside) + Forward * (HalfLength * FootBack);
	Flanks.Add(Middle + Forward * (HalfLength + OutsideCm));
	Flanks.Add(Middle + Right * (HalfWidth + OutsideCm));
	Flanks.Add(Middle - Right * (HalfWidth + OutsideCm));
	return Flanks;
}

float FPurpleDeathTuskHull::GetFlankFrame(const float BulgeFrame, const float Age)
{
	const float Risen = FMath::Clamp(Age / PurpleDeathTuskHull::RiseSeconds, 0.f, 1.f) * PurpleDeathSpine::BulgeSwellEndLarge;
	return FMath::Max(BulgeFrame, Risen);
}

FPurpleDeathSpinePose FPurpleDeathSpineSet::GetPose(const FPurpleDeathSpine& Spine, const float Time)
{
	FPurpleDeathSpinePose Pose;
	if (Spine.GetStands())
	{
		PurpleDeathSpine::PoseStanding(Spine, Time, Pose);
		return Pose;
	}
	PurpleDeathSpine::PoseShort(Spine, Time - Spine.StartTime, Pose);
	return Pose;
}
