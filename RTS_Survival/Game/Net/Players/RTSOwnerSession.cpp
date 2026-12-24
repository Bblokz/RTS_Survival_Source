#include "RTSOwnerSession.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "../Smoke/M3/RTSLiveFixture.h"
#include "RTS_Survival/SupplyPoints/SupplyPointSubsystem.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerNotices.h"

#include "RTSSeatAuthority.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

FRTSOwnerSession* FRTSOwnerSession::Find(const UWorld* World)
{
	const auto* Start = FRTSMatchStart::Find(World);
	return Start ? Start->Owner.Get() : nullptr;
}

FRTSControllerBinding* FRTSOwnerSession::Binding(const AActor* Controller)
{
	if (Controller && Controller == Local.Endpoint.Get())
	{
		return &Local;
	}
	return Controller && Controller == Remote.Endpoint.Get() ? &Remote : nullptr;
}

bool FRTSOwnerSession::Attach(FRTSMatchStart& Start)
{
	auto* World = Start.World.Get();
	if (not World || not Start.Orders || Find(World) != this || not FRTSOwnerLoadout::Install(*World))
	{
		return false;
	}
	Smoke.Install();
#if RTS_WITH_MAP_TESTS
	// The smoke world has no mission start grant. SeatAuthority seeds its production wallet.
	if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive")))
	{
		Loadouts[FRTSMatchSlots::Host].bGranted = true;
		Loadouts[FRTSMatchSlots::Guest].bGranted = true;
	}
#endif
	auto* Viewer = FRTSPlayerStates::GetControllerOfPlayer(World, FRTSPlayerStates::GetLocalPlayer(World));
	auto* Guest = FRTSPlayerStates::GetControllerOfPlayer(World, FRTSMatchSlots::Guest);
	if (not IsValid(Viewer) || not IsValid(Guest) || not Local.Attach(*Viewer)
		|| (Start.bHost && not Remote.Attach(*Guest)))
	{
		return false;
	}
	if (not Start.bHost)
	{
		M_Feedback = FRTSOrderFeedback::Notice.AddSP(AsShared(), &FRTSOwnerSession::Feedback);
	}
	return true;
}

void FRTSOwnerSession::Detach()
{
	FRTSOrderFeedback::Notice.Remove(M_Feedback);
	M_Feedback.Reset();
	for (const auto& Pair : M_Magazines)
	{
		if (auto* Weapon = Pair.Value.Weapon.Get())
		{
			Weapon->OnMagConsumed.Remove(Pair.Value.Handle);
			Weapon->OnReloadTimerChanged.Remove(Pair.Value.ReloadHandle);
		}
	}
	View.ForgetMissingMagazines(FOwnerFrame());
	M_Magazines.Reset();
	M_ChangedAmmo.Reset();
	M_ChangedReloads.Reset();
	Local.Detach();
	Remote.Detach();
	View.Changed.Clear();
	View.DisplayUpdated.Clear();
	View.Notice.Clear();
	View.Pending.Reset();
	M_Notices.Reset();
	M_Waiting.Reset();
}

void FRTSOwnerSession::Feedback(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	if (Find(&World) != this)
	{
		return;
	}
	if (Result.Accepted || (not Result.Tick && Result.Reason == ERTSOrderReason::None))
	{
		View.Receipt(Result.Id, Result.Revision);
		if (Smoke.bEnabled && Result.Accepted)
		{
			++Smoke.Accepted;
		}
	}
	else
	{
		View.Pending.Remove(Result.Id);
	}
}

uint32 FRTSOwnerSession::RequireRevision()
{
	bM_Force = true;
	return Publisher.NextRevision();
}

