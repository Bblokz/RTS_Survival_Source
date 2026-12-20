#include "RTSTextPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionWire.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/ApplyBehaviourAbilityComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "UObject/UObjectIterator.h"

namespace RTSTextProbe
{
	constexpr float Interval = 10.f;

	URTSTextPlayCheck* Find(UWorld* World)
	{
		return World ? World->GetSubsystem<URTSTextPlayCheck>() : nullptr;
	}

	uint64 Provider(const FRTSNetEvent& Event)
	{
		FRTSNetEventBytes Reader(Event.Body, Event.Size);
		return Reader.Take(sizeof(uint64));
	}

	bool Candidate(AActor* Unit, const int32 Seat)
	{
		return IsValid(Unit) && not Unit->IsHidden() && not Unit->IsActorBeingDestroyed()
			&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == Seat
			&& FRTSNetFeedback::Allowed(Unit) == (Seat != FRTSPlayers::EnemySeat());
	}

	bool Available(AActor& Unit, TSubclassOf<UBehaviour> BehaviourClass)
	{
		const auto* Defaults = BehaviourClass.GetDefaultObject();
		const auto* Component = Unit.FindComponentByClass<UBehaviourComp>();
		return Defaults && Component && not Component->GetBehaviourByClass(BehaviourClass)
			&& (Defaults->GetAnimatedTextSettings().TextSettings.bUseText
				|| Defaults->GetAnimatedIconSettings().IconSettings.bUseIcons);
	}
}

bool URTSTextPlayCheck::IsRequested()
{
	static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlayCheck"));
	return bRequested;
}

void URTSTextPlayCheck::HostDisplay(AActor* Subject, const UClass& Provider, const bool bShown, const bool bQueued)
{
	auto* Check = RTSTextProbe::Find(Subject->GetWorld());
	if (not Check)
	{
		return;
	}
	const uint64 Key = FRTSFeedbackCatalog::Identity(Provider.GetPathName());
	auto& Counts = Check->M_Counts.FindOrAdd(Key);
	const bool bVisible = FRTSNetFeedback::Allowed(Subject);
	Counts.Name = Provider.GetFName();
	Counts.HostShown += int32(bShown);
	Counts.Blocked += int32(not bVisible && not bQueued);
	Counts.Errors += int32(not bShown || (not bVisible && bQueued));
	if (Check->M_ProbeSeat == INDEX_NONE || FRTSPlayers::GetOwningPlayerOfActor(Subject) != Check->M_ProbeSeat)
	{
		return;
	}
	if (Check->M_ProbeSeat == FRTSPlayers::EnemySeat())
	{
		Check->M_HiddenBlocked += int32(not bVisible && not bQueued);
		return;
	}
	Check->M_Probes.Add(Subject, Key);
}

void URTSTextPlayCheck::Sent(const FRTSNetEvent& Event)
{
	auto* Unit = Event.FeedbackSubject.Get();
	auto* Check = Unit ? RTSTextProbe::Find(Unit->GetWorld()) : nullptr;
	if (not Check)
	{
		return;
	}
	const uint64 Key = RTSTextProbe::Provider(Event);
	auto& Counts = Check->M_Counts.FindOrAdd(Key);
	++Counts.Sent;
	if (Check->M_Probes.FindRef(Unit) == Key)
	{
		Check->M_Probes.Remove(Unit);
		const int32 Seat = FRTSPlayers::GetOwningPlayerOfActor(Unit);
		Check->M_HostSent += int32(Seat == RTSVision::Host);
		Check->M_GuestSent += int32(Seat == RTSVision::Guest);
	}
	Counts.Errors += int32(not FRTSNetFeedback::Allowed(Unit));
}

void URTSTextPlayCheck::Received(UWorld* World, const FRTSNetEvent& Event)
{
	if (auto* Check = RTSTextProbe::Find(World))
	{
		const uint64 Key = RTSTextProbe::Provider(Event);
		++Check->M_Counts.FindOrAdd(Key).Received;
		Check->M_Expected.Add(FExpected{Key, Event.Address.Key(), Event.StampMs});
	}
}

