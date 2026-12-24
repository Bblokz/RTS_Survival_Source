// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetClientRuntimeActors.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Environment/Net/RTSNetWorldPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeCopyScope.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorKinds.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

namespace RTSNetClientRuntimeActorsPrivate
{
	const TCHAR* const GameContentRoot = TEXT("/Game/");
	const TCHAR* const OwnScriptRoot = TEXT("/Script/RTS_Survival.");
	constexpr double MinGlideSeconds = 0.05;

	/** @return Whether a text off the network is a path of the game's own content: only those are loaded. */
	bool GetIsLoadableContentPath(const FString& Path)
	{
		return Path.StartsWith(GameContentRoot, ESearchCase::CaseSensitive) && not Path.Contains(TEXT(".."));
	}

	bool GetIsOwnNativePath(const FString& Path)
	{
		return Path.StartsWith(OwnScriptRoot, ESearchCase::CaseSensitive);
	}

	FTransform MakeUnscaled(const FTransform& Transform)
	{
		return FTransform(Transform.GetRotation(), Transform.GetLocation());
	}
}

FRTSNetClientRuntimeActors::FRTSNetClientRuntimeActors() = default;

// Here, where FStreamableHandle is known: the handles are let go with the object.
FRTSNetClientRuntimeActors::~FRTSNetClientRuntimeActors() = default;

bool FRTSNetClientRuntimeActors::GetIsBusy(const FCopy& Copy)
{
	if (Copy.bWasGivenUp)
	{
		return false;
	}
	return not Copy.bIsSpawned || Copy.bHasStateToShow || Copy.bIsGliding || Copy.bIsAdvancing;
}

void FRTSNetClientRuntimeActors::MarkBusy(const uint32 Id)
{
	M_BusyIds.AddUnique(Id);
}

void FRTSNetClientRuntimeActors::TellPath(const uint32 Number, const FString& Text)
{
	using namespace RTSNetClientRuntimeActorsPrivate;
	if (M_Paths.Contains(Number))
	{
		return;
	}
	if (M_Paths.Num() >= MaxHeldPaths)
	{
		++M_Stats.PathsRefused;
		UE_LOG(LogTemp, Warning, TEXT("Runtime path table full, refused number %u (%s)"), Number, *Text);
		return;
	}
	M_Paths.Add(Number, Text);
	++M_Stats.PathsTold;
	// A native class is there already; a component name is no path at all.
	if (not GetIsLoadableContentPath(Text))
	{
		return;
	}
	// In the background: a class brings its meshes and materials along. One that is in memory already gives a
	// finished handle, which keeps it there.
	const TSharedPtr<FStreamableHandle> Handle =
		UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(Text));
	M_PathHandles.Add(Number, Handle);
	M_Stats.PathLoadsRequested += Handle.IsValid() ? 1 : 0;
}

UObject* FRTSNetClientRuntimeActors::FindLoaded(const uint32 Number) const
{
	using namespace RTSNetClientRuntimeActorsPrivate;
	const FString* const Path = M_Paths.Find(Number);
	if (Path == nullptr)
	{
		return nullptr;
	}
	if (GetIsOwnNativePath(*Path))
	{
		return FindObject<UObject>(nullptr, **Path);
	}
	if (not GetIsLoadableContentPath(*Path))
	{
		return nullptr;
	}
	// Only what is in memory, whole: nothing is loaded on the spot, and a class whose meshes are still on their
	// way is not there yet.
	const TSharedPtr<FStreamableHandle>* const Handle = M_PathHandles.Find(Number);
	if (Handle != nullptr && Handle->IsValid() && not (*Handle)->HasLoadCompleted())
	{
		return nullptr;
	}
	return FSoftObjectPath(*Path).ResolveObject();
}

void FRTSNetClientRuntimeActors::Apply(UWorld& World, const FRTSNetRuntimeActorRecordData& Record, const double NowSeconds)
{
	if (Record.Record == RTSOrders::LinePart)
	{
		FRTSNetRuntimeActorRecordData Complete;
		if (not M_OrderLines.Accept(Record, Complete))
		{
			++M_Stats.RecordsRefused;
		}
		else if (Complete.ActorId)
		{
			Apply(World, Complete, NowSeconds);
		}
		return;
	}
	if (Record.Record == ERTSNetRuntimeActorRecord::Removed)
	{
		M_OrderLines.Applied.Remove(Record.ActorId);
	}
	switch (Record.Record)
	{
	case ERTSNetRuntimeActorRecord::Class:
		TellPath(Record.ClassNumber, Record.Text);
		++M_Stats.RecordsApplied;
		return;
	case ERTSNetRuntimeActorRecord::Spawned:
		M_LargestToldId = FMath::Max(M_LargestToldId, Record.ActorId);
		ApplySpawned(World, Record, NowSeconds);
		return;
	case ERTSNetRuntimeActorRecord::PieceChanges:
	case ERTSNetRuntimeActorRecord::State:
		ApplyState(World, Record, NowSeconds);
		return;
	case ERTSNetRuntimeActorRecord::Removed:
		if (not M_Copies.Contains(Record.ActorId))
		{
			++M_Stats.RecordsRefused;
			return;
		}
		++M_Stats.RecordsApplied;
		Remove(World, Record.ActorId);
		return;
	default:
		++M_Stats.RecordsRefused;
		return;
	}
}

