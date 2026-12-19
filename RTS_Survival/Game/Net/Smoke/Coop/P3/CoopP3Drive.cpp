#include "CoopP3Drive.h"

#if !UE_BUILD_SHIPPING
#include "RTS_Survival/Game/Coop/Data/Tests/CoopFixtures.h"

FString FCoopP3Drive::Next(const FString& Case) const
{
	if (Case == TEXT("CoopData"))
	{
		return M_Sequence <= static_cast<int32>(ERTSGameDifficulty::Ironman) ?
			FString::Printf(TEXT("Roster%d"), M_Sequence) : FString();
	}
	if (Case == TEXT("CoopMap"))
	{
		return M_Sequence == 0 ? TEXT("Deployment") : FString();
	}
	if (Case == TEXT("CoopBerlin") || Case == TEXT("CoopBerlinLoss"))
	{
		const TArray<FString> Steps = {TEXT("QuietPair"), TEXT("Alarm"), TEXT("PairedWave"), TEXT("Supply"),
			TEXT("Film"), TEXT("Reconnect"), Case == TEXT("CoopBerlin") ? TEXT("RelayWin") : TEXT("BothLost")};
		return Steps.IsValidIndex(M_Sequence) ? Steps[M_Sequence] : FString();
	}
	return {};
}

bool FCoopP3Drive::Launch(const FCoopP3Sample& Sample, TFunctionRef<bool(FString, FCoopJob)> Enqueue)
{
	const FString Check = Next(Sample.Case);
	if (not Sample.bHost || Sample.Tick <= 0 || Check.IsEmpty() || bM_Pending)
	{
		return false;
	}
	bM_Pending = true;
	FCoopJob Job;
	if (Sample.Case == TEXT("CoopData"))
	{
		const auto Recipe = CoopFixtures::Reichstag(static_cast<ERTSGameDifficulty>(M_Sequence));
		Job = CoopEncounter::Resolve(Recipe, {});
		if (not Job.Error.IsEmpty())
		{
			return false;
		}
	}
	return Enqueue(Check, MoveTemp(Job));
}

bool FCoopP3Drive::Observe(const FCoopP3Sample& Sample, const FString& Check)
{
	if (Check.IsEmpty() || Next(Sample.Case) != Check || Sample.Tick <= 0 || (Sample.bHost && not bM_Pending))
	{
		return false;
	}
	TArray<FString> Roster = Sample.Roster;
	Roster.Sort();
	const FString Types = Roster.IsEmpty() ? TEXT("-") : FString::Join(Roster, TEXT(","));
	const auto Field = [](const FString& Text)
	{
		return Text.IsEmpty() ? TEXT("-") : *Text;
	};
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE CoopP3 run=%s case=%s side=%s round=%d generation=%d tick=%lld ms=%lld ")
		TEXT("sequence=%d check=%s pre=%d guest=%d errors=%d rolls=%d scales=%d roster=%s manifest=%s package=%s inventory=%s ")
		TEXT("starts=%d homes=%d hqs=%d lanes=%d pads=%d unauthorized=%d revision=%d results=%d violations=%d"),
		*Sample.Run, *Sample.Case, Sample.bHost ? TEXT("host") : TEXT("client"), Sample.Round, Sample.Generation,
		Sample.Tick, Sample.SimulationMs, ++M_Sequence, *Check, Sample.PreReleaseCalls, Sample.GuestGameplay, Sample.Errors,
		Sample.Rolls, Sample.Scales, *Types, Field(Sample.Manifest), Field(Sample.Package), Field(Sample.Inventory),
		Sample.Starts, Sample.Homes, Sample.Headquarters, Sample.Lanes, Sample.Pads, Sample.Unauthorized,
		Sample.Revision, Sample.Results, Sample.InvariantFailures);
	bM_Pending = false;
	return true;
}
#endif
