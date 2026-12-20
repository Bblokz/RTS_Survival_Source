#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"

double FBerlinFrame::Time() const
{
	return Context.Start.bHost ? Stream.GetFrameHostSeconds() : Stream.GetClientUnits().GetRenderHostSeconds();
}

namespace BerlinCheck
{
	struct FSample
	{
		const FString& Step;
		int32 Count = 0;

		void Emit(AActor& Actor, const FRTSNetAddress Address, const TCHAR* Kind)
		{
			const auto* Health = Actor.FindComponentByClass<UHealthComponent>();
			const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Actor);
			if (not Actor.IsUnitAlive() || Owner < Host || Owner > CoopEnemy::Soviet)
			{
				return;
			}
			const FVector Position = Actor.GetActorLocation();
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_UNIT step=%s key=%llu owner=%d kind=%s hp=%.3f x=%.2f y=%.2f z=%.2f"),
				*Step, Address.Id ? Address.Key() : 0ull, Owner, Kind,
				Health ? Health->GetCurrentHealth() : -1.f, Position.X, Position.Y, Position.Z);
			++Count;
		}

		void Buildings(const FBerlinFrame& Frame)
		{
			TMap<FObjectKey, uint32> Runtime;
			if (not Frame.Context.Start.bHost)
			{
				Frame.Stream.GetClientWorld().GetRuntimeActors().ForEachCopy(
					[&Runtime](const AActor& Actor, const uint32 Id, ERTSNetRuntimeActorKind, const FRTSNetRuntimeActorState&)
					{
						Runtime.Add(FObjectKey(&Actor), Id);
					});
			}
			for (TActorIterator<ABuildingExpansion> Building(&Frame.World); Building; ++Building)
			{
				const uint32 Id = Runtime.FindRef(FObjectKey(*Building));
				const FRTSNetAddress Local = Id ? FRTSNetAddress{Id, ERTSNetAddressKind::Runtime}
					: FRTSNetAddress{FRTSNetMapIds::Find(**Building), ERTSNetAddressKind::Map};
				Emit(**Building, Frame.Context.Start.bHost ? Frame.Stream.OrderAddress(**Building) : Local, TEXT("b"));
			}
		}

		void Read(const FBerlinFrame& Frame)
		{
			for (TActorIterator<APawn> Pawn(&Frame.World); Pawn; ++Pawn)
			{
				if (FRTSNetHostPawnRegistry::GetIsUnitPawn(**Pawn))
				{
					Emit(**Pawn, {RTSNetSmoke::GetNetIdOfActor(Frame.World, **Pawn), ERTSNetAddressKind::Pawn}, TEXT("v"));
				}
			}
			Buildings(Frame);
			if (Frame.Context.Start.bHost)
			{
				for (TActorIterator<ASquadUnit> Soldier(&Frame.World); Soldier; ++Soldier)
				{
					Emit(**Soldier, Frame.Stream.EventAddress(**Soldier), TEXT("s"));
				}
				return;
			}
			const auto& Table = Frame.Stream.GetClientSquads().GetTable();
			for (int32 Slot = 0; Slot < Table.Num(); ++Slot)
			{
				const auto& Row = Table.GetSoldier(Slot);
				if (auto* Puppet = Cast<AActor>(Row.Puppet.Get()))
				{
					Emit(*Puppet, {Row.SlotId.ToUnitId().Value, ERTSNetAddressKind::Soldier}, TEXT("s"));
				}
			}
		}
	};
}

void FBerlinRun::Snapshot(const FBerlinFrame& Frame, const FString& Step) const
{
	BerlinCheck::FSample Sample{Step};
	// At the release itself the soldiers have no shared number yet; that step compares the mission rows only.
	if (Step != TEXT("released"))
	{
		Sample.Read(Frame);
	}
	FCoopRows Objectives;
	for (const auto& Entry : Frame.Reader.Rows())
	{
		if (Entry.Value.Kind == ECoopRow::Stage || Entry.Value.Kind == ECoopRow::Objective)
		{
			Objectives.Add(Entry.Key, Entry.Value);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_STATE step=%s t=%.6f units=%d revision=%u digest=%u rows=%d objectives=%u plates=%d patrol=%u"),
		*Step, Frame.Time(), Sample.Count, Frame.Reader.Revision(), FCoopMissionCodec::Digest(Frame.Reader.Rows()),
		Frame.Reader.Rows().Num(), FCoopMissionCodec::Digest(Objectives), Objectives.Num(),
		Frame.Progress(EBerlinStage::StayUndetected));
}

void FBerlinRun::Advance()
{
	SampleAt = 0;
	Waiting = FPlatformTime::Seconds();
	if (++Index == Steps.Num())
	{
		End(true);
	}
}

// Only rendezvous times cross the filesystem. Each peer reads its own actors and committed journal.
void FBerlinRun::Synchronize(const FBerlinFrame& Frame)
{
	const FString Step = Steps[Index];
	const FString Prefix = Directory / Step;
	const FString ReadyFile = Prefix + TEXT(".ready");
	const FString TimeFile = Prefix + TEXT(".time");
	const FString DoneFile = Prefix + TEXT(".done");
	auto& Files = IFileManager::Get();
	// The unanimous vote has a 500 ms lead. Capture before either viewer closes the film.
	constexpr double SettleSeconds = 0.35;
	constexpr double VoteSeconds = 0.10;
	// Squads of the last column are still being built on the guest when the host reports the arrival.
	constexpr double ArrivalSeconds = 3.0;
	const double Now = Frame.Time();
	if (Now <= 0)
	{
		return;
	}
	if (not Files.FileExists(*ReadyFile))
	{
		if (not bHost && not FFileHelper::SaveStringToFile(TEXT("ready"), *ReadyFile))
		{
			Check(TEXT("ready_file"), false);
		}
		return;
	}
	if (not SampleAt)
	{
		if (bHost)
		{
			SampleAt = Now + (Step == TEXT("vote2") ? VoteSeconds : Step == TEXT("arrival") || Step == TEXT("return") ? ArrivalSeconds : SettleSeconds);
			const FString Stamp = FString::Printf(TEXT("%.6f"), SampleAt);
			if (not FFileHelper::SaveStringToFile(Stamp, *TimeFile))
			{
				Check(TEXT("sample_file"), false);
			}
			return;
		}
		FString Value;
		if (Files.FileExists(*TimeFile) && FFileHelper::LoadFileToString(Value, *TimeFile))
		{
			SampleAt = FCString::Atod(*Value);
		}
		return;
	}
	if (Now < SampleAt)
	{
		return;
	}
	if (SampleAt > 0)
	{
		Snapshot(Frame, Step);
		SampleAt = -1;
	}
	if (not bHost && not FFileHelper::SaveStringToFile(TEXT("done"), *DoneFile))
	{
		Check(TEXT("done_file"), false);
		return;
	}
	if (Files.FileExists(*DoneFile))
	{
		Advance();
	}
}
#endif