AActor* FRTSNetClientRuntimeActors::FindEventTarget(const uint32 Id, bool& bGone, bool& bExpected) const
{
	const FCopy* const Copy = M_Copies.Find(Id);
	bGone = Copy ? (Copy->bWasGivenUp || (Copy->bIsSpawned && not Copy->Actor.IsValid())) : Id <= M_LargestToldId;
	bExpected = Copy != nullptr && not bGone;
	return Copy ? FRTSNetRuntimeActorKinds::EventTarget(Copy->Actor.Get()) : nullptr;
}

void FRTSNetClientRuntimeActors::TrySpawn(UWorld& World, const uint32 Id, FCopy& Copy, const double NowSeconds)
{
	using namespace RTSNetClientRuntimeActorsPrivate;
	UClass* const Class = Cast<UClass>(FindLoaded(Copy.ClassNumber));
	const double WaitedSeconds = NowSeconds - Copy.ToldSeconds;
	if (Class == nullptr)
	{
		const TSharedPtr<FStreamableHandle> Handle = M_PathHandles.FindRef(Copy.ClassNumber);
		// Paths precede spawns on the reliable stream. A failed request cannot recover,
		// but a real pending load can still supply the body for a late death.
		if (not Handle.IsValid() || Handle->HasLoadCompleted() || Handle->WasCanceled())
		{
			// The class never came: the copy is given up; its later records are still taken, and dropped.
			Copy.bWasGivenUp = true;
			++M_Stats.SpawnsGivenUp;
		}
		return;
	}
	M_Stats.LongestSpawnWaitSeconds = FMath::Max(M_Stats.LongestSpawnWaitSeconds, WaitedSeconds);
	// A record cannot make this client spawn anything but the class family its kind stands for.
	if (not Class->IsChildOf(AActor::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract)
		|| not FRTSNetRuntimeActorKinds::GetIsClassOfKind(*Class, Copy.Kind))
	{
		Copy.bWasGivenUp = true;
		++M_Stats.SpawnsGivenUp;
		return;
	}
	const FTransform ToldTransform = FRTSNetRuntimeActorWire::MakeTransform(Copy.State);
	const FTransform SpawnTransform = MakeUnscaled(ToldTransform);
	AActor* Actor = nullptr;
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeCopyScope Audit(World, nullptr);
#endif
		Actor = FRTSUnitOwnerSpawning::SpawnHostDrivenCopy(World, Class, SpawnTransform,
			Copy.State.OwningPlayer, [&](AActor& Deferred)
			{
#if RTS_WITH_MAP_TESTS
				Audit.SetCopy(Deferred);
#endif
				FRTSNetHostDrivenCopy::Mark(Deferred);
				FRTSNetRuntimeActorKinds::PrepareCopy(Deferred, Copy.Kind, Copy.State);
				if (Copy.Kind == ERTSNetRuntimeActorKind::Remnant && Copy.State.Status == 1)
				{
					Deferred.SetActorHiddenInGame(true);
				}
			});
	}
	if (not IsValid(Actor))
	{
		Copy.bWasGivenUp = true;
		++M_Stats.SpawnsGivenUp;
		return;
	}
	if (not ToldTransform.GetScale3D().Equals(FVector::OneVector))
	{
		Actor->SetActorScale3D(ToldTransform.GetScale3D());
	}
	FRTSNetRuntimeActorKinds::SettleCopy(*Actor, Copy.Kind);
	Copy.Actor = Actor;
	Copy.bIsSpawned = true;
	++M_Stats.CopiesSpawned;
	ShowState(World, Copy, nullptr, true, NowSeconds);
	if (Copy.Kind == ERTSNetRuntimeActorKind::Remnant && Copy.State.Status == 1 && IsValid(Actor))
	{
		FRTSNetDressingBlock Block;
		auto* const Ledger = FRTSNetDeathLedger::Get(&World);
		if (Ledger && FRTSNetWreckWire::Read(Copy.State.Extra, Block) >= 0)
		{
			Ledger->ShowOrHold(*Actor, Block);
			return;
		}
		Actor->SetActorHiddenInGame(false);
	}
}

