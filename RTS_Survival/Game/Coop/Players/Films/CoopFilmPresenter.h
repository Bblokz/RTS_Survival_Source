#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CoreMinimal.h"
#include "CoopFilmDirector.h"
#include "CoopFilmPresenter.generated.h"

class UCoopFilmCatalogue;
class UCoopFilmOverlay;
class UCoopFilmScene;
class UW_HoldToSkip;
class FCoopSpaceInput;

/** @brief Feed both viewers the same applied film state. Local teardown has no gameplay continuation. */
UCLASS(Transient)
class UCoopFilmPresenter final : public UObject
{
	GENERATED_BODY()
public:
	TFunction<void(FCoopFilmVote)> Send;
	bool Revealed(const FVector& Location) const;
	void AppendReveals(TArray<FVector>& Buffer, double Scale) const;
	TFunction<TOptional<FVector>(uint64, int64)> SubjectAt;

	TFunction<void(uint32, int64, bool)> Edge;
	// Name of the other player for the line about the skip; empty uses a neutral one.
	TFunction<FString()> OtherName;
	/** @return True while a film holds this screen; false between films and in their live windows. */
	bool OnScreen() const { return bM_Screen; }
	/** @brief Bind to the local viewer independently of delegated army control.
	 * @param Controller Owning local endpoint.
	 * @param Data Retained cue preload.
	 * @param Viewer Frozen seat.
	 * @return False blocks readiness.
	 */
	bool Bind(APlayerController& Controller, UCoopFilmCatalogue& Data, uint8 Viewer);
	bool Seek(FCoopFilmState Row, FCoopFilmClock Clock);
	void Close();
	void LostFocus();
	void Space(bool bPressed, bool bRepeat);
#if RTS_WITH_MAP_TESTS
	bool DriveHold(double Duration);
#endif
	virtual void BeginDestroy() override;
private:
	UPROPERTY()
	TWeakObjectPtr<APlayerController> M_Controller;
	UPROPERTY()
	TWeakObjectPtr<UCoopFilmCatalogue> M_Data;
	UPROPERTY()
	TObjectPtr<UCoopFilmOverlay> M_Overlay;
	UPROPERTY()
	TObjectPtr<UCoopFilmScene> M_Scene;
	UPROPERTY()
	TObjectPtr<UW_HoldToSkip> M_Hold;
	TSharedPtr<FCoopSpaceInput> M_Input;
	// These circles are read only by S6 local drawing. They never enter exploration or the target grid.
	TArray<FVector> M_Circles;
	// World seconds, because the fog stays open a little longer than the film.
	double M_RevealUntil = 0;
	// Film offset at which the circles close. The world time above follows it while the film clock runs.
	int64 M_RevealEnd = 0;
	void Reveal(TArray<FVector> Circles, int64 End);
	void ExtendReveal();
	FCoopFilmState M_Row;
	FCoopFilmClock M_Clock;
	uint32 M_Closed = 0;
	uint8 M_Viewer = 0;
	int32 M_Segment = INDEX_NONE;
	int64 M_LeaveFrom = 0;
	FString M_Ballot;
	double M_Pressed = -1;
#if RTS_WITH_MAP_TESTS
	// End the injected physical press at the prescribed time even if Slate samples the next frame late.
	double M_DriveDuration = 0;
#endif
	bool FullHold() const;
	bool HasInputFocus() const;
	bool bM_Open = false;
	bool bM_WasCameraLocked = false;
	// Screen, HUD, camera and movement keys belong to the film.
	bool bM_Screen = false;
	bool bM_Completed = false;
	bool bM_Sent = false;
	bool bM_Frozen = false;
	bool Open();
	bool Prompt();
	void RemovePrompt();
	bool TakeScreen();
	void GiveScreen();
	void SetTakeover(bool bTaken) const;
	/** @brief Bring this screen to the current moment of a running film, live windows included. */
	bool ShowRunning();
	void Show();
	void ShowBallot();
	FText BallotLine() const;
	void Report() const;
	void Submit();
	UFUNCTION()
	void Completed();
};
