#include "CoopFilmScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Game/Coop/Berlin/Films/CoopBerlinSpeech.h"
#include "RTS_Survival/GameUI/CameraTour/W_MissionCameraTour.h"
#include "RTS_Survival/GameUI/CinematicOverlay/CinematicEasing.h"
#include "RTS_Survival/GameUI/CinematicOverlay/W_CinematicOverlay.h"
#include "RTS_Survival/GameUI/LocationIntro/LocationIntroCamera.h"
#include "RTS_Survival/GameUI/LocationIntro/W_LocationIntro.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"

namespace CoopFilmStage
{
	constexpr float Second = 1000;
	// A sound this close to its start plays from the start; seeking would clip the first word.
	constexpr float LateSeconds = 0.25f;

	float Seconds(const int64 Milliseconds)
	{
		return Milliseconds / Second;
	}

	int64 Milliseconds(const float Time)
	{
		return FMath::RoundToInt64(Time * Second);
	}

	/** The controller's optional restyled strip. Its property is protected, and the look has to follow that Blueprint. */
	TSubclassOf<UW_CinematicOverlay> StripClass(const ACPPController& Viewer)
	{
		const auto* const Property = FindFProperty<FClassProperty>(ACPPController::StaticClass(),
			TEXT("M_CinematicOverlayWidgetClass"));
		return Property ? Cast<UClass>(Property->GetObjectPropertyValue_InContainer(&Viewer)) : nullptr;
	}
}

void UCoopFilmScene::Bind(ACPPController& Viewer, UCoopFilmCatalogue& Data)
{
	M_Viewer = &Viewer;
	M_Data = &Data;
}

UPlayerCameraController* UCoopFilmScene::CameraControl() const
{
	auto* Viewer = M_Viewer.Get();
	return Viewer ? Viewer->GetValidPlayerCameraController() : nullptr;
}

void UCoopFilmScene::RememberPortrait()
{
	if (auto* Viewer = M_Viewer.Get())
	{
		M_Portrait = FCameraTourPortrait::FindPlace(Viewer, Viewer->GetPlayerPortraitManager());
	}
}

bool UCoopFilmScene::CaptureView()
{
	const auto* Control = CameraControl();
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float Arm = 0;
	bM_HasView = IsValid(Control) && Control->GetCameraPawnPose(Location, Rotation)
		&& Control->GetScriptedCameraArmState(Arm, M_ArmRotation);
	if (not bM_HasView)
	{
		return false;
	}
	// The focus at the pawn's own height maps back onto the pawn exactly.
	M_Player.Focus = Location;
	M_Player.Yaw = Rotation.Yaw;
	M_Player.Pitch = Rotation.Pitch;
	M_Player.ArmLength = Arm;
	M_Player.PawnHeight = Location.Z;
	M_Pose = M_Player;
	// The shots were framed on Ger_Berlin, whose camera starts at this height. The co-op starts are a metre higher.
	constexpr float AuthoredPawnHeight = 23.47f;
	M_ShotHeight = AuthoredPawnHeight;
	return true;
}

void UCoopFilmScene::Show(const FCoopFilmMoment& Moment)
{
	const auto* Data = M_Data.Get();
	if (not Data || not M_Viewer.Get())
	{
		return;
	}
	const auto& Cut = Data->Cut(Moment.Cue);
	int64 Local = 0;
	const int32 Index = Cut.Segment(Moment.Offset, Local);
	if (not Cut.Shots.IsValidIndex(Index))
	{
		return;
	}
	const auto& Row = Cut.Shots[Index];
	const auto Part = Row.Part == ECoopFilmPart::Return ? ECoopFilmPart::Tour : Row.Part;
	if (not M_Part.IsSet() || M_Part.GetValue() != Part)
	{
		Rest();
		Enter(Part, Moment, Cut);
	}
	if (Index != M_Segment)
	{
		EnterSegment(Index, Cut);
	}
	const float Elapsed = CoopFilmStage::Seconds(Local);
	if (Part == ECoopFilmPart::Intro)
	{
		ShowIntro(Moment, Cut, Elapsed);
	}
	else if (Part == ECoopFilmPart::Tour)
	{
		ShowTour(Moment, Cut, Elapsed);
	}
	else if (Part == ECoopFilmPart::Runway)
	{
		ShowRunway(Moment, Elapsed);
	}
	Speak(Row, Elapsed, Moment);
	MatchRate(Moment.Rate);
}

