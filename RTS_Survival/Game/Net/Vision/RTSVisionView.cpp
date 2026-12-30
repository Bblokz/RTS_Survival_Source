#include "RTSVisionBindings.h"
#include "../../Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "../../Coop/Players/Films/CoopFilmPresenter.h"
#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/WidgetComponent.h"
#include "NiagaraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "PrimitiveSceneInfoData.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool FRTSVisionBindings::Fit(const AFowManager& Manager)
{
	const FVector2D Centre(Manager.GetActorLocation());
	const float Extent = Manager.GetMapExtent();
	if (Centre.ContainsNaN() || not FMath::IsFinite(Extent) || Extent <= 0)
	{
		return false;
	}
	if (M_Centre == Centre && M_Extent == Extent)
	{
		return true;
	}
	M_Sources.Reset();
	M_SourceKeys.Reset();
	M_Edges.Reset();
	M_ReadEdge = 0;
	M_PreviousSources.Reset();
	M_PreviousKeys.Reset();
	M_Coverage.Init(0, RTSVision::Side * RTSVision::Side * RTSVision::Last);
	M_Centre = Centre;
	M_Extent = Extent;
	bM_HistoryDirty = true;
	M_HistoryUpload.Reset();
	M_Exploration.SetNumZeroed(RTSVision::HistoryBytes);
	FMemory::Memzero(M_Exploration.GetData(), M_Exploration.Num());
	return M_Grid.Init(Centre, Extent, RTSVision::Side);
}

void FRTSVisionBindings::Explore()
{
	const uint8 Friendly = FRTSPlayers::GetFriendlyMask(M_Viewer);
	for (const int32 Index : M_DirtyCells)
	{
		if (M_Grid.M_Cells[Index] & Friendly)
		{
			const uint8 Bit = uint8(1 << (Index % 8));
			uint8& Explored = M_Exploration[Index / 8];
			if ((Explored & Bit) == 0)
			{
				Explored |= Bit;
				bM_HistoryDirty = true;
				if (M_HistoryUpload.IsValidIndex(Index / 8))
				{
					M_HistoryUpload[Index / 8] = Explored;
				}
			}
		}
	}
}

bool FRTSVisionBindings::Explored(const FVector2D& Location) const
{
	if (not M_Grid.GetIsLocationInside(Location))
	{
		return false;
	}
	const FVector2D Cell = (Location - M_Grid.M_MinCorner) / M_Grid.M_CellSize;
	const int32 Index = int32(Cell.Y) * RTSVision::Side + int32(Cell.X);
	return (M_Exploration[Index / 8] & (1 << (Index % 8))) != 0;
}

bool FRTSVisionBindings::Visible(const FVector2D& Location) const
{
	return CanSee(bM_Picture, M_Grid.GetMaskAtLocation(Location), FRTSPlayers::GetFriendlyMask(M_Viewer), true);
}

bool FRTSVisionBindings::Known(const FEntry& Entry, const uint8 Viewer) const
{
	if (not Entry.bMine)
	{
		return true;
	}
	if (Host())
	{
		return Entry.Knowledge.View(Viewer, M_Now).Active(M_Now);
	}
	const FRTSVisionRow* Row = M_Known.Current.Find(Entry.Key);
	return Row && Row->Active(M_Now);
}

