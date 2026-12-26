// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisFilms.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisFilmCatalogue.h"
#include "GameFramework/WorldSettings.h"
#include "LevelSequence.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmPresenter.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Resume/RTSReturnLobby.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchLink.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisFilmsPrivate
{
	const TCHAR* const BerlinFilmsPath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/Films/DA_CoopBerlin_Films.DA_CoopBerlin_Films");
	constexpr uint8 GuestPlayer = 2;
}

bool UCoopParisFilms::Start(ACPPController& Viewer, UCoopParisFilmCatalogue& Catalogue, ACoopParisStatus& Status,
                            const uint8 LocalPlayer, const bool bSkipsFilms)
{
	M_Viewer = &Viewer;
	M_Catalogue = &Catalogue;
	M_Status = &Status;
	M_LocalPlayer = LocalPlayer;
	bM_SkipsFilms = bSkipsFilms;
	M_Queue.GetLength = [WeakThis = TWeakObjectPtr<UCoopParisFilms>(this)](const ECoopParisFilm Film) -> int64
	{
		return WeakThis.IsValid() ? WeakThis->GetLengthMs(Film) : 0;
	};
	if (bM_SkipsFilms)
	{
		return true;
	}
	bM_CanShow = LoadFilmData();
	if (not bM_CanShow)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: DA_CoopBerlin_Films cannot be used, so this PC shows no films."));
		return false;
	}
	M_Cues = CoopParisCues::LoadCatalogue();
	M_Line.Start(Viewer, M_Cues);
	return true;
}

bool UCoopParisFilms::LoadFilmData()
{
	const UCoopFilmCatalogue* const Berlin = LoadObject<UCoopFilmCatalogue>(nullptr, CoopParisFilmsPrivate::BerlinFilmsPath);
	if (not IsValid(Berlin))
	{
		return false;
	}
	M_FilmData = DuplicateObject<UCoopFilmCatalogue>(Berlin, this);
	// The flags of an asset would keep the copy, and with it the world of this match, alive in the editor.
	M_FilmData->ClearFlags(RF_Public | RF_Standalone);
	M_FilmData->SetFlags(RF_Transient);
	if (not M_Catalogue->Hold.IsNull())
	{
		M_FilmData->Hold = M_Catalogue->Hold;
	}
	if (not M_Catalogue->Overlay.IsNull())
	{
		M_FilmData->Overlay = M_Catalogue->Overlay;
	}
	M_LoadedParts = {M_FilmData->Hold.LoadSynchronous(), M_FilmData->Overlay.LoadSynchronous(),
		M_FilmData->Camera.Sequence.LoadSynchronous()};
	return M_FilmData->Ready();
}

int64 UCoopParisFilms::GetLengthMs(const ECoopParisFilm Film) const
{
	if (bM_SkipsFilms || not bM_CanShow || not IsValid(M_Catalogue))
	{
		return 0;
	}
	const FCoopFilmCut* const Cut = M_Catalogue->FindCut(Film);
	return Cut && Cut->Ready() ? Cut->Duration() : 0;
}

void UCoopParisFilms::Request(const ECoopParisFilm Film)
{
	const bool bIsMissing = not bM_SkipsFilms && Film != ECoopParisFilm::None && GetLengthMs(Film) <= 0;
	if (bIsMissing && not M_Queue.GetIsFinished(Film))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Coop Paris: film %s is missing or damaged and is left out."),
		                                                *UEnum::GetValueAsString(Film)));
	}
	M_Queue.Request(Film);
}

bool UCoopParisFilms::GetIsFinished(const ECoopParisFilm Film) const
{
	return M_Queue.GetIsFinished(Film);
}

int64 UCoopParisFilms::GetStartedAt(const ECoopParisFilm Film) const
{
	return M_Queue.GetStartedAt(Film);
}

bool UCoopParisFilms::ReadClock(const FRTSMatchStart& Match)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not Match.Resume.IsValid())
	{
		return false;
	}
	// The same clock as FCoopPlayers::Step gives Berlin's films, so both PCs show the same moment.
	const auto& Resume = Match.Resume->Host;
	M_Clock.Generation = Resume.Generation;
	M_Clock.Round = Resume.Round;
	M_Clock.bFrozen = Resume.Fence.bHeld || Match.Resume->Blocked() || World->IsPaused();
	M_Clock.bGuestConnected = Resume.Phase == ERTSReturnPhase::Running && Match.Link.IsValid();
	M_Clock.Now = Resume.Fence.bHeld ? static_cast<int64>(Resume.Fence.Cut.Simulation)
		              : static_cast<int64>(FRTSOwnerView::Simulation(Match));
	M_Clock.Rate = Match.bHost ? World->GetWorldSettings()->GetEffectiveTimeDilation()
		               : static_cast<double>(Match.RateMilli) / RTSOwnerWire::Unity;
	return true;
}

void UCoopParisFilms::Step(FRTSMatchStart& Match)
{
	if (not M_Status.IsValid() || not ReadClock(Match))
	{
		return;
	}
	if (GetIsCutShort())
	{
		ClosePresenter();
		return;
	}
	if (Match.bHost)
	{
		M_Queue.Step(M_Clock);
		FCoopParisFilmRow Row = M_Queue.GetRow();
		Row.Shift = M_Shifts.FindRef(Row.Film);
		M_Status->SetFilm(Row);
	}
	ShowRow(Match, M_Status->GetFilm());
}