void UCoopFilmScene::EnterSegment(const int32 Index, const FCoopFilmCut& Cut)
{
	StopLine();
	M_Spoken = INDEX_NONE;
	M_Segment = Index;
	M_Caption.Reset();
	const auto& Row = Cut.Shots[Index];
	if (Row.Part == ECoopFilmPart::Intro)
	{
		const auto& Texts = Cut.Intro.Texts;
		M_Caption = FString::Printf(TEXT("%s|%s|%s"), *Texts.Location.ToString(), *Texts.LocationSubtitle.ToString(),
			*Texts.Date.ToString());
		return;
	}
	if (Row.Part != ECoopFilmPart::Tour)
	{
		return;
	}
	M_Caption = FString::Printf(TEXT("%s|%s"), *Row.Shot.Title.ToString(), *Row.Shot.Subtitle.ToString());
	if (IsValid(M_Tour))
	{
		M_Tour->SetCaption(Row.Shot.Title, Row.Shot.Subtitle);
	}
}

void UCoopFilmScene::Enter(const ECoopFilmPart Part, const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut)
{
	M_Part = Part;
	bM_Sounded = false;
	switch (Part)
	{
	case ECoopFilmPart::Intro:
		EnterIntro(Moment, Cut);
		return;
	case ECoopFilmPart::Tour:
		EnterTour(Cut);
		return;
	case ECoopFilmPart::Runway:
		EnterRunway(Moment, Cut);
		return;
	default:
		// A live part leaves the screen alone.
		return;
	}
}

void UCoopFilmScene::EnterIntro(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut)
{
	int64 Local = 0;
	const int32 Index = Cut.Segment(Moment.Offset, Local);
	const int32 Length = Cut.Shots[Index].DurationMs;
	M_Intro = UW_LocationIntro::ShowIntro(M_Viewer.Get(), Cut.Intro.Texts, Cut.Intro.Presentation,
		CoopFilmStage::Seconds(Length));
	if (CaptureView() && Cut.Intro.RevealRadius > 0 && Reveal)
	{
		constexpr double Midpoint = 0.5;
		const FVector Middle = M_Player.Focus + Cut.Intro.CameraOffset * Midpoint;
		Reveal({FVector(Middle.X, Middle.Y, Cut.Intro.RevealRadius)},
			Moment.Offset - Local + Length + CoopFilmStage::Milliseconds(Cut.Intro.RevealHoldSeconds));
	}
}

void UCoopFilmScene::EnterTour(const FCoopFilmCut& Cut)
{
	M_TourBegin = Cut.CollectTour(M_Shots);
	CaptureView();
	auto* Viewer = M_Viewer.Get();
	M_Tour = UW_MissionCameraTour::ShowTour(Viewer, Cut.Settings.bShowLetterbox, Cut.Settings.LetterboxHeightFraction);
	if (IsValid(M_Tour))
	{
		FCameraTourPortrait::Host(*M_Tour, Viewer->GetPlayerPortraitManager(), M_Portrait);
	}
	if (not Reveal)
	{
		return;
	}
	TArray<FVector> Circles;
	for (const auto& Row : FCameraTourMath::GetReveals(M_Shots))
	{
		Circles.Emplace(Row.Centre.X, Row.Centre.Y, Row.Radius);
	}
	float Length = Cut.Settings.ReturnSeconds + FCameraTourMath::RevealMarginSeconds;
	for (const auto& Shot : M_Shots)
	{
		Length += Shot.Seconds;
	}
	Reveal(MoveTemp(Circles), M_TourBegin + CoopFilmStage::Milliseconds(Length));
}

