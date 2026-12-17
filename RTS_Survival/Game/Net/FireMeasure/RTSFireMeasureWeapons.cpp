// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFireMeasureWeapons.h"

#if RTS_WITH_MAP_TESTS

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"
#include "RTS_Survival/Weapons/Projectile/Tests/ProjectileMapTestHooks.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UObjectIterator.h"

namespace RTSFireMeasureWeaponsPrivate
{
	constexpr double GatherIntervalSeconds = 2.0;
	constexpr double WindowSeconds = 1.0;
	// A weapon's mesh hangs under at most a few actors (weapon, turret, vehicle); the walk up stops after this many.
	constexpr int32 MaxAttachSteps = 8;

	/** @return The soldier, vehicle or building the actor is attached to, or the actor itself. */
	AActor* GetUnitActor(AActor* Actor)
	{
		for (int32 Step = 0; Step < MaxAttachSteps && IsValid(Actor); ++Step)
		{
			AActor* Parent = Actor->GetAttachParentActor();
			if (not IsValid(Parent))
			{
				return Actor;
			}
			Actor = Parent;
		}
		return Actor;
	}

	RTSFireMeasure::EWeaponKind GetProjectileKind(const UWeaponState& Weapon)
	{
		using RTSFireMeasure::EWeaponKind;
		if (Weapon.IsA<UWeaponStateRocketProjectile>() || Weapon.IsA<UVerticalRocketWeaponState>())
		{
			return EWeaponKind::Rocket;
		}
		if (Weapon.IsA<UWeaponStateArchProjectile>() || Weapon.IsA<UWeaponStateSplitterArchProjectile>()
			|| Weapon.IsA<UWeaponStateRailwayCannon>())
		{
			return EWeaponKind::ArtilleryMortar;
		}
		return Weapon.GetRawWeaponData().WeaponCalibre < RTSFireMeasure::ShellMinCalibreMm
			       ? EWeaponKind::AutocannonShell
			       : EWeaponKind::Shell;
	}

	RTSFireMeasure::EWeaponKind GetWeaponKind(const UWeaponState& Weapon)
	{
		using RTSFireMeasure::EWeaponKind;
		if (Weapon.IsA<UWeaponStateProjectile>())
		{
			return GetProjectileKind(Weapon);
		}
		if (Weapon.IsA<UWeaponStateLaser>() || Weapon.IsA<UWeaponStateFlameThrower>()
			|| Weapon.IsA<UWeaponStateBulletStream>())
		{
			return EWeaponKind::FlameBeam;
		}
		if (not Weapon.IsA<UWeaponStateTrace>())
		{
			return EWeaponKind::Other;
		}
		const FWeaponData& WeaponData = Weapon.GetRawWeaponData();
		if (WeaponData.WeaponCalibre >= RTSFireMeasure::AutocannonMinCalibreMm)
		{
			return EWeaponKind::AutocannonTrace;
		}
		return WeaponData.MagCapacity >= RTSFireMeasure::AutomaticMinMagazine
			       ? EWeaponKind::MachineGun
			       : EWeaponKind::SmallArms;
	}

	void FillStateGaps(const float CooldownSeconds, const float ReloadSeconds, RTSFireMeasure::FWeaponEntry& OutEntry)
	{
		using namespace RTSFireMeasure;
		const float Interval = FMath::Max(CooldownSeconds, MinFireIntervalSeconds);
		OutEntry.StateGapSeconds[0] = FiringStateGapFactor * Interval;
		OutEntry.StateGapSeconds[1] = FiringStateGapFactor * FMath::Max(Interval, ReloadSeconds);
	}

	double PerSecond(const int64 Count, const double Seconds)
	{
		return Seconds > 0.0 ? static_cast<double>(Count) / Seconds : 0.0;
	}
}

