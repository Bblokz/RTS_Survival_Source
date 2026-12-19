#include "CoopFilmCatalogue.h"
#include "CoopFilmDirector.h"
#include "LevelSequence.h"
#include "Sound/SoundBase.h"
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

bool FCoopFilmCut::Ready() const
{
	constexpr int32 MaximumShots = 32;
	constexpr int64 MaximumDuration = 300000;
	constexpr float MinimumFov = 10;
	constexpr float MaximumFov = 120;
	if (Shots.IsEmpty() || Shots.Num() > MaximumShots || Duration() > MaximumDuration)
	{
		return false;
	}
	for (const auto& Shot : Shots)
	{
		if (Shot.DurationMs <= 0 || Shot.LineMs < 0 || Shot.LineMs > Shot.DurationMs
			|| not Shot.From.IsValid() || not Shot.To.IsValid() || Shot.RevealCentre.ContainsNaN()
			|| not FMath::IsFinite(Shot.RevealRadius) || Shot.RevealRadius < 0
			|| not FMath::IsWithinInclusive(Shot.Fov, MinimumFov, MaximumFov)
			|| (not Shot.Audio.IsNull() && (not Shot.Audio.Get() || not Shot.LineMs)))
		{
			return false;
		}
	}
	return true;
}

bool UCoopFilmCatalogue::Ready() const
{
	constexpr float Crossing = 6000;
	constexpr float Tolerance = 100;
	constexpr int64 ShotLength = 9000;
	if (not Opening.Ready() || not Reichstag.Ready() || not Sturmovik.Ready() || Sturmovik.Shots.Num() != 1
		|| not Camera.Sequence.Get() || not Overlay.Get() || not Hold.Get() || Trajectory.Num() < 2
		|| Sturmovik.Duration() != ShotLength || Runway.RollStart.Equals(Runway.LiftOff)
		|| Camera.BackdropLocation.ContainsNaN() || Runway.LiftOff.ContainsNaN() || Runway.RollStart.ContainsNaN())
	{
		return false;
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

FTransform UCoopFilmCatalogue::RunwayPose(const float Alpha, const TOptional<FVector> Subject) const
{
	const float Fraction = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Index = Fraction * (Trajectory.Num() - 1);
	const int32 Lower = FMath::FloorToInt(Index);
	const int32 Upper = FMath::Min(Lower + 1, Trajectory.Num() - 1);
	const FVector Predicted = FMath::Lerp(Trajectory[Lower], Trajectory[Upper], Index - Lower);
	const FVector Focus = FEnemyRunwayTakeOffShot::GetLookAt(Subject.Get(Predicted), Camera);
	const FVector Location = FEnemyRunwayTakeOffShot::GetCameraLocation(Runway, Camera,
		FMath::SmoothStep(0.f, 1.f, Fraction));
	return FTransform((Focus - Location).Rotation(), Location);
}
