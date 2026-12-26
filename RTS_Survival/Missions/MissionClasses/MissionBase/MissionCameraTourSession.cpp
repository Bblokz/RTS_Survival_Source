// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionCameraTourSession.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/GameUI/CinematicOverlay/CinematicEasing.h"
#include "RTS_Survival/GameUI/CinematicOverlay/W_CinematicOverlay.h"
#include "RTS_Survival/GameUI/CameraTour/W_MissionCameraTour.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/GameUI/LocationIntro/W_LocationIntro.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace MissionCameraTourSessionPrivate
{
	// A tour that cannot get the screen for this long (unpaused) is skipped; it would no longer fit the moment.
	constexpr float MaxSecondsWaitingForScreen = 45.f;
	// Above the tour widget (W_MissionCameraTour, 6) and the voice-line subtitle strip (7): the prompt sits at the
	// bottom of the screen, where the tour's cinema bar would otherwise cover it.
	constexpr int32 SkipWidgetZOrder = 8;
	// Opening title length when its DurationSeconds is left at 0.
	constexpr float DefaultTitleSeconds = 7.f;
}

bool UMissionCameraTourSession::StartSession(UMissionBase* MissionOwner, const TArray<FMissionCameraTourShot>& Shots,
                                             const FMissionCameraTourSettings& Settings, const int32 ID)
{
	if (not IsValid(MissionOwner))
	{
		RTSFunctionLibrary::ReportError(TEXT("Camera tour could not start: the mission is invalid."));
		return false;
	}
	if (Shots.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Camera tour of mission " + MissionOwner->GetName() + " has no shots.");
		return false;
	}
	M_Mission = MissionOwner;
	M_Shots = Shots;
	for (FMissionCameraTourShot& Shot : M_Shots)
	{
		Shot.Seconds = FMath::Max(0.5f, Shot.Seconds);
		Shot.BlendInSeconds = FMath::Clamp(Shot.BlendInSeconds, 0.f, Shot.Seconds);
	}
	M_Settings = Settings;
	M_Settings.ReturnSeconds = FMath::Max(0.f, M_Settings.ReturnSeconds);
	FitShotsToVoiceLines();
	M_ID = ID;
	M_PlayerController = FRTS_Statics::GetRTSController(MissionOwner);
	M_CameraController = FRTS_Statics::GetPlayerCameraController(MissionOwner);
	if (not GetIsValidPlayerController() || not GetIsValidCameraController())
	{
		return false;
	}
	bM_IsWaitingForScreen = true;
	TryTakeScreen();
	return true;
}

void UMissionCameraTourSession::RequestCancel()
{
	CompleteSession(EMissionCameraTourEnd::Cancelled);
}

void UMissionCameraTourSession::Tick(const float DeltaTime)
{
	if (bM_IsWaitingForScreen)
	{
		TickWaitingForScreen(DeltaTime);
		return;
	}
	if (bM_IsRunning)
	{
		TickRunning();
	}
}

bool UMissionCameraTourSession::IsTickable() const
{
	return (bM_IsWaitingForScreen || bM_IsRunning) && not HasAnyFlags(RF_ClassDefaultObject | RF_BeginDestroyed);
}

TStatId UMissionCameraTourSession::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMissionCameraTourSession, STATGROUP_Tickables);
}

UWorld* UMissionCameraTourSession::GetTickableGameObjectWorld() const
{
	return M_Mission.IsValid() ? M_Mission->GetWorld() : nullptr;
}

void UMissionCameraTourSession::TickWaitingForScreen(const float DeltaTime)
{
	if (TryTakeScreen())
	{
		return;
	}
	M_SecondsWaitedForScreen += DeltaTime;
	if (M_SecondsWaitedForScreen < MissionCameraTourSessionPrivate::MaxSecondsWaitingForScreen)
	{
		return;
	}
	RTSFunctionLibrary::ReportError(TEXT("Camera tour skipped: the screen stayed busy (cinematic, takeover, tech "
		"tree or archive)."));
	CompleteSession(EMissionCameraTourEnd::SkippedScreenBusy);
}

