#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSSquadUnitOptimizer/RTSSquadUnitOptimizer.h"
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
		bool bHost = false;
		int32 Count = 0;

		struct FHealthRow
		{
			TWeakObjectPtr<const UHealthComponent> Health;
			uint64 Key = 0;
			float Sampled = 0.f;
		};
		TArray<FHealthRow> HealthRows;

		/** The guest samples up to a few frames later: a hit in between shows there first. Log what changed since. */
		static void LogLaterHealth(const TArray<FHealthRow>& Rows, const FString& Step)
		{
			for (const FHealthRow& Row : Rows)
			{
				const UHealthComponent* const Health = Row.Health.Get();
				const float Later = Health ? Health->GetCurrentHealth() : 0.f;
				if (not FMath::IsNearlyEqual(Later, Row.Sampled, 0.01f))
				{
					UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_HEALTH step=%s key=%llu hp=%.3f"), *Step, Row.Key, Later);
				}
			}
		}

		/**
		 * @param TickSeconds Host soldiers only: their movement interval; off-screen ones move in steps.
		 * @param RemoteView Host soldiers only: 1 if the guest's camera sees the soldier, else 0; -1 = not known.
		 */
		void Emit(AActor& Actor, const FRTSNetAddress Address, const TCHAR* Kind, const float TickSeconds = 0.f,
			const int32 RemoteView = INDEX_NONE)
		{
			const auto* Health = Actor.FindComponentByClass<UHealthComponent>();
			const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Actor);
			if (not Actor.IsUnitAlive() || Owner < Host || Owner > CoopEnemy::Soviet)
			{
				return;
			}
			// Spawned moments ago: the guest may not have heard of it yet. Without a shared number it is left out;
			// with one it is marked, so the comparison may miss it on the guest. Older units must match.
			constexpr float FreshSeconds = 2.f;
			const bool bFresh = bHost && Actor.GetGameTimeSinceCreation() < FreshSeconds;
			if (bFresh && not Address.Id)
			{
				return;
			}
			const FVector Position = Actor.GetActorLocation();
			FString Extra = TickSeconds > 0.f ? FString::Printf(TEXT(" tick=%.2f"), TickSeconds) : FString();
			Extra += bFresh ? TEXT(" fresh=1") : TEXT("");
			// The guest builds a soldier when it is first shown: a crew still in its wreck exists on the host only.
			Extra += bHost && Actor.IsHidden() ? TEXT(" hidden=1") : TEXT("");
			if (RemoteView != INDEX_NONE)
			{
				Extra += FString::Printf(TEXT(" remote=%d"), RemoteView);
			}
			if (bHost)
			{
				// Lets the comparison move the host row to the guest's sample time, a frame or two apart.
				const FVector Velocity = Actor.GetVelocity();
				Extra += FString::Printf(TEXT(" vx=%.1f vy=%.1f vz=%.1f"), Velocity.X, Velocity.Y, Velocity.Z);
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_UNIT step=%s key=%llu owner=%d kind=%s hp=%.3f x=%.2f y=%.2f z=%.2f%s"),
				*Step, Address.Id ? Address.Key() : 0ull, Owner, Kind,
				Health ? Health->GetCurrentHealth() : -1.f, Position.X, Position.Y, Position.Z, *Extra);
			++Count;
			if (bHost && Health && Address.Id)
			{
				HealthRows.Add({Health, Address.Key(), Health->GetCurrentHealth()});
			}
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
					const auto* Movement = Soldier->GetCharacterMovement();
					const auto* Optimizer = Soldier->FindComponentByClass<URTSSquadUnitOptimizer>();
					Emit(**Soldier, Frame.Stream.EventAddress(**Soldier), TEXT("s"),
						Movement ? Movement->GetComponentTickInterval() : 0.f,
						Optimizer ? int32(Optimizer->GetIsInRemoteView()) : INDEX_NONE);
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
	BerlinCheck::FSample Sample{Step, Frame.Context.Start.bHost};
	// At the release itself the soldiers have no shared number yet; that step compares the mission rows only.
	if (Step != TEXT("released"))
	{
		Sample.Read(Frame);
	}
	if (Sample.HealthRows.Num() > 0)
	{
		// Longer than the guest's sample delay (its next frame after the host's stamp plus the network delay).
		constexpr float LaterSeconds = 0.25f;
		FTimerHandle Handle;
		Frame.World.GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(
			[Rows = MoveTemp(Sample.HealthRows), Step] { BerlinCheck::FSample::LogLaterHealth(Rows, Step); }), LaterSeconds, false);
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

bool FBerlinRun::IsSnapshotDue(const FString& Step, const FString& TimeFile, const double Now)
{
	if (not bHost)
	{
		FString Value;
		if (SampleAt == 0 && IFileManager::Get().FileExists(*TimeFile) && FFileHelper::LoadFileToString(Value, *TimeFile))
		{
			SampleAt = FCString::Atod(*Value);
		}
		return SampleAt > 0 && Now >= SampleAt;
	}

	// The unanimous vote has a 500 ms lead. Capture before either viewer closes the film.
	constexpr double SettleSeconds = 0.35;
	constexpr double VoteSeconds = 0.10;
	// Squads of the last column are still being built on the guest when the host reports the arrival.
	constexpr double ArrivalSeconds = 3.0;
	if (SampleAt == 0)
	{
		const bool bWaitForSquads = Step == TEXT("arrival") || Step == TEXT("return");
		SampleAt = Now + (Step == TEXT("vote2") ? VoteSeconds : bWaitForSquads ? ArrivalSeconds : SettleSeconds);
		return false;
	}
	if (Now < SampleAt)
	{
		return false;
	}

	// A stalled host can skip the deadline while the guest continues drawing the previous forecast.
	// Publish only the stamp of the frame we actually capture, never the deadline.
	const FString Stamp = FString::Printf(TEXT("%.6f"), Now);
	if (not FFileHelper::SaveStringToFile(Stamp, *TimeFile))
	{
		Check(TEXT("sample_file"), false);
		return false;
	}
	return true;
}

// Only rendezvous times cross the filesystem. Each peer reads its own actors and committed journal.
void FBerlinRun::Synchronize(const FBerlinFrame& Frame)
{
	const FString Step = Steps[Index];
	const FString Prefix = Directory / Step;
	const FString ReadyFile = Prefix + TEXT(".ready");
	const FString DoneFile = Prefix + TEXT(".done");
	auto& Files = IFileManager::Get();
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
	if (SampleAt >= 0)
	{
		if (not IsSnapshotDue(Step, Prefix + TEXT(".time"), Now))
		{
			return;
		}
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
