#include "RTSControlGrant.h"
#include "RTSResumeBindings.h"
#include "RTSResumeSession.h"
#include "../Start/RTSMatchStart.h"
#include "../Orders/RTSOrderSession.h"
#include "../Players/RTSOwnerSession.h"
#include "RTS_Survival/Player/CPPController.h"
#include "Engine/World.h"

bool FRTSResumeBindings::LocalLookup(FRTSOrderResolver& Resolver, AActor* Actor, FRTSOrderAddress& Address)
{
	if (not IsValid(Actor) || Actor->IsActorBeingDestroyed())
	{
		return false;
	}
	const auto* const Context = FRTSMatchStart::Find(Actor->GetWorld());
	if (not Context || not Context->bHost || not Context->Resume || not Context->Orders
		|| &Context->Orders->Resolver != &Resolver || Context->Resume->Host.Phase != ERTSReturnPhase::Delegated)
	{
		return false;
	}
	const uint64 Previous = Resolver.Reverse.FindRef(Actor);
	if (const auto* const Existing = Resolver.Bindings.Find(Previous))
	{
		Address = Existing->Key;
		if (Resolver.Resolve(Address) == Actor)
		{
			return true;
		}
	}
	if (Resolver.Serial == MAX_uint32)
	{
		return false;
	}
	// This local-only namespace is discarded before a replacement channel is admitted.
	const uint32 Serial = ++Resolver.Serial;
	Address.Address = {Serial, ERTSNetAddressKind::Runtime};
	Address.Ownership = Address.Capability = Address.Incarnation = Serial;
	FRTSOrderResolver::FBinding Entry;
	Entry.Key = Address;
	Entry.Actor = Actor;
	Entry.Owner = Resolver.Owner(*Actor);
	Entry.Features = Resolver.Features(*Actor);
	Resolver.Bindings.Remove(Previous);
	Resolver.Bindings.Add(Address.Address.Key(), Entry);
	Resolver.Reverse.Add(Actor, Address.Address.Key());
	return Address.Valid();
}

uint8 FRTSResumeBindings::EconomicOwner(UWorld& World, const uint8 Driver)
{
	const auto* const Context = FRTSMatchStart::Find(&World);
	if (Driver != FRTSMatchSlots::Host || not Context || not Context->bHost || not Context->Resume
		|| Context->Resume->Host.Phase != ERTSReturnPhase::Delegated)
	{
		return Driver;
	}
	return Context->Resume->Host.Grant.Focus;
}

void FRTSResumeBindings::RefreshDelegated(FRTSMatchStart& Context)
{
	if (not Context.bHost || not Context.Orders || not Context.Resume || not Context.Owner
		|| Context.Resume->Host.Phase != ERTSReturnPhase::Delegated)
	{
		return;
	}
	auto& Resolver = Context.Orders->Resolver;
	if (not Context.Resume->bLocalBindings)
	{
		Resolver.Bindings.Reset();
		Resolver.Reverse.Reset();
		Resolver.Serial = 0;
		Context.Resume->bLocalBindings = true;
	}
	const auto Candidates = Resolver.Candidates;
	for (const auto& Weak : Candidates)
	{
		auto* const Actor = Weak.Get();
		if (Actor && Resolver.Owner(*Actor) == FRTSMatchSlots::Guest)
		{
			FRTSOrderAddress Key;
			LocalLookup(Resolver, Actor, Key);
		}
	}
	if (Context.Resume->Host.Grant.Focus == FRTSMatchSlots::Guest && Context.Owner->View.Capture(Context))
	{
		auto& View = Context.Owner->View;
		View.Changed.Broadcast(++View.Frame.Revision);
	}
}

uint32 FRTSResumeBindings::Submit(FRTSMatchStart& Context, ACPPController& Issuer, const FRTSPlayerCommand& Command)
{
	if (not Context.bHost || not Context.Resume || not Context.Orders || not Issuer.IsLocalController()
		|| Context.World.Get() != Issuer.GetWorld() || Context.Resume->Host.Phase != ERTSReturnPhase::Delegated
		|| not Context.Owner || Context.Owner->Local.Endpoint.Get() != &Issuer)
	{
		return 0;
	}
	const auto Orders = Context.Orders;
	FRTSOrderIntent Intent;
	if (not Orders->Resolver.Build(nullptr, Command, Intent))
	{
		return 0;
	}
	if (Intent.Sources.IsEmpty())
	{
		const auto& Grant = Context.Resume->Host.Grant;
		const uint32 Id = Orders->NextId;
		Context.Resume->FocusByRequest.Add(Id, Grant.Focus);
		const uint32 Submitted = Orders->Enqueue(Context, Intent, &Issuer);
		if (not Submitted)
		{
			Context.Resume->FocusByRequest.Remove(Id);
		}
		return Submitted;
	}
	TArray<FRTSOrderAddress> Host, Guest;
	for (const auto& Source : Intent.Sources)
	{
		auto* const Actor = Orders->Resolver.Resolve(Source);
		const int32 Owner = Actor ? Orders->Resolver.Owner(*Actor) : INDEX_NONE;
		if (Owner == INDEX_NONE || not Context.Resume->Host.Grant.Controls(FRTSMatchSlots::Host, uint8(Owner)))
		{
			return 0;
		}
		(Owner == FRTSMatchSlots::Host ? Host : Guest).Add(Source);
	}
	uint32 First = 0;
	for (const auto* Partition : {&Host, &Guest})
	{
		if (Partition->IsEmpty())
		{
			continue;
		}
		Intent.Sources = *Partition;
		const uint32 Submitted = Orders->Enqueue(Context, Intent, &Issuer);
		First = First ? First : Submitted;
	}
	return First;
}