namespace RTSFireMeasure
{
	void FKindFireStats::Merge(const FKindFireStats& Other)
	{
		WeaponsSeen += Other.WeaponsSeen;
		WeaponsThatFired += Other.WeaponsThatFired;
		Shots += Other.Shots;
		ShellsLaunched += Other.ShellsLaunched;
		Bursts += Other.Bursts;
		for (int32 RuleIndex = 0; RuleIndex < NumFiringStateRules; ++RuleIndex)
		{
			StateStarts[RuleIndex] += Other.StateStarts[RuleIndex];
			StateStops[RuleIndex] += Other.StateStops[RuleIndex];
			StateRetargets[RuleIndex] += Other.StateRetargets[RuleIndex];
		}
		TargetsAcquired += Other.TargetsAcquired;
		TargetsSwitched += Other.TargetsSwitched;
		TargetsLost += Other.TargetsLost;
		TargetHeldSeconds += Other.TargetHeldSeconds;
		FiringWeaponSeconds += Other.FiringWeaponSeconds;
		DamageOnUnits += Other.DamageOnUnits;
		DamageOnOthers += Other.DamageOnOthers;
		Kills += Other.Kills;
		ArmorHits += Other.ArmorHits;
		ArmorBounces += Other.ArmorBounces;
	}

	int64 FKindFireStats::GetRounds(const EWeaponKind Kind) const
	{
		// A multi-barrel projectile weapon launches several shells per magazine round; the kind "other" holds
		// direct-hit rounds next to shells of no known weapon.
		return GetIsReplayedShotKind(Kind) ? FMath::Max(Shots, ShellsLaunched) : Shots + ShellsLaunched;
	}

	int64 FKindFireStats::GetReplayedShells(const EWeaponKind Kind) const
	{
		return GetIsReplayedShotKind(Kind) ? FMath::Max(Shots, ShellsLaunched) : ShellsLaunched;
	}

	int64 FKindFireStats::GetNaiveBytes(const EWeaponKind Kind) const
	{
		// Every round ends somewhere: one impact per round.
		return GetRounds(Kind) * (NaiveShotBytes + NaiveImpactBytes);
	}

	int64 FKindFireStats::GetReplayedBytes(const EWeaponKind Kind) const
	{
		return GetReplayedShells(Kind) * (ReplayedLaunchBytes + ReplayedImpactBytes);
	}

	int64 FKindFireStats::GetFiringStateBytes(const EWeaponKind Kind, const int32 RuleIndex) const
	{
		if (GetIsReplayedShotKind(Kind))
		{
			return 0;
		}
		return StateStarts[RuleIndex] * FiringStateStartBytes + StateStops[RuleIndex] * FiringStateStopBytes;
	}

	FWeaponFireMeasure::FWeaponFireMeasure()
	{
		M_DamageHandle = FDamageMapTestHooks::OnDamageApplied().AddLambda([this](const FMapTestDamageReport& Report)
		{
			OnDamageApplied(Report);
		});
		M_ShellLaunchedHandle = FProjectileMapTestHooks::OnShellLaunched().AddLambda(
			[this](const FMapTestShellLaunchReport& Report)
			{
				OnShellLaunched(Report);
			});
		M_ArmorHitHandle = FProjectileMapTestHooks::OnArmorHit().AddLambda([this](const FMapTestArmorHitReport& Report)
		{
			OnArmorHit(Report);
		});
	}

	FWeaponFireMeasure::~FWeaponFireMeasure()
	{
		FDamageMapTestHooks::OnDamageApplied().Remove(M_DamageHandle);
		FProjectileMapTestHooks::OnShellLaunched().Remove(M_ShellLaunchedHandle);
		FProjectileMapTestHooks::OnArmorHit().Remove(M_ArmorHitHandle);
	}

	void FWeaponFireMeasure::Tick(UWorld& World, const double NowSeconds)
	{
		using namespace RTSFireMeasureWeaponsPrivate;
		M_NowSeconds = NowSeconds;
		bM_IsCounting = true;
		if (M_LastWindowSeconds < 0.0)
		{
			M_LastWindowSeconds = NowSeconds;
		}
		if (NowSeconds - M_LastGatherSeconds >= GatherIntervalSeconds)
		{
			M_LastGatherSeconds = NowSeconds;
			GatherWeapons(World);
		}
		for (FWeaponEntry& Entry : M_Weapons)
		{
			if (not Entry.bIsGone)
			{
				PollShots(Entry, NowSeconds);
			}
		}
		PollShellPool(World);
		if (NowSeconds - M_LastWindowSeconds >= WindowSeconds)
		{
			M_LastWindowSeconds = NowSeconds;
			CloseWindow();
		}
	}

