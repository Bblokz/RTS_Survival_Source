#include "RTSVisionBindings.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Components/SceneComponent.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/FlareAimAbility/FlareProjectile.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"

namespace RTSVision
{
	TMap<TWeakObjectPtr<UWorld>, FRTSVisionBindings*> Worlds;
}

FRTSVisionBindings* FRTSVisionBindings::Find(const UWorld* World)
{
	return Matches && World ? RTSVision::Worlds.FindRef(const_cast<UWorld*>(World)) : nullptr;
}

void FRTSVisionBindings::Install(UWorld& World, const bool bHost)
{
	M_Viewer = bHost ? RTSVision::Host : RTSVision::Guest;
	RTSVision::Worlds.Add(&World, this);
	Matches = RTSVision::Worlds.Num();
}

void FRTSVisionBindings::Shutdown()
{
	for (auto Iterator = RTSVision::Worlds.CreateIterator(); Iterator; ++Iterator)
	{
		if (Iterator.Value() == this)
		{
			Iterator.RemoveCurrent();
		}
	}
	Matches = RTSVision::Worlds.Num();
	*this = FRTSVisionBindings();
}

void FRTSVisionBindings::Track(AActor& Actor)
{
	FEntry& Entry = M_Entries.FindOrAdd(&Actor);
	Entry.bDirty = true;
	bM_NeedsSync |= not Entry.Key.Valid();
	Entry.Cargo = Actor.FindComponentByClass<UCargoSquad>();
	Entry.bMine = Actor.IsA<AFieldMine>();
	Entry.bTemporary = Actor.IsA<AGlobalAbilityVisionBubble>() || Actor.IsA<AFlareProjectile>();
	if (Entry.Component.Get() == nullptr)
	{
		Entry.Component = Actor.FindComponentByClass<UFowComp>();
	}
	if (Entry.bMine && Host())
	{
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Actor);
		if (Owner >= RTSVision::Host && Owner <= RTSVision::Enemy && Owner != Entry.Knowledge.Owner)
		{
			Entry.Knowledge.Reset(uint8(Owner), FRTSPlayers::GetFriendlyMask(Owner));
		}
	}
}

void FRTSVisionBindings::Participate(UFowComp& Component, const bool bActive)
{
	AActor* const Actor = Component.GetOwner();
	if (not IsValid(Actor))
	{
		return;
	}
	Track(*Actor);
	FEntry& Entry = M_Entries.FindChecked(Actor);
	if (not bActive && Entry.Component.Get() != &Component)
	{
		return;
	}
	Entry.Component = &Component;
	Entry.bActive = bActive;
	if (Entry.bTemporary && not Entry.Reveal && Host())
	{
		Entry.Reveal = ++M_NextReveal;
	}
}

bool FRTSVisionBindings::Bind(AActor& Actor, const FRTSNetAddress Address, const uint32 Incarnation, const bool bSampled)
{
	const FRTSVisionKey Key{Address.Key(), Incarnation};
	if (not IsValid(&Actor) || Find(Actor.GetWorld()) != this || not Address.IsWellFormed() || not Key.Valid())
	{
		return false;
	}
	if (not Host() && Actor.IsA<ASquadUnit>() && not Actor.FindComponentByClass<UFowComp>())
	{
		auto* Icon = NewObject<UFowComp>(&Actor);
		Actor.AddInstanceComponent(Icon);
		Icon->RegisterComponent();
	}
	const FActor* Previous = M_Actors.Find(Key);
	if (Previous && Previous->Get() != &Actor)
	{
		return false;
	}
	Track(Actor);
	FEntry& Entry = M_Entries.FindChecked(&Actor);
	if (Entry.Key.Address && Entry.Key != Key)
	{
		return false;
	}
	Entry.Key = Key;
	Entry.bSampled |= Host() || bSampled;
	M_Actors.Add(Key, &Actor);
	return true;
}

void FRTSVisionBindings::Sample(AActor& Actor, const bool bReady)
{
	if (not M_Entries.Contains(&Actor) && bReady)
	{
		Track(Actor);
	}
	if (FEntry* Entry = M_Entries.Find(&Actor))
	{
		Entry->bDirty |= Entry->bSampled != bReady;
		Entry->bSampled = bReady;
		Entry->bCheckedVisibility &= bReady;
		Entry->bShown &= bReady;
	}
}

