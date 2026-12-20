#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CoreMinimal.h"
#include "CoopFilmDirector.h"
#include "CoopFilmPresenter.generated.h"

class ACameraActor;
class ALevelSequenceActor;
class UCoopFilmCatalogue;
class UCoopFilmOverlay;
class UW_HoldToSkip;
class ULevelSequencePlayer;
class UAudioComponent;
class FCoopSpaceInput;
struct FCoopFilmShot;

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
	TWeakObjectPtr<AActor> M_Return;
	UPROPERTY()
	TWeakObjectPtr<ACameraActor> M_Camera;
	UPROPERTY()
	TWeakObjectPtr<ALevelSequenceActor> M_SequenceActor;
	UPROPERTY()
	TObjectPtr<ULevelSequencePlayer> M_Sequence;
	UPROPERTY()
	TObjectPtr<UAudioComponent> M_Audio;
	UPROPERTY()
	TObjectPtr<UCoopFilmOverlay> M_Overlay;
	UPROPERTY()
	TObjectPtr<UW_HoldToSkip> M_Hold;
	TSharedPtr<FCoopSpaceInput> M_Input;
	// These circles are read only by S6 local drawing. They never enter exploration or the target grid.
	TArray<FVector> M_Circles;
	int64 M_Expiry = 0;
	void Reveal(const FVector& Centre, float Radius, int64 Expiry);
	FCoopFilmState M_Row;
	FCoopFilmClock M_Clock;
	uint32 M_Closed = 0;
	uint8 M_Viewer = 0;
	int32 M_Segment = INDEX_NONE;
	int32 M_Count = INDEX_NONE;
	double M_Pressed = -1;
#if RTS_WITH_MAP_TESTS
	// End the injected physical press at the prescribed time even if Slate samples the next frame late.
	double M_DriveDuration = 0;
#endif
	bool FullHold() const;
	bool HasInputFocus() const;
	bool bM_Open = false;
	bool bM_WasCameraLocked = false;
	bool bM_Line = false;
	bool bM_Completed = false;
	bool bM_Sent = false;
	bool bM_Frozen = false;
	bool Open();
	bool Prompt();
	void RemovePrompt();
	void RefreshInput();
	void Pose(const FCoopFilmShot& Shot, int64 Local);
	int64 AudioOffset(int64 Local) const;
	void Enter(const FCoopFilmShot& Shot, int64 Local);
	void Submit();
	UFUNCTION()
	void Completed();
};
