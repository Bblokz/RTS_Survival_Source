#include "RTSVisionBindings.h"
#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/WidgetComponent.h"
#include "NiagaraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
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
	M_PreviousSources.Reset();
	M_Coverage.Init(0, RTSVision::Side * RTSVision::Side * RTSVision::Enemy);
	M_Centre = Centre;
	M_Extent = Extent;
	bM_HistoryDirty = true;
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
			bM_HistoryDirty |= (M_Exploration[Index / 8] & Bit) == 0;
			M_Exploration[Index / 8] |= Bit;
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
	uint8 Result = 0;
	for (uint8 Viewer = RTSVision::Host; Viewer <= RTSVision::Enemy; ++Viewer)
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
	const int32 Owner = Row ? Row->Owner : FRTSPlayers::GetOwningPlayerOfActor(&Actor);
	return (Owner > 0 && Owner <= RTSVision::Enemy && FRTSPlayers::AreAllied(M_Viewer, Owner)) || Visible(FVector2D(Actor.GetActorLocation()));
}

bool FRTSVisionBindings::Eligible(const AActor* Actor)
{
	if (not Matches)
	{
		return true;
	}
	if (not IsValid(Actor))
	{
		return false;
	}
	const auto* Vision = Find(Actor->GetWorld());
	if (not Vision)
	{
		return true;
	}
	constexpr int32 MaxAttachmentDepth = 32;
	for (int32 Depth = 0; Actor && Depth < MaxAttachmentDepth; ++Depth)
	{
		const FEntry* Entry = Vision->M_Entries.Find(const_cast<AActor*>(Actor));
		if (Actor->IsHidden() || (Entry && (not Vision->bM_Picture || not Entry->bShown)))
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
}

void FRTSVisionBindings::HidePrimitives(TSet<FPrimitiveComponentId>& Hidden) const
{
	for (const auto& Pair : M_Entries)
	{
		AActor* Actor = Pair.Key.Get();
		if (not Actor || (bM_Picture && (Pair.Value.bShown || Pair.Value.bHoldDeath)))
		{
			continue;
		}
		RTSVision::WithAttachments(*Actor, [&Hidden](AActor& Part)
		{
			Part.ForEachComponent<UPrimitiveComponent>(false, [&Hidden](UPrimitiveComponent* Component)
			{
				Hidden.Add(Component->GetPrimitiveSceneId());
			});
		});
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

void FRTSVisionBindings::UpdateDecals()
{
	TSet<TWeakObjectPtr<USceneComponent>> Hidden;
	for (const auto& Pair : M_Entries)
	{
		AActor* Actor = Pair.Key.Get();
		if (not Actor || (bM_Picture && Pair.Value.bShown))
		{
			continue;
		}
		RTSVision::WithAttachments(*Actor, [&Hidden](AActor& Part)
		{
			Part.ForEachComponent<UDecalComponent>(false, [&Hidden](UDecalComponent* Decal)
			{
				Hidden.Add(Decal);
			});
			Part.ForEachComponent<UWidgetComponent>(false, [&Hidden](UWidgetComponent* Widget)
			{
				Hidden.Add(Widget);
			});
		});
	}
	for (auto Iterator = M_Muted.CreateIterator(); Iterator; ++Iterator)
	{
		if (not Hidden.Contains(*Iterator))
		{
			if (USceneComponent* Decal = Iterator->Get())
			{
				Decal->SetHiddenInGame(false);
			}
			Iterator.RemoveCurrent();
		}
	}
	for (const auto& Weak : Hidden)
	{
		USceneComponent* Decal = Weak.Get();
		if (Decal && not Decal->bHiddenInGame)
		{
			M_Muted.Add(Weak);
			Decal->SetHiddenInGame(true);
		}
	}
}

void FRTSVisionBindings::PushHistory(AFowManager& Manager)
{
	if (not bM_HistoryDirty)
	{
		return;
	}
	TArray<int32> Bytes;
	Bytes.Reserve(M_Exploration.Num());
	for (const uint8 Byte : M_Exploration)
	{
		Bytes.Add(Byte);
	}
	static const FName Parameter(TEXT("User.TeamExplored"));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayInt32(Manager.NiagaraDraw, Parameter, Bytes);
	bM_HistoryDirty = false;
}

void FRTSVisionBindings::UpdateView(AFowManager& Manager)
{
	for (auto& Pair : M_Entries)
	{
		AActor* Actor = Pair.Key.Get();
		Pair.Value.bShown = Actor && Show(*Actor, Pair.Value);
	}
	const double Now = FPlatformTime::Seconds();
	constexpr double DrawInterval = 0.05;
	if (Now < M_NextDraw && not bM_Restoring)
	{
		return;
	}
	M_NextDraw = Now + DrawInterval;
	Manager.M_CachedMiniMapIconDrawData.Reset();
	for (const auto& Pair : M_Entries)
	{
		UFowComp* Component = Pair.Value.Component.Get();
		AActor* Actor = Pair.Key.Get();
		if (not Component || not Actor)
		{
			continue;
		}
		Component->CacheMiniMapWorldLocation(Actor->GetActorLocation());
		Component->SetShouldDrawMiniMapIcon(Eligible(Actor));
		if (not Component->GetShouldDrawMiniMapIcon())
		{
			continue;
		}
		const auto& Settings = Component->GetMiniMapIconSettings();
		FVector2D UV;
		if (Manager.GetMiniMapUVFromWorldLocation(Actor->GetActorLocation(), UV))
		{
			auto& Icon = Manager.M_CachedMiniMapIconDrawData.AddDefaulted_GetRef();
			Icon.M_UV = UV;
			Icon.M_IconSizePixels = Settings.M_IconSizePixels;
			Icon.M_IconColor = FRTSMinimapIconHelpers::OwnerTint(Actor, Manager.GetMiniMapIconColorValue(Settings.M_IconColor));
		}
	}
	Manager.RefreshCustomMiniMapIconDrawDataCache();
	Manager.RefreshCustomMiniMapTextDrawDataCache();
	UpdateDecals();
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
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(
		Manager.NiagaraDraw, FName(*Manager.NiagaraDrawBufferName), Manager.M_DrawBuffer);
}

void FRTSVisionBindings::Refresh(UWorld& World, const uint64 SimulationMs)
{
	if (Find(&World) != this)
	{
		return;
	}
	bM_Picture = false;
	M_Now = FMath::Max(M_Now, SimulationMs);
	AFowManager* const Manager = FRTS_Statics::GetFowManager(&World);
	if (not IsValid(Manager) || not Fit(*Manager) || bM_Failed)
	{
		return;
	}
	Collect();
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
	UpdateView(*Manager);
}

// Use the same cell-centre chord convention as FRTSVisibilityGrid::StampCircle.
void FRTSVisionBindings::Adjust(const FRTSVisionSource& Source, const int32 Delta)
{
	if (Source.Owner < RTSVision::Host || Source.Owner > RTSVision::Enemy)
	{
		return;
	}
	constexpr int32 Side = RTSVision::Side;
	const int32 Base = (Source.Owner - 1) * Side * Side;
	const uint8 Bit = uint8(1 << (Source.Owner - 1));
	const double Cell = M_Grid.M_CellSize;
	const auto Centre = (Source.Location - M_Grid.M_MinCorner) / Cell;
	const double Radius = Source.Radius;
	const auto First = [](const double Edge)
	{
		return FMath::CeilToInt32(FMath::Clamp(Edge - 0.5, 0., double(RTSVision::Side)));
	};
	const auto Last = [](const double Edge)
	{
		return FMath::FloorToInt32(FMath::Clamp(Edge - 0.5, -1., double(RTSVision::Side - 1)));
	};
	const int32 Bottom = Last(Centre.Y + Radius / Cell);
	for (int32 Row = First(Centre.Y - Radius / Cell); Row <= Bottom; ++Row)
	{
		const double Length = Radius * Radius - FMath::Square((Row + 0.5 - Centre.Y) * Cell);
		if (Length < 0.)
		{
			continue;
		}
		const double Half = FMath::Sqrt(Length) / Cell;
		const int32 End = Last(Centre.X + Half);
		for (int32 Column = First(Centre.X - Half); Column <= End; ++Column)
		{
			const int32 Index = Row * Side + Column;
			int32& Count = M_Coverage[Base + Index];
			Count += Delta;
			uint8& Mask = M_Grid.M_Cells[Index];
			const uint8 Previous = Mask;
			Mask = Count ? Mask | Bit : Mask & ~Bit;
			if (Previous != Mask)
			{
				M_DirtyCells.Add(Index);
			}
		}
	}
}

void FRTSVisionBindings::UpdateCoverage()
{
	M_DirtyCells.Reset();
	const int32 Number = FMath::Max(M_Sources.Num(), M_PreviousSources.Num());
	for (int32 Index = 0; Index < Number; ++Index)
	{
		const auto* const Before = M_PreviousSources.IsValidIndex(Index) ? &M_PreviousSources[Index] : nullptr;
		const auto* const After = M_Sources.IsValidIndex(Index) ? &M_Sources[Index] : nullptr;
		if (Before && After && Before->Location == After->Location && Before->Radius == After->Radius
			&& Before->Owner == After->Owner)
		{
			continue;
		}
		if (Before)
		{
			Adjust(*Before, -1);
		}
		if (After)
		{
			Adjust(*After, 1);
		}
	}
	M_PreviousSources = M_Sources;
}