uint8 FRTSVisionBindings::TargetMask(const AActor& Actor) const
{
	if (not Host() || not bM_Picture || Actor.IsHidden() || Actor.IsActorBeingDestroyed())
	{
		return 0;
	}
	const auto* Grid = URTSHostVisibilitySubsystem::GetIfReadByGameplay(&Actor);
	uint8 Bits = 0;
	if (not Grid || not Grid->TryGetMaskAtLocation(Actor.GetActorLocation(), Bits))
	{
		return 0;
	}
	const FEntry* Entry = M_Entries.Find(const_cast<AActor*>(&Actor));
	if ((Entry && (Entry->bRetired || (Entry->bMine && Entry->Knowledge.Owner != FRTSPlayers::GetOwningPlayerOfActor(&Actor))))
		|| (not Entry && Actor.IsA<AFieldMine>()))
	{
		return 0;
	}
	Bits = UFowComp::GetMaskThroughHiding(Actor, Bits);
	uint8 Result = 0;
	for (uint8 Viewer = RTSVision::Host; Viewer <= RTSVision::Last; ++Viewer)
	{
		if (CanSee(true, Bits, FRTSPlayers::GetFriendlyMask(Viewer), not Entry || Known(*Entry, Viewer)))
		{
			Result |= FRTSPlayers::GetPlayerBit(Viewer);
		}
	}
	return Result;
}

bool FRTSVisionBindings::CanTarget(const AActor& Actor, const uint8 Viewer)
{
	const auto* Vision = Find(Actor.GetWorld());
	return Vision && FRTSPlayers::IsPlayerInMask(Viewer, Vision->TargetMask(Actor));
}

bool FRTSVisionBindings::CanOrder(const AActor& Actor, const uint8 Viewer)
{
	if (CanTarget(Actor, Viewer))
	{
		return true;
	}
	const bool bFogged = Actor.FindComponentByClass<UFowComp>() || Actor.IsA<AFieldMine>();
	return Find(Actor.GetWorld()) && not bFogged && not Actor.IsHidden() && not Actor.IsActorBeingDestroyed()
		&& not FRTSPlayers::IsActorHostileToPlayer(&Actor, Viewer);
}

bool FRTSVisionBindings::Show(const AActor& Actor, const FEntry& Entry) const
{
	if (Actor.IsHidden() || Entry.bRetired || not bM_Picture || not Known(Entry, M_Viewer))
	{
		return false;
	}
	const FRTSVisionRow* Row = Host() ? nullptr : M_Remote.Current.Find(Entry.Key);
	if (not Host() && (not Entry.bSampled || not Row || not Row->Active(M_Now)))
	{
		return false;
	}
	const UFowComp* const Component = Entry.Component.Get();
	if (Host() && Component && not Entry.bMine && not Entry.bActive)
	{
		return false;
	}
	const auto* Film = FilmPresenter.Get();
	if (Film && not Entry.bMine && Film->Revealed(Actor.GetActorLocation()))
	{
		return true;
	}
	const int32 Owner = Row ? Row->Owner : Entry.VisionOwner;
	return (Owner > 0 && Owner <= RTSVision::Last && FRTSPlayers::AreAllied(M_Viewer, Owner)) || Visible(FVector2D(Actor.GetActorLocation()));
}

bool FRTSVisionBindings::EligibleInMatch(const AActor* Actor)
{
	if (not IsValid(Actor))
	{
		return false;
	}
	const auto* Vision = Find(Actor->GetWorld());
	if (not Vision)
	{
		return true;
	}
	return Vision->EligibleHere(Actor);
}

bool FRTSVisionBindings::EligibleHere(const AActor* Actor) const
{
	constexpr int32 MaxAttachmentDepth = 32;
	for (int32 Depth = 0; Actor && Depth < MaxAttachmentDepth; ++Depth)
	{
		const FEntry* Entry = M_Entries.Find(const_cast<AActor*>(Actor));
		if (Actor->IsHidden() || (Entry && (not bM_Picture || not Entry->bShown)))
		{
			return false;
		}
		Actor = Actor->GetAttachParentActor();
	}
	return Actor == nullptr;
}

namespace RTSVision
{
	template<class Function>
	void WithAttachments(AActor& Root, Function Visit)
	{
		Visit(Root);
		TArray<AActor*> Children;
		Root.GetAttachedActors(Children, true, true);
		for (AActor* Child : Children)
		{
			if (IsValid(Child))
			{
				Visit(*Child);
			}
		}
	}

	struct FPart
	{
		USceneComponent* Scene = nullptr;
		UPrimitiveComponent* Primitive = nullptr;
	};