void FRTSNetClientRuntimeActors::ShowState(UWorld& World, FCopy& Copy, const FRTSNetRuntimeActorState* const PreviousState,
                                           const bool bIsFirstState, const double NowSeconds)
{
	AActor* const Actor = Copy.Actor.Get();
	if (Actor == nullptr)
	{
		Copy.bHasStateToShow = false;
		return;
	}
	FRTSNetRuntimeActorApplyContext Context;
	Context.Paths.FindLoaded = [this](const uint32 Number) { return FindLoaded(Number); };
	Context.Paths.FindText = [this](const uint32 Number) { return M_Paths.Find(Number); };
	Context.LocalPlayer = FRTSPlayerStates::GetLocalPlayer(&World);
	Context.bIsFirstState = bIsFirstState;
	Context.FindCopy = [this](const uint32 ParentId)
	{
		const FCopy* const Parent = M_Copies.Find(ParentId);
		return Parent ? Parent->Actor.Get() : nullptr;
	};
#if RTS_WITH_MAP_TESTS
	FRTSNetSmokeCopyScope Audit(World, Actor);
#endif
	const bool bWasShown = FRTSNetRuntimeActorKinds::ApplyState(*Actor, Copy.Kind, Copy.State, PreviousState, Context);
	// Not all of it yet: shown again when what it names is loaded, within the look retry window.
	Copy.bHasStateToShow = not bWasShown && NowSeconds - Copy.LastStateSeconds < MaxLookWaitSeconds;
	Copy.bIsAdvancing = Copy.Kind == ERTSNetRuntimeActorKind::FieldTrench || Copy.Kind == ERTSNetRuntimeActorKind::BarrierLine
		|| Copy.Kind == ERTSNetRuntimeActorKind::CargoTrain
		|| (Copy.Kind == ERTSNetRuntimeActorKind::Follower && (Copy.State.Status & RTSNetGlider::Tug) != 0);
	M_Stats.StatesApplied += bWasShown ? 1 : 0;
	if (bWasShown)
	{
		FRTSNetRuntimeActorKinds::Proof(*Actor, Copy.State, Copy.bHasShownProof ? PreviousState : nullptr);
		Copy.bHasShownProof = true;
	}
}

void FRTSNetClientRuntimeActors::Remove(UWorld& World, const uint32 Id)
{
	FCopy Copy;
	if (not M_Copies.RemoveAndCopyValue(Id, Copy))
	{
		return;
	}
	M_BusyIds.RemoveSingleSwap(Id);
	AActor* const Actor = Copy.Actor.Get();
	if (not Copy.bIsSpawned || Actor == nullptr)
	{
		M_Stats.RemovedBeforeSpawn += Copy.bIsSpawned ? 0 : 1;
		return;
	}
	if (RTSNetWorldPlayers::HoldRemovedPickup(*Actor, Id))
	{
		++M_Stats.CopiesRemoved;
		return;
	}
	if (FRTSNetDeathLedger::Hold(*Actor, {Id, ERTSNetAddressKind::Runtime}))
	{
		++M_Stats.CopiesRemoved;
		return;
	}
	// Taken away, not killed: no death code, no wreck, no experience. What the death code alone would have
	// tidied is tidied here.
#if RTS_WITH_MAP_TESTS
	FRTSNetSmokeCopyScope Audit(World, Actor);
#endif
	FRTSNetRuntimeActorKinds::PrepareRemoval(*Actor, Copy.Kind);
	Actor->Destroy();
	++M_Stats.CopiesRemoved;
}

void FRTSNetClientRuntimeActors::Tick(UWorld& World, const double NowSeconds, const float DeltaSeconds)
{
	if (M_BusyIds.IsEmpty())
	{
		return;
	}
	for (int32 Index = M_BusyIds.Num() - 1; Index >= 0; --Index)
	{
		const uint32 Id = M_BusyIds[Index];
		FCopy* const Copy = M_Copies.Find(Id);
		if (Copy == nullptr)
		{
			M_BusyIds.RemoveAtSwap(Index);
			continue;
		}
		if (not Copy->bIsSpawned)
		{
			if (not Copy->bWasGivenUp)
			{
				TrySpawn(World, Id, *Copy, NowSeconds);
			}
		}
		else if (AActor* const Actor = Copy->Actor.Get())
		{
			if (Copy->bHasStateToShow)
			{
				ShowState(World, *Copy, nullptr, false, NowSeconds);
			}
			if (Copy->bIsGliding)
			{
				const double Alpha = Copy->GlideSeconds > 0.0 ? (NowSeconds - Copy->GlideStartSeconds) / Copy->GlideSeconds : 1.0;
				const FTransform ToldTransform = FRTSNetRuntimeActorWire::MakeTransform(Copy->State);
				FTransform Shown = ToldTransform;
				if (Alpha < 1.0)
				{
					Shown.Blend(Copy->GlideFrom, ToldTransform, static_cast<float>(FMath::Max(Alpha, 0.0)));
				}
				FRTSNetRuntimeActorKinds::MoveCopy(*Actor, Copy->Kind, Shown);
				Copy->bIsGliding = Alpha < 1.0;
			}
			if (Copy->bIsAdvancing)
			{
				Copy->bIsAdvancing = FRTSNetRuntimeActorKinds::AdvanceCopy(*Actor, Copy->Kind, DeltaSeconds);
			}
		}
		else
		{
			// The copy is gone without the host's word (its own clock, a level that left): nothing to do for it.
			Copy->bHasStateToShow = false;
			Copy->bIsGliding = false;
			Copy->bIsAdvancing = false;
		}
		if (not GetIsBusy(*Copy))
		{
			M_BusyIds.RemoveAtSwap(Index);
		}
	}
}

