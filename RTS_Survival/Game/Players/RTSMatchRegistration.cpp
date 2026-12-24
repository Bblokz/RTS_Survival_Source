#include "RTSPlayerStatesSubsystem.h"
#include "RTSPlayerStates.h"
#include "Engine/Engine.h"
#include "Components/MeshComponent.h"
#include "Containers/Deque.h"
#include "UObject/UObjectArray.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "ProfilingDebugging/ScopedTimers.h"
namespace RTSMatchPaint
{
	extern double Seconds;
}
#endif
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "Engine/World.h"
#include "Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Player/CPPController.h"

namespace RTSMatchRegistration
{
	FRTSMatchRegistration Registration;

	/** @brief Defer new mesh work until construction and component attachment have finished. */
	class FNewMeshes final : public FUObjectArray::FUObjectCreateListener
	{
	public:
		void Start(UWorld& World)
		{
			M_World = &World;
			M_MeshClass = UMeshComponent::StaticClass();
			M_Tick = FWorldDelegates::OnWorldPostActorTick.AddRaw(this, &FNewMeshes::Drain);
			GUObjectArray.AddUObjectCreateListener(this);
		}

		void Stop()
		{
			if (M_Tick.IsValid())
			{
				GUObjectArray.RemoveUObjectCreateListener(this);
				FWorldDelegates::OnWorldPostActorTick.Remove(M_Tick);
				M_Tick.Reset();
			}
			M_Pending.Reset();
			M_ByIndex.Reset();
			M_Head = 0;
			M_World.Reset();
		}

		void OnUObjectArrayShutdown() override
		{
			Stop();
		}

		void NotifyUObjectCreated(const UObjectBase* Object, const int32 Index) override
		{
			// Only the base fields exist here. Never call component methods from this notification.
			if (IsInGameThread() && Object->GetClass() && Object->GetClass()->IsChildOf(M_MeshClass.Get()))
			{
				Queue(Index, nullptr);
			}
		}

		void Queue(const int32 Index, const FVector4* Value)
		{
			const int32 Serial = GUObjectArray.AllocateSerialNumber(Index);
			auto& Slot = M_ByIndex.FindOrAdd(Index, INDEX_NONE);
			if (Slot < M_Head || M_Pending[Slot - M_Head].Serial != Serial)
			{
				Slot = M_Head + M_Pending.Num();
				M_Pending.PushLast(FMeshKey{Index, Serial, {}});
			}
			if (Value)
			{
				M_Pending[Slot - M_Head].Paint = *Value;
			}
		}

		bool Pending(const int32 Index) const
		{
			return M_ByIndex.Contains(Index);
		}

	private:
		TWeakObjectPtr<UWorld> M_World;
		TWeakObjectPtr<UClass> M_MeshClass;
		FDelegateHandle M_Tick;
		struct FMeshKey
		{
			int32 Index;
			int32 Serial;
			TOptional<FVector4> Paint;
		};
		TMap<int32, int32> M_ByIndex;
		TDeque<FMeshKey> M_Pending;
		int32 M_Head = 0;

		void Drain(UWorld* World, ELevelTick, float)
		{
			if (M_Pending.IsEmpty() || M_World.Get() != World)
			{
				return;
			}
#if RTS_WITH_MAP_TESTS
			FScopedDurationTimer PaintTime(RTSMatchPaint::Seconds);
#endif
			constexpr int32 MaxMeshes = 4;
			constexpr double SliceSeconds = 0.000009;
			const double Deadline = FPlatformTime::Seconds() + SliceSeconds;
			const int32 End = M_Head + FMath::Min(int32(M_Pending.Num()), MaxMeshes);
			bool bResolvedOwner = false;
			while (M_Head < End && FPlatformTime::Seconds() < Deadline)
			{
				const FMeshKey Key = M_Pending.First();
				M_Pending.PopFirst();
				++M_Head;
				if (M_ByIndex.FindRef(Key.Index) == M_Head - 1)
				{
					M_ByIndex.Remove(Key.Index);
				}
				const auto* const Entry = GUObjectArray.IndexToObject(Key.Index, false);
				if (not Entry || Entry->GetSerialNumber() != Key.Serial)
				{
					continue;
				}
				auto* const Mesh = Cast<UMeshComponent>(static_cast<UObject*>(Entry->Object));
				if (IsValid(Mesh) && Mesh->GetWorld() == World)
				{
					FRTS_TeamColor::RefreshMatchPrimitive(Mesh, Key.Paint);
					bResolvedOwner = not Key.Paint.IsSet();
				}
				if (bResolvedOwner)
				{
					break;
				}
			}
			if (M_Pending.IsEmpty())
			{
				M_Pending.Reset();
				M_Head = 0;
			}
		}
	};