	void GatherParts(const AActor& Actor, TArray<FPart>& Parts)
	{
		// The class of a component lies on a cold cache line. Request them all, then read them.
		const auto& Components = Actor.GetComponents();
		for (const UActorComponent* Component : Components)
		{
			FPlatformMisc::Prefetch(Component);
		}
		for (UActorComponent* Component : Components)
		{
			if (auto* Scene = Cast<USceneComponent>(Component))
			{
				Parts.Add(FPart{Scene, Cast<UPrimitiveComponent>(Component)});
			}
		}
	}
}

void FRTSVisionBindings::HidePrimitives(TSet<FPrimitiveComponentId>& Hidden) const
{
	TArray<const AActor*> Actors;
	Actors.Reserve(M_Entries.Num());
	TSet<const AActor*> Seen;
	Seen.Reserve(M_Entries.Num());
	for (const auto& Pair : M_Entries)
	{
		const AActor* Actor = Pair.Key.Get();
		if (not Actor || (bM_Picture && (Pair.Value.bShown || Pair.Value.bHoldDeath)))
		{
			continue;
		}
		FPlatformMisc::Prefetch(&Actor->GetComponents());
		Actors.Add(Actor);
		Seen.Add(Actor);
	}
	constexpr int32 PartsPerActor = 16;
	TArray<RTSVision::FPart> Parts;
	Parts.Reserve(Actors.Num() * PartsPerActor);
	for (const AActor* Actor : Actors)
	{
		RTSVision::GatherParts(*Actor, Parts);
	}
	Hidden.Reserve(Hidden.Num() + Parts.Num());
	// One pass finds both the attached actors and the ids. Attached actors append their parts to the same list,
	// so the number of parts is read again on each step.
	constexpr int32 Ahead = 8;
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		if (Parts.IsValidIndex(Index + Ahead))
		{
			const RTSVision::FPart& Next = Parts[Index + Ahead];
			FPlatformMisc::Prefetch(&Next.Scene->GetAttachChildren());
			if (Next.Primitive)
			{
				FPlatformMisc::Prefetch(&Next.Primitive->GetSceneData().PrimitiveSceneId);
			}
		}
		// Copy. Appending can move the list.
		const RTSVision::FPart Part = Parts[Index];
		if (Part.Primitive)
		{
			// Also when unregistered. It can enter the scene before this view is drawn.
			Hidden.Add(Part.Primitive->GetPrimitiveSceneId());
		}
		const AActor* const Owner = Part.Scene->GetOwner();
		for (const USceneComponent* Child : Part.Scene->GetAttachChildren())
		{
			const AActor* const Attached = Child ? Child->GetOwner() : nullptr;
			if (not Attached || Attached == Owner)
			{
				continue;
			}
			bool bSeen = false;
			Seen.Add(Attached, &bSeen);
			if (not bSeen)
			{
				RTSVision::GatherParts(*Attached, Parts);
			}
		}
	}
}

void FRTSVisionBindings::IgnoreHidden(FCollisionQueryParams& Query) const
{
	for (const auto& Pair : M_Entries)
	{
		AActor* Actor = Pair.Key.Get();
		if (Actor && (not bM_Picture || not Pair.Value.bShown))
		{
			RTSVision::WithAttachments(*Actor, [&Query](AActor& Part)
			{
				Query.AddIgnoredActor(&Part);
			});
		}
	}
}

bool FRTSVisionBindings::HitHidden(const FHitResult& Hit) const
{
	const auto HiddenOwner = [this](const AActor* Owner)
	{
		const FEntry* Entry = Owner ? M_Entries.Find(const_cast<AActor*>(Owner)) : nullptr;
		return Entry && (not bM_Picture || not Entry->bShown);
	};
	const auto OnHidden = [&HiddenOwner](const USceneComponent* Part)
	{
		const AActor* Last = nullptr;
		for (; Part; Part = Part->GetAttachParent())
		{
			const AActor* const Owner = Part->GetOwner();
			if (Owner != Last && HiddenOwner(Owner))
			{
				return true;
			}
			Last = Owner;
		}
		return false;
	};
	const AActor* const Actor = Hit.GetActor();
	return Actor && (HiddenOwner(Actor) || OnHidden(Actor->GetRootComponent()) || OnHidden(Hit.GetComponent()));
}