void URTSTextPlayCheck::Excused(UWorld* World, const FRTSNetEvent& Event)
{
	auto* Check = RTSTextProbe::Find(World);
	if (not Check)
	{
		return;
	}
	const uint64 Key = RTSTextProbe::Provider(Event);
	const int32 Index = Check->M_Expected.IndexOfByPredicate([Key, &Event](const FExpected& Item)
	{
		return Item.ClassId == Key && Item.Address == Event.Address.Key() && Item.Stamp == Event.StampMs;
	});
	if (Index != INDEX_NONE)
	{
		Check->M_Expected.RemoveAtSwap(Index);
		++Check->M_Counts.FindOrAdd(Key).Excused;
	}
}

void URTSTextPlayCheck::Shown(const FRTSNetEventPlayArgs& Args, const bool bShown)
{
	auto* Check = RTSTextProbe::Find(Args.World);
	if (not Check)
	{
		return;
	}
	const uint64 Key = RTSTextProbe::Provider(*Args.Event);
	const int32 Index = Check->M_Expected.IndexOfByPredicate([Key, &Args](const FExpected& Item)
	{
		return Item.ClassId == Key && Item.Address == Args.Event->Address.Key() && Item.Stamp == Args.Event->StampMs;
	});
	auto& Counts = Check->M_Counts.FindOrAdd(Key);
	if (Index == INDEX_NONE || not bShown || Args.Resolve(Args.Event->Address) != Args.Target)
	{
		++Counts.Errors;
		return;
	}
	if (const auto* Defaults = Args.Channel->GetClientWorld().Feedback.Resolve(*Args.Event))
	{
		Counts.Name = Defaults->GetClass()->GetFName();
	}
	Check->M_Expected.RemoveAtSwap(Index);
	++Counts.GuestShown;
}

bool URTSTextPlayCheck::ActivateEquipped(const int32 Seat, const bool bAdrenalineOnly)
{
	for (TObjectIterator<UApplyBehaviourAbilityComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || not It->IsRegistered())
		{
			continue;
		}
		auto* Unit = It->GetOwner();
		const auto Type = It->GetBehaviourAbilityType();
		if ((Type == EBehaviourAbilityType::AdrenalineShot) != bAdrenalineOnly
			|| not RTSTextProbe::Candidate(Unit, Seat)
			|| not RTSTextProbe::Available(*Unit, It->BehaviourAbilitySettings.BehaviourApplied))
		{
			continue;
		}
		auto* Commands = Cast<ICommands>(Unit);
		if (Commands && Commands->ActivateBehaviourAbility(Type, true) == ECommandQueueError::NoError)
		{
			return true;
		}
	}
	return false;
}

bool URTSTextPlayCheck::TryTemporaryCard(AActor& Unit, UClass& Loaded)
{
	constexpr auto Type = EBehaviourAbilityType::AdrenalineShot;
	auto* Commands = Cast<ICommands>(&Unit);
	auto* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
	FUnitAbilityEntry Existing;
	if (not IsValid(Data) || FAbilityHelpers::GetBehaviourAbilityCompOfType(Type, &Unit)
		|| FAbilityHelpers::GetHasBehaviourAbility(Data->GetAbilities(), Type, Existing))
	{
		return false;
	}
	// The command decoder locates owned components. Do not register this one,
	// which would also schedule a second, permanent card on the next tick.
	auto* Ability = NewObject<UApplyBehaviourAbilityComponent>(&Unit, NAME_None, RF_Transient);
	Ability->BehaviourAbilitySettings.BehaviourAbility = Type;
	Ability->BehaviourAbilitySettings.BehaviourApplied = &Loaded;
	Ability->BehaviourAbilitySettings.Cooldown = 0;
	Ability->RefreshOwnerReferences();
	const FUnitAbilityEntry Entry = Ability->MakeAbilityEntry();
	bool bActivated = false;
	if (Data->AddAbility(Entry, INDEX_NONE))
	{
		bActivated = Commands->ActivateBehaviourAbility(Type, true) == ECommandQueueError::NoError;
		if (IsValid(Data) && not Data->RemoveAbility(Entry.AbilityId, Entry.CustomType))
		{
			++M_CardErrors;
		}
	}
	Ability->DestroyComponent();
	return bActivated;
}

