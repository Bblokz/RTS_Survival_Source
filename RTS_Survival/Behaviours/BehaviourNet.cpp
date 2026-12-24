// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Behaviours/BehaviourComp.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

namespace BehaviourNet
{
	constexpr int32 IdentityBytes = sizeof(uint64);
	// More than the panel has places for.
	constexpr int32 MaxEffects = 12;
	// Suppression and stress come and go; the panel does not need each change.
	constexpr float GatherSeconds = 0.5f;
	// A class may still load when its first effect is told.
	constexpr float RetrySeconds = 1.f;

	void ApplyEffects(AActor& Unit, uint16, const TConstArrayView<uint8> Bytes)
	{
		if (auto* const Behaviours = Unit.FindComponentByClass<UBehaviourComp>())
		{
			Behaviours->NetCopy_ShowEffects(Bytes);
		}
	}

	const bool Registered = []
	{
		FRTSNetFacetHandlers::Register(ERTSNetFacet::Effects, ApplyEffects);
		return true;
	}();

	UClass* FindClass(const UWorld* const World, const uint64 Id)
	{
		const auto* const Match = FRTSMatchStart::Find(World);
		const auto* const Channel = Match ? Match->Channel.Get() : nullptr;
		return Channel ? Channel->GetClientWorld().Feedback.FindBehaviour(Id) : nullptr;
	}
}

void UBehaviourComp::NetNoteEffects()
{
	UWorld* const World = GetWorld();
	if (not FRTSPlayerStates::NetworkWorlds || not World || World->bIsTearingDown
		|| not FRTSNetRole::GetIsNetworkedMatch(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	auto& Timers = World->GetTimerManager();
	if (not Timers.IsTimerActive(M_NetEffectsTimer))
	{
		Timers.SetTimer(M_NetEffectsTimer, this, &UBehaviourComp::NetSendEffects, BehaviourNet::GatherSeconds, false);
	}
}

void UBehaviourComp::NetSendEffects()
{
	const AActor* const Unit = GetOwner();
	const auto* const Match = FRTSMatchStart::Find(GetWorld());
	auto* const Channel = Match ? Match->Channel.Get() : nullptr;
	if (not IsValid(Unit) || Unit->IsActorBeingDestroyed())
	{
		return;
	}
	TArray<uint8> Told;
	for (const UBehaviour* const Behaviour : M_Behaviours)
	{
		// The client builds the effects of vehicle modules from the module states.
		if (not IsValid(Behaviour) || IsModuleOwnedBehaviour(Behaviour)
			|| Behaviour->GetUIData().BehaviourIcon == EBehaviourIcon::None)
		{
			continue;
		}
		const UClass* const Class = Behaviour->GetClass();
		const FString Path = Class->GetPathName();
		if (Channel && not Class->HasAnyClassFlags(CLASS_Native))
		{
			Channel->NoteClassInUse(Path);
		}
		const uint64 Id = FRTSFeedbackCatalog::Identity(Path);
		Told.Append(reinterpret_cast<const uint8*>(&Id), BehaviourNet::IdentityBytes);
		if (Told.Num() >= BehaviourNet::MaxEffects * BehaviourNet::IdentityBytes)
		{
			break;
		}
	}
	if (Told == M_NetEffects)
	{
		return;
	}
	M_NetEffects = MoveTemp(Told);
	FRTSNetEventNotes::NoteObjectState(*Unit, uint8(ERTSNetFacet::Effects), M_NetEffects);
}

void UBehaviourComp::NetCopy_ShowEffects(const TConstArrayView<uint8> Identities)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || Identities.Num() % BehaviourNet::IdentityBytes != 0
		|| Identities.Num() > BehaviourNet::MaxEffects * BehaviourNet::IdentityBytes)
	{
		return;
	}
	M_NetEffects = TArray<uint8>(Identities.GetData(), Identities.Num());
	NetCopy_RetryShown();
}

void UBehaviourComp::NetCopy_RetryShown()
{
	const bool bComplete = NetCopy_BuildShown();
	NotifyActionUIManagerOfBehaviourUpdate();
	UWorld* const World = GetWorld();
	if (not World)
	{
		return;
	}
	if (bComplete)
	{
		World->GetTimerManager().ClearTimer(M_NetEffectsTimer);
		return;
	}
	World->GetTimerManager().SetTimer(M_NetEffectsTimer, this, &UBehaviourComp::NetCopy_RetryShown,
	                                  BehaviourNet::RetrySeconds, false);
}

bool UBehaviourComp::NetCopy_BuildShown()
{
	TArray<TObjectPtr<UBehaviour>> Left = MoveTemp(M_NetShown);
	M_NetShown.Reset();
	bool bComplete = true;
	for (int32 At = 0; At < M_NetEffects.Num(); At += BehaviourNet::IdentityBytes)
	{
		uint64 Id = 0;
		FMemory::Memcpy(&Id, M_NetEffects.GetData() + At, BehaviourNet::IdentityBytes);
		UClass* const Class = BehaviourNet::FindClass(GetWorld(), Id);
		if (Class == nullptr)
		{
			bComplete = false;
			continue;
		}
		const int32 Kept = Left.IndexOfByPredicate([Class](const UBehaviour* const Shown)
		{
			return IsValid(Shown) && Shown->GetClass() == Class;
		});
		if (Kept != INDEX_NONE)
		{
			M_NetShown.Add(Left[Kept]);
			Left.RemoveAt(Kept);
			continue;
		}
		UBehaviour* const Shown = NewObject<UBehaviour>(this, Class);
		Shown->InitializeBehaviour(this);
		M_NetShown.Add(Shown);
		Shown->NetCopy_Shown(*GetOwner());
	}
	for (UBehaviour* const Gone : Left)
	{
		if (IsValid(Gone))
		{
			Gone->NetCopy_Hidden();
		}
	}
	return bComplete;
}

void UBehaviourComp::NetCopy_ClearShown()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_NetEffectsTimer);
	}
	for (UBehaviour* const Shown : M_NetShown)
	{
		if (IsValid(Shown))
		{
			Shown->NetCopy_Hidden();
		}
	}
	M_NetShown.Reset();
}

TArray<UBehaviour*> UBehaviourComp::GetShownBehaviours() const
{
	TArray<UBehaviour*> Shown = GetBehaviours();
	const int32 NumOwn = Shown.Num();
	for (UBehaviour* const StandIn : M_NetShown)
	{
		// The client starts some effects itself, such as the ones a unit is born with. Those count once.
		const bool bHasOwn = IsValid(StandIn) && MakeArrayView(Shown.GetData(), NumOwn).ContainsByPredicate(
			[StandIn](const UBehaviour* const Own)
			{
				return IsValid(Own) && Own->GetClass() == StandIn->GetClass();
			});
		if (IsValid(StandIn) && not bHasOwn)
		{
			Shown.Add(StandIn);
		}
	}
	return Shown;
}