bool FRTSVisionBindings::TraceShown(FCollisionQueryParams& Query, FHitResult& OutHit,
	const TFunctionRef<bool(const FCollisionQueryParams&, FHitResult&)> Trace) const
{
	// Ignoring one hidden hit at a time ends at the same hit as ignoring all hidden actors up front.
	constexpr int32 Tries = 4;
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		OutHit = FHitResult();
		const bool bHit = Trace(Query, OutHit);
		if (not bHit || not HitHidden(OutHit))
		{
			return bHit;
		}
		Query.AddIgnoredActor(OutHit.GetActor());
	}
	// A whole hidden crowd lies on the ray.
	IgnoreHidden(Query);
	OutHit = FHitResult();
	return Trace(Query, OutHit);
}

void FRTSVisionBindings::MuteAttachments(AActor& Actor)
{
#if RTS_WITH_MAP_TESTS
	++M_Detail.Hides;
#endif
	// Combine the attachment and decal/widget walks. GetAttachedActors otherwise
	// traverses the same component trees again and allocates its own visited lists.
	TArray<AActor*, TInlineAllocator<8>> Parts;
	Parts.Add(&Actor);
	const auto Inspect = [this, &Parts](USceneComponent* Part)
	{
		const auto& Children = Part->GetAttachChildren();
		for (const auto& Child : Children)
		{
			auto* Owner = Child ? Child->GetOwner() : nullptr;
			if (Owner != Part->GetOwner() && IsValid(Owner))
			{
				Parts.AddUnique(Owner);
			}
		}
		if (Part->bHiddenInGame || (not Part->IsA<UDecalComponent>() && not Part->IsA<UWidgetComponent>()))
		{
			return;
		}
		if (not M_Muted.Contains(Part))
		{
			M_Muted.Add(Part);
			M_MutedQueue.Emplace(Part);
		}
		Part->SetHiddenInGame(true);
	};
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		Parts[Index]->ForEachComponent<USceneComponent>(false, Inspect);
	}
}

void FRTSVisionBindings::UpdateDecals(const bool bRevealed)
{
	// Newly hidden actors are muted immediately. Revisit existing hidden attachments in bounded batches.
	constexpr int32 Batch = 4;
	const int32 End = bM_Restoring ? M_DecalQueue.Num() : FMath::Min(M_NextDecal + Batch, M_DecalQueue.Num());
	for (; M_NextDecal < End; ++M_NextDecal)
	{
		auto* Actor = M_DecalQueue[M_NextDecal].Get();
		if (Actor && not EligibleHere(Actor))
		{
			MuteAttachments(*Actor);
		}
	}
	// Restore immediately on a visibility transition. Otherwise only recheck
	// a bounded slice for reparented or destroyed components.
	const int32 Checks = bRevealed || bM_Restoring ? M_MutedQueue.Num() : FMath::Min(Batch, M_MutedQueue.Num());
	if (bRevealed || bM_Restoring)
	{
		M_MutedCursor = 0;
	}
#if RTS_WITH_MAP_TESTS
	M_Detail.Checks = Checks;
#endif
	// Consecutive components of one still-hidden owner share the attachment walk.
	// Invalidate across SetHiddenInGame, which may call back into game code.
	const AActor* LastHidden = nullptr;
	for (int32 Index = 0; Index < Checks && not M_MutedQueue.IsEmpty(); ++Index)
	{
		M_MutedCursor %= M_MutedQueue.Num();
		const auto Weak = M_MutedQueue[M_MutedCursor];
		auto* Component = Weak.Get();
		const auto* Owner = Component ? Component->GetOwner() : nullptr;
		if (Component && (not IsValid(Owner) || Owner == LastHidden || not EligibleHere(Owner)))
		{
			LastHidden = Owner;
			++M_MutedCursor;
			continue;
		}
		LastHidden = nullptr;
		M_Muted.Remove(Weak);
		M_MutedQueue.RemoveAtSwap(M_MutedCursor, 1, EAllowShrinking::No);
		if (Component)
		{
			Component->SetHiddenInGame(false);
		}
	}
}