void FRTSVisionBindings::Remove(FEntry& Entry)
{
	bM_NeedsSync = true;
	const FRTSVisionKey Key = Entry.Key;
	Entry.bNeedsView = true;
	Entry.Cached = FRTSVisionSource();
	Entry.bDirty = true;
	Entry.Published = FRTSVisionRow();
	if (Key.Valid() && Host())
	{
		M_Changes.Remove(Key, M_Now);
		M_Private.Remove(Key, M_Now);
	}
	M_Actors.Remove(Key);
	if (Host() || Entry.bRetired)
	{
		M_Known.Forget(Key);
		M_Remote.Forget(Key);
	}
	Entry.Key = FRTSVisionKey();
	Entry.bSampled = false;
	Entry.bCheckedVisibility = false;
	Entry.bShown = false;
}

void FRTSVisionBindings::Unbind(const FRTSVisionKey Key)
{
	const FActor Actor = M_Actors.FindRef(Key);
	if (FEntry* Entry = M_Entries.Find(Actor))
	{
		Entry->Knowledge = FRTSMineKnowledge();
		Remove(*Entry);
	}
	M_Actors.Remove(Key);
}

void FRTSVisionBindings::Retire(AActor& Actor)
{
	if (FEntry* Entry = M_Entries.Find(&Actor))
	{
		const bool bHoldDeath = Entry->bShown && not Entry->bMine;
		Entry->bRetired = true;
		Entry->Knowledge = FRTSMineKnowledge();
		Remove(*Entry);
		Entry->bHoldDeath |= bHoldDeath;
	}
}

bool FRTSVisionBindings::Reveal(AFieldMine& Mine, const uint8 Viewer, const uint64 ExpiresAtMs)
{
	FEntry* Entry = M_Entries.Find(&Mine);
	if (not Host() || not Entry || not Entry->bMine || Entry->bRetired || not Mine.IsUnitAlive())
	{
		return false;
	}
	const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Mine);
	if (Owner < RTSVision::Host || Owner > RTSVision::Enemy)
	{
		return false;
	}
	if (Entry->Knowledge.Owner != Owner)
	{
		Entry->Knowledge.Reset(uint8(Owner), FRTSPlayers::GetFriendlyMask(Owner));
	}
	return Entry->Knowledge.Reveal(Viewer, ExpiresAtMs, M_Now);
}

void FRTSVisionBindings::AddSource(const FRTSVisionRow& Row, const FVector2D Location)
{
	if (Row.Active(M_Now) && Row.Radius && not Location.ContainsNaN())
	{
		M_SourceKeys.Add(Row.Key);
		M_Sources.Add(FRTSVisionSource{Location, Row.Range(), Row.Owner});
	}
}

void FRTSVisionBindings::CollectHost(AActor& Actor, FEntry& Entry)
{
	const UFowComp* const Component = Entry.Component.Get();
	const int32 Owner = Component && not Entry.bMine ? Component->GetVisionOwner()
		: FRTSPlayers::GetOwningPlayerOfActor(&Actor);
	Entry.VisionOwner = Owner;
	if (Owner < RTSVision::Host || Owner > RTSVision::Enemy)
	{
		Entry.Published = FRTSVisionRow();
		if (const auto* Previous = M_Changes.Latest.Find(Entry.Key))
		{
			FRTSVisionRow Disabled = *Previous;
			Disabled.bEnabled = false;
			Disabled.Expiry = 0;
			Publish(Disabled, false);
		}
		Entry.Knowledge = FRTSMineKnowledge();
		M_Private.Remove(Entry.Key, M_Now);
		return;
	}
	FRTSVisionRow Row;
	Row.Key = Entry.Key;
	Row.Owner = uint8(Owner);
	Row.Modifier = FRTSPlayers::IsHumanPlayer(Owner) ? RTSVision::HumanPermille : RTSVision::FullPermille;
	Row.bEnabled = Participating(Entry.bActive || Entry.bMine || not Component, Actor.IsHidden(), Entry.bRetired, true);
	if (Component && Component->GetIsVisionSource() && not Entry.bMine)
	{
		const auto* Soldier = Cast<ASquadUnit>(&Actor);
		const auto* Cargo = Entry.Cargo.Get();
		if (not (Soldier && Soldier->GetIsSquadInsideCargo()) && not (Cargo && Cargo->GetIsInsideCargo()))
		{
			Row.Radius = uint32(FMath::RoundToInt(FMath::Clamp(Component->GetVisionRadius(), 0.f, float(RTSVision::MaxRadius))));
		}
	}
	if (Entry.bTemporary)
	{
		if (not Entry.Reveal)
		{
			return;
		}
		PrepareReveal(Actor, Entry, Row);
	}
	AddSource(Row, Row.Key.Address || not Entry.bTemporary ? FVector2D(Actor.GetActorLocation()) : FVector2D(Row.Centre));
	if (Row.Key.Valid() && (Entry.bTemporary || Row != Entry.Published))
	{
		Entry.Published = Row;
		Publish(Row, false);
	}
	if (Entry.bMine)
	{
		PublishKnowledge(Entry, Row.Owner);
	}
}