	void FWeaponFireMeasure::Sample(UWorld& World, const double NowSeconds, const float DeltaSeconds)
	{
		M_NowSeconds = NowSeconds;
		for (FWeaponEntry& Entry : M_Weapons)
		{
			if (not Entry.bIsGone)
			{
				PollTarget(Entry, DeltaSeconds);
			}
		}
		PollGrenades(World, NowSeconds);
		int32 NumShellsInFlight = 0;
		for (const bool bIsActive : M_WasShellActive)
		{
			NumShellsInFlight += bIsActive ? 1 : 0;
		}
		M_ShellsInFlight.Add(NumShellsInFlight);
	}

	void FWeaponFireMeasure::GatherWeapons(UWorld& World)
	{
		for (TObjectIterator<UWeaponState> Iterator; Iterator; ++Iterator)
		{
			UWeaponState* Weapon = *Iterator;
			if (not IsValid(Weapon) || Weapon->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				|| M_KnownObjects.Contains(FObjectKey(Weapon)))
			{
				continue;
			}
			const UMeshComponent* WeaponMesh = Weapon->GetWeaponMeshComponent();
			const UWorld* WeaponWorld = IsValid(WeaponMesh) ? WeaponMesh->GetWorld() : Weapon->GetWorld();
			if (WeaponWorld != &World)
			{
				continue;
			}
			M_KnownObjects.Add(FObjectKey(Weapon));
			AddWeapon(*Weapon);
		}
		for (TObjectIterator<UBombComponent> Iterator; Iterator; ++Iterator)
		{
			UBombComponent* BombBay = *Iterator;
			if (not IsValid(BombBay) || BombBay->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				|| BombBay->GetWorld() != &World || M_KnownObjects.Contains(FObjectKey(BombBay)))
			{
				continue;
			}
			M_KnownObjects.Add(FObjectKey(BombBay));
			AddBombBay(*BombBay);
		}
	}

	void FWeaponFireMeasure::AddWeapon(UWeaponState& Weapon)
	{
		using namespace RTSFireMeasureWeaponsPrivate;
		const int32 AimIndex = FindOrAddAim(Weapon.GetWeaponOwnerObject());
		const int32 WeaponIndex = M_Weapons.AddDefaulted();
		FWeaponEntry& Entry = M_Weapons[WeaponIndex];
		Entry.Weapon = &Weapon;
		Entry.Kind = GetWeaponKind(Weapon);
		const UMeshComponent* WeaponMesh = Weapon.GetWeaponMeshComponent();
		AActor* FiringActor = IsValid(WeaponMesh) ? WeaponMesh->GetOwner() : nullptr;
		Entry.FiringActorKey = FObjectKey(FiringActor);
		Entry.UnitKey = FObjectKey(GetUnitActor(FiringActor));
		Entry.LastMagazine = Weapon.GetCurrentMagCapacity();
		const FWeaponData& WeaponData = Weapon.GetRawWeaponData();
		FillStateGaps(WeaponData.BaseCooldown, WeaponData.ReloadSpeed, Entry);
		Entry.AimIndex = AimIndex;
		if (M_Aims.IsValidIndex(AimIndex))
		{
			Entry.bIsFirstWeaponOfAim = M_Aims[AimIndex].WeaponIndices.Num() == 0;
			M_Aims[AimIndex].WeaponIndices.Add(WeaponIndex);
		}
		++M_Stats[static_cast<int32>(Entry.Kind)].WeaponsSeen;
	}

