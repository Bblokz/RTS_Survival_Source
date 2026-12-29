#include "RTSResumeBindings.h"
#include "RTSResumeGiveUp.h"
#include "RTSResumeSession.h"
#include "RTSReturnLobby.h"
#include "../Lobby/RTSLobbyService.h"
#include "../Start/RTSMatchStart.h"
#include "../Orders/RTSOrderSession.h"
#include "../Players/RTSOwnerSession.h"
#include "../Vision/RTSVisionOrders.h"
#include "../State/RTSNetStateChannel.h"
#include "RTS_Survival/Player/CPPController.h"
#include "Engine/World.h"

FRTSResumeBindings::FRTSResumeBindings(FRTSMatchStart& Context)
	: M_Context(Context.AsShared())
{
}

bool FRTSResumeBindings::Install(FRTSMatchStart& Context)
{
	auto* const World = Context.World.Get();
	auto* const Lobby = URTSLobbyService::Active(World);
	if (not World || not Lobby || not Lobby->Return || not URTSLobbyService::Frozen(World))
	{
		return false;
	}
	Context.Resume = MakeShared<FRTSResumeSession>();
	auto& Session = *Context.Resume;
	Session.Seat = Lobby->Return->Seat;
	Session.Host.Fence.Token = Context.Slots.Token;
	Session.Providers = MakeShared<FRTSResumeBindings>(Context);
	Session.bReturning = not Context.bHost && Lobby->Return->bRetrying;
	// Normal S1 installs these in Release. The replica never enters that path.
	if (Session.bReturning && not Context.Orders)
	{
		Context.Orders = MakeShared<FRTSOrderSession>();
		Context.Orders->Install(*World, false);
		Context.Orders->bOpen = false;
	}
	if (Session.bReturning && not Context.Owner)
	{
		Context.Owner = MakeShared<FRTSOwnerSession>();
	}
#if RTS_WITH_MAP_TESTS
	if (not Lobby->Return->Smoke)
	{
		auto Drive = MakeShared<FRTSResumeSmoke>();
		if (Drive->Install(Context.bHost))
		{
			Lobby->Return->Smoke = Drive;
		}
	}
	Session.Smoke = Lobby->Return->Smoke;
#endif
	return true;
}

void FRTSResumeBindings::FenceOrders(const bool bClosed)
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->Orders)
	{
		return;
	}
	auto& Orders = *Context->Orders;
	if (Orders.bOpen && bClosed)
	{
		M_LastCommitted = Context->Resume->LastGuestCommit;
		Orders.Pending.Reset();
		Orders.PreviewId = 0;
		Orders.Outgoing.Reset();
	}
	Orders.bOpen = not bClosed;
}

uint32 FRTSResumeBindings::LastCommitted() const
{
	return M_LastCommitted;
}

void FRTSResumeBindings::ResetConnection(const uint32 Generation)
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->Orders || not Context->Vision || not Context->Owner
		|| not Context->Resume || Context->Resume->Host.Generation != Generation)
	{
		return;
	}
	Context->Vision->ResetConnection();
	auto& Orders = *Context->Orders;
	Orders.Local = FRTSOrderInbox();
	Orders.Remote = FRTSOrderInbox();
	Orders.NextId = 1;
	Orders.Revision = 0;
	Context->Resume->LastGuestCommit = 0;
	Orders.PreviewId = 0;
	Orders.Outgoing.Reset();
	Orders.Pending.Reset();
	Orders.bOpen = false;
	auto Candidates = MoveTemp(Orders.Resolver.Candidates);
	Orders.Resolver = FRTSOrderResolver();
	if (Context->World.Get())
	{
		Orders.Resolver.IndexMap(*Context->World.Get());
	}
	Orders.Resolver.Candidates = MoveTemp(Candidates);
	auto& OwnerState = *Context->Owner;
	OwnerState.Publisher = FRTSOwnerPublisher();
	OwnerState.View.Pending.Reset();
	OwnerState.M_Notices.Reset();
	OwnerState.M_Waiting.Reset();
	OwnerState.M_LastNotice = 0;
	OwnerState.Remote.Detach();
	OwnerState.Remote = FRTSControllerBinding();
	M_Remaining = INDEX_NONE;
	M_Page = 0;
	M_Addresses.Reset();
}

