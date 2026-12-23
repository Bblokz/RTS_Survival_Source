// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeFlights.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "LandscapeProxy.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/TraceImpactVfx/TraceImpactVfxBatcher.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
#include "RTS_Survival/Weapons/BombComponent/BombActor/BombActor.h"
#include "RTS_Survival/Weapons/ICBM/ICBMLaunchComponent/ICBMLaunchComponent.h"
#include "RTS_Survival/Weapons/ICBM/ICBMActor/ICBMActor.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/GA_Barrage.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RocketFrames/RocketFramesAimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRockets.h"

struct FRTSWeaponFlights
{
	struct FFlight
	{
		TWeakObjectPtr<AActor> Copy;
		double LastDraw = 0;
		double LastEvent = 0;
		double Stop = 0;
	};
	struct FPending
	{
		FRTSNetShellImpact Hit;
		uint16 Sequence = 0;
		TWeakObjectPtr<AActor> Target;
		double Stamp = 0;
		double Deadline = 0;
	};
	struct FCourse
	{
		FRTSNetShellLaunch Launch;
		double Stamp = 0;
		double Deadline = 0;
	};
	TMap<uint16, FCourse> Courses;
	TWeakObjectPtr<const ARTSNetStateChannel> Channel;
	TMap<uint16, FFlight> Active;
	TArray<FPending> Pending;
	TMap<uint16, double> Ended;
};

FRTSWeaponFlights& ASmallArmsProjectileManager::NetCopy_Flights()
{
	if (not M_NetFlights)
	{
		M_NetFlights = MakeShared<FRTSWeaponFlights>();
		FRTSNetSmokeFight::RegisterCounter(GetWorld(), TEXT("shells_alive"));
	}
	return *M_NetFlights;
}

namespace RTSWeaponReplay
{
	// Landscape proxies have no network address. Match a loaded tile by height without a collision query.
	ALandscapeProxy* LandscapeAt(UWorld* World, const FVector& Position)
	{
		for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
		{
			if (It->GetHeightAtLocation(Position).IsSet())
			{
				return *It;
			}
		}
		return nullptr;
	}

	void GroundFire(UWorld* World, const FRTSGroundFireSettings& Settings, const FVector& Position, const float Late,
	                const int32 OwningPlayer)
	{
		if (not Settings.GetIsEnabled() || Late >= Settings.DurationSeconds || not FRTSNetRole::GetIsConnectedClient(World))
		{
			return;
		}
		auto* Fire = World->GetSubsystem<URTSFireSubsystem>();
		if (not IsValid(Fire))
		{
			return;
		}
		// The fire manager lays out and merges the flames as on the host. Too weak to ever deal a tick of damage.
		constexpr float ShownOnlyDamage = 0.0001f;
		FRTSGroundFireSettings Shown = Settings;
		Shown.DurationSeconds -= Late;
		Shown.DamagePerSecond = ShownOnlyDamage;
		Fire->RequestGroundFire(Shown, Position, OwningPlayer);
	}

	ASmallArmsProjectileManager* Pool(UWorld* World)
	{
		static TWeakObjectPtr<ASmallArmsProjectileManager> Cached;
		auto* Manager = Cached.Get();
		if (Manager && Manager->GetWorld() == World)
		{
			return Manager;
		}
		for (TActorIterator<ASmallArmsProjectileManager> It(World); It; ++It)
		{
			Cached = *It;
			return *It;
		}
		return nullptr;
	}

	void Release(AActor* Copy)
	{
		if (auto* Shell = Cast<AProjectile>(Copy))
		{
			Shell->SetProjectileDormant();
		}
		else if (auto* Bomb = Cast<ABombActor>(Copy))
		{
			Bomb->SetBombDormant();
		}
		else if (IsValid(Copy))
		{
			Copy->Destroy();
		}
	}

	void TraceContact(const FRTSWeaponFlights::FPending& Pending, const double Now, const TCHAR* Path)
	{
#if RTS_WITH_MAP_TESTS
		if (FRTSNetSmokeFight::Enabled())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_IMPACT seq=%u shot=%u result=%u path=%s late=%.5f"),
				uint32(Pending.Sequence), uint32(Pending.Hit.ShotId), uint32(Pending.Hit.Result), Path, Now - Pending.Stamp);
		}
