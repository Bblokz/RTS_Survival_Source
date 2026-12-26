// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmDirector.h"

struct FRTSStartWire;

/** Between the row of the status actor and the film state that Berlin's film code reads. */
namespace CoopParisFilmRows
{
	// Every Paris film has a director and a presenter of its own, so it is always their first film.
	inline constexpr uint32 Instance = 1;

	FCoopParisFilmRow MakeRow(ECoopParisFilm Film, uint32 Serial, const FCoopFilmState& State);
	FCoopFilmState MakeState(const FCoopParisFilmRow& Row);
	/** @return True from the moment the film is planned until its last frame. */
	bool GetHoldsScreens(const FCoopParisFilmRow& Row, int64 Now);
	/** @param OutSerial The film that the guest wants to skip. @return False when the message is damaged. */
	bool ReadVote(FRTSStartWire& Body, uint32& OutSerial);
}

/**
 * @brief The host's list of films: plays them one after another, each at most once in a match. It needs no world.
 * Berlin's director knows three fixed films, so every film here gets a new one that plays it as its opening.
 */
class FCoopParisFilmQueue
{
public:
	/** Length of a film in milliseconds; zero for one that is missing or skipped, which then ends at once. */
	TFunction<int64(ECoopParisFilm)> GetLength;

	void Request(ECoopParisFilm Film);
	void Step(const FCoopFilmClock& Clock);
	/** @param Player 1 or 2. Votes for a film that is over are ignored. */
	void Vote(uint8 Player, uint32 Serial, uint32 Generation, uint32 Round);

	/** @return The running or last film; Film is None before the first one. */
	const FCoopParisFilmRow& GetRow() const { return M_Row; }
	bool GetIsFinished(ECoopParisFilm Film) const;
	int64 GetStartedAt(ECoopParisFilm Film) const;
	/** @return Whether a film runs or waits. */
	bool GetIsBusy() const;

private:
	bool GetIsRunning() const { return M_Director.IsValid(); }
	int64 FindLength(ECoopParisFilm Film) const { return GetLength ? GetLength(Film) : 0; }
	void StartNext();
	void ReadDirector();
	void NoteStart(ECoopParisFilm Film, int64 At);

	TUniquePtr<FCoopFilmDirector> M_Director;
	TArray<ECoopParisFilm> M_Waiting;
	TSet<ECoopParisFilm> M_Requested;
	TSet<ECoopParisFilm> M_Finished;
	TMap<ECoopParisFilm, int64> M_StartedAt;
	FCoopParisFilmRow M_Row;
	int64 M_Now = 0;
};