void FRTSResumeBindings::Rebind(const FRTSControlGrant& Grant)
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->Owner || not Context->Orders)
	{
		return;
	}
	auto& Owners = *Context->Owner;
	if (auto* const Controller = Owners.Local.Endpoint.Get())
	{
		Controller->ResetSelectionArrays();
	}
	if (Grant.bDelegated)
	{
		Owners.Remote.Detach();
		if (not Context->Resume->bLocalBindings)
		{
			auto& Orders = *Context->Orders;
			Orders.Local = FRTSOrderInbox();
			Orders.Remote = FRTSOrderInbox();
			Orders.NextId = 1;
			Context->Resume->FocusByRequest.Reset();
		}
		RefreshDelegated(*Context);
		Owners.View.DisplayUpdated.Broadcast();
		if (Grant.Focus == FRTSMatchSlots::Host)
		{
			Owners.View.Changed.Broadcast(++Owners.View.Frame.Revision);
		}
		return;
	}
	if (not Context->bHost)
	{
		Owners.Local.ApplyBaseline(true);
		return;
	}
	auto& Publisher = Owners.Publisher;
	FRTSStartWire Confirmation;
	Confirmation.Put(Publisher.Outgoing().Revision);
	Confirmation.PutText(Publisher.Outgoing().Digest());
	if (Publisher.Reply(RTSOwnerWire::Applied, Confirmation))
	{
		Owners.Remote.ApplyBaseline(true);
	}
}

ERTSApplyResult FRTSResumeBindings::BindActors(FRTSMatchStart& Context, FRTSSnapshotWriter& Writer)
{
	auto& Resolver = Context.Orders->Resolver;
	if (M_Remaining == INDEX_NONE)
	{
		M_Remaining = Resolver.Candidates.Num();
		Resolver.Next = 0;
	}
	for (int32 Index = 0; Index < RTSResumeWire::Slice && M_Remaining > 0; ++Index)
	{
		--M_Remaining;
		bool bRemove = false;
		FRTSStartWire Body;
		if (not Resolver.Poll(*Context.Channel.Get(), Body, bRemove))
		{
			continue;
		}
		if (bRemove || not Writer.Add(ERTSSnapshotSection::World, RTSResumeRows::Layout, Resolver.Serial, Body.Data))
		{
			return RTSResumeGiveUp::At(ERTSSnapshotSection::World, FString::Printf(TEXT("layout removed=%d serial=%u"), bRemove, Resolver.Serial));
		}
	}
	return M_Remaining ? ERTSApplyResult::Waiting : ERTSApplyResult::Applied;
}

namespace RTSResumeOwner
{
	static TArray<uint8> Encode(const FOwnerPacket& Packet)
	{
		FRTSStartWire Wire;
		Wire.Put(uint8(Packet.Kind), 1);
		Wire.Data.Append(Packet.Body.Data);
		return MoveTemp(Wire.Data);
	}
}

ERTSApplyResult FRTSResumeBindings::Owner(FRTSMatchStart& Context, FRTSSnapshotWriter& Writer)
{
	auto& Owners = *Context.Owner;
	if (not M_Page && (not Owners.View.Capture(Context) || not Owners.Publisher.Publish(Owners.View.Frame, true)))
	{
		return RTSResumeGiveUp::At(ERTSSnapshotSection::Private, TEXT("owner_view"));
	}
	FOwnerPacket Packet;
	for (int32 Index = 0; Index < RTSResumeWire::Slice; ++Index)
	{
		if (not Owners.Publisher.Next(Packet))
		{
			break;
		}
		if (not Writer.Add(ERTSSnapshotSection::Private, RTSResumeRows::Owner, ++M_Page, RTSResumeOwner::Encode(Packet)))
		{
			return RTSResumeGiveUp::At(ERTSSnapshotSection::Private, TEXT("owner_page"));
		}
		if (Index == RTSResumeWire::Slice - 1)
		{
			return ERTSApplyResult::Waiting;
		}
	}
	auto& Fog = *Context.Vision;
	if (not FRTSVisionOrders::Sync(Fog, Context.Orders->Resolver, *Context.Channel.Get()))
	{
		return RTSResumeGiveUp::At(ERTSSnapshotSection::Private, TEXT("vision_layout"));
	}
	Fog.Refresh(*Context.World.Get(), Writer.Manifest.Cut.Simulation, true);
	const bool bCaptured = FRTSVisionResume::Capture(Fog, [&Writer](const uint64 Key, const TArray<uint8>& Data)
	{
		return Writer.Add(ERTSSnapshotSection::Private, RTSResumeRows::Vision, Key, Data);
	});
	return bCaptured ? ERTSApplyResult::Applied : RTSResumeGiveUp::At(ERTSSnapshotSection::Private, TEXT("vision"));
}