void FRTSVisionBindings::PublishKnowledge(FEntry& Entry, const uint8 Owner)
{
	if (Entry.Knowledge.Owner != Owner)
	{
		Entry.Knowledge.Reset(Owner, FRTSPlayers::GetFriendlyMask(Owner));
	}
	if (Entry.Key.Valid())
	{
		FRTSVisionRow Private = Entry.Knowledge.View(RTSVision::Guest, M_Now);
		Private.Key = Entry.Key;
		Publish(Private, true);
	}
}

void FRTSVisionBindings::PrepareReveal(AActor& Actor, FEntry& Entry, FRTSVisionRow& Row)
{
	AActor* Parent = Actor.GetAttachParentActor();
	const FEntry* Carrier = Parent ? M_Entries.Find(Parent) : nullptr;
	if (Parent && (not Carrier || not Carrier->Key.Address))
	{
		M_Changes.Remove(Entry.Key, M_Now);
		Entry.Key = FRTSVisionKey();
		Row.Key = Entry.Key;
		Row.Centre = FIntPoint(FMath::RoundToInt(Actor.GetActorLocation().X), FMath::RoundToInt(Actor.GetActorLocation().Y));
		return;
	}
	Row.Key = Carrier && Carrier->Key.Address ? Carrier->Key : FRTSVisionKey{0, Entry.Reveal};
	Row.Key.Reveal = Entry.Reveal;
	if (Row.Key != Entry.Key)
	{
		M_Changes.Remove(Entry.Key, M_Now);
		Entry.Key = Row.Key;
	}
	if (not Row.Key.Address)
	{
		const FVector Location = Actor.GetActorLocation();
		Row.Centre = FIntPoint(FMath::RoundToInt(Location.X), FMath::RoundToInt(Location.Y));
	}
	if (Row.bEnabled && Actor.GetLifeSpan() > 0)
	{
		constexpr double Milliseconds = 1000;
		const auto* Existing = M_Changes.Latest.Find(Row.Key);
		Row.Expiry = Existing && Existing->Expiry ? Existing->Expiry :
			M_Now + uint64(FMath::Max<int64>(1, FMath::RoundToInt64(Actor.GetLifeSpan() * Milliseconds)));
	}
}

void FRTSVisionBindings::CollectRemote()
{
	for (const auto& Key : M_Remote.Reveals)
	{
		const FRTSVisionRow& Row = M_Remote.Current.FindChecked(Key);
		if (not Row.Radius || not Row.Active(M_Now))
		{
			continue;
		}
		if (not Row.Key.Address)
		{
			AddSource(Row, FVector2D(Row.Centre));
			continue;
		}
		const FActor Weak = M_Actors.FindRef({Row.Key.Address, Row.Key.Incarnation});
		AActor* const Actor = Weak.Get();
		const FEntry* Entry = M_Entries.Find(Weak);
		if (Actor && Entry && Participating(Actor->IsUnitAlive(), Actor->IsHidden(), Entry->bRetired, Entry->bSampled))
		{
			AddSource(Row, FVector2D(Actor->GetActorLocation()));
		}
	}
}