void UMissionCameraTourSession::TickRunning()
{
	using namespace CinematicEasing;
	const float ElapsedSeconds = FMath::Min(GetElapsedSeconds(), GetTotalSeconds());
	const float ShotsTotalSeconds = GetShotsTotalSeconds();

	if (ElapsedSeconds < ShotsTotalSeconds)
	{
		int32 ShotIndex = M_Shots.Num() - 1;
		for (int32 Index = 0; Index < M_Shots.Num(); ++Index)
		{
			if (ElapsedSeconds < GetShotStartSeconds(Index + 1))
			{
				ShotIndex = Index;
				break;
			}
		}
		if (ShotIndex != M_CurrentShotIndex)
		{
			EnterShot(ShotIndex);
			// The mission hears of the shot in Blueprint, which may end the tour there and then.
			if (not bM_IsRunning)
			{
				return;
			}
		}
		const FMissionCameraTourShot& Shot = M_Shots[ShotIndex];
		const float ShotElapsed = ElapsedSeconds - GetShotStartSeconds(ShotIndex);
		TryPlayShotVoiceLine(ShotIndex, ShotElapsed);
		ApplyPose(FCameraTourMath::GetShotPose(Shot, M_BlendFromPose, ShotElapsed, M_PlayerPose.ArmLength,
		                                       GetShotPawnHeight(Shot, ShotElapsed)));
	}
	else
	{
		if (not bM_IsReturning)
		{
			EnterReturn();
		}
		const float ReturnAlpha = EaseInOutSine(GetPhase(ElapsedSeconds, ShotsTotalSeconds, M_Settings.ReturnSeconds));
		ApplyPose(FCameraTourMath::BlendPoses(M_BlendFromPose, M_PlayerPose, ReturnAlpha));
	}
	UpdateWidget(ElapsedSeconds);
	UpdateOpeningTitle(ElapsedSeconds);

	if (ElapsedSeconds >= GetTotalSeconds())
	{
		CompleteSession(EMissionCameraTourEnd::Finished);
	}
}

UPlayerPortraitManager* UMissionCameraTourSession::GetPortraitManager() const
{
	return M_PlayerController.IsValid() ? M_PlayerController->GetPlayerPortraitManager() : nullptr;
}

void UMissionCameraTourSession::HostPortraitOnTour(const FHudPortraitPlace& HudPortraitPlace)
{
	if (not GetIsValidWidget(false))
	{
		return;
	}
	FCameraTourPortrait::Host(*M_Widget, GetPortraitManager(), HudPortraitPlace);
}

void UMissionCameraTourSession::ReleaseTourPortrait() const
{
	if (not GetIsValidWidget(false))
	{
		return;
	}
	FCameraTourPortrait::Release(*M_Widget, GetPortraitManager());
}

bool UMissionCameraTourSession::TryTakeScreen()
{
	if (not M_Mission.IsValid() || not GetIsValidPlayerController(false))
	{
		return false;
	}
	if (not M_PlayerController->GetCanStartScreenTakeover())
	{
		return false;
	}
	// The start-game screen pauses the game without the lock; a cinematic started behind it would play unseen on its
	// real-time clock. Waiting here costs no wait time: the paused game does not tick this session.
	const UPlayerStartGameControl* const StartGameControl = M_PlayerController->FindComponentByClass<
		UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		return false;
	}
	// A MoveCamera move places the pawn every frame until it ends; the tour starts after it.
	if (GetIsValidCameraController() && M_CameraController->GetIsMovingOverTime())
	{
		return false;
	}
	if (not CachePlayerPose())
	{
		return false;
	}
	// Read where the HUD portrait sits while the HUD is still laid out; the takeover hides it.
	const FHudPortraitPlace HudPortraitPlace = FCameraTourPortrait::FindPlace(M_Mission.Get(),
	                                                                          GetPortraitManager());
	if (not M_Mission->OnCinematicTakeOverFromMission(true))
	{
		return false;
	}
	M_Widget = UW_MissionCameraTour::ShowTour(M_PlayerController.Get(), M_Settings.bShowLetterbox,
	                                          M_Settings.LetterboxHeightFraction);
	HostPortraitOnTour(HudPortraitPlace);
	ShowOpeningTitle();
	PlayStartSound();
	const UWorld* const World = GetTickableGameObjectWorld();
	M_StartRealSeconds = World != nullptr ? World->GetRealTimeSeconds() : 0.0;
	M_BlendFromPose = M_PlayerPose;
	M_LastAppliedPose = M_PlayerPose;
	bM_IsWaitingForScreen = false;
	bM_IsRunning = true;
	RevealShotAreas();
	if (M_Settings.bAllowSkipping)
	{
		CreateSkipWidget();
	}
	return true;
}