	FNewMeshes Meshes;

	bool AwaitingPaint(const UMeshComponent& Mesh)
	{
		return Meshes.Pending(GUObjectArray.ObjectToIndex(&Mesh));
	}

	void QueuePaint(UMeshComponent& Mesh, const FVector4& Value)
	{
		const int32 Index = GUObjectArray.ObjectToIndex(&Mesh);
		if (not Meshes.Pending(Index))
		{
			// Only a new mesh has to wait for its construction. A captured flag would stay uncoloured for seconds in the queue.
			FRTS_TeamColor::RefreshMatchPrimitive(&Mesh, Value);
			return;
		}
		Meshes.Queue(Index, &Value);
	}

	bool HasOtherGame(const UWorld* World)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			const UWorld* const Other = Context.World();
			if (Other != World && IsValid(Other) && Other->IsGameWorld() && not Other->bIsTearingDown)
			{
				return true;
			}
		}
		return false;
	}
}

FRTSMatchSlots* URTSPlayerStatesSubsystem::Match(const UWorld* World)
{
	const auto* const Table = RTSMatchRegistration::Registration.Live && World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
	return Table && Table->OwnsMatch(RTSMatchRegistration::Registration.Live) ? Table->M_Match.Get() : nullptr;
}

uint64 URTSPlayerStatesSubsystem::InstallMatch(FRTSMatchSlots&& Slots, const uint32 Generation)
{
	using namespace RTSMatchRegistration;
	UWorld* const World = GetWorld();
	const bool bHost = Slots.Viewer() == FRTSMatchSlots::Host;
	if (Registration.Live || not Generation || not Slots.Viewer() || not IsValid(World) || not GEngine
		|| World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client) || HasOtherGame(World))
	{
		return 0;
	}
	if (bHost)
	{
		// The grid already includes P1. Register P2 before its known-human guard starts matching P2.
		auto* const Grid = World->GetSubsystem<URTSHostVisibilitySubsystem>();
		if (not Grid)
		{
			return 0;
		}
		Grid->SetIsHumanPlayer(FRTSMatchSlots::Guest, true);
		if (Grid->GetHumanPlayersMask() != FRTSMatchSlots::Roles.Human)
		{
			return 0;
		}
	}
	for (int32 Player = FRTSMatchSlots::Soviet; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (FRTSSeatBinding* const Binding = Slots.Binding(Player))
		{
			Binding->Bind(Generation);
		}
	}
	if (not bHost)
	{
		// The guest has no local endpoint for the host.
		Slots.Binding(FRTSMatchSlots::Host)->Bind(Generation);
	}
	M_Match = MakeUnique<FRTSMatchSlots>(MoveTemp(Slots));
	M_Token = Registration.Claim();
	FRTSPlayers::InstallMatchRoles(M_Match->Sides().GetRoles(), M_Match->Sides());
	Meshes.Start(*World);
	M_ChildSpawn = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateStatic(&FRTS_TeamColor::RefreshMatchChild));
	return M_Token;
}