#endif
	}

	void Orphan(ASmallArmsProjectileManager& Manager, const FRTSWeaponFlights::FPending& Pending, const double Now)
	{
		const auto& Hit = Pending.Hit;
		if (Hit.Result == ERTSNetShellResult::Faded)
		{
			TraceContact(Pending, Now, TEXT("fade"));
			return;
		}
		auto* Batcher = Manager.GetTraceImpactVfxBatcher();
		if (not IsValid(Batcher))
		{
			return;
		}
		const auto Type = Hit.Result == ERTSNetShellResult::Bounced ? ETraceImpactVfxType::Bounce :
			UTraceImpactVfxBatcher::GetImpactTypeForSurface(ERTSSurfaceType(Hit.Surface));
		Batcher->AddImpact(Type, Hit.Position, Hit.Normal, 1.f);
		TraceContact(Pending, Now, TEXT("fallback"));
	}

	void PlayHit(ASmallArmsProjectileManager& Manager, const FRTSWeaponFlights::FPending& Pending, const double Now)
	{
		auto& Flights = Manager.NetCopy_Flights();
		const auto& Hit = Pending.Hit;
		const auto Flight = Flights.Active.FindRef(Hit.ShotId);
		if (Flights.Ended.Contains(Hit.ShotId) || Flight.LastEvent > Pending.Stamp)
		{
			// A later contact can arrive first. Show this hit without rewinding or reviving the shell.
			Orphan(Manager, Pending, Now);
			return;
		}
		auto* Copy = Flight.Copy.Get();
		if (not Continues(Hit.Result))
		{
			if (Flights.Active.Remove(Hit.ShotId))
			{
				FRTSNetSmokeFight::Counter(TEXT("shells_alive"), -1);
			}
			Flights.Ended.Add(Hit.ShotId, Now + GraceSeconds);
			Flights.Courses.Remove(Hit.ShotId);
		}
		else if (auto* Active = Flights.Active.Find(Hit.ShotId))
		{
			Active->LastDraw = Now;
			Active->LastEvent = Pending.Stamp;
		}
		const float Late = FMath::Max(0.0, Now - Pending.Stamp);
		if (auto* Shell = Cast<AProjectile>(Copy))
		{
			const bool bHasEffects = Shell->NetCopy_HasEffects();
			if (not bHasEffects)
			{
				Orphan(Manager, Pending, Now);
			}
			Shell->NetCopy_SetHitActor(Pending.Target.Get());
			Shell->NetCopy_Impact(Hit, Late);
			if (bHasEffects)
			{
				TraceContact(Pending, Now, TEXT("shell"));
			}
		}
		else if (auto* Bomb = Cast<ABombActor>(Copy))
		{
			Bomb->NetCopy_SetHitActor(Pending.Target.Get());
			Bomb->NetCopy_Impact(Hit, Late);
			TraceContact(Pending, Now, TEXT("bomb"));
		}
		else if (auto* Missile = Cast<AICBMActor>(Copy))
		{
			Missile->NetCopy_SetHitActor(Pending.Target.Get());
			Missile->NetCopy_Impact(Hit, Late);
			TraceContact(Pending, Now, TEXT("missile"));
		}
		else
		{
			Orphan(Manager, Pending, Now);
		}
	}

	void Flush(ASmallArmsProjectileManager& Manager, const double Now)
	{
		auto& Flights = Manager.NetCopy_Flights();
		for (int32 Index = 0; Index < Flights.Pending.Num();)
		{
			const auto Item = Flights.Pending[Index];
			if (HoldImpact(Flights.Active.Contains(Item.Hit.ShotId), Now, Item.Deadline))
			{
				++Index;
				continue;
			}
			Flights.Pending.RemoveAt(Index, 1, EAllowShrinking::No);
			PlayHit(Manager, Item, Now);
		}
	}

	AActor* MakeShell(ASmallArmsProjectileManager& Manager, const FRTSNetEventPlayArgs& Args,
	                  const FRTSNetShellLaunch& Data, const bool bResume = false)
	{
		const bool bAttached = Data.Weapon == AttachedFlag;
		auto* Gun = bAttached ? nullptr : Cast<UWeaponStateProjectile>(Weapon(Args.Target, Data.Weapon));
		if (not bResume && IsValid(Gun) && Data.Kind != ERTSNetShellKind::Splitter && (Data.Weapon & ExtraSocket) != ExtraSocket)
		{
			if (auto* Turret = Cast<ACPPTurretsMaster>(Gun->GetWeaponOwnerObject()))
			{
				Turret->NetCopy_Snap(Data.Direction);
			}
			Gun->NetCopy_PlayLaunch(Data.Direction.Vector());
			Gun->PlayFireShake();
		}
		auto* Shell = Manager.GetDormantTankProjectile();
		if (not IsValid(Shell))
		{
			return nullptr;
		}
		Shell->NetCopy_Launch(Data, IsValid(Gun) ? Gun : nullptr, Args.LateSeconds);
		if (Data.Kind == ERTSNetShellKind::Barrage)
		{
			if (const auto* Barrage = Cast<UGA_Barrage>(Ability(Args.World, Data.Extra[2])))
			{
				Barrage->NetCopy_Shell(*Shell, Data);
			}
		}
		if (bAttached && IsValid(Args.Target))
		{
			if (auto* Rockets = Args.Target->FindComponentByClass<UAttachedRockets>())
			{
				Rockets->NetCopy_Shell(*Shell, Data);
				Rockets->OnRocketLaunched.Broadcast(
					Data.Kind == ERTSNetShellKind::Homing ? Args.Resolve(Data.Target) : nullptr);
			}
			else if (const auto* Frames = Args.Target->FindComponentByClass<URocketFramesAimAbilityComponent>())
			{
				Frames->NetCopy_Shell(*Shell, Data);
			}
		}
		if (Data.Kind == ERTSNetShellKind::Homing)
		{
			Shell->NetCopy_Home(Args.Resolve(Data.Target), Data.Extra[0]);
		}
		return Shell;
	}

	AActor* Start(ASmallArmsProjectileManager& Manager, const FRTSNetEventPlayArgs& Args,
	              const FRTSNetShellLaunch& Data)
	{
		if (Data.Kind == ERTSNetShellKind::Bomb)
		{
			auto* Bay = IsValid(Args.Target) ? Args.Target->FindComponentByClass<UBombComponent>() : nullptr;
			return Bay ? Bay->NetCopy_Release(Data, Args.LateSeconds) : nullptr;
		}
		if (Data.Kind == ERTSNetShellKind::ICBM)
		{
			auto* Silo = IsValid(Args.Target) ? Args.Target->FindComponentByClass<UICBMLaunchComponent>() : nullptr;
			return Silo ? Silo->NetCopy_Fire(Data, Args.LateSeconds) : nullptr;
		}
		return MakeShell(Manager, Args, Data);
	}

	void ApplyCourse(FRTSWeaponFlights::FFlight& Flight, const FRTSNetShellLaunch& Data,
	                 const double Stamp, const double Now)
	{
		auto* Shell = Cast<AProjectile>(Flight.Copy.Get());
		if (not Shell || Stamp < Flight.LastEvent)
		{
			return;
		}
		Flight.LastEvent = Stamp;
		Flight.Stop = StopTime(Stamp, Data.FlightMs);
		Flight.LastDraw = DrawTime(Now, Flight.Stop);
		Shell->NetCopy_Course(Data, Flight.LastDraw - Stamp);
	}

	void Launch(const FRTSNetEventPlayArgs& Args)
	{
		auto* Manager = Pool(Args.World);
		FRTSNetShellLaunch Data;
		if (Args.bEndStateOnly)
		{
#if RTS_WITH_MAP_TESTS
			FRTSNetSmokeFight::Counter(TEXT("expired_launch"), 1);
#endif
			return;
		}
		if (not Manager || not FRTSNetEventWire::ReadLaunch(*Args.Event, Data))
		{
			return;
		}
		auto& Flights = Manager->NetCopy_Flights();
		Flights.Channel = Args.Channel;
		const double Now = Args.HostSeconds + Args.LateSeconds;
		if (Flights.Ended.Contains(Data.ShotId))
		{
			return;
		}
		const double End = StopTime(Args.HostSeconds, Data.FlightMs);
		if (auto* Active = Flights.Active.Find(Data.ShotId))
		{
			if (Data.Weapon == CourseFlag)
			{
				ApplyCourse(*Active, Data, Args.HostSeconds, Now);
			}
			return;
		}
		if (Data.Weapon == CourseFlag)
		{
			auto& Course = Flights.Courses.FindOrAdd(Data.ShotId);
			if (Course.Stamp <= Args.HostSeconds)
			{
				Course.Launch = Data;
				Course.Stamp = Args.HostSeconds;
				Course.Deadline = Now + HoldSeconds;
			}
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetLaunchTrace LaunchTrace(Data.ShotId);
#endif
		AActor* const Copy = Start(*Manager, Args, Data);
		if (IsValid(Copy))
		{
#if RTS_WITH_MAP_TESTS
			if (Data.Kind != ERTSNetShellKind::ICBM)
			{
				LaunchTrace.Started();
			}
#endif
			FRTSWeaponFlights::FFlight Flight;
			Flight.Copy = Copy;
			Flight.LastDraw = Now;
			Flight.LastEvent = Args.HostSeconds;
			Flight.Stop = End;
			if (not Flights.Active.Contains(Data.ShotId))
			{
				FRTSNetSmokeFight::Counter(TEXT("shells_alive"), 1);
			}
			auto& Active = Flights.Active.Add(Data.ShotId, Flight);
			FRTSWeaponFlights::FCourse Course;
			if (Flights.Courses.RemoveAndCopyValue(Data.ShotId, Course))
			{
				ApplyCourse(Active, Course.Launch, Course.Stamp, Now);
			}
			Flush(*Manager, Now);
		}
	}

	void Impact(const FRTSNetEventPlayArgs& Args)
	{
		auto* Manager = Pool(Args.World);
		FRTSWeaponFlights::FPending Item;
		if (not Manager || not FRTSNetEventWire::ReadImpact(*Args.Event, Item.Hit))
		{
			return;
		}
		auto& Flights = Manager->NetCopy_Flights();
		Flights.Channel = Args.Channel;
		Item.Sequence = Args.Event->Sequence;
		Item.Stamp = Args.HostSeconds;
		const double Now = Item.Stamp + Args.LateSeconds;
		Item.Deadline = Now + HoldSeconds;
		Item.Hit.World = nullptr;
		if (Flights.Ended.Contains(Item.Hit.ShotId))
		{
			Orphan(*Manager, Item, Now);
			return;
		}
		if (Item.Hit.Result == ERTSNetShellResult::ExplodedGround)
		{
			Item.Target = LandscapeAt(Args.World, Item.Hit.Position);
		}
		else if (Item.Hit.Target.Id)
		{
			Item.Target = Args.Resolve(Item.Hit.Target);
		}
		if (Flights.Active.Contains(Item.Hit.ShotId))
		{
			PlayHit(*Manager, Item, Now);
			return;
		}
		Flights.Pending.Add(Item);
	}
}

