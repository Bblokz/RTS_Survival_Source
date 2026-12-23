#pragma once

#include "../Missions/Journal/CoopMissionJournal.h"
#include "Arrival/CoopArrivalDirector.h"
#include "CoopPlayerWire.h"

struct FRTSMatchStart;
struct FRTSNetWorldRecord;
class ARTSNetStateChannel;
class UCoopFilmCatalogue;
class UCoopFilmPresenter;

/** @brief Retain this in the admitted Berlin world context, independent of S7 endpoint lifetime. */
struct FCoopPlayers
{
	FCoopStartArea Areas[2];
	FCoopArrivalDirector Arrival;
	FCoopFilmDirector Films;
	TSharedPtr<FCoopSupplyCoordinator> Bay;
	TWeakObjectPtr<ASupplyPoint> Crane;
	TWeakObjectPtr<UCoopFilmPresenter> Presenter;
	TWeakObjectPtr<UCoopBerlinArrival> Army;
	TWeakObjectPtr<UCoopFilmCatalogue> Catalogue;
	FCoopFilmClock Clock;
	FCoopFilmState Applied;
	int32 LastSegment = INDEX_NONE;
	FCoopBayLook Previous;
	uint16 Version = 0;
	uint32 PublishedGeneration = 0;
	bool bStarted = false;
	// Milliseconds into the opening film at which both headquarters trucks appear. Zero brings them at once.
	int64 ArrivalOffset = 0;

	/** @brief Bind only to a validated map and a GC-owned local presenter.
	 * @param Point Single crane from P5.
	 * @param Data Retained arrival preload.
	 * @param Cuts Retained film preload.
	 * @param Local Presenter with UI, fog, ballot and subject callbacks.
	 * @return False is a setup failure.
	 */
	bool Bind(ASupplyPoint& Point, UCoopBerlinArrival& Data, UCoopFilmCatalogue& Cuts, UCoopFilmPresenter& Local);
	bool StartView(class ACPPController& Controller, uint8 Viewer);
	bool Deploy(UWorld& World, uint8 Owner);
	bool Step(FRTSMatchStart& Start);
	bool Present();
	/** @brief Keep P1 fields independent of memory layout. The last two are the live window that runs now or next.
	 * @param Row Host publication or frozen cut.
	 * @param Stamp Effective simulation time.
	 * @return Empty for invalid data, otherwise the P1 Film field list.
	 */
	TArray<uint32> FilmFields(const FCoopFilmState& Row, int64 Stamp) const;
	bool ReadFilmFields(TConstArrayView<uint32> Fields);
	FCoopRow JournalFilm(const FCoopFilmState& Film) const;
	bool ReadJournal(const FCoopRow& Row);
	bool Blocked() const;
	/** @return True while the opening gives both players their screens and orders back for an advisor line. */
	bool OpeningLive() const;
	bool Publish(ARTSNetStateChannel& Stream, FRTSNetWorldRecord& Out);
	bool Restore(const ARTSNetStateChannel& Stream, const FRTSNetWorldRecord& Record);
	bool Settled(uint8 Owner) const;
	void Shutdown();

private:
	bool bM_Deploying = false;
	int64 M_DeployStamp = 0;
	bool BeginArrival();
	/** @return True once the opening film shows the moment of the trucks, or no longer plays. */
	bool ArrivalDue() const;
	/** @return True when Row can come after what this machine last applied. */
	bool Follows(const FCoopFilmState& Row) const;
	/** @return True when Row's live window is one of this machine's own cut. */
	bool OwnWindow(const FCoopFilmState& Row) const;
};