	void FWeaponFireMeasure::AddBombBay(UBombComponent& BombBay)
	{
		using namespace RTSFireMeasureWeaponsPrivate;
		FWeaponEntry& Entry = M_Weapons.AddDefaulted_GetRef();
		Entry.BombBay = &BombBay;
		Entry.Kind = EWeaponKind::Bomb;
		Entry.FiringActorKey = FObjectKey(BombBay.GetOwner());
		Entry.UnitKey = FObjectKey(GetUnitActor(BombBay.GetOwner()));
		Entry.LastMagazine = BombBay.GetActiveBombCount();
		const FWeaponData BombData = BombBay.GetBombBayWeaponData();
		FillStateGaps(BombData.BaseCooldown, BombData.ReloadSpeed, Entry);
		++M_Stats[static_cast<int32>(Entry.Kind)].WeaponsSeen;
	}

	int32 FWeaponFireMeasure::FindOrAddAim(const UObject* AimOwner)
	{
		if (not IsValid(AimOwner))
		{
			return INDEX_NONE;
		}
		if (const int32* KnownIndex = M_AimIndexOfOwner.Find(FObjectKey(AimOwner)))
		{
			return *KnownIndex;
		}
		const int32 AimIndex = M_Aims.AddDefaulted();
		M_AimIndexOfOwner.Add(FObjectKey(AimOwner), AimIndex);
		return AimIndex;
	}

	void FWeaponFireMeasure::PollShots(FWeaponEntry& Entry, const double NowSeconds)
	{
		const UWeaponState* Weapon = Entry.Weapon.Get();
		const UBombComponent* BombBay = Entry.BombBay.Get();
		if (Weapon == nullptr && BombBay == nullptr)
		{
			// The weapon went with its unit: its firing states end here.
			EndStatesThatRanOut(Entry, TNumericLimits<double>::Max());
			Entry.bIsGone = true;
			return;
		}
		// A magazine that went down fired that many rounds; one that went up was reloaded.
		const int32 Magazine = Weapon != nullptr ? Weapon->GetCurrentMagCapacity() : BombBay->GetActiveBombCount();
		const int32 NumRounds = Entry.LastMagazine - Magazine;
		Entry.LastMagazine = Magazine;
		if (NumRounds > 0)
		{
			const AActor* TargetActor = Weapon != nullptr && IsValid(Weapon->GetWeaponOwnerObject())
				                            ? Weapon->GetCurrentTargetActor()
				                            : nullptr;
			OnShotsFired(Entry, NumRounds, TargetActor, NowSeconds);
			return;
		}
		EndStatesThatRanOut(Entry, NowSeconds);
	}

	void FWeaponFireMeasure::OnShotsFired(FWeaponEntry& Entry, const int32 NumRounds, const AActor* TargetActor,
	                                      const double NowSeconds)
	{
		FKindFireStats& Stats = M_Stats[static_cast<int32>(Entry.Kind)];
		Stats.Shots += NumRounds;
		const double SecondsSinceLastShot = Entry.LastShotSeconds < 0.0
			                                    ? TNumericLimits<double>::Max()
			                                    : NowSeconds - Entry.LastShotSeconds;
		if (SecondsSinceLastShot > BurstGapSeconds)
		{
			++Stats.Bursts;
		}
		const bool bHasTarget = TargetActor != nullptr;
		const FObjectKey TargetKey(TargetActor);
		const bool bIsSameTarget = bHasTarget == Entry.bStateHasTarget && (not bHasTarget || TargetKey == Entry.StateTargetKey);
		for (int32 RuleIndex = 0; RuleIndex < NumFiringStateRules; ++RuleIndex)
		{
			const bool bGoesOn = Entry.bIsInState[RuleIndex] && bIsSameTarget
				&& SecondsSinceLastShot <= Entry.StateGapSeconds[RuleIndex];
			if (bGoesOn)
			{
				continue;
			}
			// A new target while firing: the start of the new state says so, no stop is sent for the old one.
			const bool bIsRetarget = Entry.bIsInState[RuleIndex] && not bIsSameTarget
				&& SecondsSinceLastShot <= Entry.StateGapSeconds[RuleIndex];
			Stats.StateRetargets[RuleIndex] += bIsRetarget ? 1 : 0;
			Entry.bIsInState[RuleIndex] = true;
			++Stats.StateStarts[RuleIndex];
		}
		Entry.bStateHasTarget = bHasTarget;
		Entry.StateTargetKey = TargetKey;
		Entry.LastShotSeconds = NowSeconds;
		Entry.bFiredThisWindow = true;
		if (not Entry.bHasFired)
		{
			Entry.bHasFired = true;
			++Stats.WeaponsThatFired;
		}
		M_KindOfFiringActor.Add(Entry.FiringActorKey, Entry.Kind);
		M_LastCombatSecondsOfUnit.Add(Entry.UnitKey, NowSeconds);
	}