AActor* RTSResumeFlights::Restore(ARTSNetStateChannel& Stream, const FRTSNetEvent& Event, const double Stamp)
{
	using namespace RTSWeaponReplay;
	auto* const Manager = Pool(Stream.GetWorld());
	FRTSNetShellLaunch Data;
	if (not IsValid(Manager) || not FRTSNetEventWire::ReadLaunch(Event, Data))
	{
		return nullptr;
	}
	auto& Flights = Manager->NetCopy_Flights();
	if (const auto* const Existing = Flights.Active.Find(Data.ShotId))
	{
		return Existing->Copy.Get();
	}
	FRTSNetEventPlayArgs Args{Stream.GetWorld(), nullptr, Event.Body, Event.Size, Stamp, 0.f, false, &Event, &Stream};
	Args.Target = Args.Resolve(Event.Address);
	// Construct the current shell without playing the gun, camera shake or the old launch.
	auto* const Copy = MakeShell(*Manager, Args, Data, true);
	if (not IsValid(Copy))
	{
		return nullptr;
	}
	auto& Current = Manager->NetCopy_Flights();
	Current.Channel = &Stream;
	auto& Flight = Current.Active.Add(Data.ShotId);
	Flight.Copy = Copy;
	Flight.LastDraw = Flight.LastEvent = Stamp;
	Flight.Stop = StopTime(Stamp, Data.FlightMs);
	return Copy;
}

