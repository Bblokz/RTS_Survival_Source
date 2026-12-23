#include "CoopFilmCatalogue.h"
#include "CoopFilmDirector.h"
#include "LevelSequence.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"

int64 FCoopFilmCut::Duration() const
{
	int64 Total = 0;
	for (const auto& Shot : Shots)
	{
		Total += Shot.DurationMs;
	}
	return Total;
}

int32 FCoopFilmCut::Segment(const int64 Offset, int64& Local) const
{
	Local = Offset;
	for (int32 Index = 0; Index < Shots.Num() && Local >= 0; ++Index)
	{
		if (Local < Shots[Index].DurationMs)
		{
			return Index;
		}
		Local -= Shots[Index].DurationMs;
	}
	return INDEX_NONE;
}

FCoopFilmWindow FCoopFilmCut::LiveAfter(const int64 Offset) const
{
	int64 Begin = 0;
	for (const auto& Shot : Shots)
	{
		const int64 End = Begin + Shot.DurationMs;
		if (Shot.Part == ECoopFilmPart::Live && End > Offset)
		{
			return {Begin, End};
		}
		Begin = End;
	}
	return {};
}

int64 FCoopFilmCut::CollectTour(TArray<FMissionCameraTourShot>& Tour) const
{
	Tour.Reset();
	int64 Begin = 0;
	int64 Offset = 0;
	for (const auto& Shot : Shots)
	{
		if (Shot.Part == ECoopFilmPart::Tour)
		{
			Begin = Tour.IsEmpty() ? Offset : Begin;
			Tour.Add(Shot.Shot);
		}
		Offset += Shot.DurationMs;
	}
	return Begin;
}

namespace CoopFilmCutCheck
{
	constexpr float Second = 1000;

	bool SameLength(const int32 Milliseconds, const float Seconds)
	{
		return FMath::Abs(Milliseconds - Seconds * Second) <= 1;
	}

	bool Tour(const FCoopFilmShot& Row)
	{
		const auto& Shot = Row.Shot;
		return SameLength(Row.DurationMs, Shot.Seconds) && not Shot.FocusStart.ContainsNaN() && not Shot.FocusEnd.ContainsNaN()
			&& FMath::IsFinite(Shot.YawStart) && FMath::IsFinite(Shot.YawEnd) && FMath::IsFinite(Shot.PitchStart)
			&& FMath::IsFinite(Shot.PitchEnd) && FMath::IsFinite(Shot.ArmLengthStart) && Shot.ArmLengthStart >= 0
			&& FMath::IsFinite(Shot.ArmLengthEnd) && Shot.ArmLengthEnd >= 0 && FMath::IsFinite(Shot.RevealRadius)
			&& Shot.RevealRadius >= 0 && Shot.BlendInSeconds >= 0 && Shot.BlendInSeconds <= Shot.Seconds
			&& Shot.VoiceLineDelaySeconds >= 0;
	}
}

bool FCoopFilmCut::ReadyPart(const int32 Index) const
{
	const auto& Row = Shots[Index];
	const bool bAfterTour = Index > 0 && Shots[Index - 1].Part == ECoopFilmPart::Tour;
	const bool bBeforeTour = Shots.IsValidIndex(Index + 1) && (Shots[Index + 1].Part == ECoopFilmPart::Tour
		|| Shots[Index + 1].Part == ECoopFilmPart::Return);
	switch (Row.Part)
	{
	case ECoopFilmPart::Tour:
		// The tour math runs through every shot and into the return, so nothing may stand in between.
		return CoopFilmCutCheck::Tour(Row) && bBeforeTour;
	case ECoopFilmPart::Return:
		return bAfterTour && CoopFilmCutCheck::SameLength(Row.DurationMs, Settings.ReturnSeconds);
	case ECoopFilmPart::Live:
		return Row.Shot.VoiceLine && Row.Shot.VoiceLineDelaySeconds >= 0
			&& Row.Shot.VoiceLinePortrait != ERTSPortraitTypes::None;
	case ECoopFilmPart::Intro:
		return not Intro.CameraOffset.ContainsNaN() && Intro.RevealRadius >= 0 && Intro.RevealHoldSeconds >= 0;
	case ECoopFilmPart::Runway:
		return Shots.Num() == 1;
	default:
		return false;
	}
}

bool FCoopFilmCut::Ready() const
{
	constexpr int32 MaximumShots = 32;
	constexpr int64 MaximumDuration = 300000;
	if (Shots.IsEmpty() || Shots.Num() > MaximumShots || Duration() > MaximumDuration)
	{
		return false;
	}
	int32 Returns = 0;
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		if (Shots[Index].DurationMs <= 0 || not ReadyPart(Index))
		{
			return false;
		}
		Returns += Shots[Index].Part == ECoopFilmPart::Return;
	}
	return Returns <= 1;
}

bool UCoopFilmCatalogue::Ready() const
{
	constexpr float Crossing = 6000;
	constexpr float Tolerance = 100;
	constexpr int64 ShotLength = 9000;
	if (not Opening.Ready() || not Reichstag.Ready() || not Sturmovik.Ready() || Sturmovik.Shots.Num() != 1
		|| Sturmovik.Shots[0].Part != ECoopFilmPart::Runway
		|| not Camera.Sequence.Get() || not Overlay.Get() || not Hold.Get() || Trajectory.Num() < 2
		|| Sturmovik.Duration() != ShotLength || Runway.RollStart.Equals(Runway.LiftOff)
		|| Camera.BackdropLocation.ContainsNaN() || Runway.LiftOff.ContainsNaN() || Runway.RollStart.ContainsNaN())
	{
		return false;
	}
	for (const auto& Shot : Reichstag.Shots)
	{
		// Only the opening has a title and advisor lines between its parts; the alarm interrupts a running battle.
		if (Shot.Part != ECoopFilmPart::Tour && Shot.Part != ECoopFilmPart::Return)
		{
			return false;
		}
	}
	for (const auto& Position : Trajectory)
	{
		if (Position.ContainsNaN())
		{
			return false;
		}
	}
	return FMath::IsNearlyEqual(FEnemyRunwayTakeOffShot::GetRunwayLeftBeforeLiftOff(Runway, Trajectory[0]),
		Crossing, Tolerance);
}

const FCoopFilmCut& UCoopFilmCatalogue::Cut(const uint8 Cue) const
{
	return Cue == FCoopFilmDirector::Opening ? Opening :
		(Cue == FCoopFilmDirector::Reichstag ? Reichstag : Sturmovik);
}

FTransform UCoopFilmCatalogue::RunwayPose(const float Alpha, const TOptional<FVector> Subject,
	const float Lift) const
{
	const float Fraction = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Index = Fraction * (Trajectory.Num() - 1);
	const int32 Lower = FMath::FloorToInt(Index);
	const int32 Upper = FMath::Min(Lower + 1, Trajectory.Num() - 1);
	const FVector Predicted = FMath::Lerp(Trajectory[Lower], Trajectory[Upper], Index - Lower);
	const FVector Focus = FEnemyRunwayTakeOffShot::GetLookAt(Subject.Get(Predicted), Camera);
	// The single-player shot drifts with this easing as well.
	constexpr float CameraEaseExponent = 2;
	const FVector Location = FEnemyRunwayTakeOffShot::GetCameraLocation(Runway, Camera,
		FMath::InterpEaseInOut(0.f, 1.f, Fraction, CameraEaseExponent)) + FVector(0, 0, Lift);
	return FTransform((Focus - Location).Rotation(), Location);
}
