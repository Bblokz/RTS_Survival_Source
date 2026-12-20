void FRTSPlayerCommandRouter::Submit(
	ACPPController& Issuer,
	FRTSPlayerCommand& Command,
	FRTSPlayerCommandResult& OutResult)
{
#if RTS_WITH_MAP_TESTS
	if (FRTSOrderSession::bCheckingSelection)
	{
		++FRTSOrderSession::RouterCalls;
	}
#endif
	OutResult.PendingId = 0;
	OutResult.NumAccepted = 0;
	OutResult.PerUnit.Reset();
	OutResult.bActionResult = false;
	OutResult.SpawnedActor.Reset();

	if (FRTSPlayerStates::NetworkWorlds && FRTSOrderSession::Route(Issuer, Command, OutResult))
	{
		return;
	}
	if (Command.IssuingPlayer == 0)
	{
		Command.IssuingPlayer = RTSPlayerCommandRouterPrivate::GetPlayerOfIssuer(Issuer);
	}
	ExecuteResolved(Command, OutResult);
	if (RTSPlayerCommandRouterPrivate::GetIsLoggingEnabled())
	{
		RTSPlayerCommandRouterPrivate::LogCommand(Issuer.GetWorld(), Command, OutResult);
	}
}