ERTSApplyResult FRTSResumeBindings::Capture(const ERTSSnapshotSection Section, FRTSSnapshotWriter& Writer)
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->World.Get() || not Context->Channel.Get()
		|| not Context->Owner || not Context->Vision || not Context->Orders)
	{
		return RTSResumeGiveUp::At(Section, TEXT("context"));
	}
	if (Section == ERTSSnapshotSection::World)
	{
		return BindActors(*Context, Writer);
	}
	if (Section == ERTSSnapshotSection::Private)
	{
		return Owner(*Context, Writer);
	}
	return ERTSApplyResult::Applied;
}

bool FRTSResumeBindings::Start(const ERTSSnapshotSection Section, const bool bReplacement)
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->Owner || not Context->Orders)
	{
		return false;
	}
	M_Section = Section;
	if (Section == ERTSSnapshotSection::World)
	{
		M_Addresses.Reset();
#if RTS_WITH_MAP_TESTS
		M_LastWaitingKey = 0;
#endif
		Context->Orders->Resolver = FRTSOrderResolver();
		if (Context->World.Get())
		{
			Context->Orders->Resolver.IndexMap(*Context->World.Get());
		}
	}
	if (Section == ERTSSnapshotSection::Private)
	{
		M_Vision.Start();
		Context->Owner->Mirror = FRTSOwnerMirror();
		M_Readback.Reset();
		bM_Mirrored = false;
	}
	return true;
}

bool FRTSResumeBindings::ReadOwner(FRTSMatchStart& Context, const FRTSResumeRow& Row)
{
	FRTSStartWire Body;
	Body.Data = Row.Data;
	const auto Kind = ERTSControl(Body.Read(1));
	if (bM_Mirrored || (Kind != RTSOwnerWire::Begin && Kind != RTSOwnerWire::Rows && Kind != RTSOwnerWire::End))
	{
		return false;
	}
	auto& Mirror = Context.Owner->Mirror;
	TOptional<FOwnerPacket> Reply;
	if (not Mirror.Receive(Kind, Body, Reply))
	{
		return false;
	}
	if (not Reply)
	{
		return true;
	}
	if (not Mirror.Ready() || Reply->Kind != RTSOwnerWire::Applied)
	{
		return false;
	}
	bM_Mirrored = true;
	return true;
}

bool FRTSResumeBindings::Apply(const FRTSResumeRow& Row)
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->Owner || not Context->Orders)
	{
		return false;
	}
	if (M_Section == ERTSSnapshotSection::World && Row.Kind == RTSResumeRows::Layout)
	{
		FRTSStartWire Body;
		Body.Data = Row.Data;
		const auto Key = FRTSOrderAddress::Read(Body);
		Body.Cursor = 0;
		if (Row.Key != Key.Capability || not Context->Orders->Resolver.Apply(Body, false))
		{
			return false;
		}
		M_Addresses.Add(Row.Key, Key.Address.Key());
		return true;
	}
	if (M_Section != ERTSSnapshotSection::Private)
	{
		return false;
	}
	return Row.Kind == RTSResumeRows::Owner ? ReadOwner(*Context, Row)
		: Row.Kind == RTSResumeRows::Vision && M_Vision.Apply(Row.Key, Row.Data);
}

