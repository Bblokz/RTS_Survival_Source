// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "Animation/AnimMontage.h"
#include "UObject/ObjectKey.h"

namespace RTSNetFightPose
{
	bool bTracing = false;
	double RenderTime = 0;
	constexpr uint32 StartMs = 89000;
	constexpr uint32 DrawFinishMs = 94000;

	struct FSample
	{
		uint32 Stamp = 0;
		uint8 Bytes[FRTSNetSoldierState::Capacity] = {};
		uint8 Size = 0;
	};

	struct FTrace
	{
		uint64 Key = 0;
		uint32 AppliedMs = 0;
		EWriter Pose = EWriter::Initial;
		EWriter Stance = EWriter::Initial;
		EWriter Activity = EWriter::Initial;
		EWriter Weapon = EWriter::Initial;
		EWriter Aim = EWriter::Initial;
		EWriter Gun = EWriter::Initial;
		const TCHAR* Decision = TEXT("None");
		double DecisionTime = 0;
		uint32 ObservedMs = 0;
		bool bMatched = false;
	};

	static TMap<FObjectKey, FTrace> Bodies;
	static TMap<FObjectKey, EWriter> Guns;
	static TMap<FRTSNetSourceKey, TArray<FSample>> Orders;

	void Reset()
	{
		Bodies.Reset();
		Guns.Reset();
		Orders.Reset();
		bTracing = true;
	}

	static const TCHAR* NameOf(const EWriter Writer)
	{
		static const TCHAR* const Names[] =
		{
			TEXT("Initial"),
			TEXT("EnterCover"),
			TEXT("Peek"),
			TEXT("ReturnCover"),
			TEXT("CancelCover"),
			TEXT("ExitFallback"),
			TEXT("StopAll"),
			TEXT("ExitComplete"),
			TEXT("ReturnFallback"),
			TEXT("ExitUnavailable"),
			TEXT("NetClear"),
			TEXT("IdleCrouch"),
			TEXT("WalkStand"),
			TEXT("NetStance"),
			TEXT("CrewStart"),
			TEXT("CrewTransition"),
			TEXT("CrewClear"),
			TEXT("CrewEnd"),
			TEXT("CrewLoopEnd"),
			TEXT("CrewReload"),
			TEXT("CrewReloadEnd"),
			TEXT("Reload"),
			TEXT("WeaponEnd"),
			TEXT("FireSingle"),
			TEXT("FireBurst"),
			TEXT("Throw"),
			TEXT("March"),
			TEXT("MarchEnd"),
			TEXT("Parachute"),
			TEXT("ParachuteEnd"),
			TEXT("Heal"),
			TEXT("Shovel"),
			TEXT("Weld"),
			TEXT("Aim"),
			TEXT("StopAim"),
			TEXT("Activity"),
			TEXT("Knock"),
			TEXT("Seat"),
			TEXT("Loop"),
			TEXT("Trigger"),
			TEXT("StopFire"),
			TEXT("BurstEnd"),
			TEXT("ReloadStop"),
			TEXT("ReloadDone"),
			TEXT("Rebuild"),
			TEXT("DeathHold")
		};
		static_assert(UE_ARRAY_COUNT(Names) == uint8(EWriter::DeathHold) + 1);
		return Names[uint8(Writer)];
	}

	void Weapon(const UObject* Source, const EWriter Writer)
	{
		Guns.Add(FObjectKey(Source), Writer);
	}

	void ReadWeapon(const ASquadUnit& Soldier, const UObject* Source)
	{
		Bodies.FindOrAdd(FObjectKey(&Soldier)).Gun = Source ? Guns.FindRef(FObjectKey(Source)) : EWriter::Initial;
	}

	void Write(const AActor* Owner, const EWriter Writer)
	{
		if (not Owner)
		{
			return;
		}
		auto& Trace = Bodies.FindOrAdd(FObjectKey(Owner));
		if (Writer <= EWriter::NetClear || Writer >= EWriter::Rebuild)
		{
			Trace.Pose = Writer;
			Trace.Stance = Writer;
		}
		else if (Writer <= EWriter::CrewTransition)
		{
			Trace.Stance = Writer;
		}
		else if (Writer == EWriter::Aim || Writer == EWriter::StopAim)
		{
			Trace.Aim = Writer;
			return;
		}
		if ((Writer >= EWriter::CrewReload && Writer <= EWriter::FireBurst) || Writer == EWriter::Loop)
		{
			Trace.Weapon = Writer;
		}
		else if (Writer >= EWriter::CrewStart)
		{
			Trace.Activity = Writer;
		}
	}

