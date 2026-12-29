// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"

/**
 * @brief The order in which one player hears the spoken lines: urgent ones cut off less urgent ones, small talk only
 * fills a silence, and a line that comes too late is left out. It needs no world and no sound.
 */
class FCoopParisCueQueue
{
public:
	static constexpr int64 LatestMs = 10000;
	static constexpr int64 PatientLatestMs = 30000;
	// A patient line that waited long can meet its own reminder; within this time after it the reminder is left out.
	static constexpr int64 PatientPauseMs = 15000;

	/**
	 * @brief Takes the rows that this PC has not seen before.
	 * @param Rows The last lines of the status actor.
	 * @param Now Simulation milliseconds.
	 * @param LocalPlayer 1 or 2; lines for the other player are left out.
	 * @param bIsSpeaking Somebody speaks at the moment, whoever it is.
	 */
	void Receive(const TArray<FCoopParisCueRow>& Rows, int64 Now, uint8 LocalPlayer, bool bIsSpeaking);

	/**
	 * @param bIsSpeaking Somebody speaks at the moment.
	 * @param bIsFilmOnScreen Nothing starts during a film.
	 * @return The line to start now; it replaces the one that is playing.
	 */
	TOptional<uint16> Take(int64 Now, bool bIsSpeaking, bool bIsFilmOnScreen);

	/** @brief The reason for this line is gone: it is left out if it still waits. */
	void Forget(uint16 Cue);

private:
	struct FWaiting
	{
		uint16 Cue = 0;
		uint8 Priority = 0;
		int64 At = 0;
		bool bIsPatient = false;
	};

	void Add(const FCoopParisCueRow& Row, bool bIsSpeaking);

	// Sorted by priority; among equal ones the patient first, then in the order in which they came.
	TArray<FWaiting> M_Waiting;
	TOptional<uint16> M_LastSerial;
	TOptional<int64> M_PatientStartedAt;
	// Of the line this queue started last.
	uint8 M_PlayingPriority = 0;
};
