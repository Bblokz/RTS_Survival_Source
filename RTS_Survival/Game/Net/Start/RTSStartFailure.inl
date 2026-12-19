void FRTSMatchStart::Fail(const FRTSStartFailure& Reason, const bool bNotify)
{
	if (Resume && Resume->bReturning)
	{
		if (Resume->ScheduledFailure != Resume->Host.Generation)
		{
			Resume->ScheduledFailure = Resume->Host.Generation;
			Resume->Failure = Reason.Field;
			UE_LOG(LogTemp, Warning, TEXT("Return refused %s expected %s received %s"),
				*Reason.Field, *Reason.Expected, *Reason.Actual);
			const uint32 Generation = Resume->Host.Generation;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(
				World.Get(), [Weak = TWeakPtr<FRTSMatchStart>(AsShared()), Generation](float)
				{
					const auto Start = Weak.Pin();
					if (Start && Start->Resume && Start->Resume->NeedsFailureCleanup(Generation))
					{
						Start->Resume->Lost(*Start, Generation);
					}
					return false;
				}));
		}
		return;
	}
	if (Failed())
	{
		return;
	}
	M_Failure = Reason;
	Barrier.Phase = ERTSStartPhase::Failed;
	UE_LOG(LogTemp, Warning, TEXT("RTS match start refused. %s expected %s, received %s"),
		*Reason.Field, *Reason.Expected, *Reason.Actual);
	if (bNotify && Link.Get())
	{
		FRTSStartWire Body;
		Body.Put(Barrier.Proposal.Attempt);
		Body.PutText(Reason.Field.Left(48));
		Body.PutText(Reason.Expected.Left(128));
		Body.PutText(Reason.Actual.Left(400));
		Send(ERTSControl::Abort, Body);
	}
	if (auto* const Live = World.Get())
	{
		bReleased = false;
		Live->GetWorldSettings()->SetPauserPlayerState(GetMutableDefault<APlayerState>());
		Smoke.Refuse(*Live, Reason);
		if (auto* const Lobby = URTSLobbyService::Active(Live))
		{
			Lobby->Failed();
		}
	}
}