bool FRTSOwnerSession::Tick(FRTSMatchStart& Start)
{
	if (not Start.bReleased || not Local.Endpoint.Get())
	{
		return false;
	}
	if (Smoke.bEnabled)
	{
		Smoke.Step(Start);
	}
	if (not Start.bHost)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now >= M_NextDisplay && Mirror.Ready())
		{
			M_NextDisplay = Now + DisplayInterval;
			View.Refresh(Start);
		}
		else if (Mirror.Ready())
		{
			View.ContinueDisplay(Start);
		}
		return true;
	}
	if (not bM_Initialized)
	{
		auto* Seat = ARTSSeatAuthority::Find(Start.World.Get());
		if (not Seat || not IsValid(Seat->Tech) || not IsValid(Seat->Resources))
		{
			return false;
		}
		Seat->Tech->InitTechsInManager(Local.Endpoint.Get());
		bM_Initialized = true;
	}
	Loadouts[FRTSMatchSlots::Host].GrantStart(*Start.World.Get(), FRTSMatchSlots::Host);
	Loadouts[FRTSMatchSlots::Guest].GrantStart(*Start.World.Get(), FRTSMatchSlots::Guest);
	if (not Loadouts[FRTSMatchSlots::Host].bGranted || not Loadouts[FRTSMatchSlots::Guest].bGranted)
	{
		return true;
	}
	if (Start.Orders)
	{
		View.AuditUnits(Start);
	}
	if (Publisher.Busy())
	{
		return true;
	}
	// Reconcile changes without delegates (active timers, ammunition and passive income).
	if (not CaptureDue(FPlatformTime::Seconds(), Start.Orders ? Start.Orders->Resolver.GuestChanges : 0))
	{
		return true;
	}
	ApplyAmmoChanges(Start);
	if (not View.Capture(Start, false))
	{
		return false;
	}
	RetireMagazines();
	if (Publisher.Publish(View.Frame, bM_Force, &View.CaptureChanges))
	{
		View.CaptureChanges.Reset();
		if (Smoke.bEnabled)
		{
			Smoke.Observe(Start, Publisher.Outgoing());
		}
		bM_Force = false;
#if RTS_WITH_MAP_TESTS
		if (Start.Smoke.Live)
		{
			FRTSLiveFixture::Sample(Start, Publisher.Outgoing());
		}
#endif
		Local.ApplyBaseline(Start.bReleased);
	}
	return true;
}

bool FRTSOwnerSession::QueueNotice(FOwnerNotice Notice)
{
	constexpr int32 MaxNotices = 16;
	if (M_Notices.Num() >= MaxNotices || M_LastNotice == MAX_uint32 || not Notice.Expiry
		|| not Notice.Category || not Notice.LocalizedKey || Local.Seat != FRTSMatchSlots::Host)
	{
		return false;
	}
	Notice.Id = ++M_LastNotice;
	M_Notices.Add(Notice.Encode());
	return true;
}

void FRTSOwnerSession::Pump(FRTSMatchStart& Start, TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	constexpr int32 MaxPerPump = 4;
	for (int32 Index = 0; Index < MaxPerPump && Start.bReleased; ++Index)
	{
		if (not M_Waiting.IsSet() && not M_Notices.IsEmpty())
		{
			M_Waiting = MoveTemp(M_Notices[0]);
			M_Notices.RemoveAt(0, 1, EAllowShrinking::No);
		}
		if (not M_Waiting.IsSet())
		{
			FOwnerPacket Packet;
			if (not Start.bHost || not Publisher.Next(Packet))
			{
				return;
			}
			M_Waiting = MoveTemp(Packet);
		}
		if (not Send(M_Waiting->Kind, M_Waiting->Body))
		{
			return;
		}
		M_Waiting.Reset();
	}
}

void FRTSOwnerSession::PlaySupply(UWorld& World, const uint16 Key)
{
	auto* Supply = World.GetSubsystem<USupplyPointSubsystem>();
	if (not IsValid(Supply) || not Key || Key > MAX_uint8)
	{
		return;
	}
	const auto Announcement = ESupplyAnnouncement(Key - 1);
	if (Announcement == ESupplyAnnouncement::SupplyPointCaptured || Announcement == ESupplyAnnouncement::SupplyTruckDispatched
		|| Announcement == ESupplyAnnouncement::SupplyTruckReturning)
	{
		Supply->PlaySupplyAnnouncement(Announcement, FRTSMatchSlots::Guest);
	}
}