void FRTSVisionBindings::PushHistory(AFowManager& Manager)
{
	if (not bM_HistoryDirty)
	{
		return;
	}
	auto& Bytes = M_HistoryUpload;
	if (Bytes.Num() != M_Exploration.Num())
	{
		// New geometry or a restored picture. Incremental exploration already updates the upload buffer.
		Bytes.SetNumUninitialized(M_Exploration.Num());
		for (int32 Index = 0; Index < Bytes.Num(); ++Index)
		{
			Bytes[Index] = M_Exploration[Index];
		}
	}
	static const FName Parameter(TEXT("User.TeamExplored"));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayInt32(Manager.NiagaraDraw, Parameter, Bytes);
	bM_HistoryDirty = false;
}

void FRTSVisionBindings::UpdateView(AFowManager& Manager)
{
	const double Now = FPlatformTime::Seconds();
	constexpr double DrawInterval = 0.05;
	const bool bScan = bM_Restoring || (M_NextDecal >= M_DecalQueue.Num() && Now >= M_NextDraw);
	if (bScan)
	{
		M_DecalQueue.Reset();
		M_NextDecal = 0;
	}
	bool bRevealed = false;
	const auto* Film = FilmPresenter.Get();
	const uint8 Friendly = FRTSPlayers::GetFriendlyMask(M_Viewer);
	for (auto& Pair : M_Entries)
	{
		auto& Entry = Pair.Value;
		// Collect already checked liveness, hidden changes and remote deadlines this frame.
		// Cache only eligibility. Moving enemies still test the current grid every frame.
		const bool bRefresh = Entry.bNeedsView || Entry.bMine || Entry.bTemporary;
		if (not bRefresh && bM_Picture && (Entry.bAlwaysVisible || (not Entry.bCheckGrid && not bScan)))
		{
			continue;
		}
		// Collection sampled every grid candidate this tick, including non-sources.
		// Only touch the actor again for a transition or metadata/icon refresh.
		const bool bWasShown = Entry.bShown;
		bool bShown = false;
		if (not bRefresh && bM_Picture && Entry.bCheckedVisibility)
		{
			if (Entry.bCheckGrid)
			{
				const FVector2D Position = Entry.Cached.Location;
				bShown = CanSee(true, M_Grid.GetMaskAtLocation(Position), Friendly, true)
					|| (Film && Film->Revealed(FVector(Position, 0.)));
			}
			if (bWasShown == bShown)
			{
				if (not bShown && bScan)
				{
					M_DecalQueue.Add(Pair.Key);
				}
				continue;
			}
		}
		AActor* Actor = Pair.Key.Get();
		if (Actor && bRefresh)
		{
			bShown = Show(*Actor, Entry);
			Entry.bAlwaysVisible = bShown && not Entry.bMine && Entry.VisionOwner > 0
				&& FRTSPlayers::AreAllied(M_Viewer, Entry.VisionOwner);
			Entry.bCheckGrid = not Entry.bAlwaysVisible && not Entry.bRetired && not Actor->IsHidden()
				&& (Host() ? (Entry.bActive || not Entry.Component.Get()) : Entry.bSampled && Entry.bRemoteActive);
		}
		else if (Actor && Entry.bCheckGrid && (not Entry.bCheckedVisibility || not bM_Picture))
		{
			const FVector Position = Actor->GetActorLocation();
			bShown = CanSee(bM_Picture, M_Grid.GetMaskAtLocation(FVector2D(Position)), Friendly, true)
				|| (Film && Film->Revealed(Position));
		}
#if RTS_WITH_MAP_TESTS
		M_Detail.Transitions += int32(bShown != bWasShown);
#endif
		bRevealed |= bShown && not bWasShown;
		if (Actor && (Entry.bNeedsView || Entry.bShown != bShown))
		{
			Entry.bShown = bShown;
			UpdateIcon(Manager, *Actor, Entry);
			Entry.bNeedsView = false;
		}
		if (Actor && not bShown && (bWasShown || not Pair.Value.bCheckedVisibility))
		{
			MuteAttachments(*Actor);
		}
		else if (Actor && not bShown && bScan)
		{
			M_DecalQueue.Add(Pair.Key);
		}
		Pair.Value.bCheckedVisibility = true;
		Pair.Value.bShown = bShown;
	}
#if RTS_WITH_MAP_TESTS
	const double BeforeDecals = FPlatformTime::Seconds();
	M_Detail.Visibility = BeforeDecals - M_Detail.Visibility;
#endif
	UpdateDecals(bRevealed);
#if RTS_WITH_MAP_TESTS
	M_Detail.Decals = FPlatformTime::Seconds() - BeforeDecals;
#endif
	if (Now < M_NextDraw && not bM_Restoring)
	{
		return;
	}
	M_NextDraw = Now + DrawInterval;
#if RTS_WITH_MAP_TESTS
	const double BeforeIcons = FPlatformTime::Seconds();
#endif
	RefreshIcons(Manager);
#if RTS_WITH_MAP_TESTS
	const double BeforeTexture = FPlatformTime::Seconds();
	M_Detail.Icons = BeforeTexture - BeforeIcons;
#endif
	RefreshFogTexture(Manager);
#if RTS_WITH_MAP_TESTS
	M_Detail.Texture = FPlatformTime::Seconds() - BeforeTexture;
#endif
}

