// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderIntro.h"

#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "WorldBuilderFilms.h"

namespace WorldBuilderIntroPrivate
{
	// The arm of the match camera looks down this much by itself; a tour adds its own pitch.
	constexpr float ArmPitch = -70.f;
	// A field of view of 90 degrees; the bars of the tour hide the top tenth of a 16:9 screen.
	constexpr float CornerRight = 1.f;
	constexpr float CornerUp = 0.45f;
	// Along a moving shot the tour lifts the fog in circles one radius apart; halfway between two of them the strip is
	// 0.87 times as wide. The rest is for lower ground behind the focus and the soft edge of the fog.
	constexpr float RevealMargin = 1.35f;
	constexpr float LeastRevealCm = 4000.f;
	constexpr float MostRevealCm = 60000.f;
	// The second PC may still wait for the end of another film.
	constexpr float SpareRevealSeconds = 10.f;
	constexpr float TitleSeconds = 7.f;
}

float WorldBuilderIntro::GetSeenRadius(const FWorldBuilderView& View)
{
	using namespace WorldBuilderIntroPrivate;
	float Sin = 0.f;
	float Cos = 0.f;
	FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(-View.Pitch));
	// The line of sight through the top corner meets the ground after this many view distances.
	const float Reach = Sin / FMath::Max(Sin - CornerUp * Cos, KINDA_SMALL_NUMBER);
	const FVector2f Corner(Reach * (Cos + CornerUp * Sin) - Cos, Reach * CornerRight);
	return Corner.Size() * View.DistanceCm;
}

TArray<FMissionCameraTourShot> WorldBuilderIntro::MakeTour(const TArray<FWorldBuilderShot>& Shots,
                                                           const TFunctionRef<double(const FVector2D&)> GetGroundZ)
{
	using namespace WorldBuilderIntroPrivate;
	TArray<FMissionCameraTourShot> Tour;
	for (const FWorldBuilderShot& Shot : Shots)
	{
		const FWorldBuilderView From = Shot.From.GetClamped();
		const FWorldBuilderView To = Shot.To.GetClamped();
		FMissionCameraTourShot& Part = Tour.AddDefaulted_GetRef();
		Part.FocusStart = FVector(From.Focus, GetGroundZ(From.Focus));
		Part.FocusEnd = FVector(To.Focus, GetGroundZ(To.Focus));
		Part.YawStart = From.Yaw;
		Part.YawEnd = To.Yaw;
		Part.PitchStart = From.Pitch - ArmPitch;
		Part.PitchEnd = To.Pitch - ArmPitch;
		Part.ArmLengthStart = From.DistanceCm;
		Part.ArmLengthEnd = To.DistanceCm;
		Part.Seconds = Shot.Seconds;
		Part.BlendInSeconds = Shot.BlendSeconds;
		Part.WayStart = Shot.WayStart;
		Part.WayEnd = Shot.WayEnd;
		// A shot must not show unexplored ground, which is black.
		Part.RevealRadius = FMath::Clamp(FMath::Max(GetSeenRadius(From), GetSeenRadius(To)) * RevealMargin, LeastRevealCm, MostRevealCm);
		Part.Title = FText::FromString(Shot.Caption.TrimStartAndEnd());
	}
	return Tour;
}

FVector WorldBuilderIntro::GetEye(const FCameraTourPose& Pose)
{
	return Pose.Focus - FRotator(Pose.Pitch + WorldBuilderIntroPrivate::ArmPitch, Pose.Yaw, 0.0).Vector() * Pose.ArmLength;
}

float WorldBuilderIntro::GetShotSeconds(const TArray<FMissionCameraTourShot>& Tour)
{
	float Seconds = 0.f;
	for (const FMissionCameraTourShot& Shot : Tour)
	{
		Seconds += FMath::Max(WorldBuilderShotLimits::MinSeconds, Shot.Seconds);
	}
	return Seconds;
}

float WorldBuilderIntro::GetTourSeconds(const TArray<FMissionCameraTourShot>& Tour)
{
	return GetShotSeconds(Tour) + FMissionCameraTourSettings().ReturnSeconds;
}

float WorldBuilderIntro::GetFilmSeconds(const FWorldBuilderFilm& Film)
{
	return Film.Shots.IsEmpty() ? WorldBuilderIntroPrivate::TitleSeconds : GetTourSeconds(Film.Shots);
}

void UWorldBuilderKeepHQMission::PlayIntro(const TArray<FMissionCameraTourShot>& Tour)
{
	FMissionCameraTourSettings Settings;
	Settings.bAllowSkipping = true;
	Settings.bPawnFollowsFocus = true;
	PlayCameraTour(Tour, Settings);
}

float UWorldBuilderKeepHQMission::PlayFilm(const FWorldBuilderFilm& Film)
{
	// The camera drifts a little behind the title.
	constexpr float DriftCm = 400.f;
	constexpr bool bPansCamera = false;
	constexpr int32 NoId = 0;
	if (GetIsFilmPlaying())
	{
		return 0.f;
	}
	const float Seconds = WorldBuilderIntro::GetFilmSeconds(Film);
	if (Film.Shots.IsEmpty())
	{
		const bool bIsShown = ShowLocationIntro(Film.Title, Film.Date, ELocationIntroDriftAxis::WorldX, DriftCm, Seconds, bPansCamera,
		                                        FLocationIntroPanSettings(), NoId, FText(), FText(), FLocationIntroPresentation());
		return bIsShown ? Seconds : 0.f;
	}
	PlayIntro(Film.Shots);
	return GetIsCameraTourPlaying() ? Seconds : 0.f;
}

bool UWorldBuilderKeepHQMission::GetIsFilmPlaying() const
{
	return GetIsCameraTourPlaying() || GetIsLocationIntroPlaying();
}

void UWorldBuilderKeepHQMission::StopFilm()
{
	CancelActiveCameraTour();
	CancelActiveLocationIntro();
}

UWorldBuilderFilmPlayer* UWorldBuilderFilmPlayer::Make(const UObject& WorldContext)
{
	AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(&WorldContext);
	if (not IsValid(Manager))
	{
		return nullptr;
	}
	UWorldBuilderFilmPlayer* const Player = NewObject<UWorldBuilderFilmPlayer>(Manager);
	Player->bHideObjectivePlate = true;
	// A film asks its mission for the manager. It is not in the list of the manager, so nothing else of a mission runs.
	Player->LoadMission(Manager);
	return Player;
}

void UWorldBuilderFilmPlayer::OnMissionStart()
{
}

void UWorldBuilderFilmPlayer::RevealFor(const TArray<FMissionCameraTourShot>& Shots, const float SecondsBefore)
{
	const float Seconds = SecondsBefore + WorldBuilderIntro::GetTourSeconds(Shots) + FCameraTourMath::RevealMarginSeconds
		+ WorldBuilderIntroPrivate::SpareRevealSeconds;
	for (const FCameraTourReveal& Reveal : FCameraTourMath::GetReveals(Shots))
	{
		(void)RevealAreaForSeconds(Reveal.Centre, Reveal.Radius, Seconds);
	}
}
