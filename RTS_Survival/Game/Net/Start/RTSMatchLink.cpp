#include "RTSMatchLink.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "../Smoke/M3/RTSWalletProbe.h"
#include "../Orders/RTSOrderSession.h"
#include "../Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTSMatchStart.h"
#include "Engine/ActorChannel.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"
#include "RTS_Survival/Game/Coop/Players/CoopPlayerWire.h"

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

bool FRTSMatchStart::Transmit(const FRTSControlPacket& Packet, const bool bReliable, const bool bBulk)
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
	// Keep space for a full urgent receipt or barrier frame even during bulk publication.
	constexpr int32 Reserve = FRTSControlPacket::MaxPayload + FRTSControlPacket::Header + sizeof(uint16) + AssumedRpcOverheadBytes;
	if (bBulk && Budget.GetAvailableBytes() < Bytes + Reserve)
	{
		return false;
	}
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

void FRTSMatchStart::SendFilmVote(const uint32 Instance)
{
	if (not bHost && CustomCoop)
	{
		Send(ERTSControl::CoopFilmVote, CoopPlayerWire::Vote(Instance));
	}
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
		if (Resume && Resume->bReturning && Header.Kind == ERTSControl::Prepare && Header.Generation > 1 && Header.Round > 1)
		{
			Resume->Adopt(*this, Header);
		}
	}
	if (Link.Get() != &Sender || Header.Nonce != M_Header.Nonce || Header.Generation != M_Header.Generation
		|| Header.Round != M_Header.Round)
	{
		#if RTS_WITH_MAP_TESTS
		if (bHost && bReleased && Resume && Resume->Smoke && Resume->Smoke->Case == TEXT("ResumeRepair")
			&& Link.Get() == &Sender && Header.Nonce == M_Header.Nonce && Header.Round == M_Header.Round
			&& bReliable && Header.Kind == RTSOrders::Part && Header.Generation + 1 == M_Header.Generation && Orders)
		{
			Resume->Smoke->Row(TEXT("OldOrder"), TEXT("0"), LexToString(Orders->Remote.Processed()));
		}
		#endif
		return;
	}
	if (bReleased && not LiveKind(Header.Kind, bReliable))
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
	if (bGap && (bReleased || (Resume && Resume->bReturning)))
	{
		CloseOrderEndpoint(TEXT("sequence gap"), int32(Header.Kind));
		return;
	}
	if (Resume && not bGap && Resume->Receive(*this, Header.Kind, Body, bReliable))
	{
		return;
	}
	if (bReleased)
	{
		DispatchLive(Header.Kind, Body, bReliable, Now);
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

bool FRTSMatchStart::LiveKind(const ERTSControl Kind, const bool bReliable) const
{
	if (Resume && (Resume->bReturning || (Kind == RTSResumeWire::Life && not bReliable)
		|| (not bHost && bReliable && (Kind == RTSResumeWire::Rights || Kind == RTSResumeWire::PlannedDrop))))
	{
		return true;
	}
	#if RTS_WITH_MAP_TESTS
	if (Smoke.Wallet && bReliable && RTSOwnerWire::Handles(Kind, bHost))
	{
		return true;
	}
#endif
	return (Coop && bHost && bReliable && FCoopMatchContext::Handles(Kind))
		|| (CustomCoop && CustomCoop->ReceiveFilmVote && bHost && bReliable && Kind == ERTSControl::CoopFilmVote)
		|| (bHost && bReliable && Kind == ERTSControl::PauseWish)
		|| AcceptLiveControl(Kind, bReliable, bHost) || (bReliable && (
		(bHost && Kind == ERTSControl::Present) || (Orders && FRTSOrderSession::Handles(Kind, bHost))
		|| (Owner && RTSOwnerWire::Handles(Kind, bHost))));
}

void FRTSMatchStart::DispatchLive(const ERTSControl Kind, FRTSStartWire& Body, const bool bReliable, const int64 Now)
{
	if (not bReliable)
	{
		Sample(Kind, Body, Now);
		return;
	}
	if (Coop && bHost && FCoopMatchContext::Handles(Kind))
	{
		if (not Coop->Receive(Kind, Body))
		{
			CloseOrderEndpoint(TEXT("mission message"), int32(Kind));
		}
		return;
	}
	if (CustomCoop && CustomCoop->ReceiveFilmVote && Kind == ERTSControl::CoopFilmVote)
	{
		if (not CustomCoop->ReceiveFilmVote(M_Header, Body))
		{
			CloseOrderEndpoint(TEXT("film message"), int32(Kind));
		}
		return;
	}
	if (Kind == ERTSControl::PauseWish)
	{
		if (not PlayerPause.Receive(*this, Body))
		{
			CloseOrderEndpoint(TEXT("pause message"), int32(Kind));
		}
		return;
	}
	// The unreliable proof can win the race with its ordered duplicate.
	if (bHost && Kind == ERTSControl::Present)
	{
		return;
	}
	if (FRTSVisionBindings::Accept(Kind, bReliable, bHost))
	{
		if (not Vision || not Vision->Receive(Kind, Body))
		{
			CloseOrderEndpoint(TEXT("vision message"), int32(Kind));
		}
		return;
	}
	#if RTS_WITH_MAP_TESTS
	if (Smoke.Wallet && RTSOwnerWire::Handles(Kind, bHost))
	{
		if (not Smoke.Wallet->Receive(Smoke, Kind, Body, bHost))
		{
			CloseOrderEndpoint(TEXT("wallet message"), int32(Kind));
		}
		return;
	}
#endif
	const auto Current = Orders;
	const bool bValid = Owner && RTSOwnerWire::Handles(Kind, bHost)
		? Owner->Receive(*this, Kind, MoveTemp(Body))
		: Current && Current->Receive(*this, Kind, MoveTemp(Body));
	if (not bValid)
	{
		CloseOrderEndpoint(TEXT("owner or order message"), int32(Kind));
	}
}

void FRTSMatchStart::CloseOrderEndpoint(const TCHAR* Reason, const int32 Detail)
{
	UE_LOG(LogTemp, Warning, TEXT("RTS_NET link dropped side=%s reason=%s detail=%d"),
		bHost ? TEXT("host") : TEXT("guest"), Reason, Detail);
	if (Resume)
	{
		Resume->Lost(*this, Slots.Generation);
		return;
	}
	auto* const Endpoint = Link.Get();
	auto* const Driver = Endpoint ? Endpoint->GetWorld()->GetNetDriver() : nullptr;
	UNetConnection* const Connection = Driver
		? (bHost ? Endpoint->GetNetConnection() : Driver->ServerConnection.Get()) : nullptr;
	if (bHost && Orders)
	{
		Orders->bRemoteClosed = true;
		Orders->bOpen = true;
		Orders->Outgoing.Reset();
		Link.Reset();
	}
	else if (Orders && World.Get())
	{
		Orders->Clear(*World.Get());
		Orders.Reset();
	}
	if (Connection)
	{
		Connection->Close();
	}
}

void FRTSMatchStart::PumpOrders()
{
	const auto Current = Orders;
	if (not Current || not Link.Get() || not Channel.Get() || (Resume && Resume->Blocked()))
	{
		return;
	}
	bool bBulk = false;
	const auto SendLive = [this, &bBulk](const ERTSControl Kind, const FRTSStartWire& Body)
	{
		if (not M_Queue.IsEmpty() || M_OutReliable == MAX_uint32)
		{
			return false;
		}
		auto Header = M_Header;
		Header.Kind = Kind;
		Header.Sequence = M_OutReliable + 1;
		const auto Packet = Body.Pack(Header);
		if (Packet.Bytes.IsEmpty() || not Transmit(Packet, true, bBulk))
		{
			return false;
		}
		++M_OutReliable;
		return true;
	};
	if (not bHost)
	{
		PlayerPause.Pump(SendLive);
	}
	// The host must see baseline acceptance before the first guest order.
	if (Owner && not bHost)
	{
		Owner->Pump(*this, SendLive);
	}
	Current->Pump(*this, SendLive);
	if (not Current->bOpen || Current->NextId >= RTSOrders::LastId || M_OutReliable == MAX_uint32)
	{
		CloseOrderEndpoint(TEXT("order queue"), int32(Current->NextId));
		return;
	}
	bBulk = true;
#if RTS_WITH_MAP_TESTS
	if (Smoke.Wallet)
	{
		Smoke.Wallet->Pump(SendLive);
	}
#endif
	if (Owner && bHost)
	{
		Owner->Pump(*this, SendLive);
	}
	if (Vision && bHost && World.Get() && not HeldByPause())
	{
		Vision->Pump(SendLive);
	}
}
