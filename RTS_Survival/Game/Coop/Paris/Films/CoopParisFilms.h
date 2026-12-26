// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilmLine.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilmQueue.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmDirector.h"
#include "UObject/Object.h"

#include "CoopParisFilms.generated.h"

class ACoopParisStatus;
class ACPPController;
class UCoopCueCatalogue;
class UCoopFilmCatalogue;
class UCoopFilmPresenter;
class UCoopParisFilmCatalogue;
struct FRTSControlHeader;
struct FRTSMatchStart;
struct FRTSStartWire;

/**
 * @brief Plays the films of Paris on both screens at the same moment. The host decides when a film starts and counts the
 * votes to skip it; the status actor carries the film to the guest, and each PC shows it on its own camera.
 */
UCLASS(Transient)
class UCoopParisFilms : public UObject
{
	GENERATED_BODY()

public:
	/** Both PCs. @return False when this PC cannot show films; the match then runs without them. */
	bool Start(ACPPController& Viewer, UCoopParisFilmCatalogue& Catalogue, ACoopParisStatus& Status, uint8 LocalPlayer,
	           bool bSkipsFilms);

	/** Both PCs, every frame. The host also moves the running film on and writes it to the status. */
	void Step(FRTSMatchStart& Match);
	void Close();

	/** Host: plays a film as soon as none runs. A film that is missing counts as finished at once. */
	void Request(ECoopParisFilm Film);
	/** Host, before the request: moves the cameras of a film along with the place that it shows. */
	void SetShift(ECoopParisFilm Film, const FVector& Shift) { M_Shifts.Add(Film, Shift); }
	/** Host: the length a film has on the clock; 0 when films are skipped or it is missing. */
	int64 GetLengthMs(ECoopParisFilm Film) const;
	/** Host: whether a requested film has ended or was skipped. */
	bool GetIsFinished(ECoopParisFilm Film) const;
	/** Host: simulation time at which the film started; 0 before that. */
	int64 GetStartedAt(ECoopParisFilm Film) const;
	/** Host: the guest's vote from FRTSCustomCoopMatch::ReceiveFilmVote. @return False when the message is damaged. */
	bool ReceiveVote(const FRTSControlHeader& Header, FRTSStartWire& Body);

	/** Both PCs: a film holds the screens now, or is about to. */
	bool GetHoldsScreens() const;

private:
	/** @return False when Berlin's asset, whose parts every film needs, cannot be used. */
	bool LoadFilmData();
	/** @return False before the connection has a clock. */
	bool ReadClock(const FRTSMatchStart& Match);
	/** @return Whether the match ended without a last film, so that nothing may stay on the screen. */
	bool GetIsCutShort() const;
	void ShowRow(FRTSMatchStart& Match, const FCoopParisFilmRow& Row);
	void OpenFilm(FRTSMatchStart& Match, const FCoopParisFilmRow& Row);
	void BindPresenter(UCoopFilmPresenter& Presenter, uint32 Serial);
	void SendVote(uint32 Serial, const FCoopFilmVote& Ballot);
	void ShowLine(const FCoopParisFilmRow& Row);
	void ClosePresenter();

	UPROPERTY()
	TObjectPtr<UCoopParisFilmCatalogue> M_Catalogue = nullptr;
	// A copy of Berlin's asset: the presenter only accepts a complete one. The film to show takes the place of its opening.
	UPROPERTY()
	TObjectPtr<UCoopFilmCatalogue> M_FilmData = nullptr;
	// Stays after its film, because the fog it lifted closes a few seconds later.
	UPROPERTY()
	TObjectPtr<UCoopFilmPresenter> M_Presenter = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopCueCatalogue> M_Cues = nullptr;
	// The copy only has soft links to these.
	UPROPERTY()
	TArray<TObjectPtr<UObject>> M_LoadedParts;

	TWeakObjectPtr<ACPPController> M_Viewer;
	TWeakObjectPtr<ACoopParisStatus> M_Status;
	FCoopParisFilmQueue M_Queue;
	TMap<ECoopParisFilm, FVector> M_Shifts;
	FCoopParisFilmLine M_Line;
	FCoopFilmClock M_Clock;
	uint32 M_ShownSerial = 0;
	uint8 M_LocalPlayer = 0;
	bool bM_SkipsFilms = false;
	bool bM_CanShow = false;
	bool bM_IsFilmBroken = false;
};