void UMissionCameraTourSession::FitShotsToVoiceLines()
{
	for (FMissionCameraTourShot& Shot : M_Shots)
	{
		if (Shot.VoiceLine == nullptr)
		{
			continue;
		}
		Shot.VoiceLineDelaySeconds = FMath::Max(0.f, Shot.VoiceLineDelaySeconds);
		const float LineSeconds = Shot.VoiceLine->GetDuration();
		// Looping or procedural sounds report a huge duration; those keep the authored length.
		if (LineSeconds <= 0.f || LineSeconds >= INDEFINITELY_LOOPING_DURATION)
		{
			continue;
		}
		const float NeededSeconds = Shot.VoiceLineDelaySeconds + LineSeconds
			+ FCameraTourMath::VoiceLineTailSeconds;
		Shot.Seconds = FMath::Max(Shot.Seconds, NeededSeconds);
	}
}

void UMissionCameraTourSession::ShowOpeningTitle()
{
	const FMissionCameraTourOpeningTitle& Title = M_Settings.OpeningTitle;
	if (not Title.bShowTitle || not GetIsValidPlayerController(false))
	{
		return;
	}
	FLocationIntroPresentation Presentation = Title.Presentation;
	// One set of bars: the title's sit exactly under the tour's, so its own fade-out never shows.
	Presentation.bShowLetterbox = M_Settings.bShowLetterbox;
	Presentation.LetterboxHeightFraction = M_Settings.LetterboxHeightFraction;
	const float RequestedSeconds = Title.DurationSeconds > 0.f
		                               ? Title.DurationSeconds
		                               : MissionCameraTourSessionPrivate::DefaultTitleSeconds;
	M_TitleSeconds = FMath::Max(RequestedSeconds, UW_LocationIntro::GetMinDurationSeconds(Title.Texts, Presentation));
	M_TitleWidget = UW_LocationIntro::ShowIntro(M_PlayerController.Get(), Title.Texts, Presentation, M_TitleSeconds);
	if (M_TitleWidget == nullptr)
	{
		M_TitleSeconds = 0.f;
		return;
	}
	if (Presentation.IntroSound != nullptr && M_Mission.IsValid())
	{
		UGameplayStatics::PlaySound2D(M_Mission.Get(), Presentation.IntroSound);
	}
}

void UMissionCameraTourSession::UpdateOpeningTitle(const float ElapsedSeconds)
{
	if (not IsValid(M_TitleWidget))
	{
		return;
	}
	if (bM_IsReturning || ElapsedSeconds >= M_TitleSeconds)
	{
		CloseOpeningTitle();
		return;
	}
	M_TitleWidget->SetElapsedSeconds(ElapsedSeconds);
}

void UMissionCameraTourSession::CloseOpeningTitle()
{
	if (IsValid(M_TitleWidget))
	{
		M_TitleWidget->CloseIntro();
	}
	M_TitleWidget = nullptr;
}

void UMissionCameraTourSession::TryPlayShotVoiceLine(const int32 ShotIndex, const float ShotElapsedSeconds)
{
	if (ShotIndex <= M_LastVoicedShotIndex || not M_Shots.IsValidIndex(ShotIndex))
	{
		return;
	}
	const FMissionCameraTourShot& Shot = M_Shots[ShotIndex];
	if (Shot.VoiceLine == nullptr)
	{
		M_LastVoicedShotIndex = ShotIndex;
		return;
	}
	if (ShotElapsedSeconds < Shot.VoiceLineDelaySeconds || not M_Mission.IsValid())
	{
		return;
	}
	M_LastVoicedShotIndex = ShotIndex;
	M_Mission->PlayPortrait(Shot.VoiceLinePortrait, Shot.VoiceLine);
	M_HandedShotVoiceLines.Add(Shot.VoiceLine);
}