	void FWeaponFireMeasure::EndStatesThatRanOut(FWeaponEntry& Entry, const double NowSeconds)
	{
		FKindFireStats& Stats = M_Stats[static_cast<int32>(Entry.Kind)];
		for (int32 RuleIndex = 0; RuleIndex < NumFiringStateRules; ++RuleIndex)
		{
			if (not Entry.bIsInState[RuleIndex]
				|| NowSeconds - Entry.LastShotSeconds <= Entry.StateGapSeconds[RuleIndex])
			{
				continue;
			}
			Entry.bIsInState[RuleIndex] = false;
			++Stats.StateStops[RuleIndex];
		}
	}

	void FWeaponFireMeasure::PollTarget(FWeaponEntry& Entry, const float DeltaSeconds)
	{
		const UWeaponState* Weapon = Entry.Weapon.Get();
		if (Weapon == nullptr || not IsValid(Weapon->GetWeaponOwnerObject()))
		{
			return;
		}
		const AActor* TargetActor = Weapon->GetCurrentTargetActor();
		if (Entry.bIsFirstWeaponOfAim && M_Aims.IsValidIndex(Entry.AimIndex))
		{
			PollAimTarget(M_Aims[Entry.AimIndex], TargetActor);
		}
		FKindFireStats& Stats = M_Stats[static_cast<int32>(Entry.Kind)];
		const bool bHasTarget = TargetActor != nullptr;
		const FObjectKey TargetKey(TargetActor);
		if (bHasTarget)
		{
			Stats.TargetHeldSeconds += DeltaSeconds;
		}
		if (bHasTarget && not Entry.bHadTarget)
		{
			++Stats.TargetsAcquired;
		}
		else if (not bHasTarget && Entry.bHadTarget)
		{
			++Stats.TargetsLost;
		}
		else if (bHasTarget && TargetKey != Entry.LastTargetKey)
		{
			++Stats.TargetsSwitched;
		}
		Entry.bHadTarget = bHasTarget;
		Entry.LastTargetKey = TargetKey;
	}

	void FWeaponFireMeasure::PollAimTarget(FAimEntry& Aim, const AActor* TargetActor)
	{
		const bool bHasTarget = TargetActor != nullptr;
		const FObjectKey TargetKey(TargetActor);
		if (bHasTarget && not Aim.bHadTarget)
		{
			++M_AimTargetsAcquired;
		}
		else if (not bHasTarget && Aim.bHadTarget)
		{
			++M_AimTargetsLost;
		}
		else if (bHasTarget && TargetKey != Aim.LastTargetKey)
		{
			++M_AimTargetsSwitched;
		}
		Aim.bHadTarget = bHasTarget;
		Aim.LastTargetKey = TargetKey;
	}

	void FWeaponFireMeasure::PollShellPool(UWorld& World)
	{
		if (not M_ProjectileManager.IsValid())
		{
			for (TActorIterator<ASmallArmsProjectileManager> ManagerIterator(&World); ManagerIterator; ++ManagerIterator)
			{
				M_ProjectileManager = *ManagerIterator;
				break;
			}
		}
		const ASmallArmsProjectileManager* Manager = M_ProjectileManager.Get();
		if (Manager == nullptr)
		{
			return;
		}
		const TArray<bool>& IsActive = Manager->GetTankProjectilesPool().bIsActive;
		// The pool grows while a big barrage flies.
		M_WasShellActive.SetNumZeroed(IsActive.Num());
		for (int32 SlotIndex = 0; SlotIndex < IsActive.Num(); ++SlotIndex)
		{
			if (M_WasShellActive[SlotIndex] && not IsActive[SlotIndex])
			{
				++M_ShellFlightsEnded;
			}
			M_WasShellActive[SlotIndex] = IsActive[SlotIndex];
		}
	}