float UCoopFilmScene::FindLift(const UWorld& World) const
{
	// Same steps as the single-player shot: a ruin or tree in the way raises the camera until it sees the lift-off point.
	constexpr float Step = 500;
	constexpr float Highest = 3000;
	constexpr float AboveRunway = 300;
	const FVector Eye = M_Data->RunwayPose(0, {}).GetLocation();
	const FVector Target = M_Data->Runway.LiftOff + FVector(0, 0, AboveRunway);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(CoopTakeOffView), false);
	for (float Lift = 0; Lift < Highest; Lift += Step)
	{
		FHitResult Hit;
		const bool bHit = World.LineTraceSingleByChannel(Hit, Eye + FVector(0, 0, Lift), Target, ECC_Visibility, Params);
		// The aircraft itself crosses the view when a viewer returns in the middle of the shot.
		if (not bHit || Cast<AAircraftMaster>(Hit.GetActor()))
		{
			return Lift;
		}
	}
	return Highest;
}

void UCoopFilmScene::EnterRunway(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut)
{
	auto* Viewer = M_Viewer.Get();
	auto* World = Viewer->GetWorld();
	const auto& Settings = M_Data->Camera;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Camera = World ? World->SpawnActor<ACameraActor>(Params) : nullptr;
	if (not IsValid(Camera))
	{
		return;
	}
	M_Camera = Camera;
	M_Lift = FindLift(*World);
	Camera->GetCameraComponent()->SetFieldOfView(Settings.FieldOfView);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	M_Return = Viewer->GetViewTarget();
	Viewer->SetViewTarget(Camera);
	if (Reveal)
	{
		constexpr int64 RevealExtra = 3000;
		const FVector LiftOff = M_Data->Runway.LiftOff;
		const FVector Backdrop = Settings.BackdropLocation;
		Reveal({FVector(LiftOff.X, LiftOff.Y, Settings.RevealRadius),
			FVector(Backdrop.X, Backdrop.Y, Settings.RevealRadius)}, Cut.Duration() + RevealExtra);
	}
	// The sequence is only a clock: the single-player countdown reads its time.
	FMovieSceneSequencePlaybackSettings Playback;
	Playback.bDisableCameraCuts = true;
	ALevelSequenceActor* Actor = nullptr;
	M_Sequence = ULevelSequencePlayer::CreateLevelSequencePlayer(World, Settings.Sequence.Get(), Playback, Actor);
	M_SequenceActor = Actor;
	if (not IsValid(M_Sequence))
	{
		return;
	}
	M_Sequence->SetTimeRange(0.f, CoopFilmStage::Seconds(Cut.Duration()));
	const FMovieSceneSequencePlaybackParams Position(CoopFilmStage::Seconds(Moment.Offset), EUpdatePositionMethod::Jump);
	M_Sequence->SetPlaybackPosition(Position);
	M_Strip = UW_CinematicOverlay::ShowForSequence(Viewer, M_Sequence, CoopFilmStage::StripClass(*Viewer));
}

void UCoopFilmScene::ShowIntro(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut, const float Elapsed)
{
	const float Length = CoopFilmStage::Seconds(Cut.Shots[M_Segment].DurationMs);
	if (IsValid(M_Intro))
	{
		M_Intro->SetElapsedSeconds(Elapsed);
		M_Intro->SetRenderOpacity(1.f - CinematicEasing::EaseInOutSine(Moment.Leaving));
	}
	PlayOpening(Cut.Intro.Presentation.IntroSound, Elapsed, Moment);
	auto* Control = CameraControl();
	if (not bM_HasView || not IsValid(Control))
	{
		return;
	}
	M_Pose = M_Player;
	M_Pose.Focus += Cut.Intro.CameraOffset * FLocationIntroCamera::GetDriftAlpha(Elapsed, Length);
	const FRotator Pan = Cut.Intro.bPanCamera
		? FLocationIntroCamera::GetPanOffset(Cut.Intro.PanSettings, Elapsed, Length) : FRotator::ZeroRotator;
	M_Pose.Yaw += Pan.Yaw;
	M_Pose.Pitch += Pan.Pitch;
	Control->ApplyScriptedCameraPose(M_Pose.Focus, FRotator(M_Pose.Pitch, M_Pose.Yaw, 0));
}