bool FRTSOwnerSession::Receive(FRTSMatchStart& Start, const ERTSControl Kind, FRTSStartWire Body)
{
	if (not Start.bReleased || Find(Start.World.Get()) != this || not RTSOwnerWire::Handles(Kind, Start.bHost))
	{
		return false;
	}
	if (Start.bHost)
	{
		if (not Publisher.Reply(Kind, Body))
		{
			return false;
		}
		if (Kind == RTSOwnerWire::Applied)
		{
			Remote.ApplyBaseline(true);
		}
		return true;
	}
	if (Kind == RTSOwnerWire::Notice)
	{
		FOwnerNotice Notice;
		if (not Notice.Decode(Body))
		{
			return false;
		}
		if (Mirror.AcceptNotice(Notice, View.Simulation(Start)))
		{
			if (Notice.Category == RTSOwnerWire::SupplyCategory)
			{
				PlaySupply(*Start.World.Get(), Notice.LocalizedKey);
				return true;
			}
			if (FRTSOwnerNotices::Play(*Start.World.Get(), Notice))
			{
				return true;
			}
			View.Notice.Broadcast(Notice);
		}
		return true;
	}
	if (Smoke.bEnabled)
	{
		Smoke.Gap(Kind, Body);
	}
	TOptional<FOwnerPacket> Reply;
	if (not Mirror.Receive(Kind, Body, Reply))
	{
		return false;
	}
	if (Reply.IsSet())
	{
		if (M_Waiting.IsSet())
		{
			return false;
		}
		M_Waiting = MoveTemp(Reply);
		if (Mirror.Ready())
		{
#if RTS_WITH_MAP_TESTS
			const double ApplyStart = FPlatformTime::Seconds();
#endif
			View.Present(Start, Mirror.Frame(), Mirror.Changes());
			M_NextDisplay = FPlatformTime::Seconds() + DisplayInterval;
#if RTS_WITH_MAP_TESTS
			Start.OwnerApplySeconds += FPlatformTime::Seconds() - ApplyStart;
			if (Start.Smoke.Live)
			{
				FRTSLiveFixture::Sample(Start, View.Frame);
			}
#endif
			if (Smoke.bEnabled)
			{
				Smoke.Observe(Start, Mirror.Frame());
			}
			Local.ApplyBaseline(true);
		}
	}
	return true;
}

bool FRTSOwnerSession::CaptureDue(const double Now, const uint32 Serial)
{
	constexpr double DirtyInterval = 0.05;
	constexpr double AuditInterval = 0.25;
	if (Now < M_NextCapture || (not bM_Force && not View.bQueueChanged && Serial == M_CapturedSerial && Now < M_Reconcile))
	{
		return false;
	}
	M_NextCapture = Now + DirtyInterval;
	M_Reconcile = Now + AuditInterval;
	M_CapturedSerial = Serial;
	View.bQueueChanged = false;
	return true;
}

void FRTSOwnerSession::WatchAmmo(UWeaponState& Weapon, const FOwnerKey& Key)
{
	auto& Watch = M_Magazines.FindOrAdd(Key);
	if (Watch.Weapon.Get() == &Weapon)
	{
		return;
	}
	if (auto* Previous = Watch.Weapon.Get())
	{
		Previous->OnMagConsumed.Remove(Watch.Handle);
		Previous->OnReloadTimerChanged.Remove(Watch.ReloadHandle);
	}
	Watch.Weapon = &Weapon;
	const TWeakPtr<FRTSOwnerSession> Weak = AsShared();
	Watch.Handle = Weapon.OnMagConsumed.AddLambda([Weak, Key](int32)
	{
		if (const auto Session = Weak.Pin())
		{
			Session->M_ChangedAmmo.Add(Key);
		}
	});
	Watch.ReloadHandle = Weapon.OnReloadTimerChanged.AddLambda([Weak, Key]()
	{
		if (const auto Session = Weak.Pin())
		{
			Session->M_ChangedReloads.Add(Key);
		}
	});
}

void FRTSOwnerSession::ApplyAmmoChanges(FRTSMatchStart& Start)
{
	if (not Start.Orders)
	{
		return;
	}
	// Every shot ends up here. Only patch the count, a whole capture per firing unit would be too much.
	for (const auto& Key : M_ChangedAmmo)
	{
		const auto* const Watch = M_Magazines.Find(Key);
		const auto* const Weapon = Watch ? Watch->Weapon.Get() : nullptr;
		auto* const Value = View.Frame.Values.Find(Key);
		if (Weapon && Value)
		{
			Value->Amount = Weapon->GetCurrentMagCapacity();
			View.CaptureChanges.Add(Key);
		}
	}
	M_ChangedAmmo.Reset();
	// Capture count, capacity and any next reload together after weapon callbacks have finished.
	for (const auto& Key : M_ChangedReloads)
	{
		Start.Orders->Resolver.DirtyGuest.Add(Key.Address);
	}
	M_ChangedReloads.Reset();
}

void FRTSOwnerSession::RetireMagazines()
{
	for (const auto& Key : View.CaptureChanges)
	{
		if (Key.Field != EOwnerField::Ammo || View.Frame.Values.Contains(Key))
		{
			continue;
		}
		FAmmoWatch Watch;
		if (M_Magazines.RemoveAndCopyValue(Key, Watch) && Watch.Weapon.Get())
		{
			Watch.Weapon->OnMagConsumed.Remove(Watch.Handle);
			Watch.Weapon->OnReloadTimerChanged.Remove(Watch.ReloadHandle);
		}
		M_ChangedAmmo.Remove(Key);
		M_ChangedReloads.Remove(Key);
	}
}