bool UCoopParisFilms::GetIsCutShort() const
{
	const ECoopParisResult Result = M_Status->GetSnapshot().Result;
	return Result == ECoopParisResult::Stopped || Result == ECoopParisResult::HostLeft;
}

void UCoopParisFilms::ShowRow(FRTSMatchStart& Match, const FCoopParisFilmRow& Row)
{
	if (Row.Film == ECoopParisFilm::None || not bM_CanShow)
	{
		return;
	}
	if (Row.Serial != M_ShownSerial)
	{
		OpenFilm(Match, Row);
	}
	if (bM_IsFilmBroken || not IsValid(M_Presenter))
	{
		return;
	}
	if (not M_Presenter->Seek(CoopParisFilmRows::MakeState(Row), M_Clock))
	{
		bM_IsFilmBroken = true;
		ClosePresenter();
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Coop Paris: this PC cannot show film %s."),
		                                                *UEnum::GetValueAsString(Row.Film)));
		return;
	}
	ShowLine(Row);
}

void UCoopParisFilms::OpenFilm(FRTSMatchStart& Match, const FCoopParisFilmRow& Row)
{
	// The guest can miss the last frames of the film before this one.
	ClosePresenter();
	M_ShownSerial = Row.Serial;
	bM_IsFilmBroken = false;
	const FCoopFilmCut* const Cut = M_Catalogue->FindCut(Row.Film);
	ACPPController* const Viewer = M_Viewer.Get();
	// Whoever comes back after the film does not need it any more.
	if (not CoopParisFilmRows::GetHoldsScreens(Row, M_Clock.Now) || Cut == nullptr || not IsValid(Viewer))
	{
		bM_IsFilmBroken = true;
		return;
	}
	M_FilmData->Opening = *Cut;
	for (FCoopFilmShot& Shot : M_FilmData->Opening.Shots)
	{
		Shot.Shot.FocusStart += Row.Shift;
		Shot.Shot.FocusEnd += Row.Shift;
	}
	UCoopFilmPresenter* const Presenter = NewObject<UCoopFilmPresenter>(this);
	if (not Presenter->Bind(*Viewer, *M_FilmData, M_LocalPlayer))
	{
		bM_IsFilmBroken = true;
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Coop Paris: film %s is not complete on this PC."),
		                                                *UEnum::GetValueAsString(Row.Film)));
		return;
	}
	BindPresenter(*Presenter, Row.Serial);
	M_Presenter = Presenter;
	if (Match.Vision.IsValid())
	{
		Match.Vision->FilmPresenter = Presenter;
	}
}

void UCoopParisFilms::BindPresenter(UCoopFilmPresenter& Presenter, const uint32 Serial)
{
	Presenter.Send = [WeakThis = TWeakObjectPtr<UCoopParisFilms>(this), Serial](const FCoopFilmVote Ballot)
	{
		if (UCoopParisFilms* const Films = WeakThis.Get())
		{
			Films->SendVote(Serial, Ballot);
		}
	};
	// No Paris film follows a unit, but the presenter does not open without an answer.
	Presenter.SubjectAt = [](uint64, int64) { return TOptional<FVector>(); };
	Presenter.OtherName = [WeakWorld = TWeakObjectPtr<UWorld>(GetWorld())]()
	{
		const URTSLobbyService* const Lobby = WeakWorld.IsValid() ? URTSLobbyService::Active(WeakWorld.Get()) : nullptr;
		return Lobby && Lobby->Return ? Lobby->Return->Name : FString();
	};
}

void UCoopParisFilms::SendVote(const uint32 Serial, const FCoopFilmVote& Ballot)
{
	FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (Match == nullptr)
	{
		return;
	}
	if (Match->bHost)
	{
		M_Queue.Vote(M_LocalPlayer, Serial, Ballot.Generation, Ballot.Round);
		return;
	}
	Match->SendFilmVote(Serial);
}

bool UCoopParisFilms::ReceiveVote(const FRTSControlHeader& Header, FRTSStartWire& Body)
{
	uint32 Serial = 0;
	if (not CoopParisFilmRows::ReadVote(Body, Serial))
	{
		return false;
	}
	M_Queue.Vote(CoopParisFilmsPrivate::GuestPlayer, Serial, Header.Generation, Header.Round);
	return true;
}

void UCoopParisFilms::ShowLine(const FCoopParisFilmRow& Row)
{
	const FCoopFilmCut* const Cut = M_Catalogue->FindCut(Row.Film);
	if (Cut == nullptr || not M_Presenter->OnScreen() || Row.Skip != 0)
	{
		M_Line.Show({});
		return;
	}
	M_Line.Show(FCoopParisFilmLine::Find(*Cut, Row.Film, M_Clock.Now - Row.Start));
}

void UCoopParisFilms::ClosePresenter()
{
	M_Line.Show({});
	if (IsValid(M_Presenter))
	{
		M_Presenter->Close();
	}
}

void UCoopParisFilms::Close()
{
	ClosePresenter();
}

bool UCoopParisFilms::GetHoldsScreens() const
{
	if (not M_Status.IsValid() || GetIsCutShort())
	{
		return false;
	}
	return M_Queue.GetIsBusy() || CoopParisFilmRows::GetHoldsScreens(M_Status->GetFilm(), M_Clock.Now);
}