void FRTSVisionBindings::UpdateIcon(AFowManager& Manager, AActor& Actor, FEntry& Entry)
{
	Entry.bIconValid = false;
	auto* Component = Entry.Component.Get();
	if (not Component)
	{
		return;
	}
	Component->CacheMiniMapWorldLocation(Actor.GetActorLocation());
	Component->SetShouldDrawMiniMapIcon(Entry.bShown);
	const auto& Settings = Component->GetMiniMapIconSettings();
	if (not Entry.bShown || Component->GetIsKeptOffMiniMap() || Settings.M_IconSizePixels <= 0.f
		|| not Manager.GetMiniMapUVFromWorldLocation(Actor.GetActorLocation(), Entry.IconUV))
	{
		return;
	}
	const auto* Slots = URTSPlayerStatesSubsystem::Match(Manager.GetWorld());
	const int32 Owner = Entry.VisionOwner > 0 ? Entry.VisionOwner : FRTS_TeamColor::ResolveOwner(&Actor);
	Entry.IconTint = not Slots || Owner == INDEX_NONE ? Manager.GetMiniMapIconColorValue(Settings.M_IconColor)
		: Slots->Icon(Owner);
	Entry.IconSize = Settings.M_IconSizePixels;
	Entry.bIconValid = true;
}

void FRTSVisionBindings::RefreshIcons(AFowManager& Manager)
{
	Manager.M_CachedMiniMapIconDrawData.Reset();
	for (const auto& Pair : M_Entries)
	{
		const auto& Entry = Pair.Value;
		if (not Entry.bShown || not Entry.bIconValid)
		{
			continue;
		}
		const auto* Actor = Pair.Key.Get();
		if (not Actor || (Actor->GetAttachParentActor() && not Eligible(Actor)))
		{
			continue;
		}
		auto& Icon = Manager.M_CachedMiniMapIconDrawData.AddDefaulted_GetRef();
		Icon.M_UV = Entry.IconUV;
		Icon.M_IconSizePixels = Entry.IconSize;
		Icon.M_IconColor = Entry.IconTint;
	}
	Manager.RefreshCustomMiniMapIconDrawDataCache();
	Manager.RefreshCustomMiniMapTextDrawDataCache();
#if RTS_WITH_MAP_TESTS
	TraceIcons(Manager);
#endif
}