void FRTSNetClientRuntimeActors::ForEachCopy(
	const TFunctionRef<void(const AActor& Copy, uint32 Id, ERTSNetRuntimeActorKind Kind,
	                        const FRTSNetRuntimeActorState& State)> Visit) const
{
	for (const TPair<uint32, FCopy>& Pair : M_Copies)
	{
		if (const AActor* const Actor = Pair.Value.Actor.Get())
		{
			Visit(*Actor, Pair.Key, Pair.Value.Kind, Pair.Value.State);
		}
	}
}

void FRTSNetClientRuntimeActors::ApplySpawned(UWorld& World, const FRTSNetRuntimeActorRecordData& Record, const double NowSeconds)
{
	if (M_Copies.Contains(Record.ActorId))
	{
		// An id is given out once: a second spawn of it is not the host's.
		++M_Stats.RecordsRefused;
		return;
	}
	FCopy& Copy = M_Copies.Add(Record.ActorId);
	Copy.Kind = Record.Kind;
	Copy.ClassNumber = Record.ClassNumber;
	Copy.State = Record.State;
	Copy.ToldSeconds = NowSeconds;
	Copy.LastStateSeconds = NowSeconds;
	++M_Stats.RecordsApplied;
	TrySpawn(World, Record.ActorId, Copy, NowSeconds);
	if (GetIsBusy(Copy))
	{
		MarkBusy(Record.ActorId);
	}
}

void FRTSNetClientRuntimeActors::ApplyState(UWorld& World, const FRTSNetRuntimeActorRecordData& Record, const double NowSeconds)
{
	FCopy* const Copy = M_Copies.Find(Record.ActorId);
	if (Copy == nullptr)
	{
		++M_Stats.RecordsRefused;
		return;
	}
	const FRTSNetRuntimeActorState PreviousState = Copy->State;
	if (Record.Record == ERTSNetRuntimeActorRecord::PieceChanges)
	{
		if (not FRTSNetRuntimeActorWire::ApplyPieceChanges(Copy->Kind, Record.State.Extra, Copy->State.Extra))
		{
			++M_Stats.RecordsRefused;
			return;
		}
	}
	else
	{
		Copy->State = Record.State;
	}
	++M_Stats.RecordsApplied;
	const double SecondsSinceLastState = NowSeconds - Copy->LastStateSeconds;
	Copy->LastStateSeconds = NowSeconds;
	if (not Copy->bIsSpawned)
	{
		// Still waiting for its class: it starts with this state.
		return;
	}
	AActor* const Actor = Copy->Actor.Get();
	if (Actor == nullptr)
	{
		return;
	}
	const FTransform ToldTransform = FRTSNetRuntimeActorWire::MakeTransform(Copy->State);
	const bool bMoved = not ToldTransform.Equals(FRTSNetRuntimeActorWire::MakeTransform(PreviousState));
	if (bMoved && Copy->State.bIsMoving)
	{
		Copy->bIsGliding = true;
		Copy->GlideFrom = Actor->GetActorTransform();
		Copy->GlideStartSeconds = NowSeconds;
		Copy->GlideSeconds = FMath::Clamp(SecondsSinceLastState, RTSNetClientRuntimeActorsPrivate::MinGlideSeconds,
		                                  MaxGlideSeconds);
	}
	else if (bMoved)
	{
		Copy->bIsGliding = false;
		FRTSNetRuntimeActorKinds::MoveCopy(*Actor, Copy->Kind, ToldTransform);
	}
	ShowState(World, *Copy, &PreviousState, false, NowSeconds);
	if (GetIsBusy(*Copy))
	{
		MarkBusy(Record.ActorId);
	}
}
