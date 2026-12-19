#include "CoopPlayersDrive.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Coop/Players/CoopPlayers.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmPresenter.h"

bool FCoopPlayersDrive::Start()
{
	if (not Current || not Inject || not Observe || Run.IsEmpty() || not M_Steps.IsEmpty())
	{
		return false;
	}
	FString Steps;
	if (Case == TEXT("CoopPlayers"))
	{
		Steps = TEXT("Release GuestBase OpeningSkip HostBase Roster Wallet Harvest Redeploy Summary");
	}
	if (Case == TEXT("CoopSupply"))
	{
		Steps = TEXT("Release GuestCapture AlliedJoin AlliedReplace Stall Capture Load2 Load1 Again2 Again1 Credits Death Recapture Missing OneShot Summary");
	}
	if (Case == TEXT("CoopFilms"))
	{
		Steps = TEXT("Release Start1 Short1 First1 Duplicate1 Both1 End1 Start2 Short2 First2 Duplicate2 Both2 End2 Start3 Short3 First3 Duplicate3 Both3 End3 Summary");
	}
	if (Case == TEXT("CoopFilmResume"))
	{
		Steps = TEXT("Release OneVote FreezeVote RestoreVote BayLoad FreezeBay RestoreBay Committed FreezeSkip RestoreSkip Continuation Summary");
	}
	if (Case == TEXT("CoopFilmEnd"))
	{
		Steps = TEXT("Release OneVote FreezeVote EndWait Natural Handback Summary");
	}
	if (Case == TEXT("CoopFilmTimeout"))
	{
		Steps = TEXT("Release OneVote FreezeVote Timeout Natural Handback Summary");
	}
	Steps.ParseIntoArrayWS(M_Steps);
	if (bHost && Case == TEXT("CoopPlayers"))
	{
		auto* Players = Current();
		if (not Players)
		{
			return false;
		}
		Players->Arrival.bDelayFirstBase = true;
	}
	return not M_Steps.IsEmpty();
}

bool FCoopPlayersDrive::Complete() const
{
	return not M_Steps.IsEmpty() && M_Next == M_Steps.Num();
}

bool FCoopPlayersDrive::Hold(const FString& Key)
{
	const bool bShort = Key.StartsWith(TEXT("Short"));
	const bool bHostHold = bShort || Key.StartsWith(TEXT("First")) || Key == TEXT("OneVote");
	const bool bGuestHold = Key.StartsWith(TEXT("Both")) || Key == TEXT("Committed");
	if (Key != TEXT("OpeningSkip") && not (bHost ? bHostHold : bGuestHold))
	{
		return true;
	}
	auto* Widget = Presenter.Get();
	if (not Widget)
	{
		return false;
	}
	constexpr double ShortHold = 0.99;
	constexpr double FullHold = 1.01;
	return Widget->DriveHold(bShort ? ShortHold : FullHold);
}

void FCoopPlayersDrive::Stimulate(const FString& Key, FCoopPlayers& Players)
{
	if (Case == TEXT("CoopPlayers") && Key == TEXT("HostBase"))
	{
		Players.Arrival.bDelayFirstBase = false;
	}
	if (Key.StartsWith(TEXT("Duplicate")))
	{
		const auto& Row = Players.Films.State();
		const FCoopFilmVote Repeat = {Row.Instance, Players.Clock.Generation, Players.Clock.Round, true};
		if (Row.Votes != 1 || Players.Films.Vote(1, Repeat))
		{
			++M_Failures;
		}
	}
}

void FCoopPlayersDrive::Pump()
{
	if (not M_Steps.IsValidIndex(M_Next))
	{
		return;
	}
	const FString Key = M_Steps[M_Next];
	if (not bM_Issued)
	{
		if (bHost)
		{
			auto* Players = Current();
			if (not Players)
			{
				return;
			}
			Stimulate(Key, *Players);
		}
		bM_Issued = true;
		Inject(FName(*Key));
	}
	if (not bM_Held && not Hold(Key))
	{
		return;
	}
	bM_Held = true;
	const auto Read = Observe(FName(*Key));
	if (not Read.IsSet())
	{
		return;
	}
	const auto Sample = Read.GetValue();
	UE_LOG(LogTemp, Display, TEXT("COOP_P4 run=%s case=%s side=%s round=%u gen=%u tick=%u ms=%lld seq=%d check=%s a=%lld b=%lld c=%lld errors=%u early=%u guest=%u"),
		*Run, *Case, bHost ? TEXT("host") : TEXT("guest"), Sample.Round, Sample.Generation, Sample.Tick,
		Sample.Simulation, M_Next + 1, *Key, Sample.First, Sample.Second, Sample.Third, Sample.Errors + M_Failures,
		Sample.BeforeRelease, Sample.GuestCalls);
	++M_Next;
	bM_Issued = false;
	bM_Held = false;
}
#endif