void FRTSVisionBindings::RefreshSource(AActor& Actor, FEntry& Entry)
{
	Entry.bHidden = Actor.IsHidden();
	Entry.RemoteExpiry = 0;
	Entry.bRemoteActive = false;
	const auto* Fog = Entry.Component.Get();
	if (not Actor.IsUnitAlive() || (Fog && Fog->Retired()))
	{
		Retire(Actor);
	}
	Entry.bDirty = false;
	Entry.bNeedsView = true;
	const int32 Previous = M_Sources.Num();
	if (Host() && not Entry.bRetired)
	{
		CollectHost(Actor, Entry);
	}
	else if (not Host() && Entry.bSampled && not Entry.bRetired && not Actor.IsHidden())
	{
		if (const auto* Row = M_Remote.Current.Find(Entry.Key))
		{
			Entry.VisionOwner = Row->Owner;
			Entry.RemoteExpiry = Row->Expiry;
			Entry.bRemoteActive = Row->Active(M_Now);
			AddSource(*Row, FVector2D(Actor.GetActorLocation()));
		}
	}
	Entry.Cached = M_Sources.Num() > Previous ? M_Sources.Last() : FRTSVisionSource();
}

void FRTSVisionBindings::Collect()
{
	M_Sources.Reset();
	M_SourceKeys.Reset();
	M_Remote.Advance(M_Now);
	M_Known.Advance(M_Now);
	for (const auto& Key : M_Remote.Changed)
	{
		if (auto* Entry = M_Entries.Find(M_Actors.FindRef(Key)))
		{
			Entry->bDirty = true;
		}
	}
	M_Remote.Changed.Reset();
	M_Known.Changed.Reset();
	GatherActors();
	if (not Host())
	{
		CollectRemote();
	}
}

void FRTSVisionBindings::AppendHost(TArray<FRTSVisionSource>& Sources) const
{
	if (Host())
	{
		Sources.Append(M_Sources);
	}
}

void FRTSVisionBindings::GatherActors()
{
	const int32 Batch = Host() ? 24 : 12;
	const int32 Count = M_Entries.Num();
	int32 Cursor = 0;
	if (M_ScanStart >= Count)
	{
		M_ScanStart = 0;
	}
	// Stage independent root reads ahead of transform consumption. All pointers stay on
	// this stack during collection. No additions or rehashes occur during the traversal.
	constexpr int32 Window = 32;
	struct FSample
	{
		AActor* Actor;
		FEntry* Entry;
		bool bVisit;
	};
	FSample Samples[Window];
	int32 Size = 0;
	const bool bHost = Host();
	const bool bFull = bM_Restoring || bM_Snapshot;
	const auto Flush = [&]()
	{
		for (int32 Index = 0; Index < Size; ++Index)
		{
			const auto& Sample = Samples[Index];
			auto& Entry = *Sample.Entry;
			const auto* Actor = Sample.Actor;
			if (Entry.bDirty || bFull || (Sample.bVisit && bHost) || Entry.bTemporary || Entry.bMine
				|| (Entry.RemoteExpiry && Entry.RemoteExpiry <= M_Now)
				|| Actor->IsHidden() != Entry.bHidden || not Sample.Actor->IsUnitAlive())
			{
				RefreshSource(*Sample.Actor, Entry);
				continue;
			}
			Entry.bNeedsView |= Sample.bVisit && Entry.bShown;
			if (Entry.Cached.Radius > 0.f || Entry.bCheckGrid)
			{
				Entry.Cached.Location = FVector2D(Actor->GetActorLocation());
			}
			if (Entry.Cached.Radius > 0.f)
			{
				M_SourceKeys.Add(Entry.Key);
				M_Sources.Add(Entry.Cached);
			}
		}
		Size = 0;
	};
	for (auto Iterator = M_Entries.CreateIterator(); Iterator; ++Iterator)
	{
		FEntry& Entry = Iterator.Value();
		const int32 Slot = Cursor++;
		const bool bVisit = Slot >= M_ScanStart && Slot < M_ScanStart + Batch;
		if (Entry.bRetired && not bVisit && not bFull)
		{
			continue;
		}
		AActor* const Actor = Iterator.Key().Get();
		if (not Actor)
		{
			Flush();
			Remove(Entry);
			Iterator.RemoveCurrent();
			continue;
		}
		if (Entry.bRetired)
		{
			continue;
		}
		FPlatformMisc::Prefetch(Actor);
		if (Entry.Cached.Radius > 0.f || Entry.bCheckGrid)
		{
			if (const auto* Root = Actor->GetRootComponent())
			{
				FPlatformMisc::Prefetch(&Root->GetComponentTransform());
			}
		}
		Samples[Size++] = FSample{Actor, &Entry, bVisit};
		if (Size == Window)
		{
			Flush();
		}
	}
	Flush();
	M_ScanStart += Batch;
}