#if RTS_WITH_MAP_TESTS
void FRTSVisionBindings::TraceIcons(const AFowManager& Manager)
{
	constexpr double TraceSeconds = 5.;
	const double Now = FPlatformTime::Seconds();
	if (Now < M_NextIconTrace)
	{
		return;
	}
	M_NextIconTrace = Now + TraceSeconds;
	int32 Shown = 0;
	int32 Bare = 0;
	int32 Sizeless = 0;
	int32 Outside = 0;
	for (const auto& Pair : M_Entries)
	{
		const auto& Entry = Pair.Value;
		const auto* const Component = Entry.Component.Get();
		const bool bSized = Component && Component->GetMiniMapIconSettings().M_IconSizePixels > 0.f;
		Shown += int32(Entry.bShown);
		Bare += int32(Entry.bShown && not Component);
		Sizeless += int32(Entry.bShown && Component && not bSized);
		Outside += int32(Entry.bShown && bSized && not Entry.bIconValid);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE MAP_ICONS entries=%d shown=%d bare=%d sizeless=%d outside=%d drawn=%d manager=%s"),
		M_Entries.Num(), Shown, Bare, Sizeless, Outside, Manager.M_CachedMiniMapIconDrawData.Num(), *Manager.GetName());
}
#endif

void FRTSVisionBindings::RefreshFogTexture(AFowManager& Manager)
{
	if (not IsValid(Manager.NiagaraDraw) || not Manager.bIsInitialized)
	{
		return;
	}
	PushHistory(Manager);
	Manager.M_DrawBuffer.Reset();
	const uint8 Friendly = FRTSPlayers::GetFriendlyMask(M_Viewer);
	for (const auto& Source : M_Sources)
	{
		if (FRTSPlayers::IsPlayerInMask(Source.Owner, Friendly))
		{
			Manager.M_DrawBuffer.Emplace(Source.Location, Source.Radius * RTSVision::FullPermille / RTSVision::HumanPermille);
		}
	}
	if (const auto* Film = FilmPresenter.Get())
	{
		Film->AppendReveals(Manager.M_DrawBuffer, double(RTSVision::FullPermille) / RTSVision::HumanPermille);
	}
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(
		Manager.NiagaraDraw, FName(*Manager.NiagaraDrawBufferName), Manager.M_DrawBuffer);
}

void FRTSVisionBindings::Refresh(UWorld& World, const uint64 SimulationMs, const bool bSnapshot)
{
	TGuardValue<bool> Snapshot(bM_Snapshot, bSnapshot);
	if (Find(&World) != this)
	{
		return;
	}
	bM_Picture = false;
	M_Now = FMath::Max(M_Now, SimulationMs);
	AFowManager* Manager = M_Manager.Get();
	if (not Manager)
	{
		Manager = FRTS_Statics::GetFowManager(&World);
		M_Manager = Manager;
	}
	if (not IsValid(Manager) || not Fit(*Manager) || bM_Failed)
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	M_Detail = {};
	M_Detail.StorageBefore = WorkingBytes();
	const double BeforeCollect = FPlatformTime::Seconds();
#endif
	Collect();
#if RTS_WITH_MAP_TESTS
	const double BeforeCoverage = FPlatformTime::Seconds();
	SourceSamples += M_Sources.Num();
	ActorSamples += M_Entries.Num();
	M_Detail.Collect = BeforeCoverage - BeforeCollect;
	CollectSeconds += M_Detail.Collect;
#endif
	UpdateCoverage();
	bM_Picture = not bM_Failed;
	if (Host())
	{
		if (auto* Grid = World.GetSubsystem<URTSHostVisibilitySubsystem>())
		{
			Grid->M_FowManager = Manager;
			auto& Published = Grid->M_PublishedGrid;
			if (Published.M_Cells.Num() != M_Grid.M_Cells.Num() || Published.M_MinCorner != M_Grid.M_MinCorner
				|| Published.M_CellSize != M_Grid.M_CellSize || not Grid->bM_HasPicture)
			{
				Published = M_Grid;
			}
			else
			{
				for (const int32 Index : M_DirtyCells)
				{
					Published.M_Cells[Index] = M_Grid.M_Cells[Index];
				}
			}
			Grid->bM_HasPicture = bM_Picture;
		}
	}
	if (not bM_Restoring)
	{
		Explore();
	}
#if RTS_WITH_MAP_TESTS
	const double BeforeView = FPlatformTime::Seconds();
	M_Detail.Coverage = BeforeView - BeforeCoverage;
	M_Detail.Visibility = BeforeView;
	CoverageSeconds += M_Detail.Coverage;
#endif
	UpdateView(*Manager);
#if RTS_WITH_MAP_TESTS
	ViewSeconds += FPlatformTime::Seconds() - BeforeView;
#endif
}