bool URTSTextPlayCheck::ActivateFixture(const int32 Seat)
{
	// The play fixture can have no equipped Panzer 38. Use the same execution path
	// without registering a permanent card or replacing any of the player's abilities.
	auto* Loaded = M_Adrenaline.IsValid() ? Cast<UClass>(M_Adrenaline->GetLoadedAsset()) : nullptr;
	if (not Loaded || not Loaded->IsChildOf(UBehaviour::StaticClass()))
	{
		return false;
	}
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		if (not RTSTextProbe::Candidate(*It, Seat) || not RTSTextProbe::Available(**It, Loaded))
		{
			continue;
		}
		if (TryTemporaryCard(**It, *Loaded))
		{
			++M_FixtureUses;
			return true;
		}
	}
	return false;
}

bool URTSTextPlayCheck::Activate(const int32 Seat)
{
	TGuardValue<int32> Scope(M_ProbeSeat, Seat);
	return ActivateEquipped(Seat, true) || ActivateEquipped(Seat, false) || ActivateFixture(Seat);
}

void URTSTextPlayCheck::Report(const bool bHost) const
{
	bool bGood = M_CardErrors == 0;
	int32 Delivered = 0;
	for (const auto& Pair : M_Counts)
	{
		const auto& Counts = Pair.Value;
		const bool bOk = Counts.Errors == 0 && Counts.Received == Counts.GuestShown + Counts.Excused && Counts.Sent <= Counts.HostShown;
		bGood &= bOk;
		Delivered += bHost ? Counts.Sent : Counts.GuestShown;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK TEXTS side=%s class=%llu name=%s host_shown=%d sent=%d received=%d guest_shown=%d excused=%d blocked=%d errors=%d result=%s"),
			bHost ? TEXT("host") : TEXT("guest"), Pair.Key, *Counts.Name.ToString(), Counts.HostShown, Counts.Sent, Counts.Received,
			Counts.GuestShown, Counts.Excused, Counts.Blocked, Counts.Errors, bOk ? TEXT("PASS") : TEXT("FAIL"));
	}
	const bool bExercised = M_HostSent > 0 && M_GuestSent > 0 && M_HiddenBlocked > 0;
	bGood &= Delivered > 0 && (not bHost || bExercised);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE PLAYCHECK TEXTS side=%s host_uses=%d guest_uses=%d hidden_uses=%d temporary=%d card_errors=%d host_sent=%d guest_sent=%d hidden_blocked=%d delivered=%d pending=%d result=%s"),
		bHost ? TEXT("host") : TEXT("guest"), M_HostUses, M_GuestUses, M_HiddenUses, M_FixtureUses, M_CardErrors,
		M_HostSent, M_GuestSent, M_HiddenBlocked, Delivered, M_Expected.Num(), bGood ? TEXT("PASS") : TEXT("FAIL"));
}
#endif

bool URTSTextPlayCheck::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const auto* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlayCheck"))
		&& Super::ShouldCreateSubsystem(Outer);
#else
	return false;
#endif
}

TStatId URTSTextPlayCheck::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSTextPlayCheck, STATGROUP_Tickables);
}

void URTSTextPlayCheck::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const auto* Match = FRTSMatchStart::Find(GetWorld());
	if (not Match || not Match->bReleased || FRTSStartGate::Held(GetWorld()))
	{
		return;
	}
	if (Match->bHost && not M_Adrenaline.IsValid())
	{
		const FSoftObjectPath Path(TEXT("/Game/RTS_Survival/Blueprints/Behaviours/WeaponAndVFX/Beh_WeaponVFX_Pz38AdrenalineShot.Beh_WeaponVFX_Pz38AdrenalineShot_C"));
		M_Adrenaline = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path);
	}
	const float Previous = M_Elapsed;
	M_Elapsed += DeltaTime;
	constexpr float ExerciseAt = 6.f;
	if (Match->bHost && M_Elapsed >= ExerciseAt && Previous < ExerciseAt)
	{
		M_Probes.Reset();
		M_HostUses += int32(Activate(RTSVision::Host));
		M_GuestUses += int32(Activate(RTSVision::Guest));
		M_HiddenUses += int32(Activate(FRTSPlayers::EnemySeat()));
	}
	// Count an in-flight batch only after the playout clock has caught up.
	constexpr float DrainGrace = 1.f;
	if (M_Elapsed < RTSTextProbe::Interval
		|| (not M_Expected.IsEmpty() && M_Elapsed < RTSTextProbe::Interval + DrainGrace))
	{
		return;
	}
	M_Elapsed = 0;
	Report(Match->bHost);
#endif
}