bool URTSPlayerStatesSubsystem::Admit(const int32 Player, APlayerController& Controller, const uint32 Generation)
{
	if (not M_Match || not FRTSPlayers::IsHumanPlayer(Player, FRTSMatchSlots::Roles)
		|| not IsValid(&Controller) || Controller.GetWorld() != GetWorld()
		|| Controller.IsLocalController() != (Player == M_Match->Viewer())
		|| (M_Match->Viewer() == FRTSMatchSlots::Guest && Player != FRTSMatchSlots::Guest)
		|| M_Endpoints[Player == FRTSMatchSlots::Host ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host].Get() == &Controller
		|| not M_Match->Binding(Player)->Bind(Generation))
	{
		return false;
	}
	M_Endpoints[Player] = &Controller;
	if (auto* const Gameplay = Cast<ACPPController>(&Controller))
	{
		return RegisterPlayerController(Player, Gameplay);
	}
	return true;
}

void URTSPlayerStatesSubsystem::Depart(const AController& Exiting)
{
	if (not M_Match)
	{
		return;
	}
	for (int32 Player = FRTSMatchSlots::Host; Player <= FRTSMatchSlots::Guest; ++Player)
	{
		if (M_Endpoints[Player].Get() != &Exiting)
		{
			continue;
		}
		auto* const Binding = M_Match->Binding(Player);
		Binding->Suspend(Binding->Generation);
		M_ControllerOfPlayer[Player].Reset();
		M_Endpoints[Player].Reset();
	}
}

bool URTSPlayerStatesSubsystem::ActivateMatch()
{
	if (not M_Match || not M_Match->Agreed())
	{
		return false;
	}
	for (int32 Owner = FRTSMatchSlots::Host; Owner <= RTSPlayers::MaxPlayers; ++Owner)
	{
		if (not M_Match->Find(Owner))
		{
			continue;
		}
		const bool bNeedsEndpoint = Owner <= FRTSMatchSlots::Guest
			&& (M_Match->Viewer() == FRTSMatchSlots::Host || Owner == M_Match->Viewer());
		if (M_Match->Binding(Owner)->State != ERTSSeatState::Bound || (bNeedsEndpoint && not M_Endpoints[Owner].Get()))
		{
			return false;
		}
	}
	for (int32 Owner = FRTSMatchSlots::Host; Owner <= RTSPlayers::MaxPlayers; ++Owner)
	{
		if (FRTSSeatBinding* const Binding = M_Match->Binding(Owner))
		{
			Binding->Activate();
		}
	}
	return true;
}

void URTSPlayerStatesSubsystem::ReleaseMatch(const uint64 Token)
{
	if (Token != M_Token || not RTSMatchRegistration::Registration.Release(Token))
	{
		return;
	}
	for (int32 Owner = FRTSMatchSlots::Host; Owner <= RTSPlayers::MaxPlayers; ++Owner)
	{
		if (FRTSSeatBinding* const Binding = M_Match->Binding(Owner))
		{
			Binding->State = ERTSSeatState::Released;
		}
		M_ControllerOfPlayer[Owner].Reset();
		M_Endpoints[Owner].Reset();
	}
	RTSMatchRegistration::Meshes.Stop();
	GetWorld()->RemoveOnActorSpawnedHandler(M_ChildSpawn);
	M_Match.Reset();
	M_Token = 0;
	FRTSPlayers::ClearMatchRoles();
}

void URTSPlayerStatesSubsystem::EnableNetworkChecks()
{
	// A game instance can outlive multiple worlds, including an unmarked driver followed by solo travel.
	if (not bM_CountedWorld)
	{
		bM_CountedWorld = true;
		++FRTSPlayerStates::NetworkWorlds;
	}
}

void URTSPlayerStatesSubsystem::Deinitialize()
{
	ReleaseMatch(M_Token);
	if (bM_CountedWorld)
	{
		--FRTSPlayerStates::NetworkWorlds;
		bM_CountedWorld = false;
	}
	Super::Deinitialize();
}