void UCoopFilmScene::ShowTour(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut, const float ShotElapsed)
{
	const float Elapsed = CoopFilmStage::Seconds(Moment.Offset - M_TourBegin);
	const float Kept = 1.f - CinematicEasing::EaseInOutSine(Moment.Leaving);
	PlayOpening(Cut.Settings.StartSound, Elapsed, Moment);
	if (bM_HasView)
	{
		const auto Pose = FCameraTourMath::GetTourPose(M_Shots, Cut.Settings.ReturnSeconds, M_Player, M_ShotHeight, Elapsed);
		// A skip eases back to the player from wherever the tour is.
		ApplyPose(FCameraTourMath::BlendPoses(M_Player, Pose, Kept));
	}
	if (not IsValid(M_Tour))
	{
		return;
	}
	float Total = Cut.Settings.ReturnSeconds;
	for (const auto& Shot : M_Shots)
	{
		Total += Shot.Seconds;
	}
	M_Tour->SetBars(FCameraTourMath::GetBarsShown(Elapsed, Total, Cut.Settings.ReturnSeconds) * Kept);
	const auto& Row = Cut.Shots[M_Segment];
	const bool bCaption = Row.Part == ECoopFilmPart::Tour && not Moment.bSkipped;
	M_Tour->SetCaptionVisibility(bCaption ? FCameraTourMath::GetCaptionShown(ShotElapsed, Row.Shot.Seconds) : 0.f);
}

void UCoopFilmScene::ShowRunway(const FCoopFilmMoment& Moment, const float Elapsed)
{
	auto* Camera = M_Camera.Get();
	if (not Camera)
	{
		return;
	}
	const float Alpha = Elapsed / FMath::Max(M_Data->Camera.ShotSeconds, KINDA_SMALL_NUMBER);
	const FTransform Pose = M_Data->RunwayPose(Alpha, Moment.Subject, M_Lift);
	Camera->SetActorTransform(Pose);
	M_Pose.Focus = Pose.GetLocation();
	M_Pose.Yaw = Pose.Rotator().Yaw;
	M_Pose.Pitch = Pose.Rotator().Pitch;
	M_Pose.ArmLength = 0;
	if (IsValid(M_Sequence))
	{
		M_Sequence->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Elapsed, EUpdatePositionMethod::Jump));
	}
}

void UCoopFilmScene::ApplyPose(const FCameraTourPose& Pose)
{
	M_Pose = Pose;
	auto* Control = CameraControl();
	if (not IsValid(Control))
	{
		return;
	}
	Control->ApplyScriptedCameraPoseWithHeight(FCameraTourMath::GetPawnLocation(Pose, M_ArmRotation),
		FRotator(Pose.Pitch, Pose.Yaw, 0));
	Control->ApplyScriptedCameraArmLength(Pose.ArmLength);
}

void UCoopFilmScene::PlayOpening(USoundBase* Sound, const float Elapsed, const FCoopFilmMoment& Moment)
{
	if (Moment.bSkipped)
	{
		StopSound();
		return;
	}
	if (auto* Playing = M_Sound.Get(); IsValid(Playing))
	{
		Playing->SetPaused(Moment.bFrozen);
	}
	if (bM_Sounded || Moment.bFrozen || not IsValid(Sound))
	{
		return;
	}
	bM_Sounded = true;
	if (Elapsed + CoopFilmStage::LateSeconds >= Sound->GetDuration())
	{
		return;
	}
	const float From = Elapsed > CoopFilmStage::LateSeconds ? Elapsed : 0;
	auto* Viewer = M_Viewer.Get();
	auto* Voice = UGameplayStatics::CreateSound2D(Viewer, Sound);
	M_Strip = IsValid(Voice)
		? UW_CinematicOverlay::ShowForVoiceLine(Viewer, Voice, CoopFilmStage::StripClass(*Viewer)) : nullptr;
	if (IsValid(M_Strip))
	{
		Voice->Play(From);
		M_Sound = Voice;
		return;
	}
	if (IsValid(Voice))
	{
		// Without a transcript nothing holds the component, so play it the fire-and-forget way.
		Voice->DestroyComponent();
	}
	M_Sound = UGameplayStatics::SpawnSound2D(Viewer, Sound, 1.f, 1.f, From);
}

