#pragma once

#include "CoreMinimal.h"
#include "CoopFilmCatalogue.h"
#include "RTS_Survival/GameUI/CameraTour/CameraTourPortrait.h"
#include "UObject/Object.h"
#include "CoopFilmScene.generated.h"

class ACameraActor;
class ACPPController;
class ALevelSequenceActor;
class UAudioComponent;
class ULevelSequencePlayer;
class UPlayerCameraController;
class UW_CinematicOverlay;
class UW_LocationIntro;
class UW_MissionCameraTour;

/** @brief One moment on the shared film clock, as one viewer has to see it. */
struct FCoopFilmMoment
{
	uint8 Cue = 0;
	// Milliseconds since the first frame of the film.
	int64 Offset = 0;
	double Rate = 1;
	// 0 while the film plays, then up to 1 at its early end; the camera and the bars use it to ease away.
	float Leaving = 0;
	bool bSkipped = false;
	bool bFrozen = false;
	TOptional<FVector> Subject;
};

/**
 * @brief Shows a film moment with the single-player widgets, voices and camera maths, on the viewer's own camera pawn.
 * The presenter takes the screen first and calls Show every frame; any offset can follow any other, so a viewer who
 * returns in the middle seeks. Rest puts the camera, portrait and sounds of the current part back.
 */
UCLASS(Transient)
class UCoopFilmScene final : public UObject
{
	GENERATED_BODY()
public:
	// Circles (X, Y, radius) to lift from the fog, and the film offset in ms at which they close again.
	TFunction<void(TArray<FVector>, int64)> Reveal;
	void Bind(ACPPController& Viewer, UCoopFilmCatalogue& Data);
	/** @brief Call before the HUD is hidden: the tour shows its portrait where the HUD had it. */
	void RememberPortrait();
	void Show(const FCoopFilmMoment& Moment);
	void Rest();
	int32 Segment() const { return M_Segment; }
	/** @return Part, camera and caption on screen, for the log both machines are compared by. */
	FString Describe() const;

private:
	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_Viewer;
	UPROPERTY()
	TWeakObjectPtr<UCoopFilmCatalogue> M_Data;
	UPROPERTY()
	TObjectPtr<UW_LocationIntro> M_Intro;
	UPROPERTY()
	TObjectPtr<UW_MissionCameraTour> M_Tour;
	UPROPERTY()
	TObjectPtr<UW_CinematicOverlay> M_Strip;
	// The tour's opening line on its own component, so its subtitles follow the playback.
	UPROPERTY()
	TWeakObjectPtr<UAudioComponent> M_Sound;
	// The line this film handed to the portrait manager.
	UPROPERTY()
	TObjectPtr<USoundBase> M_Line;
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Return;
	UPROPERTY()
	TWeakObjectPtr<ACameraActor> M_Camera;
	UPROPERTY()
	TWeakObjectPtr<ALevelSequenceActor> M_SequenceActor;
	UPROPERTY()
	TObjectPtr<ULevelSequencePlayer> M_Sequence;
	UPROPERTY(Transient)
	TArray<FMissionCameraTourShot> M_Shots;

	FHudPortraitPlace M_Portrait;
	// The viewer's own camera when the current part began; tours leave from it and come back to it.
	FCameraTourPose M_Player;
	FCameraTourPose M_Pose;
	FRotator M_ArmRotation = FRotator::ZeroRotator;
	float M_ShotHeight = 0;
	FString M_Caption;
	float M_Lift = 0;
	int64 M_TourBegin = 0;
	int32 M_Segment = INDEX_NONE;
	int32 M_Spoken = INDEX_NONE;
	// Unset between parts. The return belongs to the tour it ends.
	TOptional<ECoopFilmPart> M_Part;
	bool bM_HasView = false;
	bool bM_Sounded = false;

	UPlayerCameraController* CameraControl() const;
	bool CaptureView();
	void EnterSegment(int32 Index, const FCoopFilmCut& Cut);
	void Enter(ECoopFilmPart Part, const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut);
	void EnterIntro(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut);
	void EnterTour(const FCoopFilmCut& Cut);
	void EnterRunway(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut);
	void ShowIntro(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut, float Elapsed);
	void ShowTour(const FCoopFilmMoment& Moment, const FCoopFilmCut& Cut, float ShotElapsed);
	void ShowRunway(const FCoopFilmMoment& Moment, float Elapsed);
	void ApplyPose(const FCameraTourPose& Pose);
	float FindLift(const UWorld& World) const;
	void PlayOpening(USoundBase* Sound, float Elapsed, const FCoopFilmMoment& Moment);
	void StopSound();
	void Speak(const FCoopFilmShot& Row, float Elapsed, const FCoopFilmMoment& Moment);
	bool StartLine(const FMissionCameraTourShot& Shot, float Elapsed);
	void StopLine();
	void MatchRate(double Rate) const;
	void RestIntro();
	void RestTour();
	void RestRunway();
};