	// Retain the last batch before the window and every committed update through verification.
	void Sent(const FRTSNetEvent& Event, const uint32 Stamp)
	{
		if (Event.Type != ERTSNetEventType::SoldierState || not Event.Size || Event.Size > FRTSNetSoldierState::Capacity)
		{
			return;
		}
		auto& History = Orders.FindOrAdd(FRTSNetSourceKey{Event.Address.Key()});
		// ACK loss can leave the client on an earlier send of this same revision.
		if (Stamp < StartMs && not History.IsEmpty() && (History.Last().Size != Event.Size
			|| FMemory::Memcmp(History.Last().Bytes, Event.Body, Event.Size) != 0))
		{
			History.Reset();
		}
		auto& Entry = History.AddDefaulted_GetRef();
		Entry.Stamp = Stamp;
		Entry.Size = Event.Size;
		FMemory::Memcpy(Entry.Bytes, Event.Body, Event.Size);
	}

	uint32 LastChangeMs(const uint64 SoldierKey)
	{
		const auto* const History = Orders.Find(FRTSNetSourceKey{SoldierKey});
		if (not History || History->IsEmpty())
		{
			return 0;
		}
		const auto& Latest = History->Last();
		int32 First = History->Num() - 1;
		while (First > 0)
		{
			const auto& Prior = (*History)[First - 1];
			if (Prior.Size != Latest.Size || FMemory::Memcmp(Prior.Bytes, Latest.Bytes, Latest.Size) != 0)
			{
				break;
			}
			--First;
		}
		return (*History)[First].Stamp;
	}

	void DumpHistory()
	{
		for (const auto& Pair : Orders)
		{
			for (const auto& Entry : Pair.Value)
			{
				UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_SENT key=%llu stamp=%u combat=%s"),
					Pair.Key.Value, Entry.Stamp, *BytesToHex(Entry.Bytes, Entry.Size));
			}
		}
		Orders.Reset();
	}

	void Applied(const ASquadUnit& Soldier, const uint64 Key, const uint32 Stamp)
	{
		auto& Trace = Bodies.FindOrAdd(FObjectKey(&Soldier));
		Trace.Key = Key;
		Trace.AppliedMs = Stamp;
	}

	void Decide(const ASquadUnit& Soldier, const TCHAR* Decision)
	{
		auto& Trace = Bodies.FindOrAdd(FObjectKey(&Soldier));
		Trace.Decision = Decision;
		Trace.DecisionTime = RenderTime;
	}

	void Observe(const ASquadUnit& Soldier)
	{
		const double Time = RenderTime;
		if (Time * 1000 < StartMs || Time * 1000 > DrawFinishMs)
		{
			return;
		}
		const auto* const Existing = Bodies.Find(FObjectKey(&Soldier));
		if (not Existing || not Existing->Key)
		{
			return;
		}
		uint8 Live[FRTSNetSoldierState::Capacity];
		uint8 Order[FRTSNetSoldierState::Capacity];
		const int32 Size = Soldier.NetCopy_ReadCombatState(Live);
		const bool bMatch = Size > 0 && Size == Soldier.NetCopy_LastCombatState().Pack(Order)
			&& FMemory::Memcmp(Live, Order, Size) == 0;
		auto& Trace = Bodies.FindChecked(FObjectKey(&Soldier));
		if (Trace.ObservedMs == Trace.AppliedMs && Trace.bMatched == bMatch)
		{
			return;
		}
		Trace.ObservedMs = Trace.AppliedMs;
		Trace.bMatched = bMatch;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_DRAW key=%llu t=%.6f combat=%s matched=%d%s"),
			Trace.Key, Time, *BytesToHex(Live, Size), int32(bMatch), *Describe(Soldier));
	}

	FString Describe(const ASquadUnit& Soldier)
	{
		const auto& Trace = Bodies.FindOrAdd(FObjectKey(&Soldier));
		const auto* const Anim = Soldier.GetAnimBP_SquadUnit();
		const auto* const Clip = IsValid(Anim) ? Anim->GetCurrentActiveMontage() : nullptr;
		const auto* const Instance = Clip ? Anim->GetActiveInstanceForMontage(Clip) : nullptr;
		return FString::Printf(TEXT(" writer=%s stance_writer=%s activity_writer=%s weapon_writer=%s aim_writer=%s gun_writer=%s montage=%s pos=%.6f decision=%s decision_t=%.6f applied_ms=%u body=%u clip_id=%d"),
			NameOf(Trace.Pose), NameOf(Trace.Stance), NameOf(Trace.Activity), NameOf(Trace.Weapon), NameOf(Trace.Aim), NameOf(Trace.Gun),
			*GetNameSafe(Clip), Clip ? Anim->Montage_GetPosition(Clip) : 0.f, Trace.Decision, Trace.DecisionTime, Trace.AppliedMs, Soldier.GetUniqueID(),
			Instance ? Instance->GetInstanceID() : INDEX_NONE);
	}
}
#endif