	void FWeaponFireMeasure::PollGrenades(UWorld& World, const double NowSeconds)
	{
		FKindFireStats& Stats = M_Stats[static_cast<int32>(EWeaponKind::Grenade)];
		for (TActorIterator<AGrenadeActor> GrenadeIterator(&World); GrenadeIterator; ++GrenadeIterator)
		{
			const AGrenadeActor* Grenade = *GrenadeIterator;
			if (not IsValid(Grenade))
			{
				continue;
			}
			const uint8 State = static_cast<uint8>(Grenade->GetGrenadeState());
			// A grenade that is first seen in flight was thrown since the sample before.
			uint8& LastState = M_LastStateOfGrenade.FindOrAdd(FObjectKey(Grenade),
			                                                  static_cast<uint8>(EGrenadeActorState::Idle));
			const bool bWasThrown = State == static_cast<uint8>(EGrenadeActorState::Flying) && LastState != State;
			LastState = State;
			if (not bWasThrown)
			{
				continue;
			}
			// A grenade is its own weapon here: who threw it cannot be read from the grenade.
			++Stats.Shots;
			++Stats.Bursts;
		}
	}

	void FWeaponFireMeasure::CloseWindow()
	{
		int32 NumFiring = 0;
		for (FWeaponEntry& Entry : M_Weapons)
		{
			if (not Entry.bFiredThisWindow)
			{
				continue;
			}
			Entry.bFiredThisWindow = false;
			++NumFiring;
			++M_Stats[static_cast<int32>(Entry.Kind)].FiringWeaponSeconds;
		}
		M_WeaponsFiringPerWindow.Add(NumFiring);
		int32 NumInCombat = 0;
		for (auto UnitIterator = M_LastCombatSecondsOfUnit.CreateIterator(); UnitIterator; ++UnitIterator)
		{
			if (M_NowSeconds - UnitIterator.Value() > CombatHoldSeconds)
			{
				UnitIterator.RemoveCurrent();
				continue;
			}
			++NumInCombat;
		}
		M_UnitsInCombat.Add(NumInCombat);
		M_UnitCombatSeconds += NumInCombat;
		++M_NumWindows;
	}

	void FWeaponFireMeasure::OnDamageApplied(const FMapTestDamageReport& Report)
	{
		using namespace RTSFireMeasureWeaponsPrivate;
		if (not bM_IsCounting)
		{
			return;
		}
		++M_DamageEvents;
		M_Deaths += Report.bKilled ? 1 : 0;
		const bool bIsOwnedVictim = Report.VictimOwner > 0;
		if (AActor* Victim = Report.Victim.Get())
		{
			M_LastCombatSecondsOfUnit.Add(FObjectKey(GetUnitActor(Victim)), M_NowSeconds);
		}
		const AActor* AttackingActor = Report.AttackingActor.Get();
		const EWeaponKind* Kind = AttackingActor != nullptr ? M_KindOfFiringActor.Find(FObjectKey(AttackingActor)) : nullptr;
		if (Kind == nullptr)
		{
			++M_UnattributedDamageEvents;
			return;
		}
		FKindFireStats& Stats = M_Stats[static_cast<int32>(*Kind)];
		Stats.DamageOnUnits += bIsOwnedVictim ? 1 : 0;
		Stats.DamageOnOthers += bIsOwnedVictim ? 0 : 1;
		Stats.Kills += Report.bKilled ? 1 : 0;
	}