void UMissionCameraTourSession::PlayStartSound()
{
	if (M_Settings.StartSound == nullptr || not M_Mission.IsValid())
	{
		return;
	}
	// On its own audio component, so the subtitle strip can follow the playback; the strip keeps the component alive
	// and stays until the line ends, also when the tour is skipped first.
	UAudioComponent* const VoiceLine = UGameplayStatics::CreateSound2D(M_Mission.Get(), M_Settings.StartSound);
	const UW_CinematicOverlay* const Overlay = IsValid(VoiceLine) && GetIsValidPlayerController(false)
		                                           ? UW_CinematicOverlay::ShowForVoiceLine(
			                                           M_PlayerController.Get(), VoiceLine,
			                                           M_PlayerController->M_CinematicOverlayWidgetClass)
		                                           : nullptr;
	if (Overlay == nullptr)
	{
		// No transcript: nothing holds the component, so play it the fire-and-forget way.
		if (IsValid(VoiceLine))
		{
			VoiceLine->DestroyComponent();
		}
		M_StartSoundComponent = UGameplayStatics::SpawnSound2D(M_Mission.Get(), M_Settings.StartSound);
		return;
	}
	VoiceLine->Play();
	M_StartSoundComponent = VoiceLine;
}

void UMissionCameraTourSession::StopTourVoiceLines()
{
	if (UAudioComponent* const StartSound = M_StartSoundComponent.Get(); IsValid(StartSound) && StartSound->IsPlaying())
	{
		StartSound->Stop();
	}
	M_StartSoundComponent.Reset();
	if (M_HandedShotVoiceLines.IsEmpty())
	{
		return;
	}
	if (UPlayerPortraitManager* const PortraitManager = GetPortraitManager(); IsValid(PortraitManager))
	{
		PortraitManager->StopPortraitLines(M_HandedShotVoiceLines);
	}
	M_HandedShotVoiceLines.Reset();
}

void UMissionCameraTourSession::RevealShotAreas() const
{
	if (not M_Mission.IsValid())
	{
		return;
	}
	const float RevealSeconds = GetTotalSeconds() + FCameraTourMath::RevealMarginSeconds;
	for (const FCameraTourReveal& Reveal : FCameraTourMath::GetReveals(M_Shots))
	{
		M_Mission->RevealAreaForSeconds(Reveal.Centre, Reveal.Radius, RevealSeconds);
	}
}

void UMissionCameraTourSession::CreateSkipWidget()
{
	if (not GetIsValidPlayerController() || not M_PlayerController->GetIsValidHoldToSkipWidgetClass())
	{
		return;
	}
	M_SkipWidget = CreateWidget<UW_HoldToSkip>(M_PlayerController.Get(), M_PlayerController->M_HoldToSkipWidgetClass);
	if (not GetIsValidSkipWidget())
	{
		return;
	}
	// The prompt hears Space through its own input preprocessor, so the game keeps its input mode.
	if (M_Mission->IsBerlinArrival())
	{
		M_SkipWidget->RequireFreshPress();
	}
	M_SkipWidget->AddToViewport(MissionCameraTourSessionPrivate::SkipWidgetZOrder);
	M_SkipWidget->OnHoldCompleted.AddDynamic(this, &UMissionCameraTourSession::HandleSkipHoldCompleted);
}

void UMissionCameraTourSession::RemoveSkipWidget()
{
	// Only skippable tours ever have the prompt, so a missing one is no error here.
	if (not GetIsValidSkipWidget(false))
	{
		M_SkipWidget = nullptr;
		return;
	}
	M_SkipWidget->OnHoldCompleted.RemoveDynamic(this, &UMissionCameraTourSession::HandleSkipHoldCompleted);
	M_SkipWidget->StopHold();
	M_SkipWidget->RemoveFromParent();
	M_SkipWidget = nullptr;
}

void UMissionCameraTourSession::HandleSkipHoldCompleted()
{
	RemoveSkipWidget();
	CloseOpeningTitle();
	StopTourVoiceLines();
	const UWorld* const World = GetTickableGameObjectWorld();
	if (not bM_IsRunning || bM_IsReturning || World == nullptr)
	{
		return;
	}
	bM_WasSkipped = true;
	M_StartRealSeconds = World->GetRealTimeSeconds() - GetShotsTotalSeconds();
}