void FRTSVisionBindings::AlignSources()
{
	// An insertion or death must not restamp every following circle. Pair by stable identity
	// only when the layout changes. Unbound sources are paired by index as before.
	if (M_SourceKeys == M_PreviousKeys || M_PreviousKeys.Num() != M_PreviousSources.Num()
		|| M_SourceKeys.Num() != M_Sources.Num())
	{
		return;
	}
	TMap<FRTSVisionKey, int32> Indices;
	for (int32 Index = 0; Index < M_PreviousKeys.Num(); ++Index)
	{
		if (M_PreviousKeys[Index].Valid())
		{
			Indices.Add(M_PreviousKeys[Index], Index);
		}
	}
	for (int32 Index = 0; Index < FMath::Min(M_PreviousKeys.Num(), M_SourceKeys.Num()); ++Index)
	{
		const auto& Key = M_SourceKeys[Index];
		const int32* Found = Indices.Find(Key);
		if (not Found || *Found == Index)
		{
			continue;
		}
		const int32 Previous = *Found;
		M_PreviousKeys.Swap(Index, Previous);
		M_PreviousSources.Swap(Index, Previous);
		Indices.Add(Key, Index);
		Indices.Add(M_PreviousKeys[Previous], Previous);
	}
}

void FRTSVisionBindings::UpdateCoverage()
{
	M_DirtyCells.Reset();
	constexpr int32 CellLimit = 4096;
	M_CellBudget = bM_Restoring || bM_Snapshot || not M_Viewer ? MAX_int32 : CellLimit;
	ApplyEdges();
	const bool bStableLayout = M_SourceKeys == M_PreviousKeys && M_PreviousSources.Num() == M_Sources.Num();
	if (not bStableLayout)
	{
		AlignSources();
	}
	const int32 Number = FMath::Max(M_Sources.Num(), M_PreviousSources.Num());
	for (int32 Index = 0; Index < Number; ++Index)
	{
		const auto* const Before = M_PreviousSources.IsValidIndex(Index) ? &M_PreviousSources[Index] : nullptr;
		const auto* const After = M_Sources.IsValidIndex(Index) ? &M_Sources[Index] : nullptr;
		if (Before && After && Before->Radius == After->Radius && Before->Owner == After->Owner
			&& (Before->Location == After->Location || (M_Viewer && not bM_Restoring && not bM_Snapshot
				&& FVector2D::DistSquared(Before->Location, After->Location) < FMath::Square(M_Grid.M_CellSize))))
		{
			// Compare future movement against the last stamped position, never a rolling delta.
			M_Sources[Index].Location = Before->Location;
			continue;
		}
		Adjust(Before, After);
		if (bStableLayout)
		{
			M_PreviousSources[Index] = M_Sources[Index];
		}
	}
	if (not bStableLayout)
	{
		M_PreviousSources = M_Sources;
		M_PreviousKeys = M_SourceKeys;
	}
}