	void FWeaponFireMeasure::OnShellLaunched(const FMapTestShellLaunchReport& Report)
	{
		if (not bM_IsCounting)
		{
			return;
		}
		const EWeaponKind Kind = FindKindOfOwnerWeapon(Report.WeaponOwner.Get(), static_cast<uint32>(Report.WeaponName));
		++M_Stats[static_cast<int32>(Kind)].ShellsLaunched;
	}

	void FWeaponFireMeasure::OnArmorHit(const FMapTestArmorHitReport& Report)
	{
		if (not bM_IsCounting)
		{
			return;
		}
		const EWeaponKind Kind = FindKindOfOwnerWeapon(Report.WeaponOwner.Get(), static_cast<uint32>(Report.WeaponName));
		FKindFireStats& Stats = M_Stats[static_cast<int32>(Kind)];
		++Stats.ArmorHits;
		Stats.ArmorBounces += Report.Verdict == EMapTestArmorHitVerdict::Bounce ? 1 : 0;
	}

	EWeaponKind FWeaponFireMeasure::FindKindOfOwnerWeapon(const UObject* WeaponOwner, const uint32 WeaponNameValue) const
	{
		const int32* AimIndex = WeaponOwner != nullptr ? M_AimIndexOfOwner.Find(FObjectKey(WeaponOwner)) : nullptr;
		if (AimIndex == nullptr || not M_Aims.IsValidIndex(*AimIndex))
		{
			return EWeaponKind::Other;
		}
		for (const int32 WeaponIndex : M_Aims[*AimIndex].WeaponIndices)
		{
			const UWeaponState* Weapon = M_Weapons.IsValidIndex(WeaponIndex) ? M_Weapons[WeaponIndex].Weapon.Get() : nullptr;
			if (Weapon == nullptr || not GetIsReplayedShotKind(M_Weapons[WeaponIndex].Kind))
			{
				continue;
			}
			if (static_cast<uint32>(Weapon->GetRawWeaponData().WeaponName) == WeaponNameValue)
			{
				return M_Weapons[WeaponIndex].Kind;
			}
		}
		return EWeaponKind::Other;
	}

	FKindFireStats FWeaponFireMeasure::GetOverall() const
	{
		FKindFireStats Overall;
		for (int32 KindIndex = 0; KindIndex < NumWeaponKinds; ++KindIndex)
		{
			Overall.Merge(M_Stats[KindIndex]);
		}
		return Overall;
	}

	int64 FWeaponFireMeasure::GetTotalShots() const
	{
		int64 Total = 0;
		for (int32 KindIndex = 0; KindIndex < NumWeaponKinds; ++KindIndex)
		{
			Total += M_Stats[KindIndex].GetRounds(static_cast<EWeaponKind>(KindIndex));
		}
		return Total;
	}

	double FWeaponFireMeasure::GetNaiveBytesPerSecond(const double ElapsedSeconds) const
	{
		int64 Bytes = M_DamageEvents * DamageEventBytes + M_Deaths * DeathEventBytes;
		for (int32 KindIndex = 0; KindIndex < NumWeaponKinds; ++KindIndex)
		{
			Bytes += M_Stats[KindIndex].GetNaiveBytes(static_cast<EWeaponKind>(KindIndex));
		}
		return RTSFireMeasureWeaponsPrivate::PerSecond(Bytes, ElapsedSeconds);
	}

	double FWeaponFireMeasure::GetDesignBytesPerSecond(const double ElapsedSeconds, const int32 RuleIndex) const
	{
		int64 Bytes = M_DamageEvents * DamageEventBytes + M_Deaths * DeathEventBytes;
		for (int32 KindIndex = 0; KindIndex < NumWeaponKinds; ++KindIndex)
		{
			const EWeaponKind Kind = static_cast<EWeaponKind>(KindIndex);
			Bytes += M_Stats[KindIndex].GetReplayedBytes(Kind) + M_Stats[KindIndex].GetFiringStateBytes(Kind, RuleIndex);
		}
		return RTSFireMeasureWeaponsPrivate::PerSecond(Bytes, ElapsedSeconds);
	}
}

#endif // RTS_WITH_MAP_TESTS