void UCoopFilmScene::StopSound()
{
	if (IsValid(M_Strip))
	{
		M_Strip->CloseOverlay();
	}
	M_Strip = nullptr;
	if (auto* Sound = M_Sound.Get(); IsValid(Sound))
	{
		Sound->Stop();
	}
	M_Sound.Reset();
}

void UCoopFilmScene::Speak(const FCoopFilmShot& Row, const float Elapsed, const FCoopFilmMoment& Moment)
{
	const bool bSpeaks = Row.Part == ECoopFilmPart::Tour || Row.Part == ECoopFilmPart::Live;
	if (not bSpeaks || not IsValid(Row.Shot.VoiceLine))
	{
		return;
	}
	if (Moment.bFrozen || Moment.bSkipped)
	{
		// The portrait counts down on its own timer. It starts again at the right word when the clock goes on.
		StopLine();
		M_Spoken = INDEX_NONE;
		return;
	}
	const float Spoken = Elapsed - Row.Shot.VoiceLineDelaySeconds;
	const float Left = Row.Shot.VoiceLine->GetDuration() - Spoken;
	if (Spoken < 0)
	{
		return;
	}
	if (M_Spoken == M_Segment)
	{
		if (Left <= 0)
		{
			StopLine();
		}
		return;
	}
	if (Left <= CoopFilmStage::LateSeconds || StartLine(Row.Shot, Spoken))
	{
		M_Spoken = M_Segment;
	}
}

bool UCoopFilmScene::StartLine(const FMissionCameraTourShot& Shot, const float Elapsed)
{
	auto* Viewer = M_Viewer.Get();
	auto* Portraits = Viewer->GetPlayerPortraitManager();
	auto* Audio = Viewer->GetPlayerAudioController();
	if (not IsValid(Portraits) || not IsValid(Audio) || not IsValid(Portraits->GetHudPortraitWidget()))
	{
		// A viewer who just came back builds the HUD a little later; the next frame tries again.
		return false;
	}
	// The rest of another line would queue this one behind it and off the film's time.
	Portraits->StopCurrentPortraitPlayback();
	if (auto* Voice = CoopBerlinSpeech::FindVoice(*Viewer))
	{
		Audio->StopCustomAnnouncerVoiceLine(Voice->GetSound());
	}
	Portraits->PlayPortrait(Shot.VoiceLinePortrait, Shot.VoiceLine);
	M_Line = Shot.VoiceLine;
	auto* Voice = CoopBerlinSpeech::FindVoice(*Viewer);
	if (Voice && Voice->GetSound() == M_Line && Elapsed > CoopFilmStage::LateSeconds)
	{
		// The subtitles read the playback position, so they jump along.
		Voice->Play(Elapsed);
	}
	return true;
}

void UCoopFilmScene::StopLine()
{
	USoundBase* const Line = M_Line;
	M_Line = nullptr;
	auto* Viewer = M_Viewer.Get();
	if (not IsValid(Line) || not IsValid(Viewer))
	{
		return;
	}
	auto* Voice = CoopBerlinSpeech::FindVoice(*Viewer);
	if (Voice && Voice->GetSound() == Line)
	{
		Voice->SetPitchMultiplier(1);
	}
	if (auto* Portraits = Viewer->GetPlayerPortraitManager(); IsValid(Portraits))
	{
		Portraits->StopPortraitLines({Line});
	}
	// The portrait may have been taken down before its audio; this does nothing when the line is already silent.
	if (auto* Audio = Viewer->GetPlayerAudioController(); IsValid(Audio))
	{
		Audio->StopCustomAnnouncerVoiceLine(Line);
	}
	// A seek restarted the component, after which the audio controller may no longer count the line as its own.
	if (Voice && Voice->GetSound() == Line && Voice->IsPlaying())
	{
		Voice->Stop();
	}
}

