#include "RTSMatchLink.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTSMatchStart.h"
#include "Engine/ActorChannel.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"

ARTSMatchLink::ARTSMatchLink()
{
	bReplicates = true;
	bOnlyRelevantToOwner = true;
	PrimaryActorTick.bCanEverTick = false;
}

void ARTSMatchLink::Send(const FRTSControlPacket& Packet, const bool bReliable)
{
	if (HasAuthority())
	{
		bReliable ? ClientControl(Packet) : ClientSample(Packet);
		return;
	}
	bReliable ? ServerControl(Packet) : ServerSample(Packet);
}

void ARTSMatchLink::ServerControl_Implementation(const FRTSControlPacket& Packet)
{
	Receive(Packet, true);
}

void ARTSMatchLink::ClientControl_Implementation(const FRTSControlPacket& Packet)
{
	Receive(Packet, true);
}

void ARTSMatchLink::ServerSample_Implementation(const FRTSControlPacket& Packet)
{
	Receive(Packet, false);
}

void ARTSMatchLink::ClientSample_Implementation(const FRTSControlPacket& Packet)
{
	Receive(Packet, false);
}

void ARTSMatchLink::Receive(const FRTSControlPacket& Packet, const bool bReliable)
{
	if (auto* const Start = FRTSMatchStart::Find(GetWorld()))
	{
		Start->Receive(*this, Packet, bReliable);
	}
}

bool FRTSMatchStart::Transmit(const FRTSControlPacket& Packet, const bool bReliable)
{
	using namespace RTSNetStateChannelPrivate;
	auto* const Endpoint = Link.Get();
	auto* const Driver = Endpoint ? Endpoint->GetWorld()->GetNetDriver() : nullptr;
	UNetConnection* const Connection = Driver ? (bHost ? Endpoint->GetNetConnection() : Driver->ServerConnection.Get()) : nullptr;
	auto* const Stream = Channel.Get();
	if (not Connection || (bHost && not Stream))
	{
		return false;
	}
	const auto* const Path = Connection->FindActorChannelRef(TWeakObjectPtr<AActor>(Endpoint));
	if (not Path || Path->NumOutRec >= MaxReliableBunchesUnderWay || not Connection->IsNetReady(false))
	{
		return false;
	}
	auto& Budget = bHost ? Stream->ControlBudget() : M_ClientBudget;
	Budget.Refill(FPlatformTime::Seconds());
	const int32 Bytes = Packet.Bytes.Num() + sizeof(uint16) + AssumedRpcOverheadBytes;
	if (Budget.TryTake(ERTSNetSendClass::Events, Bytes, true) != ERTSNetSendBudgetResult::Taken)
	{
		return false;
	}
	Endpoint->Send(Packet, bReliable);
	if (not bHost && bReleased)
	{
		Connection->FlushNet();
	}
	return true;
}

void FRTSMatchStart::Send(const ERTSControl Kind, const FRTSStartWire& Body, const bool bReliable)
{
	M_Header.Kind = Kind;
	M_Header.Sequence = bReliable ? ++M_OutReliable : ++M_OutSample;
	auto Packet = Body.Pack(M_Header);
	constexpr int32 MaxQueued = 16;
	if (Packet.Bytes.IsEmpty() || M_Queue.Num() >= MaxQueued)
	{
		Fail({TEXT("ControlLimit"), TEXT("bounded"), TEXT("overflow")}, false);
		return;
	}
	if (not bReliable)
	{
		Transmit(Packet, false);
		return;
	}
	M_Queue.Add(MoveTemp(Packet));
	Flush();
}

void FRTSMatchStart::Flush()
{
	while (not M_Queue.IsEmpty())
	{
		const auto Packet = M_Queue[0];
		if (not Transmit(Packet, true))
		{
			break;
		}
		M_Queue.RemoveAt(0, 1, EAllowShrinking::No);
	}
}

void FRTSMatchStart::Receive(ARTSMatchLink& Sender, const FRTSControlPacket& Packet, const bool bReliable)
{
	const int64 Now = RTSStart::Now();
	FRTSStartWire Body;
	FRTSControlHeader Header;
	if (Failed() || not Body.Open(Packet, Header))
	{
		return;
	}
	if (not bHost && not M_Header.Nonce.IsValid() && bReliable
		&& (Header.Kind == ERTSControl::Prepare || Header.Kind == ERTSControl::Abort))
	{
		if (const auto* const Frozen = URTSLobbyService::Frozen(World.Get()); Frozen && Frozen->MatchNonce != Header.Nonce)
		{
			Fail({TEXT("Setup"), TEXT("match_nonce"), TEXT("mismatch")}, false);
			return;
		}
		Link = &Sender;
		M_Header.Nonce = Header.Nonce;
	}
	if (Link.Get() != &Sender || Header.Nonce != M_Header.Nonce || Header.Generation != M_Header.Generation
		|| Header.Round != M_Header.Round)
	{
		return;
	}
	if (bReleased && not AcceptLiveControl(Header.Kind, bReliable, bHost))
	{
		return;
	}
	auto& Last = bReliable ? M_InReliable : M_InSample;
	if (Header.Sequence <= Last)
	{
		return;
	}
	const bool bGap = bReliable && Header.Sequence != Last + 1;
	Last = Header.Sequence;
	if (bReleased)
	{
		Sample(Header.Kind, Body, Now);
		return;
	}
	if (Header.Kind == ERTSControl::Present && bHost && not bGap)
	{
		FRTSStartProposal Presented;
		if (Body.ReadProposal(Presented))
		{
			Barrier.AcceptPresentation(Presented, Now);
		}
		return;
	}
	if (bGap || not (bReliable ? Control(Header.Kind, Body, Now) : Sample(Header.Kind, Body, Now)))
	{
		Fail({TEXT("Envelope"), TEXT("valid"), LexToString(int32(Header.Kind))});
	}
}