ERTSApplyResult FRTSResumeBindings::Resolve()
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->World.Get() || not Context->Resume || not Context->Channel.Get()
		|| not Context->Owner || not Context->Orders || not Context->Vision)
	{
		return ERTSApplyResult::Invalid;
	}
	auto& World = *Context->World.Get();
	auto& Channel = *Context->Channel.Get();
	const auto& Resolver = Context->Orders->Resolver;
	const auto Stamp = Context->Resume->Host.Fence.Cut.Simulation;
	if (M_Section == ERTSSnapshotSection::World)
	{
		Context->Orders->Resolver.ApplyPawnOwners(Channel);
		for (const auto& Pair : Resolver.Bindings)
		{
			if (Resolver.PendingPawnOwners.Contains(Pair.Key) || not IsValid(Channel.OrderActor(Pair.Value.Key.Address)))
			{
#if RTS_WITH_MAP_TESTS
				if (M_LastWaitingKey != Pair.Key)
				{
					M_LastWaitingKey = Pair.Key;
					UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE dependency key=%llu kind=%u id=%llu"),
						Pair.Key, uint32(Pair.Value.Key.Address.Kind), uint64(Pair.Value.Key.Address.Id));
				}
#endif
				return ERTSApplyResult::Waiting;
			}
		}
	}
	if (M_Section == ERTSSnapshotSection::Private)
	{
		if (not bM_Mirrored || not M_Vision.Resolve(*Context->Vision, World, Stamp))
		{
#if RTS_WITH_MAP_TESTS
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE private refused step=%s"),
				bM_Mirrored ? TEXT("vision") : TEXT("mirror"));
#endif
			return ERTSApplyResult::Invalid;
		}
		Context->SimulationMs = Stamp;
		auto& View = Context->Owner->View;
		TGuardValue<bool> Restoring(View.bM_Restoring, true);
		View.Present(*Context, Context->Owner->Mirror.Frame());
		FOwnerFrame Installed;
		FRTSOwnerPublisher Readback;
		if (not View.ObserveInstalled(*Context, Installed) || not Readback.Publish(Installed, true))
		{
#if RTS_WITH_MAP_TESTS
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE private refused step=owner frame=%d"), Installed.Values.Num());
#endif
			return ERTSApplyResult::Invalid;
		}
		FOwnerPacket Packet;
		while (Readback.Next(Packet))
		{
			M_Readback.Add(MoveTemp(Packet));
		}
	}
	if (M_Section == ERTSSnapshotSection::Poses)
	{
		if (not FRTSVisionOrders::Sync(*Context->Vision, Resolver, Channel))
		{
			return ERTSApplyResult::Invalid;
		}
		for (const auto& Pair : Context->Resume->StreamState.Actors)
		{
			if (auto* const Actor = Pair.Value.Get())
			{
				Context->Vision->Sample(*Actor, true);
			}
		}
		Context->Vision->Refresh(World, Stamp);
	}
	return ERTSApplyResult::Applied;
}

bool FRTSResumeBindings::Observe(const uint8 Kind, const uint64 Key, TArray<uint8>& Data) const
{
	const auto Context = M_Context.Pin();
	if (not Context || not Context->Orders)
	{
		return false;
	}
	if (M_Section == ERTSSnapshotSection::World && Kind == RTSResumeRows::Layout)
	{
		const auto* const Binding = Context->Orders->Resolver.Bindings.Find(M_Addresses.FindRef(Key));
		if (not Binding)
		{
			return false;
		}
		FRTSStartWire Body;
		auto Observed = *Binding;
		if (Binding->Key.Address.Kind == ERTSNetAddressKind::Pawn && Binding->Owner != INDEX_NONE)
		{
			auto* const Channel = Context->Channel.Get();
			const auto* const Actor = Channel ? Channel->OrderActor(Binding->Key.Address) : nullptr;
			if (not Actor)
			{
				return false;
			}
			Observed.Owner = FRTSOrderResolver::Owner(*Actor);
		}
		Observed.WriteLayout(Body);
		Data = MoveTemp(Body.Data);
		return true;
	}
	if (M_Section != ERTSSnapshotSection::Private)
	{
		return false;
	}
	if (Kind == RTSResumeRows::Owner && Key && Key <= uint64(M_Readback.Num()))
	{
		Data = RTSResumeOwner::Encode(M_Readback[int32(Key - 1)]);
		return true;
	}
	return Kind == RTSResumeRows::Vision && M_Vision.Observe(Key, Data);
}