void ASmallArmsProjectileManager::NetCopy_AdvanceFlights()
{
	auto& Flights = *M_NetFlights;
	const auto* Channel = Flights.Channel.Get();
	if (not Channel || not FRTSNetRole::GetIsConnectedClient(*this))
	{
		auto OldFlights = MoveTemp(M_NetFlights);
		for (const auto& Entry : OldFlights->Active)
		{
			RTSWeaponReplay::Release(Entry.Value.Copy.Get());
		}
		return;
	}
	if (not Channel->GetClientUnits().GetHasRenderTime())
	{
		return;
	}
	const double Now = Channel->GetClientUnits().GetRenderHostSeconds();
	RTSWeaponReplay::Flush(*this, Now);
	for (auto It = Flights.Courses.CreateIterator(); It; ++It)
	{
		if (Now > It.Value().Deadline)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Flights.Ended.CreateIterator(); It; ++It)
	{
		if (Now > It.Value())
		{
			It.RemoveCurrent();
		}
	}
	if (Flights.Active.IsEmpty() && Flights.Pending.IsEmpty() && Flights.Courses.IsEmpty() && Flights.Ended.IsEmpty())
	{
		M_NetFlights.Reset();
		return;
	}
	constexpr int32 InlineShots = 64;
	TArray<uint16, TInlineAllocator<InlineShots>> Keys;
	for (const auto& Entry : Flights.Active)
	{
		Keys.Add(Entry.Key);
	}
	for (const uint16 Shot : Keys)
	{
		auto* Flight = Flights.Active.Find(Shot);
		if (not Flight)
		{
			continue;
		}
		auto* Copy = Flight->Copy.Get();
		if (not Copy || RTSWeaponReplay::Expired(Now, Flight->Stop))
		{
			if (Flights.Active.Remove(Shot))
			{
				FRTSNetSmokeFight::Counter(TEXT("shells_alive"), -1);
			}
			RTSWeaponReplay::Release(Copy);
			continue;
		}
		const double Draw = RTSWeaponReplay::DrawTime(Now, Flight->Stop);
		const float Delta = Draw - Flight->LastDraw;
		Flight->LastDraw = Draw;
		if (auto* Shell = Cast<AProjectile>(Copy))
		{
			Shell->NetCopy_Advance(Delta);
		}
	}
}