void UCoopFilmScene::MatchRate(const double Rate) const
{
	constexpr double Slowest = 0.01;
	const float Pitch = float(FMath::Max(Rate, Slowest));
	if (auto* Sound = M_Sound.Get(); IsValid(Sound))
	{
		Sound->SetPitchMultiplier(Pitch);
	}
	auto* Viewer = M_Viewer.Get();
	auto* Voice = IsValid(M_Line) && Viewer ? CoopBerlinSpeech::FindVoice(*Viewer) : nullptr;
	if (Voice && Voice->GetSound() == M_Line)
	{
		Voice->SetPitchMultiplier(Pitch);
	}
}

void UCoopFilmScene::Rest()
{
	StopLine();
	StopSound();
	RestIntro();
	RestTour();
	RestRunway();
	M_Part.Reset();
	M_Segment = INDEX_NONE;
	M_Spoken = INDEX_NONE;
	bM_HasView = false;
}

void UCoopFilmScene::RestIntro()
{
	if (not M_Part.IsSet() || M_Part.GetValue() != ECoopFilmPart::Intro)
	{
		return;
	}
	if (IsValid(M_Intro))
	{
		M_Intro->CloseIntro();
	}
	M_Intro = nullptr;
	auto* Control = CameraControl();
	const auto* Data = M_Data.Get();
	if (not bM_HasView || not IsValid(Control) || not Data)
	{
		return;
	}
	// The drift stays, as in single player. Only a pan that would have turned back is undone.
	const auto& Intro = Data->Opening.Intro;
	if (Intro.bPanCamera && Intro.PanSettings.bReturnToStartRotation)
	{
		Control->ApplyScriptedCameraPose(M_Pose.Focus, FRotator(M_Player.Pitch, M_Player.Yaw, 0));
	}
}

void UCoopFilmScene::RestTour()
{
	if (not M_Part.IsSet() || M_Part.GetValue() != ECoopFilmPart::Tour)
	{
		return;
	}
	auto* Viewer = M_Viewer.Get();
	if (IsValid(M_Tour))
	{
		FCameraTourPortrait::Release(*M_Tour, IsValid(Viewer) ? Viewer->GetPlayerPortraitManager() : nullptr);
		M_Tour->CloseTour();
	}
	M_Tour = nullptr;
	M_Shots.Reset();
	if (bM_HasView)
	{
		ApplyPose(M_Player);
	}
}

void UCoopFilmScene::RestRunway()
{
	if (not M_Part.IsSet() || M_Part.GetValue() != ECoopFilmPart::Runway)
	{
		return;
	}
	if (IsValid(M_Sequence))
	{
		M_Sequence->Stop();
	}
	M_Sequence = nullptr;
	if (auto* Actor = M_SequenceActor.Get())
	{
		Actor->Destroy();
	}
	M_SequenceActor.Reset();
	auto* Camera = M_Camera.Get();
	auto* Viewer = M_Viewer.Get();
	if (IsValid(Viewer) && Camera && Viewer->GetViewTarget() == Camera)
	{
		Viewer->SetViewTarget(M_Return.Get() ? M_Return.Get() : Viewer->GetPawnOrSpectator());
	}
	if (Camera)
	{
		Camera->Destroy();
	}
	M_Camera.Reset();
	M_Return.Reset();
}

FString UCoopFilmScene::Describe() const
{
	const FString Part = M_Part.IsSet() ? StaticEnum<ECoopFilmPart>()->GetNameStringByValue(int64(M_Part.GetValue()))
		: FString(TEXT("None"));
	return FString::Printf(TEXT("part=%s pose=%.0f,%.0f,%.0f yaw=%.1f pitch=%.1f arm=%.0f line=%s caption=\"%s\""), *Part,
		M_Pose.Focus.X, M_Pose.Focus.Y, M_Pose.Focus.Z, M_Pose.Yaw, M_Pose.Pitch, M_Pose.ArmLength,
		*GetNameSafe(M_Line), *M_Caption);
}
