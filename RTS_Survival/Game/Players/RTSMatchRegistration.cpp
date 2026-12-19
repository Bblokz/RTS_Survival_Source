#include "RTSPlayerStatesSubsystem.h"
#include "Engine/Engine.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "Engine/World.h"
#include "Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Player/CPPController.h"

namespace RTSMatchRegistration
{
	FRTSMatchRegistration Registration;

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
	const auto* const Table = World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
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
	Slots.Binding(FRTSMatchSlots::Soviet)->Bind(Generation);
	if (not bHost)
	{
		// The guest has no local endpoint for the host.
		Slots.Binding(FRTSMatchSlots::Host)->Bind(Generation);
	}
	M_Match = MakeUnique<FRTSMatchSlots>(MoveTemp(Slots));
	M_Token = Registration.Claim();
	FRTSPlayers::InstallMatchRoles(FRTSMatchSlots::Roles);
	M_PhysicsCreated = UActorComponent::GlobalCreatePhysicsDelegate.AddStatic(&FRTS_TeamColor::RefreshMatchPrimitive);
	M_RenderDirty = UActorComponent::MarkRenderStateDirtyEvent.AddLambda([](UActorComponent& Component)
	{
		FRTS_TeamColor::RefreshMatchPrimitive(&Component);
	});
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
	for (int32 Owner = FRTSMatchSlots::Host; Owner <= FRTSMatchSlots::Soviet; ++Owner)
	{
		const bool bNeedsEndpoint = Owner != FRTSMatchSlots::Soviet
			&& (M_Match->Viewer() == FRTSMatchSlots::Host || Owner == M_Match->Viewer());
		if (M_Match->Binding(Owner)->State != ERTSSeatState::Bound || (bNeedsEndpoint && not M_Endpoints[Owner].Get()))
		{
			return false;
		}
	}
	for (int32 Owner = FRTSMatchSlots::Host; Owner <= FRTSMatchSlots::Soviet; ++Owner)
	{
		M_Match->Binding(Owner)->Activate();
	}
	return true;
}

void URTSPlayerStatesSubsystem::ReleaseMatch(const uint64 Token)
{
	if (Token != M_Token || not RTSMatchRegistration::Registration.Release(Token))
	{
		return;
	}
	for (int32 Owner = FRTSMatchSlots::Host; Owner <= FRTSMatchSlots::Soviet; ++Owner)
	{
		M_Match->Binding(Owner)->State = ERTSSeatState::Released;
		M_ControllerOfPlayer[Owner].Reset();
		M_Endpoints[Owner].Reset();
	}
	UActorComponent::GlobalCreatePhysicsDelegate.Remove(M_PhysicsCreated);
	UActorComponent::MarkRenderStateDirtyEvent.Remove(M_RenderDirty);
	GetWorld()->RemoveOnActorSpawnedHandler(M_ChildSpawn);
	M_Match.Reset();
	M_Token = 0;
	FRTSPlayers::ClearMatchRoles();
}

void URTSPlayerStatesSubsystem::Deinitialize()
{
	ReleaseMatch(M_Token);
	Super::Deinitialize();
}
