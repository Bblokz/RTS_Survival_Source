#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DataAsset.h"
#include "Fonts/SlateFontInfo.h"
#include "CoopFilmDirector.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwayTakeOffCinematic.h"
#include "RTS_Survival/GameUI/CameraTour/CameraTourMath.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "RTS_Survival/GameUI/LocationIntro/LocationIntroTypes.h"
#include "CoopFilmCatalogue.generated.h"

class UW_HoldToSkip;

/** @brief Hide the player's own HUD while a film holds the screen and show who wants to skip it.
 * TakeScreen and ReleaseScreen bracket the local HUD takeover. Present replaces the line above the skip prompt;
 * bars, titles, captions and subtitles are the single-player widgets the film scene shows.
 */
UCLASS(Abstract, Blueprintable)
class UCoopFilmOverlay : public UUserWidget
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintNativeEvent)
	void Present(const FText& Ballot);
	virtual void Present_Implementation(const FText& Ballot)
	{
	}
	/** @brief The skip prompt's own font, so both lines read as one. */
	virtual void MatchPrompt(const FSlateFontInfo& Font)
	{
	}
	UFUNCTION(BlueprintNativeEvent)
	void TakeScreen();
	virtual void TakeScreen_Implementation()
	{
	}
	UFUNCTION(BlueprintNativeEvent)
	void ReleaseScreen();
	virtual void ReleaseScreen_Implementation()
	{
	}
};

/** What one stretch of a film shows. */
UENUM()
enum class ECoopFilmPart : uint8
{
	// One shot of a camera tour over the player's own camera pawn.
	Tour,
	// Location title while the player's own camera drifts.
	Intro,
	// The players have their screens back; only the shot's portrait line plays.
	Live,
	// The camera eases back from the last tour shot to the player's own view.
	Return,
	// The take-off camera beside the runway.
	Runway
};

/** @brief One stretch of a film with a fixed length, so a clock offset always finds the same moment. */
USTRUCT()
struct FCoopFilmShot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	int32 DurationMs = 0;
	UPROPERTY(EditAnywhere)
	ECoopFilmPart Part = ECoopFilmPart::Tour;
	// Tour uses all of it; a live part only its voice line, speaker and delay.
	UPROPERTY(EditAnywhere)
	FMissionCameraTourShot Shot;
};

/** @brief The single-player ShowLocationIntro request. That struct is not reflected, so an asset cannot hold it. */
USTRUCT()
struct FCoopFilmIntro
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FLocationIntroTexts Texts;
	UPROPERTY(EditAnywhere)
	FLocationIntroPresentation Presentation;
	// World-space move of the camera pawn over the whole intro.
	UPROPERTY(EditAnywhere)
	FVector CameraOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere)
	bool bPanCamera = false;
	UPROPERTY(EditAnywhere)
	FLocationIntroPanSettings PanSettings;
	// Fog lifted around the middle of the drift; zero reveals nothing.
	UPROPERTY(EditAnywhere)
	float RevealRadius = 0;
	UPROPERTY(EditAnywhere)
	float RevealHoldSeconds = 0;
};

USTRUCT()
struct FCoopFilmCut
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	TArray<FCoopFilmShot> Shots;
	UPROPERTY(EditAnywhere)
	FCoopFilmIntro Intro;
	// Bars, return and opening line of the cut's one camera tour.
	UPROPERTY(EditAnywhere)
	FMissionCameraTourSettings Settings;

	int64 Duration() const;
	int32 Segment(int64 Offset, int64& Local) const;
	bool Ready() const;
	/** @return The first live part that ends after Offset, relative to the start of the film. */
	FCoopFilmWindow LiveAfter(int64 Offset) const;
	/**
	 * @brief Collect the cut's camera tour, so the scene can seek to any moment of it.
	 * @param Tour Receives the shots in order.
	 * @return Offset at which the first shot begins.
	 */
	int64 CollectTour(TArray<FMissionCameraTourShot>& Tour) const;

private:
	bool ReadyPart(int32 Index) const;
};

/** @brief Preload on both machines so a late viewer can seek straight into one shot. */
UCLASS()
class UCoopFilmCatalogue final : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere)
	FCoopFilmCut Opening;
	UPROPERTY(EditAnywhere)
	FCoopFilmCut Reichstag;
	UPROPERTY(EditAnywhere)
	FCoopFilmCut Sturmovik;
	UPROPERTY(EditAnywhere)
	TSoftClassPtr<UW_HoldToSkip> Hold;
	UPROPERTY(EditAnywhere)
	TSoftClassPtr<UCoopFilmOverlay> Overlay;
	UPROPERTY(EditAnywhere)
	FEnemyRunwayTakeOffCinematicSettings Camera;
	UPROPERTY(EditAnywhere)
	FAircraftRunwayTakeOffRoute Runway;
	// Positions on the P2 predicted path, equally spaced over the takeoff shot from 60 m remaining.
	UPROPERTY(EditAnywhere)
	TArray<FVector> Trajectory;

	bool Ready() const;
	const FCoopFilmCut& Cut(uint8 Cue) const;
	/**
	 * @brief Camera of the take-off shot.
	 * @param Alpha How far the shot is, before easing.
	 * @param Subject Live aircraft location; unset uses the predicted path.
	 * @param Lift Height added when something blocks the view of the lift-off point.
	 * @return World transform of the camera.
	 */
	FTransform RunwayPose(float Alpha, TOptional<FVector> Subject, float Lift = 0) const;
};