bool UMissionCameraTourSession::CachePlayerPose()
{
	if (not GetIsValidCameraController())
	{
		return false;
	}
	FRotator PawnRotation;
	float ArmLength = 0.f;
	if (not M_CameraController->GetCameraPawnPose(M_PlayerPawnLocation, PawnRotation)
		|| not M_CameraController->GetScriptedCameraArmState(ArmLength, M_ArmRelativeRotation))
	{
		RTSFunctionLibrary::ReportError(TEXT("Camera tour: no camera pawn or spring arm, the tour cannot show."));
		bM_HasCameraPose = false;
		return false;
	}
	// The focus at the pawn's own height maps back onto the pawn exactly (see ApplyPose).
	M_PlayerPose.Focus = M_PlayerPawnLocation;
	M_PlayerPose.Yaw = PawnRotation.Yaw;
	M_PlayerPose.Pitch = PawnRotation.Pitch;
	M_PlayerPose.ArmLength = ArmLength;
	M_PlayerPose.PawnHeight = M_PlayerPawnLocation.Z;
	M_ShotPawnHeight = M_CameraController->GetReferenceCameraPawnHeight();
	bM_HasCameraPose = true;
	return true;
}

float UMissionCameraTourSession::GetShotStartSeconds(const int32 ShotIndex) const
{
	float StartSeconds = 0.f;
	for (int32 Index = 0; Index < ShotIndex && Index < M_Shots.Num(); ++Index)
	{
		StartSeconds += M_Shots[Index].Seconds;
	}
	return StartSeconds;
}

float UMissionCameraTourSession::GetShotsTotalSeconds() const
{
	return GetShotStartSeconds(M_Shots.Num());
}

float UMissionCameraTourSession::GetTotalSeconds() const
{
	return GetShotsTotalSeconds() + M_Settings.ReturnSeconds;
}

void UMissionCameraTourSession::EnterShot(const int32 ShotIndex)
{
	M_CurrentShotIndex = ShotIndex;
	M_BlendFromPose = M_LastAppliedPose;
	if (GetIsValidWidget(false) && M_Shots.IsValidIndex(ShotIndex))
	{
		M_Widget->SetCaption(M_Shots[ShotIndex].Title, M_Shots[ShotIndex].Subtitle);
	}
	if (M_Mission.IsValid())
	{
		M_Mission->OnCameraTourShotStarted(this, M_ID, ShotIndex);
	}
}

void UMissionCameraTourSession::EnterReturn()
{
	bM_IsReturning = true;
	M_CurrentShotIndex = INDEX_NONE;
	M_BlendFromPose = M_LastAppliedPose;
}

float UMissionCameraTourSession::GetShotPawnHeight(const FMissionCameraTourShot& Shot, const float ShotElapsedSeconds) const
{
	if (not M_Settings.bPawnFollowsFocus)
	{
		return M_ShotPawnHeight;
	}
	// The same ease as the shot's own move.
	const float TimeShare = FMath::Clamp(ShotElapsedSeconds / Shot.Seconds, 0.f, 1.f);
	const float Way = FMath::Lerp(Shot.WayStart, Shot.WayEnd, TimeShare);
	return FMath::Lerp(Shot.FocusStart.Z, Shot.FocusEnd.Z, CinematicEasing::EaseInOutSine(Way));
}

void UMissionCameraTourSession::ApplyPose(const FCameraTourPose& Pose)
{
	M_LastAppliedPose = Pose;
	if (not bM_HasCameraPose || not GetIsValidCameraController(false))
	{
		return;
	}
	M_CameraController->ApplyScriptedCameraPoseWithHeight(
		FCameraTourMath::GetPawnLocation(Pose, M_ArmRelativeRotation), FRotator(Pose.Pitch, Pose.Yaw, 0.f));
	M_CameraController->ApplyScriptedCameraArmLength(Pose.ArmLength);
}

