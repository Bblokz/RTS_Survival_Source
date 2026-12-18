#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"

void ARTSNetStateChannel::ServerReportWireMismatch_Implementation(const uint8 ClientProtocolVersion, const uint8 Verdict)
{
	if (not bM_IsHostSide || bM_HasWireMismatch)
	{
		return;
	}
	if (HandleStreamVerdict(Verdict))
	{
		return;
	}
	bM_HasWireMismatch = true;
	ReleaseDyingPawns();
	M_Collected.Reset();
	UE_LOG(LogTemp, Error,
	       TEXT("A client cannot read this host's state stream and is sent none of it: client protocol %d, host "
		       "protocol %d, the client's verdict %d (1 = another protocol, 2 = no position grid, 3 = unknown event)."),
	       static_cast<int32>(ClientProtocolVersion), static_cast<int32>(FRTSNetWireSetup::CurrentProtocolVersion),
	       static_cast<int32>(Verdict));
}

bool ARTSNetStateChannel::HandleStreamVerdict(const uint8 Verdict)
{
	if (Verdict == uint8(ERTSNetWireVerdict::MapIds))
	{
		bM_MapMismatch = true;
		++M_Stats.MapFailures;
		for (auto It = M_PawnDeaths.CreateIterator(); It; ++It)
		{
			if ((It.Key() & 3) != uint8(ERTSNetAddressKind::Map))
			{
				continue;
			}
			if (auto* const Body = It.Value().Body.Get())
			{
				Body->SetLifeSpan(FRTSNetDeathLedger::PawnTailSeconds);
			}
			It.RemoveCurrent();
		}
		M_Collected.RemoveAll([](const FRTSNetEvent& Event)
		{
			return Event.Address.Kind == ERTSNetAddressKind::Map;
		});
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE MAP_IDS_FAILED client rejected map identities"));
		return true;
	}
	if (Verdict != uint8(ERTSNetWireVerdict::EventMode))
	{
		return false;
	}
	bM_EventsEnabled = false;
	ReleaseDyingPawns();
	M_Collected.Reset();
	UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE EVENT_MODE_FAILED client disabled events"));
	return true;
}