void UMissionCameraTourSession::UpdateWidget(const float ElapsedSeconds) const
{
	if (not GetIsValidWidget(false))
	{
		return;
	}
	M_Widget->SetBars(FCameraTourMath::GetBarsShown(ElapsedSeconds, GetTotalSeconds(), M_Settings.ReturnSeconds));

	if (not M_Shots.IsValidIndex(M_CurrentShotIndex))
	{
		M_Widget->SetCaptionVisibility(0.f);
		return;
	}
	const float ShotSeconds = M_Shots[M_CurrentShotIndex].Seconds;
	const float ShotElapsed = ElapsedSeconds - GetShotStartSeconds(M_CurrentShotIndex);
	M_Widget->SetCaptionVisibility(FCameraTourMath::GetCaptionShown(ShotElapsed, ShotSeconds));
}

void UMissionCameraTourSession::CompleteSession(const EMissionCameraTourEnd EndReason)
{
	if (bM_HasCompleted)
	{
		return;
	}
	const bool bHeldScreen = bM_IsRunning;
	bM_HasCompleted = true;
	bM_IsRunning = false;
	bM_IsWaitingForScreen = false;
	M_CurrentShotIndex = INDEX_NONE;
	RemoveSkipWidget();
	CloseOpeningTitle();

	if (bHeldScreen)
	{
		RestorePlayerView();
	}
	if (GetIsValidWidget(false))
	{
		// A line still playing moves back to the HUD portrait, which shows again below.
		ReleaseTourPortrait();
		M_Widget->CloseTour();
	}
	M_Widget = nullptr;

	if (not M_Mission.IsValid())
	{
		// The mission is being destroyed: still give the player the HUD and the camera back.
		if (bHeldScreen && GetIsValidPlayerController(false))
		{
			M_PlayerController->OnCinematicTakeOver(false);
		}
		return;
	}
	if (bHeldScreen)
	{
		M_Mission->OnCinematicTakeOverFromMission(false);
	}
	M_Mission->OnCameraTourSessionEnded(this, M_ID, EndReason);
}

void UMissionCameraTourSession::RestorePlayerView()
{
	if (not bM_HasCameraPose || not GetIsValidCameraController(false))
	{
		return;
	}
	M_CameraController->ApplyScriptedCameraPoseWithHeight(M_PlayerPawnLocation,
	                                                       FRotator(M_PlayerPose.Pitch, M_PlayerPose.Yaw, 0.f));
	M_CameraController->ApplyScriptedCameraArmLength(M_PlayerPose.ArmLength);
}

float UMissionCameraTourSession::GetCurrentSeconds() const
{
	if (not bM_IsRunning)
	{
		return static_cast<float>(INDEX_NONE);
	}
	const float Seconds = FMath::Min(GetElapsedSeconds(), GetTotalSeconds());
	return bM_WasSkipped ? FMath::Max(Seconds, GetShotsTotalSeconds()) : Seconds;
}

float UMissionCameraTourSession::GetElapsedSeconds() const
{
	const UWorld* const World = GetTickableGameObjectWorld();
	if (World == nullptr)
	{
		return 0.f;
	}
	return static_cast<float>(World->GetRealTimeSeconds() - M_StartRealSeconds);
}

bool UMissionCameraTourSession::GetIsValidPlayerController(const bool bReportError) const
{
	if (M_PlayerController.IsValid())
	{
		return true;
	}
	if (bReportError)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, TEXT("M_PlayerController"), TEXT("UMissionCameraTourSession::GetIsValidPlayerController"), this);
	}
	return false;
}

bool UMissionCameraTourSession::GetIsValidCameraController(const bool bReportError) const
{
	if (M_CameraController.IsValid())
	{
		return true;
	}
	if (bReportError)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, TEXT("M_CameraController"), TEXT("UMissionCameraTourSession::GetIsValidCameraController"), this);
	}
	return false;
}

bool UMissionCameraTourSession::GetIsValidSkipWidget(const bool bReportError) const
{
	if (IsValid(M_SkipWidget))
	{
		return true;
	}
	if (bReportError)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, TEXT("M_SkipWidget"), TEXT("UMissionCameraTourSession::GetIsValidSkipWidget"), this);
	}
	return false;
}

bool UMissionCameraTourSession::GetIsValidWidget(const bool bReportError) const
{
	if (IsValid(M_Widget))
	{
		return true;
	}
	if (bReportError)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, TEXT("M_Widget"), TEXT("UMissionCameraTourSession::GetIsValidWidget"), this);
	}
	return false;
}
